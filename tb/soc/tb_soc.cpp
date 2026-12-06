// NanoMP3 SoC simulation: the whole SoC with its firmware, against models of the board.
//   - SD card in SPI mode serving a disk image (CMD0/8/9/10/12/16/17/18/55/58, ACMD41, CRC16)
//   - UART terminal: decodes uart_tx, sends commands from a script
//   - I2S receiver: writes the PCM to a WAV file
//   - LCD capture: writes frames to PPM files on request
//   - keys: presses scripted with "key s1|s2 [long]"
//
// Usage: Vtb_top --sd card.img --script run.txt [--wav out.wav] [--max-ms N] [--vcd f.vcd --vcd-from ms]
// Script lines: "wait <text>" (until the UART output contains text), "send <line>", "sleep <ms>",
//               "lcd <file.ppm>" (next full frame), "key s1|s2|enc [long]", "turn <n>", "quit".
#include <verilated.h>
#include <verilated_vcd_c.h>
#include "Vtb_top.h"
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <deque>
#include <fstream>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

static Vtb_top *top;
static VerilatedVcdC *vcd;
static uint64_t now_ps;
static const uint64_t T_SYS = 18519, T_44 = 44289, T_48 = 40690;   // periods in ps

// ------------------------------------------------------------------ SD card
struct SdCard {
    uint8_t *img = nullptr;
    uint64_t size = 0;
    int bitn = 0;
    uint8_t in = 0, out = 0xFF;
    std::deque<uint8_t> q;
    uint8_t cmd[6];
    int cmdn = 0;
    bool idle = true, app = false, stream = false;
    int acmd41 = 0;
    uint32_t next_blk = 0;
    uint64_t blocks_read = 0;
    bool last_sck = false;

    static uint16_t crc16(const uint8_t *p, int n) {
        uint16_t c = 0;
        for (int i = 0; i < n; i++) {
            c ^= (uint16_t)p[i] << 8;
            for (int k = 0; k < 8; k++) c = (c & 0x8000) ? (c << 1) ^ 0x1021 : c << 1;
        }
        return c;
    }
    void push_block(uint32_t blk) {
        q.push_back(0xFF); q.push_back(0xFF);
        q.push_back(0xFE);
        uint8_t buf[512];
        if ((uint64_t)blk * 512 + 512 <= size) memcpy(buf, img + (uint64_t)blk * 512, 512);
        else memset(buf, 0, 512);
        for (int i = 0; i < 512; i++) q.push_back(buf[i]);
        uint16_t c = crc16(buf, 512);
        q.push_back(c >> 8); q.push_back(c & 0xFF);
        blocks_read++;
    }
    void reg16(const uint8_t *r) {
        q.push_back(0xFF); q.push_back(0xFE);
        for (int i = 0; i < 16; i++) q.push_back(r[i]);
        uint16_t c = crc16(r, 16);
        q.push_back(c >> 8); q.push_back(c & 0xFF);
    }
    void command() {
        int c = cmd[0] & 0x3F;
        uint32_t arg = (cmd[1] << 24) | (cmd[2] << 16) | (cmd[3] << 8) | cmd[4];
        bool was_app = app;
        app = false;
        if (stream && c != 12) return;          // ignore anything but STOP while streaming
        q.clear();
        q.push_back(0xFF);                      // NCR
        uint8_t r1 = idle ? 0x01 : 0x00;
        if (was_app && c == 41) {
            if (++acmd41 >= 2) idle = false;
            q.push_back(idle ? 0x01 : 0x00);
            return;
        }
        switch (c) {
        case 0: idle = true; acmd41 = 0; q.push_back(0x01); break;
        case 8: q.push_back(r1); q.push_back(0); q.push_back(0); q.push_back(0x01); q.push_back(arg & 0xFF); break;
        case 55: app = true; q.push_back(r1); break;
        case 58: q.push_back(r1); q.push_back(0xC0); q.push_back(0xFF); q.push_back(0x80); q.push_back(0x00); break;
        case 16: q.push_back(r1); break;
        case 9: {
            uint8_t csd[16] = {0x40, 0x0E, 0x00, 0x32, 0x5B, 0x59, 0x00, 0, 0, 0, 0x7F, 0x80, 0x0A, 0x40, 0x00, 0x01};
            uint32_t cs = (uint32_t)(size / 512 / 1024) - 1;
            csd[7] = (cs >> 16) & 0x3F; csd[8] = cs >> 8; csd[9] = cs;
            q.push_back(0x00); reg16(csd); break; }
        case 10: {
            uint8_t cid[16] = {0x03, 'S', 'D', 'N', 'M', 'P', '3', 'S', 'M', 0x10, 0x12, 0x34, 0x56, 0x78, 0x01, 0x6B};
            q.push_back(0x00); reg16(cid); break; }
        case 17: q.push_back(0x00); push_block(arg); break;
        case 18: q.push_back(0x00); stream = true; next_blk = arg; push_block(next_blk++); break;
        case 12: stream = false; q.clear(); q.push_back(0xFF); q.push_back(0x00); q.push_back(0x00); q.push_back(0x00); break;
        default: q.push_back(0x04); break;      // illegal command
        }
    }
    // called after every evaluation of the system clock
    void step() {
        bool cs = !top->sd_cs_n, sck = top->sd_sck;
        if (!cs) { bitn = 0; out = 0xFF; top->sd_miso = 1; last_sck = sck; return; }
        if (sck && !last_sck) {                 // rising: sample MOSI
            in = (in << 1) | (top->sd_mosi & 1);
            if (++bitn == 8) {
                if (cmdn == 0 && (in & 0xC0) == 0x40) cmd[cmdn++] = in;
                else if (cmdn > 0) { cmd[cmdn++] = in; if (cmdn == 6) { cmdn = 0; command(); } }
            }
        } else if (!sck && last_sck) {          // falling: next MISO bit
            if (bitn == 8) {
                bitn = 0;
                if (stream && q.size() < 4) push_block(next_blk++);
                if (q.empty()) out = 0xFF; else { out = q.front(); q.pop_front(); }
                top->sd_miso = out >> 7;
            } else top->sd_miso = (out >> (7 - bitn)) & 1;
        }
        last_sck = sck;
    }
};

// ------------------------------------------------------------------ UART
struct Uart {
    int div = 469;
    int rx_state = 0, rx_cnt = 0, rx_bit = 0;
    uint8_t rx_byte = 0;
    std::string log, pending;
    std::deque<uint8_t> txq;
    int tx_cnt = 0, tx_bit = -1;
    uint16_t tx_sh = 0;
    FILE *echo = stdout;
    void step() {
        // receive what the SoC transmits
        int b = top->uart_tx;
        if (rx_state == 0) { if (!b) { rx_state = 1; rx_cnt = div / 2; rx_bit = 0; } }
        else if (--rx_cnt == 0) {
            rx_cnt = div;
            if (rx_bit == 0) { if (b) rx_state = 0; }
            else if (rx_bit <= 8) rx_byte = (rx_byte >> 1) | (b << 7);
            else {
                rx_state = 0;
                char c = rx_byte;
                log += c;
                if (c != '\r') { fputc(c, echo); if (c == '\n') fflush(echo); }
            }
            rx_bit++;
        }
        // send to the SoC
        if (tx_bit < 0) {
            top->uart_rx = 1;
            if (!txq.empty()) { tx_sh = (txq.front() << 1) | 0x200; txq.pop_front(); tx_bit = 0; tx_cnt = div; top->uart_rx = 0; }
        } else if (--tx_cnt == 0) {
            tx_cnt = div;
            if (++tx_bit == 10) { tx_bit = -1; top->uart_rx = 1; }
            else top->uart_rx = (tx_sh >> tx_bit) & 1;
        }
    }
    void send(const std::string &s) { for (char c : s) txq.push_back(c); txq.push_back('\r'); }
};

// ------------------------------------------------------------------ I2S receiver
struct I2s {
    int shift_adj = getenv("I2S_SHIFT") ? atoi(getenv("I2S_SHIFT")) : 0;
    bool last_bck = false, last_ws = false;
    int bit = 99;
    uint32_t sh = 0;
    int16_t left = 0;
    std::vector<int16_t> pcm;
    bool any_nonzero = false;
    void step() {
        bool bck = top->i2s_bck;
        if (bck && !last_bck) {
            bool ws = top->i2s_ws;
            if (ws != last_ws) {                // the word of the other channel starts after this bit
                if (bit >= 17) {
                    int16_t v = (int16_t)(sh >> (bit - 16 + shift_adj));
                    if (!ws) { pcm.push_back(left); pcm.push_back(v); if (left || v) any_nonzero = true; }
                    else left = v;
                }
                bit = 0; sh = 0; last_ws = ws;
            } else {
                if (bit < 40) { sh = (sh << 1) | (top->i2s_din & 1); bit++; }
            }
        }
        last_bck = bck;
    }
    void wav(const char *fn, int rate) {
        FILE *f = fopen(fn, "wb");
        if (!f) return;
        uint32_t n = pcm.size() * 2;
        auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
        auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
        fwrite("RIFF", 1, 4, f); w32(36 + n); fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(1); w16(2);
        w32(rate); w32(rate * 4); w16(4); w16(16); fwrite("data", 1, 4, f); w32(n);
        fwrite(pcm.data(), 2, pcm.size(), f);
        fclose(f);
    }
};

// ------------------------------------------------------------------ LCD capture
struct Lcd {
    bool last_clk = false, last_de = false, last_vs = false;
    int x = 0, y = 0;
    std::vector<uint16_t> fb = std::vector<uint16_t>(480 * 272);
    std::string want;
    int state = 0;                              // 0 idle, 1 waiting for frame start, 2 capturing
    uint64_t frames = 0;
    void step() {
        bool ck = top->lcd_clk;
        if (ck && !last_clk) {
            bool vs = top->lcd_vs, de = top->lcd_de;
            if (!vs && last_vs) {               // VS active (low) starts: frame boundary
                frames++;
                if (state == 2) { save(); state = 0; }
                if (state == 1) state = 2;
                y = 0; x = 0;
            }
            if (de) {
                if (x < 480 && y < 272) fb[y * 480 + x] = (top->lcd_r << 11) | (top->lcd_g << 5) | top->lcd_b;
                x++;
            } else if (last_de) { x = 0; y++; }
            last_de = de; last_vs = vs;
        }
        last_clk = ck;
    }
    void save() {
        FILE *f = fopen(want.c_str(), "wb");
        if (!f) return;
        fprintf(f, "P6\n480 272\n255\n");
        for (uint16_t p : fb) {
            uint8_t rgb[3] = { (uint8_t)(((p >> 11) & 31) * 255 / 31), (uint8_t)(((p >> 5) & 63) * 255 / 63), (uint8_t)((p & 31) * 255 / 31) };
            fwrite(rgb, 1, 3, f);
        }
        fclose(f);
        printf("[tb] LCD frame written to %s\n", want.c_str());
    }
};

static SdCard sd;
static Uart uart;
static I2s i2s;
static Lcd lcd;

// ------------------------------------------------------------------ clocks
static bool c_sys, c_44, c_48;
static uint64_t t_sys = 0, t_44 = 0, t_48 = 0;
static uint64_t sys_cycles = 0;

static void tick()
{
    // advance to the next clock edge among the three clocks
    uint64_t t = std::min(t_sys, std::min(t_44, t_48));
    now_ps = t;
    bool sys_rise = false;
    if (t == t_sys) { c_sys = !c_sys; t_sys += T_SYS / 2; sys_rise = c_sys; }
    if (t == t_44) { c_44 = !c_44; t_44 += T_44 / 2; }
    if (t == t_48) { c_48 = !c_48; t_48 += T_48 / 2; }
    top->clk = c_sys;
    top->mclk44 = c_44;
    top->mclk48 = c_48;
    int fam = top->aud_fam;
    top->clk_aud = fam == 0 ? c_44 : fam == 1 ? c_48 : c_sys;
    top->eval();
    if (vcd) vcd->dump(now_ps / 1000);
    if (sys_rise) {
        sys_cycles++;
        sd.step();
        uart.step();
        lcd.step();
    }
    i2s.step();
}

static double now_ms() { return now_ps / 1e9; }

int main(int argc, char **argv)
{
    Verilated::commandArgs(argc, argv);
    const char *sdimg = nullptr, *script = nullptr, *wavf = "out.wav", *vcdf = nullptr;
    double max_ms = 60000, vcd_from = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--sd")) sdimg = argv[++i];
        else if (!strcmp(argv[i], "--script")) script = argv[++i];
        else if (!strcmp(argv[i], "--wav")) wavf = argv[++i];
        else if (!strcmp(argv[i], "--max-ms")) max_ms = atof(argv[++i]);
        else if (!strcmp(argv[i], "--vcd")) vcdf = argv[++i];
        else if (!strcmp(argv[i], "--vcd-from")) vcd_from = atof(argv[++i]);
    }
    if (sdimg) {
        int fd = open(sdimg, O_RDONLY);
        if (fd < 0) { perror(sdimg); return 1; }
        struct stat st; fstat(fd, &st);
        sd.size = st.st_size;
        sd.img = (uint8_t *)mmap(nullptr, sd.size, PROT_READ, MAP_PRIVATE, fd, 0);
    }
    std::vector<std::string> lines;
    if (script) { std::ifstream f(script); std::string l; while (std::getline(f, l)) if (!l.empty() && l[0] != '#') lines.push_back(l); }

    top = new Vtb_top;
    top->rst = 1; top->uart_rx = 1; top->btn_s1 = 0; top->btn_s2 = 0; top->enc_sw = 1; top->enc_a = 1; top->enc_b = 1;
    top->sd_miso = 1;
    for (int i = 0; i < 40; i++) tick();
    top->rst = 0;

    size_t li = 0, log_mark = 0;
    double sleep_until = 0, key_until = -1;
    int rate = 44100;
    bool quit = false;
    uint64_t next_report = 1000;
    while (!quit && now_ms() < max_ms) {
        for (int k = 0; k < 2000; k++) tick();
        if (vcdf && !vcd && now_ms() >= vcd_from) {
            Verilated::traceEverOn(true);
            vcd = new VerilatedVcdC; top->trace(vcd, 99); vcd->open(vcdf);
        }
        if (key_until >= 0 && now_ms() >= key_until) { top->btn_s1 = 0; top->btn_s2 = 0; top->enc_sw = 1; key_until = -1; }
        if (top->aud_fam == 1) rate = 48000;
        if ((uint64_t)now_ms() >= next_report) {
            next_report += 1000;
            fprintf(stderr, "[tb] %.0f ms, %zu PCM frames, %llu SD blocks\n", now_ms(), i2s.pcm.size() / 2, (unsigned long long)sd.blocks_read);
        }
        // script
        while (li < lines.size() && now_ms() >= sleep_until && key_until < 0) {
            const std::string &l = lines[li];
            std::string arg = l.find(' ') != std::string::npos ? l.substr(l.find(' ') + 1) : "";
            if (!l.compare(0, 5, "wait ")) {
                size_t p = uart.log.find(arg, log_mark);
                if (p == std::string::npos) break;
                log_mark = p + arg.size();
            } else if (!l.compare(0, 5, "send ")) {
                uart.send(arg);
            } else if (!l.compare(0, 6, "sleep ")) {
                sleep_until = now_ms() + atof(arg.c_str());
            } else if (!l.compare(0, 4, "lcd ")) {
                if (lcd.state == 0 && lcd.want != arg) { lcd.want = arg; lcd.state = 1; }
                if (lcd.state != 0) break;
            } else if (!l.compare(0, 4, "key ")) {
                double len = arg.find("long") != std::string::npos ? 1500 : 80;
                if (!arg.compare(0, 2, "s1")) top->btn_s1 = 1;
                else if (!arg.compare(0, 2, "s2")) top->btn_s2 = 1;
                else top->enc_sw = 0;
                key_until = now_ms() + len;
            } else if (l == "quit") { quit = true; break; }
            li++;
            if (sleep_until > now_ms()) break;
        }
        if (li >= lines.size() && script) quit = true;
    }
    if (vcd) vcd->close();
    i2s.wav(wavf, rate);
    fprintf(stderr, "[tb] end at %.1f ms (%llu cycles), %zu PCM frames (%s), %llu SD blocks, %llu LCD frames\n", now_ms(),
            (unsigned long long)sys_cycles, i2s.pcm.size() / 2, i2s.any_nonzero ? "audio" : "silence",
            (unsigned long long)sd.blocks_read, (unsigned long long)lcd.frames);
    delete top;
    return 0;
}

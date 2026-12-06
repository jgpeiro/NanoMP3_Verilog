// L3D bench: replays an L3D bus trace written by tools/native/mp3dec (-t) and compares the PCM
// produced by the RTL with the WAV written by the C model, sample for sample.
//   obj_dir/Vl3d_top trace.txt expected.wav [--slow N] [--vcd file]
#include "Vl3d_top.h"
#include "verilated.h"
#include "verilated_vcd_c.h"
#include "Vl3d_top___024root.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <deque>
#include <string>

static Vl3d_top *top;
static VerilatedVcdC *vcd;
static uint64_t cyc;
static std::deque<uint32_t> fifo;
static std::vector<uint32_t> pcm;
static int slow = 0;           // drain one PCM pair every `slow` clocks (0 = instantly)
static FILE *sdump;            // stage dump (same format as mp3dec -d)
static void snap(const char *st, int buf, int ch) {
    if (!sdump) return;
    fprintf(sdump, "%s %d %d", st, buf, ch);
    for (int i = 0; i < 576; i++) {
        int32_t v = buf ? top->rootp->l3d_top__DOT__u_bank1__DOT__mem[ch * 576 + i] : top->rootp->l3d_top__DOT__u_bank0__DOT__mem[ch * 576 + i];
        v = (v << 8) >> 8;
        fprintf(sdump, " %d", v);
    }
    fprintf(sdump, "\n");
}

static void tick() {
    top->pcm_free = (uint16_t)(1024 - fifo.size());
    top->clk = 0; top->eval(); if (vcd) vcd->dump(cyc * 10);
    top->clk = 1; top->eval(); if (vcd) vcd->dump(cyc * 10 + 5);
    {
        auto *r = top->rootp;
        uint8_t ds = r->l3d_top__DOT__done_set;
        int wb = r->l3d_top__DOT__u_spe__DOT__wbuf, ch = r->l3d_top__DOT__u_spe__DOT__hch;
        if (ds & 1) snap("xr", wb, ch);
        if (getenv("DBG2") && r->l3d_top__DOT__sa_en && r->l3d_top__DOT__sa_we && cyc > 6020 && cyc < 9000)
            fprintf(stderr, "W %llu addr %d data %d hs %d cs %d r3v %d hch %d em %d\n", (unsigned long long)cyc, r->l3d_top__DOT__sa_addr, (r->l3d_top__DOT__sa_wdata<<8)>>8, r->l3d_top__DOT__u_spe__DOT__hs, r->l3d_top__DOT__u_spe__DOT__cs, r->l3d_top__DOT__u_spe__DOT__r3_v, r->l3d_top__DOT__u_spe__DOT__hch, r->l3d_top__DOT__u_spe__DOT__em_valid);
        if (getenv("DBG") && r->l3d_top__DOT__u_spe__DOT__h_start)
            fprintf(stderr, "HUFF slot %d d0 %08x d1 %08x d2 %08x cyc %llu\n", (int)(r->l3d_top__DOT__u_spe__DOT__c & 3),
                r->l3d_top__DOT__u_spe__DOT__d0, r->l3d_top__DOT__u_spe__DOT__d1, r->l3d_top__DOT__u_spe__DOT__d2, (unsigned long long)cyc);
        if (ds & 2) { snap("stereo", wb, 0); snap("stereo", wb, 1); }
        if (ds & 4) snap("alias", wb, (r->l3d_top__DOT__u_spe__DOT__c >> 2) & 1);
        static int pst = 0;
        int sst = r->l3d_top__DOT__u_syn__DOT__st;
        if (sst == 6 && pst != 6 && r->l3d_top__DOT__u_syn__DOT__s == 0) {
            int rb = r->l3d_top__DOT__u_syn__DOT__rbuf;
            snap("imdct", rb, 0);
            if (!r->l3d_top__DOT__u_syn__DOT__nchm) snap("imdct", rb, 1);
        }
        if (getenv("SYNDBG") && sst == 5 && pst != 5 && r->l3d_top__DOT__u_syn__DOT__sb == 0 && r->l3d_top__DOT__u_syn__DOT__ch == 0
            && (int)r->l3d_top__DOT__granules == atoi(getenv("SYNDBG"))) {
            fprintf(stderr, "RTL y:");
            for (int i = 0; i < 36; i++) fprintf(stderr, " %d", ((int32_t)((i < 18 ? r->l3d_top__DOT__u_syn__DOT__Ylo[i] : r->l3d_top__DOT__u_syn__DOT__Yhi[i - 18]) << 8)) >> 8);
            fprintf(stderr, "\nRTL Z:");
            for (int i = 0; i < 18; i++) fprintf(stderr, " %d", ((int32_t)(r->l3d_top__DOT__u_syn__DOT__Z[i] << 8)) >> 8);
            fprintf(stderr, "\n");
        }
        pst = sst;
    }
    if (top->pcm_wr) {
        if (fifo.size() >= 1024) { fprintf(stderr, "PCM FIFO overflow at %llu\n", (unsigned long long)cyc); exit(2); }
        fifo.push_back(top->pcm_data);
    }
    if (!fifo.empty() && (slow == 0 || cyc % slow == 0)) { pcm.push_back(fifo.front()); fifo.pop_front(); }
    cyc++;
}

static uint32_t bus(uint32_t addr, uint32_t data, int strb) {
    top->valid = 1; top->addr = addr; top->wdata = data; top->wstrb = strb;
    int n = 0;
    do { tick(); if (++n > 1000000) { fprintf(stderr, "bus timeout at %x\n", addr); exit(2); } } while (!top->ready);
    uint32_t r = top->rdata;
    top->valid = 0; top->wstrb = 0;
    tick();
    return r;
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);
    if (argc < 3) { fprintf(stderr, "usage: Vl3d_top trace expected.wav [--slow N] [--vcd f]\n"); return 1; }
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--slow")) slow = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dump")) sdump = fopen(argv[++i], "w");
        else if (!strcmp(argv[i], "--vcd")) { Verilated::traceEverOn(true); vcd = new VerilatedVcdC; }
    }
    top = new Vl3d_top;
    if (vcd) { top->trace(vcd, 99); vcd->open(argv[argc - 1]); }
    top->rst = 1; top->valid = 0;
    for (int i = 0; i < 2200; i++) tick();     // reset + memory flush
    top->rst = 0;
    for (int i = 0; i < 2200; i++) tick();

    FILE *t = fopen(argv[1], "r");
    char op[4]; unsigned a, v; long nw = 0, nr = 0, bad = 0;
    while (fscanf(t, "%3s", op) == 1) {
        if (op[0] == 's') {
            while (!(bus(0x008, 0, 0) & 0x80)) ;
            continue;
        }
        if (fscanf(t, "%x %x", &a, &v) != 2) break;
        if (op[0] == 'w') { bus(a, v, 0xf); nw++; }
        else if (op[0] == 'b') { bus(a & ~3u, v << (8 * (a & 3)), 1 << (a & 3)); nw++; }
        else if (op[0] == 'r') {
            uint32_t r = bus(a, 0, 0); nr++;
            if (r != v && (a >= 0x100 && a < 0x200 || (a >= 0x20 && a < 0x40))) {
                if (bad++ < 10) fprintf(stderr, "read %x: rtl %x model %x (cycle %llu)\n", a, r, v, (unsigned long long)cyc);
            }
        }
    }
    fclose(t);
    // wait until everything is synthesised and drained
    for (long i = 0; i < 400000; i++) {
        tick();
        if ((i & 1023) == 0 && (bus(0x008, 0, 0) & 1) && fifo.empty()) break;
    }
    uint32_t spe = bus(0x040, 0, 0), syn = bus(0x044, 0, 0), gr = bus(0x048, 0, 0), st = bus(0x008, 0, 0);

    FILE *w = fopen(argv[2], "rb");
    fseek(w, 0, SEEK_END); long n = ftell(w); fseek(w, 44, SEEK_SET);
    std::vector<int16_t> ref((n - 44) / 2);
    if (fread(ref.data(), 2, ref.size(), w) != ref.size()) return 1;
    fclose(w);
    size_t np = ref.size() / 2, diff = 0, first = (size_t)-1;
    for (size_t i = 0; i < np && i < pcm.size(); i++) {
        int16_t l = (int16_t)(pcm[i] >> 16), r = (int16_t)(pcm[i] & 0xffff);
        if (l != ref[2 * i] || r != ref[2 * i + 1]) { if (first == (size_t)-1) first = i; diff++; }
    }
    printf("%s: %llu cycles, %ld writes, %ld reads (%ld bad), granules %u, SPE %u, SYN %u clocks, status %08x\n",
           argv[1], (unsigned long long)cyc, nw, nr, bad, gr, spe, syn, st);
    printf("PCM: rtl %zu pairs, model %zu pairs, %zu different", pcm.size(), np, diff);
    if (diff) printf(", first at %zu (rtl %04x %04x model %04x %04x)", first, pcm[first] >> 16, pcm[first] & 0xffff,
                     (uint16_t)ref[2 * first], (uint16_t)ref[2 * first + 1]);
    printf("\n");
    if (vcd) vcd->close();
    return (diff || pcm.size() != np || bad) ? 1 : 0;
}

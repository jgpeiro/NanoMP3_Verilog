// NanoMP3 SoC: PicoRV32 (RV32IC + multiplier), 16 KB RAM, SDRAM controller, SYS, UART, SD, GPIO, display,
// audio and the L3D decoder. One master, decode on addr[31:28] (and [27:24] in the I/O region).
//   0x0000_0000 RAM 16 KB     0x1000_0000 SDRAM 8 MB      0x2000_0000 SYS   0x2100_0000 UART
//   0x2200_0000 SD            0x2300_0000 GPIO            0x2400_0000 DISP  0x2500_0000 AUD
//   0x3000_0000 L3D
module soc #(parameter integer CLK_HZ = 54000000, parameter RAM_INIT = "fw", parameter [15:0] UART_DIV = 16'd469) (
    input  wire        clk,
    input  wire        rst,             // synchronous, active high (power-on, PLL lock)
    input  wire        clk_aud,
    input  wire        rst_aud,
    input  wire        mclk44,
    input  wire        mclk48,
    output wire [1:0]  aud_fam,
    // UART (BL616)
    output wire        uart_tx,
    input  wire        uart_rx,
    // keys, encoder, LEDs
    input  wire        btn_s1,
    input  wire        btn_s2,
    input  wire        enc_a,
    input  wire        enc_b,
    input  wire        enc_sw,
    output wire [5:0]  led_n,
    output wire        led_oe345,
    output wire        ws2812,
    // LCD
    output wire        lcd_clk,
    output wire        lcd_de,
    output wire        lcd_hs,
    output wire        lcd_vs,
    output wire [4:0]  lcd_r,
    output wire [5:0]  lcd_g,
    output wire [4:0]  lcd_b,
    // TF card
    output wire        sd_sck,
    output wire        sd_mosi,
    input  wire        sd_miso,
    output wire        sd_cs_n,
    // audio
    output wire        i2s_bck,
    output wire        i2s_ws,
    output wire        i2s_din,
    output wire        pa_en,
    // SDRAM
    output wire        sdram_cke,
    output wire        sdram_cs_n,
    output wire        sdram_ras_n,
    output wire        sdram_cas_n,
    output wire        sdram_we_n,
    output wire [1:0]  sdram_ba,
    output wire [10:0] sdram_a,
    output wire [3:0]  sdram_dqm,
    output wire [31:0] sdram_dq_o,
    output wire        sdram_dq_oe,
    input  wire [31:0] sdram_dq_i
);
    // ------------------------------------------------------------ resets
    wire        swreset;
    reg  [3:0]  rst_hold;
    reg  [27:0] combo;
    wire        rst_all = rst || rst_hold != 4'd0;
    always @(posedge clk) begin
        if (rst) begin rst_hold <= 4'd0; combo <= 28'd0; end
        else begin
            if (swreset || combo == CLK_HZ * 2) rst_hold <= 4'd15;
            else if (rst_hold != 4'd0) rst_hold <= rst_hold - 4'd1;
            combo <= (btn_s1 && btn_s2) ? ((combo == CLK_HZ * 2) ? 28'd0 : combo + 28'd1) : 28'd0;
        end
    end
    wire        sdram_ready;
    wire        cpu_rst = rst_all || !sdram_ready;

    // ------------------------------------------------------------ CPU
    wire        mem_valid, mem_instr;
    reg         mem_ready;
    wire [31:0] mem_addr, mem_wdata;
    wire [3:0]  mem_wstrb;
    reg  [31:0] mem_rdata;
    picorv32 #(
        .ENABLE_COUNTERS(0), .ENABLE_COUNTERS64(0), .ENABLE_REGS_16_31(1), .ENABLE_REGS_DUALPORT(0),
        .BARREL_SHIFTER(1), .COMPRESSED_ISA(1), .ENABLE_MUL(0), .ENABLE_FAST_MUL(1), .ENABLE_DIV(0),
        .ENABLE_IRQ(0), .CATCH_MISALIGN(1), .CATCH_ILLINSN(1),
        .PROGADDR_RESET(32'h0000_0000), .STACKADDR(32'h0000_4000)
    ) cpu (
        .clk(clk), .resetn(!cpu_rst), .trap(),
        .mem_valid(mem_valid), .mem_instr(mem_instr), .mem_ready(mem_ready), .mem_addr(mem_addr),
        .mem_wdata(mem_wdata), .mem_wstrb(mem_wstrb), .mem_rdata(mem_rdata),
        .mem_la_read(), .mem_la_write(), .mem_la_addr(), .mem_la_wdata(), .mem_la_wstrb(),
        .pcpi_valid(), .pcpi_insn(), .pcpi_rs1(), .pcpi_rs2(), .pcpi_wr(1'b0), .pcpi_rd(32'd0), .pcpi_wait(1'b0), .pcpi_ready(1'b0),
        .irq(32'd0), .eoi(), .trace_valid(), .trace_data()
    );

    // ------------------------------------------------------------ decode
    wire        s_ram  = mem_addr[31:28] == 4'h0 && mem_addr[27:14] == 14'd0;
    wire        s_sdr  = mem_addr[31:28] == 4'h1 && mem_addr[27:23] == 5'd0;
    wire        s_io   = mem_addr[31:28] == 4'h2;
    wire        s_sys  = s_io && mem_addr[27:24] == 4'h0;
    wire        s_uart = s_io && mem_addr[27:24] == 4'h1;
    wire        s_sd   = s_io && mem_addr[27:24] == 4'h2;
    wire        s_gpio = s_io && mem_addr[27:24] == 4'h3;
    wire        s_disp = s_io && mem_addr[27:24] == 4'h4;
    wire        s_aud  = s_io && mem_addr[27:24] == 4'h5;
    wire        s_l3d  = mem_addr[31:28] == 4'h3;
    wire        s_none = !(s_ram || s_sdr || s_sys || s_uart || s_sd || s_gpio || s_disp || s_aud || s_l3d);

    // ------------------------------------------------------------ RAM: 16 KB in four byte lanes
    reg  [7:0] ram0 [0:4095], ram1 [0:4095], ram2 [0:4095], ram3 [0:4095];
    initial begin
        $readmemh({RAM_INIT, "0.hex"}, ram0); $readmemh({RAM_INIT, "1.hex"}, ram1);
        $readmemh({RAM_INIT, "2.hex"}, ram2); $readmemh({RAM_INIT, "3.hex"}, ram3);
    end
    reg  [31:0] ram_q;
    reg         ram_rdy;
    wire        ram_go = mem_valid && s_ram && !ram_rdy && !mem_ready;
    wire [11:0] ra = mem_addr[13:2];
    always @(posedge clk) begin
        ram_rdy <= ram_go;
        if (ram_go) begin
            if (mem_wstrb[0]) ram0[ra] <= mem_wdata[7:0];
            if (mem_wstrb[1]) ram1[ra] <= mem_wdata[15:8];
            if (mem_wstrb[2]) ram2[ra] <= mem_wdata[23:16];
            if (mem_wstrb[3]) ram3[ra] <= mem_wdata[31:24];
        end
        ram_q <= {ram3[ra], ram2[ra], ram1[ra], ram0[ra]};
    end

    // ------------------------------------------------------------ peripherals
    wire        v_ok = mem_valid && !mem_ready;
    wire        r_sys, r_uart, r_sd, r_gpio, r_disp, r_aud, r_l3d;
    wire [31:0] d_sys, d_uart, d_sd, d_gpio, d_disp, d_aud, d_l3d;
    wire        irq_uart, irq_gpio, irq_disp, irq_aud, irq_l3d;
    reg         berr;
    wire [2:0]  keys = {enc_sw, btn_s2, btn_s1};
    wire        sd_busy;

    sys #(.CLK_HZ(CLK_HZ)) u_sys (.clk(clk), .rst(rst), .valid(v_ok && s_sys), .addr(mem_addr[7:0]), .wdata(mem_wdata),
        .wstrb(mem_wstrb), .ready(r_sys), .rdata(d_sys), .swreset(swreset),
        .irq_src({7'd0, irq_gpio, 1'b0, irq_aud, irq_disp, irq_l3d, irq_uart, 3'd0}), .buserr(berr),
        .buserr_addr(mem_addr), .mclk44(mclk44), .mclk48(mclk48));
    uart #(.DIV_RESET(UART_DIV)) u_uart (.clk(clk), .rst(rst_all), .valid(v_ok && s_uart), .addr(mem_addr[7:0]),
        .wdata(mem_wdata), .wstrb(mem_wstrb), .ready(r_uart), .rdata(d_uart), .tx(uart_tx), .rx(uart_rx), .irq(irq_uart));
    sd_spi u_sd (.clk(clk), .rst(rst_all), .valid(v_ok && s_sd), .addr(mem_addr[10:0]), .wdata(mem_wdata), .wstrb(mem_wstrb),
        .ready(r_sd), .rdata(d_sd), .sck(sd_sck), .mosi(sd_mosi), .miso(sd_miso), .cs_n(sd_cs_n), .busy_led(sd_busy));
    wire [5:0] gled_n;
    gpio #(.CLK_HZ(CLK_HZ)) u_gpio (.clk(clk), .rst(rst_all), .valid(v_ok && s_gpio), .addr(mem_addr[7:0]), .wdata(mem_wdata),
        .wstrb(mem_wstrb), .ready(r_gpio), .rdata(d_gpio), .key_in(keys), .enc_a(enc_a), .enc_b(enc_b),
        .led_n(gled_n), .led_oe345(led_oe345), .ws2812(ws2812), .irq(irq_gpio));
    assign led_n = {gled_n[5:2], gled_n[1] & !sd_busy, gled_n[0]};

    // SDRAM controller and its ports
    wire        p0_req, p0_ack, p0_rvalid, p1_req, p1_we, p1_ack, p1_rvalid, p1_done, p2_ready, p2_ack;
    wire [20:0] p0_addr, p1_addr;
    wire [8:0]  p0_len, p1_len, p1_widx;
    wire [31:0] p0_rdata, p1_rdata, p1_wdata, p2_rdata;
    wire [3:0]  p1_wmask;
    reg         p2_busy;
    always @(posedge clk) begin
        if (rst_all) p2_busy <= 1'b0;
        else if (p2_ready) p2_busy <= 1'b0;
        else if (p2_ack) p2_busy <= 1'b1;
    end
    sdram_ctrl #(.CLK_HZ(CLK_HZ)) u_sdram (.clk(clk), .rst(rst), .init_done(sdram_ready),
        .p0_req(p0_req), .p0_addr(p0_addr), .p0_len(p0_len), .p0_ack(p0_ack), .p0_rvalid(p0_rvalid), .p0_rdata(p0_rdata),
        .p1_req(p1_req), .p1_we(p1_we), .p1_addr(p1_addr), .p1_len(p1_len), .p1_ack(p1_ack), .p1_rvalid(p1_rvalid),
        .p1_rdata(p1_rdata), .p1_done(p1_done), .p1_widx(p1_widx), .p1_wdata(p1_wdata), .p1_wmask(p1_wmask),
        .p2_req(mem_valid && s_sdr && !p2_busy && !mem_ready), .p2_we(|mem_wstrb), .p2_addr(mem_addr[22:2]),
        .p2_wdata(mem_wdata), .p2_wstrb(mem_wstrb), .p2_ack(p2_ack), .p2_ready(p2_ready), .p2_rdata(p2_rdata),
        .sd_cke(sdram_cke), .sd_cs_n(sdram_cs_n), .sd_ras_n(sdram_ras_n), .sd_cas_n(sdram_cas_n), .sd_we_n(sdram_we_n),
        .sd_ba(sdram_ba), .sd_a(sdram_a), .sd_dqm(sdram_dqm), .sd_dq_o(sdram_dq_o), .sd_dq_oe(sdram_dq_oe), .sd_dq_i(sdram_dq_i));

    wire [4:0]  vis_raddr;
    wire [31:0] vis_rdata;
    disp u_disp (.clk(clk), .rst(rst_all), .valid(v_ok && s_disp), .addr(mem_addr[13:0]), .wdata(mem_wdata), .wstrb(mem_wstrb),
        .ready(r_disp), .rdata(d_disp), .irq(irq_disp),
        .lcd_clk(lcd_clk), .lcd_de(lcd_de), .lcd_hs(lcd_hs), .lcd_vs(lcd_vs), .lcd_r(lcd_r), .lcd_g(lcd_g), .lcd_b(lcd_b),
        .p0_req(p0_req), .p0_addr(p0_addr), .p0_len(p0_len), .p0_ack(p0_ack), .p0_rvalid(p0_rvalid), .p0_rdata(p0_rdata),
        .p1_req(p1_req), .p1_we(p1_we), .p1_addr(p1_addr), .p1_len(p1_len), .p1_ack(p1_ack), .p1_rvalid(p1_rvalid),
        .p1_rdata(p1_rdata), .p1_done(p1_done), .p1_widx(p1_widx), .p1_wdata(p1_wdata), .p1_wmask(p1_wmask),
        .vis_raddr(vis_raddr), .vis_rdata(vis_rdata));

    wire        pcm_wr;
    wire [31:0] pcm_data;
    wire [10:0] pcm_free;
    aud u_aud (.clk(clk), .rst(rst_all), .valid(v_ok && s_aud), .addr(mem_addr[7:0]), .wdata(mem_wdata), .wstrb(mem_wstrb),
        .ready(r_aud), .rdata(d_aud), .l3d_wr(pcm_wr), .l3d_data(pcm_data), .free(pcm_free), .irq(irq_aud),
        .fam(aud_fam), .pa_en(pa_en), .clk_aud(clk_aud), .rst_aud(rst_aud), .bck(i2s_bck), .ws(i2s_ws), .din(i2s_din));

    l3d_top u_l3d (.clk(clk), .rst(rst_all), .valid(v_ok && s_l3d), .addr(mem_addr[15:0]), .wdata(mem_wdata),
        .wstrb(mem_wstrb), .ready(r_l3d), .rdata(d_l3d), .irq(irq_l3d),
        .pcm_wr(pcm_wr), .pcm_data(pcm_data), .pcm_free(pcm_free), .vis_raddr(vis_raddr), .vis_rdata(vis_rdata));

    // ------------------------------------------------------------ response mux
    always @(posedge clk) begin
        berr <= 1'b0;
        if (cpu_rst) begin mem_ready <= 1'b0; end
        else begin
            mem_ready <= 1'b0;
            if (ram_rdy) begin mem_ready <= 1'b1; mem_rdata <= ram_q; end
            else if (p2_ready && p2_busy) begin mem_ready <= 1'b1; mem_rdata <= p2_rdata; end
            else if (r_sys) begin mem_ready <= 1'b1; mem_rdata <= d_sys; end
            else if (r_uart) begin mem_ready <= 1'b1; mem_rdata <= d_uart; end
            else if (r_sd) begin mem_ready <= 1'b1; mem_rdata <= d_sd; end
            else if (r_gpio) begin mem_ready <= 1'b1; mem_rdata <= d_gpio; end
            else if (r_disp) begin mem_ready <= 1'b1; mem_rdata <= d_disp; end
            else if (r_aud) begin mem_ready <= 1'b1; mem_rdata <= d_aud; end
            else if (r_l3d) begin mem_ready <= 1'b1; mem_rdata <= d_l3d; end
            else if (mem_valid && s_none && !mem_ready) begin mem_ready <= 1'b1; mem_rdata <= 32'hDEAD_BEEF; berr <= 1'b1; end
        end
    end
endmodule

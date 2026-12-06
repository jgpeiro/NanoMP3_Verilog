// SoC simulation top: the SoC and a behavioural SDRAM. Clocks and the board-side models (SD card,
// UART terminal, I2S and LCD capture) are in tb_soc.cpp.
module tb_top #(parameter RAM_INIT = "fw") (
    input  wire        clk,
    input  wire        rst,
    input  wire        clk_aud,
    input  wire        mclk44,
    input  wire        mclk48,
    output wire [1:0]  aud_fam,
    output wire        uart_tx,
    input  wire        uart_rx,
    input  wire        btn_s1,
    input  wire        btn_s2,
    input  wire        enc_a,
    input  wire        enc_b,
    input  wire        enc_sw,
    output wire [5:0]  led_n,
    output wire        lcd_clk,
    output wire        lcd_de,
    output wire        lcd_hs,
    output wire        lcd_vs,
    output wire [4:0]  lcd_r,
    output wire [5:0]  lcd_g,
    output wire [4:0]  lcd_b,
    output wire        sd_sck,
    output wire        sd_mosi,
    input  wire        sd_miso,
    output wire        sd_cs_n,
    output wire        i2s_bck,
    output wire        i2s_ws,
    output wire        i2s_din,
    output wire        pa_en
);
    wire        cke, cs_n, ras_n, cas_n, we_n, dq_oe;
    wire [1:0]  ba;
    wire [10:0] a;
    wire [3:0]  dqm;
    wire [31:0] dq_o, dq_i;
    soc #(.RAM_INIT(RAM_INIT)) u_soc (
        .clk(clk), .rst(rst), .clk_aud(clk_aud), .rst_aud(rst), .mclk44(mclk44), .mclk48(mclk48), .aud_fam(aud_fam),
        .uart_tx(uart_tx), .uart_rx(uart_rx), .btn_s1(btn_s1), .btn_s2(btn_s2), .enc_a(enc_a), .enc_b(enc_b),
        .enc_sw(enc_sw), .led_n(led_n), .led_oe345(), .ws2812(),
        .lcd_clk(lcd_clk), .lcd_de(lcd_de), .lcd_hs(lcd_hs), .lcd_vs(lcd_vs), .lcd_r(lcd_r), .lcd_g(lcd_g), .lcd_b(lcd_b),
        .sd_sck(sd_sck), .sd_mosi(sd_mosi), .sd_miso(sd_miso), .sd_cs_n(sd_cs_n),
        .i2s_bck(i2s_bck), .i2s_ws(i2s_ws), .i2s_din(i2s_din), .pa_en(pa_en),
        .sdram_cke(cke), .sdram_cs_n(cs_n), .sdram_ras_n(ras_n), .sdram_cas_n(cas_n), .sdram_we_n(we_n),
        .sdram_ba(ba), .sdram_a(a), .sdram_dqm(dqm), .sdram_dq_o(dq_o), .sdram_dq_oe(dq_oe), .sdram_dq_i(dq_i));
    sdram_model u_sdram (.clk(clk), .cs_n(cs_n), .ras_n(ras_n), .cas_n(cas_n), .we_n(we_n), .ba(ba), .a(a),
        .dqm(dqm), .dq_i(dq_o), .dq_o(dq_i));
endmodule

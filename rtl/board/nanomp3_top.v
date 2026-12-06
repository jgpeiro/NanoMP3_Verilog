// NanoMP3 top level for the Sipeed Tang Nano 20K (GW2AR-LV18QN88C8/I7).
// 27 MHz crystal -> rPLL -> 54 MHz system clock; audio master clocks from the MS5351 on pins 11/13;
// embedded 8 MB SDRAM on the O_sdram_* / IO_sdram_dq ports; pins in constr/tangnano20k.cst.
module nanomp3_top (
    input  wire        clk_27,
    input  wire        mclk_44,         // MS5351 CLK1, 22.5792 MHz
    input  wire        mclk_48,         // MS5351 CLK2, 24.576 MHz
    output wire        uart_tx,
    input  wire        uart_rx,
    input  wire        btn_s1,
    input  wire        btn_s2,
    output wire [5:0]  led_n,           // LEDs 0..5 (pins 15-20; the GPIO block can also take a KY-040
                                        // encoder on pins 18-20, which needs these as inputs)
    output wire        ws2812,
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
    output wire        hp_bck,
    output wire        hp_ws,
    output wire        hp_din,
    output wire        pa_en,
    // embedded SDRAM (fixed internal connections, no LOC constraints)
    output wire        O_sdram_clk,
    output wire        O_sdram_cke,
    output wire        O_sdram_cs_n,
    output wire        O_sdram_cas_n,
    output wire        O_sdram_ras_n,
    output wire        O_sdram_wen_n,
    output wire [3:0]  O_sdram_dqm,
    output wire [10:0] O_sdram_addr,
    output wire [1:0]  O_sdram_ba,
    inout  wire [31:0] IO_sdram_dq
);
    // ------------------------------------------------------------ 54 MHz: 27 * 2 (VCO 864 MHz)
    wire clk, lock;
    rPLL #(
        .FCLKIN("27"), .IDIV_SEL(0), .FBDIV_SEL(1), .ODIV_SEL(16),
        .DYN_IDIV_SEL("false"), .DYN_FBDIV_SEL("false"), .DYN_ODIV_SEL("false"),
        .PSDA_SEL("0000"), .DYN_DA_EN("false"), .DUTYDA_SEL("1000"),
        .CLKOUT_FT_DIR(1'b1), .CLKOUTP_FT_DIR(1'b1), .CLKOUT_DLY_STEP(0), .CLKOUTP_DLY_STEP(0),
        .CLKFB_SEL("internal"), .CLKOUT_BYPASS("false"), .CLKOUTP_BYPASS("false"), .CLKOUTD_BYPASS("false"),
        .DYN_SDIV_SEL(2), .CLKOUTD_SRC("CLKOUT"), .CLKOUTD3_SRC("CLKOUT"), .DEVICE("GW2AR-18C")
    ) u_pll (
        .CLKOUT(clk), .LOCK(lock), .CLKOUTP(), .CLKOUTD(), .CLKOUTD3(), .RESET(1'b0), .RESET_P(1'b0),
        .CLKIN(clk_27), .CLKFB(1'b0), .FBDSEL(6'd0), .IDSEL(6'd0), .ODSEL(6'd0), .PSDA(4'd0), .DUTYDA(4'd0), .FDLY(4'd0)
    );

    // ------------------------------------------------------------ resets
    reg [15:0] por = 16'd0;
    reg        rst = 1'b1;
    always @(posedge clk) begin
        if (!lock) begin por <= 16'd0; rst <= 1'b1; end
        else if (por != 16'hFFFF) por <= por + 16'd1;
        else rst <= 1'b0;
    end

    // ------------------------------------------------------------ audio clock: pin 11, pin 13 or the system clock
    wire [1:0] aud_fam;
    reg  [1:0] fam_s1, fam_s2;               // the request crosses into the mux's own enable chains
    always @(posedge clk) begin fam_s1 <= aud_fam; fam_s2 <= fam_s1; end
    wire clk_aud_mux, clk_aud;
    clk_mux3 u_amux (.clk0(mclk_44), .clk1(mclk_48), .clk2(clk), .sel(fam_s2), .clk_out(clk_aud_mux));
    BUFG u_aud_bufg (.I(clk_aud_mux), .O(clk_aud));     // the muxed clock goes onto a global line
    reg [2:0] rst_aud_s = 3'b111;
    always @(posedge clk_aud) rst_aud_s <= {rst_aud_s[1:0], rst};
    wire rst_aud = rst_aud_s[2];

    // ------------------------------------------------------------ LEDs (no encoder in this build)
    wire [5:0] led_all;
    assign led_n = led_all;

    // ------------------------------------------------------------ SDRAM data bus
    wire [31:0] dq_o, dq_i;
    wire        dq_oe;
    assign IO_sdram_dq = dq_oe ? dq_o : 32'bz;
    assign dq_i = IO_sdram_dq;
    assign O_sdram_clk = ~clk;               // commands and data launched on the rising edge, sampled mid-cycle

    soc u_soc (
        .clk(clk), .rst(rst), .clk_aud(clk_aud), .rst_aud(rst_aud), .mclk44(mclk_44), .mclk48(mclk_48), .aud_fam(aud_fam),
        .uart_tx(uart_tx), .uart_rx(uart_rx),
        .btn_s1(btn_s1), .btn_s2(btn_s2), .enc_a(1'b1), .enc_b(1'b1), .enc_sw(1'b1),
        .led_n(led_all), .led_oe345(), .ws2812(ws2812),
        .lcd_clk(lcd_clk), .lcd_de(lcd_de), .lcd_hs(lcd_hs), .lcd_vs(lcd_vs), .lcd_r(lcd_r), .lcd_g(lcd_g), .lcd_b(lcd_b),
        .sd_sck(sd_sck), .sd_mosi(sd_mosi), .sd_miso(sd_miso), .sd_cs_n(sd_cs_n),
        .i2s_bck(hp_bck), .i2s_ws(hp_ws), .i2s_din(hp_din), .pa_en(pa_en),
        .sdram_cke(O_sdram_cke), .sdram_cs_n(O_sdram_cs_n), .sdram_ras_n(O_sdram_ras_n), .sdram_cas_n(O_sdram_cas_n),
        .sdram_we_n(O_sdram_wen_n), .sdram_ba(O_sdram_ba), .sdram_a(O_sdram_addr), .sdram_dqm(O_sdram_dqm),
        .sdram_dq_o(dq_o), .sdram_dq_oe(dq_oe), .sdram_dq_i(dq_i)
    );
endmodule

// GPIO: debounced keys with press/release/long-press events, KY-040 quadrature decoder,
// LEDs (active low on the pins) and a WS2812 driver.
// 0x00 KEYS [2:0] levels (S1, S2, encoder switch)   0x04 KEY_EV [2:0] press [10:8] release [18:16] long (W1C)
// 0x08 ENC signed 8-bit detent count (read clears)   0x0C LED [5:0]   0x10 RGB [23:0] GRB (write sends)
// 0x14 CFG [0] encoder present (LED 3-5 pins are inputs), [15:8] long-press time in 10 ms units
module gpio #(parameter integer CLK_HZ = 54000000) (
    input  wire        clk,
    input  wire        rst,
    input  wire        valid,
    input  wire [7:0]  addr,
    input  wire [31:0] wdata,
    input  wire [3:0]  wstrb,
    output reg         ready,
    output reg  [31:0] rdata,
    input  wire [2:0]  key_in,          // S1, S2 (active high), encoder switch (active low on the pin)
    input  wire        enc_a, enc_b,
    output wire [5:0]  led_n,
    output wire        led_oe345,       // drive LED 3..5 pins (no encoder)
    output reg         ws2812,
    output wire        irq
);
    localparam integer MS = CLK_HZ / 1000;          // keys are sampled once per millisecond

    reg [5:0]  led;
    reg [7:0]  cfg_long;
    reg        cfg_enc;
    assign led_n = ~led;
    assign led_oe345 = !cfg_enc;

    // ---------------- keys
    reg [2:0]  s1, s2, lvl;
    reg [2:0]  dcnt [0:2];                         // 5 equal samples = 5 ms stable
    reg [7:0]  hold [0:2];                         // 10 ms units
    reg [2:0]  ev_press, ev_rel, ev_long, longd;
    reg [15:0] pre;                                // 1 ms prescaler
    reg [3:0]  ms10;
    wire       tick = pre == 16'd0;
    wire [2:0] kin = {~key_in[2] & cfg_enc, key_in[1:0]};    // no encoder: those pins drive LEDs
    assign irq = |{ev_press, ev_rel, ev_long};
    integer i;

    // ---------------- encoder
    reg [2:0]  ea, eb;
    reg [1:0]  qs;
    reg signed [7:0] enc;
    reg signed [2:0] sub;
    wire [1:0] q = {ea[2], eb[2]};

    // ---------------- WS2812: 68 clocks per bit at 54 MHz (1.25 us)
    localparam integer TBIT = CLK_HZ / 800000, T0H = CLK_HZ / 2857143, T1H = CLK_HZ / 1428571;
    reg [23:0] wsh;
    reg [4:0]  wbits;
    reg [15:0] wcnt;
    reg        wbusy;

    wire go = valid && !ready;
    always @(posedge clk) begin
        ready <= 1'b0;
        s1 <= kin; s2 <= s1;
        ea <= {ea[1:0], enc_a}; eb <= {eb[1:0], enc_b};
        if (rst) begin
            led <= 6'd0; cfg_long <= 8'd60; cfg_enc <= 1'b0; lvl <= 3'd0;
            ev_press <= 3'd0; ev_rel <= 3'd0; ev_long <= 3'd0; longd <= 3'd0;
            for (i = 0; i < 3; i = i + 1) begin dcnt[i] <= 3'd0; hold[i] <= 8'd0; end
            qs <= 2'b11; enc <= 8'sd0; sub <= 3'sd0; pre <= 16'd0; ms10 <= 4'd0;
            ws2812 <= 1'b0; wbusy <= 1'b0;
        end else begin
            pre <= (pre == MS - 1) ? 16'd0 : pre + 16'd1;
            if (tick) ms10 <= (ms10 == 4'd9) ? 4'd0 : ms10 + 4'd1;
            if (tick) for (i = 0; i < 3; i = i + 1) begin
                if (s2[i] == lvl[i]) dcnt[i] <= 3'd0;
                else if (dcnt[i] == 3'd4) begin
                    dcnt[i] <= 3'd0; lvl[i] <= s2[i];
                    if (s2[i]) ev_press[i] <= 1'b1; else ev_rel[i] <= 1'b1;
                    hold[i] <= 8'd0; longd[i] <= 1'b0;
                end else dcnt[i] <= dcnt[i] + 3'd1;
                if (lvl[i] && ms10 == 4'd0 && !longd[i]) begin
                    hold[i] <= hold[i] + 8'd1;
                    if (hold[i] == cfg_long) begin ev_long[i] <= 1'b1; longd[i] <= 1'b1; end
                end
            end
            // quadrature: count transitions in Gray order, one detent = 4 transitions
            if (cfg_enc && q != qs) begin
                qs <= q;
                if ((qs == 2'b00 && q == 2'b01) || (qs == 2'b01 && q == 2'b11) || (qs == 2'b11 && q == 2'b10) || (qs == 2'b10 && q == 2'b00))
                    sub <= sub + 3'sd1;
                else sub <= sub - 3'sd1;
                if (q == 2'b11) begin
                    if (sub >= 3'sd2) enc <= enc + 8'sd1;
                    else if (sub <= -3'sd2) enc <= enc - 8'sd1;
                    sub <= 3'sd0;
                end
            end
            // WS2812
            if (wbusy) begin
                wcnt <= wcnt + 16'd1;
                if (wbits != 5'd0) begin
                    ws2812 <= wcnt < (wsh[23] ? T1H : T0H);
                    if (wcnt == TBIT - 1) begin wcnt <= 16'd0; wsh <= {wsh[22:0], 1'b0}; wbits <= wbits - 5'd1; end
                end else begin
                    ws2812 <= 1'b0;
                    if (wcnt == 16'd4000) wbusy <= 1'b0;   // reset > 50 us
                end
            end
            if (go) begin
                ready <= 1'b1;
                case (addr[4:2])
                3'd0: rdata <= {29'd0, lvl};
                3'd1: begin rdata <= {13'd0, ev_long, 5'd0, ev_rel, 5'd0, ev_press};
                            if (|wstrb) begin ev_press <= ev_press & ~wdata[2:0]; ev_rel <= ev_rel & ~wdata[10:8];
                                              ev_long <= ev_long & ~wdata[18:16]; end end
                3'd2: begin rdata <= {{24{enc[7]}}, enc}; enc <= 8'sd0; end
                3'd3: begin rdata <= {26'd0, led}; if (|wstrb) led <= wdata[5:0]; end
                3'd4: begin rdata <= {8'd0, wsh};
                            if (|wstrb && !wbusy) begin wsh <= wdata[23:0]; wbits <= 5'd24; wcnt <= 16'd0; wbusy <= 1'b1; end end
                3'd5: begin rdata <= {16'd0, cfg_long, 7'd0, cfg_enc};
                            if (|wstrb) begin cfg_enc <= wdata[0]; cfg_long <= wdata[15:8]; end end
                default: rdata <= 32'd0;
                endcase
            end
        end
    end
endmodule

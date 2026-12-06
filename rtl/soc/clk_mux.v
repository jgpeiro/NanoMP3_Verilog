// Glitch-free clock multiplexer for three clocks (classic two-flop enable chain per input).
// sel may change at any time; the output stops low on the old clock before the new one starts.
module clk_mux3 (
    input  wire       clk0,
    input  wire       clk1,
    input  wire       clk2,
    input  wire [1:0] sel,
    output wire       clk_out
);
    reg [1:0] e0 = 2'b00, e1 = 2'b00, e2 = 2'b00;
    wire w0 = sel == 2'd0 && !e1[1] && !e2[1];
    wire w1 = sel == 2'd1 && !e0[1] && !e2[1];
    wire w2 = sel == 2'd2 && !e0[1] && !e1[1];
    always @(posedge clk0) e0[0] <= w0;
    always @(negedge clk0) e0[1] <= e0[0];
    always @(posedge clk1) e1[0] <= w1;
    always @(negedge clk1) e1[1] <= e1[0];
    always @(posedge clk2) e2[0] <= w2;
    always @(negedge clk2) e2[1] <= e2[0];
    assign clk_out = (clk0 & e0[1]) | (clk1 & e1[1]) | (clk2 & e2[1]);
endmodule

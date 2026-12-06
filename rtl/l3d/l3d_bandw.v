// Band walker: follows a table of band entries (END_LINE[9:0], WIN[WINB+1:WINB]) while the caller
// steps through lines L = 0, 1, 2 ... in Huffman order, and gives the spectral RAM address of each
// line in subband order. Long bands (WIN = 3) map L to L; short-block windows map frequency f of
// window w to 18*(f/6) + 6*w + f%6, with f counted from the start of the scalefactor band
// (the band start of window 0 divided by 3).
// Entries are read through a RAM port with one clock of latency. After start, ready rises after
// three clocks; step may then be asserted once per clock at most, with L increasing by one.
module l3d_bandw #(parameter WINB = 20) (
    input  wire        clk,
    input  wire        start,
    output wire [5:0]  raddr,       // entry index to read (RAM with registered output)
    output wire        re,
    input  wire [63:0] rdata,
    output wire        ready,
    input  wire        step,
    input  wire [9:0]  L,
    output wire [63:0] ent,         // entry of line L (valid in the step clock)
    output wire [9:0]  addr,        // subband-order address of line L
    output wire [1:0]  win
);
    reg [63:0] cur_w, nxt_w;
    reg [9:0]  cur_start;
    reg [4:0]  fq0, nfq0, fq;       // f / 6
    reg [2:0]  fr0, nfr0, fr;       // f % 6
    reg [1:0]  st;                  // start sequence
    reg        rd_pend;             // a read issued last clock (nxt arrives now)
    reg        rdy;
    assign ready = rdy && !start;
    reg [5:0]  ridx;                // index of the entry held in nxt_w

    wire [9:0] cur_end = cur_w[9:0];
    wire adv = L >= cur_end;
    assign ent = adv ? nxt_w : cur_w;
    assign win = ent[WINB+1:WINB];
    wire [4:0] lq = adv ? (win == 2'd0 ? nfq0 : fq0) : fq;
    wire [2:0] lr = adv ? (win == 2'd0 ? nfr0 : fr0) : fr;
    assign addr = (win == 2'd3) ? L : ({lq, 4'b0} + {lq, 1'b0} + {6'd0, win, 2'b0} + {6'd0, win, 1'b0} + {7'd0, lr});
    assign re = 1'b1;
    assign raddr = start ? 6'd0 : (st == 2'd1 ? 6'd1 : ((step && adv && rdy) ? ridx + 6'd1 : ridx));

    // f0 of the next entry = (its start) / 3 = cur_end / 3, then divided by 6
    wire [19:0] d3 = cur_end * 10'd683;
    wire [8:0]  f0 = d3[19:11];
    wire [17:0] d6 = f0 * 9'd171;
    wire [4:0]  f0q = d6[14:10];
    wire [8:0]  f0r9 = f0 - ({4'd0, f0q} * 9'd6);

    always @(posedge clk) begin
        rd_pend <= 1'b0;
        if (start) begin
            st <= 2'd1; rdy <= 1'b0; ridx <= 6'd1;
            fq0 <= 5'd0; fr0 <= 3'd0; fq <= 5'd0; fr <= 3'd0; cur_start <= 10'd0;
        end else if (st == 2'd1) begin
            cur_w <= rdata; st <= 2'd2;               // entry 0
        end else if (st == 2'd2) begin
            nxt_w <= rdata; nfq0 <= f0q; nfr0 <= f0r9[2:0];   // entry 1
            st <= 2'd0; rdy <= 1'b1;
        end else begin
            if (rd_pend) begin
                nxt_w <= rdata; nfq0 <= f0q; nfr0 <= f0r9[2:0];
            end
            if (step) begin
                if (adv) begin
                    cur_w <= nxt_w; cur_start <= cur_end;
                    if (win == 2'd0) begin fq0 <= nfq0; fr0 <= nfr0; end
                    ridx <= ridx + 6'd1;
                    rd_pend <= 1'b1;
                end
                if (lr == 3'd5) begin fr <= 3'd0; fq <= lq + 5'd1; end
                else begin fr <= lr + 3'd1; fq <= lq; end
            end
        end
    end
endmodule

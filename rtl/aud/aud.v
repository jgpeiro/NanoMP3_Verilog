// Audio output: dual-clock PCM FIFO (clk_sys -> clk_aud), volume with ramps, mute, mono mix,
// and the I2S / left-justified / right-justified serializer with BCK = 64 fs.
// Registers (clk_sys): see the design document, Table 18.
//  0x00 CTRL [0] RUN [1] FLUSH (W1) [2] PA_EN [3] MUTE [4] MONO [5] W24 [7:6] FMT [9:8] FAM [15:10] D/2 [16] SRC
//  0x04 VOL [15:0] left, [31:16] right (Q1.15)    0x08 LEVEL    0x0C SAMPLES    0x10 PEAK (read clears)
//  0x14 UNDERRUN    0x18 NCO    0x1C STATUS    0x20 PCM_W    0x24 LOW_TH    0x28 SKIP
module aud (
    input  wire        clk,             // clk_sys
    input  wire        rst,
    input  wire        valid,
    input  wire [7:0]  addr,
    input  wire [31:0] wdata,
    input  wire [3:0]  wstrb,
    output reg         ready,
    output reg  [31:0] rdata,
    input  wire        l3d_wr,
    input  wire [31:0] l3d_data,        // {L, R}
    output wire [10:0] free,
    output wire        irq,
    output wire [1:0]  fam,             // clock source request for the mux in the top level
    output wire        pa_en,
    input  wire        clk_aud,
    input  wire        rst_aud,
    output reg         bck,
    output reg         ws,
    output reg         din
);
    // ------------------------------------------------------------ registers (clk_sys)
    reg  [31:0] ctrl, vol, nco, low_th_r;
    reg  [15:0] skip, peak_l, peak_r;
    reg  [15:0] underruns;
    reg         urun;
    reg  [2:0]  urun_s;
    assign fam = ctrl[9:8];
    assign pa_en = ctrl[2];

    // ------------------------------------------------------------ FIFO
    reg  [31:0] mem [0:1023];
    reg  [10:0] wp, wpg, rp, rpg;
    reg  [10:0] rpg_s1, rpg_s2, wpg_s1, wpg_s2;
    function [10:0] g2b; input [10:0] g; integer i; begin
        g2b[10] = g[10]; for (i = 9; i >= 0; i = i - 1) g2b[i] = g2b[i + 1] ^ g[i]; end endfunction
    wire [10:0] rp_sys = g2b(rpg_s2);
    wire [10:0] level = wp - rp_sys;
    assign free = 11'd1024 - level;
    assign irq = ctrl[0] && (level < low_th_r[10:0]);
    wire        cpu_w = valid && !ready && addr == 8'h20 && |wstrb && ctrl[16];
    wire        push_in = ctrl[16] ? cpu_w : l3d_wr;
    wire [31:0] push_d = ctrl[16] ? wdata : l3d_data;
    wire        push = push_in && skip == 16'd0 && level != 11'd1024;
    wire signed [15:0] pl = push_d[31:16], pr = push_d[15:0];
    wire [15:0] al = pl[15] ? -pl : pl, ar = pr[15] ? -pr : pr;

    wire go = valid && !ready;
    always @(posedge clk) begin
        ready <= 1'b0;
        rpg_s1 <= rpg; rpg_s2 <= rpg_s1;
        if (rst) begin
            ctrl <= {16'd0, 6'd4, 2'd0, 8'd0}; vol <= 32'h4000_4000; nco <= 32'd0; low_th_r <= 32'd128;
            skip <= 16'd0; peak_l <= 16'd0; peak_r <= 16'd0; underruns <= 16'd0;
            wp <= 11'd0; wpg <= 11'd0;
        end else begin
            if (push) begin
                mem[wp[9:0]] <= push_d; wp <= wp + 11'd1; wpg <= (wp + 11'd1) ^ ((wp + 11'd1) >> 1);
                if (al > peak_l) peak_l <= al;
                if (ar > peak_r) peak_r <= ar;
            end else if (push_in && skip != 16'd0) skip <= skip - 16'd1;
            if (urun_s[2] != urun_s[1] && underruns != 16'hFFFF) underruns <= underruns + 16'd1;
            if (go) begin
                ready <= 1'b1;
                case (addr[5:2])
                4'h0: begin rdata <= ctrl; if (|wstrb) begin
                          ctrl <= wdata & ~32'd2;
                          if (wdata[1]) begin wp <= rp_sys; wpg <= rpg_s2; end
                      end end
                4'h1: begin rdata <= vol; if (|wstrb) vol <= wdata; end
                4'h2: rdata <= {21'd0, level};
                4'h3: rdata <= 32'd0;                               // SAMPLES: not implemented
                4'h4: begin rdata <= {peak_r, peak_l}; peak_l <= 16'd0; peak_r <= 16'd0; end
                4'h5: begin rdata <= {16'd0, underruns}; if (|wstrb) underruns <= 16'd0; end
                4'h6: begin rdata <= nco; if (|wstrb) nco <= wdata; end
                4'h7: rdata <= {28'd0, level == 11'd0, ctrl[3], 2'b00};
                4'h8: rdata <= 32'd0;
                4'h9: begin rdata <= low_th_r; if (|wstrb) low_th_r <= wdata; end
                4'hA: begin rdata <= {16'd0, skip}; if (|wstrb) skip <= wdata[15:0]; end
                default: rdata <= 32'd0;
                endcase
            end
        end
    end

    // ------------------------------------------------------------ clk_aud domain
    reg  [31:0] c1, c2, v1, v2, n1, n2;      // synchronised configuration (quasi-static)
    always @(posedge clk_aud) begin c1 <= ctrl; c2 <= c1; v1 <= vol; v2 <= v1; n1 <= nco; n2 <= n1; end
    always @(posedge clk_aud) begin wpg_s1 <= wpg; wpg_s2 <= wpg_s1; end
    wire        run = c2[0], mute = c2[3], mono = c2[4], w24 = c2[5];
    wire [1:0]  fmt = c2[7:6];
    wire [5:0]  half = c2[15:10];             // BCK half period in clk_aud cycles (D/2)
    wire        ncomode = c2[9:8] == 2'd2;
    wire [10:0] wp_aud = g2b(wpg_s2);

    reg  [5:0]  hcnt;
    reg  [32:0] acc;
    reg  [5:0]  b;                             // bit of the 64-bit frame
    reg  [31:0] cur;                           // {L, R} after volume
    reg  [15:0] gl, gr;                        // applied gains
    reg  [31:0] rd_q;
    always @(posedge clk) urun_s <= {urun_s[1:0], urun};
    wire        tick = ncomode ? acc[32] : (hcnt == 6'd0);

    function signed [15:0] scale;
        input signed [15:0] x; input [15:0] g;
        reg signed [32:0] p;
        begin
            p = x * $signed({1'b0, g});
            p = p >>> 15;
            scale = (p > 33'sd32767) ? 16'sd32767 : ((p < -33'sd32768) ? -16'sd32768 : p[15:0]);
        end
    endfunction
    wire signed [15:0] sl = rd_q[31:16], sr = rd_q[15:0];
    wire signed [16:0] mix = {sl[15], sl} + {sr[15], sr};
    wire signed [15:0] ml = mono ? mix[16:1] : sl, mr = mono ? mix[16:1] : sr;
    wire [15:0] tl = mute ? 16'd0 : v2[15:0], tr = mute ? 16'd0 : v2[31:16];

    // data bit for frame position b (bit b is sent during BCK cycle b)
    wire [5:0]  bs = b[4:0];
    wire [15:0] smp = b[5] ? cur[15:0] : cur[31:16];
    reg         dbit;
    always @(*) begin
        case (fmt)
        2'd0: dbit = (bs >= 6'd1 && bs <= 6'd16) ? smp[16 - bs] : 1'b0;                        // I2S
        2'd1: dbit = (bs <= 6'd15) ? smp[15 - bs] : 1'b0;                                       // left-justified
        default: dbit = w24 ? ((bs >= 6'd8 && bs <= 6'd23) ? smp[23 - bs] : 1'b0)                // right-justified 24
                            : ((bs >= 6'd16) ? smp[31 - bs] : 1'b0);                            // right-justified 16
        endcase
    end

    always @(posedge clk_aud) begin
        if (rst_aud) begin
            rp <= 11'd0; rpg <= 11'd0; hcnt <= 6'd0; acc <= 33'd0; bck <= 1'b0; ws <= 1'b0; din <= 1'b0;
            b <= 6'd63; cur <= 32'd0; gl <= 16'd0; gr <= 16'd0; urun <= 1'b0;
        end else begin
            rd_q <= mem[rp[9:0]];
            if (ncomode) acc <= {1'b0, acc[31:0]} + {1'b0, n2};
            else hcnt <= (hcnt == 6'd0) ? half - 6'd1 : hcnt - 6'd1;
            if (!run) begin bck <= 1'b0; ws <= 1'b0; din <= 1'b0; b <= 6'd63; end
            else if (tick) begin
                bck <= ~bck;
                if (bck) begin                       // falling edge: next bit
                    b <= b + 6'd1;
                    if (b == 6'd63) begin            // new frame
                        if (rp != wp_aud) begin
                            cur <= {scale(ml, gl), scale(mr, gr)};
                            rp <= rp + 11'd1; rpg <= (rp + 11'd1) ^ ((rp + 11'd1) >> 1);
                        end else begin cur <= 32'd0; urun <= ~urun; end
                        gl <= (gl < tl) ? ((tl - gl > 16'd32) ? gl + 16'd32 : tl) : ((gl - tl > 16'd32) ? gl - 16'd32 : tl);
                        gr <= (gr < tr) ? ((tr - gr > 16'd32) ? gr + 16'd32 : tr) : ((gr - tr > 16'd32) ? gr - 16'd32 : tr);
                    end
                end
            end
            // outputs change after the falling edge, with the bit counter
            if (run && tick && bck) begin
                ws <= (fmt == 2'd0) ? ((b + 6'd1) >= 6'd32) : ((b + 6'd1) < 6'd32);
            end
            din <= run ? dbit : 1'b0;
        end
    end
endmodule

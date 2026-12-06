// SYN: the synthesis engine of L3D. Turns a FULL spectral buffer into 576 stereo PCM pairs:
// IMDCT + windowing + overlap-add + frequency inversion for every subband (in place, port B of
// the spectral RAM), then the polyphase filterbank for the 18 time slots.
// One MAC (24 x 18 bits, 48-bit accumulation); arithmetic as in tools/model/l3model.c.
module l3d_syn (
    input  wire        clk,
    input  wire        rst,
    input  wire        start,            // buffer rbuf is FULL
    output reg         rbuf,
    input  wire [1:0]  bt0, bt1,         // meta of buffer rbuf
    input  wire        mix0, mix1, mono,
    output reg         done,             // pulse: buffer ~rbuf finished (rbuf already flipped)
    input  wire        flush,
    output wire        idle,
    output wire        stall,           // waiting for space in the PCM FIFO
    // spectral RAM port B
    output reg         sb_en,
    output reg         sb_we,
    output reg  [11:0] sb_addr,
    output reg  [23:0] sb_wdata,
    input  wire [23:0] sb_rdata,
    // PCM out
    output reg         pcm_wr,
    output reg  [31:0] pcm_data,         // {L, R}
    input  wire [10:0] pcm_free,
    output reg         sat_pulse
);
`include "l3d_consts.vh"

    // ------------------------------------------------------------ memories
    reg  [10:0] coef_addr;
    wire [17:0] coef_data;
    l3d_rom #(.AW(11), .DW(18), .INIT("coef_rom.hex")) u_coef (.clk(clk), .re(1'b1), .addr(coef_addr), .data(coef_data));

    reg         ov_we;
    reg  [10:0] ov_waddr, ov_raddr;
    reg  [23:0] ov_wdata;
    wire [23:0] ov_rdata;
    l3d_ram_sdp #(.AW(11), .DW(24)) u_ov (.clk(clk), .we(ov_we), .waddr(ov_waddr), .wdata(ov_wdata),
        .re(1'b1), .raddr(ov_raddr), .rdata(ov_rdata));

    reg         u_we, uf_we;
    reg  [9:0]  u_waddr, u_raddr, uf_addr;
    reg  [23:0] u_wdata;
    wire [23:0] u_rdata;
    l3d_ram_sdp #(.AW(10), .DW(24)) u_uram (.clk(clk), .we(u_we | uf_we), .waddr(uf_we ? uf_addr : u_waddr),
        .wdata(uf_we ? 24'd0 : u_wdata), .re(1'b1), .raddr(u_raddr), .rdata(u_rdata));
    reg         y_clr;

    reg signed [23:0] R [0:31];          // X (IMDCT inputs) or S (one time slot)
    reg signed [23:0] Z [0:17];          // distinct IMDCT outputs
    // windowed IMDCT outputs Y[0..35] in two distributed RAMs (Y[i] and Y[i + 18] are read together
    // by the overlap-add), with a written mask so that "clear" is one clock
    reg signed [23:0] Ylo [0:31], Yhi [0:31];
    reg [35:0] ym;
    reg signed [15:0] stage [0:31];      // left channel PCM of the current slot

    // ------------------------------------------------------------ MAC pipeline
    // issue (stage 0) -> operands (1) -> product (2) -> accumulate (3) -> result (4)
    localparam D_Z = 3'd0, D_Y = 3'd1, D_YADD = 3'd2, D_U = 3'd3, D_PCM = 3'd4;
    reg        i_v, i_first, i_last, i_au;      // issue: valid, first, last, a from U RAM
    reg [1:0]  i_sg;                            // 0: +, 1: -, 2: zero
    reg signed [23:0] i_a;
    reg [2:0]  i_dt;
    reg [9:0]  i_di;                            // destination index / U address
    reg        v1, f1, l1, au1; reg [1:0] sg1; reg signed [23:0] a1; reg [2:0] dt1; reg [9:0] di1;
    reg        v2, f2, l2; reg [2:0] dt2; reg [9:0] di2;
    reg signed [41:0] p2;
    reg        v3; reg [2:0] dt3; reg [9:0] di3;
    reg signed [47:0] acc;
    wire signed [23:0] aop = au1 ? $signed(u_rdata) : a1;
    wire signed [41:0] prod = aop * $signed(coef_data);

    function signed [23:0] sat24;
        input signed [48:0] v;
        sat24 = (v > 49'sd8388607) ? 24'sd8388607 : ((v < -49'sd8388607) ? -24'sd8388607 : v[23:0]);
    endfunction
    // one rounding unit: shift 21 for PCM, 16 for the windows, 17 for the IMDCT and the matrixing
    wire        dt_pcm = dt3 == D_PCM, dt_y = dt3 == D_Y || dt3 == D_YADD;
    wire signed [47:0] racc = acc + (dt_pcm ? 48'sd1048576 : (dt_y ? 48'sd32768 : 48'sd65536));
    wire signed [47:0] rr = dt_pcm ? (racc >>> 21) : (dt_y ? (racc >>> 16) : (racc >>> 17));
    wire        rsat = (rr > 48'sd8388607) || (rr < -48'sd8388607);
    wire signed [23:0] res = rsat ? (rr[47] ? -24'sd8388607 : 24'sd8388607) : rr[23:0];
    wire signed [15:0] res21 = (rr > 48'sd32767) ? 16'sd32767 : ((rr < -48'sd32768) ? -16'sd32768 : rr[15:0]);
    // Y access: the result stage writes Y[di3] (and reads it for YADD); S_WRITE reads Y[i], Y[i + 18]
    wire        y_wphase;                    // S_WRITE (assigned with the controller)
    wire [5:0]  y_wi;                        // i of S_WRITE
    wire [5:0]  yd = di3[5:0];
    wire        yd_hi = yd >= 6'd18;
    wire [4:0]  yd_i = yd_hi ? yd[4:0] - 5'd18 : yd[4:0];
    wire [4:0]  yr_i = y_wphase ? y_wi[4:0] : yd_i;
    wire signed [23:0] ylo_q = Ylo[yr_i], yhi_q = Yhi[yr_i];
    wire signed [23:0] yold = ym[yd] ? (yd_hi ? yhi_q : ylo_q) : 24'sd0;
    wire signed [23:0] y_i   = ym[y_wi] ? ylo_q : 24'sd0;
    wire signed [23:0] y_i18 = ym[y_wi + 6'd18] ? yhi_q : 24'sd0;
    wire signed [24:0] yadd = {yold[23], yold} + {res[23], res};
    wire signed [23:0] ynew = dt3 == D_YADD ? sat24({{24{yadd[24]}}, yadd}) : res;
    wire        y_we = v3 && dt_y;
    always @(posedge clk) if (y_we) begin
        if (yd_hi) Yhi[yd_i] <= ynew; else Ylo[yd_i] <= ynew;
    end

    reg        pch;                              // channel of the PCM results in flight
    reg        pmono;
    wire       pipe_empty = !i_v && !v1 && !v2 && !v3;

    always @(posedge clk) begin
        // stage 1
        v1 <= i_v; f1 <= i_first; l1 <= i_last; au1 <= i_au; sg1 <= i_sg; a1 <= i_a; dt1 <= i_dt; di1 <= i_di;
        // stage 2
        v2 <= v1; f2 <= f1; l2 <= v1 & l1; dt2 <= dt1; di2 <= di1;
        p2 <= (sg1 == 2'd2) ? 42'sd0 : ((sg1 == 2'd1) ? -prod : prod);
        // stage 3
        if (v2) acc <= f2 ? {{6{p2[41]}}, p2} : acc + {{6{p2[41]}}, p2};
        v3 <= v2 & l2; dt3 <= dt2; di3 <= di2;
        // stage 4: result
        u_we <= 1'b0; pcm_wr <= 1'b0; sat_pulse <= 1'b0;
        if (y_clr) ym <= 36'd0;
        else if (y_we) ym[yd] <= 1'b1;
        if (v3) begin
            case (dt3)
            D_Z: begin Z[di3[4:0]] <= res; sat_pulse <= rsat; end
            D_Y: sat_pulse <= rsat;
            D_YADD: ;
            D_U: begin u_we <= 1'b1; u_waddr <= di3; u_wdata <= res; sat_pulse <= rsat; end
            default: begin   // D_PCM
                if (pmono) begin pcm_wr <= 1'b1; pcm_data <= {res21, res21}; end
                else if (!pch) stage[di3[4:0]] <= res21;
                else begin pcm_wr <= 1'b1; pcm_data <= {stage[di3[4:0]], res21}; end
            end
            endcase
        end
    end

    // ------------------------------------------------------------ controller
    localparam S_IDLE = 4'd0, S_LOAD = 4'd1, S_IMLONG = 4'd2, S_IMSHORT = 4'd3, S_WIN = 4'd4,
               S_WRITE = 4'd5, S_PWAIT = 4'd6, S_PLOAD = 4'd7, S_MAT = 4'd8, S_PWIN = 4'd9,
               S_DRAIN = 4'd10, S_FLUSH = 4'd11, S_NEXT = 4'd12;
    reg [3:0]  st, after;                // after: state that follows S_DRAIN
    reg        ch;
    reg [4:0]  sb;
    reg [4:0]  s;                        // time slot 0..17
    reg [3:0]  slot;                     // newest synthesis slot
    reg [5:0]  k, u;                     // loop counters
    reg [1:0]  w;
    reg [5:0]  n;
    reg [11:0] fl;                       // flush counter
    reg        rd1, rd2;                 // spectral read issued 1 and 2 clocks ago
    reg [5:0]  rdk, rdk2;
    reg        ldone;
    reg        nchm;                     // granule is mono
    reg [6:0]  cosi;                     // m*(2k+1) mod 128
    wire [11:0] base = (rbuf ? 12'd2048 : 12'd0) + (ch ? 12'd576 : 12'd0);   // bit 11 selects the bank
    wire [1:0] cbt = ch ? bt1 : bt0;
    wire       cmix = ch ? mix1 : mix0;
    wire       is_short = (cbt == 2'd2) && !(cmix && sb < 5'd2);
    wire [1:0] wtype = (cbt == 2'd2) ? 2'd0 : cbt;
    wire [10:0] woff = wtype == 2'd0 ? OFF_WIN0 : (wtype == 2'd1 ? OFF_WIN1 : OFF_WIN3);
    wire [9:0] sb18 = {sb, 4'd0} + {4'd0, sb, 1'b0};
    assign idle = (st == S_IDLE) && pipe_empty;
    assign y_wphase = st == S_WRITE;
    assign y_wi = n - 6'd2;
    assign stall = (st == S_PWAIT) && pcm_free < 11'd32;

    // symmetric expansion of the distinct IMDCT outputs
    // long: i<9: Z[i]; 9..17: -Z[17-i]; 18..26: Z[i-9]; 27..35: Z[44-i]
    reg  [4:0] zl_idx; reg zl_neg;
    wire [5:0] zl44 = 6'd44 - n;
    always @(*) begin
        if (n < 6'd9) begin zl_idx = n[4:0]; zl_neg = 1'b0; end
        else if (n < 6'd18) begin zl_idx = 5'd17 - n[4:0]; zl_neg = 1'b1; end
        else if (n < 6'd27) begin zl_idx = n[4:0] - 5'd9; zl_neg = 1'b0; end
        else begin zl_idx = zl44[4:0]; zl_neg = 1'b0; end
    end
    // short window w, i = 0..11 (in n): i<3: Z[6w+i]; 3..5: -Z[6w+5-i]; 6..8: Z[6w+i-3]; 9..11: Z[6w+14-i]
    reg  [4:0] zs_idx; reg zs_neg;
    always @(*) begin
        if (n < 6'd3) begin zs_idx = {2'd0, w, 1'b0} * 3 + n[4:0]; zs_neg = 1'b0; end
        else if (n < 6'd6) begin zs_idx = {2'd0, w, 1'b0} * 3 + 5'd5 - n[4:0]; zs_neg = 1'b1; end
        else if (n < 6'd9) begin zs_idx = {2'd0, w, 1'b0} * 3 + n[4:0] - 5'd3; zs_neg = 1'b0; end
        else begin zs_idx = {2'd0, w, 1'b0} * 3 + 5'd14 - n[4:0]; zs_neg = 1'b0; end
    end
    // V[n] of the standard from C[m]: p = 16 + n
    reg  [4:0] vm; reg [1:0] vsg;
    wire [5:0] vn = {1'b0, k[4:0]} + {u[0], 5'd0};   // n = j + 32 (i mod 2), j = k, i = u
    wire [6:0] vp = {1'b0, vn} + 7'd16;
    always @(*) begin
        if (vp < 7'd32) begin vm = vp[4:0]; vsg = 2'd0; end
        else if (vp == 7'd32) begin vm = 5'd0; vsg = 2'd2; end
        else if (vp <= 7'd64) begin vm = 7'd64 - vp; vsg = 2'd1; end
        else begin vm = vp - 7'd64; vsg = 2'd1; end
    end

    // one read port each for R and Z (distributed RAM)
    wire [4:0]  r_ra = (st == S_IMSHORT) ? {2'd0, w, 1'b0} * 3 + k[4:0] : k[4:0];
    wire signed [23:0] r_q = R[r_ra];
    wire signed [23:0] z_q = Z[is_short ? zs_idx : zl_idx];

    always @(posedge clk) begin
        i_v <= 1'b0;
        sb_en <= 1'b0; sb_we <= 1'b0;
        ov_we <= 1'b0;
        done <= 1'b0;
        rd1 <= 1'b0; rd2 <= rd1; rdk2 <= rdk;
        uf_we <= 1'b0; y_clr <= 1'b0;
        if (rd2) R[rdk2[4:0]] <= sb_rdata;
        if (rst) begin
            st <= S_FLUSH; fl <= 12'd0; rbuf <= 1'b0; slot <= 4'd0;
        end else case (st)
        S_IDLE:
            if (flush) begin st <= S_FLUSH; fl <= 12'd0; end
            else if (start) begin
                ch <= 1'b0; sb <= 5'd0; nchm <= mono; pmono <= mono;
                k <= 6'd0; st <= S_LOAD;
            end
        S_FLUSH: begin
            ov_we <= 1'b1; ov_waddr <= fl[10:0]; ov_wdata <= 24'd0;
            uf_we <= 1'b1; uf_addr <= fl[9:0];
            fl <= fl + 12'd1;
            if (fl == 12'd2047) begin st <= S_IDLE; slot <= 4'd0; end
        end
        // ---------------- IMDCT: load X[0..17]
        S_LOAD: begin
            sb_en <= 1'b1; sb_addr <= base + {2'd0, sb18} + {6'd0, k};
            rd1 <= 1'b1; rdk <= k;
            k <= k + 6'd1;
            if (k == 6'd17) begin
                k <= 6'd0; u <= 6'd0; w <= 2'd0;
                after <= is_short ? S_IMSHORT : S_IMLONG;
                st <= S_DRAIN;
            end
        end
        S_IMLONG: begin       // 18 outputs x 18 terms
            i_v <= 1'b1; i_first <= (k == 6'd0); i_last <= (k == 6'd17); i_au <= 1'b0; i_sg <= 2'd0;
            i_a <= r_q; i_dt <= D_Z; i_di <= {4'd0, u};
            coef_addr <= OFF_IM36 + {5'd0, u} * 11'd18 + {5'd0, k};
            if (k == 6'd17) begin
                k <= 6'd0; u <= u + 6'd1;
                if (u == 6'd17) begin n <= 6'd0; after <= S_WIN; st <= S_DRAIN; end
            end else k <= k + 6'd1;
        end
        S_IMSHORT: begin      // 3 windows x 6 outputs x 6 terms
            i_v <= 1'b1; i_first <= (k == 6'd0); i_last <= (k == 6'd5); i_au <= 1'b0; i_sg <= 2'd0;
            i_a <= r_q; i_dt <= D_Z; i_di <= {2'd0, w, 1'b0} * 3 + {4'd0, u};
            coef_addr <= OFF_IM12 + {5'd0, u} * 11'd6 + {5'd0, k};
            if (k == 6'd5) begin
                k <= 6'd0;
                if (u == 6'd5) begin
                    u <= 6'd0;
                    if (w == 2'd2) begin
                        w <= 2'd0; n <= 6'd0; after <= S_WIN; st <= S_DRAIN;
                        y_clr <= 1'b1;
                    end else w <= w + 2'd1;
                end else u <= u + 6'd1;
            end else k <= k + 6'd1;
        end
        S_WIN: begin
            i_v <= 1'b1; i_first <= 1'b1; i_last <= 1'b1; i_au <= 1'b0;
            if (!is_short) begin
                i_a <= z_q; i_sg <= {1'b0, zl_neg}; i_dt <= D_Y; i_di <= {4'd0, n};
                coef_addr <= woff + {5'd0, n};
                n <= n + 6'd1;
                if (n == 6'd35) begin n <= 6'd0; after <= S_WRITE; st <= S_DRAIN; end
            end else begin
                i_a <= z_q; i_sg <= {1'b0, zs_neg}; i_dt <= D_YADD;
                i_di <= {4'd0, n} + 10'd6 + {6'd0, w, 1'b0} * 3;
                coef_addr <= OFF_WINS + {5'd0, n};
                if (n == 6'd11) begin
                    n <= 6'd0;
                    if (w == 2'd2) begin after <= S_WRITE; st <= S_DRAIN; end
                    w <= w + 2'd1;
                end else n <= n + 6'd1;
            end
        end
        S_WRITE: begin        // n = 0..19: read overlap n (n < 18), write out n-2 (n >= 2)
            if (n < 6'd18) ov_raddr <= (ch ? 11'd576 : 11'd0) + {1'b0, sb18} + {5'd0, n};
            if (n >= 6'd2) begin : wr
                reg signed [24:0] o;
                reg signed [23:0] os;
                reg [5:0] i;
                i = n - 6'd2;
                o = {y_i[23], y_i} + {ov_rdata[23], ov_rdata};
                os = (o > 25'sd8388607) ? 24'sd8388607 : ((o < -25'sd8388607) ? -24'sd8388607 : o[23:0]);
                sb_en <= 1'b1; sb_we <= 1'b1;
                sb_addr <= base + {2'd0, sb18} + {6'd0, i};
                sb_wdata <= (sb[0] && i[0]) ? -os : os;
                ov_we <= 1'b1; ov_waddr <= (ch ? 11'd576 : 11'd0) + {1'b0, sb18} + {5'd0, i};
                ov_wdata <= y_i18;
            end
            n <= n + 6'd1;
            if (n == 6'd19) begin
                n <= 6'd0; k <= 6'd0;
                if (sb == 5'd31) begin
                    sb <= 5'd0;
                    if (ch == 1'b0 && !nchm) begin ch <= 1'b1; st <= S_LOAD; end
                    else begin ch <= 1'b0; s <= 5'd0; st <= S_PWAIT; end
                end else begin sb <= sb + 5'd1; st <= S_LOAD; end
            end
        end
        // ---------------- polyphase synthesis
        S_PWAIT:
            if (pcm_free >= 11'd32) begin
                slot <= slot + 4'd1; ch <= 1'b0; k <= 6'd0; st <= S_PLOAD;
            end
        S_PLOAD: begin
            sb_en <= 1'b1; sb_addr <= base + {k[4:0], 4'd0} + {6'd0, k[4:0], 1'b0} + {7'd0, s};
            rd1 <= 1'b1; rdk <= k;
            k <= k + 6'd1;
            if (k == 6'd31) begin k <= 6'd0; u <= 6'd0; cosi <= 7'd0; after <= S_MAT; st <= S_DRAIN; end
        end
        S_MAT: begin          // C[m] = sum_k S[k] cos(m(2k+1) pi/64); u = m
            i_v <= 1'b1; i_first <= (k == 6'd0); i_last <= (k == 6'd31); i_au <= 1'b0; i_sg <= 2'd0;
            i_a <= r_q; i_dt <= D_U; i_di <= {ch, slot, u[4:0]};
            coef_addr <= OFF_COS128 + {4'd0, cosi};
            if (k == 6'd31) begin
                k <= 6'd0; cosi <= {1'b0, u} + 7'd1;
                u <= u + 6'd1;
                if (u == 6'd31) begin u <= 6'd0; k <= 6'd0; pch <= ch; after <= S_PWIN; st <= S_DRAIN; end
            end else begin
                k <= k + 6'd1;
                cosi <= cosi + {u[5:0], 1'b0};
            end
        end
        S_PWIN: begin         // pcm[j] = sum_i D[32i + j] V_{t-i}[j + 32(i mod 2)]; j = k, i = u
            i_v <= 1'b1; i_first <= (u == 6'd0); i_last <= (u == 6'd15); i_au <= 1'b1; i_sg <= vsg;
            i_dt <= D_PCM; i_di <= {5'd0, k[4:0]};
            u_raddr <= {ch, slot - u[3:0], vm};
            coef_addr <= OFF_D + {2'd0, u[3:0], k[4:0]};
            if (u == 6'd15) begin
                u <= 6'd0; k <= k + 6'd1;
                if (k == 6'd31) begin
                    k <= 6'd0;
                    after <= (ch == 1'b0 && !nchm) ? S_PLOAD : S_NEXT;
                    st <= S_DRAIN;
                    if (ch == 1'b0 && !nchm) ch <= 1'b1;
                end
            end else u <= u + 6'd1;
        end
        S_NEXT: begin
            if (s == 5'd17) begin
                done <= 1'b1; rbuf <= ~rbuf; st <= S_IDLE;
            end else begin s <= s + 5'd1; st <= S_PWAIT; end
        end
        S_DRAIN:
            if (pipe_empty && !rd1 && !rd2 && !i_v) begin
                pch <= ch;
                st <= after;
            end
        default: st <= S_IDLE;
        endcase
    end
endmodule

// SPE: the spectral engine of L3D. Executes HUFF, STEREO, ALIAS, ZERO, COMMIT, MARK and FLUSH
// commands on the write buffer of the spectral RAM (port A). Arithmetic follows tools/model/l3model.c.
module l3d_spe (
    input  wire        clk,
    input  wire        rst,
    // command FIFO
    input  wire        cmd_valid,
    input  wire [31:0] cmd,
    output reg         cmd_pop,
    // descriptor RAM (read port, registered output)
    output wire [7:0]  desc_raddr,
    input  wire [31:0] desc_rdata,
    // stereo table RAMs (word 0 and word 1 of each entry)
    output wire [5:0]  st_raddr,
    input  wire [31:0] st_rdata0,
    input  wire [31:0] st_rdata1,
    // bit reader B
    output reg         br_load,
    output reg  [14:0] br_load_pos,
    output reg         br_consume,
    output reg  [5:0]  br_n,
    input  wire        br_ok,
    input  wire [31:0] br_peek,
    // spectral RAM port A
    output reg         sa_en,
    output reg         sa_we,
    output reg  [11:0] sa_addr,
    output reg  [23:0] sa_wdata,
    input  wire [23:0] sa_rdata,
    // buffers and SYN
    input  wire [1:0]  full,
    output reg         wbuf,
    output reg         commit,          // pulse: FULL[wbuf] <= 1 (wbuf before the flip)
    output reg  [1:0]  meta_bt0, meta_bt1,   // block types per channel of the current write buffer
    output reg         meta_mix0, meta_mix1,
    output reg         meta_mono,
    input  wire        syn_idle,
    output reg         flush_req,
    // status
    output wire        busy,
    output wire        stall,           // waiting for a free buffer or for SYN (FLUSH)
    output wire [3:0]  op,
    output reg  [7:0]  done_set,
    output wire [7:0]  err_set,
    output reg  [7:0]  mark_id,
    output reg         sat_pulse,
    output reg  [9:0]  nz00, nz01, nz02, nz03, nz10, nz11, nz12, nz13,
    // spectrum bins (latched bank) read port
    input  wire [4:0]  bins_raddr,
    output wire [31:0] bins_rdata,
    input  wire [4:0]  bins_raddr2,
    output wire [31:0] bins_rdata2,
    input  wire        bins_cpu          // the CPU reads BINS this cycle (shares the display's read port)
);
`include "huff_roots.vh"
`include "l3d_consts.vh"

    // ------------------------------------------------------------ command state
    localparam C_IDLE = 4'd0, C_DISP = 4'd1, C_DESC = 4'd2, C_HUFF = 4'd3, C_DRAIN = 4'd4,
               C_STEREO = 4'd5, C_ALIAS = 4'd6, C_ZERO = 4'd7, C_FLUSH = 4'd8, C_BINS = 4'd9, C_DONE = 4'd10;
    reg [3:0]  cs;
    reg [31:0] c;
    wire [3:0] c_op = c[31:28];
    wire [7:0] c_arg = c[23:16];
    wire       c_ch = c[2];
    wire [1:0] c_slot = c[1:0];
    assign busy = cs != C_IDLE;
    assign stall = cs == C_DISP || cs == C_FLUSH;
    assign op = busy ? c_op : 4'd0;

    // ------------------------------------------------------------ descriptor fields
    reg [31:0] d0, d1, d2;
    wire [1:0] d_bt = d0[31:30];
    wire       d_mix = d0[29];
    wire       d_c1t = d0[28];
    wire [4:0] d_t0 = d0[27:23], d_t1 = d0[22:18], d_t2 = d0[17:13];
    wire       d_ch = d0[12];
    wire [8:0] d_bv = d0[8:0];
    wire [9:0] d_reg1 = d1[9:0], d_reg2 = d1[25:16];
    reg        hch;                       // channel being decoded
    reg [3:0]  dstep;

    // ------------------------------------------------------------ band walkers
    reg        gw_start, sw_start;
    wire [5:0] gw_raddr, sw_raddr;
    wire       gw_ready, sw_ready;
    reg        gw_step, sw_step;
    reg  [9:0] gw_L, sw_L;
    wire [63:0] gw_ent, sw_ent;
    wire [9:0] gw_addr, sw_addr;
    wire [1:0] gw_win, sw_win;
    l3d_bandw #(.WINB(20)) u_gw (.clk(clk), .start(gw_start), .raddr(gw_raddr), .re(), .rdata({32'd0, desc_rdata}),
        .ready(gw_ready), .step(gw_step), .L(gw_L), .ent(gw_ent), .addr(gw_addr), .win(gw_win));
    l3d_bandw #(.WINB(12)) u_sw (.clk(clk), .start(sw_start), .raddr(sw_raddr), .re(), .rdata({st_rdata1, st_rdata0}),
        .ready(sw_ready), .step(sw_step), .L(sw_L), .ent(sw_ent), .addr(sw_addr), .win(sw_win));
    reg [7:0] desc_ra_seq;
    assign desc_raddr = (cs == C_DESC && dstep <= 4'd2) ? desc_ra_seq : {c_slot, 6'd0} + 8'd8 + {2'd0, gw_raddr};
    assign st_raddr = sw_raddr;

    // ------------------------------------------------------------ Huffman ROM
    wire [12:0] hrom_addr;
    wire [15:0] hrom_data;
    l3d_rom #(.AW(12), .DW(16), .INIT("huff_rom.hex")) u_hrom (.clk(clk), .re(1'b1), .addr(hrom_addr[11:0]), .data(hrom_data));

    // ------------------------------------------------------------ Huffman decoder
    localparam H_IDLE = 4'd0, H_PAIR = 4'd1, H_RA = 4'd2, H_RD = 4'd3, H_LX = 4'd4, H_LY = 4'd5,
               H_C1 = 4'd6, H_QS = 4'd7, H_QE = 4'd8, H_ZF = 4'd9, H_END = 4'd10, H_WAIT = 4'd11;
    reg [3:0]  hs;
    reg [9:0]  line;
    reg [12:0] node;
    reg [2:0]  nw;                         // node width 1..4
    reg        quad;
    reg [3:0]  xr_raw, yr_raw, qv;
    reg [3:0]  lb;
    reg signed [16:0] bits_left;
    reg [9:0]  big_end;
    reg [1:0]  qe;
    reg [3:0]  qsg;                        // sign of v,w,x,y
    reg  [2:0] herr;
    reg  [4:0] serr;
    assign err_set = {serr, herr};
    reg        em_valid;
    reg [9:0]  em_L;
    reg signed [14:0] em_is;

    assign hrom_addr = node + {9'd0, br_peek[31:28] >> (3'd4 - nw)};
    wire [4:0] tsel = line < d_reg1 ? d_t0 : (line < d_reg2 ? d_t1 : d_t2);
    wire [15:0] root_pair = huff_root({1'b0, tsel});
    wire [15:0] root_c1 = huff_root(d_c1t ? 6'd33 : 6'd32);

    // value with linbits and sign, from the bit window
    function [20:0] lin_val;   // {consumed[5:0], is[14:0] signed}
        input [3:0] raw; input [3:0] lbits; input [31:0] pk;
        reg [3:0] nl; reg [13:0] lv; reg [13:0] v; reg sg; reg [5:0] nb;
        begin
            nl = (lbits != 4'd0 && raw == 4'd15) ? lbits : 4'd0;
            lv = (nl == 4'd0) ? 14'd0 : pk[31:18] >> (5'd14 - nl);
            v = {10'd0, raw} + lv;
            sg = pk[5'd31 - nl];
            nb = {2'd0, nl} + ((raw != 4'd0) ? 6'd1 : 6'd0);
            lin_val = {nb, (raw != 4'd0 && sg) ? -{1'b0, v} : {1'b0, v}};
        end
    endfunction
    wire [20:0] lx = lin_val(xr_raw, lb, br_peek);
    wire [20:0] ly = lin_val(yr_raw, lb, br_peek);

    // count1 signs
    wire [2:0] nnz = {2'd0, qv[3]} + {2'd0, qv[2]} + {2'd0, qv[1]} + {2'd0, qv[0]};
    wire signed [16:0] bl_after = bits_left - $signed({14'd0, nnz});

    reg h_start, h_done;
    always @(posedge clk) begin
        em_valid <= 1'b0;
        h_done <= 1'b0;
        br_load <= 1'b0;
        br_consume <= 1'b0;
        br_n <= 6'd0;
        herr <= 3'd0;
        if (rst) begin
            hs <= H_IDLE;
        end else if (h_start) begin
            line <= 10'd0;
            big_end <= (d_bv > 9'd288) ? 10'd576 : {d_bv, 1'b0};
            if (d_bv > 9'd288) herr[1] <= 1'b1;
            bits_left <= $signed({2'd0, d2[30:16] - d2[14:0]});
            br_load <= 1'b1; br_load_pos <= d2[14:0];
            hs <= H_PAIR;
        end else case (hs)
        H_PAIR:
            if (gw_ready) begin
                if (line >= big_end) begin
                    if (bits_left < 0) herr[2] <= 1'b1;
                    hs <= H_C1;
                end else if (tsel == 5'd0) begin
                    xr_raw <= 4'd0; yr_raw <= 4'd0; lb <= 4'd0; hs <= H_LX;
                end else if (!root_pair[15]) begin
                    herr[0] <= 1'b1; hs <= H_ZF;
                end else begin
                    node <= root_pair[14:2]; nw <= {1'b0, root_pair[1:0]} + 3'd1; quad <= 1'b0;
                    lb <= huff_linbits(tsel); hs <= H_RA;
                end
            end
        H_RA:
            if (br_ok && !br_consume) hs <= H_RD;
        H_RD: begin
            if (hrom_data[15]) begin
                br_consume <= 1'b1; br_n <= {3'd0, hrom_data[14:12]};
                bits_left <= bits_left - $signed({14'd0, hrom_data[14:12]});
                if (quad) begin qv <= hrom_data[3:0]; hs <= H_QS; end
                else begin xr_raw <= hrom_data[7:4]; yr_raw <= hrom_data[3:0]; hs <= H_LX; end
            end else begin
                br_consume <= 1'b1; br_n <= {3'd0, nw};
                bits_left <= bits_left - $signed({14'd0, nw});
                node <= hrom_data[12:0]; nw <= {1'b0, hrom_data[14:13]} + 3'd1;
                hs <= H_RA;
            end
        end
        H_LX:
            if (br_ok && !br_consume) begin
                br_consume <= 1'b1; br_n <= lx[20:15];
                bits_left <= bits_left - $signed({11'd0, lx[20:15]});
                em_valid <= 1'b1; em_L <= line; em_is <= lx[14:0];
                line <= line + 10'd1; hs <= H_LY;
            end
        H_LY:
            if (br_ok && !br_consume) begin
                br_consume <= 1'b1; br_n <= ly[20:15];
                bits_left <= bits_left - $signed({11'd0, ly[20:15]});
                em_valid <= 1'b1; em_L <= line; em_is <= ly[14:0];
                line <= line + 10'd1; hs <= H_PAIR;
            end
        H_C1:
            if (line > 10'd572 || bits_left <= 0) hs <= H_ZF;
            else begin
                node <= root_c1[14:2]; nw <= {1'b0, root_c1[1:0]} + 3'd1; quad <= 1'b1; hs <= H_RA;
            end
        H_QS:
            if (br_ok && !br_consume) begin
                br_consume <= 1'b1; br_n <= {3'd0, nnz};
                bits_left <= bl_after;
                // sign bits are taken in order v, w, x, y from the window
                begin : signs
                    reg [3:0] s; reg [2:0] k;
                    k = 3'd0; s = 4'd0;
                    if (qv[3]) begin s[3] = br_peek[31]; k = k + 3'd1; end
                    if (qv[2]) begin s[2] = br_peek[5'd31 - k]; k = k + 3'd1; end
                    if (qv[1]) begin s[1] = br_peek[5'd31 - k]; k = k + 3'd1; end
                    if (qv[0]) begin s[0] = br_peek[5'd31 - k]; end
                    qsg <= s;
                end
                qe <= 2'd0;
                hs <= (bl_after < 0) ? H_ZF : H_QE;
            end
        H_QE: begin
            em_valid <= 1'b1; em_L <= line;
            em_is <= !qv[3 - qe] ? 15'sd0 : (qsg[3 - qe] ? -15'sd1 : 15'sd1);
            line <= line + 10'd1;
            qe <= qe + 2'd1;
            if (qe == 2'd3) hs <= H_C1;
        end
        H_ZF:
            if (line == 10'd576) hs <= H_END;
            else begin
                em_valid <= 1'b1; em_L <= line; em_is <= 15'sd0; line <= line + 10'd1;
            end
        H_END: begin h_done <= 1'b1; hs <= H_IDLE; end
        default: hs <= hs;
        endcase
    end

    // ------------------------------------------------------------ requantizer pipeline
    // R0: band walker + ROM addresses
    wire [13:0] em_abs = em_is[14] ? -em_is[13:0] : em_is[13:0];
    wire        em_big = em_abs >= 14'd1024;
    wire [2:0]  em_k = em_abs[13] ? 3'd5 : (em_abs[12] ? 3'd4 : (em_abs[11] ? 3'd3 : 3'd2));
    wire [13:0] em_m = em_abs >> em_k;
    wire [9:0]  p43_a = em_big ? em_m[9:0] : em_abs[9:0];
    wire [9:0]  p43_b = em_m[9:0] + 10'd1;
    wire [21:0] p43_da, p43_db;
    l3d_rom2 #(.AW(10), .DW(22), .INIT("pow43_rom.hex")) u_p43 (.clk(clk), .re(1'b1),
        .addr_a(p43_a), .addr_b(p43_b), .data_a(p43_da), .data_b(p43_db));

    always @(*) begin
        gw_step = em_valid;
        gw_L = em_L;
        sw_step = (cs == C_STEREO) && (sstep == 5'd0) && c_arg[1] && sw_ready;
        sw_L = sidx;
    end

    reg        r1_v, r1_big, r1_sg, r1_z;
    reg [2:0]  r1_k;
    reg [4:0]  r1_frac;
    reg signed [9:0] r1_q;
    reg [9:0]  r1_addr, r1_L;
    reg [1:0]  r1_win;
    reg [4:0]  r1_bin;
    always @(posedge clk) begin
        r1_v <= em_valid;
        r1_big <= em_big; r1_sg <= em_is[14]; r1_z <= (em_is == 15'sd0);
        r1_k <= em_big ? em_k : 3'd0;
        r1_frac <= em_abs[4:0] & ((5'd1 << em_k) - 5'd1);
        r1_q <= gw_ent[19:10];
        r1_addr <= gw_addr; r1_L <= em_L; r1_win <= gw_win; r1_bin <= gw_ent[26:22];
    end

    // R1: interpolation, exponent split
    wire [16:0] m1 = p43_da[16:0], m2 = p43_db[16:0];
    wire [4:0]  e1 = p43_da[21:17], e2 = p43_db[21:17];
    wire [16:0] tal = m1 >> (e2 - e1);
    wire [16:0] dlt = m2 - tal;
    wire [21:0] dfr = dlt * r1_frac;
    wire [21:0] dfr_r = (dfr + (22'd1 << (r1_k - 3'd1))) >> r1_k;
    wire [16:0] mi = tal + dfr_r[16:0];
    wire [16:0] r1_M = r1_big ? mi : m1;
    wire [4:0]  r1_E = r1_big ? e2 : e1;
    wire signed [12:0] tq = $signed({{3{r1_q[9]}}, r1_q}) * 3 + $signed({6'd0, r1_k, 4'd0});
    wire [12:0] tu = tq + 13'sd1536;                 // 0 .. 3149
    wire [24:0] tdiv = tu * 12'd2731;
    wire [8:0]  a12u = tdiv[23:15];                  // floor(tu / 12)
    wire [3:0]  bb = tu - a12u * 4'd12;
    wire signed [9:0] a12 = $signed({1'b0, a12u}) - 10'sd128;
    wire signed [9:0] sh1 = 10'sd12 - $signed({5'd0, r1_E}) - a12;

    reg        r2_v, r2_sg, r2_z;
    reg [16:0] r2_M;
    reg [3:0]  r2_b;
    reg signed [9:0] r2_sh;
    reg [9:0]  r2_addr, r2_L;
    reg [1:0]  r2_win;
    reg [4:0]  r2_bin;
    always @(posedge clk) begin
        r2_v <= r1_v; r2_sg <= r1_sg; r2_z <= r1_z;
        r2_M <= r1_M; r2_b <= bb; r2_sh <= sh1;
        r2_addr <= r1_addr; r2_L <= r1_L; r2_win <= r1_win; r2_bin <= r1_bin;
    end

    // R2: multiply by 2^(b/12)
    wire [17:0] fb = f12(r2_b);
    reg        r3_v, r3_sg, r3_z;
    reg [34:0] r3_p;
    reg signed [9:0] r3_sh;
    reg [9:0]  r3_addr, r3_L;
    reg [1:0]  r3_win;
    reg [4:0]  r3_bin;
    always @(posedge clk) begin
        r3_v <= r2_v; r3_sg <= r2_sg; r3_z <= r2_z;
        r3_p <= r2_M * fb[16:0];
        r3_sh <= r2_sh;
        r3_addr <= r2_addr; r3_L <= r2_L; r3_win <= r2_win; r3_bin <= r2_bin;
    end

    // R3: shift, round, saturate, write
    wire [5:0]  shc = (r3_sh >= 10'sd40) ? 6'd40 : r3_sh[5:0];
    wire [35:0] r3_rnd = ({1'b0, r3_p} + (36'd1 << (shc - 6'd1))) >> shc;
    wire        r3_satv = (r3_sh <= 10'sd0) || (r3_rnd > 36'd8388607);
    wire [22:0] r3_mag = r3_z ? 23'd0 : (r3_sh >= 10'sd40 ? 23'd0 : (r3_satv ? 23'd8388607 : r3_rnd[22:0]));
    wire [23:0] r3_xr = r3_sg ? -{1'b0, r3_mag} : {1'b0, r3_mag};
    wire        r3_sat = r3_v && !r3_z && r3_sh < 10'sd40 && r3_satv;

    // ------------------------------------------------------------ spectrum bins (two banks)
    // distributed RAM: one write port (accumulate or clear), one read port for the accumulation and
    // one shared by the display and the CPU (a CPU read steals the display's port for one clock)
    reg [23:0] binacc [0:63];                // saturating 24-bit sums
    reg        bank;
`ifndef SYNTHESIS
    integer bi;
    initial for (bi = 0; bi < 64; bi = bi + 1) binacc[bi] = 24'd0;
`endif
    wire [4:0]  bins_ra = bins_cpu ? bins_raddr : bins_raddr2;
    assign bins_rdata = {8'd0, binacc[{~bank, bins_ra}]};
    assign bins_rdata2 = bins_rdata;
    wire [23:0] bin_old = binacc[{bank, r3_bin}];
    wire [24:0] bin_sum = {1'b0, bin_old} + {2'd0, r3_mag};
    reg  [5:0]  bclr;
    wire        bin_we = r3_v || cs == C_BINS;
    wire [5:0]  bin_wa = r3_v ? {bank, r3_bin} : {bank, bclr[4:0]};
    wire [23:0] bin_wd = !r3_v ? 24'd0 : (bin_sum[24] ? 24'hffffff : bin_sum[23:0]);
    always @(posedge clk) if (bin_we) binacc[bin_wa] <= bin_wd;

    // ------------------------------------------------------------ stereo / alias datapath
    reg  signed [24:0] ma;
    reg  signed [17:0] mb;
    reg  signed [42:0] mp;
    reg  signed [44:0] acc;
    reg  signed [23:0] va, vb;           // operands read from the spectral RAM
    reg  [4:0]  sstep;
    reg  [9:0]  sidx;                    // line / address index
    reg  [4:0]  sb;
    reg  [2:0]  ai;
    reg  [1:0]  smode;
    reg  signed [17:0] kl, kr;
    wire signed [44:0] mp_x = {{2{mp[42]}}, mp};
    // one rounding unit for STEREO and ALIAS: shift 16 (intensity) or 17 (M/S, alias)
    wire        rsh16 = cs == C_STEREO && smode != 2'd1;
    wire signed [44:0] racc = rsh16 ? ((acc + 45'sd32768) >>> 16) : ((acc + 45'sd65536) >>> 17);
    wire signed [23:0] rsat = (racc > 45'sd8388607) ? 24'sd8388607 : ((racc < -45'sd8388607) ? -24'sd8388607 : racc[23:0]);
    wire [11:0] wb_base = wbuf ? 12'd2048 : 12'd0;      // bit 11 selects the bank

    // ------------------------------------------------------------ main command sequencer
    always @(posedge clk) begin
        cmd_pop <= 1'b0;
        commit <= 1'b0;
        done_set <= 8'd0;
        serr <= 5'd0;
        flush_req <= 1'b0;
        h_start <= 1'b0;
        gw_start <= 1'b0;
        sw_start <= 1'b0;
        sa_en <= 1'b0;
        sa_we <= 1'b0;
        sat_pulse <= 1'b0;
        mp <= ma * mb;
        if (r3_v) begin
            sa_en <= 1'b1; sa_we <= 1'b1;
            sa_addr <= wb_base + (hch ? 12'd576 : 12'd0) + {2'd0, r3_addr};
            sa_wdata <= r3_xr;
            sat_pulse <= r3_sat;
            if (!r3_z) begin
                case ({hch, r3_win})
                3'd0: nz00 <= r3_L + 10'd1; 3'd1: nz01 <= r3_L + 10'd1;
                3'd2: nz02 <= r3_L + 10'd1; 3'd3: nz03 <= r3_L + 10'd1;
                3'd4: nz10 <= r3_L + 10'd1; 3'd5: nz11 <= r3_L + 10'd1;
                3'd6: nz12 <= r3_L + 10'd1; default: nz13 <= r3_L + 10'd1;
                endcase
            end
        end
        if (rst) begin
            cs <= C_IDLE; wbuf <= 1'b0; bank <= 1'b0; mark_id <= 8'd0;
            meta_bt0 <= 2'd0; meta_bt1 <= 2'd0; meta_mix0 <= 1'b0; meta_mix1 <= 1'b0; meta_mono <= 1'b0;
            nz00 <= 0; nz01 <= 0; nz02 <= 0; nz03 <= 0; nz10 <= 0; nz11 <= 0; nz12 <= 0; nz13 <= 0;
        end else case (cs)
        C_IDLE:
            if (cmd_valid && !cmd_pop) begin c <= cmd; cmd_pop <= 1'b1; cs <= C_DISP; end
        C_DISP:
            case (c_op)
            4'd1, 4'd2, 4'd3, 4'd5:                          // HUFF, STEREO, ALIAS, ZERO
                if (!full[wbuf]) begin
                    if (c_op == 4'd1) begin cs <= C_DESC; dstep <= 4'd0; desc_ra_seq <= {c_slot, 6'd0}; end
                    else if (c_op == 4'd2) begin
                        cs <= C_STEREO; sidx <= 10'd0; sstep <= 5'd0; sw_start <= c_arg[1];
                    end else if (c_op == 4'd3) begin cs <= C_ALIAS; sb <= 5'd1; ai <= 3'd0; sstep <= 5'd0; end
                    else begin
                        cs <= C_ZERO; sidx <= 10'd0;
                        if (c_ch) begin meta_bt1 <= 2'd0; meta_mix1 <= 1'b0; nz10 <= 0; nz11 <= 0; nz12 <= 0; nz13 <= 0; end
                        else begin meta_bt0 <= 2'd0; meta_mix0 <= 1'b0; nz00 <= 0; nz01 <= 0; nz02 <= 0; nz03 <= 0; end
                    end
                end
            4'd4:                                            // COMMIT
                if (!full[wbuf]) begin
                    commit <= 1'b1; meta_mono <= c_arg[0];
                    cs <= C_BINS; bclr <= 6'd0; bank <= ~bank;
                end
            4'd6: begin mark_id <= c_arg; done_set[5] <= 1'b1; cs <= C_IDLE; end
            4'd7: if (full == 2'b00 && syn_idle) begin flush_req <= 1'b1; cs <= C_FLUSH; end
            default: cs <= C_IDLE;
            endcase
        C_BINS: begin                                        // clear the new accumulation bank
            bclr <= bclr + 6'd1;
            if (bclr == 6'd31) begin wbuf <= ~wbuf; done_set[3] <= 1'b1; cs <= C_IDLE; end
        end
        C_FLUSH: if (syn_idle && !flush_req) cs <= C_IDLE;
        C_DESC: begin
            // read words 0..2 of the slot, then start the gain walker
            dstep <= dstep + 4'd1;
            desc_ra_seq <= desc_ra_seq + 8'd1;
            if (dstep == 4'd1) d0 <= desc_rdata;
            if (dstep == 4'd2) d1 <= desc_rdata;
            if (dstep == 4'd3) begin
                d2 <= desc_rdata;
                gw_start <= 1'b1;
            end
            if (dstep == 4'd4) begin
                hch <= d_ch;
                if (d_ch) begin meta_bt1 <= d_bt; meta_mix1 <= d_mix; nz10 <= 0; nz11 <= 0; nz12 <= 0; nz13 <= 0; end
                else begin meta_bt0 <= d_bt; meta_mix0 <= d_mix; nz00 <= 0; nz01 <= 0; nz02 <= 0; nz03 <= 0; end
                h_start <= 1'b1;
                cs <= C_HUFF;
            end
        end
        C_HUFF: if (h_done) begin cs <= C_DRAIN; dstep <= 4'd0; end
        C_DRAIN: begin
            dstep <= dstep + 4'd1;
            if (dstep == 4'd5) begin done_set[0] <= 1'b1; cs <= C_IDLE; end
        end
        C_ZERO: begin
            sa_en <= 1'b1; sa_we <= 1'b1; sa_wdata <= 24'd0;
            sa_addr <= wb_base + (c_ch ? 12'd576 : 12'd0) + {2'd0, sidx};
            sidx <= sidx + 10'd1;
            if (sidx == 10'd575) cs <= C_IDLE;
        end
        C_STEREO: begin
            // per line: 0 read L, 1 read R, 2 operands, 3..6 products, 7 write L, 8 write R
            case (sstep)
            5'd0: begin
                if (!c_arg[1]) begin smode <= c_arg[0] ? 2'd1 : 2'd0; sstep <= 5'd1; end
                else if (sw_ready) begin
                    smode <= sw_ent[11:10];
                    kl <= sw_ent[31:14]; kr <= sw_ent[49:32];
                    sstep <= 5'd1;
                end
            end
            5'd1: begin
                sa_en <= 1'b1;
                sa_addr <= wb_base + {2'd0, (c_arg[1] ? sw_addr_r : sidx)};
                sstep <= (smode == 2'd0 || smode == 2'd3) ? 5'd10 : 5'd2;
            end
            5'd2: begin
                sa_en <= 1'b1;
                sa_addr <= wb_base + 12'd576 + {2'd0, (c_arg[1] ? sw_addr_r : sidx)};
                sstep <= 5'd3;
            end
            5'd3: begin va <= sa_rdata; sstep <= 5'd4; end       // L
            5'd4: begin
                vb <= sa_rdata;                                   // R
                if (smode == 2'd1) begin ma <= {va[23], va} + {sa_rdata[23], sa_rdata}; mb <= SQRTH; end
                else begin ma <= {va[23], va}; mb <= kl; end
                sstep <= 5'd5;
            end
            5'd5: begin
                if (smode == 2'd1) begin ma <= {va[23], va} - {vb[23], vb}; mb <= SQRTH; end
                else begin ma <= {va[23], va}; mb <= kr; end
                sstep <= 5'd6;
            end
            5'd6: begin acc <= mp_x; sstep <= 5'd7; end          // first product ready
            5'd7: begin
                sa_en <= 1'b1; sa_we <= 1'b1;
                sa_addr <= wb_base + {2'd0, (c_arg[1] ? sw_addr_r : sidx)};
                sa_wdata <= rsat;
                acc <= mp_x;
                sstep <= 5'd8;
            end
            5'd8: begin
                sa_en <= 1'b1; sa_we <= 1'b1;
                sa_addr <= wb_base + 12'd576 + {2'd0, (c_arg[1] ? sw_addr_r : sidx)};
                sa_wdata <= rsat;
                sstep <= 5'd10;
            end
            default: begin                                        // next line
                sidx <= sidx + 10'd1;
                sstep <= 5'd0;
                if (sidx == 10'd575) begin done_set[1] <= 1'b1; cs <= C_IDLE; end
            end
            endcase
        end
        C_ALIAS: begin
            // butterfly: 0 rd bu, 1 rd bd, 2 bu, 3 bd, ... products, writes
            case (sstep)
            5'd0: begin
                sa_en <= 1'b1;
                sa_addr <= wb_base + (c_ch ? 12'd576 : 12'd0) + au;
                sstep <= 5'd1;
            end
            5'd1: begin
                sa_en <= 1'b1;
                sa_addr <= wb_base + (c_ch ? 12'd576 : 12'd0) + ad;
                sstep <= 5'd2;
            end
            5'd2: begin va <= sa_rdata; ma <= {sa_rdata[23], sa_rdata}; mb <= alias_cs(ai); sstep <= 5'd3; end  // bu*cs
            5'd3: begin vb <= sa_rdata; ma <= {sa_rdata[23], sa_rdata}; mb <= alias_ca(ai); sstep <= 5'd4; end  // bd*ca
            5'd4: begin acc <= mp_x; ma <= {vb[23], vb}; mb <= alias_cs(ai); sstep <= 5'd5; end                // bd*cs
            5'd5: begin acc <= acc - mp_x; ma <= {va[23], va}; mb <= alias_ca(ai); sstep <= 5'd6; end           // bu*ca
            5'd6: begin
                sa_en <= 1'b1; sa_we <= 1'b1;
                sa_addr <= wb_base + (c_ch ? 12'd576 : 12'd0) + au;
                sa_wdata <= rsat;
                acc <= mp_x;
                sstep <= 5'd7;
            end
            5'd7: begin acc <= acc + mp_x; sstep <= 5'd8; end
            5'd8: begin
                sa_en <= 1'b1; sa_we <= 1'b1;
                sa_addr <= wb_base + (c_ch ? 12'd576 : 12'd0) + ad;
                sa_wdata <= rsat;
                sstep <= 5'd0;
                ai <= ai + 3'd1;
                if (ai == 3'd7) begin
                    sb <= sb + 5'd1;
                    if (sb >= c_arg[4:0] || sb == 5'd31) begin done_set[2] <= 1'b1; cs <= C_IDLE; end
                end
            end
            default: sstep <= 5'd0;
            endcase
        end
        default: cs <= C_IDLE;
        endcase
    end

    // stereo walker address registered with the entry
    reg [9:0] sw_addr_r;
    always @(posedge clk) if (sw_step) sw_addr_r <= sw_addr;

    // alias addresses: bu = 18*sb - 1 - i, bd = 18*sb + i
    wire [11:0] sb18 = {2'd0, sb, 4'd0} + {6'd0, sb, 1'b0};
    wire [11:0] au = sb18 - 12'd1 - {9'd0, ai};
    wire [11:0] ad = sb18 + {9'd0, ai};
endmodule

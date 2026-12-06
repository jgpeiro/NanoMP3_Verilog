// L3D: MPEG Layer III decoding accelerator (bus slave). Register map: fw/hal/l3d_regs.h.
// Bus: valid/ready handshake as the PicoRV32 native interface; ready is a one-clock pulse.
module l3d_top (
    input  wire        clk,
    input  wire        rst,
    // bus slave (byte address within the L3D window)
    input  wire        valid,
    input  wire [15:0] addr,
    input  wire [31:0] wdata,
    input  wire [3:0]  wstrb,
    output reg         ready,
    output reg  [31:0] rdata,
    output wire        irq,
    // PCM out (to the audio FIFO)
    output wire        pcm_wr,
    output wire [31:0] pcm_data,
    input  wire [10:0] pcm_free,
    // spectrum bins for the display
    input  wire [4:0]  vis_raddr,
    output wire [31:0] vis_rdata
);
    // ------------------------------------------------------------ soft reset
    reg        srst_r;
    wire       srst = rst | srst_r;
    reg [31:0] ctrl;

    // ------------------------------------------------------------ address decode
    wire       is_res    = addr[15:12] == 4'h1;
    wire       is_desc   = addr[15:10] == 6'b0010_00;          // 0x2000-0x23FF
    wire       is_st     = addr[15:9]  == 7'b0010_010;         // 0x2400-0x25FF
    wire       is_bins   = addr[15:7]  == 9'b0011_0100_0;      // 0x3400-0x347F
    wire       wr = |wstrb;
    reg        rd_res;                                      // RES read in flight
    wire       go = valid && !ready && !rd_res;

    // ------------------------------------------------------------ reservoir RAM, 4 byte lanes
    wire        rdb_req;
    wire [9:0]  rdb_addr;
    wire        cpu_res = go && is_res;                     // port A: CPU (main data in, scalefactors out)
    wire [9:0]  pa_addr = addr[11:2];
    wire [31:0] pa_rdata, pb_rdata;
    genvar gl;
    generate for (gl = 0; gl < 4; gl = gl + 1) begin : lane
        l3d_ram_tdp #(.AW(10), .DW(8)) u_res (.clk(clk),
            .a_en(cpu_res), .a_we(cpu_res & wstrb[gl]), .a_addr(pa_addr), .a_wdata(wdata[8*gl+7:8*gl]),
            .a_rdata(pa_rdata[8*gl+7:8*gl]),
            .b_en(1'b1), .b_we(1'b0), .b_addr(rdb_addr), .b_wdata(8'd0), .b_rdata(pb_rdata[8*gl+7:8*gl]));
    end endgenerate

    // ------------------------------------------------------------ bit reader (Huffman, port B)
    wire        rdb_load, rdb_cons, rdb_ok;
    wire [14:0] rdb_lpos;
    wire [5:0]  rdb_n;
    wire [31:0] rdb_peek;
    l3d_bitrd u_rdb (.clk(clk), .rst(srst), .load(rdb_load), .load_pos(rdb_lpos), .consume(rdb_cons), .n(rdb_n),
        .ok(rdb_ok), .peek(rdb_peek), .pos(), .req(rdb_req), .req_addr(rdb_addr), .gnt(rdb_req),
        .rdata(pb_rdata));

    // ------------------------------------------------------------ descriptor and stereo RAMs
    wire [7:0]  desc_raddr;
    wire [31:0] desc_rdata;
    l3d_ram_sdp #(.AW(8), .DW(32)) u_desc (.clk(clk), .we(go && is_desc && wr), .waddr(addr[9:2]), .wdata(wdata),
        .re(1'b1), .raddr(desc_raddr), .rdata(desc_rdata));
    wire [5:0]  st_raddr;
    wire [31:0] st_rdata0, st_rdata1;
    l3d_ram_sdp #(.AW(6), .DW(32)) u_st0 (.clk(clk), .we(go && is_st && wr && !addr[2]), .waddr(addr[8:3]), .wdata(wdata),
        .re(1'b1), .raddr(st_raddr), .rdata(st_rdata0));
    l3d_ram_sdp #(.AW(6), .DW(32)) u_st1 (.clk(clk), .we(go && is_st && wr && addr[2]), .waddr(addr[8:3]), .wdata(wdata),
        .re(1'b1), .raddr(st_raddr), .rdata(st_rdata1));

    // ------------------------------------------------------------ command FIFO
    reg [31:0] fifo [0:15];
    reg [4:0]  fw, fr;
    wire [4:0] fcount = fw - fr;
    wire       fempty = fcount == 5'd0;
    wire       ffull = fcount == 5'd16;
    wire       cmd_pop;
    wire       push = go && wr && addr == 16'h000C;
    always @(posedge clk) begin
        if (srst) begin fw <= 5'd0; fr <= 5'd0; end
        else begin
            if (push && !ffull) begin fifo[fw[3:0]] <= wdata; fw <= fw + 5'd1; end
            if (cmd_pop) fr <= fr + 5'd1;
        end
    end

    // ------------------------------------------------------------ spectral RAM
    wire        sa_en, sa_we, sb_en, sb_we;
    wire [11:0] sa_addr, sb_addr;
    wire [23:0] sa_wdata, sb_wdata, sa_rdata, sb_rdata;
    // Two single-port banks, one per granule buffer (address bit 11). SPE only touches the buffer it
    // writes and SYN only the one it reads, and the scoreboard never gives them the same buffer, so
    // each bank is driven by one engine at a time.
    wire [23:0] bank_q0, bank_q1;
    reg         sa_bank, sb_bank;
    wire        b0_spe = sa_en && !sa_addr[11], b1_spe = sa_en && sa_addr[11];
    l3d_ram_sp #(.AW(11), .DW(24)) u_bank0 (.clk(clk), .en(b0_spe | (sb_en && !sb_addr[11])),
        .we(b0_spe ? sa_we : sb_we), .addr(b0_spe ? sa_addr[10:0] : sb_addr[10:0]),
        .wdata(b0_spe ? sa_wdata : sb_wdata), .rdata(bank_q0));
    l3d_ram_sp #(.AW(11), .DW(24)) u_bank1 (.clk(clk), .en(b1_spe | (sb_en && sb_addr[11])),
        .we(b1_spe ? sa_we : sb_we), .addr(b1_spe ? sa_addr[10:0] : sb_addr[10:0]),
        .wdata(b1_spe ? sa_wdata : sb_wdata), .rdata(bank_q1));
    always @(posedge clk) begin
        if (sa_en) sa_bank <= sa_addr[11];
        if (sb_en) sb_bank <= sb_addr[11];
    end
    assign sa_rdata = sa_bank ? bank_q1 : bank_q0;
    assign sb_rdata = sb_bank ? bank_q1 : bank_q0;
`ifndef SYNTHESIS
    always @(posedge clk) if (sa_en && sb_en && sa_addr[11] == sb_addr[11])
        $display("L3D: SPE and SYN access spectral bank %0d in the same cycle", sa_addr[11]);
`endif

    // ------------------------------------------------------------ engines and buffer scoreboard
    reg  [1:0]  full;
    reg  [1:0]  mbt0 [0:1], mbt1 [0:1];
    reg  [1:0]  mmix0, mmix1, mmono;
    wire        syn_stall, spe_stall;
    wire        wbuf, commit, rbuf, syn_done, syn_idle, flush_req, spe_busy, sat_a, sat_b;
    wire [1:0]  bt0, bt1;
    wire        mix0, mix1, mono;
    wire [3:0]  spe_op;
    wire [7:0]  done_set, err_set, mark_id;
    wire [9:0]  nz [0:7];
    wire [31:0] bins_rdata;

    l3d_spe u_spe (.clk(clk), .rst(srst),
        .cmd_valid(!fempty), .cmd(fifo[fr[3:0]]), .cmd_pop(cmd_pop),
        .desc_raddr(desc_raddr), .desc_rdata(desc_rdata),
        .st_raddr(st_raddr), .st_rdata0(st_rdata0), .st_rdata1(st_rdata1),
        .br_load(rdb_load), .br_load_pos(rdb_lpos), .br_consume(rdb_cons), .br_n(rdb_n), .br_ok(rdb_ok), .br_peek(rdb_peek),
        .sa_en(sa_en), .sa_we(sa_we), .sa_addr(sa_addr), .sa_wdata(sa_wdata), .sa_rdata(sa_rdata),
        .full(full), .wbuf(wbuf), .commit(commit),
        .meta_bt0(bt0), .meta_bt1(bt1), .meta_mix0(mix0), .meta_mix1(mix1), .meta_mono(mono),
        .syn_idle(syn_idle), .flush_req(flush_req),
        .busy(spe_busy), .stall(spe_stall), .op(spe_op), .done_set(done_set), .err_set(err_set), .mark_id(mark_id), .sat_pulse(sat_a),
        .nz00(nz[0]), .nz01(nz[1]), .nz02(nz[2]), .nz03(nz[3]), .nz10(nz[4]), .nz11(nz[5]), .nz12(nz[6]), .nz13(nz[7]),
        .bins_raddr(addr[6:2]), .bins_rdata(bins_rdata), .bins_raddr2(vis_raddr), .bins_rdata2(vis_rdata), .bins_cpu(go && is_bins));

    l3d_syn u_syn (.clk(clk), .rst(srst), .start(full[rbuf]), .rbuf(rbuf),
        .bt0(mbt0[rbuf]), .bt1(mbt1[rbuf]), .mix0(mmix0[rbuf]), .mix1(mmix1[rbuf]), .mono(mmono[rbuf]),
        .done(syn_done), .flush(flush_req), .idle(syn_idle), .stall(syn_stall),
        .sb_en(sb_en), .sb_we(sb_we), .sb_addr(sb_addr), .sb_wdata(sb_wdata), .sb_rdata(sb_rdata),
        .pcm_wr(pcm_wr), .pcm_data(pcm_data), .pcm_free(pcm_free), .sat_pulse(sat_b));

    always @(posedge clk) begin
        if (srst) full <= 2'b00;
        else begin
            if (commit) begin
                full[wbuf] <= 1'b1;
                mbt0[wbuf] <= bt0; mbt1[wbuf] <= bt1;
                mmix0[wbuf] <= mix0; mmix1[wbuf] <= mix1; mmono[wbuf] <= mono;
            end
            if (syn_done) full[~rbuf] <= 1'b0;
        end
    end

    // ------------------------------------------------------------ status, counters
    reg  [7:0]  done_r, err_r;
    reg  [31:0] cyc_spe, cyc_syn, granules;
    reg  [15:0] sat_spe, sat_syn;
    reg  [12:0] res_wptr;
    reg  [10:0] pcm_th;
    wire        spe_idle = fempty && !spe_busy;
    wire        all_idle = spe_idle && syn_idle && full == 2'b00;
    wire [3:0]  ffree = (fcount > 5'd15) ? 4'd0 : (4'd15 - fcount[3:0]);
    wire [31:0] status = {ffree, full[1], full[0], 2'b00, err_r, done_r, spe_idle, 3'b000, 1'b0, !syn_idle, spe_busy, all_idle};
    assign irq = |(done_r & ctrl[23:16]) | (ctrl[24] & |err_r);

    // ------------------------------------------------------------ bus

    always @(posedge clk) begin
        ready <= 1'b0;
        srst_r <= 1'b0;
        rd_res <= 1'b0;
        if (rst) begin
            ctrl <= 32'h0000_0004; done_r <= 8'd0; err_r <= 8'd0;
            cyc_spe <= 32'd0; cyc_syn <= 32'd0; granules <= 32'd0; sat_spe <= 16'd0; sat_syn <= 16'd0;
            res_wptr <= 13'd0; pcm_th <= 11'd256; rd_res <= 1'b0;
        end else begin
            done_r <= done_r | done_set | {3'b000, syn_done, 4'b0000} | {1'b0, pcm_free > (11'd1024 - pcm_th), 6'd0};
            err_r <= err_r | err_set | {4'b0000, push && ffull, 3'b000} | {2'b00, sat_a | sat_b, 5'b0};
            if (spe_busy && !spe_stall) cyc_spe <= cyc_spe + 32'd1;
            if (!syn_idle && !syn_stall) cyc_syn <= cyc_syn + 32'd1;   // busy, not waiting for the FIFO
            if (syn_done) granules <= granules + 32'd1;
            if (sat_a) sat_spe <= sat_spe + 16'd1;
            if (sat_b) sat_syn <= sat_syn + 16'd1;
            if (rd_res) begin ready <= 1'b1; rdata <= pa_rdata; end
            if (go) begin
                if (is_res) begin
                    if (wr) ready <= 1'b1; else rd_res <= 1'b1;
                end else if (is_desc || is_st) begin
                    ready <= 1'b1; rdata <= 32'd0;
                end else if (is_bins) begin
                    ready <= 1'b1; rdata <= bins_rdata;
                end else if (addr >= 16'h0020 && addr < 16'h0040) begin
                    ready <= 1'b1; rdata <= {22'd0, nz[addr[4:2]]};
                end else begin
                    ready <= 1'b1;
                    case (addr)
                    16'h0000: rdata <= 32'h4C334431;
                    16'h0004: begin rdata <= ctrl; if (wr) begin ctrl <= wdata & ~32'd3; srst_r <= wdata[0]; end end
                    16'h0008: begin rdata <= status;
                                    if (wr) begin done_r <= done_r & ~wdata[15:8]; err_r <= err_r & ~wdata[23:16]; end end
                    16'h000C: rdata <= 32'd0;
                    16'h0010: begin rdata <= {19'd0, res_wptr}; if (wr) res_wptr <= wdata[12:0]; end
                    16'h001C: rdata <= {24'd0, mark_id};
                    16'h0040: begin rdata <= cyc_spe; if (wr) cyc_spe <= 32'd0; end
                    16'h0044: begin rdata <= cyc_syn; if (wr) cyc_syn <= 32'd0; end
                    16'h0048: rdata <= granules;
                    16'h004C: begin rdata <= {sat_syn, sat_spe}; if (wr) begin sat_spe <= 16'd0; sat_syn <= 16'd0; end end
                    16'h0050: begin rdata <= {21'd0, pcm_th}; if (wr) pcm_th <= wdata[10:0]; end
                    default: rdata <= 32'd0;
                    endcase
                end
            end
        end
    end
endmodule

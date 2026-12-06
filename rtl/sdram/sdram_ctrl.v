// SDR SDRAM controller for the 2M x 32 die in the GW2AR package (4 banks, 2048 rows, 256 columns).
// Three ports with fixed priority, whole bursts, one column command per clock (burst length 1),
// CAS latency 2, precharge after every burst. Word address: column [7:0], bank [9:8], row [20:10].
//   P0  read bursts (display line fetch)          highest priority
//   P1  read or write bursts (blitter)            write data from p1_wdata/p1_wmask for word p1_widx
//   P2  single words (CPU), byte strobes
// RDLAT: clocks from issuing READ to capturing the data (3 for CL 2 with a registered input).
module sdram_ctrl #(parameter integer CLK_HZ = 54000000, parameter integer RDLAT = 3) (
    input  wire        clk,
    input  wire        rst,
    output reg         init_done,
    input  wire        p0_req,
    input  wire [20:0] p0_addr,
    input  wire [8:0]  p0_len,
    output reg         p0_ack,
    output reg         p0_rvalid,
    output reg  [31:0] p0_rdata,
    input  wire        p1_req,
    input  wire        p1_we,
    input  wire [20:0] p1_addr,
    input  wire [8:0]  p1_len,
    output reg         p1_ack,
    output reg         p1_rvalid,
    output reg  [31:0] p1_rdata,
    output reg         p1_done,
    output wire [8:0]  p1_widx,
    input  wire [31:0] p1_wdata,
    input  wire [3:0]  p1_wmask,
    input  wire        p2_req,
    input  wire        p2_we,
    input  wire [20:0] p2_addr,
    input  wire [31:0] p2_wdata,
    input  wire [3:0]  p2_wstrb,
    output reg         p2_ack,
    output reg         p2_ready,
    output reg  [31:0] p2_rdata,
    output reg         sd_cke,
    output reg         sd_cs_n,
    output reg         sd_ras_n,
    output reg         sd_cas_n,
    output reg         sd_we_n,
    output reg  [1:0]  sd_ba,
    output reg  [10:0] sd_a,
    output reg  [3:0]  sd_dqm,
    output reg  [31:0] sd_dq_o,
    output reg         sd_dq_oe,
    input  wire [31:0] sd_dq_i
);
    localparam integer T_INIT = CLK_HZ / 5000;      // 200 us
    localparam integer T_REF = CLK_HZ / 128205;     // 7.8 us
    localparam [3:0] C_NOP = 4'b0111, C_ACT = 4'b0011, C_RD = 4'b0101, C_WR = 4'b0100,
                     C_PRE = 4'b0010, C_REF = 4'b0001, C_MRS = 4'b0000;
    localparam S_INIT = 4'd0, S_IPRE = 4'd1, S_IREF = 4'd2, S_IMRS = 4'd3, S_IDLE = 4'd4, S_ACT = 4'd5,
               S_RD = 4'd6, S_WR = 4'd7, S_WREC = 4'd8, S_PRE = 4'd9, S_WAIT = 4'd10, S_REF = 4'd11;
    reg [3:0]  st, nxt;
    reg [15:0] cnt;
    reg [3:0]  irefs;
    reg [9:0]  rcnt;
    reg        rpend;
    reg [1:0]  port;          // 0, 1, 2
    reg        we;
    reg [20:0] a;
    reg [8:0]  len, idx;
    reg [31:0] wd2;
    reg [3:0]  wm2;
    reg [RDLAT:0] rv;         // read data valid pipeline
    reg [1:0]  rport [0:RDLAT];
    reg        rlast [0:RDLAT];
    assign p1_widx = idx;

    task cmd;
        input [3:0] c;
        begin {sd_cs_n, sd_ras_n, sd_cas_n, sd_we_n} <= c; end
    endtask

    integer k;
    always @(posedge clk) begin
        p0_ack <= 1'b0; p1_ack <= 1'b0; p2_ack <= 1'b0; p2_ready <= 1'b0; p0_rvalid <= 1'b0; p1_rvalid <= 1'b0; p1_done <= 1'b0;
        cmd(C_NOP);
        sd_dq_oe <= 1'b0;
        sd_dqm <= 4'b0000;
        // read pipeline
        rv <= {rv[RDLAT-1:0], 1'b0};
        for (k = RDLAT; k > 0; k = k - 1) begin rport[k] <= rport[k-1]; rlast[k] <= rlast[k-1]; end
        if (rv[RDLAT-1]) begin
            case (rport[RDLAT-1])
            2'd0: begin p0_rvalid <= 1'b1; p0_rdata <= sd_dq_i; end
            2'd1: begin p1_rvalid <= 1'b1; p1_rdata <= sd_dq_i; if (rlast[RDLAT-1]) p1_done <= 1'b1; end
            default: begin p2_ready <= 1'b1; p2_rdata <= sd_dq_i; end
            endcase
        end
        if (rcnt == 10'd0) begin rpend <= 1'b1; rcnt <= T_REF[9:0]; end else rcnt <= rcnt - 10'd1;
        if (rst) begin
            st <= S_INIT; cnt <= T_INIT[15:0]; init_done <= 1'b0; sd_cke <= 1'b0; rv <= 0;
            rcnt <= T_REF[9:0]; rpend <= 1'b0;
        end else case (st)
        S_INIT: begin sd_cke <= 1'b1; if (cnt == 16'd0) st <= S_IPRE; else cnt <= cnt - 16'd1; end
        S_IPRE: begin cmd(C_PRE); sd_a[10] <= 1'b1; cnt <= 16'd3; irefs <= 4'd8; nxt <= S_IREF; st <= S_WAIT; end
        S_IREF: begin
            if (irefs == 4'd0) st <= S_IMRS;
            else begin cmd(C_REF); irefs <= irefs - 4'd1; cnt <= 16'd8; nxt <= S_IREF; st <= S_WAIT; end
        end
        S_IMRS: begin cmd(C_MRS); sd_ba <= 2'd0; sd_a <= 11'b000_0010_0000; cnt <= 16'd3; nxt <= S_IDLE; st <= S_WAIT; init_done <= 1'b1; end
        S_WAIT: if (cnt == 16'd0) st <= nxt; else cnt <= cnt - 16'd1;
        S_IDLE:
            if (rpend) begin rpend <= 1'b0; st <= S_REF; end
            else if (p0_req) begin port <= 2'd0; we <= 1'b0; a <= p0_addr; len <= p0_len; p0_ack <= 1'b1; st <= S_ACT; end
            else if (p1_req) begin port <= 2'd1; we <= p1_we; a <= p1_addr; len <= p1_len; p1_ack <= 1'b1; st <= S_ACT; end
            else if (p2_req) begin port <= 2'd2; we <= p2_we; a <= p2_addr; len <= 9'd1; wd2 <= p2_wdata; wm2 <= p2_wstrb; p2_ack <= 1'b1; st <= S_ACT; end
        S_REF: begin cmd(C_REF); cnt <= 16'd8; nxt <= S_IDLE; st <= S_WAIT; end
        S_ACT: begin
            cmd(C_ACT); sd_ba <= a[9:8]; sd_a <= a[20:10];
            idx <= 9'd0; cnt <= 16'd0; nxt <= we ? S_WR : S_RD; st <= S_WAIT;     // tRCD = 2
        end
        S_RD: begin
            cmd(C_RD); sd_ba <= a[9:8]; sd_a <= {3'b000, a[7:0] + idx[7:0]};
            rv[0] <= 1'b1; rport[0] <= port; rlast[0] <= (idx == len - 9'd1);
            idx <= idx + 9'd1;
            if (idx == len - 9'd1) begin cnt <= 16'd0; st <= S_PRE; end
        end
        S_WR: begin
            cmd(C_WR); sd_ba <= a[9:8]; sd_a <= {3'b000, a[7:0] + idx[7:0]};
            sd_dq_oe <= 1'b1;
            if (port == 2'd2) begin sd_dq_o <= wd2; sd_dqm <= ~wm2; end
            else begin sd_dq_o <= p1_wdata; sd_dqm <= ~p1_wmask; end
            idx <= idx + 9'd1;
            if (idx == len - 9'd1) begin cnt <= 16'd1; nxt <= S_PRE; st <= S_WAIT;     // tWR = 2
                if (port == 2'd2) p2_ready <= 1'b1;
                if (port == 2'd1) p1_done <= 1'b1;
            end
        end
        S_PRE: begin
            cmd(C_PRE); sd_a[10] <= 1'b0; sd_ba <= a[9:8];
            cnt <= 16'd1; nxt <= S_IDLE; st <= S_WAIT;                              // tRP = 2
        end
        default: st <= S_IDLE;
        endcase
    end
endmodule

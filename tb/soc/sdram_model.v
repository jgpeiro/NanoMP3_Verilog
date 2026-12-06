// Behavioural SDR SDRAM, 2M x 32, CAS latency 2, burst length 1 (simulation only).
// Commands are sampled at the clock edge; read data is driven one clock after the command is
// sampled and is valid for the following clock (what the controller's RDLAT = 3 expects).
module sdram_model (
    input  wire        clk,
    input  wire        cs_n, ras_n, cas_n, we_n,
    input  wire [1:0]  ba,
    input  wire [10:0] a,
    input  wire [3:0]  dqm,
    input  wire [31:0] dq_i,
    output reg  [31:0] dq_o
);
    reg [31:0] mem [0:2097151];
    reg [10:0] row [0:3];
    reg        rd_p;
    reg [20:0] rd_a;
    wire [20:0] adr = {row[ba], ba, a[7:0]};
    always @(posedge clk) begin
        rd_p <= 1'b0;
        if (rd_p) dq_o <= mem[rd_a];
        if (!cs_n) case ({ras_n, cas_n, we_n})
            3'b011: row[ba] <= a;                                    // ACT
            3'b101: begin rd_p <= 1'b1; rd_a <= adr; end             // READ
            3'b100: begin                                            // WRITE
                if (!dqm[0]) mem[adr][7:0] <= dq_i[7:0];
                if (!dqm[1]) mem[adr][15:8] <= dq_i[15:8];
                if (!dqm[2]) mem[adr][23:16] <= dq_i[23:16];
                if (!dqm[3]) mem[adr][31:24] <= dq_i[31:24];
            end
            default: ;
        endcase
    end
endmodule

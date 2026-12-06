// SD card host in SPI mode: byte exchange for commands, plus a block engine that reads a
// 512-byte sector from the card into an internal buffer and checks its CRC16 (read-only: the
// firmware never writes the card; writes would go through the byte exchange).
// 0x00 CTRL [0] CS asserted, [1] check CRC16 on reads
// 0x04 DIV  SCK = clk / (2 * (DIV + 1)); reset 67 (397 kHz at 54 MHz)
// 0x08 DATA write: exchange one byte; read: last byte received, bit 31 = busy
// 0x0C BLK  write 1: read block
// 0x10 STATUS [0] busy [1] done (W1C) [2] token timeout [3] CRC error
// 0x14 TIMEOUT bytes to wait for the start token (reset 250000)
// 0x400-0x5FF sector buffer (stream byte k at 0x400 + k)
module sd_spi (
    input  wire        clk,
    input  wire        rst,
    input  wire        valid,
    input  wire [10:0] addr,           // byte address: registers below 0x400, sector buffer at 0x400
    input  wire [31:0] wdata,
    input  wire [3:0]  wstrb,
    output reg         ready,
    output reg  [31:0] rdata,
    output reg         sck,
    output reg         mosi,
    input  wire        miso,
    output wire        cs_n,
    output wire        busy_led
);
    reg  [1:0]  ctrl;
    reg  [7:0]  div;
    reg  [19:0] tmo;
    assign cs_n = !ctrl[0];

    // ---------------- byte shifter
    reg        xbusy;
    reg [7:0]  xtx, xrx;
    reg [3:0]  xbit;
    reg        xph;
    reg [7:0]  xcnt;
    reg        xstart;
    reg [7:0]  xstart_v;
    // MISO is synchronous to our own SCK: one input register (IOB), sampled when SCK rises, so the
    // card has one clock after the falling edge to drive the next bit (18.5 ns at DIV = 1)
    reg        ms;
    always @(posedge clk) ms <= miso;

    always @(posedge clk) begin
        if (rst) begin xbusy <= 1'b0; sck <= 1'b0; mosi <= 1'b1; end
        else if (xstart && !xbusy) begin
            xbusy <= 1'b1; xtx <= xstart_v; xbit <= 4'd0; xph <= 1'b0; xcnt <= div; mosi <= xstart_v[7];
        end else if (xbusy) begin
            if (xcnt != 8'd0) xcnt <= xcnt - 8'd1;
            else begin
                xcnt <= div;
                if (!xph) begin sck <= 1'b1; xrx <= {xrx[6:0], ms}; xph <= 1'b1; end
                else begin
                    sck <= 1'b0; xph <= 1'b0;
                    xtx <= {xtx[6:0], 1'b1};
                    mosi <= xtx[6];
                    xbit <= xbit + 4'd1;
                    if (xbit == 4'd7) begin xbusy <= 1'b0; mosi <= 1'b1; end
                end
            end
        end
    end

    // ---------------- sector buffer: 128 words in block RAM, filled a word at a time
    reg  [8:0]  bidx, bwa;
    reg  [7:0]  bwd;
    reg         bwe;
    reg  [31:0] bword;                                  // bytes 4i .. 4i+3, little-endian
    (* ram_style = "block" *) reg [31:0] sbuf [0:127];
    reg  [31:0] cpu_q;
    always @(posedge clk) begin
        if (bwe) begin
            bword <= {bwd, bword[31:8]};
            if (bwa[1:0] == 2'd3) sbuf[bwa[8:2]] <= {bwd, bword[31:8]};
        end
        cpu_q <= sbuf[addr[8:2]];
    end

    // ---------------- CRC16-CCITT (x^16 + x^12 + x^5 + 1) over bytes
    function [15:0] crc16b;
        input [15:0] c; input [7:0] d;
        integer k; reg [15:0] r; reg f;
        begin
            r = c;
            for (k = 7; k >= 0; k = k - 1) begin
                f = r[15] ^ d[k];
                r = {r[14:0], 1'b0};
                if (f) r = r ^ 16'h1021;
            end
            crc16b = r;
        end
    endfunction

    // ---------------- block engine
    localparam B_IDLE = 4'd0, B_TOK = 4'd1, B_DATA = 4'd2, B_CRC = 4'd3, B_WAIT = 4'd9, B_END = 4'd10;
    reg [3:0]  bs, bnext;
    reg [19:0] bcnt;
    reg [15:0] crc, crcin;
    reg [1:0]  ccnt;
    reg        bdone, btmo, bcrc;
    assign busy_led = bs != B_IDLE || xbusy;

    wire go = valid && !ready;
    reg  rd_buf;
    always @(posedge clk) begin
        ready <= 1'b0;
        xstart <= 1'b0;
        bwe <= 1'b0;
        rd_buf <= 1'b0;
        if (rst) begin
            ctrl <= 2'b10; div <= 8'd67; tmo <= 20'd250000; bs <= B_IDLE;
            bdone <= 1'b0; btmo <= 1'b0; bcrc <= 1'b0;
        end else begin
            // ------------ engine
            case (bs)
            B_IDLE: ;
            B_WAIT:                                  // wait for the byte in flight
                if (!xbusy && !xstart) bs <= bnext;
            B_TOK: begin                             // read: wait for 0xFE
                if (xrx == 8'hFE) begin bidx <= 9'd0; crc <= 16'd0; xstart <= 1'b1; xstart_v <= 8'hFF; bnext <= B_DATA; bs <= B_WAIT; end
                else if (bcnt == 20'd0) begin btmo <= 1'b1; bs <= B_END; end
                else if (xrx != 8'hFF) begin btmo <= 1'b1; bs <= B_END; end   // data error token
                else begin bcnt <= bcnt - 20'd1; xstart <= 1'b1; xstart_v <= 8'hFF; bnext <= B_TOK; bs <= B_WAIT; end
            end
            B_DATA: begin
                bwe <= 1'b1; bwd <= xrx; bwa <= bidx;
                crc <= crc16b(crc, xrx);
                if (bidx == 9'd511) begin ccnt <= 2'd0; xstart <= 1'b1; xstart_v <= 8'hFF; bnext <= B_CRC; bs <= B_WAIT; end
                else begin xstart <= 1'b1; xstart_v <= 8'hFF; bnext <= B_DATA; bs <= B_WAIT; end
            end
            B_CRC: begin
                crcin <= {crcin[7:0], xrx};
                ccnt <= ccnt + 2'd1;
                if (ccnt == 2'd1) begin
                    if (ctrl[1] && {crcin[7:0], xrx} != crc) bcrc <= 1'b1;
                    bs <= B_END;
                end else begin xstart <= 1'b1; xstart_v <= 8'hFF; bnext <= B_CRC; bs <= B_WAIT; end
            end
            B_END: begin bdone <= 1'b1; bs <= B_IDLE; end
            default: bs <= B_IDLE;
            endcase
            if (bs == B_DATA) bidx <= bidx + 9'd1;
            // ------------ bus
            if (rd_buf) begin ready <= 1'b1; rdata <= cpu_q; end
            if (go) begin
                if (addr[10]) begin
                    if (|wstrb) ready <= 1'b1; else rd_buf <= 1'b1;
                end else begin
                    ready <= 1'b1;
                    case (addr[4:2])
                    3'd0: begin rdata <= {30'd0, ctrl}; if (|wstrb) ctrl <= wdata[1:0]; end
                    3'd1: begin rdata <= {24'd0, div}; if (|wstrb) div <= wdata[7:0]; end
                    3'd2: begin rdata <= {xbusy || xstart, 23'd0, xrx};
                                if (|wstrb && bs == B_IDLE) begin xstart <= 1'b1; xstart_v <= wdata[7:0]; end end
                    3'd3: begin rdata <= 32'd0;
                                if (|wstrb && bs == B_IDLE) begin
                                    bdone <= 1'b0; btmo <= 1'b0; bcrc <= 1'b0;
                                    if (wdata[1:0] == 2'd1) begin bcnt <= tmo; xstart <= 1'b1; xstart_v <= 8'hFF; bnext <= B_TOK; bs <= B_WAIT; end
                                end end
                    3'd4: begin rdata <= {28'd0, bcrc, btmo, bdone, bs != B_IDLE};
                                if (|wstrb && wdata[1]) bdone <= 1'b0; end
                    3'd5: begin rdata <= {12'd0, tmo}; if (|wstrb) tmo <= wdata[19:0]; end
                    default: rdata <= 32'd0;
                    endcase
                end
            end
        end
    end
endmodule

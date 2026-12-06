// Display controller for the 480x272 RGB LCD: timing on a 1-in-6 clock enable (9 MHz pixels),
// framebuffer line fetch from SDRAM (port P0), text layer (60x17 cells of 8x16), spectrum
// visualizer fed by L3D, compositor and a blitter (SDRAM port P1). (The 32x32 sprite layer of the
// first design was removed to fit the device.)
// Register map: design document Table 20 (offsets in the comments below).
module disp (
    input  wire        clk,
    input  wire        rst,
    input  wire        valid,
    input  wire [13:0] addr,
    input  wire [31:0] wdata,
    input  wire [3:0]  wstrb,
    output reg         ready,
    output reg  [31:0] rdata,
    output wire        irq,
    // LCD
    output reg         lcd_clk,
    output reg         lcd_de,
    output reg         lcd_hs,
    output reg         lcd_vs,
    output reg  [4:0]  lcd_r,
    output reg  [5:0]  lcd_g,
    output reg  [4:0]  lcd_b,
    // SDRAM P0 (line fetch)
    output reg         p0_req,
    output reg  [20:0] p0_addr,
    output wire [8:0]  p0_len,
    input  wire        p0_ack,
    input  wire        p0_rvalid,
    input  wire [31:0] p0_rdata,
    // SDRAM P1 (blitter)
    output reg         p1_req,
    output reg         p1_we,
    output reg  [20:0] p1_addr,
    output reg  [8:0]  p1_len,
    input  wire        p1_ack,
    input  wire        p1_rvalid,
    input  wire [31:0] p1_rdata,
    input  wire        p1_done,
    input  wire [8:0]  p1_widx,
    output reg  [31:0] p1_wdata,
    output reg  [3:0]  p1_wmask,
    // L3D spectrum bins
    output reg  [4:0]  vis_raddr,
    input  wire [31:0] vis_rdata
);
    // ------------------------------------------------------------ registers
    reg  [7:0]  ctrl;            // [0] enable [1] L0 [2] L1 vis [3] L2 text [5] segment
    reg  [22:0] fb_base, fb_cur;
    reg         irq_v, irq_en;
    reg  [14:0] rscroll [0:16];  // {SPLIT[5:0], OFFSET[8:0]}
    reg  [16:0] pal [0:15];      // {blend, RGB565}
    reg  [8:0]  vx0, vy0, vw, vh;
    reg  [5:0]  vn;
    reg  [4:0]  vbw, vgap;
    reg  [5:0]  vdecay, vpdecay, vhold;
    reg  [7:0]  voff;
    reg  [2:0]  vgsh;
    reg  [15:0] vpeakc;
    reg  [15:0] grad [0:31];
    reg  [15:0] frame_cnt;
    assign irq = irq_v & irq_en;
    integer i;

    // text and font memories
    reg  [15:0] text [0:1023];
    reg  [7:0]  font [0:4095];
    initial $readmemh("font.hex", font);

    // ------------------------------------------------------------ timing
    reg  [2:0]  ph;
    reg  [9:0]  hc;
    reg  [8:0]  vc;
    wire        act = hc >= 10'd43 && hc < 10'd523 && vc >= 9'd12 && vc < 9'd284;
    wire [8:0]  x = hc - 10'd43;
    wire [8:0]  y = vc - 9'd12;
    always @(posedge clk) begin
        if (rst) begin ph <= 3'd0; hc <= 10'd0; vc <= 9'd0; end
        else if (ph == 3'd5) begin
            ph <= 3'd0;
            if (hc == 10'd524) begin hc <= 10'd0; vc <= (vc == 9'd285) ? 9'd0 : vc + 9'd1; end
            else hc <= hc + 10'd1;
        end else ph <= ph + 3'd1;
    end
    wire line_start = ph == 3'd0 && hc == 10'd0;
    wire frame_start = line_start && vc == 9'd0;

    // ------------------------------------------------------------ line fetch into a 2-line buffer
    reg  [31:0] lbuf [0:511];
    reg  [8:0]  lb_w;
    reg  [8:0]  ln_fetch;
    assign p0_len = 9'd240;
    always @(posedge clk) begin
        if (rst) begin p0_req <= 1'b0; end
        else begin
            if (line_start && vc >= 9'd11 && vc < 9'd283 && ctrl[1]) begin
                ln_fetch <= vc - 9'd11;
                p0_req <= 1'b1;
                p0_addr <= fb_cur[22:2] + {3'd0, vc - 9'd11, 8'd0};
                lb_w <= {vc[0] ^ 1'b1, 8'd0};      // line y = vc - 11 lands in half (y & 1)
            end
            if (p0_ack) p0_req <= 1'b0;
            if (p0_rvalid) begin lbuf[lb_w] <= p0_rdata; lb_w <= lb_w + 9'd1; end
            if (frame_start) fb_cur <= fb_base;
        end
    end

    // ------------------------------------------------------------ pixel pipeline (ph 0..3)
    reg  [8:0]  px, py;
    reg         pact;
    reg  [14:0] rs;
    reg  [9:0]  xe;
    reg  [9:0]  taddr;
    reg  [15:0] tcell;
    reg  [7:0]  fbyte;
    reg  [31:0] lbw;
    // ph0: latch position, text address, line buffer address
    wire [4:0]  row = y[8:4];
    wire [14:0] rsc = rscroll[row];
    wire [8:0]  split8 = {rsc[14:9], 3'd0};
    wire [9:0]  span = 10'd480 - {1'b0, split8};
    wire [9:0]  sum = {1'b0, x} - {1'b0, split8} + {1'b0, rsc[8:0]};
    wire [9:0]  xm = (x < split8) ? {1'b0, x} : ({1'b0, split8} + ((sum >= span) ? sum - span : sum));
    always @(posedge clk) begin
        case (ph)
        3'd0: begin
            px <= x; py <= y; pact <= act;
            xe <= xm;
            taddr <= {row, 6'd0} - {3'd0, row, 2'd0} + {3'd0, xm[9:3]};    // row*60 + col
            lbw <= lbuf[{y[0], x[8:1]}];
        end
        3'd1: tcell <= text[taddr];
        default: ;
        endcase
    end
    // font read: address glyph * 16 + (y & 15)
    wire [11:0] faddr = {tcell[15:8], py[3:0]};
    reg  [7:0]  fsel;
    // the CPU writes the font one byte per store (0x2000 + glyph * 16 + row)
    reg         fwe;
    reg  [11:0] fwa;
    reg  [7:0]  fwd;
    always @(posedge clk) begin
        if (fwe) font[fwa] <= fwd;
        fsel <= font[faddr];
    end
    wire        tbit = fsel[3'd7 - xe[2:0]];

    // ------------------------------------------------------------ visualizer
    reg  [5:0]  vh_ [0:31], vpk [0:31], vhd [0:31];
    reg  [8:0]  vtop [0:31], vptop [0:31];
    reg  [5:0]  vupd;
    reg         vbusy;
    reg  [8:0]  vb_x;            // position within the bar pitch
    reg  [5:0]  vb_i;            // bar index
    // level of a bin: 8 * log2 with a 3-bit mantissa
    wire [31:0] bv = vis_rdata;
    reg  [4:0]  msb;
    always @(*) begin
        msb = 5'd0;
        for (i = 0; i < 32; i = i + 1) if (bv[i]) msb = i[4:0];
    end
    wire [2:0]  mant = (msb >= 5'd3) ? bv[msb - 5'd1 -: 3] : 3'd0;
    wire [8:0]  l8 = (bv == 32'd0) ? 9'd0 : {1'b0, msb, mant};
    wire [8:0]  lvl9 = (l8 > {1'b0, voff}) ? l8 - {1'b0, voff} : 9'd0;
    wire [5:0]  lvl = (lvl9 > 9'd63) ? 6'd63 : lvl9[5:0];
    wire [5:0]  hold_old = vh_[vupd[4:0]];
    wire [5:0]  hdec = (hold_old > vdecay) ? hold_old - vdecay : 6'd0;
    wire [5:0]  hnew = (lvl > hdec) ? lvl : hdec;
    wire [5:0]  pold = vpk[vupd[4:0]];
    wire [5:0]  pdec = (pold > vpdecay) ? pold - vpdecay : 6'd0;
    wire [14:0] htop = hnew * vh;
    reg  [5:0]  pnew, hdnew;
    always @(*) begin
        if (hnew >= pold) begin pnew = hnew; hdnew = vhold; end
        else if (vhd[vupd[4:0]] != 6'd0) begin pnew = pold; hdnew = vhd[vupd[4:0]] - 6'd1; end
        else begin pnew = (pdec > hnew) ? pdec : hnew; hdnew = 6'd0; end
    end
    wire [14:0] ptop = pnew * vh;
    always @(posedge clk) begin
        if (rst) begin vbusy <= 1'b0; vupd <= 6'd0; end
        else if (frame_start && ctrl[2]) begin vbusy <= 1'b1; vupd <= 6'd0; vis_raddr <= 5'd0; end
        else if (vbusy) begin
            // vis_raddr was set one clock earlier: bv belongs to bar vupd
            vh_[vupd[4:0]] <= hnew;
            vpk[vupd[4:0]] <= pnew;
            vhd[vupd[4:0]] <= hdnew;
            vtop[vupd[4:0]] <= vy0 + vh - htop[14:6];
            vptop[vupd[4:0]] <= vy0 + vh - ptop[14:6] - 9'd2;
            vupd <= vupd + 6'd1;
            vis_raddr <= vupd[4:0] + 5'd1;
            if (vupd == 6'd31) vbusy <= 1'b0;
        end
    end
    // bar position counters, advanced with the pixel at ph 0
    always @(posedge clk) if (ph == 3'd0) begin
        if (x == vx0) begin vb_x <= 9'd0; vb_i <= 6'd0; end
        else if (vb_x == {4'd0, vbw} - 9'd1) begin vb_x <= 9'd0; vb_i <= vb_i + 6'd1; end
        else vb_x <= vb_x + 9'd1;
    end
    reg         vin, vpk_on, vseg;
    reg  [15:0] vcol;
    always @(posedge clk) if (ph == 3'd1) begin
        vin <= px >= vx0 && px < vx0 + vw && py >= vy0 && py < vy0 + vh && vb_i < vn && (vb_x < vbw - vgap);
        vpk_on <= py >= vptop[vb_i[4:0]] && py < vptop[vb_i[4:0]] + 9'd2;
        vseg <= ctrl[5] && (((vy0 + vh - 9'd1 - py) & 9'd3) == 9'd3);
        vcol <= grad[((py - vy0) >> vgsh) > 9'd31 ? 5'd31 : ((py - vy0) >> vgsh)];
    end
    wire        vbar = vin && py >= vtop[vb_i[4:0]] && !vseg;

    // ------------------------------------------------------------ compositor (ph 3)
    wire [15:0] fbpix = px[0] ? lbw[31:16] : lbw[15:0];
    wire [15:0] l0 = ctrl[1] ? fbpix : 16'h0000;
    wire [15:0] l1 = (ctrl[2] && (vbar || (vin && vpk_on))) ? (vpk_on && !vbar ? vpeakc : vcol) : l0;
    wire [16:0] fgc = pal[tcell[7:4]], bgc = pal[tcell[3:0]];
    function [15:0] blend; input [15:0] a; input [15:0] b;
        blend = ((a >> 1) & 16'h7BEF) + ((b >> 1) & 16'h7BEF); endfunction
    wire [15:0] l2 = !ctrl[3] ? l1 : (tbit ? fgc[15:0] : (tcell[3:0] == 4'd0 ? l1 : (bgc[16] ? blend(bgc[15:0], l1) : bgc[15:0])));
    reg  [15:0] pix;
    reg         pde, phs, pvs;
    always @(posedge clk) begin
        if (ph == 3'd3) begin
            pix <= (pact && ctrl[0]) ? l2 : 16'h0000;
            pde <= pact; phs <= hc >= 10'd41; pvs <= vc >= 9'd10;
        end
        if (ph == 3'd0) begin
            {lcd_r, lcd_g, lcd_b} <= pix;
            lcd_de <= pde; lcd_hs <= phs; lcd_vs <= pvs;
        end
        lcd_clk <= ph >= 3'd2 && ph <= 3'd4;
    end

    // ------------------------------------------------------------ blitter
    localparam B_FILL = 4'd0, B_GRAD = 4'd1, B_COPY = 4'd2, B_EXPAND = 4'd3;
    reg  [3:0]  bop;
    reg  [7:0]  bflags;
    reg  [22:0] bdst, bsrc;
    reg  [9:0]  bw, bh;
    reg  [15:0] bc0, bc1, brecip;
    reg  [11:0] bsstride, bdstride;
    reg  [3:0]  bst;
    reg         bbusy;
    reg  [9:0]  brow;
    reg  [22:0] rdst, rsrc;            // current row addresses (bytes)
    reg  [8:0]  wtot, wdone, wchunk;   // words of the row, done, current chunk
    reg  [31:0] bbuf [0:63];
    reg  [5:0]  bbi;
    reg  [15:0] gcol;
    // GRAD colour of row brow: c0 + (c1 - c0) * row * recip / 65536 per channel
    wire signed [6:0] dr = {2'b0, bc1[15:11]} - {2'b0, bc0[15:11]};
    wire signed [7:0] dg = {2'b0, bc1[10:5]} - {2'b0, bc0[10:5]};
    wire signed [6:0] db = {2'b0, bc1[4:0]} - {2'b0, bc0[4:0]};
    wire [25:0] rr = brow * brecip;
    wire signed [33:0] gr_ = dr * $signed({1'b0, rr[25:0]});
    wire signed [34:0] gg_ = dg * $signed({1'b0, rr[25:0]});
    wire signed [33:0] gb_ = db * $signed({1'b0, rr[25:0]});
    wire [4:0]  cr = bc0[15:11] + gr_[20:16];
    wire [5:0]  cg = bc0[10:5] + gg_[21:16];
    wire [4:0]  cb = bc0[4:0] + gb_[20:16];
    // write data for word p1_widx of the current chunk
    wire [8:0]  wi = wdone + p1_widx;                   // word index within the row
    wire        par = rdst[1];                          // first pixel in the upper half-word
    wire [9:0]  pix0 = {wi, 1'b0} - {9'd0, par};        // pixel index of the low half-word
    wire [9:0]  pix1 = pix0 + 10'd1;
    wire        in0 = !(wi == 9'd0 && par) && pix0 < bw;
    wire        in1 = pix1 < bw;
    // EXPAND source bits: pixel p is bit (7 - p%8) of source byte (p/8 + rsrc%4). The destination x
    // of EXPAND must be even, so the two pixels of a word are always in the same source byte and
    // the buffer needs one read port (shared with COPY).
    wire [9:0]  sb0 = {1'b0, pix0[9:3]} + {8'd0, rsrc[1:0]};
    wire [31:0] bq = bbuf[bop == B_COPY ? wi[5:0] : sb0[7:2]];
    wire [7:0]  sby0 = bq[{sb0[1:0], 3'd0} +: 8];
    wire        e0 = sby0[3'd7 - pix0[2:0]], e1 = sby0[3'd6 - pix0[2:0]];
    always @(*) begin
        case (bop)
        B_FILL: begin p1_wdata = {bc0, bc0}; p1_wmask = {in1, in1, in0, in0}; end
        B_GRAD: begin p1_wdata = {gcol, gcol}; p1_wmask = {in1, in1, in0, in0}; end
        B_COPY: begin p1_wdata = bq; p1_wmask = 4'hf; end
        default: begin
            p1_wdata = {e1 ? bc0 : bc1, e0 ? bc0 : bc1};
            p1_wmask = {in1 && (e1 || !bflags[0]), in1 && (e1 || !bflags[0]), in0 && (e0 || !bflags[0]), in0 && (e0 || !bflags[0])};
        end
        endcase
    end
    localparam X_IDLE = 4'd0, X_ROW = 4'd1, X_RD = 4'd2, X_RDW = 4'd3, X_WR = 4'd4, X_WRW = 4'd5, X_NEXT = 4'd6;
    wire [8:0] row_words = (bw + {9'd0, rdst[1]} + 10'd1) >> 1;
    wire [8:0] src_words = (bop == B_COPY) ? ((bw + 10'd1) >> 1) : ((((bw + 10'd7) >> 3) + {8'd0, rsrc[1:0]} + 10'd3) >> 2);
    always @(posedge clk) begin
        if (rst) begin bst <= X_IDLE; bbusy <= 1'b0; p1_req <= 1'b0; end
        else begin
            if (p1_ack) p1_req <= 1'b0;
            if (p1_rvalid) begin bbuf[bbi] <= p1_rdata; bbi <= bbi + 6'd1; end
            case (bst)
            X_IDLE: ;
            X_ROW: begin
                gcol <= {cr, cg, cb};
                wtot <= row_words; wdone <= 9'd0;
                if (bop == B_COPY || bop == B_EXPAND) begin
                    p1_req <= 1'b1; p1_we <= 1'b0; p1_addr <= rsrc[22:2]; p1_len <= src_words; bbi <= 6'd0;
                    bst <= X_RDW;
                end else bst <= X_WR;
            end
            X_RDW: if (p1_done) bst <= X_WR;
            X_WR: begin
                wchunk <= (wtot - wdone > 9'd64) ? 9'd64 : wtot - wdone;
                p1_req <= 1'b1; p1_we <= 1'b1; p1_addr <= rdst[22:2] + {12'd0, wdone};
                p1_len <= (wtot - wdone > 9'd64) ? 9'd64 : wtot - wdone;
                bst <= X_WRW;
            end
            X_WRW: if (p1_done) begin
                wdone <= wdone + wchunk;
                if (wdone + wchunk >= wtot) bst <= X_NEXT; else bst <= X_WR;
            end
            X_NEXT: begin
                brow <= brow + 10'd1;
                rdst <= rdst + {11'd0, bdstride};
                rsrc <= rsrc + {11'd0, bsstride};
                if (brow + 10'd1 >= bh) begin bst <= X_IDLE; bbusy <= 1'b0; end else bst <= X_ROW;
            end
            default: bst <= X_IDLE;
            endcase
            if (blt_go) begin bbusy <= 1'b1; brow <= 10'd0; rdst <= bdst; rsrc <= bsrc; bst <= X_ROW; end
        end
    end

    // ------------------------------------------------------------ bus
    reg  blt_go;
    reg  rd2;
    reg  [1:0] rsel;
    wire go = valid && !ready && !rd2;
    always @(posedge clk) begin
        ready <= 1'b0;
        blt_go <= 1'b0;
        rd2 <= 1'b0;
        fwe <= 1'b0;
        if (frame_start) begin irq_v <= 1'b1; frame_cnt <= frame_cnt + 16'd1; end
        if (rst) begin
            ctrl <= 8'h00; fb_base <= 23'd0; irq_en <= 1'b0; irq_v <= 1'b0; frame_cnt <= 16'd0;
            vx0 <= 9'd16; vy0 <= 9'd160; vw <= 9'd448; vh <= 9'd88; vn <= 6'd32; vbw <= 5'd14; vgap <= 5'd3;
            vdecay <= 6'd1; vpdecay <= 6'd1; vhold <= 6'd20; voff <= 8'd96; vgsh <= 3'd1; vpeakc <= 16'hFFFF;
            bdstride <= 12'd1024; bsstride <= 12'd4;
            for (i = 0; i < 17; i = i + 1) rscroll[i] <= 15'd0;
        end else begin
            if (rd2) begin ready <= 1'b1; rdata <= {16'd0, text[addr[11:2]]}; end
            if (go) begin
                if (addr[13:12] == 2'b01) begin                     // 0x1000 text RAM
                    if (|wstrb) begin text[addr[11:2]] <= wdata[15:0]; ready <= 1'b1; end
                    else rd2 <= 1'b1;
                end else if (addr[13:12] == 2'b10) begin            // 0x2000 font RAM (byte writes)
                    ready <= 1'b1; rdata <= 32'd0;
                    if (|wstrb) begin
                        fwe <= 1'b1; fwa <= addr[11:0];
                        fwd <= wstrb[0] ? wdata[7:0] : wstrb[1] ? wdata[15:8] : wstrb[2] ? wdata[23:16] : wdata[31:24];
                    end
                end else begin
                    ready <= 1'b1; rdata <= 32'd0;
                    casez (addr[11:2])
                    10'h000: begin rdata <= {24'd0, ctrl}; if (|wstrb) ctrl <= wdata[7:0]; end
                    10'h001: begin rdata <= {9'd0, fb_base}; if (|wstrb) fb_base <= wdata[22:0]; end
                    10'h002: rdata <= {frame_cnt, 6'd0, vc >= 9'd284 || vc < 9'd12, vc};
                    10'h003: begin rdata <= {23'd0, irq_en, 7'd0, irq_v};
                                   if (|wstrb) begin if (wdata[0]) irq_v <= 1'b0; irq_en <= wdata[8]; end end
                    10'b0000_01????: if (addr[6:2] < 5'd17) begin
                                   rdata <= {7'd0, rscroll[addr[6:2]][14:9], 7'd0, rscroll[addr[6:2]][8:0]};
                                   if (|wstrb) rscroll[addr[6:2]] <= {wdata[21:16], wdata[8:0]}; end
                    10'b0001_00????: begin rdata <= {15'd0, pal[addr[5:2]]}; if (|wstrb) pal[addr[5:2]] <= wdata[16:0]; end
                    10'h060: if (|wstrb) begin vx0 <= wdata[8:0]; vy0 <= wdata[24:16]; end
                    10'h061: if (|wstrb) begin vw <= wdata[8:0]; vh <= wdata[24:16]; end
                    10'h062: if (|wstrb) begin vn <= wdata[5:0]; vbw <= wdata[12:8]; vgap <= wdata[20:16]; vgsh <= wdata[26:24]; end
                    10'h063: if (|wstrb) begin vdecay <= wdata[5:0]; vpdecay <= wdata[13:8]; vhold <= wdata[21:16]; end
                    10'h064: if (|wstrb) voff <= wdata[7:0];
                    10'h065: if (|wstrb) vpeakc <= wdata[15:0];
                    10'b0010_0???_??: if (|wstrb) grad[addr[6:2]] <= wdata[15:0];
                    10'b0100_0000_00: begin rdata <= {31'd0, bbusy};          // 0x400 BLT_CMD / status
                                   if (|wstrb && !bbusy) begin bop <= wdata[3:0]; bflags <= wdata[15:8]; blt_go <= 1'b1; end end
                    10'b0100_0000_01: if (|wstrb) bdst <= wdata[22:0];
                    10'b0100_0000_10: if (|wstrb) bsrc <= wdata[22:0];
                    10'b0100_0000_11: if (|wstrb) begin bw <= wdata[9:0]; bh <= wdata[25:16]; end
                    10'b0100_0001_00: if (|wstrb) begin bc0 <= wdata[15:0]; bc1 <= wdata[31:16]; end
                    10'b0100_0001_01: if (|wstrb) begin bsstride <= wdata[11:0]; bdstride <= wdata[27:16]; end
                    10'b0100_0001_10: if (|wstrb) brecip <= wdata[15:0];
                    default: ;
                    endcase
                end
            end
        end
    end
endmodule

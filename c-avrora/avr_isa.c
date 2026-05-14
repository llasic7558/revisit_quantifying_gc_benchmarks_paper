/* avr_isa.c — decode AVR instruction words into an avr_insn_t.
 *
 * Opcode patterns match the Atmel AVR Instruction Set Manual. Mnemonics
 * and operand formatting match AVRORA's disassembler (see plan amendment
 * A3), which differs from Atmel naming:
 *   - Post-increment addressing encoded as "pi" suffix (ldpi, stpi, lpmpi, elpmpi)
 *   - Pre-decrement addressing encoded as "pd" suffix (ldpd, stpd)
 *   - LPM/ELPM with explicit Rd,Z encoded as "lpmd"/"elpmd"
 *   - Numeric operands (immediates, I/O addresses, branch offsets) in decimal
 *   - Space after comma in operand lists: "r28, 255"
 */

#include "avr_isa.h"
#include <stdio.h>

static inline uint16_t rd_ldi(uint16_t w) { return 16 + ((w >> 4) & 0x0F); }
static inline uint16_t k_ldi(uint16_t w) {
    return (uint16_t)(((w >> 4) & 0xF0) | (w & 0x0F));
}

static int decode_2word_jmp_or_call(const uint8_t *flash, uint16_t pc,
                                    uint16_t w, avr_insn_t *out) {
    /* JMP:  1001 010k kkkk 110k | kkkk kkkk kkkk kkkk */
    /* CALL: 1001 010k kkkk 111k | kkkk kkkk kkkk kkkk */
    uint16_t ext = (uint16_t)flash[(pc+1)*2] | ((uint16_t)flash[(pc+1)*2+1] << 8);
    out->raw_ext = ext;
    out->size = 2;
    /* Low 16 bits of the target are in the extension word. For 128 KB
     * flash (64K words), this is sufficient. */
    out->k = ext;
    if ((w & 0xFE0E) == 0x940C) { out->op = AVR_OP_JMP;  return 2; }
    if ((w & 0xFE0E) == 0x940E) { out->op = AVR_OP_CALL; return 2; }
    return -1;
}

int avr_isa_decode(const uint8_t *flash, uint16_t pc_word, avr_insn_t *out) {
    uint16_t w = (uint16_t)flash[pc_word*2] | ((uint16_t)flash[pc_word*2+1] << 8);
    out->raw = w;
    out->raw_ext = 0;
    out->size = 1;
    out->op = AVR_OP_UNKNOWN;
    out->rd = out->rr = 0;
    out->k = 0;
    out->bit = 0;
    out->disp = 0;

    /* ----- 16-bit no-operand encodings ----- */
    if (w == 0x0000) { out->op = AVR_OP_NOP;  return 1; }
    if (w == 0x9508) { out->op = AVR_OP_RET;  return 1; }
    if (w == 0x9518) { out->op = AVR_OP_RETI; return 1; }
    if (w == 0x9588) { out->op = AVR_OP_SLEEP; return 1; }
    if (w == 0x95A8) { out->op = AVR_OP_WDR;  return 1; }
    if (w == 0x9478) { out->op = AVR_OP_SEI;  return 1; }
    if (w == 0x94F8) { out->op = AVR_OP_CLI;  return 1; }
    if (w == 0x9409) { out->op = AVR_OP_IJMP; return 1; }
    if (w == 0x9509) { out->op = AVR_OP_ICALL; return 1; }
    if (w == 0x95C8) { out->op = AVR_OP_LPM; return 1; }
    if (w == 0x95D8) { out->op = AVR_OP_ELPM; return 1; }

    /* ----- MOVW — 0000 0001 dddd rrrr ----- */
    if ((w & 0xFF00) == 0x0100) {
        out->op = AVR_OP_MOVW;
        out->rd = (uint8_t)(((w >> 4) & 0x0F) * 2);
        out->rr = (uint8_t)((w & 0x0F) * 2);
        return 1;
    }

    /* ----- MUL Rd, Rr — 1001 11rd dddd rrrr ----- */
    if ((w & 0xFC00) == 0x9C00) {
        out->op = AVR_OP_MUL;
        out->rd = (uint8_t)((w >> 4) & 0x1F);
        out->rr = (uint8_t)(((w >> 5) & 0x10) | (w & 0x0F));
        return 1;
    }

    /* ----- ADD/ADC/SUB/SBC/AND/OR/EOR/CP/CPC/CPSE/MOV : 000xxx ----- */
    {
        uint8_t rd = (uint8_t)((w >> 4) & 0x1F);
        uint8_t rr = (uint8_t)(((w >> 5) & 0x10) | (w & 0x0F));
        switch (w & 0xFC00) {
            case 0x0C00: out->op = AVR_OP_ADD;  out->rd=rd; out->rr=rr; return 1;
            case 0x1C00: out->op = AVR_OP_ADC;  out->rd=rd; out->rr=rr; return 1;
            case 0x1800: out->op = AVR_OP_SUB;  out->rd=rd; out->rr=rr; return 1;
            case 0x0800: out->op = AVR_OP_SBC;  out->rd=rd; out->rr=rr; return 1;
            case 0x2000: out->op = AVR_OP_AND;  out->rd=rd; out->rr=rr; return 1;
            case 0x2800: out->op = AVR_OP_OR;   out->rd=rd; out->rr=rr; return 1;
            case 0x2400: out->op = AVR_OP_EOR;  out->rd=rd; out->rr=rr; return 1;
            case 0x1400: out->op = AVR_OP_CP;   out->rd=rd; out->rr=rr; return 1;
            case 0x0400: out->op = AVR_OP_CPC;  out->rd=rd; out->rr=rr; return 1;
            case 0x1000: out->op = AVR_OP_CPSE; out->rd=rd; out->rr=rr; return 1;
            case 0x2C00: out->op = AVR_OP_MOV;  out->rd=rd; out->rr=rr; return 1;
        }
    }

    /* ----- Immediate-with-upper-half-reg ----- */
    switch (w & 0xF000) {
        case 0xE000: out->op = AVR_OP_LDI;  out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
        case 0x3000: out->op = AVR_OP_CPI;  out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
        case 0x4000: out->op = AVR_OP_SBCI; out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
        case 0x5000: out->op = AVR_OP_SUBI; out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
        case 0x6000: out->op = AVR_OP_ORI;  out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
        case 0x7000: out->op = AVR_OP_ANDI; out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
    }

    /* ----- IN / OUT : 1011 xAAr rrrr AAAA ----- */
    if ((w & 0xF800) == 0xB000) {
        out->op = AVR_OP_IN;
        out->rd = (uint8_t)((w >> 4) & 0x1F);
        out->k  = (uint16_t)(((w >> 5) & 0x30) | (w & 0x0F));
        return 1;
    }
    if ((w & 0xF800) == 0xB800) {
        out->op = AVR_OP_OUT;
        out->rr = (uint8_t)((w >> 4) & 0x1F);
        out->k  = (uint16_t)(((w >> 5) & 0x30) | (w & 0x0F));
        return 1;
    }

    /* ----- RJMP / RCALL : 1100/1101 kkkk kkkk kkkk ----- */
    if ((w & 0xF000) == 0xC000) {
        out->op = AVR_OP_RJMP;
        int16_t disp = (int16_t)(w & 0x0FFF);
        if (disp & 0x0800) disp |= (int16_t)0xF000;
        out->disp = disp;
        return 1;
    }
    if ((w & 0xF000) == 0xD000) {
        out->op = AVR_OP_RCALL;
        int16_t disp = (int16_t)(w & 0x0FFF);
        if (disp & 0x0800) disp |= (int16_t)0xF000;
        out->disp = disp;
        return 1;
    }

    /* ----- Branches BRBS : 1111 00kk kkkk ksss ----- */
    if ((w & 0xFC00) == 0xF000) {
        int16_t d = (int16_t)((w >> 3) & 0x7F);
        if (d & 0x40) d |= (int16_t)0xFF80;
        uint8_t s = (uint8_t)(w & 0x07);
        out->disp = d;
        switch (s) {
            case 0: out->op = AVR_OP_BRCS; return 1;
            case 1: out->op = AVR_OP_BREQ; return 1;
            case 2: out->op = AVR_OP_BRMI; return 1;
            case 3: out->op = AVR_OP_BRVS; return 1;
            case 4: out->op = AVR_OP_BRLT; return 1;
            case 5: out->op = AVR_OP_BRHS; return 1;
            case 6: out->op = AVR_OP_BRTS; return 1;
            case 7: out->op = AVR_OP_BRIE; return 1;
        }
    }
    /* ----- Branches BRBC : 1111 01kk kkkk ksss ----- */
    if ((w & 0xFC00) == 0xF400) {
        int16_t d = (int16_t)((w >> 3) & 0x7F);
        if (d & 0x40) d |= (int16_t)0xFF80;
        uint8_t s = (uint8_t)(w & 0x07);
        out->disp = d;
        switch (s) {
            case 0: out->op = AVR_OP_BRCC; return 1;
            case 1: out->op = AVR_OP_BRNE; return 1;
            case 2: out->op = AVR_OP_BRPL; return 1;
            case 3: out->op = AVR_OP_BRVC; return 1;
            case 4: out->op = AVR_OP_BRGE; return 1;
            case 5: out->op = AVR_OP_BRHC; return 1;
            case 6: out->op = AVR_OP_BRTC; return 1;
            case 7: out->op = AVR_OP_BRID; return 1;
        }
    }

    /* ----- PUSH / POP ----- */
    if ((w & 0xFE0F) == 0x920F) { out->op = AVR_OP_PUSH; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x900F) { out->op = AVR_OP_POP;  out->rd = (uint8_t)((w>>4)&0x1F); return 1; }

    /* ----- LD X/Y/Z (incl. post-inc, pre-dec) ----- */
    if ((w & 0xFE0F) == 0x900C) { out->op = AVR_OP_LD_X;  out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x900D) { out->op = AVR_OP_LD_XP; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x900E) { out->op = AVR_OP_LD_MX; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x8008) { out->op = AVR_OP_LD_Y;  out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9009) { out->op = AVR_OP_LD_YP; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x900A) { out->op = AVR_OP_LD_MY; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x8000) { out->op = AVR_OP_LD_Z;  out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9001) { out->op = AVR_OP_LD_ZP; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9002) { out->op = AVR_OP_LD_MZ; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }

    /* ----- ST X/Y/Z (incl. post-inc, pre-dec) ----- */
    if ((w & 0xFE0F) == 0x920C) { out->op = AVR_OP_ST_X;  out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x920D) { out->op = AVR_OP_ST_XP; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x920E) { out->op = AVR_OP_ST_MX; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x8208) { out->op = AVR_OP_ST_Y;  out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9209) { out->op = AVR_OP_ST_YP; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x920A) { out->op = AVR_OP_ST_MY; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x8200) { out->op = AVR_OP_ST_Z;  out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9201) { out->op = AVR_OP_ST_ZP; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9202) { out->op = AVR_OP_ST_MZ; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }

    /* ----- LPM / ELPM with Rd, Z / Z+ ----- */
    if ((w & 0xFE0F) == 0x9004) { out->op = AVR_OP_LPM_Z;   out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9005) { out->op = AVR_OP_LPM_ZP;  out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9006) { out->op = AVR_OP_ELPM_Z;  out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9007) { out->op = AVR_OP_ELPM_ZP; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }

    /* ----- LDS / STS (2-word) ----- */
    if ((w & 0xFE0F) == 0x9000) {
        out->op = AVR_OP_LDS; out->rd = (uint8_t)((w>>4)&0x1F);
        out->raw_ext = (uint16_t)flash[(pc_word+1)*2] | ((uint16_t)flash[(pc_word+1)*2+1] << 8);
        out->k = out->raw_ext; out->size = 2; return 2;
    }
    if ((w & 0xFE0F) == 0x9200) {
        out->op = AVR_OP_STS; out->rr = (uint8_t)((w>>4)&0x1F);
        out->raw_ext = (uint16_t)flash[(pc_word+1)*2] | ((uint16_t)flash[(pc_word+1)*2+1] << 8);
        out->k = out->raw_ext; out->size = 2; return 2;
    }

    /* ----- LDD/STD Y+q / Z+q : 10q0 qqxd dddd yqqq -----
     *   bits 15..13 = 100 (distinguishes from LD X variants at 1001)
     *   bit 12     = 0
     *   bit 9      = LD(0) / ST(1) selector
     *   bit 3      = Z(0) / Y(1) selector
     *   bits 11,10,2,1,0 = q displacement bits [5:0] as q[5] q[4] q[2] q[1] q[0]
     *     (q[3] is bit 13? No — q is 6-bit, spread across bits 13,11,10,2,1,0)
     *   AVR Instruction Set Manual: q = bit13<<5 | bit11<<4 | bit10<<3 | bit2<<2 | bit1<<1 | bit0
     * Note: bit 13 of LDD/STD must be 0 (so q[5]=0 in ATmega128 — only q[4:0] effective).
     */
    if ((w & 0xD000) == 0x8000) {
        uint8_t rd = (uint8_t)((w >> 4) & 0x1F);
        uint16_t q = (uint16_t)(((w >> 8) & 0x20) | ((w >> 7) & 0x18) | (w & 0x07));
        int is_store = (w & 0x0200) != 0;
        int is_y     = (w & 0x0008) != 0;
        out->rd = rd;
        out->k  = q;
        if (is_store) {
            out->rr = rd;
            out->op = is_y ? AVR_OP_STD_Y : AVR_OP_STD_Z;
        } else {
            out->op = is_y ? AVR_OP_LDD_Y : AVR_OP_LDD_Z;
        }
        return 1;
    }

    /* ----- INC/DEC/COM/NEG/LSR/ASR/ROR/SWAP ----- */
    if ((w & 0xFE0F) == 0x9403) { out->op = AVR_OP_INC; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x940A) { out->op = AVR_OP_DEC; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9400) { out->op = AVR_OP_COM; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9401) { out->op = AVR_OP_NEG; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9406) { out->op = AVR_OP_LSR; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9405) { out->op = AVR_OP_ASR; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9407) { out->op = AVR_OP_ROR; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9402) { out->op = AVR_OP_SWAP; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }

    /* ----- SBI/CBI/SBIC/SBIS : 1001 10xx AAAAA bbb ----- */
    if ((w & 0xFF00) == 0x9A00) { out->op = AVR_OP_SBI;  out->k = (w>>3)&0x1F; out->bit = w&0x07; return 1; }
    if ((w & 0xFF00) == 0x9800) { out->op = AVR_OP_CBI;  out->k = (w>>3)&0x1F; out->bit = w&0x07; return 1; }
    if ((w & 0xFF00) == 0x9900) { out->op = AVR_OP_SBIC; out->k = (w>>3)&0x1F; out->bit = w&0x07; return 1; }
    if ((w & 0xFF00) == 0x9B00) { out->op = AVR_OP_SBIS; out->k = (w>>3)&0x1F; out->bit = w&0x07; return 1; }

    /* ----- SBRC / SBRS ----- */
    if ((w & 0xFE08) == 0xFC00) { out->op = AVR_OP_SBRC; out->rr = (w>>4)&0x1F; out->bit = w&0x07; return 1; }
    if ((w & 0xFE08) == 0xFE00) { out->op = AVR_OP_SBRS; out->rr = (w>>4)&0x1F; out->bit = w&0x07; return 1; }

    /* ----- BLD / BST ----- */
    if ((w & 0xFE08) == 0xF800) { out->op = AVR_OP_BLD; out->rd = (w>>4)&0x1F; out->bit = w&0x07; return 1; }
    if ((w & 0xFE08) == 0xFA00) { out->op = AVR_OP_BST; out->rd = (w>>4)&0x1F; out->bit = w&0x07; return 1; }

    /* ----- ADIW / SBIW ----- */
    if ((w & 0xFF00) == 0x9600) {
        out->op = AVR_OP_ADIW;
        out->rd = (uint8_t)(24 + ((w >> 4) & 0x03) * 2);
        out->k  = (uint16_t)(((w >> 2) & 0x30) | (w & 0x0F));
        return 1;
    }
    if ((w & 0xFF00) == 0x9700) {
        out->op = AVR_OP_SBIW;
        out->rd = (uint8_t)(24 + ((w >> 4) & 0x03) * 2);
        out->k  = (uint16_t)(((w >> 2) & 0x30) | (w & 0x0F));
        return 1;
    }

    /* ----- MULS / MULSU / FMUL / FMULS / FMULSU ----- */
    if ((w & 0xFF00) == 0x0200) { out->op = AVR_OP_MULS; out->rd = (uint8_t)(16 + ((w>>4)&0x0F)); out->rr = (uint8_t)(16 + (w&0x0F)); return 1; }
    if ((w & 0xFF88) == 0x0300) { out->op = AVR_OP_MULSU; out->rd = (uint8_t)(16 + ((w>>4)&0x07)); out->rr = (uint8_t)(16 + (w&0x07)); return 1; }
    if ((w & 0xFF88) == 0x0308) { out->op = AVR_OP_FMUL;  out->rd = (uint8_t)(16 + ((w>>4)&0x07)); out->rr = (uint8_t)(16 + (w&0x07)); return 1; }
    if ((w & 0xFF88) == 0x0380) { out->op = AVR_OP_FMULS; out->rd = (uint8_t)(16 + ((w>>4)&0x07)); out->rr = (uint8_t)(16 + (w&0x07)); return 1; }
    if ((w & 0xFF88) == 0x0388) { out->op = AVR_OP_FMULSU;out->rd = (uint8_t)(16 + ((w>>4)&0x07)); out->rr = (uint8_t)(16 + (w&0x07)); return 1; }

    /* ----- BSET / BCLR ----- */
    if ((w & 0xFF8F) == 0x9408) { out->op = AVR_OP_BSET; out->bit = (w >> 4) & 0x07; return 1; }
    if ((w & 0xFF8F) == 0x9488) { out->op = AVR_OP_BCLR; out->bit = (w >> 4) & 0x07; return 1; }

    /* ----- 2-word JMP / CALL (matched after single-word 0x94xx patterns) ----- */
    if ((w & 0xFE0C) == 0x940C) {
        int n = decode_2word_jmp_or_call(flash, pc_word, w, out);
        if (n > 0) return n;
    }

    out->op = AVR_OP_UNKNOWN;
    return 1;
}

const char *avr_isa_mnemonic(avr_opcode_t op) {
    switch (op) {
        case AVR_OP_NOP: return "nop";
        case AVR_OP_JMP: return "jmp";
        case AVR_OP_RJMP: return "rjmp";
        case AVR_OP_CALL: return "call";
        case AVR_OP_RCALL: return "rcall";
        case AVR_OP_RET: return "ret";
        case AVR_OP_RETI: return "reti";
        case AVR_OP_LDI: return "ldi";
        case AVR_OP_MOV: return "mov";
        case AVR_OP_MOVW: return "movw";
        case AVR_OP_ADD: return "add";
        case AVR_OP_ADC: return "adc";
        case AVR_OP_SUB: return "sub";
        case AVR_OP_SUBI: return "subi";
        case AVR_OP_SBC: return "sbc";
        case AVR_OP_SBCI: return "sbci";
        case AVR_OP_AND: return "and";
        case AVR_OP_ANDI: return "andi";
        case AVR_OP_OR:  return "or";
        case AVR_OP_ORI: return "ori";
        case AVR_OP_EOR: return "eor";
        case AVR_OP_COM: return "com";
        case AVR_OP_NEG: return "neg";
        case AVR_OP_INC: return "inc";
        case AVR_OP_DEC: return "dec";
        case AVR_OP_CP:  return "cp";
        case AVR_OP_CPC: return "cpc";
        case AVR_OP_CPI: return "cpi";
        case AVR_OP_CPSE: return "cpse";
        case AVR_OP_BREQ: return "breq";
        case AVR_OP_BRNE: return "brne";
        case AVR_OP_BRCS: return "brcs";
        case AVR_OP_BRCC: return "brcc";
        case AVR_OP_BRMI: return "brmi";
        case AVR_OP_BRPL: return "brpl";
        case AVR_OP_BRLT: return "brlt";
        case AVR_OP_BRGE: return "brge";
        case AVR_OP_BRVS: return "brvs";
        case AVR_OP_BRVC: return "brvc";
        case AVR_OP_BRHS: return "brhs";
        case AVR_OP_BRHC: return "brhc";
        case AVR_OP_BRTS: return "brts";
        case AVR_OP_BRTC: return "brtc";
        case AVR_OP_BRIE: return "brie";
        case AVR_OP_BRID: return "brid";
        /* Loads — avrora encodes addressing mode in mnemonic */
        case AVR_OP_LD_X: case AVR_OP_LD_Y: case AVR_OP_LD_Z:
            return "ld";
        case AVR_OP_LD_XP: case AVR_OP_LD_YP: case AVR_OP_LD_ZP:
            return "ldpi";
        case AVR_OP_LD_MX: case AVR_OP_LD_MY: case AVR_OP_LD_MZ:
            return "ldpd";
        case AVR_OP_LDD_Y: case AVR_OP_LDD_Z: return "ldd";
        /* Stores */
        case AVR_OP_ST_X: case AVR_OP_ST_Y: case AVR_OP_ST_Z:
            return "st";
        case AVR_OP_ST_XP: case AVR_OP_ST_YP: case AVR_OP_ST_ZP:
            return "stpi";
        case AVR_OP_ST_MX: case AVR_OP_ST_MY: case AVR_OP_ST_MZ:
            return "stpd";
        case AVR_OP_STD_Y: case AVR_OP_STD_Z: return "std";
        /* LDS / STS */
        case AVR_OP_LDS: return "lds";
        case AVR_OP_STS: return "sts";
        /* LPM / ELPM */
        case AVR_OP_LPM:     return "lpm";
        case AVR_OP_LPM_Z:   return "lpmd";
        case AVR_OP_LPM_ZP:  return "lpmpi";
        case AVR_OP_ELPM:    return "elpm";
        case AVR_OP_ELPM_Z:  return "elpmd";
        case AVR_OP_ELPM_ZP: return "elpmpi";
        /* I/O */
        case AVR_OP_IN:  return "in";
        case AVR_OP_OUT: return "out";
        case AVR_OP_PUSH: return "push";
        case AVR_OP_POP:  return "pop";
        case AVR_OP_LSR: return "lsr";
        case AVR_OP_LSL: return "lsl";
        case AVR_OP_ASR: return "asr";
        case AVR_OP_ROL: return "rol";
        case AVR_OP_ROR: return "ror";
        case AVR_OP_SWAP: return "swap";
        case AVR_OP_SBI: return "sbi";
        case AVR_OP_CBI: return "cbi";
        case AVR_OP_SBIC: return "sbic";
        case AVR_OP_SBIS: return "sbis";
        case AVR_OP_SBRC: return "sbrc";
        case AVR_OP_SBRS: return "sbrs";
        case AVR_OP_BSET: return "bset";
        case AVR_OP_BCLR: return "bclr";
        case AVR_OP_BLD:  return "bld";
        case AVR_OP_BST:  return "bst";
        case AVR_OP_MUL:  return "mul";
        case AVR_OP_MULS: return "muls";
        case AVR_OP_MULSU: return "mulsu";
        case AVR_OP_FMUL: return "fmul";
        case AVR_OP_FMULS: return "fmuls";
        case AVR_OP_FMULSU: return "fmulsu";
        case AVR_OP_ADIW: return "adiw";
        case AVR_OP_SBIW: return "sbiw";
        case AVR_OP_SLEEP: return "sleep";
        case AVR_OP_WDR: return "wdr";
        case AVR_OP_SEI: return "sei";
        case AVR_OP_CLI: return "cli";
        case AVR_OP_ICALL: return "icall";
        case AVR_OP_IJMP:  return "ijmp";
        default: return "???";
    }
}

int avr_isa_format_operands(const avr_insn_t *ins, char *buf, size_t bufsz) {
    switch (ins->op) {
        case AVR_OP_NOP: case AVR_OP_RET: case AVR_OP_RETI:
        case AVR_OP_SLEEP: case AVR_OP_WDR: case AVR_OP_SEI: case AVR_OP_CLI:
        case AVR_OP_ICALL: case AVR_OP_IJMP:
        case AVR_OP_LPM: case AVR_OP_ELPM:
            if (bufsz > 0) buf[0] = 0;
            return 0;
        case AVR_OP_LDI: case AVR_OP_CPI: case AVR_OP_SUBI: case AVR_OP_SBCI:
        case AVR_OP_ORI: case AVR_OP_ANDI:
            return snprintf(buf, bufsz, "r%u, %u", ins->rd, ins->k);
        case AVR_OP_ADD: case AVR_OP_ADC: case AVR_OP_SUB: case AVR_OP_SBC:
        case AVR_OP_AND: case AVR_OP_OR:  case AVR_OP_EOR: case AVR_OP_MOV:
        case AVR_OP_CP:  case AVR_OP_CPC: case AVR_OP_CPSE:
        case AVR_OP_MUL: case AVR_OP_MULS: case AVR_OP_MULSU:
        case AVR_OP_FMUL: case AVR_OP_FMULS: case AVR_OP_FMULSU:
            return snprintf(buf, bufsz, "r%u, r%u", ins->rd, ins->rr);
        case AVR_OP_JMP: case AVR_OP_CALL:
            return snprintf(buf, bufsz, "%u", ins->k);
        case AVR_OP_RJMP: case AVR_OP_RCALL:
        case AVR_OP_BREQ: case AVR_OP_BRNE: case AVR_OP_BRCS: case AVR_OP_BRCC:
        case AVR_OP_BRMI: case AVR_OP_BRPL: case AVR_OP_BRLT: case AVR_OP_BRGE:
        case AVR_OP_BRVS: case AVR_OP_BRVC: case AVR_OP_BRHS: case AVR_OP_BRHC:
        case AVR_OP_BRTS: case AVR_OP_BRTC: case AVR_OP_BRIE: case AVR_OP_BRID:
            return snprintf(buf, bufsz, "%d", ins->disp);
        case AVR_OP_IN:
            return snprintf(buf, bufsz, "r%u, %u", ins->rd, ins->k);
        case AVR_OP_OUT:
            return snprintf(buf, bufsz, "%u, r%u", ins->k, ins->rr);
        case AVR_OP_PUSH: case AVR_OP_POP:
        case AVR_OP_COM:  case AVR_OP_NEG: case AVR_OP_INC: case AVR_OP_DEC:
        case AVR_OP_LSR:  case AVR_OP_ASR: case AVR_OP_ROR: case AVR_OP_SWAP:
            return snprintf(buf, bufsz, "r%u", ins->rd);
        /* LD family: always "r<d>, X/Y/Z" regardless of +/- */
        case AVR_OP_LD_X: case AVR_OP_LD_XP: case AVR_OP_LD_MX:
            return snprintf(buf, bufsz, "r%u, X", ins->rd);
        case AVR_OP_LD_Y: case AVR_OP_LD_YP: case AVR_OP_LD_MY:
            return snprintf(buf, bufsz, "r%u, Y", ins->rd);
        case AVR_OP_LDD_Y:
            return snprintf(buf, bufsz, "r%u, Y+%u", ins->rd, ins->k);
        case AVR_OP_LD_Z: case AVR_OP_LD_ZP: case AVR_OP_LD_MZ:
            return snprintf(buf, bufsz, "r%u, Z", ins->rd);
        case AVR_OP_LDD_Z:
            return snprintf(buf, bufsz, "r%u, Z+%u", ins->rd, ins->k);
        /* ST family: "X/Y/Z, r<r>" */
        case AVR_OP_ST_X: case AVR_OP_ST_XP: case AVR_OP_ST_MX:
            return snprintf(buf, bufsz, "X, r%u", ins->rr);
        case AVR_OP_ST_Y: case AVR_OP_ST_YP: case AVR_OP_ST_MY:
            return snprintf(buf, bufsz, "Y, r%u", ins->rr);
        case AVR_OP_STD_Y:
            return snprintf(buf, bufsz, "Y+%u, r%u", ins->k, ins->rr);
        case AVR_OP_ST_Z: case AVR_OP_ST_ZP: case AVR_OP_ST_MZ:
            return snprintf(buf, bufsz, "Z, r%u", ins->rr);
        case AVR_OP_STD_Z:
            return snprintf(buf, bufsz, "Z+%u, r%u", ins->k, ins->rr);
        case AVR_OP_LDS:
            return snprintf(buf, bufsz, "r%u, %u", ins->rd, ins->k);
        case AVR_OP_STS:
            return snprintf(buf, bufsz, "%u, r%u", ins->k, ins->rr);
        case AVR_OP_LPM_Z: case AVR_OP_LPM_ZP:
        case AVR_OP_ELPM_Z: case AVR_OP_ELPM_ZP:
            return snprintf(buf, bufsz, "r%u, Z", ins->rd);
        case AVR_OP_SBI: case AVR_OP_CBI: case AVR_OP_SBIC: case AVR_OP_SBIS:
            return snprintf(buf, bufsz, "%u, %u", ins->k, ins->bit);
        case AVR_OP_SBRC: case AVR_OP_SBRS:
            return snprintf(buf, bufsz, "r%u, %u", ins->rr, ins->bit);
        case AVR_OP_BLD: case AVR_OP_BST:
            return snprintf(buf, bufsz, "r%u, %u", ins->rd, ins->bit);
        case AVR_OP_BSET: case AVR_OP_BCLR:
            return snprintf(buf, bufsz, "%u", ins->bit);
        case AVR_OP_MOVW:
            return snprintf(buf, bufsz, "r%u, r%u", ins->rd, ins->rr);
        case AVR_OP_ADIW: case AVR_OP_SBIW:
            return snprintf(buf, bufsz, "r%u, %u", ins->rd, ins->k);
        default:
            return snprintf(buf, bufsz, "0x%04x", ins->raw);
    }
}

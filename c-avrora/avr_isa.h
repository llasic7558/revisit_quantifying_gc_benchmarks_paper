#ifndef C_AVRORA_AVR_ISA_H
#define C_AVRORA_AVR_ISA_H

#include "avrora.h"

/* Opcode family enum. One entry per decode group used by ATmega128.
 * Keep in sync with the big switch in avr_isa_decode. Semantic variants
 * (e.g. LD_X vs LD_XP vs LD_MX) get separate enum values so the
 * interpreter can dispatch without re-decoding. */
typedef enum {
    AVR_OP_UNKNOWN = 0,
    AVR_OP_NOP,
    AVR_OP_JMP,   AVR_OP_RJMP,
    AVR_OP_CALL,  AVR_OP_RCALL,
    AVR_OP_RET,   AVR_OP_RETI,
    AVR_OP_LDI,
    AVR_OP_MOV,
    AVR_OP_ADD,   AVR_OP_ADC,
    AVR_OP_SUB,   AVR_OP_SUBI, AVR_OP_SBC, AVR_OP_SBCI,
    AVR_OP_AND,   AVR_OP_ANDI,
    AVR_OP_OR,    AVR_OP_ORI,
    AVR_OP_EOR,
    AVR_OP_COM,   AVR_OP_NEG,
    AVR_OP_INC,   AVR_OP_DEC,
    AVR_OP_CP,    AVR_OP_CPC,  AVR_OP_CPI,
    AVR_OP_CPSE,
    AVR_OP_BREQ,  AVR_OP_BRNE, AVR_OP_BRCS, AVR_OP_BRCC,
    AVR_OP_BRMI,  AVR_OP_BRPL, AVR_OP_BRLT, AVR_OP_BRGE,
    AVR_OP_BRVS,  AVR_OP_BRVC, AVR_OP_BRHS, AVR_OP_BRHC,
    AVR_OP_BRTS,  AVR_OP_BRTC, AVR_OP_BRIE, AVR_OP_BRID,
    AVR_OP_LD_X,   AVR_OP_LD_XP,  AVR_OP_LD_MX,
    AVR_OP_LD_Y,   AVR_OP_LD_YP,  AVR_OP_LD_MY, AVR_OP_LDD_Y,
    AVR_OP_LD_Z,   AVR_OP_LD_ZP,  AVR_OP_LD_MZ, AVR_OP_LDD_Z,
    AVR_OP_ST_X,   AVR_OP_ST_XP,  AVR_OP_ST_MX,
    AVR_OP_ST_Y,   AVR_OP_ST_YP,  AVR_OP_ST_MY, AVR_OP_STD_Y,
    AVR_OP_ST_Z,   AVR_OP_ST_ZP,  AVR_OP_ST_MZ, AVR_OP_STD_Z,
    AVR_OP_LDS,   AVR_OP_STS,
    AVR_OP_LPM,   AVR_OP_LPM_Z, AVR_OP_LPM_ZP,
    AVR_OP_ELPM,  AVR_OP_ELPM_Z, AVR_OP_ELPM_ZP,
    AVR_OP_IN,    AVR_OP_OUT,
    AVR_OP_PUSH,  AVR_OP_POP,
    AVR_OP_LSR,   AVR_OP_LSL, AVR_OP_ASR, AVR_OP_ROL, AVR_OP_ROR,
    AVR_OP_SWAP,
    AVR_OP_SBI,   AVR_OP_CBI,
    AVR_OP_SBIC,  AVR_OP_SBIS,
    AVR_OP_SBRC,  AVR_OP_SBRS,
    AVR_OP_BSET,  AVR_OP_BCLR,
    AVR_OP_BLD,   AVR_OP_BST,
    AVR_OP_MUL,   AVR_OP_MULS, AVR_OP_MULSU,
    AVR_OP_FMUL,  AVR_OP_FMULS, AVR_OP_FMULSU,
    AVR_OP_MOVW,
    AVR_OP_ADIW,  AVR_OP_SBIW,
    AVR_OP_SLEEP,
    AVR_OP_WDR,
    AVR_OP_SEI,   AVR_OP_CLI,
    AVR_OP_ICALL, AVR_OP_IJMP,
    AVR_OP__COUNT
} avr_opcode_t;

typedef struct {
    avr_opcode_t op;
    uint16_t raw;       /* first 16-bit word */
    uint16_t raw_ext;   /* second word, for 2-word ops like JMP/CALL/LDS/STS */
    uint8_t  size;      /* 1 or 2 (16-bit words) */
    /* Operand slots (only relevant ones are populated): */
    uint8_t  rd;        /* destination register (0..31) */
    uint8_t  rr;        /* source register (0..31) */
    uint16_t k;         /* 8-bit, 12-bit, 16-bit, or 22-bit immediate / target */
    uint8_t  bit;       /* bit index for SBI/CBI/BLD/BST/... */
    int16_t  disp;      /* signed displacement for branches/LDD/STD */
} avr_insn_t;

/* Decode the 16-bit word at flash[pc_word*2], filling *out. Returns the
 * instruction size in 16-bit words (1 or 2). */
int avr_isa_decode(const uint8_t *flash, uint16_t pc_word, avr_insn_t *out);

/* Return the avrora-style mnemonic (e.g. "ldi", "ldpi", "stpi", "elpmpi").
 * This matches avrora's disassembler, NOT the Atmel instruction-set manual. */
const char *avr_isa_mnemonic(avr_opcode_t op);

/* Render operands in avrora-canonical form (decimal, space after comma)
 * into buf. Returns number of bytes written (excluding NUL). */
int avr_isa_format_operands(const avr_insn_t *ins, char *buf, size_t bufsz);

#endif /* C_AVRORA_AVR_ISA_H */

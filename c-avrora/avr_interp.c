/* avr_interp.c — execute one decoded AVR instruction against an ATmega128.
 *
 * Scope: the common subset of AVR opcodes needed to boot TinyOS and
 * execute the first 10K instructions of CntToRfm.elf / RfmToLeds.elf
 * on an ATmega128.
 *
 * Any opcode not covered here falls through to a stub that logs once
 * and advances PC by the instruction size. The Tier-A golden diff in
 * Task P1-11 will reveal any reachable unhandled opcode; fill it in on
 * demand.
 *
 * Cycle counts follow the Atmel AVR Instruction Set Manual for
 * ATmega128 where possible. Cycle timing that differs from avrora's
 * accounting will be corrected in Task P1-11 when we see the golden
 * diverge on `cycles`.
 */

#include "avr_interp.h"
#include <stdio.h>

static inline void set_bit(uint8_t *p, unsigned b, unsigned v) {
    *p = (uint8_t)((*p & ~(1u << b)) | ((v & 1u) << b));
}
static inline unsigned get_bit(uint8_t s, unsigned b) { return (s >> b) & 1u; }

static inline uint16_t reg_pair(const atmega128_t *cpu, uint8_t lo) {
    return (uint16_t)cpu->regs[lo] | ((uint16_t)cpu->regs[lo+1] << 8);
}
static inline void set_reg_pair(atmega128_t *cpu, uint8_t lo, uint16_t v) {
    cpu->regs[lo] = (uint8_t)(v & 0xFF);
    cpu->regs[lo+1] = (uint8_t)(v >> 8);
}

static void update_flags_add(atmega128_t *cpu, uint8_t rd, uint8_t rr,
                             uint8_t res, unsigned carry_in) {
    unsigned H = (((rd & 0x0F) + (rr & 0x0F) + carry_in) & 0x10) != 0;
    unsigned C = ((unsigned)rd + (unsigned)rr + carry_in) > 0xFF;
    unsigned V = (((rd ^ rr ^ 0x80) & (rd ^ res)) & 0x80) != 0;
    unsigned N = (res & 0x80) != 0;
    unsigned Z = res == 0;
    unsigned S = N ^ V;
    set_bit(&cpu->sreg, SREG_H, H); set_bit(&cpu->sreg, SREG_C, C);
    set_bit(&cpu->sreg, SREG_V, V); set_bit(&cpu->sreg, SREG_N, N);
    set_bit(&cpu->sreg, SREG_Z, Z); set_bit(&cpu->sreg, SREG_S, S);
}
static void update_flags_sub(atmega128_t *cpu, uint8_t rd, uint8_t rr,
                             uint8_t res, unsigned carry_in, int keep_z) {
    unsigned H = (((~rd & 0x0F) + (rr & 0x0F) + carry_in) & 0x10) != 0;
    unsigned C = ((unsigned)rd < (unsigned)rr + carry_in);
    unsigned V = (((rd ^ rr) & (rd ^ res)) & 0x80) != 0;
    unsigned N = (res & 0x80) != 0;
    unsigned Z = keep_z ? ((res == 0) && get_bit(cpu->sreg, SREG_Z)) : (res == 0);
    unsigned S = N ^ V;
    set_bit(&cpu->sreg, SREG_H, H); set_bit(&cpu->sreg, SREG_C, C);
    set_bit(&cpu->sreg, SREG_V, V); set_bit(&cpu->sreg, SREG_N, N);
    set_bit(&cpu->sreg, SREG_Z, Z); set_bit(&cpu->sreg, SREG_S, S);
}
static void update_flags_logical(atmega128_t *cpu, uint8_t res) {
    set_bit(&cpu->sreg, SREG_V, 0);
    set_bit(&cpu->sreg, SREG_N, (res & 0x80) != 0);
    set_bit(&cpu->sreg, SREG_Z, res == 0);
    set_bit(&cpu->sreg, SREG_S, (res & 0x80) != 0);
}

static void unimpl_once(const avr_insn_t *ins, uint16_t pc) {
    static int warned = 0;
    if (!warned) {
        fprintf(stderr, "unimpl opcode 0x%04x (op=%d) at pc=0x%04x — further warnings suppressed\n",
                ins->raw, (int) ins->op, pc);
        warned = 1;
    }
}

int avr_interp_exec(atmega128_t *cpu, const avr_insn_t *ins) {
    int cycles = 1;
    uint16_t next_pc = (uint16_t)(cpu->pc + ins->size);

    switch (ins->op) {
        case AVR_OP_NOP: break;

        case AVR_OP_LDI: cpu->regs[ins->rd] = (uint8_t)ins->k; break;
        case AVR_OP_MOV: cpu->regs[ins->rd] = cpu->regs[ins->rr]; break;
        case AVR_OP_MOVW:
            cpu->regs[ins->rd]     = cpu->regs[ins->rr];
            cpu->regs[ins->rd + 1] = cpu->regs[ins->rr + 1];
            break;

        case AVR_OP_ADD: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t r = (uint8_t)(a + b);
            cpu->regs[ins->rd] = r;
            update_flags_add(cpu, a, b, r, 0);
            break;
        }
        case AVR_OP_ADC: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t c = get_bit(cpu->sreg, SREG_C);
            uint8_t r = (uint8_t)(a + b + c);
            cpu->regs[ins->rd] = r;
            update_flags_add(cpu, a, b, r, c);
            break;
        }
        case AVR_OP_SUB: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t r = (uint8_t)(a - b);
            cpu->regs[ins->rd] = r;
            update_flags_sub(cpu, a, b, r, 0, 0);
            break;
        }
        case AVR_OP_SUBI: {
            uint8_t a = cpu->regs[ins->rd], b = (uint8_t)ins->k;
            uint8_t r = (uint8_t)(a - b);
            cpu->regs[ins->rd] = r;
            update_flags_sub(cpu, a, b, r, 0, 0);
            break;
        }
        case AVR_OP_SBC: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t c = get_bit(cpu->sreg, SREG_C);
            uint8_t r = (uint8_t)(a - b - c);
            cpu->regs[ins->rd] = r;
            update_flags_sub(cpu, a, b, r, c, 1);
            break;
        }
        case AVR_OP_SBCI: {
            uint8_t a = cpu->regs[ins->rd], b = (uint8_t)ins->k;
            uint8_t c = get_bit(cpu->sreg, SREG_C);
            uint8_t r = (uint8_t)(a - b - c);
            cpu->regs[ins->rd] = r;
            update_flags_sub(cpu, a, b, r, c, 1);
            break;
        }
        case AVR_OP_CP: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t r = (uint8_t)(a - b);
            update_flags_sub(cpu, a, b, r, 0, 0);
            break;
        }
        case AVR_OP_CPC: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t c = get_bit(cpu->sreg, SREG_C);
            uint8_t r = (uint8_t)(a - b - c);
            update_flags_sub(cpu, a, b, r, c, 1);
            break;
        }
        case AVR_OP_CPI: {
            uint8_t a = cpu->regs[ins->rd], b = (uint8_t)ins->k;
            uint8_t r = (uint8_t)(a - b);
            update_flags_sub(cpu, a, b, r, 0, 0);
            break;
        }
        case AVR_OP_AND: case AVR_OP_ANDI: {
            uint8_t b = (ins->op == AVR_OP_AND) ? cpu->regs[ins->rr] : (uint8_t)ins->k;
            uint8_t r = cpu->regs[ins->rd] & b;
            cpu->regs[ins->rd] = r; update_flags_logical(cpu, r);
            break;
        }
        case AVR_OP_OR: case AVR_OP_ORI: {
            uint8_t b = (ins->op == AVR_OP_OR) ? cpu->regs[ins->rr] : (uint8_t)ins->k;
            uint8_t r = cpu->regs[ins->rd] | b;
            cpu->regs[ins->rd] = r; update_flags_logical(cpu, r);
            break;
        }
        case AVR_OP_EOR: {
            uint8_t r = cpu->regs[ins->rd] ^ cpu->regs[ins->rr];
            cpu->regs[ins->rd] = r; update_flags_logical(cpu, r);
            break;
        }
        case AVR_OP_COM: {
            uint8_t r = (uint8_t)~cpu->regs[ins->rd];
            cpu->regs[ins->rd] = r;
            set_bit(&cpu->sreg, SREG_C, 1);
            update_flags_logical(cpu, r);
            break;
        }
        case AVR_OP_INC: {
            uint8_t r = (uint8_t)(cpu->regs[ins->rd] + 1);
            cpu->regs[ins->rd] = r;
            set_bit(&cpu->sreg, SREG_V, r == 0x80);
            set_bit(&cpu->sreg, SREG_N, (r & 0x80) != 0);
            set_bit(&cpu->sreg, SREG_Z, r == 0);
            set_bit(&cpu->sreg, SREG_S, ((r & 0x80) != 0) ^ (r == 0x80));
            break;
        }
        case AVR_OP_DEC: {
            uint8_t r = (uint8_t)(cpu->regs[ins->rd] - 1);
            cpu->regs[ins->rd] = r;
            set_bit(&cpu->sreg, SREG_V, r == 0x7F);
            set_bit(&cpu->sreg, SREG_N, (r & 0x80) != 0);
            set_bit(&cpu->sreg, SREG_Z, r == 0);
            set_bit(&cpu->sreg, SREG_S, ((r & 0x80) != 0) ^ (r == 0x7F));
            break;
        }

        /* Control flow */
        case AVR_OP_JMP:  next_pc = (uint16_t)ins->k;  cycles = 3; break;
        case AVR_OP_RJMP: next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; break;
        case AVR_OP_CALL: {
            uint16_t ret = (uint16_t)(cpu->pc + 2);
            atmega128_push(cpu, (uint8_t)(ret & 0xff));
            atmega128_push(cpu, (uint8_t)(ret >> 8));
            next_pc = (uint16_t)ins->k;
            cycles = 4;
            break;
        }
        case AVR_OP_RCALL: {
            uint16_t ret = (uint16_t)(cpu->pc + 1);
            atmega128_push(cpu, (uint8_t)(ret & 0xff));
            atmega128_push(cpu, (uint8_t)(ret >> 8));
            next_pc = (uint16_t)(cpu->pc + 1 + ins->disp);
            cycles = 3;
            break;
        }
        case AVR_OP_RET: case AVR_OP_RETI: {
            uint8_t hi = atmega128_pop(cpu);
            uint8_t lo = atmega128_pop(cpu);
            next_pc = (uint16_t)lo | ((uint16_t)hi << 8);
            if (ins->op == AVR_OP_RETI) set_bit(&cpu->sreg, SREG_I, 1);
            cycles = 4;
            break;
        }
        case AVR_OP_IJMP: next_pc = reg_pair(cpu, 30); cycles = 2; break;
        case AVR_OP_ICALL: {
            uint16_t ret = (uint16_t)(cpu->pc + 1);
            atmega128_push(cpu, (uint8_t)(ret & 0xff));
            atmega128_push(cpu, (uint8_t)(ret >> 8));
            next_pc = reg_pair(cpu, 30);
            cycles = 3;
            break;
        }

        /* Branches */
        case AVR_OP_BRNE: if (!get_bit(cpu->sreg, SREG_Z)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BREQ: if ( get_bit(cpu->sreg, SREG_Z)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRCS: if ( get_bit(cpu->sreg, SREG_C)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRCC: if (!get_bit(cpu->sreg, SREG_C)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRMI: if ( get_bit(cpu->sreg, SREG_N)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRPL: if (!get_bit(cpu->sreg, SREG_N)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRLT: if ( get_bit(cpu->sreg, SREG_S)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRGE: if (!get_bit(cpu->sreg, SREG_S)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;

        /* I/O */
        case AVR_OP_IN:   cpu->regs[ins->rd] = atmega128_data_read(cpu, (uint16_t)(0x20 + ins->k)); break;
        case AVR_OP_OUT:  atmega128_data_write(cpu, (uint16_t)(0x20 + ins->k), cpu->regs[ins->rr]); break;
        case AVR_OP_PUSH: atmega128_push(cpu, cpu->regs[ins->rd]); cycles = 2; break;
        case AVR_OP_POP:  cpu->regs[ins->rd] = atmega128_pop(cpu); cycles = 2; break;
        case AVR_OP_LDS: {
            cpu->regs[ins->rd] = atmega128_data_read(cpu, ins->k);
            cycles = 2;
            break;
        }
        case AVR_OP_STS: {
            atmega128_data_write(cpu, ins->k, cpu->regs[ins->rr]);
            cycles = 2;
            break;
        }

        /* LPM / ELPM — read from flash program memory.
         * LPM variants use Z (16-bit) so they always hit the 128 KB
         * flash array without an explicit bounds check. */
        case AVR_OP_LPM: {
            uint16_t z = reg_pair(cpu, 30);
            cpu->regs[0] = cpu->flash[z];
            cycles = 3;
            break;
        }
        case AVR_OP_LPM_Z: {
            uint16_t z = reg_pair(cpu, 30);
            cpu->regs[ins->rd] = cpu->flash[z];
            cycles = 3;
            break;
        }
        case AVR_OP_LPM_ZP: {
            uint16_t z = reg_pair(cpu, 30);
            cpu->regs[ins->rd] = cpu->flash[z];
            set_reg_pair(cpu, 30, (uint16_t)(z + 1));
            cycles = 3;
            break;
        }
        case AVR_OP_ELPM_ZP: {
            uint32_t z = (uint32_t)reg_pair(cpu, 30) | ((uint32_t)cpu->rampz << 16);
            cpu->regs[ins->rd] = (z < ATMEGA128_FLASH_BYTES) ? cpu->flash[z] : 0;
            z++;
            set_reg_pair(cpu, 30, (uint16_t)(z & 0xFFFF));
            cpu->rampz = (uint8_t)((z >> 16) & 0x01);
            cycles = 3;
            break;
        }
        case AVR_OP_ELPM_Z: {
            uint32_t z = (uint32_t)reg_pair(cpu, 30) | ((uint32_t)cpu->rampz << 16);
            cpu->regs[ins->rd] = (z < ATMEGA128_FLASH_BYTES) ? cpu->flash[z] : 0;
            cycles = 3;
            break;
        }

        /* ST X/Y/Z with post-inc / pre-dec / plain. */
        case AVR_OP_ST_X:  atmega128_data_write(cpu, reg_pair(cpu, 26), cpu->regs[ins->rr]); cycles = 2; break;
        case AVR_OP_ST_XP: {
            uint16_t x = reg_pair(cpu, 26);
            atmega128_data_write(cpu, x, cpu->regs[ins->rr]);
            set_reg_pair(cpu, 26, (uint16_t)(x + 1));
            cycles = 2;
            break;
        }
        case AVR_OP_ST_MX: {
            uint16_t x = (uint16_t)(reg_pair(cpu, 26) - 1);
            set_reg_pair(cpu, 26, x);
            atmega128_data_write(cpu, x, cpu->regs[ins->rr]);
            cycles = 2;
            break;
        }
        case AVR_OP_ST_Y:  atmega128_data_write(cpu, reg_pair(cpu, 28), cpu->regs[ins->rr]); cycles = 2; break;
        case AVR_OP_ST_YP: {
            uint16_t y = reg_pair(cpu, 28);
            atmega128_data_write(cpu, y, cpu->regs[ins->rr]);
            set_reg_pair(cpu, 28, (uint16_t)(y + 1));
            cycles = 2;
            break;
        }
        case AVR_OP_ST_MY: {
            uint16_t y = (uint16_t)(reg_pair(cpu, 28) - 1);
            set_reg_pair(cpu, 28, y);
            atmega128_data_write(cpu, y, cpu->regs[ins->rr]);
            cycles = 2;
            break;
        }
        case AVR_OP_STD_Y: atmega128_data_write(cpu, (uint16_t)(reg_pair(cpu, 28) + ins->k), cpu->regs[ins->rr]); cycles = 2; break;
        case AVR_OP_ST_Z:  atmega128_data_write(cpu, reg_pair(cpu, 30), cpu->regs[ins->rr]); cycles = 2; break;
        case AVR_OP_ST_ZP: {
            uint16_t z = reg_pair(cpu, 30);
            atmega128_data_write(cpu, z, cpu->regs[ins->rr]);
            set_reg_pair(cpu, 30, (uint16_t)(z + 1));
            cycles = 2;
            break;
        }
        case AVR_OP_ST_MZ: {
            uint16_t z = (uint16_t)(reg_pair(cpu, 30) - 1);
            set_reg_pair(cpu, 30, z);
            atmega128_data_write(cpu, z, cpu->regs[ins->rr]);
            cycles = 2;
            break;
        }
        case AVR_OP_STD_Z: atmega128_data_write(cpu, (uint16_t)(reg_pair(cpu, 30) + ins->k), cpu->regs[ins->rr]); cycles = 2; break;

        /* LD X/Y/Z with post-inc / pre-dec / plain. */
        case AVR_OP_LD_X:  cpu->regs[ins->rd] = atmega128_data_read(cpu, reg_pair(cpu, 26)); cycles = 2; break;
        case AVR_OP_LD_XP: {
            uint16_t x = reg_pair(cpu, 26);
            cpu->regs[ins->rd] = atmega128_data_read(cpu, x);
            set_reg_pair(cpu, 26, (uint16_t)(x + 1));
            cycles = 2;
            break;
        }
        case AVR_OP_LD_MX: {
            uint16_t x = (uint16_t)(reg_pair(cpu, 26) - 1);
            set_reg_pair(cpu, 26, x);
            cpu->regs[ins->rd] = atmega128_data_read(cpu, x);
            cycles = 2;
            break;
        }
        case AVR_OP_LD_Y:  cpu->regs[ins->rd] = atmega128_data_read(cpu, reg_pair(cpu, 28)); cycles = 2; break;
        case AVR_OP_LD_YP: {
            uint16_t y = reg_pair(cpu, 28);
            cpu->regs[ins->rd] = atmega128_data_read(cpu, y);
            set_reg_pair(cpu, 28, (uint16_t)(y + 1));
            cycles = 2;
            break;
        }
        case AVR_OP_LD_MY: {
            uint16_t y = (uint16_t)(reg_pair(cpu, 28) - 1);
            set_reg_pair(cpu, 28, y);
            cpu->regs[ins->rd] = atmega128_data_read(cpu, y);
            cycles = 2;
            break;
        }
        case AVR_OP_LDD_Y: cpu->regs[ins->rd] = atmega128_data_read(cpu, (uint16_t)(reg_pair(cpu, 28) + ins->k)); cycles = 2; break;
        case AVR_OP_LD_Z:  cpu->regs[ins->rd] = atmega128_data_read(cpu, reg_pair(cpu, 30)); cycles = 2; break;
        case AVR_OP_LD_ZP: {
            uint16_t z = reg_pair(cpu, 30);
            cpu->regs[ins->rd] = atmega128_data_read(cpu, z);
            set_reg_pair(cpu, 30, (uint16_t)(z + 1));
            cycles = 2;
            break;
        }
        case AVR_OP_LD_MZ: {
            uint16_t z = (uint16_t)(reg_pair(cpu, 30) - 1);
            set_reg_pair(cpu, 30, z);
            cpu->regs[ins->rd] = atmega128_data_read(cpu, z);
            cycles = 2;
            break;
        }
        case AVR_OP_LDD_Z: cpu->regs[ins->rd] = atmega128_data_read(cpu, (uint16_t)(reg_pair(cpu, 30) + ins->k)); cycles = 2; break;

        /* Skip-next-instruction family. The skipped instruction may be
         * 1 or 2 words — decode it to determine size. */
        case AVR_OP_SBRS: {
            if ((cpu->regs[ins->rr] >> ins->bit) & 1) {
                avr_insn_t nx;
                int n = avr_isa_decode(cpu->flash, next_pc, &nx);
                next_pc = (uint16_t)(next_pc + n);
                cycles = (n == 2) ? 3 : 2;
            }
            break;
        }
        case AVR_OP_SBRC: {
            if (!((cpu->regs[ins->rr] >> ins->bit) & 1)) {
                avr_insn_t nx;
                int n = avr_isa_decode(cpu->flash, next_pc, &nx);
                next_pc = (uint16_t)(next_pc + n);
                cycles = (n == 2) ? 3 : 2;
            }
            break;
        }
        case AVR_OP_CPSE: {
            if (cpu->regs[ins->rd] == cpu->regs[ins->rr]) {
                avr_insn_t nx;
                int n = avr_isa_decode(cpu->flash, next_pc, &nx);
                next_pc = (uint16_t)(next_pc + n);
                cycles = (n == 2) ? 3 : 2;
            }
            break;
        }
        case AVR_OP_SBIS: {
            uint8_t v = atmega128_data_read(cpu, (uint16_t)(0x20 + ins->k));
            if ((v >> ins->bit) & 1) {
                avr_insn_t nx;
                int n = avr_isa_decode(cpu->flash, next_pc, &nx);
                next_pc = (uint16_t)(next_pc + n);
                cycles = (n == 2) ? 3 : 2;
            } else {
                cycles = 2;
            }
            break;
        }
        case AVR_OP_SBIC: {
            uint8_t v = atmega128_data_read(cpu, (uint16_t)(0x20 + ins->k));
            if (!((v >> ins->bit) & 1)) {
                avr_insn_t nx;
                int n = avr_isa_decode(cpu->flash, next_pc, &nx);
                next_pc = (uint16_t)(next_pc + n);
                cycles = (n == 2) ? 3 : 2;
            } else {
                cycles = 2;
            }
            break;
        }

        /* More branches (BRVS/BRVC/BRHS/BRHC/BRTS/BRTC/BRIE/BRID) */
        case AVR_OP_BRVS: if ( get_bit(cpu->sreg, SREG_V)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRVC: if (!get_bit(cpu->sreg, SREG_V)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRHS: if ( get_bit(cpu->sreg, SREG_H)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRHC: if (!get_bit(cpu->sreg, SREG_H)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRTS: if ( get_bit(cpu->sreg, SREG_T)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRTC: if (!get_bit(cpu->sreg, SREG_T)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRIE: if ( get_bit(cpu->sreg, SREG_I)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRID: if (!get_bit(cpu->sreg, SREG_I)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;

        /* Shifts / rotates / bit manipulation */
        case AVR_OP_LSR: {
            uint8_t a = cpu->regs[ins->rd];
            uint8_t r = a >> 1;
            cpu->regs[ins->rd] = r;
            set_bit(&cpu->sreg, SREG_C, a & 1);
            set_bit(&cpu->sreg, SREG_N, 0);
            set_bit(&cpu->sreg, SREG_Z, r == 0);
            set_bit(&cpu->sreg, SREG_V, a & 1);
            set_bit(&cpu->sreg, SREG_S, (a & 1));
            break;
        }
        case AVR_OP_ASR: {
            uint8_t a = cpu->regs[ins->rd];
            uint8_t r = (uint8_t)((a >> 1) | (a & 0x80));
            cpu->regs[ins->rd] = r;
            set_bit(&cpu->sreg, SREG_C, a & 1);
            set_bit(&cpu->sreg, SREG_N, (r & 0x80) != 0);
            set_bit(&cpu->sreg, SREG_Z, r == 0);
            set_bit(&cpu->sreg, SREG_V, ((r & 0x80) != 0) ^ (a & 1));
            set_bit(&cpu->sreg, SREG_S, ((r & 0x80) != 0) ^ (((r & 0x80) != 0) ^ (a & 1)));
            break;
        }
        case AVR_OP_ROR: {
            uint8_t a = cpu->regs[ins->rd];
            uint8_t c = get_bit(cpu->sreg, SREG_C);
            uint8_t r = (uint8_t)((a >> 1) | (c << 7));
            cpu->regs[ins->rd] = r;
            set_bit(&cpu->sreg, SREG_C, a & 1);
            set_bit(&cpu->sreg, SREG_N, (r & 0x80) != 0);
            set_bit(&cpu->sreg, SREG_Z, r == 0);
            set_bit(&cpu->sreg, SREG_V, ((r & 0x80) != 0) ^ (a & 1));
            set_bit(&cpu->sreg, SREG_S, ((r & 0x80) != 0) ^ (((r & 0x80) != 0) ^ (a & 1)));
            break;
        }
        case AVR_OP_SWAP: {
            uint8_t a = cpu->regs[ins->rd];
            cpu->regs[ins->rd] = (uint8_t)((a >> 4) | (a << 4));
            break;
        }
        case AVR_OP_BLD: {
            uint8_t t = get_bit(cpu->sreg, SREG_T);
            cpu->regs[ins->rd] = (uint8_t)((cpu->regs[ins->rd] & ~(1u << ins->bit)) | (t << ins->bit));
            break;
        }
        case AVR_OP_BST: {
            set_bit(&cpu->sreg, SREG_T, (cpu->regs[ins->rd] >> ins->bit) & 1);
            break;
        }
        case AVR_OP_BSET: set_bit(&cpu->sreg, ins->bit, 1); break;
        case AVR_OP_BCLR: set_bit(&cpu->sreg, ins->bit, 0); break;

        /* Multiplication */
        case AVR_OP_MUL: {
            uint16_t r = (uint16_t)((uint16_t)cpu->regs[ins->rd] * (uint16_t)cpu->regs[ins->rr]);
            set_reg_pair(cpu, 0, r);
            set_bit(&cpu->sreg, SREG_C, (r & 0x8000) != 0);
            set_bit(&cpu->sreg, SREG_Z, r == 0);
            cycles = 2;
            break;
        }
        case AVR_OP_MULS: {
            int16_t r = (int16_t)((int8_t)cpu->regs[ins->rd] * (int8_t)cpu->regs[ins->rr]);
            set_reg_pair(cpu, 0, (uint16_t)r);
            set_bit(&cpu->sreg, SREG_C, ((uint16_t)r & 0x8000) != 0);
            set_bit(&cpu->sreg, SREG_Z, r == 0);
            cycles = 2;
            break;
        }

        /* I-bit control */
        case AVR_OP_SEI: set_bit(&cpu->sreg, SREG_I, 1); break;
        case AVR_OP_CLI: set_bit(&cpu->sreg, SREG_I, 0); break;

        /* ADIW/SBIW — word-level arithmetic on reg pairs r24..r30. */
        case AVR_OP_ADIW: {
            uint16_t a = reg_pair(cpu, ins->rd);
            uint16_t r = (uint16_t)(a + ins->k);
            set_reg_pair(cpu, ins->rd, r);
            set_bit(&cpu->sreg, SREG_V, (~a & r & 0x8000) != 0);
            set_bit(&cpu->sreg, SREG_N, (r & 0x8000) != 0);
            set_bit(&cpu->sreg, SREG_Z, r == 0);
            set_bit(&cpu->sreg, SREG_C, (~r & a & 0x8000) != 0);
            set_bit(&cpu->sreg, SREG_S, ((r & 0x8000) != 0) ^ ((~a & r & 0x8000) != 0));
            cycles = 2;
            break;
        }
        case AVR_OP_SBIW: {
            uint16_t a = reg_pair(cpu, ins->rd);
            uint16_t r = (uint16_t)(a - ins->k);
            set_reg_pair(cpu, ins->rd, r);
            set_bit(&cpu->sreg, SREG_V, (a & ~r & 0x8000) != 0);
            set_bit(&cpu->sreg, SREG_N, (r & 0x8000) != 0);
            set_bit(&cpu->sreg, SREG_Z, r == 0);
            set_bit(&cpu->sreg, SREG_C, (r & ~a & 0x8000) != 0);
            set_bit(&cpu->sreg, SREG_S, ((r & 0x8000) != 0) ^ ((a & ~r & 0x8000) != 0));
            cycles = 2;
            break;
        }

        /* SBI / CBI / SBIC / SBIS */
        case AVR_OP_SBI: {
            uint16_t addr = (uint16_t)(0x20 + ins->k);
            uint8_t v = atmega128_data_read(cpu, addr);
            atmega128_data_write(cpu, addr, (uint8_t)(v | (1u << ins->bit)));
            cycles = 2;
            break;
        }
        case AVR_OP_CBI: {
            uint16_t addr = (uint16_t)(0x20 + ins->k);
            uint8_t v = atmega128_data_read(cpu, addr);
            atmega128_data_write(cpu, addr, (uint8_t)(v & ~(1u << ins->bit)));
            cycles = 2;
            break;
        }

        default:
            unimpl_once(ins, cpu->pc);
            break;
    }

    cpu->pc = next_pc;
    cpu->cycles += (uint64_t) cycles;
    return cycles;
}

int avr_interp_step(atmega128_t *cpu) {
    avr_insn_t ins;
    avr_isa_decode(cpu->flash, cpu->pc, &ins);
    return avr_interp_exec(cpu, &ins);
}

#ifndef C_AVRORA_AVR_INTERP_H
#define C_AVRORA_AVR_INTERP_H

#include "avr_isa.h"
#include "atmega128.h"

/* Execute the already-decoded instruction on cpu. Updates regs, PC, SREG,
 * cycles, and data memory. Returns the number of cycles the instruction
 * took. */
int avr_interp_exec(atmega128_t *cpu, const avr_insn_t *ins);

/* Convenience: decode + execute the instruction at cpu->pc. */
int avr_interp_step(atmega128_t *cpu);

#endif

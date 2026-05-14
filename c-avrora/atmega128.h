#ifndef C_AVRORA_ATMEGA128_H
#define C_AVRORA_ATMEGA128_H

#include "avrora.h"

/* SREG bit indices. */
enum {
    SREG_C = 0, SREG_Z, SREG_N, SREG_V, SREG_S, SREG_H, SREG_T, SREG_I,
};

/* I/O register addresses in data space. */
#define IOREG_SPL  0x5D   /* Stack Pointer Low  (I/O 0x3D) */
#define IOREG_SPH  0x5E   /* Stack Pointer High (I/O 0x3E) */
#define IOREG_SREG 0x5F   /* Status Register    (I/O 0x3F) */
/* ATmega128-specific extended I/O registers (above 0x60). */
#define IOREG_RAMPZ 0x5B  /* RAMPZ (I/O 0x3B) — upper address bits for ELPM */

typedef struct {
    uint8_t  regs[ATMEGA128_REG_COUNT];  /* r0..r31 */
    uint8_t  sreg;                       /* status register */
    uint16_t pc;                         /* word address */
    uint16_t sp;                         /* 16-bit SP */
    uint8_t  rampz;                      /* RAMPZ extended address */
    uint8_t *flash;                      /* external, not owned */
    size_t   flash_used;
    uint8_t  data[ATMEGA128_DATA_BYTES]; /* 0x0000..0x10FF (regs + I/O + SRAM) */
    uint64_t cycles;                     /* executed instruction count */
} atmega128_t;

void atmega128_init(atmega128_t *cpu, uint8_t *flash, size_t flash_used,
                    const uint8_t *sram_init);

/* Read/write the data space (covers regs, I/O regs, SRAM). */
uint8_t atmega128_data_read(atmega128_t *cpu, uint16_t addr);
void    atmega128_data_write(atmega128_t *cpu, uint16_t addr, uint8_t val);

/* Stack helpers — push decrements, pop increments, matching AVR hardware. */
void    atmega128_push(atmega128_t *cpu, uint8_t v);
uint8_t atmega128_pop(atmega128_t *cpu);

#endif

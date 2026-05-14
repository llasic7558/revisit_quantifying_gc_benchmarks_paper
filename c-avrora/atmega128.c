#include "atmega128.h"
#include <string.h>

void atmega128_init(atmega128_t *cpu, uint8_t *flash, size_t flash_used,
                    const uint8_t *sram_init) {
    memset(cpu, 0, sizeof *cpu);
    cpu->flash = flash;
    cpu->flash_used = flash_used;
    cpu->pc = 0;
    /* SP starts at RAMEND (highest SRAM byte). On ATmega128 that's 0x10FF. */
    cpu->sp = ATMEGA128_DATA_BYTES - 1;
    cpu->sreg = 0;
    cpu->rampz = 0;
    if (sram_init) {
        memcpy(cpu->data + ATMEGA128_SRAM_BASE, sram_init, ATMEGA128_SRAM_BYTES);
    }
}

uint8_t atmega128_data_read(atmega128_t *cpu, uint16_t addr) {
    if (addr < ATMEGA128_REG_COUNT) return cpu->regs[addr];
    if (addr == IOREG_SREG)  return cpu->sreg;
    if (addr == IOREG_SPL)   return (uint8_t)(cpu->sp & 0xFF);
    if (addr == IOREG_SPH)   return (uint8_t)(cpu->sp >> 8);
    if (addr == IOREG_RAMPZ) return cpu->rampz;
    if (addr < ATMEGA128_DATA_BYTES) return cpu->data[addr];
    return 0;
}

void atmega128_data_write(atmega128_t *cpu, uint16_t addr, uint8_t val) {
    if (addr < ATMEGA128_REG_COUNT) { cpu->regs[addr] = val; return; }
    if (addr == IOREG_SREG)  { cpu->sreg = val; return; }
    if (addr == IOREG_SPL)   { cpu->sp = (uint16_t)((cpu->sp & 0xFF00) | val); return; }
    if (addr == IOREG_SPH)   { cpu->sp = (uint16_t)((cpu->sp & 0x00FF) | ((uint16_t)val << 8)); return; }
    if (addr == IOREG_RAMPZ) { cpu->rampz = val; return; }
    if (addr < ATMEGA128_DATA_BYTES) cpu->data[addr] = val;
}

void atmega128_push(atmega128_t *cpu, uint8_t v) {
    if (cpu->sp < ATMEGA128_DATA_BYTES) cpu->data[cpu->sp] = v;
    cpu->sp--;
}

uint8_t atmega128_pop(atmega128_t *cpu) {
    cpu->sp++;
    return (cpu->sp < ATMEGA128_DATA_BYTES) ? cpu->data[cpu->sp] : 0;
}

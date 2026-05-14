/* test_avr_interp_main.c — integration test: step CntToRfm.elf a few
 * instructions and verify register state + PC + cycle count match what
 * we expect from the golden trace. */

#include "avr_interp.h"
#include "elf_loader.h"
#include <stdio.h>
#include <string.h>

#define CHK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } \
} while (0)

int main(int argc, char **argv) {
    const char *elf = "../dacapo-23.11-MR2-chopin/dat/avrora/tinyos/CntToRfm.elf";
    if (argc > 1) elf = argv[1];

    elf_image_t img;
    char err[256] = {0};
    CHK(elf_load(elf, &img, err, sizeof err) == 0, err);

    atmega128_t cpu;
    atmega128_init(&cpu, img.flash, img.flash_used, img.sram_init);

    /* Step 1: jmp 444. Takes 3 cycles, PC goes from 0x0000 to 0x01BC. */
    avr_interp_step(&cpu);
    CHK(cpu.pc == 0x01BC, "after jmp: pc should be 0x01BC (word 444)");
    CHK(cpu.cycles == 3, "jmp takes 3 cycles");

    /* Step 2: eor r1, r1. 1 cycle, r1 = 0, Z=1. */
    avr_interp_step(&cpu);
    CHK(cpu.regs[1] == 0, "after eor r1,r1: r1 should be 0");
    CHK(cpu.cycles == 4, "eor takes 1 cycle (total 4)");
    CHK(((cpu.sreg >> SREG_Z) & 1) == 1, "Z flag should be set after eor r1,r1");

    /* Step 3: out 63, r1. Writes SREG = 0. 1 cycle. */
    avr_interp_step(&cpu);
    CHK(cpu.sreg == 0, "out 63, r1 should write 0 to SREG");
    CHK(cpu.cycles == 5, "out takes 1 cycle (total 5)");

    /* Step 4: ldi r28, 255. 1 cycle. */
    avr_interp_step(&cpu);
    CHK(cpu.regs[28] == 255, "ldi r28, 255 should set r28 to 255");
    CHK(cpu.cycles == 6, "ldi takes 1 cycle (total 6)");

    /* Step 5: ldi r29, 16. */
    avr_interp_step(&cpu);
    CHK(cpu.regs[29] == 16, "ldi r29, 16 should set r29 to 16");

    /* Step 6: out 62, r29. Writes SPH = 16. SP = 0x10FF still (SPL not set yet). */
    avr_interp_step(&cpu);
    CHK((cpu.sp >> 8) == 16, "SPH should be 16 after out 62, r29");

    /* Step 7: out 61, r28. Writes SPL = 255. SP = 0x10FF. */
    avr_interp_step(&cpu);
    CHK(cpu.sp == 0x10FF, "SP should be 0x10FF after SPL/SPH init");

    elf_image_free(&img);
    fprintf(stderr, "test_avr_interp_main: OK\n");
    return 0;
}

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
    int rc = elf_load(elf, &img, err, sizeof err);
    CHK(rc == 0, err[0] ? err : "elf_load returned nonzero");
    CHK(img.flash != NULL, "flash not allocated");
    CHK(img.sram_init != NULL, "sram_init not allocated");
    CHK(img.entry_pc == 0, "entry_pc expected to be 0 (AVR reset vector)");
    CHK(img.flash_used > 0, "flash_used must be > 0 — no code loaded");
    CHK(img.flash_used < ATMEGA128_FLASH_BYTES, "flash_used larger than total flash");

    /* Interrupt vector table: first word at flash[0..1] must be a jmp/rjmp
     * to the reset handler. In AVR the first instruction at 0x0000 is
     * either rjmp (0xc0..) or jmp (0x940c/0x940d). */
    uint8_t lo = img.flash[0];
    uint8_t hi = img.flash[1];
    int is_rjmp = (hi & 0xF0) == 0xC0;
    int is_jmp  = (lo == 0x0C || lo == 0x0D) && (hi == 0x94);
    CHK(is_rjmp || is_jmp, "reset vector is not rjmp/jmp");

    /* CntToRfm specifically should be JMP 444 (0x940C 0x01BC). */
    if (strstr(elf, "CntToRfm.elf") != NULL) {
        CHK(img.flash[0] == 0x0C && img.flash[1] == 0x94, "CntToRfm reset: expected 0x940C");
        CHK(img.flash[2] == 0xBC && img.flash[3] == 0x01, "CntToRfm reset target: expected 0x01BC");
    }

    elf_image_free(&img);
    fprintf(stderr, "test_elf_loader_main: OK\n");
    return 0;
}

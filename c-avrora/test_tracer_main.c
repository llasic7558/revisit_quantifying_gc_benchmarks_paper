/* test_tracer_main.c — verify the tracer emits the exact canonical
 * format expected by normalize_trace.py and golden/trace_*. */

#include "tracer.h"
#include "avr_interp.h"
#include "elf_loader.h"
#include <stdio.h>
#include <string.h>

#define CHK(c, m) do { if (!(c)) { fprintf(stderr,"FAIL: %s\n", m); return 1; } } while(0)

int main(int argc, char **argv) {
    const char *elf = "../dacapo-23.11-MR2-chopin/dat/avrora/tinyos/CntToRfm.elf";
    if (argc > 1) elf = argv[1];

    elf_image_t img;
    char err[256] = {0};
    CHK(elf_load(elf, &img, err, sizeof err) == 0, err);

    atmega128_t cpu;
    atmega128_init(&cpu, img.flash, img.flash_used, img.sram_init);

    char buf[2048] = {0};
    FILE *mf = fmemopen(buf, sizeof buf, "w");
    CHK(mf != NULL, "fmemopen");

    tracer_t t;
    tracer_init(&t, mf, 5);

    for (int i = 0; i < 5; i++) {
        avr_insn_t ins;
        avr_isa_decode(cpu.flash, cpu.pc, &ins);
        tracer_emit(&t, &cpu, &ins);
        avr_interp_exec(&cpu, &ins);
    }

    fflush(mf);
    fclose(mf);

    /* Expected lines, exactly as in golden/trace_CntToRfm_mote0.txt */
    const char *expected[] = {
        "# c-avrora tier-A trace v1",
        "# fields: cycles pc mnemonic operands",
        "0 0x0000 jmp 444",
        "3 0x0378 eor r1, r1",
        "4 0x037A out 63, r1",
        "5 0x037C ldi r28, 255",
        "6 0x037E ldi r29, 16",
        NULL
    };
    for (const char **p = expected; *p; p++) {
        if (strstr(buf, *p) == NULL) {
            fprintf(stderr, "FAIL: expected line not found: %s\n", *p);
            fprintf(stderr, "Actual output:\n%s\n", buf);
            elf_image_free(&img);
            return 1;
        }
    }

    elf_image_free(&img);
    fprintf(stderr, "test_tracer_main: OK\n");
    return 0;
}

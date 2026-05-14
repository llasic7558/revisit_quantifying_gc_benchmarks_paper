/* avrora.c — Phase 1 CLI driver.
 *
 * Phase 1 scope: load ONE ELF, run a single simulated ATmega128, emit a
 * tier-A trace for the first N instructions, exit. No peripherals, no
 * radio, no threading. Future phases (2+) add multi-mote, peripherals,
 * and the real sensor-network loop.
 */

#include "elf_loader.h"
#include "atmega128.h"
#include "avr_interp.h"
#include "avr_isa.h"
#include "tracer.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s [options] <elf-file>\n"
        "\n"
        "Phase 1 options:\n"
        "  --trace=N         Emit tier-A trace for first N instructions (default 0)\n"
        "  --trace-out=PATH  Write trace to PATH (default: stdout)\n"
        "  --alloc-stats     Dump allocation counters on exit\n"
        "  --quiet           Suppress non-essential output\n"
        "\n"
        "Other DaCapo CLI args are accepted for forward-compatibility but\n"
        "ignored in Phase 1.\n", prog);
}

int main(int argc, char **argv) {
    unsigned trace_n = 0;
    const char *trace_out = NULL;
    int alloc_stats = 0;
    int quiet = 0;
    const char *elf_path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--trace=", 8) == 0) {
            trace_n = (unsigned) strtoul(argv[i] + 8, NULL, 10);
        } else if (strncmp(argv[i], "--trace-out=", 12) == 0) {
            trace_out = argv[i] + 12;
        } else if (strcmp(argv[i], "--alloc-stats") == 0) {
            alloc_stats = 1;
        } else if (strcmp(argv[i], "--quiet") == 0) {
            quiet = 1;
        } else if (argv[i][0] != '-') {
            elf_path = argv[i];
        } else if (strncmp(argv[i], "-nodecount=", 11) == 0 ||
                   strncmp(argv[i], "-seconds=", 9) == 0 ||
                   strncmp(argv[i], "-platform=", 10) == 0 ||
                   strncmp(argv[i], "-simulation=", 12) == 0 ||
                   strncmp(argv[i], "-stagger-start=", 15) == 0) {
            /* Accepted for CLI-compat with DaCapo args; ignored in Phase 1. */
        } else {
            fprintf(stderr, "unknown arg: %s\n", argv[i]);
            usage(argv[0]);
            return 2;
        }
    }
    if (!elf_path) {
        usage(argv[0]);
        return 2;
    }

    track_allocs = alloc_stats;

    elf_image_t img;
    char err[256];
    if (elf_load(elf_path, &img, err, sizeof err) != 0) {
        fprintf(stderr, "elf_load failed: %s\n", err);
        return 1;
    }

    atmega128_t cpu;
    atmega128_init(&cpu, img.flash, img.flash_used, img.sram_init);

    FILE *tf = NULL;
    tracer_t tracer;
    if (trace_n > 0) {
        tf = trace_out ? fopen(trace_out, "w") : stdout;
        if (!tf) {
            fprintf(stderr, "cannot open trace output %s\n",
                    trace_out ? trace_out : "stdout");
            elf_image_free(&img);
            return 1;
        }
        tracer_init(&tracer, tf, trace_n);
    }

    if (trace_n > 0) {
        while (!tracer_done(&tracer)) {
            avr_insn_t ins;
            avr_isa_decode(cpu.flash, cpu.pc, &ins);
            tracer_emit(&tracer, &cpu, &ins);
            avr_interp_exec(&cpu, &ins);
        }
    }

    if (tf && tf != stdout) fclose(tf);

    if (alloc_stats && !quiet) {
        fprintf(stderr, "alloc_count=%ld alloc_bytes=%ld free_count=%ld\n",
                alloc_count, alloc_bytes, free_count);
    }

    elf_image_free(&img);
    return 0;
}

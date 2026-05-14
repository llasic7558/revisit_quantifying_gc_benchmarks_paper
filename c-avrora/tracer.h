#ifndef C_AVRORA_TRACER_H
#define C_AVRORA_TRACER_H

#include "atmega128.h"
#include "avr_isa.h"
#include <stdio.h>

typedef struct {
    FILE *out;
    unsigned max_instructions;
    unsigned emitted;
    int      header_written;
} tracer_t;

void tracer_init(tracer_t *t, FILE *out, unsigned max_instructions);
/* Emit one canonical line matching normalize_trace.py v1 format. */
void tracer_emit(tracer_t *t, const atmega128_t *cpu, const avr_insn_t *ins);
int  tracer_done(const tracer_t *t);

#endif

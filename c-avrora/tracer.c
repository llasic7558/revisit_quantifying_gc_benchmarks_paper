#include "tracer.h"
#include <stdio.h>

void tracer_init(tracer_t *t, FILE *out, unsigned max_instructions) {
    t->out = out;
    t->max_instructions = max_instructions;
    t->emitted = 0;
    t->header_written = 0;
}

static void write_header(tracer_t *t) {
    fputs("# c-avrora tier-A trace v1\n", t->out);
    fputs("# fields: cycles pc mnemonic operands\n", t->out);
    t->header_written = 1;
}

void tracer_emit(tracer_t *t, const atmega128_t *cpu, const avr_insn_t *ins) {
    if (tracer_done(t)) return;
    if (!t->header_written) write_header(t);

    char ops[64];
    avr_isa_format_operands(ins, ops, sizeof ops);

    /* PC is the word address. The trace file prints it as a 4-digit
     * uppercase hex byte address (i.e. PC * 2), matching avrora. */
    unsigned pc_byte = (unsigned)(cpu->pc * 2);

    if (ops[0] == '\0') {
        fprintf(t->out, "%llu 0x%04X %s\n",
                (unsigned long long) cpu->cycles,
                pc_byte,
                avr_isa_mnemonic(ins->op));
    } else {
        fprintf(t->out, "%llu 0x%04X %s %s\n",
                (unsigned long long) cpu->cycles,
                pc_byte,
                avr_isa_mnemonic(ins->op),
                ops);
    }
    t->emitted++;
}

int tracer_done(const tracer_t *t) {
    return t->emitted >= t->max_instructions;
}

#include "avr_isa.h"
#include <stdio.h>
#include <string.h>

#define CHK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } \
} while (0)

static void put16(uint8_t *flash, uint16_t pc_word, uint16_t w) {
    flash[pc_word*2]     = (uint8_t)(w & 0xff);
    flash[pc_word*2 + 1] = (uint8_t)(w >> 8);
}

/* Assert that decode+mnemonic+operand formatting produces the expected
 * canonical avrora string. */
static int check_decode(uint16_t w, uint16_t w_ext, const char *want_mnem,
                        const char *want_ops, const char *tag) {
    uint8_t flash[8] = {0};
    put16(flash, 0, w);
    put16(flash, 1, w_ext);
    avr_insn_t ins;
    avr_isa_decode(flash, 0, &ins);
    const char *got_mnem = avr_isa_mnemonic(ins.op);
    if (strcmp(got_mnem, want_mnem) != 0) {
        fprintf(stderr, "FAIL %s: mnemonic got=%s want=%s (w=0x%04x op=%d)\n",
                tag, got_mnem, want_mnem, w, (int) ins.op);
        return 1;
    }
    char buf[64];
    avr_isa_format_operands(&ins, buf, sizeof buf);
    if (strcmp(buf, want_ops) != 0) {
        fprintf(stderr, "FAIL %s: operands got='%s' want='%s'\n",
                tag, buf, want_ops);
        return 1;
    }
    return 0;
}

int main(void) {
    int r = 0;

    /* Opcodes anchored against golden/trace_CntToRfm_mote0.txt */
    r |= check_decode(0x940C, 0x01BC, "jmp",     "444",       "jmp 444");
    r |= check_decode(0x2411, 0,      "eor",     "r1, r1",    "eor r1, r1");
    r |= check_decode(0xBE1F, 0,      "out",     "63, r1",    "out 63, r1");
    r |= check_decode(0xEFCF, 0,      "ldi",     "r28, 255",  "ldi r28, 255");
    r |= check_decode(0xE1D0, 0,      "ldi",     "r29, 16",   "ldi r29, 16");
    r |= check_decode(0xBFDE, 0,      "out",     "62, r29",   "out 62, r29");
    r |= check_decode(0xBFCD, 0,      "out",     "61, r28",   "out 61, r28");
    r |= check_decode(0xE011, 0,      "ldi",     "r17, 1",    "ldi r17, 1");
    r |= check_decode(0xE0A0, 0,      "ldi",     "r26, 0",    "ldi r26, 0");
    r |= check_decode(0xE0B1, 0,      "ldi",     "r27, 1",    "ldi r27, 1");
    r |= check_decode(0xE0E4, 0,      "ldi",     "r30, 4",    "ldi r30, 4");
    r |= check_decode(0xE2F4, 0,      "ldi",     "r31, 36",   "ldi r31, 36");
    r |= check_decode(0xE000, 0,      "ldi",     "r16, 0",    "ldi r16, 0");
    r |= check_decode(0xBF0B, 0,      "out",     "59, r16",   "out 59, r16");
    r |= check_decode(0xC002, 0,      "rjmp",    "2",         "rjmp 2");
    r |= check_decode(0x30A4, 0,      "cpi",     "r26, 4",    "cpi r26, 4");
    r |= check_decode(0x07B1, 0,      "cpc",     "r27, r17",  "cpc r27, r17");
    r |= check_decode(0xF7D9, 0,      "brne",    "-5",        "brne -5");
    r |= check_decode(0x9007, 0,      "elpmpi",  "r0, Z",     "elpmpi r0, Z");
    r |= check_decode(0x920D, 0,      "stpi",    "X, r0",     "stpi X, r0");

    /* A few sanity anchors for opcodes not in the first 30 lines */
    r |= check_decode(0x0000, 0,      "nop",     "",          "nop");
    r |= check_decode(0x9508, 0,      "ret",     "",          "ret");
    r |= check_decode(0x94F8, 0,      "cli",     "",          "cli");
    r |= check_decode(0x9478, 0,      "sei",     "",          "sei");

    if (r != 0) return 1;
    fprintf(stderr, "test_avr_isa_main: OK\n");
    return 0;
}

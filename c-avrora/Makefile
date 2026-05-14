# c-avrora Makefile — Phase 1 skeleton.
CC       ?= cc
CFLAGS   ?= -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes
LDFLAGS  ?=
LDLIBS   ?= -lm -lpthread

SRC_CORE = alloc_track.c elf_loader.c avr_isa.c atmega128.c avr_interp.c tracer.c
OBJ_CORE = $(SRC_CORE:.c=.o)

TESTS = test_elf_loader_main test_avr_isa_main test_avr_interp_main test_tracer_main

.PHONY: all test test-unit test-trace clean help

all: avrora

avrora: avrora.c $(OBJ_CORE)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

%.o: %.c avrora.h
	$(CC) $(CFLAGS) -c -o $@ $<

test_elf_loader_main: test_elf_loader_main.c elf_loader.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

test_avr_isa_main: test_avr_isa_main.c avr_isa.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

test_avr_interp_main: test_avr_interp_main.c avr_interp.o avr_isa.o atmega128.o elf_loader.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

test_tracer_main: test_tracer_main.c tracer.o avr_interp.o avr_isa.o atmega128.o elf_loader.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

test-unit: $(TESTS)
	@for t in $(TESTS); do echo "==> $$t"; ./$$t || exit 1; done

TRACE_SIZE = 10000
CNT_ELF    = ../dacapo-23.11-MR2-chopin/dat/avrora/tinyos/CntToRfm.elf

test-trace: avrora
	@mkdir -p scratch
	./avrora --trace=$(TRACE_SIZE) --trace-out=scratch/trace_CntToRfm_mote0.txt $(CNT_ELF)
	diff -u golden/trace_CntToRfm_mote0.txt scratch/trace_CntToRfm_mote0.txt
	@echo "==> test-trace OK"

test: test-unit

clean:
	rm -f $(OBJ_CORE) $(TESTS) avrora

help:
	@echo "Targets: all test test-unit test-trace clean"

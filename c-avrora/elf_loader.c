/* elf_loader.c — minimal ELF32 AVR loader.
 *
 * Parses just enough ELF to populate an elf_image_t:
 *   - ELF header (EI_MAG, EI_CLASS=32, EM_AVR)
 *   - Program header table (only PT_LOAD entries)
 *   - Copies each LOAD segment into flash[] at p_paddr, or into
 *     sram_init[] if p_vaddr falls in the AVR data space (>= 0x800000
 *     per the avr-gcc convention; bit 23 set).
 *
 * This is sufficient for the TinyOS ELFs DaCapo ships: they are statically
 * linked and have no relocations. The caller owns the returned buffers.
 */

#include "elf_loader.h"
#include <stdio.h>
#include <string.h>

#define EI_NIDENT 16
#define PT_LOAD   1
#define EM_AVR    83
#define ELFCLASS32 1

/* AVR data-space addresses have the high bit (bit 23 of a 24-bit load address)
 * set via the 0x800000 offset. See the avr-gcc binutils linker script. */
#define AVR_DATA_TAG 0x00800000u

typedef struct __attribute__((packed)) {
    uint8_t  e_ident[EI_NIDENT];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint32_t e_entry;
    uint32_t e_phoff;
    uint32_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} Elf32_Ehdr;

typedef struct __attribute__((packed)) {
    uint32_t p_type;
    uint32_t p_offset;
    uint32_t p_vaddr;
    uint32_t p_paddr;
    uint32_t p_filesz;
    uint32_t p_memsz;
    uint32_t p_flags;
    uint32_t p_align;
} Elf32_Phdr;

static int fail(char *err, size_t errsz, const char *msg) {
    if (err && errsz) {
        snprintf(err, errsz, "%s", msg);
    }
    return -1;
}

int elf_load(const char *path, elf_image_t *out, char *err, size_t errsz) {
    memset(out, 0, sizeof *out);

    FILE *f = fopen(path, "rb");
    if (!f) return fail(err, errsz, "cannot open ELF file");

    Elf32_Ehdr eh;
    if (fread(&eh, sizeof eh, 1, f) != 1) {
        fclose(f);
        return fail(err, errsz, "short read on ELF header");
    }
    if (!(eh.e_ident[0] == 0x7f && eh.e_ident[1] == 'E' &&
          eh.e_ident[2] == 'L' && eh.e_ident[3] == 'F')) {
        fclose(f);
        return fail(err, errsz, "not an ELF file");
    }
    if (eh.e_ident[4] != ELFCLASS32) {
        fclose(f);
        return fail(err, errsz, "not ELF32");
    }
    if (eh.e_machine != EM_AVR) {
        fclose(f);
        return fail(err, errsz, "not EM_AVR");
    }
    if (eh.e_phentsize < sizeof(Elf32_Phdr)) {
        fclose(f);
        return fail(err, errsz, "unexpected phentsize");
    }

    out->flash     = (uint8_t *) TRACKED_CALLOC(1, ATMEGA128_FLASH_BYTES);
    out->sram_init = (uint8_t *) TRACKED_CALLOC(1, ATMEGA128_SRAM_BYTES);
    if (!out->flash || !out->sram_init) {
        fclose(f);
        elf_image_free(out);
        return fail(err, errsz, "oom allocating flash/sram");
    }
    out->entry_pc = (uint16_t) (eh.e_entry / 2); /* AVR PC is word-addressed */

    Elf32_Phdr ph;
    for (unsigned i = 0; i < eh.e_phnum; i++) {
        if (fseek(f, (long)(eh.e_phoff + i * (uint32_t)eh.e_phentsize), SEEK_SET) != 0) {
            fclose(f); elf_image_free(out);
            return fail(err, errsz, "seek phdr");
        }
        if (fread(&ph, sizeof ph, 1, f) != 1) {
            fclose(f); elf_image_free(out);
            return fail(err, errsz, "short read phdr");
        }
        if (ph.p_type != PT_LOAD || ph.p_filesz == 0) continue;

        uint32_t addr = ph.p_paddr;
        int is_data = (ph.p_vaddr & AVR_DATA_TAG) != 0;

        if (is_data) {
            uint32_t sram_off = (ph.p_vaddr & ~AVR_DATA_TAG) - ATMEGA128_SRAM_BASE;
            if (sram_off + ph.p_filesz > ATMEGA128_SRAM_BYTES) {
                fclose(f); elf_image_free(out);
                return fail(err, errsz, "data segment overflows SRAM");
            }
            if (fseek(f, (long)ph.p_offset, SEEK_SET) != 0 ||
                fread(out->sram_init + sram_off, ph.p_filesz, 1, f) != 1) {
                fclose(f); elf_image_free(out);
                return fail(err, errsz, "read .data");
            }
            out->data_size += ph.p_filesz;
            /* .bss is p_memsz - p_filesz, already zero from calloc */
            out->bss_size += (size_t)(ph.p_memsz - ph.p_filesz);
        } else {
            if (addr + ph.p_filesz > ATMEGA128_FLASH_BYTES) {
                fclose(f); elf_image_free(out);
                return fail(err, errsz, "text segment overflows flash");
            }
            if (fseek(f, (long)ph.p_offset, SEEK_SET) != 0 ||
                fread(out->flash + addr, ph.p_filesz, 1, f) != 1) {
                fclose(f); elf_image_free(out);
                return fail(err, errsz, "read .text");
            }
            size_t end = (size_t)addr + ph.p_filesz;
            if (end > out->flash_used) out->flash_used = end;
        }
    }

    fclose(f);
    return 0;
}

void elf_image_free(elf_image_t *img) {
    if (!img) return;
    TRACKED_FREE(img->flash);
    TRACKED_FREE(img->sram_init);
    img->flash = NULL;
    img->sram_init = NULL;
    img->flash_used = 0;
    img->data_size = 0;
    img->bss_size = 0;
    img->entry_pc = 0;
}

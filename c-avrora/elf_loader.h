#ifndef C_AVRORA_ELF_LOADER_H
#define C_AVRORA_ELF_LOADER_H

#include "avrora.h"

typedef struct {
    uint8_t  *flash;       /* ATMEGA128_FLASH_BYTES, owned */
    uint8_t  *sram_init;   /* ATMEGA128_SRAM_BYTES, owned — contents after reset */
    uint16_t  entry_pc;    /* word address of reset vector (typically 0) */
    size_t    flash_used;  /* highest flash byte written + 1 */
    size_t    data_size;   /* bytes of initialized .data copied into sram_init */
    size_t    bss_size;    /* bytes of .bss zero-fill within sram_init */
} elf_image_t;

/* Load an AVR ELF32 file. Returns 0 on success, nonzero on error.
 * On success, caller owns `*out` and must call elf_image_free. */
int elf_load(const char *path, elf_image_t *out, char *err, size_t errsz);
void elf_image_free(elf_image_t *img);

#endif /* C_AVRORA_ELF_LOADER_H */

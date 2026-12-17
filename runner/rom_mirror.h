#ifndef ROM_MIRROR_H
#define ROM_MIRROR_H

#include <stdint.h>

/*
 * Replica a imagem de ROM em todo o buffer, com periodo = len.
 * Modela cartucho que nao decodifica os bits de endereco altos:
 *   Golden Axe (len = 0x80000): $090000 -> $010000
 *
 * - rom == NULL, len == 0 ou len >= cap : no-op, retorna 0
 * - len <  cap                          : preenche [len, cap) com rom[i % len]
 *
 * O periodo e SEMPRE len (modulo real), nunca mascara: se len nao for
 * potencia de 2, mascara seria bug.
 */
static inline uint32_t glue_rom_mirror(uint8_t *rom, uint32_t cap, uint32_t len)
{
    uint32_t i, written = 0;

    if (rom == 0 || len == 0 || len >= cap)
        return 0;

    for (i = len; i < cap; i++) {
        rom[i] = rom[i % len];
        written++;
    }
    return written;
}

#endif /* ROM_MIRROR_H */

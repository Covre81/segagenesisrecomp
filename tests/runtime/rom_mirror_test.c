/* Teste do espelho de ROM (causa raiz de FFF2).
 * Falha (exit 1) sem o fix; passa com glue_rom_mirror real. */
#include "rom_mirror.h"
#include <stdio.h>
#include <string.h>

#define CAP 0x400000u
#define LEN 0x80000u

static int fail(const char *msg)
{
    fprintf(stderr, "FAIL: %s\n", msg);
    return 1;
}

int main(void)
{
    static uint8_t rom[CAP];
    uint32_t a, n;

    memset(rom, 0, sizeof rom);
    for (a = 0; a < LEN; a++)
        rom[a] = (uint8_t)(a * 7u + 3u);          /* padrao nao-trivial */

    n = glue_rom_mirror(rom, CAP, LEN);
    if (n != CAP - LEN)
        return fail("glue_rom_mirror nao preencheu [len, cap)");

    /* caso concreto do bug: palavra em $090000 deve espelhar $010000 */
    for (a = 0; a < 16u; a++)
        if (rom[0x90000u + a] != rom[0x10000u + a])
            return fail("$090000 nao espelha $010000 (FFF2 ficaria 0)");

    /* periodo correto em todo o buffer */
    for (a = LEN; a < CAP; a++)
        if (rom[a] != rom[a % LEN])
            return fail("periodo de espelhamento incorreto");

    /* origem intacta */
    if (rom[0] != 3u || rom[1] != 10u)
        return fail("imagem original corrompida");

    /* no-ops: len == 0 e len >= cap */
    if (glue_rom_mirror(rom, CAP, 0u) != 0u)
        return fail("len == 0 deveria ser no-op");
    if (glue_rom_mirror(rom, CAP, CAP) != 0u)
        return fail("len == cap deveria ser no-op");
    if (glue_rom_mirror(rom, CAP, CAP + 1u) != 0u)
        return fail("len > cap deveria ser no-op");

    /* len nao potencia de 2: modulo real, nao mascara */
    {
        uint8_t small[12];
        uint32_t i;
        for (i = 0; i < 12u; i++) small[i] = 0;
        small[0] = 0xAA; small[1] = 0xBB; small[2] = 0xCC;
        small[3] = 0xDD; small[4] = 0xEE;
        if (glue_rom_mirror(small, 12u, 5u) != 7u)
            return fail("no-op pequeno: contagem errada");
        for (i = 5u; i < 12u; i++)
            if (small[i] != (uint8_t[]){0xAA,0xBB,0xCC,0xDD,0xEE}[i % 5u])
                return fail("modulo incorreto para len nao potencia de 2");
    }

    printf("OK: rom_mirror\n");
    return 0;
}

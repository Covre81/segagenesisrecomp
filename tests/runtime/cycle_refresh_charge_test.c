/* Falha se glue_refresh_charge devolver 0. */
#include <stdio.h>
#include "cycle_refresh.h"

int main(void)
{
    int fail = 0;
    uint32_t c = 0, got;
    unsigned long i;

    /* 1. Loop de checksum: 261888 iteracoes de 18 -> 73656. */
    got = 0; for (i = 0; i < 261888u; i++) got += glue_refresh_charge(&c, 18);
    if (got != 73656u) {
        printf("FAIL checksum: %u, esperado 73656\n", got);
        fail = 1;
    }
    if (c != 0u) {
        printf("FAIL resto: %u, esperado 0\n", c);
        fail = 1;
    }

    /* 2. 2048 chamadas de 22 -> 704. */
    c = 0; got = 0;
    for (i = 0; i < 2048u; i++) got += glue_refresh_charge(&c, 22);
    if (got != 704u) {
        printf("FAIL 22x2048: %u, esperado 704\n", got);
        fail = 1;
    }

    /* 3. Fronteira: 127 -> 0, depois 1 -> 2. */
    c = 0;
    got = glue_refresh_charge(&c, 127);
    if (got != 0u || c != 127u) {
        printf("FAIL fronteira 127: got=%u c=%u\n", got, c);
        fail = 1;
    }
    got = glue_refresh_charge(&c, 1);
    if (got != 2u || c != 0u) {
        printf("FAIL fronteira 1: got=%u c=%u, esperado 2/0\n", got, c);
        fail = 1;
    }

    /* 4. delta == 0 (stall) nao consome contador. */
    c = 0;
    glue_refresh_charge(&c, 100);
    got = glue_refresh_charge(&c, 0);
    if (got != 0u || c != 100u) {
        printf("FAIL stall: got=%u c=%u\n", got, c);
        fail = 1;
    }
    got = glue_refresh_charge(&c, 28);   /* 128 executados */
    if (got != 2u || c != 0u) {
        printf("FAIL pos-stall: got=%u c=%u, esperado 2/0\n", got, c);
        fail = 1;
    }

    /* 5. Reset apos stall de DMA. */
    glue_refresh_reset(&c);
    if (c != 0u) { printf("FAIL reset: c=%u\n", c); fail = 1; }
    got = glue_refresh_charge(&c, 127);
    if (got != 0u) { printf("FAIL reset recem: %u\n", got); fail = 1; }

    if (!fail) printf("OK refresh_charge\n");
    return fail;
}

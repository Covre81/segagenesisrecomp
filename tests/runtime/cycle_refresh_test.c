/* Teste unitario do refresh de DRAM. Falha (retorna 1) se
 * glue_refresh_charge devolver 0 ou se a conta divergir do modelo 2/128.
 * O modelo e PROVISORIO (ver comentario em glue.c/check_cycle_budget): este
 * teste trava a aritmetica do contador, nao prova fidelidade ao BlastEm. */
#include "cycle_refresh.h"
#include <stdio.h>

static int g_fail = 0;

static void expect_u32(const char *what, uint32_t got, uint32_t want)
{
    if (got != want) {
        printf("FAIL %s: got %u, want %u\n", what, got, want);
        g_fail = 1;
    }
}

int main(void)
{
    uint32_t c = 0, extra, sum;

    /* 1) 2048 x 22 = 45056 = 128 * 352  ->  704, resto 0 */
    c = 0; sum = 0;
    for (int i = 0; i < 2048; i++) sum += glue_refresh_charge(&c, 22);
    expect_u32("2048x22 soma", sum, 704);
    expect_u32("2048x22 resto", c, 0);

    /* 2) chamada unica de 45056 -> mesmo total (incremental == atomico) */
    c = 0;
    expect_u32("1x45056", glue_refresh_charge(&c, 45056), 704);
    expect_u32("1x45056 resto", c, 0);

    /* 3) 261888 x 18 = 4713984 = 128 * 36828  ->  73656, resto 0
     *    73656 / 488 (budget de linha do RC) = 150.9 -> 151 linhas */
    c = 0; sum = 0;
    for (int i = 0; i < 261888; i++) sum += glue_refresh_charge(&c, 18);
    expect_u32("261888x18 soma", sum, 73656);
    expect_u32("261888x18 resto", c, 0);

    /* 4) 127 -> 0 ; depois 1 -> 2 */
    c = 0;
    expect_u32("127", glue_refresh_charge(&c, 127), 0);
    expect_u32("127 resto", c, 127);
    expect_u32("1 apos 127", glue_refresh_charge(&c, 1), 2);
    expect_u32("resto pos 128", c, 0);

    /* 5) reset zera */
    c = 0;
    glue_refresh_charge(&c, 127);
    glue_refresh_reset(&c);
    expect_u32("reset resto", c, 0);
    expect_u32("1 apos reset", glue_refresh_charge(&c, 1), 0);

    /* 6) guarda anti-regressao: a funcao nunca pode devolver 0 no caso 1 */
    c = 0; sum = 0;
    for (int i = 0; i < 2048; i++) sum += glue_refresh_charge(&c, 22);
    if (sum == 0) { printf("FAIL refresh nao cobrado\n"); g_fail = 1; }

    printf(g_fail ? "FALHOU\n" : "OK\n");
    return g_fail ? 1 : 0;
}

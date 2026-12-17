/* Teste do carry de orcamento de ciclos (fix B).
 * O clamp antigo (carry = -cycles, ou seja, orcamento maximo 0) faz a linha
 * com divida comecar em zero e ceder antes de qualquer progresso do guest;
 * os casos 1 e 2 falham com ele e passam com a saturacao em -(1<<24). O caso 3
 * (resto positivo, wrapper sem site) passa nos dois: so documenta o contrato
 * de glue_carry_budget. A metade positiva (carry_positive=1, teto de uma linha)
 * e coberta por cycle_carry_positive_test.c. */
#include <stdint.h>
#include <stdio.h>
#include "cycle_carry.h"

static int g_fail;

static void expect_i32(const char *name, int32_t got, int32_t want)
{
    if (got != want) {
        fprintf(stderr, "FALHA %s: got %d, want %d\n", name, (int)got, (int)want);
        g_fail = 1;
    } else {
        printf("OK   %s: %d\n", name, (int)got);
    }
}

int main(void)
{
    /* 1. Caso do enunciado: divida de DMA de uma linha anterior.
       Clamp antigo: carry = -cycles => 488 - 488 = 0 (a linha comeca zero
       e cede antes de qualquer progresso do guest). */
    expect_i32("debt_9751_plus_488", glue_carry_budget(-9751, 488u), 488 - 9751);

    /* 2. Divida maior que uma linha: o orcamento fica negativo de proposito. */
    expect_i32("debt_5000_plus_488", glue_carry_budget(-5000, 488u), 488 - 5000);

    /* 3. Resto positivo sem site (wrapper): nao vira credito. Nao distingue fix/nofix. */
    expect_i32("spare_positive_ignored", glue_carry_budget(120, 488u), 488);

    /* 4. Zero: identidade. */
    expect_i32("zero_identity", glue_carry_budget(0, 488u), 488);

    /* 5. Saturacao: divida alem de -(1<<24) satura, sem overflow de int32. */
    expect_i32("saturate_below", glue_carry_budget(-(int32_t)(GLUE_CARRY_SAT + 1000), 488u),
               488 - GLUE_CARRY_SAT);

    /* 6. No limite exato nao satura. */
    expect_i32("at_limit_no_sat", glue_carry_budget(-(int32_t)GLUE_CARRY_SAT, 488u),
               488 - GLUE_CARRY_SAT);

    /* 7. Cycles = 0 com divida: continua negativo (o quadro absorve). */
    expect_i32("zero_cycles_with_debt", glue_carry_budget(-488, 0u), -488);

    if (g_fail) return 1;
    printf("cycle_carry_test: PASS\n");
    return 0;
}

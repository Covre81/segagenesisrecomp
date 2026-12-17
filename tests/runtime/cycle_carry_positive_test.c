/* Falha com glue_carry_budget atual (positivo descartado), passa com
 * glue_carry_budget_site(prev, cycles, 1). */
#include <stdio.h>
#include "cycle_carry.h"

int main(void)
{
    int fail = 0;
    int32_t r;

    /* 1. O bug: sobra de 451 depois de um yield IRQPOLL. */
    r = glue_carry_budget(451, 488);
    if (r != 488) {
        printf("FAIL base: glue_carry_budget(451,488) = %d, esperado 488\n", r);
        fail = 1;
    }
    r = glue_carry_budget_site(451, 488, 1);
    if (r != 939) {
        printf("FAIL fix: glue_carry_budget_site(451,488,1) = %d, esperado 939\n", r);
        fail = 1;
    }

    /* 2. Teto: livelock IRQPOLL nao pode acumular sem limite. */
    r = glue_carry_budget_site(5000, 488, 1);
    if (r != 976) {
        printf("FAIL cap: glue_carry_budget_site(5000,488,1) = %d, esperado 976\n", r);
        fail = 1;
    }

    /* 3. Divida negativa continua valendo igual nos dois modos. */
    if (glue_carry_budget_site(-120, 488, 1) != 368 ||
        glue_carry_budget_site(-120, 488, 0) != 368) {
        printf("FAIL divida: %d/%d, esperado 368/368\n",
               glue_carry_budget_site(-120, 488, 1),
               glue_carry_budget_site(-120, 488, 0));
        fail = 1;
    }

    /* 4. carry_positive=0 preserva o comportamento antigo (BUDGET/VBLANK). */
    if (glue_carry_budget_site(451, 488, 0) != 488) {
        printf("FAIL modo antigo: %d, esperado 488\n",
               glue_carry_budget_site(451, 488, 0));
        fail = 1;
    }

    /* 5. Saturacao da divida intacta. */
    if (glue_carry_budget_site(-(int32_t)(GLUE_CARRY_SAT + 10), 488, 1)
            != (int32_t)(488 - GLUE_CARRY_SAT)) {
        printf("FAIL sat\n");
        fail = 1;
    }

    if (!fail) printf("OK carry_positive\n");
    return fail;
}

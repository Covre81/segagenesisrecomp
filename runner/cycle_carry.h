#ifndef RUNNER_CYCLE_CARRY_H
#define RUNNER_CYCLE_CARRY_H

#include <stdint.h>

/* Saturacao contra overflow de int32. NAO e um teto de uma linha (488):
 * um stall de DMA nao e divida de uma linha, o quadro fica mais longo
 * ate absorve-lo. */
#define GLUE_CARRY_SAT (1 << 24)

/* Teto do lado positivo: no maximo o proprio orcamento da linha nova.
 * Por que: um yield IRQPOLL/SPIN/Z80POLL nao encerra a linha, sobra tempo
 * de CPU que o guest ainda tem direito de usar. Mas se o escalonador nao
 * entrega a interrupcao latchada, o guest volta, gasta ~37 ciclos e cede de
 * novo; sem teto o credito acumularia sem limite (livelock) e o guest
 * correria para sempre. Com o teto, o pior caso e 2*cycles por linha. */
#define GLUE_CARRY_POS_CAP(cycles) ((int32_t)(cycles))

/* Divida de ciclos nao paga da linha anterior, trazida para a linha nova.
 * So o lado negativo e divida por default; um resto positivo so entra
 * quando carry_positive != 0 (yield que NAO encerrou a linha).
 * Saturado em -GLUE_CARRY_SAT para nunca overflowar int32. */
static inline int32_t glue_carry_budget_site(int32_t prev_budget,
                                             uint32_t cycles,
                                             int carry_positive)
{
    int32_t carry;

    if (prev_budget < 0) {
        carry = prev_budget;                       /* divida: sempre */
    } else if (carry_positive && prev_budget > 0) {
        int32_t cap = GLUE_CARRY_POS_CAP(cycles); /* sobra: limitado a 1 linha */
        carry = (prev_budget > cap) ? cap : prev_budget;
    } else {
        carry = 0;
    }

    if (carry < -GLUE_CARRY_SAT) carry = -GLUE_CARRY_SAT;
    return (int32_t)cycles + carry;
}

/* Wrapper do comportamento antigo (descarta o positivo). Mantido so para o
 * teste de regressao; o codigo de producao usa glue_carry_budget_site. */
static inline int32_t glue_carry_budget(int32_t prev_budget, uint32_t cycles)
{
    return glue_carry_budget_site(prev_budget, cycles, 0);
}

#endif /* RUNNER_CYCLE_CARRY_H */

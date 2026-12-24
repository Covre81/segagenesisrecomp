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


/* Signed budget drain delta (wrap-safe, handles negative cycle_drift_correction
 * rollbacks like -2 without losing cycles, while guarding against wall-frame
 * counter resets g_audio_cycle_counter = 0). */
#define GLUE_MAX_LEGIT_ROLLBACK 64u

static inline int32_t glue_budget_drain_delta(uint32_t now, uint32_t *seen)
{
    int32_t delta = (int32_t)(now - *seen);
    *seen = now;
    if (delta < 0 && (uint32_t)(-(int64_t)delta) > GLUE_MAX_LEGIT_ROLLBACK)
        return 0;
    return delta;
}


/* Exact NTSC scanline 68K cycle budget: 3420 master cycles / 7 = 488 + 4/7.
 * Integer remainder accumulator (no FP): returns 488 or 489 so that every
 * 7 scanlines sum to exactly 3420 68K cycles. */
#define GLUE_MASTER_PER_LINE 3420u
#define GLUE_M68K_DIVIDER       7u

static inline uint32_t glue_m68k_line_cycles(uint32_t *rem)
{
    uint32_t acc = *rem + GLUE_MASTER_PER_LINE;
    *rem = acc % GLUE_M68K_DIVIDER;
    return acc / GLUE_M68K_DIVIDER;
}


/* Site emitted by glue_yield_for_interrupt_poll(). */
#define GLUE_POLLFF_YIELD_SITE 8

/* Site-aware budget carry used by glue_run_game_chunk().
 * Positive carry applies only to yields that did NOT finish the scanline
 * (mid-line latched IRQ delivery = 5, spin_check = 3, Z80 poll = 4).
 * Deliberate polling-loop fast-forward (GLUE_YIELD_POLLFF = 8) burns the
 * remainder of the scanline spinning on hardware, so carry_positive = 0
 * while negative debt (DMA/FIFO stalls) is still carried. */
static inline int32_t glue_carry_budget_for_site(int32_t prev_budget,
                                                 uint32_t cycles,
                                                 int yield_site)
{
    int carry_positive = (yield_site == 5 /* GLUE_YIELD_IRQPOLL */) ||
                         (yield_site == 3 /* GLUE_YIELD_SPIN    */) ||
                         (yield_site == 4 /* GLUE_YIELD_Z80POLL */);
    return glue_carry_budget_site(prev_budget, cycles, carry_positive);
}

#endif /* RUNNER_CYCLE_CARRY_H */

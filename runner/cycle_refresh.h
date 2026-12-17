#ifndef RUNNER_CYCLE_REFRESH_H
#define RUNNER_CYCLE_REFRESH_H

#include <stdint.h>

/* Refresh de DRAM do BlastEm: 2 ciclos a cada 128 ciclos EXECUTADOS.
 * O contador so ve ciclos de execucao (os ciclos de refresh nao voltam
 * para ele), por isso 128 executados -> 130 no barramento = +1,5625%.
 * delta == 0 (stall de DMA, re-amostragem) nao consome contador.
 * Atencao: o chamador calcula cycles como (uint32_t)(a - b); se a < b o
 * valor envolve (~4294967294) e o chamador precisa filtrar ANTES de chamar
 * (check_cycle_budget so chama com now > seen e delta < 2000000). */
static inline uint32_t glue_refresh_charge(uint32_t *counter, uint32_t cycles)
{
    uint32_t total;
    uint32_t charge;

    if (cycles == 0) return 0;

    total = *counter + cycles;
    charge = 2 * (total / 128);
    *counter = total % 128;
    return charge;
}

/* Zera o contador apos stall de DMA / reset de quadro: o refresh nao
 * atravessa o stall. */
static inline void glue_refresh_reset(uint32_t *counter)
{
    *counter = 0;
}

/* --- GA-7: gate de display ---------------------------------------------
 * Medicao demo1: com display LIGADO (load 1505->1506, 100% ON) cobrar
 * 2/128 faz a RC divergir de BL; com display DESLIGADO (boot, e os loads
 * 239->240 / 1172->1173) cobrar 2/128 casa com BL.
 *
 * Semantica: display ON -> nao cobra E zera a fase (mesma regra do stall).
 * Motivo: independente de como s_budget_cyc_seen avanca, nao existe burst
 * de refresh na volta do OFF. Erro maximo: 2 ciclos por transicao.
 * Variante "congelar a fase" fica para teste A/B se BL nao bater.
 *
 * NAO usa H40 (reg[12] & 1): os dois loads OFF medidos (H32 e H40)
 * se comportam igual, entao o modo nao entra no gate.
 */
static inline uint32_t glue_refresh_charge_gated(uint32_t *counter,
                                                 uint32_t cycles,
                                                 int display_on)
{
    if (display_on) {
        *counter = 0;
        return 0;
    }
    return glue_refresh_charge(counter, cycles);
}

#endif /* RUNNER_CYCLE_REFRESH_H */


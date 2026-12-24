#ifndef RUNNER_CYCLE_REFRESH_H
#define RUNNER_CYCLE_REFRESH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ===========================================================================
 * Refresh de DRAM do BlastEm, transcricao 1:1 de genesis.c:513-557.
 * ========================================================================= */
#define GLUE_REFRESH_INTERVAL 128u
#define GLUE_REFRESH_DELAY      2u
#define GLUE_ACCESS_CYCLES      4u

typedef struct {
    uint32_t counter;
    uint32_t last_sync;
    int      armed;
} GlueRefresh;

#ifndef GLUE_REFRESH_MAX_ROLLBACK
#define GLUE_REFRESH_MAX_ROLLBACK 64u
#endif

static inline uint32_t glue_refresh_update(GlueRefresh *g, uint32_t cycles)
{
    uint32_t delay;
    if (!g->armed) { g->armed = 1; g->last_sync = cycles; return 0u; }
    if (cycles < g->last_sync) {
        if ((g->last_sync - cycles) <= GLUE_REFRESH_MAX_ROLLBACK) return 0u;
        g->last_sync = cycles;
        return 0u;
    }
    g->counter  += cycles - g->last_sync;
    g->last_sync = cycles;
    delay = GLUE_REFRESH_DELAY * (g->counter / GLUE_REFRESH_INTERVAL);
    g->counter %= GLUE_REFRESH_INTERVAL;
    return delay;
}

static inline uint32_t glue_refresh_free_access(GlueRefresh *g, uint32_t cycles)
{
    uint32_t before, delay;
    if (!g->armed) { g->armed = 1; g->last_sync = cycles; return 0u; }
    if (cycles < g->last_sync) {
        if ((g->last_sync - cycles) <= GLUE_REFRESH_MAX_ROLLBACK) return 0u;
        g->last_sync = cycles;
        return 0u;
    }
    if (cycles < GLUE_ACCESS_CYCLES) return 0u;
    before = cycles - GLUE_ACCESS_CYCLES;
    if (before < g->last_sync) return 0u;
    g->counter += before - g->last_sync;
    delay = GLUE_REFRESH_DELAY * (g->counter / GLUE_REFRESH_INTERVAL);
    if (delay) {
        g->counter %= GLUE_REFRESH_INTERVAL;
        g->counter += delay;
        delay += GLUE_REFRESH_DELAY * (g->counter / GLUE_REFRESH_INTERVAL);
    }
    g->last_sync = cycles + delay;
    g->counter  += GLUE_ACCESS_CYCLES;
    g->counter  %= GLUE_REFRESH_INTERVAL;
    return delay;
}

static inline void glue_refresh_no_wait(GlueRefresh *g, uint32_t cycles)
{
    if (!g->armed) { g->armed = 1; g->last_sync = cycles; return; }
    if (cycles < g->last_sync) {
        if ((g->last_sync - cycles) <= GLUE_REFRESH_MAX_ROLLBACK) return;
        g->last_sync = cycles;
        return;
    }
    g->counter  += cycles - g->last_sync;
    g->last_sync = cycles;
    g->counter  %= GLUE_REFRESH_INTERVAL;
}

static inline void glue_refresh_dma_reset(GlueRefresh *g, uint32_t cycles)
{
    g->counter   = 0u;
    g->last_sync = cycles;
    g->armed     = 1;
}

static inline void glue_refresh_init(GlueRefresh *g)
{
    g->counter   = 0u;
    g->last_sync = 0u;
    g->armed     = 0;
}

/* Wait-state de 1 ciclo 68K em acessos da 68K a janela Z80 ($A00000-$A0FFFF).
 * Oraculo: BlastEm genesis.c:1298-1300, 1482-1484 (context->cycles += MCLKS_PER_68K),
 * confirmado via GDB em 14/14 casos 8/16-bit rd/wr em $A00000-$A0FEFE. */
static inline uint32_t glue_z80_bus_wait_cycles(uint32_t addr)
{
    uint32_t a24 = addr & 0xFFFFFFu;
    return (a24 >= 0xA00000u && a24 < 0xA10000u) ? 1u : 0u;
}

/* Adaptadores para o runner (implementados em glue.c) */
uint32_t glue_cycle_now(void);
enum {
    GLUE_BUS_NORMAL = 0,
    GLUE_BUS_VDP_IO = 1,
    GLUE_BUS_PEEK   = 2
};
int      glue_bus_class(uint32_t addr);
uint32_t glue_bus_enter(uint32_t addr);
void     glue_bus_exit(uint32_t addr);

/* Legacy helpers mantidos apenas para compatibilidade dos testes unitarios antigos */
static inline uint32_t glue_refresh_charge(uint32_t *counter, uint32_t cycles)
{
    uint32_t total, charge;
    if (cycles == 0) return 0;
    total = *counter + cycles;
    charge = 2 * (total / 128);
    *counter = total % 128;
    return charge;
}
static inline void glue_refresh_reset(uint32_t *counter) { *counter = 0; }
static inline uint32_t glue_refresh_charge_gated(uint32_t *counter, uint32_t cycles, int display_on)
{
    if (display_on) { *counter = 0; return 0; }
    return glue_refresh_charge(counter, cycles);
}

#ifdef __cplusplus
}
#endif

#endif /* RUNNER_CYCLE_REFRESH_H */

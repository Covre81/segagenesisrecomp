#include <stdio.h>
#include <stdint.h>
#include "cycle_refresh.h"

static int g_fail = 0;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FALHOU %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); g_fail = 1; } } while (0)
#define BASE 1000u
#define MCLKS_PER_68K 7u
#define REFRESH_INTERVAL 128u
#define REFRESH_DELAY 2u
typedef struct { uint32_t refresh_counter, last_sync_cycle; } RefGen;
static uint32_t ref_update(RefGen *gen, uint32_t *cycles) {
    uint32_t interval = MCLKS_PER_68K * REFRESH_INTERVAL;
    uint32_t delay;
    gen->refresh_counter += *cycles - gen->last_sync_cycle;
    gen->last_sync_cycle  = *cycles;
    delay = REFRESH_DELAY * MCLKS_PER_68K * (gen->refresh_counter / interval);
    *cycles += delay;
    gen->refresh_counter %= interval;
    return delay;
}
static uint32_t ref_free_access(RefGen *gen, uint32_t *cycles) {
    uint32_t interval = MCLKS_PER_68K * REFRESH_INTERVAL;
    uint32_t before = *cycles - 4u * MCLKS_PER_68K;
    uint32_t delay;
    if (before < gen->last_sync_cycle) return 0u;
    gen->refresh_counter += before - gen->last_sync_cycle;
    delay = REFRESH_DELAY * MCLKS_PER_68K * (gen->refresh_counter / interval);
    if (delay) {
        gen->refresh_counter %= interval;
        gen->refresh_counter += delay;
        delay += REFRESH_DELAY * MCLKS_PER_68K * (gen->refresh_counter / interval);
        *cycles += delay;
    }
    gen->last_sync_cycle = *cycles;
    gen->refresh_counter += 4u * MCLKS_PER_68K;
    gen->refresh_counter %= interval;
    return delay;
}
static void ref_no_wait(RefGen *gen, uint32_t *cycles) {
    uint32_t interval = MCLKS_PER_68K * REFRESH_INTERVAL;
    gen->refresh_counter += *cycles - gen->last_sync_cycle;
    gen->last_sync_cycle  = *cycles;
    gen->refresh_counter %= interval;
}
static void teste_taxa_normal(void) {
    GlueRefresh g; uint32_t total = 0u; int k;
    glue_refresh_init(&g); glue_refresh_update(&g, BASE);
    for (k = 1; k <= 100; ++k) total += glue_refresh_update(&g, BASE + 128u * (uint32_t)k);
    CHECK(total == 200u, "taxa normal: esperado 200, obtido %u", total);
}
static void teste_delay_recontado(void) {
    GlueRefresh g; uint32_t cyc = BASE, total = 0u; int k;
    glue_refresh_init(&g); glue_refresh_update(&g, cyc);
    for (k = 1; k <= 100; ++k) { cyc += 128u; uint32_t d = glue_refresh_update(&g, cyc); cyc += d; total += d; }
    CHECK(total > 200u && total <= 210u, "delay recontado: total=%u", total);
}
static void teste_free_access_credito_4(void) {
    GlueRefresh g; uint32_t total = 0u, c;
    glue_refresh_init(&g); glue_refresh_free_access(&g, BASE);
    for (c = BASE + 4u; c <= BASE + 4096u; c += 4u) total += glue_refresh_free_access(&g, c);
    CHECK(total == 0u, "free_access: rajada de VDP cobrou %u", total);
}
static void teste_free_access_early_return(void) {
    GlueRefresh g; uint32_t d;
    glue_refresh_init(&g); glue_refresh_free_access(&g, BASE);
    d = glue_refresh_free_access(&g, BASE + 2u);
    CHECK(d == 0u && g.counter == 0u && g.last_sync == BASE, "early return: d=%u cnt=%u ls=%u", d, g.counter, g.last_sync);
}
static void teste_free_access_dobra(void) {
    GlueRefresh g; uint32_t d;
    glue_refresh_init(&g); glue_refresh_free_access(&g, BASE);
    g.counter = 127u; g.last_sync = BASE;
    d = glue_refresh_free_access(&g, BASE + 131u); /* before-BASE=127 -> 254 -> d=2, rem=126+2=128 -> d+=2 => 4 */
    CHECK(d == 4u, "dobra(reinvest): esperado 4, obtido %u", d);
}
static void teste_no_wait(void) {
    GlueRefresh g;
    glue_refresh_init(&g); glue_refresh_update(&g, BASE);
    g.counter = 100u; g.last_sync = BASE;
    glue_refresh_no_wait(&g, BASE + 1000u);
    CHECK(g.counter == 76u && g.last_sync == BASE + 1000u, "no_wait: cnt=%u ls=%u", g.counter, g.last_sync);
}
static void teste_dma_reset(void) {
    GlueRefresh g;
    glue_refresh_init(&g); glue_refresh_update(&g, BASE);
    g.counter = 127u;
    glue_refresh_dma_reset(&g, BASE + 500u);
    CHECK(g.counter == 0u && g.last_sync == BASE + 500u, "dma_reset: cnt=%u ls=%u", g.counter, g.last_sync);
}
static void teste_equivalencia_mclk(void) {
    GlueRefresh g; RefGen rg;
    uint32_t cyc68k = BASE, cycmclk = BASE * MCLKS_PER_68K;
    uint32_t total68k = 0u, totalmclk = 0u; int i;
    uint32_t pat[8] = { 0xFF0000u, 0x1000u, 0xC00000u, 0xA10011u, 0xC00008u, 0xA02000u, 0xFF8000u, 0xC00004u };
    glue_refresh_init(&g); glue_refresh_update(&g, cyc68k);
    rg.refresh_counter = 0u; rg.last_sync_cycle = cycmclk;
    for (i = 0; i < 4000; ++i) {
        uint32_t a = pat[i & 7u];
        int vdp_io = (a >= 0xC00000u && a < 0xC00020u) || (a >= 0xA00000u && a < 0xA11300u);
        uint32_t step = 3u + (uint32_t)(i % 5u);
        if (vdp_io) {
            uint32_t d = glue_refresh_free_access(&g, cyc68k); cyc68k += d; total68k += d;
            totalmclk += ref_free_access(&rg, &cycmclk);
            cyc68k += step; cycmclk += step * MCLKS_PER_68K;
            glue_refresh_no_wait(&g, cyc68k); ref_no_wait(&rg, &cycmclk);
        } else {
            uint32_t d = glue_refresh_update(&g, cyc68k); cyc68k += d; total68k += d;
            totalmclk += ref_update(&rg, &cycmclk);
            cyc68k += step; cycmclk += step * MCLKS_PER_68K;
        }
    }
    CHECK(total68k == totalmclk / MCLKS_PER_68K && total68k > 0u, "equiv MCLK: 68K=%u MCLK/7=%u", total68k, totalmclk / MCLKS_PER_68K);
}
static void teste_vdp_nao_cobra_como_ram(void) {
    GlueRefresh gr, gv; uint32_t tr = 0u, tv = 0u, c;
    glue_refresh_init(&gr); glue_refresh_update(&gr, BASE);
    glue_refresh_init(&gv); glue_refresh_free_access(&gv, BASE);
    for (c = BASE + 4u; c <= BASE + 20000u; c += 4u) {
        tr += glue_refresh_update(&gr, c);
        tv += glue_refresh_free_access(&gv, c);
        glue_refresh_no_wait(&gv, c);
    }
    CHECK(tr > 0u && tv < tr, "VDP/IO %u vs RAM/ROM %u", tv, tr);
}
static double sim_z80_loop_lines(uint32_t addr, uint32_t n, uint32_t move_cyc) {
    uint64_t sum = 0u;
    uint32_t init;
    for (init = 0u; init < GLUE_REFRESH_INTERVAL; ++init) {
        GlueRefresh g;
        uint32_t cyc = BASE, i;
        glue_refresh_init(&g);
        g.armed = 1; g.last_sync = cyc; g.counter = init;
        for (i = 0u; i < n; ++i) {
            uint32_t d, w;
            cyc += move_cyc;
            d = glue_refresh_free_access(&g, cyc);
            w = glue_z80_bus_wait_cycles(addr);
            cyc += d + w;
            glue_refresh_no_wait(&g, cyc);
            cyc += (i + 1u < n) ? 10u : 14u;
        }
        sum += (uint64_t)(cyc - BASE);
    }
    return ((double)sum / (double)GLUE_REFRESH_INTERVAL) / (3420.0 / 7.0);
}
static void teste_z80_wait_oraculo_blastem(void) {
    /* Valores medidos diretamente no BlastEm GDB (probe_z80_wait.py, N=2048, base=18):
     * 14/14 casos 8/16-bit rd/wr em $A00000-$A0FEFE deram 80.498 linhas (HV 2E07->7E70).
     * 4/4 controles fora ($A10000, $A11100, $A11200) deram 76.668 linhas (HV 2E07->7A94). */
    static const uint32_t in_addrs[] = {
        0xA00000u, 0xA02000u, 0xA04000u, 0xA06000u, 0xA08000u, 0xA0F000u, 0xA0FEFEu, 0x01A00000u
    };
    static const uint32_t out_addrs[] = { 0xA10000u, 0xA11100u, 0xA11200u, 0xC00000u };
    size_t i;
    double tol = 0.10, t1, diff;
    for (i = 0u; i < sizeof(in_addrs) / sizeof(in_addrs[0]); ++i) {
        double got = sim_z80_loop_lines(in_addrs[i], 2048u, 8u);
        diff = got - 80.498; if (diff < 0.0) diff = -diff;
        CHECK(diff <= tol, "Z80 wait 0x%06X: got %.3f linhas, BlastEm 80.498", in_addrs[i], got);
    }
    for (i = 0u; i < sizeof(out_addrs) / sizeof(out_addrs[0]); ++i) {
        double got = sim_z80_loop_lines(out_addrs[i], 2048u, 8u);
        diff = got - 76.668; if (diff < 0.0) diff = -diff;
        CHECK(diff <= tol, "IO ctrl 0x%06X: got %.3f linhas, BlastEm 76.668", out_addrs[i], got);
    }
    /* T1 original do Golden Axe ($0034B4..BA, N=8192, base=18): BlastEm = 321.938 linhas. */
    t1 = sim_z80_loop_lines(0xA00000u, 8192u, 8u);
    diff = t1 - 321.938; if (diff < 0.0) diff = -diff;
    CHECK(diff <= tol, "T1 N=8192: got %.3f linhas, BlastEm 321.938", t1);
}
static void teste_rollback_guard(void) {
    GlueRefresh g;
    uint32_t d;

    /* glue_refresh_update: rollback <= 64 ignora sem mover last_sync; > 64 ressincroniza. */
    glue_refresh_init(&g);
    glue_refresh_update(&g, BASE);
    g.counter = 42u;
    d = glue_refresh_update(&g, BASE - 2u);
    CHECK(d == 0u && g.last_sync == BASE && g.counter == 42u, "upd rb2: d=%u ls=%u cnt=%u", d, g.last_sync, g.counter);
    d = glue_refresh_update(&g, BASE - GLUE_REFRESH_MAX_ROLLBACK);
    CHECK(d == 0u && g.last_sync == BASE && g.counter == 42u, "upd rb64: d=%u ls=%u cnt=%u", d, g.last_sync, g.counter);
    d = glue_refresh_update(&g, BASE - GLUE_REFRESH_MAX_ROLLBACK - 1u);
    CHECK(d == 0u && g.last_sync == BASE - GLUE_REFRESH_MAX_ROLLBACK - 1u && g.counter == 42u,
          "upd rb65: d=%u ls=%u cnt=%u", d, g.last_sync, g.counter);

    /* glue_refresh_free_access: mesmo contrato para rollback <= 64 e > 64. */
    glue_refresh_init(&g);
    glue_refresh_free_access(&g, BASE);
    g.counter = 17u;
    d = glue_refresh_free_access(&g, BASE - GLUE_REFRESH_MAX_ROLLBACK);
    CHECK(d == 0u && g.last_sync == BASE && g.counter == 17u, "free rb64: d=%u ls=%u cnt=%u", d, g.last_sync, g.counter);
    d = glue_refresh_free_access(&g, BASE - GLUE_REFRESH_MAX_ROLLBACK - 1u);
    CHECK(d == 0u && g.last_sync == BASE - GLUE_REFRESH_MAX_ROLLBACK - 1u && g.counter == 17u,
          "free rb65: d=%u ls=%u cnt=%u", d, g.last_sync, g.counter);

    /* glue_refresh_no_wait: idem, incluindo reset para 0. */
    glue_refresh_init(&g);
    glue_refresh_no_wait(&g, BASE);
    g.counter = 99u;
    glue_refresh_no_wait(&g, BASE - GLUE_REFRESH_MAX_ROLLBACK);
    CHECK(g.last_sync == BASE && g.counter == 99u, "nowait rb64: ls=%u cnt=%u", g.last_sync, g.counter);
    glue_refresh_no_wait(&g, 0u);
    CHECK(g.last_sync == 0u && g.counter == 99u, "nowait reset0: ls=%u cnt=%u", g.last_sync, g.counter);
}
int main(void) {
    teste_taxa_normal(); teste_delay_recontado(); teste_free_access_credito_4();
    teste_free_access_early_return(); teste_free_access_dobra(); teste_no_wait();
    teste_dma_reset(); teste_equivalencia_mclk(); teste_vdp_nao_cobra_como_ram();
    teste_z80_wait_oraculo_blastem(); teste_rollback_guard();
    if (g_fail) { printf("test_cycle_refresh: FALHA\n"); return 1; }
    printf("test_cycle_refresh: OK\n"); return 0;
}

/* GA-7 Fase 1: rollback de estado TRANSIENTE do VDP com trabalho em andamento.
 *
 * Cobre dois estaticos de genesis_vdp.c que vivem FORA da struct GVDP e por
 * isso precisam de API propria de snapshot:
 *   - s_fill (VRAM fill em andamento): gvdp_rb_fill_get/set
 *   - s_fifo_done/oldest/last/valid (FIFO de escrita 68K->VDP): gvdp_rb_fifo_get/set
 *
 * Autocontido: linka apenas genesis_vdp.c + este ficheiro, com relogio falso.
 * Cada cenario tem tres partes:
 *   (1) trajetoria A (continua), (2) trajetoria B (save -> restore -> repete),
 *   (3) trajetoria C (continua SEM restaurar) — que TEM de divergir de A,
 *       provando que o cenario realmente exercita o estado salvo.
 *
 * NAO cobre: glue.c s_refresh_counter (static, ver vdp_refresh_model_test.c).
 */
#include "genesis_vdp.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do{ if(!(x)){ fprintf(stderr,"vdp_rollback_active line %d: %s\n",__LINE__,#x); return 1; } }while(0)

enum { FRAME_LINES = 262, N_LINES = 24, WARM = 64, K_WRITES = 24, GAP = 22 };

static GVDP v;
static uint32_t clk;
static uint32_t now(void) { return clk; }

static void set_reg(unsigned reg, unsigned val)
{
    gvdp_write_control(&v, (uint16_t)(0x8000u | ((reg & 0x1Fu) << 8) | (val & 0xFFu)));
}

/* ------------------------------------------------------------------ */
/* Cenario 1: VRAM fill grande, salvo no MEIO.                        */
/* ------------------------------------------------------------------ */
static int test_fill_midway(void)
{
    gvdp_fill_state_t saved;
    gvdp_fill_state_t lost;
    int busyA[N_LINES], busyB[N_LINES], busyC[N_LINES];
    uint32_t remA[N_LINES], remB[N_LINES], remC[N_LINES];
    gvdp_fill_state_t cur;
    int i, diverged = 0;

    gvdp_init(&v);
    set_reg(0x01, 0x74u);   /* display on, VINT, DMA  */
    set_reg(0x0C, 0x81u);   /* MODE 4, H40            */
    set_reg(0x0F, 0x01u);   /* autoinc 1              */
    set_reg(0x14, 0x00u);   /* DMA len 0 => 0x10000   */
    set_reg(0x17, 0x80u);   /* modo fill              */

    /* Comando VRAM write + data que dispara o fill. */
    gvdp_write_control(&v, (uint16_t)(0x4000u | 0x0000u));
    gvdp_write_control(&v, (uint16_t)(0x80u));
    gvdp_write_data(&v, 0x1234u);

    CHECK(gvdp_fill_busy(&v));

    for (i = 0; i < 5; i++) gvdp_begin_scanline(&v, i);

    gvdp_rb_fill_get(&saved);
    /* NAO passa trivialmente: o fill tem de estar ativo e no meio. */
    CHECK(saved.active == 1u);
    CHECK(saved.remaining > 0u);
    CHECK(saved.remaining < 0x10000u);
    CHECK(gvdp_fill_busy(&v));

    /* Trajetoria A. */
    for (i = 0; i < N_LINES; i++) {
        gvdp_begin_scanline(&v, (5 + i) % FRAME_LINES);
        gvdp_rb_fill_get(&cur);
        busyA[i] = gvdp_fill_busy(&v);
        remA[i] = cur.remaining;
    }
    /* Pre-condicao do cenario C: o fill precisa estar vivo no inicio de A.
       Se o fill ja tivesse acabado em A, "divergir" nao provaria nada. */
    CHECK(busyA[0] == 1);

    /* Restore e repete a mesma sequencia de linhas. */
    gvdp_rb_fill_set(&saved);
    for (i = 0; i < N_LINES; i++) {
        gvdp_begin_scanline(&v, (5 + i) % FRAME_LINES);
        gvdp_rb_fill_get(&cur);
        busyB[i] = gvdp_fill_busy(&v);
        remB[i] = cur.remaining;
    }
    CHECK(!memcmp(busyA, busyB, sizeof busyA));
    CHECK(!memcmp(remA, remB, sizeof remA));

    /* C: rollback SEM o snapshot do fill.
       Modela exatamente o que acontece quando o estado do fill nao volta
       junto com o resto do VDP: o fill se perde. Roda a MESMA sequencia de
       linhas de A e exige divergencia. Se o fill nao fosse load-bearing no
       snapshot, C seria identico a A e este CHECK falharia. */
    lost.active    = 0u;
    lost.remaining = 0u;
    gvdp_rb_fill_set(&lost);
    CHECK(!gvdp_fill_busy(&v));

    for (i = 0; i < N_LINES; i++) {
        gvdp_begin_scanline(&v, (5 + i) % FRAME_LINES);
        gvdp_rb_fill_get(&cur);
        busyC[i] = gvdp_fill_busy(&v);
        remC[i] = cur.remaining;
    }
    for (i = 0; i < N_LINES; i++)
        if (busyA[i] != busyC[i] || remA[i] != remC[i]) diverged = 1;
    CHECK(diverged);   /* sem isto o cenario B seria vacuo */

    puts("vdp_rollback_active: fill midway save/restore exact (and detectable)");
    return 0;
}

/* ------------------------------------------------------------------ */
/* Cenario 2: burst que ENCHE o FIFO em display ativo.                */
/* ------------------------------------------------------------------ */
static unsigned burst_rec(unsigned n, unsigned gap, uint32_t *stalls)
{
    uint32_t total = 0;
    unsigned i;
    for (i = 0; i < n; i++) {
        gvdp_write_data(&v, (uint16_t)i);
        uint32_t st = gvdp_consume_68k_stall(&v);
        stalls[i] = st;
        total += st;
        clk += st + gap;
    }
    return total;
}

static int test_fifo_midburst(void)
{
    gvdp_fifo_state_t saved;
    uint32_t saved_stall, saved_clk;
    uint32_t stA[K_WRITES], stB[K_WRITES], stC[K_WRITES];
    uint32_t totA = 0, totB = 0, totC = 0;
    int i, diverged = 0;

    /* H32, display on, sem fill armado (reg17 = 0). */
    gvdp_init(&v);
    v.reg[1]  = 0x40u;   /* display on, sem VINT/DMA */
    v.reg[12] = 0x00u;   /* H32                      */
    v.reg[15] = 2u;      /* autoinc 2                */
    v.in_vblank = 0;
    gvdp_write_control(&v, (uint16_t)0x4000u);   /* VRAM write, addr 0 */
    gvdp_write_control(&v, (uint16_t)0x0000u);
    gvdp_consume_68k_stall(&v);
    clk = 1000u;
    gvdp_set_68k_clock(now);

    /* Aquece ate o FIFO encher e comecar a stallar. */
    {
        uint32_t warm[K_WRITES];
        burst_rec(WARM, GAP, warm);
    }

    saved_clk = clk;
    saved_stall = gvdp_rb_pending_stall();
    gvdp_rb_fifo_get(&saved);
    /* NAO passa trivialmente: o anel tem de estar inicializado. */
    CHECK(saved.valid == 1u);

    /* Trajetoria A. */
    totA = burst_rec(K_WRITES, GAP, stA);

    /* Restore: FIFO + stall pendente + relogio. Os tres sao estado. */
    gvdp_rb_fifo_set(&saved);
    gvdp_rb_set_pending_stall(saved_stall);
    clk = saved_clk;
    totB = burst_rec(K_WRITES, GAP, stB);

    CHECK(!memcmp(stA, stB, sizeof stA));
    CHECK(totA == totB);
    /* O FIFO tem de ter estado realmente cheio no trecho medido. */
    CHECK(totA > 0u);

    /* Prova de que o teste pega o bug: sem restaurar o FIFO (mas mantendo
     * stall e relogio), a trajetoria difere. */
    gvdp_rb_fifo_set(&saved);
    gvdp_rb_set_pending_stall(saved_stall);
    clk = saved_clk;
    {   /* descarta o anel: e exatamente o que um rollback sem snapshot faria */
        gvdp_fifo_state_t empty;
        memset(&empty, 0, sizeof empty);
        gvdp_rb_fifo_set(&empty);
    }
    totC = burst_rec(K_WRITES, GAP, stC);
    CHECK(totA == totB);
    for (i = 0; i < K_WRITES; i++) if (stA[i] != stC[i]) diverged = 1;
    CHECK(diverged);

    puts("vdp_rollback_active: fifo mid-burst save/restore exact (and detectable)");
    return 0;
}

int main(void)
{
    if (test_fill_midway())  return 1;
    if (test_fifo_midburst()) return 1;
    puts("OK vdp_rollback_active_test");
    return 0;
}

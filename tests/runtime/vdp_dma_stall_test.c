/* Teste do stall do 68K no DMA 68K->VDP (C2):
 * Hardware NTSC: 3420 master / 7 = 488.5714 ciclos 68K por scanline.
 * H40 blanked: 210 slots/linha - 6 refresh DRAM = 204 slots DMA/linha.
 * VRAM cobra x2 (len_words * 2 slots); CRAM/VSRAM cobra 1x.
 * 1) Golden spec:
 *    - $1000 words VRAM H40 blanked: (8192*3420)/(204*7) = 19619 (antes: 19500)
 *    - 32 words / 64 reads CRAM H40 blanked:   (64*3420)/(204*7)   = 153   (antes: 152)
 * 2) Oraculo BlastEm (25 DMAs naturais H40 blanked em $FFF452, liquido dos 12 cyc do MOVE.L):
 *    |modelo - BlastEm_puro| <= 10 para todos os 7 tamanhos medidos. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "genesis_vdp.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail = 1; } } while (0)

static GVDP s_v;
static uint32_t g_reads;

static void set_reg(GVDP *v, unsigned reg, unsigned val)
{ gvdp_write_control(v, (uint16_t)(0x8000u | ((reg & 0x1Fu) << 8) | (val & 0xFFu))); }

static uint16_t fake_bus_read(void *user, uint32_t address_68k)
{ (void)user; (void)address_68k; g_reads++; return 0x0000u; }

static void reset_case(void)
{
    memset(&s_v, 0, sizeof s_v);
    gvdp_init(&s_v);
    s_v.bus_read = fake_bus_read;
    s_v.bus_read_user = NULL;
    gvdp_rb_set_pending_stall(0);
    g_reads = 0;
}

static uint32_t run_h40_blanked_vram_dma(uint32_t len_words)
{
    reset_case();
    set_reg(&s_v, 0x01, 0x14);
    set_reg(&s_v, 0x0C, 0x81);
    set_reg(&s_v, 0x0F, 0x02);
    set_reg(&s_v, 0x13, (unsigned)(len_words & 0xFFu));
    set_reg(&s_v, 0x14, (unsigned)((len_words >> 8) & 0xFFu));
    set_reg(&s_v, 0x15, 0x00);
    set_reg(&s_v, 0x16, 0x00);
    set_reg(&s_v, 0x17, 0x00);
    gvdp_write_control(&s_v, 0x4000);
    gvdp_write_control(&s_v, 0x0080);
    return gvdp_consume_68k_stall(&s_v);
}

static void case_vram_fill(void)
{
    uint32_t got = run_h40_blanked_vram_dma(0x1000u);
    if (got != 19619u) {
        printf("  case_vram_fill: got=%u expected=19619\n", (unsigned)got);
    }
    CHECK(got == 19619u);
    CHECK(g_reads == 0x1000u);
}

static void case_cram_fill(void)
{
    uint32_t got;
    reset_case();
    set_reg(&s_v, 0x01, 0x14);
    set_reg(&s_v, 0x0C, 0x81);
    set_reg(&s_v, 0x0F, 0x02);
    set_reg(&s_v, 0x13, 0x40);   /* 0x40 words */
    set_reg(&s_v, 0x14, 0x00);
    set_reg(&s_v, 0x15, 0x00);
    set_reg(&s_v, 0x16, 0x00);
    set_reg(&s_v, 0x17, 0x00);
    gvdp_write_control(&s_v, 0xC000);
    gvdp_write_control(&s_v, 0x0080);
    got = gvdp_consume_68k_stall(&s_v);
    if (got != 153u) {
        printf("  case_cram_fill: got=%u expected=153\n", (unsigned)got);
    }
    CHECK(got == 153u);
    CHECK(g_reads == 0x40u);
}

static void case_blastem_oracle_sweep(void)
{
    static const struct { uint32_t len_words; uint32_t blastem_pure; } pairs[] = {
        {   32u,   155u },
        {  320u,  1526u },
        {  336u,  1602u },
        {  352u,  1683u },
        {  368u,  1753u },
        {  400u,  1911u },
        { 4096u, 19623u },
    };
    size_t i;
    for (i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
        uint32_t got = run_h40_blanked_vram_dma(pairs[i].len_words);
        uint32_t diff = got > pairs[i].blastem_pure
                      ? (got - pairs[i].blastem_pure)
                      : (pairs[i].blastem_pure - got);
        if (diff > 10u) {
            printf("  oracle len=%u: got=%u blastem=%u diff=%u (>10)\n",
                   (unsigned)pairs[i].len_words, (unsigned)got,
                   (unsigned)pairs[i].blastem_pure, (unsigned)diff);
        }
        CHECK(diff <= 10u);
        CHECK(g_reads == pairs[i].len_words);
    }
}

int main(void)
{
    case_vram_fill();
    case_cram_fill();
    case_blastem_oracle_sweep();
    printf(g_fail ? "vdp_dma_stall_test: FALHOU\n" : "vdp_dma_stall_test: OK\n");
    return g_fail;
}

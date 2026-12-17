/* Teste do stall do 68K no DMA 68K->VDP (fix A): VRAM cobra x2 (o registro
 * de tamanho conta words; a taxa 205/166/18/16 e por byte), CRAM/VSRAM 1x.
 * $1000 words VRAM, tela off, H40: 8192*488/205 = 19500 (piso); sem o fix: 9750.
 * $40 words CRAM: 64*488/205 = 152 (piso). */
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

static void case_vram_fill(void)
{
    reset_case();
    set_reg(&s_v, 0x01, 0x14);
    set_reg(&s_v, 0x0C, 0x81);
    set_reg(&s_v, 0x0F, 0x02);
    set_reg(&s_v, 0x13, 0x00);   /* comprimento low  */
    set_reg(&s_v, 0x14, 0x10);   /* comprimento high -> 0x1000 words */
    set_reg(&s_v, 0x15, 0x00);
    set_reg(&s_v, 0x16, 0x00);
    set_reg(&s_v, 0x17, 0x00);
    gvdp_write_control(&s_v, 0x4000);
    gvdp_write_control(&s_v, 0x0080);
    CHECK(gvdp_consume_68k_stall(&s_v) == 19500u);
    CHECK(g_reads == 0x1000u);
}

static void case_cram_fill(void)
{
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
    CHECK(gvdp_consume_68k_stall(&s_v) == 152u);
    CHECK(g_reads == 0x40u);
}

int main(void)
{
    case_vram_fill();
    case_cram_fill();
    printf(g_fail ? "vdp_dma_stall_test: FALHOU\n" : "vdp_dma_stall_test: OK\n");
    return g_fail;
}

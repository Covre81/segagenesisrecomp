/* 68K data-port writes stall on the VDP's 4-entry FIFO during active display.
 * Golden Axe loc_4AA (move.w (a0)+,(a1) / dbf: 22 cycles) runs at ~61 cycles
 * per VRAM word in BlastEm in active H32 (488 cycles / 8 words per line). */
#include "genesis_vdp.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"line %d: %s\n",__LINE__,#c); exit(1); } } while (0)
static GVDP v;
static uint32_t clk;
static uint32_t now(void) { return clk; }
/* n writes, 'gap' instruction cycles apart; the host adds each stall to its
 * clock like glue_charge_68k_stall. Returns the total stall. */
static uint32_t burst(unsigned n, unsigned gap)
{
    uint32_t total = 0;
    for (unsigned i = 0; i < n; i++) {
        gvdp_write_data(&v, (uint16_t)i);
        uint32_t st = gvdp_consume_68k_stall(&v);
        total += st; clk += st + gap;
    }
    return total;
}
static void setup(unsigned reg1, unsigned h40, unsigned code_hi)
{
    gvdp_init(&v);
    v.reg[1] = (uint8_t)reg1; v.reg[12] = h40 ? 0x81 : 0x00; v.reg[15] = 2;
    v.in_vblank = 0;
    gvdp_write_control(&v, (uint16_t)code_hi);   /* write command, address 0 */
    gvdp_write_control(&v, 0x0000);
    gvdp_consume_68k_stall(&v);
    clk = 1000; gvdp_set_68k_clock(now);
}
int main(void)
{
    /* Active display, H32, VRAM: 784 words settle at 61 cycles each. */
    setup(0x40, 0, 0x4000);
    uint32_t st = burst(784, 22);
    uint32_t want = 784u * (61u - 22u);
    printf("H32 VRAM active: stall=%u want~%u\n", st, want);
    CHECK(st > want - want / 50 && st < want + want / 50);
    CHECK(v.vram[2] == 0 && v.vram[3] == 1);          /* data still lands */

    /* Same burst with the display off: slots are plentiful, no wait. */
    setup(0x00, 0, 0x4000);
    CHECK(burst(784, 22) == 0);

    /* Sparse writes (Nemesis decoder, ~1500 cycles apart): no wait. */
    setup(0x40, 0, 0x4000);
    CHECK(burst(784, 1500) == 0);

    /* CRAM takes one slot: 488/16 = 30.5 cycles per word in H32. */
    setup(0x40, 0, 0xC000);
    st = burst(512, 22);
    printf("H32 CRAM active: stall=%u\n", st);
    CHECK(st > 512u * 8u - 400u && st < 512u * 9u);   /* ~8.5 per word once the FIFO fills */

    /* H40 VRAM: 488 / 9 = 54.2 cycles per word. */
    setup(0x40, 1, 0x4000);
    st = burst(784, 22);
    want = (uint32_t)(784.0 * (488.0 / 9.0 - 22.0));
    printf("H40 VRAM active: stall=%u want~%u\n", st, want);
    CHECK(st > want - want / 50 && st < want + want / 50);

    /* No clock (other hosts, Sega CD machine): model off. */
    setup(0x40, 0, 0x4000); gvdp_set_68k_clock(NULL);
    CHECK(burst(100, 22) == 0);
    puts("PASS: vdp fifo stall");
    return 0;
}

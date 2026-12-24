#ifndef GENESIS_IRQ_ENTRY_TIMING_H
#define GENESIS_IRQ_ENTRY_TIMING_H

#include <stdint.h>

/*
 * Motorola 68000 Genesis auto-vector (!VPA) interrupt entry cycle cost.
 *
 * BlastEm oracle (m68k_core_x86.c:3065-3129):
 *   6   cycles before SR push
 * + 4   write_16(SR)
 * + 13 + (m68k_cycles % 10)  (!VPA 6800 E-clock ack: 9 + 4 + E-clock phase;
 *                              (m68k_cycles + 10) % 10 == m68k_cycles % 10)
 * + 8   write_32_lowfirst(PC)
 * + 8   read_32(vector)
 * + 10  2x prefetch + 2 idle
 * = 49 + (m68k_cycles % 10)  [range 49..58]
 */
static inline uint32_t glue_irq_entry_cycles(uint64_t m68k_cycles)
{
    return 49u + (uint32_t)(m68k_cycles % 10ull);
}

#endif /* GENESIS_IRQ_ENTRY_TIMING_H */

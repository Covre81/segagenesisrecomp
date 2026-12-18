/*
 * input_on_rte.h — Env-gated (GA_INPUT_ON_RTE=1) RTE-synchronized input script
 * stepping and immediate joypad propagation for byte-exact BlastEm 1:1 oracle
 * parity. Off by default (=0): zero effect on normal wall-frame execution.
 */
#ifndef GENESIS_INPUT_ON_RTE_H
#define GENESIS_INPUT_ON_RTE_H

#include <stdint.h>

typedef struct {
    int      on;
    uint64_t rte_frame;
} GaInputOnRteState;

static inline uint16_t ga_input_script_mask_to_gpad(uint8_t mask,
                                                    const uint16_t gpad_bits[8])
{
    uint16_t pm = 0;
    for (int b = 0; b < 8; b++) {
        if (mask & (uint8_t)(1u << b))
            pm |= gpad_bits[b];
    }
    return pm;
}

typedef void    (*ga_ior_tick_fn)(uint64_t frame);
typedef uint8_t (*ga_ior_mask_fn)(int port);
typedef void    (*ga_ior_set_pad_fn)(int port, uint16_t buttons);

static inline int ga_input_on_rte_step(GaInputOnRteState *st,
                                       int script_active,
                                       ga_ior_tick_fn tick_fn,
                                       ga_ior_mask_fn mask_fn,
                                       ga_ior_set_pad_fn set_pad_fn,
                                       const uint16_t gpad_bits[8])
{
    if (!st || !st->on || !script_active)
        return 0;
    if (tick_fn)
        tick_fn(st->rte_frame++);
    if (mask_fn && set_pad_fn) {
        for (int port = 0; port < 2; port++) {
            uint16_t pm = ga_input_script_mask_to_gpad(mask_fn(port), gpad_bits);
            set_pad_fn(port, pm);
        }
    }
    return 1;
}

#endif /* GENESIS_INPUT_ON_RTE_H */

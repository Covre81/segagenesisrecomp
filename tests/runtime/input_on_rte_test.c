/*
 * input_on_rte_test.c — Regression tests for GA_INPUT_ON_RTE=1 (GA-7 Phase 7):
 *   A) Default path (on=0): zero calls to tick/set_pad, rte_frame stays 0.
 *   B) Enabled path (on=1): rte_frame increments exactly 1x per RTE, and
 *      HOLD RIGHT applied on RTE k=0 propagates to port 0 immediately on k=0
 *      (eliminating the 1-frame wall-latch lag observed at stage1 k=1,2).
 *   C) All 8 Genesis button bits map accurately on both ports 0 and 1.
 */
#include <stdio.h>
#include <stdint.h>
#include "input_on_rte.h"

static const uint16_t kBits[8] = {
    0x0001u, 0x0002u, 0x0004u, 0x0008u,
    0x0010u, 0x0020u, 0x0040u, 0x0080u
};

static int      s_tick_calls;
static uint64_t s_last_frame;
static uint8_t  s_script_mask[2];
static int      s_pad_calls;
static uint16_t s_live_pad[2];

static void reset_mocks(void) {
    s_tick_calls = 0;
    s_last_frame = 9999;
    s_script_mask[0] = s_script_mask[1] = 0;
    s_pad_calls = 0;
    s_live_pad[0] = s_live_pad[1] = 0;
}

static void mock_tick(uint64_t frame) {
    s_tick_calls++;
    s_last_frame = frame;
    if (frame == 0) s_script_mask[0] = 0x08u;
    if (frame == 2) s_script_mask[0] = 0x00u;
}
static uint8_t mock_mask(int port) { return (port >= 0 && port < 2) ? s_script_mask[port] : 0; }
static void mock_set_pad(int port, uint16_t buttons) {
    s_pad_calls++;
    if (port >= 0 && port < 2) s_live_pad[port] = buttons;
}

int main(void) {
    reset_mocks();
    GaInputOnRteState st_off = { 0, 0 };
    for (int i = 0; i < 5; i++) {
        int r = ga_input_on_rte_step(&st_off, 1, mock_tick, mock_mask, mock_set_pad, kBits);
        if (r != 0 || st_off.rte_frame != 0 || s_tick_calls != 0 || s_pad_calls != 0) {
            fprintf(stderr, "FAIL A: default path leaked\n");
            return 1;
        }
    }

    reset_mocks();
    GaInputOnRteState st_on = { 1, 0 };
    int r0 = ga_input_on_rte_step(&st_on, 1, mock_tick, mock_mask, mock_set_pad, kBits);
    if (r0 != 1 || st_on.rte_frame != 1 || s_last_frame != 0 || s_live_pad[0] != 0x0008u) {
        fprintf(stderr, "FAIL B0: frame=%llu pad=0x%04X\n", (unsigned long long)st_on.rte_frame, s_live_pad[0]);
        return 1;
    }
    int r1 = ga_input_on_rte_step(&st_on, 1, mock_tick, mock_mask, mock_set_pad, kBits);
    if (r1 != 1 || st_on.rte_frame != 2 || s_last_frame != 1 || s_live_pad[0] != 0x0008u) {
        fprintf(stderr, "FAIL B1\n");
        return 1;
    }
    int r2 = ga_input_on_rte_step(&st_on, 1, mock_tick, mock_mask, mock_set_pad, kBits);
    if (r2 != 1 || st_on.rte_frame != 3 || s_last_frame != 2 || s_live_pad[0] != 0x0000u) {
        fprintf(stderr, "FAIL B2\n");
        return 1;
    }

    for (int b = 0; b < 8; b++) {
        uint16_t got = ga_input_script_mask_to_gpad((uint8_t)(1u << b), kBits);
        if (got != kBits[b]) {
            fprintf(stderr, "FAIL C: bit %d\n", b);
            return 1;
        }
    }

    printf("input_on_rte_test: PASS (default=0 clean, rte_frame 1x/RTE, immediate pad push k=0, 8/8 bits)\n");
    return 0;
}

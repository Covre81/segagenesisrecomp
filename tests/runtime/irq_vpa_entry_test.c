#include <stdint.h>
#include <stdio.h>
#include "irq_entry_timing.h"

static int g_fail = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { \
        printf("FAIL %s:%d: ", __FILE__, __LINE__); \
        printf(__VA_ARGS__); \
        printf("\n"); \
        g_fail = 1; \
    } \
} while (0)

int main(void)
{
    /* All 10 E-clock phases 0..9 must map to 49..58 (BlastEm m68k_core_x86.c:3065-3129). */
    for (uint64_t r = 0; r < 10ull; r++) {
        uint32_t got = glue_irq_entry_cycles(1000ull + r);
        uint32_t exp = 49u + (uint32_t)r;
        CHECK(got == exp, "phase %llu: got %u expected %u",
              (unsigned long long)r, got, exp);
    }

    /* +10 cycle invariance: 6 (pre-SR) + 4 (write_16 SR) does not shift E-clock phase. */
    for (uint64_t base = 0; base < 20ull; base++) {
        CHECK(glue_irq_entry_cycles(base) == glue_irq_entry_cycles(base + 10ull),
              "base %llu != base+10", (unsigned long long)base);
    }

    /* Large 64-bit monotonic cycle counter (> 2^32, e.g. > 560s of 68K execution). */
    uint64_t big = 5000000000ull; /* 5e9 % 10 == 0 */
    for (uint64_t r = 0; r < 10ull; r++) {
        uint32_t got = glue_irq_entry_cycles(big + r);
        uint32_t exp = 49u + (uint32_t)r;
        CHECK(got == exp, "big+%llu: got %u expected %u",
              (unsigned long long)r, got, exp);
    }

    if (g_fail) {
        printf("irq_vpa_entry_test: FAIL\n");
        return 1;
    }
    printf("irq_vpa_entry_test: OK\n");
    return 0;
}

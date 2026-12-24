/* C1-alt regression test: deliberate polling-loop fast-forward yield
 * (glue_yield_for_interrupt_poll -> GLUE_YIELD_POLLFF) must NOT carry positive
 * leftover budget into the next scanline, while preserving negative debt and
 * preserving positive carry on IRQPOLL(5), SPIN(3), Z80POLL(4). */
#include <stdio.h>
#include <stdint.h>
#include "cycle_carry.h"

int main(void)
{
    int fail = 0;

    /* Key assertion: the actual site emitted by glue_yield_for_interrupt_poll
     * must discard positive leftover (+451 -> 488, NOT 939). */
    int32_t r_poll = glue_carry_budget_for_site(451, 488u, GLUE_POLLFF_YIELD_SITE);
    if (r_poll != 488) {
        printf("FAIL key: site=%d prev=+451 -> %d, expected 488\n",
               (int)GLUE_POLLFF_YIELD_SITE, r_poll);
        fail = 1;
    }

    /* Full enum coverage: sites 0..8 with +451, 0, -120 */
    for (int site = 0; site <= 8; site++) {
        int expect_pos = (site == 3 || site == 4 || site == 5) ? 939 : 488;
        int32_t rp = glue_carry_budget_for_site(451, 488u, site);
        int32_t rz = glue_carry_budget_for_site(0, 488u, site);
        int32_t rn = glue_carry_budget_for_site(-120, 488u, site);
        if (rp != expect_pos) {
            printf("FAIL pos: site=%d got=%d expected=%d\n", site, rp, expect_pos);
            fail = 1;
        }
        if (rz != 488) {
            printf("FAIL zero: site=%d got=%d expected=488\n", site, rz);
            fail = 1;
        }
        if (rn != 368) {
            printf("FAIL neg: site=%d got=%d expected=368\n", site, rn);
            fail = 1;
        }
    }

    if (!fail) printf("OK cycle_carry_pollff (GLUE_POLLFF_YIELD_SITE=%d)\n",
                      (int)GLUE_POLLFF_YIELD_SITE);
    return fail;
}

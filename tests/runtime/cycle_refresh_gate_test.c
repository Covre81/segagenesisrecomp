/* Build: cc -std=c99 -Wall -o tgr test_cycle_refresh_gate.c
 * Run:   ./tgr   (exit 0 = PASS, 1 = FALHA) */
#include <stdio.h>
#include "cycle_refresh.h"

static int g_fail = 0;

static void check(int cond, const char *msg)
{
    if (!cond) { printf("FALHOU: %s\n", msg); g_fail = 1; }
    else       { printf("ok: %s\n", msg); }
}

int main(void)
{
    uint32_t c, got, sum;
    int i;

    /* T1 - OFF: identico ao glue_refresh_charge antigo (nao regrediu). */
    {
        uint32_t a = 0u, b = 0u, sa = 0u, sb = 0u;
        for (i = 0; i < 1000; i++) {
            sa += glue_refresh_charge(&a, 7u);
            sb += glue_refresh_charge_gated(&b, 7u, 0);
        }
        check(a == b,  "T1 contador OFF igual ao glue_refresh_charge");
        check(sa == sb,"T1 soma OFF igual ao glue_refresh_charge");
        check(sa == 2u * (7000u / 128u), "T1 soma OFF == 108");
    }

    /* T2 - ON nunca cobra, nem com delta gigante. */
    c = 0u;
    got = glue_refresh_charge_gated(&c, 1000000u, 1);
    check(got == 0u, "T2 display ON nao cobra");
    check(c == 0u,   "T2 contador zerado com display ON");

    /* T3 - ON zera a fase. A variante "congelar" falharia aqui (daria 2). */
    c = 0u;
    glue_refresh_charge_gated(&c, 100u, 0);
    check(c == 100u, "T3 precondicao: fase == 100");
    glue_refresh_charge_gated(&c, 5000u, 1);
    check(c == 0u,   "T3 transicao ON zera a fase");
    got = glue_refresh_charge_gated(&c, 28u, 0);
    check(got == 0u, "T3 OFF pos-ON cobra 0 (nao herda fase)");
    check(c == 28u,  "T3 contador pos-ON == 28");

    /* T4 - ON com cycles == 0 tambem zera a fase. */
    c = 77u;
    got = glue_refresh_charge_gated(&c, 0u, 1);
    check(got == 0u, "T4 cycles==0 nao cobra");
    check(c == 0u,   "T4 cycles==0 com ON zera a fase");

    /* T5 - OFF com cycles == 0 nao toca no contador (contrato do header). */
    c = 42u;
    got = glue_refresh_charge_gated(&c, 0u, 0);
    check(got == 0u, "T5 OFF cycles==0 nao cobra");
    check(c == 42u,  "T5 OFF cycles==0 preserva contador");

    /* T6 - intercalacao OFF/ON nao gera burst no proximo OFF. */
    c = 0u; sum = 0u;
    for (i = 0; i < 64; i++) {
        sum += glue_refresh_charge_gated(&c, 128u, 0);   /* OFF: +2 */
        sum += glue_refresh_charge_gated(&c, 4096u, 1);  /* ON: 0, zera */
    }
    check(sum == 128u, "T6 soma == 128 (sem burst)");
    check(c == 0u,     "T6 contador final == 0");

    /* T7 - OFF longo mantem taxa 2/128 (evidencia do boot). */
    c = 0u; sum = 0u;
    for (i = 0; i < 126; i++) sum += glue_refresh_charge_gated(&c, 18u, 0);
    check(sum == 2u * (2268u / 128u), "T7 OFF 126x18 -> 34");

    if (g_fail) { printf("FALHA\n"); return 1; }
    printf("PASS\n");
    return 0;
}

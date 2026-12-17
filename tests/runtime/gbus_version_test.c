/* gbus_version_test.c -- layout do registrador de versao ($A10001), header genesis_version.h. */
#include <stdio.h>
#include "genesis_version.h"

static int falhas = 0;

static void check(int cond, const char *msg)
{
    if (cond) { printf("ok   : %s\n", msg); }
    else      { printf("FALHA: %s\n", msg); falhas++; }
}

int main(void)
{
    unsigned v = GBUS_VERSION_OVERSEAS_NTSC_NOCD;
    unsigned w = gbus_default_version(1);

    check(v == 0xA0u,                 "default == 0xA0");
    check((v & 0x80u) != 0u,          "bit7 MODE = 1 (overseas)");
    check((v & 0x40u) == 0u,          "bit6 VMOD = 0 (NTSC, nao PAL)");
    check((v & 0x20u) != 0u,          "bit5 DISK = 1 (sem CD)");
    check((v & 0x10u) == 0u,          "bit4 reservado = 0");
    check((v & 0x0Fu) == 0u,          "bits3..0 hwver = 0");

    check((w & 0x20u) == 0u,          "has_cd=1: bit5 limpo (CD presente)");
    check((w & 0x40u) == 0u,          "has_cd=1: bit6 continua 0 (nao virou PAL)");
    check((w & 0x80u) != 0u,          "has_cd=1: bit7 continua 1");
    check(w == 0x80u,                 "has_cd=1: resultado == 0x80");

    if (falhas != 0) { printf("%d verificacao(oes) falharam\n", falhas); return 1; }
    printf("todas as verificacoes passaram\n");
    return 0;
}

/*
 * Teste do tempo de ocupacao do VRAM fill (boot do Golden Axe).
 *
 * FALHA sem a correcao: hoje dma_run_vram_fill_data() grava tudo e limpa
 * dma_fill_pending na mesma chamada, entao o bit 0x0002 nunca sobe e
 * lines_to_fall fica -1.
 *
 * Cenario de referencia (medido): tela OFF (reg1=$34), H40 (reg $0C bit0),
 * autoinc 1 (reg $0F=$01), DMA len 0 => 0x10000, modo fill (reg $17=$80),
 * comando VRAM write para $0000 + data write.
 *
 * DADO DO FILL = 0xABAB (nao 0x0000):
 *   Com 0x0000 o fill escreve 0x00 em toda a VRAM e, como gvdp_init() zera
 *   a VRAM, "VRAM preenchida" e "VRAM intocada" sao identicas: o controle
 *   negativo e indistinguivel e falha.
 *   0xABAB tem os DOIS bytes iguais a 0xAB de proposito, para o esperado
 *   final ("VRAM toda 0xAB") nao depender de o runtime usar o byte alto,
 *   o byte baixo ou a palavra inteira como padrao de fill.
 *   (Com 0xAB00 o teste so passaria se o padrao fosse o byte alto; se o
 *    runtime usasse o byte baixo = 0x00, a VRAM ficaria toda 0x00 e o
 *    controle negativo voltaria a falhar.)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "genesis_vdp.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { \
    printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail = 1; } } while (0)

/* Instancias estaticas: GVDP e grande demais para pilha quando ha duas. */
static GVDP s_v, s_ref, s_blank;

#define FRAME_LINES 262

/* Palavras usadas como dado do fill. */
#define FILL_DATA   0xABABu   /* ambos os bytes = 0xAB: VRAM final toda 0xAB */
#define FILL_BYTE   0xABu

/* Escrita de registro em UMA palavra: 0x8000 | (reg << 8) | val. */
static void set_reg(GVDP *v, unsigned reg, unsigned val)
{
    gvdp_write_control(v, (uint16_t)(0x8000u | ((reg & 0x1Fu) << 8) | (val & 0xFFu)));
}

/* Registros do cenario medido. display_on: 0 => reg1=$34 (off), 1 => $74. */
static void setup_fill_regs(GVDP *v, int display_on)
{
    gvdp_init(v);
    set_reg(v, 0x01, display_on ? 0x74u : 0x34u); /* display on/off, VINT, DMA */
    set_reg(v, 0x0C, 0x81u);                      /* MODE 4, H40               */
    set_reg(v, 0x0F, 0x01u);                      /* autoinc 1, como no boot   */
    /* reg $13 = 0. NAO e "DMA source high": no mapa padrao do VDP, $13 e
     * light-pen / H-interrupt-Y (e sync externo). O comprimento do DMA vem
     * de $14 (byte alto) + bits 7-0 de $15 (byte baixo); "DMA source high"
     * sao os bits 1-0 de $15. Escrever 0 aqui nao muda o cenario (o
     * gvdp_init ja zera os registros); o "len 0 => 0x10000" vem de $14/$15.
     * HIPOTESE a confirmar no switch de gvdp_write_control (case 0x13). */
    set_reg(v, 0x13, 0x00u);
    set_reg(v, 0x14, 0x00u);                      /* DMA len 0 => 0x10000      */
    set_reg(v, 0x17, 0x80u);                      /* modo fill                 */
}

/* Comando VRAM write com DMA para addr (A13-0) + data write que dispara. */
static void start_fill(GVDP *v, uint16_t addr, uint16_t data)
{
    gvdp_write_control(v, (uint16_t)(0x4000u | (addr & 0x3FFFu)));
    gvdp_write_control(v, (uint16_t)(0x80u | ((addr >> 14) & 3u)));
    gvdp_write_data(v, data);
}

/* Roda linhas (line % 262) ate o bit 0x0002 cair; devolve quantas linhas
 * foram precisas, ou -1 se nao caiu em max_lines. */
static int run_until_idle(GVDP *v, int max_lines)
{
    int i;
    for (i = 0; i < max_lines; i++) {
        gvdp_begin_scanline(v, i % FRAME_LINES);
        if ((gvdp_peek_status(v) & 0x0002u) == 0) return i + 1;
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* 1) Caso de referencia: tela off, H40, 64KB.                        */
/*    65538 / 205 = 319,7 -> o bit cai em ~320 linhas.                */
/*    VRAM final identica a de uma instancia preenchida do mesmo jeito */
/*    e obrigatoriamente diferente de uma instancia sem fill.         */
/* ------------------------------------------------------------------ */
static void test_reference_off_h40(void)
{
    unsigned char *snap = (unsigned char *)malloc(65536);
    int lines, i;
    int all_pattern = 1;

    CHECK(snap != NULL);
    if (!snap) return;

    setup_fill_regs(&s_v, 0);
    CHECK((gvdp_peek_status(&s_v) & 0x0002u) == 0);   /* ocioso antes */

    start_fill(&s_v, 0x0000, FILL_DATA);             /* fill byte 0xAB */

    CHECK((gvdp_peek_status(&s_v) & 0x0002u) != 0);  /* ocupado ja na escrita */
    CHECK(gvdp_fill_busy(&s_v) == 1);

    memcpy(snap, s_v.vram, 65536);                   /* opcao (a): VRAM ja final */

    /* Conteudo esperado: o fill cobre os 65536 enderecos (autoinc 1,
     * (addr^1)&0xFFFF, wrap de 16 bits), entao a VRAM inteira fica 0xAB -
     * inclusive os dois bytes da palavra disparadora gravada em addr 0. */
    for (i = 0; i < 65536; i++) {
        if (s_v.vram[i] != FILL_BYTE) { all_pattern = 0; break; }
    }
    CHECK(all_pattern == 1);

    lines = run_until_idle(&s_v, 400);
    CHECK(lines > 0);
    if (lines > 0) CHECK(lines >= 318 && lines <= 322);   /* 320 +- 2 */
    CHECK((gvdp_peek_status(&s_v) & 0x0002u) == 0);       /* continua baixo */
    CHECK(gvdp_fill_busy(&s_v) == 0);

    /* Referencia: mesma maquina, mesmo caminho. */
    setup_fill_regs(&s_ref, 0);
    start_fill(&s_ref, 0x0000, FILL_DATA);
    CHECK(memcmp(snap, s_ref.vram, 65536) == 0);

    /* Controle negativo: sem o comando/fill, a VRAM nao pode ter sido
     * tocada (gvdp_init a deixa zerada; o fill a deixou toda 0xAB). */
    setup_fill_regs(&s_blank, 0);
    CHECK(memcmp(snap, s_blank.vram, 65536) != 0);

    free(snap);
}

/* ------------------------------------------------------------------ */
/* 2) Taxa com a tela LIGADA (reg1 bit6 = 0x40), H40.                 */
/*                                                                    */
/* Quadro = 262 linhas: 224 ativas (0..223) a 18 B/linha              */
/*          + 38 de vblank (224..261) a 205 B/linha.                  */
/*   por quadro: 224*18 + 38*205 = 4032 + 7790 = 11822 B              */
/*                                                                    */
/* Total a transferir: 65538 B (o mesmo total do caso de referencia,  */
/* que caiu em 320 linhas: 65538/205 = 319,7).                        */
/*                                                                    */
/*   5 quadros completos: 5*11822 = 59110 B -> sobram 6428 B          */
/*   6o quadro, 224 linhas ativas: 224*18 = 4032 B -> sobram 2396 B   */
/*   vblank a 205 B/linha: 2396/205 = 11,68 -> 12 linhas              */
/*     (apos 11 linhas faltam 2396-2255 = 141 B; a 12a consome e o    */
/*      bit cai dentro dessa linha)                                   */
/*                                                                    */
/* Total esperado = 5*262 + 224 + 12 = 1310 + 236 = 1546 linhas.      */
/*                                                                    */
/* A conta antiga (1668) estava errada: dividia os 6428 B restantes   */
/* por 18 B/linha sem contar a entrada no vblank, que passa a         */
/* 205 B/linha e termina o fill 122 linhas antes.                     */
/*                                                                    */
/* (Se caesse em ~320, a taxa ativa nao foi aplicada.)                */
/* ------------------------------------------------------------------ */
static void test_active_rate_is_slower(void)
{
    int lines;

    setup_fill_regs(&s_v, 1);
    start_fill(&s_v, 0x0000, FILL_DATA);
    CHECK((gvdp_peek_status(&s_v) & 0x0002u) != 0);

    lines = run_until_idle(&s_v, 4000);
    printf("  [ativo] lines = %d (esperado 1546)\n", lines);
    CHECK(lines > 0);
    if (lines > 0) {
        CHECK(lines >= 1543 && lines <= 1549);   /* 1546 +- 3 */
        CHECK(lines > 1400);                     /* bem acima dos ~320 de blank */
        CHECK(lines < 3641);                     /* 65538/18: blank e mais rapido */
    }
}

/* ------------------------------------------------------------------ */
/* 3) Novo fill recomeca a contagem (design aceito: sem fila).        */
/* ------------------------------------------------------------------ */
static void test_refill_restarts(void)
{
    int lines;

    setup_fill_regs(&s_v, 0);
    start_fill(&s_v, 0x0000, FILL_DATA);
    lines = run_until_idle(&s_v, 400);
    CHECK(lines > 0 && lines <= 322);

    start_fill(&s_v, 0x0000, FILL_DATA);            /* novo fill */
    CHECK((gvdp_peek_status(&s_v) & 0x0002u) != 0);
    CHECK(gvdp_fill_busy(&s_v) == 1);

    lines = run_until_idle(&s_v, 400);
    CHECK(lines > 0);
    if (lines > 0) CHECK(lines >= 318 && lines <= 322);
}

/* ------------------------------------------------------------------ */
/* 4) Snapshot do rollback: o estado de fill sobrevive ao gvdp_rb_*.  */
/* ------------------------------------------------------------------ */
static void test_rb_roundtrip(void)
{
    gvdp_fill_state_t st;
    int i;

    setup_fill_regs(&s_v, 0);
    start_fill(&s_v, 0x0000, FILL_DATA);
    for (i = 0; i < 100; i++) gvdp_begin_scanline(&s_v, i % FRAME_LINES);

    CHECK(gvdp_fill_busy(&s_v) == 1);

    gvdp_rb_fill_get(&st);
    CHECK(st.active == 1);
    CHECK(st.remaining > 0 && st.remaining < 65538);

    gvdp_rb_fill_set(&st);                 /* "rollback" sem efeito */
    CHECK(gvdp_fill_busy(&s_v) == 1);
    CHECK((gvdp_peek_status(&s_v) & 0x0002u) != 0);

    /* Zerar o snapshot desliga o busy: prova que o set e que manda. */
    st.active = 0;
    gvdp_rb_fill_set(&st);
    CHECK(gvdp_fill_busy(&s_v) == 0);
    CHECK((gvdp_peek_status(&s_v) & 0x0002u) == 0);
}

int main(void)
{
    test_reference_off_h40();
    test_active_rate_is_slower();
    test_refill_restarts();
    test_rb_roundtrip();
    if (g_fail) { printf("FALHOU\n"); return 1; }
    printf("OK\n");
    return 0;
}

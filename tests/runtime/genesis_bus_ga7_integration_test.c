/* =============================================================================
 * tests/runtime/genesis_bus_ga7_integration_test.c
 *
 * GA-7 Fase 3 — teste de INTEGRACAO (nao unitario de header).
 *
 * Cobre tres coisas que os testes de header (rom_mirror_test.c,
 * gbus_version_test.c) NAO cobrem:
 *
 *   T1  $A10001/$A10000 atravessam o barramento REAL (GenesisBus + gbus_init)
 *       e devolvem 0xA0. Falha se alguem reverter `b->version = 0x80` em
 *       gbus_init, ou se o dispatch de IO deixar de expor b->version.
 *
 *   T2  O espelho de ROM (glue_rom_mirror) e visivel pelo barramento:
 *       gbus_read8/16 em $090000/$0FFFFF/$3FFFFE batem com as palavras
 *       espelhadas em $010000/$07FFFF/$07FFFE.
 *
 *   T3  Guarda textual: a linha
 *         glue_rom_mirror(g_rom, (uint32_t)sizeof(g_rom), (uint32_t)copy_len);
 *       continua existindo DENTRO do corpo de glue_init(), depois do
 *       memcpy(g_rom, ...). Ver item (3) da resposta: isto e um tripwire,
 *       nao um oraculo semantico.
 *
 * Regra do projeto: este teste falha SEM a correcao GA-7. As pre-condicoes
 * explicitas (padrao nao-degenerado, ROM != espelho antes do glue_rom_mirror)
 * existem para garantir que a falha e verdadeira e nao um falso positivo.
 *
 * Oraculo de referencia: BlastEm (comportamento do registrador de versao e
 * do mapeamento de ROM). Aqui so verificamos invariants do nosso barramento.
 *
 * MSVC / C11. Sem variadic macros (preprocessador tradicional do MSVC).
 * ========================================================================== */

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "genesis_bus.h"
#include "genesis_vdp.h"
#include "genesis_version.h"
#include "rom_mirror.h"
#include "cycle_refresh.h"

/* ---------------------------------------------------------------------------
 * Harnes de assercao (nao-variadico de proposito: MSVC tradicional)
 * ------------------------------------------------------------------------ */

static int g_failures = 0;
static int g_checks   = 0;

#define CHECK(cond, msg)                                                        \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(cond)) {                                                         \
            ++g_failures;                                                      \
            fprintf(stderr, "FALHA %s:%d: %s\n", __FILE__, __LINE__, (msg));  \
        }                                                                      \
    } while (0)

static void INFO(const char *fmt, ...)
{
    va_list ap;
    fputs("[info] ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

/* ---------------------------------------------------------------------------
 * Stubs dos externos que runner/video/genesis_bus.c referencia.
 * Mesmo estilo de tests/runtime/genesis_machine_sram_state_test.c:
 * definimos os globais/funcoes aqui para o link fechar sem puxar glue.c,
 * genesis_machine.c, genesis_vdp.c nem o audio.
 * ------------------------------------------------------------------------ */

/* --- globais de dados (declarados extern em genesis_bus.c) --- */
uint8_t   g_rom[0x400000];
uint8_t  *g_rom_ext      = NULL;   /* opt-in expansion ROM em $400000 */
uint32_t  g_rom_ext_size = 0;      /* 0 = nenhuma (default)           */
uint8_t   g_ram[0x010000];

uint32_t  g_audio_cycle_counter = 0;
uint32_t  g_68k_stamp_rebase    = 0;

uint8_t        g_sndwatch[0x2000];
unsigned long  g_snd_frame      = 0;
unsigned       g_snd_pcz        = 0;

/* --- maquina / Z80 --- */
uint32_t machine_z80_stamp(void) { return 0u; }
uint32_t machine_z80_pc(void)    { return 0u; }

/* genesis_machine.h */
void machine_set_pad(int port, uint16_t buttons)
{
    (void)port; (void)buttons;
}

static uint32_t g_bus_enter_calls = 0u;
static uint32_t g_bus_enter_wait_sum = 0u;
void glue_charge_68k_stall(uint32_t cycles) { (void)cycles; }
uint32_t glue_bus_enter(uint32_t a)
{
    uint32_t w = glue_z80_bus_wait_cycles(a);
    ++g_bus_enter_calls;
    g_bus_enter_wait_sum += w;
    return w;
}
void glue_bus_exit(uint32_t a) { (void)a; }

/* --- tracers de som (assinaturas dadas na evidencia) --- */
void snd_trace_68k_write(uint16_t off, uint8_t oldv, uint8_t newv,
                         int busreq, int reset_off)
{
    (void)off; (void)oldv; (void)newv; (void)busreq; (void)reset_off;
}
void snd_trace_z80(uint16_t off, uint8_t val, int is_write)
{
    (void)off; (void)val; (void)is_write;
}
void snd_trace_busreq(const char *what, int val)
{
    (void)what; (void)val;
}

/* --- VDP (assinaturas de genesis_vdp.h, dadas na evidencia) --- */
uint16_t gvdp_read_data(GVDP *v)              { (void)v; return 0u; }
uint16_t gvdp_read_control(GVDP *v)           { (void)v; return 0u; }
uint16_t gvdp_read_hv_counter(const GVDP *v)  { (void)v; return 0u; }
void     gvdp_write_data(GVDP *v, uint16_t d) { (void)v; (void)d; }
void     gvdp_write_control(GVDP *v, uint16_t d) { (void)v; (void)d; }
uint16_t gvdp_peek_status(const GVDP *v)      { (void)v; return 0u; }
uint32_t gvdp_consume_68k_stall(GVDP *v)      { (void)v; return 0u; }

/* genesis_vdp.h */
uint16_t gvdp_peek_data(const GVDP *v)        { (void)v; return 0u; }

/* --- audio (../audio/event_queue.h, ../audio/mixer.h) --- */
void audio_event_push(uint32_t cycle_stamp, uint8_t port, uint8_t value)
{
    (void)cycle_stamp; (void)port; (void)value;
}
void audio_mixer_drain(uint32_t frame_end_cycle,
                       int16_t *fm_stereo_out, size_t fm_cap, size_t *fm_written,
                       int16_t *psg_mono_out,  size_t psg_cap, size_t *psg_written)
{
    (void)frame_end_cycle; (void)fm_stereo_out; (void)fm_cap;
    (void)psg_mono_out; (void)psg_cap;
    if (fm_written)  *fm_written  = 0;
    if (psg_written) *psg_written = 0;
}

/* ---------------------------------------------------------------------------
 * T1 — versao do console vista pelo barramento real
 * ------------------------------------------------------------------------ */

static void test_version_via_bus(void)
{
    GenesisBus b;
    uint8_t  r_odd;
    uint16_t w_even;

    memset(&b, 0, sizeof b);
    gbus_init(&b, NULL);

    INFO("b->version = 0x%02X (esperado 0xA0 = gbus_default_version(0))",
         (unsigned)b.version);

    /* Cross-check com o helper: se gbus_default_version mudar, o teste
     * aponta para qual dos dois lados esta errado. */
    CHECK(gbus_default_version(0) == 0xA0,
          "gbus_default_version(0) deve ser 0xA0 (Genesis/Mega Drive)");
    CHECK(b.version == 0xA0u,
          "gbus_init deve setar b->version = 0xA0; reverter para 0x80 e regressao GA-7");

    r_odd  = gbus_read8(&b, 0xA10001u);
    w_even = gbus_read16(&b, 0xA10000u);

    INFO("gbus_read8($A10001)  = 0x%02X", (unsigned)r_odd);
    INFO("gbus_read16($A10000) = 0x%04X  (byte baixo 0x%02X)",
         (unsigned)w_even, (unsigned)(w_even & 0xFFu));

    /* HIPOTESE H1: que estes dois enderecos caiam no case 0x00 de io_read.
     * Se falhar aqui mas b->version == 0xA0, o problema e o dispatch de IO,
     * nao o versionamento — ver grep de io_read em genesis_bus.c. */
    CHECK(r_odd == 0xA0u,
          "gbus_read8($A10001) deve devolver 0xA0 (registrador de versao via io_read)");
    CHECK((w_even & 0xFFu) == 0xA0u,
          "gbus_read16($A10000) & 0xFF deve valer 0xA0 (registrador de versao via io_read)");
}

/* ---------------------------------------------------------------------------
 * T2 — espelho de ROM visto pelo barramento
 * ------------------------------------------------------------------------ */

/* Padrao nao-degenerado: LCG de 32 bits deslocado. Nao e periodico em
 * 0x80000, portanto "ROM != espelho" antes da chamada e uma pre-condicao
 * verdadeira (e o teste prova isso mais abaixo). */
static void fill_rom_pattern(void)
{
    uint32_t s = 0x00012345u;
    uint32_t i;
    for (i = 0; i < (uint32_t)sizeof g_rom; ++i) {
        s = s * 1664525u + 1013904223u;
        g_rom[i] = (uint8_t)(s >> 16);
    }
}

static void test_rom_mirror_via_bus(void)
{
    GenesisBus b;
    uint32_t written;
    uint32_t expect_written;

    memset(&b, 0, sizeof b);
    gbus_init(&b, NULL);
    fill_rom_pattern();

    /* ---- pre-condicoes: sem o espelho, os pares JA devem diferir ---- */
    CHECK(g_rom[0x010000u] != g_rom[0x090000u],
          "padrao degenerado em 0x010000/0x090000 (bug do teste, nao do motor)");
    CHECK(g_rom[0x07FFFFu] != g_rom[0x0FFFFFu],
          "padrao degenerado em 0x07FFFF/0x0FFFFF (bug do teste, nao do motor)");

    /* O barramento esta mesmo vendo g_rom? (tambem prova que a SRAM nao
     * sombreia a faixa de ROM neste setup) */
    CHECK(gbus_read16(&b, 0x010000u) ==
              (uint16_t)((g_rom[0x010000u] << 8) | g_rom[0x010001u]),
          "gbus_read16($010000) deve bater com g_rom[0x010000..0x010001]");
    CHECK(gbus_read16(&b, 0x090000u) != gbus_read16(&b, 0x010000u),
          "PRE-CONDICAO: antes do glue_rom_mirror, $090000 != $010000 "
          "(se isto falha, o espelho ja esta ativo ou o padrao e degenerado)");
    CHECK(gbus_read8(&b, 0x0FFFFFu) != gbus_read8(&b, 0x07FFFFu),
          "PRE-CONDICAO: antes do glue_rom_mirror, $0FFFFF != $07FFFF");

    /* ---- a chamada, exatamente como glue_init faz ---- */
    written = glue_rom_mirror(g_rom, (uint32_t)sizeof g_rom, 0x80000u);
    expect_written = (uint32_t)sizeof g_rom - 0x80000u;   /* 0x380000 */

    INFO("glue_rom_mirror escreveu %lu bytes (esperado %lu)",
         (unsigned long)written, (unsigned long)expect_written);
    CHECK(written == expect_written,
          "glue_rom_mirror(g_rom, 0x400000, 0x80000) deve escrever 0x380000 bytes");

    /* ---- pos-condicoes pelo barramento ---- */
    CHECK(gbus_read16(&b, 0x090000u) == gbus_read16(&b, 0x010000u),
          "espelho: gbus_read16($090000) deve igualar gbus_read16($010000)");

    CHECK(gbus_read8(&b, 0x0FFFFFu) == gbus_read8(&b, 0x07FFFFu),
          "espelho: gbus_read8($0FFFFF) deve igualar gbus_read8($07FFFF)");

    CHECK(gbus_read16(&b, 0x3FFFFEu) == gbus_read16(&b, 0x07FFFEu),
          "espelho: gbus_read16($3FFFFE) deve igualar a palavra em $07FFFE");

    /* amarra o barramento ao array cru (pega parity bug do gbus_read8) */
    CHECK(gbus_read16(&b, 0x3FFFFEu) ==
              (uint16_t)((g_rom[0x07FFFEu] << 8) | g_rom[0x07FFFFu]),
          "gbus_read16($3FFFFE) deve ser a palavra espelhada de g_rom[0x07FFFE..0x07FFFF]");

    /* mais dois pontos do espelho, para nao depender de um so par */
    CHECK(gbus_read16(&b, 0x2FFFFEu) == gbus_read16(&b, 0x07FFFEu),
          "espelho: gbus_read16($2FFFFE) deve igualar a palavra em $07FFFE");
    CHECK(gbus_read8(&b, 0x2FFFFFu) == gbus_read8(&b, 0x07FFFFu),
          "espelho: gbus_read8($2FFFFF) deve igualar gbus_read8($07FFFF)");

    /* ---- no-op quando len >= cap (protege contra args trocados) ---- */
    {
        uint8_t  saved = g_rom[0x3FFFFFu];
        uint32_t n = glue_rom_mirror(g_rom, (uint32_t)sizeof g_rom,
                                     (uint32_t)sizeof g_rom);
        CHECK(n == 0u, "glue_rom_mirror com len >= cap deve ser no-op (retornar 0)");
        CHECK(g_rom[0x3FFFFFu] == saved,
              "glue_rom_mirror no-op nao deve alterar a ROM");
    }
}

/* ---------------------------------------------------------------------------
 * T3 — guarda textual da ligacao em glue_init()
 *
 * glue.c e pesado demais para linkar no teste, entao recebemos o caminho de
 * runner/glue.c em argv[1] e exigimos que, DENTRO do corpo de glue_init(),
 * apareca glue_rom_mirror(g_rom, ... sizeof(g_rom) ... copy_len) DEPOIS de
 * memcpy(g_rom, ...).
 *
 * Normalizacao antes de comparar: comentarios removidos e TODO whitespace
 * removido. Isso torna a guarda imune a reformatacao/indentacao/quebra de
 * linha, mas NAO e imune a refactor (ver verdict no PR).
 * Limitacao conhecida: literais de string contendo "//" ou "/*" seriam
 * mutilados pela remocao de comentarios. Aceitavel para um tripwire.
 * ------------------------------------------------------------------------ */

static char *slurp_file(const char *path)
{
    FILE *f;
    long  n;
    char *buf;

    f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    n = ftell(f);
    if (n < 0) { fclose(f); return NULL; }
    rewind(f);

    buf = (char *)malloc((size_t)n + 1u);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return NULL; }
    buf[n] = '\0';
    fclose(f);
    return buf;
}

/* Remove comentarios e todo whitespace. Devolve malloc'd ou NULL. */
static char *compact_source(const char *src, size_t len)
{
    char  *out;
    size_t o = 0u, i = 0u;

    out = (char *)malloc(len + 1u);
    if (!out) return NULL;

    while (i < len) {
        char c = src[i];
        if (c == '/' && i + 1u < len && src[i + 1u] == '/') {
            while (i < len && src[i] != '\n') ++i;
            continue;
        }
        if (c == '/' && i + 1u < len && src[i + 1u] == '*') {
            i += 2u;
            while (i + 1u < len && !(src[i] == '*' && src[i + 1u] == '/')) ++i;
            i = (i + 1u < len) ? i + 2u : len;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' ||
            c == '\f' || c == '\v') { ++i; continue; }
        out[o++] = c;
        ++i;
    }
    out[o] = '\0';
    return out;
}

/* Acha o '{' do corpo da DEFINICAO de glue_init (ignora prototipos: exige
 * '{' depois dos parenteses). Devolve ponteiro para o '{' ou NULL. */
static const char *find_glue_init_brace(const char *compact)
{
    const char *p = compact;

    while ((p = strstr(p, "glue_init")) != NULL) {
        const char *q = p + 9;
        int depth = 1;

        if (*q != '(') { p += 9; continue; }
        ++q;
        while (*q && depth > 0) {
            if (*q == '(') ++depth;
            else if (*q == ')') --depth;
            ++q;
        }
        if (depth != 0) return NULL;      /* parenteses nao fechados */
        if (*q != '{') { p += 9; continue; }  /* era prototipo/uso */
        return q;
    }
    return NULL;
}

/* Extensao do bloco aberto em `open` (que aponta para '{'). */
static size_t brace_span(const char *open)
{
    const char *p = open;
    int depth = 0;

    while (*p) {
        if (*p == '{') ++depth;
        else if (*p == '}') {
            --depth;
            if (depth == 0) return (size_t)(p - open + 1);
        }
        ++p;
    }
    return 0u;
}

static void test_glue_init_wiring(const char *glue_path)
{
    char        *raw;
    char        *compact;
    const char  *brace;
    size_t       span;
    char        *body;
    const char  *p_memcpy;
    const char  *p_mirror;
    const char  *p_cap;
    const char  *p_len;

    raw = slurp_file(glue_path);
    if (!raw) {
        /* Estrito de proposito: um teste que pula em silencio nao e teste. */
        fprintf(stderr, "FALHA: nao consegui abrir %s\n", glue_path);
        ++g_failures;
        return;
    }

    compact = compact_source(raw, strlen(raw));
    free(raw);
    if (!compact) { fprintf(stderr, "FALHA: OOM compactando glue.c\n"); ++g_failures; return; }

    brace = find_glue_init_brace(compact);
    if (!brace) {
        fprintf(stderr, "FALHA: nao achei a definicao de glue_init() em %s\n", glue_path);
        ++g_failures;
        free(compact);
        return;
    }

    span = brace_span(brace);
    if (span == 0u) {
        fprintf(stderr, "FALHA: chaves de glue_init() nao fecham em %s\n", glue_path);
        ++g_failures;
        free(compact);
        return;
    }

    body = (char *)malloc(span + 1u);
    if (!body) { fprintf(stderr, "FALHA: OOM copiando corpo\n"); ++g_failures; free(compact); return; }
    memcpy(body, brace, span);
    body[span] = '\0';

    p_memcpy = strstr(body, "memcpy(g_rom,");
    p_mirror = strstr(body, "glue_rom_mirror(g_rom,");

    INFO("corpo de glue_init(): %lu bytes compactados", (unsigned long)span);

    CHECK(p_memcpy != NULL,
          "glue_init() deve conter memcpy(g_rom, ...) — a carga da ROM sumiu?");
    CHECK(p_mirror != NULL,
          "REGRESSAO GA-7: glue_init() nao chama glue_rom_mirror(g_rom, ...). "
          "Sem isso a ROM de 0x80000 nao e espelhada em 0x400000 e o jogo le "
          "lixo em $080000+.");
    CHECK(p_memcpy && p_mirror && p_memcpy < p_mirror,
          "glue_rom_mirror() deve vir DEPOIS do memcpy(g_rom, ...) em glue_init()");

    if (p_mirror) {
        /* Ordem dos argumentos: cap = sizeof(g_rom), len = copy_len.
         * Se alguem trocar, glue_rom_mirror vira no-op silencioso. */
        p_cap = strstr(p_mirror, "sizeof(g_rom)");
        p_len = strstr(p_mirror, "copy_len");
        CHECK(p_cap != NULL,
              "glue_rom_mirror() em glue_init() deve usar sizeof(g_rom) como cap");
        CHECK(p_len != NULL,
              "glue_rom_mirror() em glue_init() deve usar copy_len como len");
        CHECK(p_cap && p_len && p_cap < p_len,
              "glue_rom_mirror(g_rom, cap, len): sizeof(g_rom) deve vir antes de copy_len");
    }

    if (g_failures) {
        size_t show = span < 600u ? span : 600u;
        fprintf(stderr, "---- inicio de glue_init() (compactado, %lu bytes) ----\n",
                (unsigned long)show);
        fwrite(body, 1, show, stderr);
        fprintf(stderr, "\n---- fim ----\n");
    }

    free(body);
    free(compact);
}

/* --------------------------------------------------------------------------- */

static void test_z80_bus_wait_width_via_bus(void)
{
    GVDP vdp;
    GenesisBus b;
    memset(&vdp, 0, sizeof vdp);
    gbus_init(&b, &vdp);

    /* 8-bit e 16-bit devem chamar glue_bus_enter 1x cada (+1 wait em $A00000). */
    g_bus_enter_calls = 0u; g_bus_enter_wait_sum = 0u;
    (void)gbus_read8(&b, 0xA00000u);
    gbus_write8(&b, 0xA00000u, 0x12u);
    (void)gbus_read16(&b, 0xA00000u);
    gbus_write16(&b, 0xA00000u, 0x3456u);
    CHECK(g_bus_enter_calls == 4u,
          "Z80 read8/write8/read16/write16 devem chamar glue_bus_enter 1x cada (total 4)");
    CHECK(g_bus_enter_wait_sum == 4u,
          "Z80 8/16-bit em $A00000 deve somar 1 ciclo de wait por acesso (total 4)");

    /* Controle fora da janela Z80 ($A10000): 1x cada, wait = 0. */
    g_bus_enter_calls = 0u; g_bus_enter_wait_sum = 0u;
    (void)gbus_read8(&b, 0xA10000u);
    (void)gbus_read16(&b, 0xA10000u);
    CHECK(g_bus_enter_calls == 2u,
          "IO $A10000 read8/read16 devem chamar glue_bus_enter 1x cada");
    CHECK(g_bus_enter_wait_sum == 0u,
          "IO $A10000 nao deve cobrar wait-state de Z80");

    /* Peek nao deve entrar no barramento nem cobrar wait-state. */
    g_bus_enter_calls = 0u; g_bus_enter_wait_sum = 0u;
    (void)gbus_peek8(&b, 0xA00000u);
    (void)gbus_peek16(&b, 0xA00000u);
    CHECK(g_bus_enter_calls == 0u && g_bus_enter_wait_sum == 0u,
          "gbus_peek8/16 nao devem chamar glue_bus_enter nem cobrar wait");
}

int main(int argc, char **argv)
{
    const char *glue_path;

    fprintf(stderr, "== GA-7 Fase 3: genesis_bus integration ==\n");

    test_version_via_bus();
    test_rom_mirror_via_bus();
    test_z80_bus_wait_width_via_bus();

    if (argc < 2) {
        fprintf(stderr,
                "FALHA: argv[1] deve ser o caminho de runner/glue.c "
                "(o CTest passa ${CMAKE_CURRENT_LIST_DIR}/../runner/glue.c)\n");
        ++g_failures;
    } else {
        glue_path = argv[1];
        INFO("guarda de glue_init() em: %s", glue_path);
        test_glue_init_wiring(glue_path);
    }

    fprintf(stderr, "== %d verificacoes, %d falha(s) ==\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}

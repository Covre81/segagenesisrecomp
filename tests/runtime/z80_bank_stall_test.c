/* Teste unitario do stall de arbitragem Z80->68K na janela bancaria $8000-$FFFF (C3).
 * Oraculo BlastEm (genesis.c:1800 z80_read_bank, :1838 z80_write_bank):
 *   gen->m68k->cycles += 8 * MCLKS_PER_68K  -> 8 ciclos 68K por acesso $8000-$FFFF.
 * Cobre: positivo read/write $8000/$FFFF, fronteira $7FFF/$8000, negativo $0000-$7FFF,
 * dreno read-and-clear, e rollback via copia de GenesisBus. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "genesis_bus.h"

/* Stubs minimos exigidos por genesis_bus.c fora do runner completo. */
uint8_t g_rom[0x400000];
uint8_t *g_rom_ext = NULL;
uint32_t g_rom_ext_size = 0u;
uint8_t g_ram[0x010000];
uint32_t g_audio_cycle_counter = 0u;
uint32_t g_68k_stamp_rebase = 0u;
uint8_t g_sndwatch[0x2000];
unsigned long g_snd_frame = 0ul;
unsigned g_snd_pcz = 0u;
uint32_t machine_z80_stamp(void) { return 0u; }
uint32_t machine_z80_pc(void) { return 0u; }
void glue_charge_68k_stall(uint32_t c) { (void)c; }
void audio_event_push(uint32_t s, uint8_t p, uint8_t v) { (void)s; (void)p; (void)v; }
void snd_trace_68k_write(uint16_t o, uint8_t oldv, uint8_t newv, int br, int rs) { (void)o; (void)oldv; (void)newv; (void)br; (void)rs; }
void snd_trace_z80(uint16_t o, uint8_t v, int w) { (void)o; (void)v; (void)w; }
void snd_trace_busreq(const char *w, int v) { (void)w; (void)v; }
void gvdp_write_control(GVDP *v, uint16_t val) { (void)v; (void)val; }
void gvdp_write_data(GVDP *v, uint16_t val) { (void)v; (void)val; }
uint16_t gvdp_read_control(GVDP *v) { (void)v; return 0u; }
void glue_bus_enter(uint32_t a) { (void)a; }
void glue_bus_exit(uint32_t a) { (void)a; }
uint16_t gvdp_read_status(GVDP *v) { (void)v; return 0u; }
uint16_t gvdp_peek_status(const GVDP *v) { (void)v; return 0u; }
uint16_t gvdp_read_data(GVDP *v) { (void)v; return 0u; }
uint16_t gvdp_peek_data(const GVDP *v) { (void)v; return 0u; }
uint16_t gvdp_read_hv_counter(const GVDP *v) { (void)v; return 0u; }
uint32_t gvdp_consume_68k_stall(GVDP *v) { (void)v; return 0u; }
int g_audio_chip_writer_is_z80 = 0;
uint32_t g_audio_chip_writer_pc = 0u;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail = 1; } } while (0)

int main(void)
{
    GenesisBus bus, snap;
    GVDP vdp;
    memset(&vdp, 0, sizeof vdp);
    gbus_init(&bus, &vdp);
    CHECK(gbus_consume_z80_68k_stall(&bus) == 0u);

    /* Negativo: $0000-$7FFF nao toca barramento 68K -> 0 ciclos */
    (void)gbus_z80_read(&bus, 0x0000u);
    (void)gbus_z80_read(&bus, 0x3FFFu);
    (void)gbus_z80_read(&bus, 0x4000u);
    (void)gbus_z80_read(&bus, 0x5FFFu);
    (void)gbus_z80_read(&bus, 0x6000u);
    (void)gbus_z80_read(&bus, 0x7FFFu);
    gbus_z80_write(&bus, 0x0010u, 0x5Au);
    gbus_z80_write(&bus, 0x6000u, 0x01u);
    gbus_z80_write(&bus, 0x7F11u, 0x9Fu);
    CHECK(gbus_consume_z80_68k_stall(&bus) == 0u);

    /* Fronteira + Positivo: read $8000 e $FFFF, write $8000 -> 8 ciclos cada */
    g_rom[0x0000] = 0xABu;
    bus.z80_bank = 0;
    CHECK(gbus_z80_read(&bus, 0x8000u) == 0xABu);
    CHECK(gbus_consume_z80_68k_stall(&bus) == GBUS_Z80_68K_STALL_CYC);
    CHECK(gbus_consume_z80_68k_stall(&bus) == 0u);

    (void)gbus_z80_read(&bus, 0xFFFFu);
    gbus_z80_write(&bus, 0x8000u, 0x12u);
    CHECK(gbus_consume_z80_68k_stall(&bus) == 2u * GBUS_Z80_68K_STALL_CYC);
    CHECK(gbus_consume_z80_68k_stall(&bus) == 0u);

    /* Rollback: copia por valor de GenesisBus preserva acumulador pendente */
    (void)gbus_z80_read(&bus, 0x8000u);
    snap = bus;
    (void)gbus_z80_read(&bus, 0x8001u);
    (void)gbus_z80_read(&bus, 0x8002u);
    CHECK(gbus_consume_z80_68k_stall(&bus) == 3u * GBUS_Z80_68K_STALL_CYC);
    bus = snap;
    CHECK(gbus_consume_z80_68k_stall(&bus) == 1u * GBUS_Z80_68K_STALL_CYC);
    CHECK(gbus_consume_z80_68k_stall(&bus) == 0u);

    printf(g_fail ? "z80_bank_stall_test: FALHOU\n" : "z80_bank_stall_test: OK\n");
    return g_fail;
}

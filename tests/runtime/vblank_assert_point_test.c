#include "genesis_machine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "line %d: %s\n", __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

unsigned long g_snd_frame;
unsigned g_snd_line;

void gbus_init(GenesisBus *b, GVDP *vdp)
{
    memset(b, 0, sizeof(*b));
    b->vdp = vdp;
}

uint16_t gbus_read16(GenesisBus *b, uint32_t addr)
{
    (void)b;
    (void)addr;
    return 0;
}

uint8_t gbus_z80_read(GenesisBus *b, uint16_t addr)
{
    (void)b;
    (void)addr;
    return 0;
}

uint32_t gbus_consume_z80_68k_stall(GenesisBus *b) { (void)b; return 0u; }
void glue_charge_z80_bus_stall(uint32_t c) { (void)c; }

void gbus_z80_write(GenesisBus *b, uint16_t addr, uint8_t val)
{
    (void)b;
    (void)addr;
    (void)val;
}

static int g_record_first_chunk = 0;
static uint32_t g_first_chunk_cycles = 0u;




int glue_own_hint_service_latched(GVDP *vdp)
{
    (void)vdp;
    return 0;
}

void gvdp_init(GVDP *v)
{
    memset(v, 0, sizeof(*v));
}


void gvdp_evaluate_scanline(GVDP *v, int line)
{
    (void)v;
    (void)line;
}

int gvdp_ext_active(void)
{
    return 0;
}

uint16_t gvdp_ext_color(int row, int line, int nib)
{
    (void)row;
    (void)line;
    (void)nib;
    return 0;
}

const uint32_t *gvdp_host_palette(void)
{
    return NULL;
}

int gvdp_interlace_double(const GVDP *v)
{
    (void)v;
    return 0;
}

uint32_t gvdp_rb_pending_stall(void)
{
    return 0;
}

void gvdp_rb_set_pending_stall(uint32_t v)
{
    (void)v;
}

void gvdp_rb_fill_get(gvdp_fill_state_t *out)
{
    out->active    = 0;
    out->remaining = 0;
}

void gvdp_rb_fill_set(const gvdp_fill_state_t *in)
{
    (void)in;
}

void gvdp_rb_fifo_get(gvdp_fifo_state_t *out)
{
    memset(out, 0, sizeof *out);
}

void gvdp_rb_fifo_set(const gvdp_fifo_state_t *in)
{
    (void)in;
}

int gvdp_render_scanline(GVDP *v, int line, uint8_t *out)
{
    (void)v;
    (void)line;
    (void)out;
    return 0;
}

int gvdp_active_width(const GVDP *v)
{
    (void)v;
    return 320;
}

int gvdp_capture_presented_scanline(GVDP *v,int line,GVDPRasterRow *row)
{
    (void)v;(void)line;(void)row;
    return 0;
}

int gvdp_compose_captured(const GVDPRasterRow *row,uint8_t *out)
{
    (void)row;(void)out;
    return 0;
}

int gvdp_screen_height(const GVDP *v)
{
    (void)v;
    return 224;
}

void gvdp_set_unlimited_sprites(int enabled)
{
    (void)enabled;
}

int gvdp_unlimited_sprites(void)
{
    return 0;
}

void z80_init(z80 *const state)
{
    (void)state;
}

void z80_step(z80 *const state)
{
    (void)state;
}

static void set_current_geometry(GenesisBus *bus)
{
    bus->sram_present = 1;
    bus->sram_base = 0x200000u;
    bus->sram_end = 0x203FFFu;
    bus->sram_size = 0x4000u;
    bus->sram_always_mapped = 1;
}

static void set_saved_state(GenesisMachine *machine)
{
    memset(machine, 0, sizeof(*machine));
    machine->bus.sram_present = 1;
    machine->bus.sram_enabled = 1;
    machine->bus.sram_base = 0x100000u;
    machine->bus.sram_end = 0x1003FFu;
    machine->bus.sram_size = 0x400u;
    machine->bus.sram[0] = 0x53u;
    machine->bus.sram[0x3FFF] = 0x46u;
}

static void check_loaded_state(void)
{
    CHECK(g_machine.bus.sram_present == 1);
    CHECK(g_machine.bus.sram_enabled == 1);
    CHECK(g_machine.bus.sram_always_mapped == 1);
    CHECK(g_machine.bus.sram_base == 0x200000u);
    CHECK(g_machine.bus.sram_end == 0x203FFFu);
    CHECK(g_machine.bus.sram_size == 0x4000u);
    CHECK(g_machine.bus.sram[0] == 0x53u);
    CHECK(g_machine.bus.sram[0x3FFF] == 0x46u);
}


static int g_fail = 0;
#undef CHECK
#define CHECK(c) do { if (!(c)) { printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail = 1; } } while (0)

unsigned gvdp_begin_scanline(GVDP *v, int line) {
    v->in_vblank = (line >= 224) ? 1 : 0;
    return (line == 224) ? GVDP_IRQ_VBLANK : 0u;
}

static int g_case = 0;
static int g_sr_masked = 0;
static int g_vint_latched = 0;
static int g_vint_assert_line = -1;
static int g_vint_assert_before_chunk = -1;
static int g_vint_delivered_line = -1;
static int g_chunk_ran_on_224 = 0;
static int g_post_unmask_ran_before_vint = 0;

void glue_own_interrupt(int level, GVDP *vdp) {
    (void)vdp;
    if (level != 6) return;
    g_vint_assert_line = (int)g_snd_line;
    g_vint_assert_before_chunk = g_chunk_ran_on_224 ? 0 : 1;
    if (g_sr_masked) {
        g_vint_latched = 1;
    } else {
        g_vint_latched = 0;
        g_vint_delivered_line = (int)g_snd_line;
    }
}

int glue_own_vint_service_latched(GVDP *vdp) {
    (void)vdp;
    if (g_vint_latched && !g_sr_masked) {
        g_vint_latched = 0;
        g_vint_delivered_line = (int)g_snd_line;
        return 1;
    }
    return 0;
}

void glue_run_game_chunk(uint32_t cycles) {
    (void)cycles;
    if (g_snd_line == 224) {
        g_chunk_ran_on_224 = 1;
        if (g_case == 1) {
            g_sr_masked = 0;
            if (!g_vint_latched) g_post_unmask_ran_before_vint = 1;
        }
    }
}

static void reset_obs(int c, int masked) {
    g_case = c; g_sr_masked = masked; g_vint_latched = 0;
    g_vint_assert_line = -1; g_vint_assert_before_chunk = -1;
    g_vint_delivered_line = -1; g_chunk_ran_on_224 = 0;
    g_post_unmask_ran_before_vint = 0;
}

int main(void) {
    machine_init();
    reset_obs(1, 1);
    machine_run_frame(NULL, NULL);
    CHECK(g_vint_assert_line == 224);
    CHECK(g_vint_assert_before_chunk == 1);
    CHECK(g_post_unmask_ran_before_vint == 0);
    CHECK(g_vint_delivered_line == 224);

    reset_obs(2, 0);
    machine_run_frame(NULL, NULL);
    CHECK(g_vint_assert_line == 224);
    CHECK(g_vint_assert_before_chunk == 1);
    CHECK(g_vint_delivered_line == 224);

    printf(g_fail ? "vblank_assert_point_test: FALHOU\n" : "vblank_assert_point_test: OK\n");
    return g_fail;
}

// Survivors 360: jogo no estilo Vampire Survivors para Xbox 360 (xsdk).
// Inimigos, gemas e tiros sao glifos coloridos (xsdk_text_draw); os herois, vampiros, morcegos, esqueletos, fantasmas, lobisomens, zumbis, golens de lama e mumias sao sprites de textura (game:/sprites.raw).
// Coop local de 1 a 4 jogadores (um por controle). Musica de fundo tocada de game:/music.raw.
// Controles: analogico esquerdo ou direcional move, A confirma/entra, START pausa, BACK abre/fecha o mapa.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "xsdk/audio.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/splash.h"
#include "xsdk/text.h"
#include "xsdk/texture.h"
#include "xsdk/thread.h"

#include "sprite_shaders.h"
#include "rede.h"

enum {
    SPLASH_MS = 1500,
    BUFFERS = 2,
    SWAP_INTERVAL = 1,
    BEGIN_TIMEOUT_MS = 5000,
};

// Bits dos botoes (os mesmos do XInput).
#define BTN_UP 0x0001u
#define BTN_DOWN 0x0002u
#define BTN_LEFT 0x0004u
#define BTN_RIGHT 0x0008u
#define BTN_START 0x0010u
#define BTN_BACK 0x0020u
#define BTN_CONFIRM 0x1000u
#define BTN_B 0x2000u
#define BTN_Y 0x8000u

#define MAX_PLAYERS 4
#define MUSIC_PATH "game:/music.raw"
#define MUSIC_VOLUME 0.45f
#define SPRITES_PATH "game:/sprites.raw"
#define TITLE_PATH "game:/title.raw"
#define MAP_PATH "game:/mapa.raw"
#define SAVE_PATH "game:/save.dat"
#define AUTOSAVE_FRAMES (60 * 20) // salva sozinho a cada 20 s de jogo
#define MAP_W 3344
#define MAP_H 1882
#define MAP_WORLD_W 5000.0f
#define MAP_WORLD_H 2816.0f
#define NUM_HEROES 12

#define MAX_ENEMIES 320
#define MAX_GEMS 220
#define MAX_SHOTS 96
#define MAX_FLASH 16
#define NUM_WEAPONS 8
#define NUM_PASSIVES 11
#define MAX_WEAPON_LEVEL 8
#define MAX_PASSIVE_LEVEL 5
#define BOSS_TIME (30 * 60 * 60)

#define G_FULL "\xE2\x96\x88"
#define G_SHADE "\xE2\x96\x91"

typedef enum { ST_MENU, ST_ONLINE, ST_TITLE, ST_PLAY, ST_LEVELUP, ST_PAUSE, ST_OVER, ST_WIN } State;

typedef struct {
    float x, y;
    int hp, maxhp;
    uint8_t type, flash, orb_cd, alive, variant;
} Enemy;

typedef struct {
    float x, y, vx, vy;
    int dmg, life, pierce;
    int16_t hit[4];
    uint8_t nhit, kind, alive;
} Shot;

typedef struct {
    float x, y;
    int val;
    uint8_t kind, magnet, alive;
} Gem;

typedef struct {
    float x, y;
    int timer;
} Flash;

typedef struct {
    const char *glyph;
    int scale;
    uint32_t color;
    int hp;
    float speed;
    int dmg;
    int xp;
    float radius;
} EnemyDef;

static const EnemyDef ENEMY_DEFS[] = {
    { "\xE2\x97\x8F", 2, 0xFFD8C9A0, 6, 0.85f, 6, 1, 12.0f },      // 0 Zumbi
    { "\xE2\x96\xB2", 2, 0xFFD94FD9, 3, 1.80f, 4, 1, 10.0f },      // 1 Morcego
    { "\xE2\x96\xA0", 2, 0xFFEDEDED, 16, 1.10f, 8, 2, 12.0f },     // 2 Esqueleto
    { "\xE2\x97\x86", 3, 0xFF6FE3FF, 32, 1.30f, 10, 3, 15.0f },    // 3 Fantasma
    { "\xE2\x97\x8F", 5, 0xFFFF9B2E, 260, 0.80f, 20, 20, 28.0f },  // 4 Brutamontes
    { "\xE2\x97\x8F", 9, 0xFFFF2A2A, 5000, 1.00f, 30, 100, 52.0f }, // 5 A Morte (chefe)
};

static const char *const WEAPON_NAME[NUM_WEAPONS] = { "Varinha Mágica", "Facas", "Livro Sagrado", "Alho", "Relâmpago", "Fogo", "Pentagrama", "Chicote" };
static const char *const WEAPON_SHORT[NUM_WEAPONS] = { "Varinha", "Faca", "Livro", "Alho", "Raio", "Fogo", "Penta", "Chicote" };
static const char *const WEAPON_DESC[NUM_WEAPONS] = {
    "Dispara no inimigo mais próximo",
    "Arremessa na direção em que você anda",
    "Livros giram ao seu redor",
    "Aura que fere e afasta os inimigos",
    "Raios caem em inimigos aleatórios",
    "Lança bolas de fogo nos inimigos próximos",
    "Explode e atinge os inimigos visíveis",
    "Ataca horizontalmente na direção do personagem",
};
static const char *const PASSIVE_NAME[NUM_PASSIVES] = {
    "Espinafre", "Asas", "Ímã", "Coração Vazio", "Tomo Rápido",
    "Coração Vital", "Candelabrador", "Braçadeira", "Feitiço", "Duplicador", "Coroa"
};
static const char *const PASSIVE_SHORT[NUM_PASSIVES] = {
    "Dano", "Veloc", "Ímã", "Vida", "Recarga", "Vital", "Área",
    "Braço", "Feitiço", "Duplic.", "Coroa"
};
static const char *const PASSIVE_DESC[NUM_PASSIVES] = {
    "+10% de dano",
    "+8% de velocidade",
    "Atrai gemas de mais longe",
    "+15 de vida máxima",
    "-7% de recarga das armas",
    "Regenera vida continuamente",
    "+10% de área dos ataques",
    "+10% de velocidade dos projéteis",
    "+10% de duração dos efeitos",
    "+1 projétil adicional a cada 2 níveis",
    "+10% de experiência recebida",
};

static const int16_t COS_TABLE[128] = {
    1000, 999, 995, 989, 981, 970, 957, 942, 924, 904, 882, 858, 831, 803, 773, 741,
    707, 672, 634, 596, 556, 514, 471, 428, 383, 337, 290, 243, 195, 147, 98, 49,
    0, -49, -98, -147, -195, -243, -290, -337, -383, -428, -471, -514, -556, -596, -634, -672,
    -707, -741, -773, -803, -831, -858, -882, -904, -924, -942, -957, -970, -981, -989, -995, -999,
    -1000, -999, -995, -989, -981, -970, -957, -942, -924, -904, -882, -858, -831, -803, -773, -741,
    -707, -672, -634, -596, -556, -514, -471, -428, -383, -337, -290, -243, -195, -147, -98, -49,
    0, 49, 98, 147, 195, 243, 290, 337, 383, 428, 471, 514, 556, 596, 634, 672,
    707, 741, 773, 803, 831, 858, 882, 904, 924, 942, 957, 970, 981, 989, 995, 999,
};

static uint32_t W = 1280;
static uint32_t H = 720;
static State state = ST_MENU;
static bool want_quit;
static int menu_sel;
static int menu_msg;
static int pause_sel;
static bool pause_settings;
static int online_sel;
static int online_msg;
static int online_page;
static uint32_t online_code;
static int online_digits[6] = {1, 0, 0, 0, 0, 0};
static int online_digit_pos;
static int online_err;

// Partida online: os dois consoles rodam o mesmo jogo (mesma semente) e trocam so as entradas dos controles.
// Quem criou a sala e o J1; quem entrou e o J2. A simulacao so avanca quando as entradas dos dois chegaram.
enum { NET_DELAY = 10 };
static bool net_on;
static int net_slot;
static uint32_t net_frame;
static uint32_t net_prev[2];
static int net_stall;
static int lobby_hero;
static int peer_hero = -1;
static bool lobby_ready;
static bool peer_ready;
static bool lobby_bad;
static uint32_t peer_res;

static Enemy enemies[MAX_ENEMIES];
static Shot shots[MAX_SHOTS];
static Gem gems[MAX_GEMS];
static Flash flashes[MAX_FLASH];

typedef struct {
    float x, y, fx, fy;
    int hp, maxhp, level, xp, iframes;
    float regen;
    int wl[NUM_WEAPONS];
    int pl[NUM_PASSIVES];
    uint8_t evolved[NUM_WEAPONS];
    int coins;
    int cd[NUM_WEAPONS];
    float orbit;
    int pending;
    uint8_t active;
    uint8_t hero, face_left;
    int anim;
} Player;

typedef struct {
    bool connected;
    uint32_t raw;     // botoes do controle
    uint32_t buttons; // botoes + analogico como direcional (para menus)
    uint32_t pressed;
    int lx, ly;
} Pad;

static Player Pl[MAX_PLAYERS];
static bool joined[MAX_PLAYERS] = { true, false, false, false };
static bool pad_on[MAX_PLAYERS];
static int kills;
static float cam_x, cam_y;
static XsdkTexture map_tex;
static bool map_ready;
static bool map_open;
static int lu_player;
static int hero_pick[MAX_PLAYERS] = { 0, 1, 2, 3 };

static const char *const HERO_NAME[NUM_HEROES] = { "Vampiro", "Arqueiro", "Mago", "Cavaleiro", "Caçadora", "Ceifador",
                                                   "Esqueleto", "Médico da Peste", "Bárbaro", "Necromante", "Bruxa", "Anjo" };

static const uint32_t PLAYER_COLOR[MAX_PLAYERS] = { 0xFFE8283C, 0xFF4FC3FF, 0xFFFFA030, 0xFFFF6BD6 };
static const char *const PLAYER_TAG[MAX_PLAYERS] = { "J1", "J2", "J3", "J4" };

static int frames;
static int spawn_timer;
static bool boss_spawned;
static float spawn_radius = 780.0f;

static int opt_kind[3];
static int opt_idx[3];
static int opt_n;
static int opt_sel;

static uint32_t rng_state = 2463534242u;

// Salvamento automatico (ver a secao "salvamento automatico" mais abaixo).
static bool save_valid;     // existe um save valido em SAVE_PATH
static bool save_fail;      // a ultima tentativa de gravar falhou
static int save_toast;      // frames restantes do aviso "Jogo salvo"
static int autosave_timer;  // frames ate o proximo autosave

static uint32_t rnd32(void)
{
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x;
    return x;
}

static int rnd(int n)
{
    return (int)((rnd32() >> 8) % (uint32_t)n);
}

static float fsqrt(float v)
{
    union {
        float f;
        uint32_t i;
    } u;
    if (v <= 0.0f)
        return 0.0f;
    u.f = v;
    u.i = 0x1FBD1DF5u + (u.i >> 1);
    float x = u.f;
    x = 0.5f * (x + v / x);
    x = 0.5f * (x + v / x);
    return x;
}

#include "colisao.h"
static int8_t en_side[1024];
static uint8_t en_free[1024];

static float cos_t(int a)
{
    return (float)COS_TABLE[a & 127] / 1000.0f;
}

static float sin_t(int a)
{
    return (float)COS_TABLE[(a + 96) & 127] / 1000.0f;
}

static void normalize(float *x, float *y)
{
    const float len = fsqrt(*x * *x + *y * *y);
    if (len < 0.0001f) {
        *x = 0.0f;
        *y = 0.0f;
        return;
    }
    *x /= len;
    *y /= len;
}

// ---------------------------------------------------------------- desenho

static void tx(int x, int y, int scale, uint32_t col, const char *s)
{
    xsdk_text_draw(x, y, scale, col, s);
}

static int text_cells(const char *s)
{
    int n = 0;
    for (; *s; s++)
        if (((unsigned char)*s & 0xC0) != 0x80)
            n++;
    return n;
}

static void tx_center(int y, int scale, uint32_t col, const char *s)
{
    const int w = text_cells(s) * 10 * scale;
    tx((int)W / 2 - w / 2, y, scale, col, s);
}

static void tx_right(int y, int scale, uint32_t col, const char *s)
{
    const int w = text_cells(s) * 10 * scale;
    tx((int)W - w - 10, y, scale, col, s);
}

// Texto centrado na coluna x.
static void tx_center_at(int x, int y, int scale, uint32_t col, const char *s)
{
    tx(x - text_cells(s) * 10 * scale / 2, y, scale, col, s);
}

// Um glifo centrado no ponto (sx, sy) da tela.
static void glyph_at(float sx, float sy, int scale, uint32_t col, const char *g)
{
    const int x = (int)sx - 5 * scale;
    const int y = (int)sy - 10 * scale;
    if (x < 0 || y < 0 || x > (int)W || y > (int)H)
        return;
    tx(x, y, scale, col, g);
}

static void draw_bar(int x, int y, int scale, int cells, int filled, uint32_t fg, uint32_t bg)
{
    char buf[400];
    if (cells > 130)
        cells = 130;
    if (filled > cells)
        filled = cells;
    if (filled < 0)
        filled = 0;
    int n = 0;
    for (int i = 0; i < cells; i++) {
        memcpy(buf + n, G_FULL, 3);
        n += 3;
    }
    buf[n] = 0;
    tx(x, y, scale, bg, buf);
    if (filled > 0) {
        n = filled * 3;
        buf[n] = 0;
        tx(x, y, scale, fg, buf);
    }
}

static void draw_dim(uint32_t alpha_argb)
{
    char buf[64];
    int cols = (int)W / 80 + 1;
    if (cols > 20)
        cols = 20;
    int n = 0;
    for (int i = 0; i < cols; i++) {
        memcpy(buf + n, G_FULL, 3);
        n += 3;
    }
    buf[n] = 0;
    for (int y = 0; y < (int)H; y += 160)
        tx(0, y, 8, alpha_argb, buf);
}

// ---------------------------------------------------------------- sprites
// Atlas de 1024x2224 (game:/sprites.raw, pixels 0xAARRGGBB gravados em big-endian, ou seja, bytes A,R,G,B (como o Xbox 360 le)): 12 herois x 6 quadros de 80x80 (12 por linha, de y=0)
// e, a partir de y=512, 12 retratos de 128x128 (8 por linha). Sem o arquivo, os herois voltam a ser glifos.

enum {
    SPR_AW = 1024,
    SPR_AH = 2224,
    SPR_BIBLE_Y = 1936,
    SPR_BIBLE = 96,
    SPR_BIBLE_PER_ROW = 10,
    SPR_BIBLE_FRAMES = 24,
    SPR_HUD_Y = 1808,
    HUD_W = 526,
    HUD_H = 135,
    SPR_ITEM = 64,
    SPR_ITEM_Y = 1744,
    SPR_ICON = 80,
    SPR_ICON_Y = 1584,
    SPR_CELL = 80,
    SPR_FRAMES = 6,
    SPR_PORT = 128,
    SPR_PORT_Y = 512,
    SPR_BLOCK = 64,
    SPR_RING_BLOCKS = 16,
    SPR_FLOATS = 16,
    SPR_BYTES = SPR_FLOATS * 4,
    SPR_RING_BYTES = SPR_BLOCK * SPR_RING_BLOCKS * SPR_BYTES,
    SPR_WAIT_MS = 1000,
};

static const uint32_t spr_quad_indices[6] = { 0, 1, 2, 2, 1, 3 };
static const XsdkVertexElement spr_layout[] = {
    { .usage = XSDK_USAGE_POSITION, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 0 },
    { .usage = XSDK_USAGE_TEXCOORD, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 8 },
};

static struct {
    bool ready;
    XsdkTexture tex;
    XsdkSamplerState sampler;
    XsdkShader vs, ps;
    volatile uint32_t *ring;
    uint32_t ring_address;
    XsdkRepeatedIndices indices;
    XsdkBlendState blend;
    XsdkDepthStencilState depth;
    XsdkRasterState raster;
    uint32_t block, used;
    uint32_t fences[SPR_RING_BLOCKS];
} spr;

static uint32_t f2u(float f)
{
    union {
        float f;
        uint32_t u;
    } c = { f };
    return c.u;
}

static bool sprites_open(void)
{
    FILE *f = fopen(SPRITES_PATH, "rb");
    if (!f) {
        xsdk_log_write("survivors: sem " SPRITES_PATH ", herois em glifos");
        return false;
    }
    uint32_t *data = (uint32_t *)malloc((size_t)SPR_AW * SPR_AH * 4u);
    if (!data) {
        fclose(f);
        xsdk_log_write("survivors: sem memoria para os sprites");
        return false;
    }
    const size_t want = (size_t)SPR_AW * SPR_AH;
    const size_t got = fread(data, 4u, want, f);
    fclose(f);
    for (int yy = 750; yy < 760; yy++)
        for (int xx = 1010; xx < 1020; xx++)
            data[(size_t)yy * SPR_AW + (size_t)xx] = 0xFFFFFFFFu;
    if (got != want) {
        xsdk_log_write("survivors: sprites.raw incompleto (%u de %u)", (unsigned)got, (unsigned)want);
        free(data);
        return false;
    }

    NTSTATUS st = xsdk_texture_create(&spr.tex, XSDK_FORMAT_A8R8G8B8, SPR_AW, SPR_AH, 1, true);
    if (!NT_SUCCESS(st)) {
        xsdk_log_write("survivors: textura dos sprites falhou: 0x%08X", (unsigned)st);
        free(data);
        return false;
    }
    xsdk_texture_upload(&spr.tex, 0, data, SPR_AW * 4u);
    free(data);
    xsdk_gpu_invalidate(spr.tex.address, spr.tex.size_bytes);
    const XsdkSampler smp = { .mag_filter = XSDK_FILTER_LINEAR,
                              .min_filter = XSDK_FILTER_LINEAR,
                              .mip_filter = XSDK_FILTER_POINT,
                              .address_u = XSDK_ADDRESS_CLAMP,
                              .address_v = XSDK_ADDRESS_CLAMP,
                              .address_w = XSDK_ADDRESS_CLAMP };
    xsdk_texture_sampler_state(&spr.sampler, &smp);

    st = xsdk_shader_load(&spr.vs, sprite_vert.container, sprite_vert.container_bytes);
    if (NT_SUCCESS(st))
        st = xsdk_shader_load(&spr.ps, sprite_frag.container, sprite_frag.container_bytes);
    if (NT_SUCCESS(st))
        st = xsdk_shader_set_vertex_layout(&spr.vs, spr_layout, sizeof spr_layout / sizeof spr_layout[0],
                                           (const uint32_t[]){ SPR_BYTES / 4u });
    if (!NT_SUCCESS(st)) {
        xsdk_log_write("survivors: shaders dos sprites falharam: 0x%08X", (unsigned)st);
        return false;
    }

    const uint32_t index_bytes = xsdk_gpu_repeated_index_bytes(spr_quad_indices, 6, SPR_BLOCK);
    spr.ring = xsdk_gpu_alloc(SPR_RING_BYTES + index_bytes);
    if (!spr.ring) {
        xsdk_log_write("survivors: sem memoria de GPU para os sprites");
        return false;
    }
    spr.ring_address = xsdk_gpu_address(spr.ring);
    xsdk_gpu_repeat_indices(&spr.indices, spr.ring + SPR_RING_BYTES / 4u, spr_quad_indices, 6, SPR_BLOCK);
    xsdk_gpu_invalidate(spr.indices.address, index_bytes);

    const XsdkBlend blend = { .color_source = XSDK_BLEND_SRC_ALPHA,
                              .color_dest = XSDK_BLEND_ONE_MINUS_SRC_ALPHA,
                              .color_op = XSDK_BLEND_OP_ADD,
                              .alpha_source = XSDK_BLEND_ONE,
                              .alpha_dest = XSDK_BLEND_ONE_MINUS_SRC_ALPHA,
                              .alpha_op = XSDK_BLEND_OP_ADD,
                              .write_mask = XSDK_WRITE_ALL };
    xsdk_gpu_blend_state(&spr.blend, &blend);
    xsdk_gpu_depth_stencil_state(&spr.depth, &(const XsdkDepthStencil){ .depth_test = false });
    xsdk_gpu_raster_state(&spr.raster, &(const XsdkRaster){ .cull = XSDK_CULL_NONE });
    spr.ready = true;
    xsdk_log_write("survivors: sprites carregados");
    return true;
}

static bool map_open_texture(void)
{
    FILE *f = fopen(MAP_PATH, "rb");
    if (!f) { xsdk_log_write("survivors: mapa nao encontrado: " MAP_PATH); return false; }
    const size_t bytes = (size_t)MAP_W * MAP_H * 4u;
    uint32_t *pixels = (uint32_t *)malloc(bytes);
    if (!pixels) { fclose(f); return false; }
    const size_t got = fread(pixels, 1u, bytes, f);
    fclose(f);
    if (got != bytes) { free(pixels); xsdk_log_write("survivors: mapa.raw incompleto"); return false; }
    NTSTATUS st = xsdk_texture_create(&map_tex, XSDK_FORMAT_A8R8G8B8, MAP_W, MAP_H, 1, true);
    if (!NT_SUCCESS(st)) { free(pixels); xsdk_log_write("survivors: textura do mapa falhou: 0x%08X", (unsigned)st); return false; }
    xsdk_texture_upload(&map_tex, 0, pixels, MAP_W * 4u);
    free(pixels);
    xsdk_gpu_invalidate(map_tex.address, map_tex.size_bytes);
    map_ready = true;
    xsdk_log_write("survivors: mapa Mad Forest carregado");
    return true;
}

static void map_close_texture(void)
{
    if (map_ready) xsdk_texture_free(&map_tex);
    map_ready = false;
    map_open = false;
}

static void sprites_close(void)
{
    if (!spr.ring && !spr.tex.texels)
        return;
    (void)xsdk_gpu_wait(xsdk_gpu_fence(), SPR_WAIT_MS);
    spr.ready = false;
    if (spr.ring)
        xsdk_gpu_free(spr.ring);
    spr.ring = NULL;
    xsdk_shader_free(&spr.ps);
    xsdk_shader_free(&spr.vs);
    if (spr.tex.texels)
        xsdk_texture_free(&spr.tex);
}

// Desenha o retangulo (sx, sy, sw, sh) do atlas em (dx, dy) com tamanho dw x dh; flip espelha; argb multiplica a cor.
static void spr_draw_in(const XsdkTexture *tex, int aw, int ah, int sx, int sy, int sw, int sh, float dx, float dy,
                        float dw, float dh, bool flip, uint32_t argb)
{
    if (!spr.ready)
        return;
    if (spr.used == SPR_BLOCK) {
        spr.fences[spr.block] = xsdk_gpu_fence();
        spr.block = (spr.block + 1u) % SPR_RING_BLOCKS;
        spr.used = 0;
        (void)xsdk_gpu_wait(spr.fences[spr.block], SPR_WAIT_MS);
    }
    const float u0 = (float)sx / (float)aw;
    const float u1 = (float)(sx + sw) / (float)aw;
    const float v0 = (float)sy / (float)ah;
    const float v1 = (float)(sy + sh) / (float)ah;
    const float ul = flip ? u1 : u0;
    const float ur = flip ? u0 : u1;
    const float l = dx - 0.5f, t = dy - 0.5f, r = l + dw, b = t + dh;
    const uint32_t off = (spr.block * SPR_BLOCK + spr.used) * SPR_FLOATS;
    volatile uint32_t *q = spr.ring + off;
    q[0] = f2u(l);  q[1] = f2u(t);  q[2] = f2u(ul); q[3] = f2u(v0);
    q[4] = f2u(r);  q[5] = f2u(t);  q[6] = f2u(ur); q[7] = f2u(v0);
    q[8] = f2u(l);  q[9] = f2u(b);  q[10] = f2u(ul); q[11] = f2u(v1);
    q[12] = f2u(r); q[13] = f2u(b); q[14] = f2u(ur); q[15] = f2u(v1);
    const uint32_t address = spr.ring_address + off * 4u;
    spr.used++;

    const float to_clip[4] = { 2.0f / (float)W, -2.0f / (float)H, -1.0f, 1.0f };
    const float color[4] = { (float)((argb >> 16) & 0xFF) / 255.0f, (float)((argb >> 8) & 0xFF) / 255.0f,
                             (float)(argb & 0xFF) / 255.0f, (float)((argb >> 24) & 0xFF) / 255.0f };
    xsdk_gpu_set_shaders(&spr.vs, &spr.ps);
    xsdk_built_shader_set_literals(&sprite_vert);
    xsdk_built_shader_set_literals(&sprite_frag);
    xsdk_gpu_set_vertex_constants(SPRITE_VERT_PUSH, to_clip, SPRITE_VERT_PUSH_REGISTERS);
    xsdk_gpu_set_pixel_constants(SPRITE_FRAG_PUSH, color, SPRITE_FRAG_PUSH_REGISTERS);
    xsdk_gpu_set_texture(SPRITE_FRAG_SAMPLER_0_0, tex, &spr.sampler);
    xsdk_gpu_set_blend(&spr.blend);
    xsdk_gpu_set_depth_stencil(&spr.depth);
    xsdk_gpu_set_raster(&spr.raster);
    xsdk_gpu_invalidate(address, SPR_BYTES);
    xsdk_gpu_set_vertices(0, address, SPR_BYTES);
    xsdk_gpu_draw_indexed(XSDK_PRIMITIVE_TRIANGLE_LIST, spr.indices.address, 6, false);
}

static void spr_draw(int sx, int sy, int sw, int sh, float dx, float dy, float dw, float dh, bool flip, uint32_t argb)
{
    spr_draw_in(&spr.tex, SPR_AW, SPR_AH, sx, sy, sw, sh, dx, dy, dw, dh, flip, argb);
}

// Retangulo liso: um bloco branco 8x8 reservado no canto do atlas.
static void spr_rect(float x, float y, float w, float h, uint32_t argb)
{
    spr_draw(1012, 752, 1, 1, x, y, w, h, false, argb);
}

// Icones 80x80 (atlas, y=1584, 12 por linha): 0-7 armas, 8-18 passivos, 19 frango.
// Itens do chao (atlas y=1744, 64x64): 0 gema verde, 1 azul, 2 vermelha, 3 frango, 4 moeda.
static void spr_item(int idx, float cx, float cy, float size)
{
    spr_draw(idx * SPR_ITEM, SPR_ITEM_Y, SPR_ITEM, SPR_ITEM, cx - size / 2.0f, cy - size / 2.0f, size, size, false, 0xFFFFFFFFu);
}

// Livro Sagrado (atlas y=1936, 24 quadros de 96x96, 10 por linha): fechado -> gira -> abre.
static void spr_bible(int frame, float cx, float cy, float size)
{
    const int col = frame % SPR_BIBLE_PER_ROW;
    const int row = frame / SPR_BIBLE_PER_ROW;
    spr_draw(col * SPR_BIBLE, SPR_BIBLE_Y + row * SPR_BIBLE, SPR_BIBLE, SPR_BIBLE,
             cx - size / 2.0f, cy - size / 2.0f, size, size, false, 0xFFFFFFFFu);
}

static void spr_icon(int idx, float x, float y, float size, uint32_t argb)
{
    if (!spr.ready)
        return;
    spr_draw((idx % 12) * SPR_ICON, SPR_ICON_Y + (idx / 12) * SPR_ICON, SPR_ICON, SPR_ICON, x, y, size, size, false, argb);
}

enum { TITLE_W = 1280, TITLE_H = 736 };
static struct {
    bool ready;
    XsdkTexture tex;
} ttl;

static void title_open(void)
{
    if (!spr.ready)
        return;
    FILE *f = fopen(TITLE_PATH, "rb");
    if (!f) {
        xsdk_log_write("survivors: sem " TITLE_PATH ", sem tela de menu");
        return;
    }
    const size_t want = (size_t)TITLE_W * TITLE_H;
    uint32_t *data = (uint32_t *)malloc(want * 4u);
    if (!data) {
        fclose(f);
        return;
    }
    const size_t got = fread(data, 4u, want, f);
    fclose(f);
    if (got != want || !NT_SUCCESS(xsdk_texture_create(&ttl.tex, XSDK_FORMAT_A8R8G8B8, TITLE_W, TITLE_H, 1, true))) {
        xsdk_log_write("survivors: title.raw invalido ou sem memoria");
        free(data);
        return;
    }
    xsdk_texture_upload(&ttl.tex, 0, data, TITLE_W * 4u);
    free(data);
    xsdk_gpu_invalidate(ttl.tex.address, ttl.tex.size_bytes);
    ttl.ready = true;
    xsdk_log_write("survivors: tela de menu carregada");
}

static void title_close(void)
{
    if (ttl.tex.texels)
        xsdk_texture_free(&ttl.tex);
    ttl.ready = false;
}

// O heroi em pe no ponto (sx, sy); quadro 0 parado, 0 a 5 andando.
static void spr_hero(float sx, float sy, int hero, int frame, bool flip, uint32_t argb)
{
    const int k = hero * SPR_FRAMES + frame;
    const int cx = (k % 12) * SPR_CELL;
    const int cy = (k / 12) * SPR_CELL;
    const float size = 78.0f;
    spr_draw(cx, cy, SPR_CELL, SPR_CELL, sx - size / 2.0f, sy - 40.0f, size, size, flip, argb);
}

// Morcego gigante: 8 quadros de 80x80 no atlas, a partir de (0, 640).
static void spr_bat(float sx, float sy, int frame, uint32_t argb)
{
    const int k = frame % 8;
    const float size = 76.0f;
    spr_draw(k * 80, 640, 80, 80, sx - size / 2.0f, sy - size / 2.0f, size, size, false, argb);
}

// Esqueleto: 8 quadros de 80x80 no atlas, a partir de y=768 (desenhado virado para a direita).
static void spr_skeleton(float sx, float sy, int frame, bool flip, uint32_t argb)
{
    const int k = frame % 8;
    const float size = 64.0f;
    spr_draw(k * 80, 768, 80, 80, sx - size / 2.0f, sy - size * 0.65f, size, size, flip, argb);
}

// Fantasma: 8 quadros de 80x80 no atlas, a partir de y=848 (desenhado virado para a direita).
static void spr_ghost(float sx, float sy, int frame, bool flip, uint32_t argb)
{
    const int k = frame % 8;
    const float size = 72.0f;
    spr_draw(k * 80, 848, 80, 80, sx - size / 2.0f, sy - size / 2.0f, size, size, flip, argb);
}

// Vampiro (inimigo comum, no lugar do Zumbi): 8 quadros de 80x80 no atlas, a partir de y=928 (virado para a direita).
static void spr_vampire(float sx, float sy, int frame, bool flip, uint32_t argb)
{
    const int k = frame % 8;
    const float size = 64.0f;
    spr_draw(k * 80, 928, 80, 80, sx - size / 2.0f, sy - size * 0.65f, size, size, flip, argb);
}

// Lobisomem (Brutamontes): 8 quadros de 80x80 no atlas, a partir de y=1008 (virado para a direita).
static void spr_werewolf(float sx, float sy, int frame, bool flip, uint32_t argb)
{
    const int k = frame % 8;
    const float size = 104.0f;
    spr_draw(k * 80, 1008, 80, 80, sx - size / 2.0f, sy - size * 0.65f, size, size, flip, argb);
}

// Zumbi: 8 quadros de 80x80 no atlas, a partir de y=1088 (virado para a direita).
static void spr_zombie(float sx, float sy, int frame, bool flip, uint32_t argb)
{
    const int k = frame % 8;
    const float size = 64.0f;
    spr_draw(k * 80, 1088, 80, 80, sx - size / 2.0f, sy - size * 0.65f, size, size, flip, argb);
}

// Golem de lama (Brutamontes, alterna com o lobisomem): 8 quadros de 80x80 no atlas, a partir de y=1168 (virado para a direita).
static void spr_mud(float sx, float sy, int frame, bool flip, uint32_t argb)
{
    const int k = frame % 8;
    const float size = 104.0f;
    spr_draw(k * 80, 1168, 80, 80, sx - size / 2.0f, sy - size * 0.65f, size, size, flip, argb);
}

// Mumia (inimigo do tipo Esqueleto, alterna com ele): 8 quadros de 80x80 no atlas, a partir de y=1248 (virado para a direita).
static void spr_mummy(float sx, float sy, int frame, bool flip, uint32_t argb)
{
    const int k = frame % 8;
    const float size = 68.0f;
    spr_draw(k * 80, 1248, 80, 80, sx - size / 2.0f, sy - size * 0.65f, size, size, flip, argb);
}

// Mantichana: 8 quadros de 80x80 no atlas, a partir de y=1344.
static void spr_mantichana(float sx, float sy, int frame, bool flip, uint32_t argb)
{
    const int k = frame % 8;
    const float size = 112.0f;
    spr_draw(k * 80, 1344, 80, 80, sx - size / 2.0f, sy - size * 0.65f, size, size, flip, argb);
}

// Venus (planta carnivora gigante): 8 quadros de 80x80 no atlas, a partir de y=1424.
static void spr_venus(float sx, float sy, int frame, bool flip, uint32_t argb)
{
    const int k = frame % 8;
    const float size = 112.0f;
    spr_draw(k * 80, 1424, 80, 80, sx - size / 2.0f, sy - size * 0.65f, size, size, flip, argb);
}

// Ceifador (Morte Vermelha): 8 quadros de 80x80 no atlas, a partir de y=1504.
static void spr_reaper(float sx, float sy, int frame, bool flip, uint32_t argb)
{
    const int k = frame % 8;
    const float size = 112.0f;
    spr_draw(k * 80, 1504, 80, 80, sx - size / 2.0f, sy - size * 0.65f, size, size, flip, argb);
}

static void spr_portrait(float x, float y, int hero, float size, uint32_t argb)
{
    spr_draw((hero % 8) * SPR_PORT, SPR_PORT_Y + (hero / 8) * SPR_PORT, SPR_PORT, SPR_PORT, x, y, size, size, false,
             argb);
}

// ---------------------------------------------------------------- musica
// A musica fica em game:/music.raw: PCM 16 bits, estereo, 48 kHz, big-endian (o workflow converte o mp3).
// Uma thread carrega o arquivo para a memoria e outra (o "feeder") entrega os quadros para o driver de audio.

static int16_t *music_data;
static uint32_t music_total;  // pares de amostras no arquivo (publicado quando music_data esta pronto)
static uint32_t music_loaded; // pares ja lidos
static bool music_quit;

static uint32_t music_load(void *context)
{
    (void)context;
    FILE *f = fopen(MUSIC_PATH, "rb");
    if (!f) {
        xsdk_log_write("survivors: sem " MUSIC_PATH ", jogo sem musica");
        return 0;
    }
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    const uint32_t pairs = size > 4 ? (uint32_t)size / 4u : 0u;
    int16_t *buf = pairs ? (int16_t *)malloc((size_t)pairs * 4u) : NULL;
    if (!buf) {
        xsdk_log_write("survivors: sem memoria para a musica (%ld bytes)", size);
        fclose(f);
        return 0;
    }
    music_data = buf;
    __atomic_store_n(&music_total, pairs, __ATOMIC_RELEASE);
    uint32_t done = 0;
    while (done < pairs && !__atomic_load_n(&music_quit, __ATOMIC_RELAXED)) {
        uint32_t n = pairs - done;
        if (n > 16384u)
            n = 16384u;
        const size_t got = fread(buf + (size_t)done * 2u, 4u, n, f);
        if (got == 0)
            break;
        done += (uint32_t)got;
        __atomic_store_n(&music_loaded, done, __ATOMIC_RELEASE);
    }
    fclose(f);
    xsdk_log_write("survivors: musica carregada (%u de %u amostras)", (unsigned)done, (unsigned)pairs);
    return 0;
}

static void music_fill(float *frame, uint32_t *pos)
{
    volatile float *const out = frame;
    const uint32_t total = __atomic_load_n(&music_total, __ATOMIC_ACQUIRE);
    const uint32_t loaded = __atomic_load_n(&music_loaded, __ATOMIC_ACQUIRE);
    const float scale = MUSIC_VOLUME / 32768.0f;
    for (uint32_t s = 0; s < XSDK_AUDIO_FRAME_SAMPLES; s++) {
        float l = 0.0f;
        float r = 0.0f;
        if (total != 0) {
            if (*pos >= total)
                *pos = 0;
            if (*pos < loaded) {
                l = (float)music_data[*pos * 2u] * scale;
                r = (float)music_data[*pos * 2u + 1u] * scale;
                (*pos)++;
            }
        }
        for (uint32_t c = 0; c < XSDK_AUDIO_CHANNELS; c++) {
            float v = 0.0f;
            if (c == XSDK_AUDIO_FRONT_LEFT)
                v = l;
            else if (c == XSDK_AUDIO_FRONT_RIGHT)
                v = r;
            out[c * XSDK_AUDIO_FRAME_SAMPLES + s] = v;
        }
    }
}

static uint32_t music_feed(void *context)
{
    (void)context;
    uint32_t pos = 0;
    for (;;) {
        float *frame;
        const NTSTATUS status = xsdk_audio_next_frame(100, &frame);
        if (status == STATUS_IO_TIMEOUT)
            continue;
        if (status != STATUS_SUCCESS)
            return 0;
        music_fill(frame, &pos);
        xsdk_audio_queue_frame();
    }
}

static void music_start(HANDLE *feeder, HANDLE *loader)
{
    *feeder = 0;
    *loader = 0;
    NTSTATUS status = xsdk_audio_open(0);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("survivors: xsdk_audio_open failed: 0x%08X", (unsigned)status);
        return;
    }
    status = xsdk_thread_create(feeder, 64 * 1024, music_feed, NULL);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("survivors: feeder failed: 0x%08X", (unsigned)status);
        *feeder = 0;
        (void)xsdk_audio_close();
        return;
    }
    status = xsdk_thread_create(loader, 64 * 1024, music_load, NULL);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("survivors: loader failed: 0x%08X", (unsigned)status);
        *loader = 0;
    }
}

static void music_stop(HANDLE feeder, HANDLE loader)
{
    static const int64_t JOIN_TIMEOUT = -50000000; // 5 s, em unidades de 100 ns
    __atomic_store_n(&music_quit, true, __ATOMIC_RELAXED);
    if (feeder) {
        (void)xsdk_audio_close();
        (void)NtWaitForSingleObjectEx(feeder, USER_MODE, 0, &JOIN_TIMEOUT);
        (void)NtClose(feeder);
    }
    if (loader) {
        (void)NtWaitForSingleObjectEx(loader, USER_MODE, 0, &JOIN_TIMEOUT);
        (void)NtClose(loader);
    }
}

// ---------------------------------------------------------------- jogo

static bool is_alive(const Player *p)
{
    return p->active && p->hp > 0;
}

static int count_active(void)
{
    int n = 0;
    for (int i = 0; i < MAX_PLAYERS; i++)
        n += Pl[i].active;
    return n;
}

static int count_alive(void)
{
    int n = 0;
    for (int i = 0; i < MAX_PLAYERS; i++)
        n += is_alive(&Pl[i]);
    return n;
}

static void update_camera(void)
{
    float sx = 0.0f;
    float sy = 0.0f;
    int n = 0;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (!is_alive(&Pl[i]))
            continue;
        sx += Pl[i].x;
        sy += Pl[i].y;
        n++;
    }
    if (n > 0) {
        cam_x = col_cam_x(sx / (float)n, (float)W / 2.0f);
        cam_y = col_cam_y(sy / (float)n, (float)H / 2.0f);
    }
}

// O jogador vivo mais perto de (x, y), ou -1.
static int nearest_player(float x, float y)
{
    int best = -1;
    float best_d = 0.0f;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (!is_alive(&Pl[i]))
            continue;
        const float dx = Pl[i].x - x;
        const float dy = Pl[i].y - y;
        const float d = dx * dx + dy * dy;
        if (best < 0 || d < best_d) {
            best = i;
            best_d = d;
        }
    }
    return best;
}

static int dmg_of(const Player *p, int base)
{
    int evolved_count = 0;
    for (int i = 0; i < NUM_WEAPONS; i++)
        evolved_count += p->evolved[i] ? 1 : 0;
    return base * (100 + 10 * p->pl[0] + 80 * evolved_count) / 100;
}

static int cd_of(const Player *p, int base)
{
    int evolved_count = 0;
    for (int i = 0; i < NUM_WEAPONS; i++)
        evolved_count += p->evolved[i] ? 1 : 0;
    int pct = 7 * p->pl[4] + 10 * evolved_count;
    if (pct > 65) pct = 65;
    return base * (100 - pct) / 100;
}

static float area_of(const Player *p, float base)
{
    return base * (100.0f + 10.0f * (float)p->pl[6]) / 100.0f;
}

static int xp_needed(int level)
{
    return 6 + level * 4 + level * level / 3;
}

static void new_player(Player *p, float x, float y)
{
    memset(p, 0, sizeof *p);
    p->active = 1;
    p->x = x;
    p->y = y;
    p->fx = 1.0f;
    p->maxhp = 100;
    p->hp = 100;
    p->level = 1;
    p->wl[0] = 1;
}

static void reset_game(void)
{
    map_open = false;
    memset(enemies, 0, sizeof enemies);
    memset(shots, 0, sizeof shots);
    memset(gems, 0, sizeof gems);
    memset(flashes, 0, sizeof flashes);
    memset(en_side, 0, sizeof en_side);
    memset(en_free, 0, sizeof en_free);
    memset(Pl, 0, sizeof Pl);
    bool any = false;
    for (int i = 0; i < MAX_PLAYERS; i++)
        any = any || joined[i];
    if (!any)
        joined[0] = true;
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (joined[i])
        {
            new_player(&Pl[i], ((float)i - 1.5f) * 40.0f, 0.0f);
            Pl[i].hero = (uint8_t)hero_pick[i];
        }
    kills = 0;
    frames = 0;
    spawn_timer = 30;
    boss_spawned = false;
    spawn_radius = fsqrt((float)W * (float)W / 4.0f + (float)H * (float)H / 4.0f) + 60.0f;
    autosave_timer = AUTOSAVE_FRAMES;
    update_camera();
}

static void add_shot(int kind, float x, float y, float vx, float vy, int dmg, int life, int pierce)
{
    for (int i = 0; i < MAX_SHOTS; i++) {
        if (shots[i].alive)
            continue;
        Shot *s = &shots[i];
        memset(s, 0, sizeof *s);
        s->alive = 1;
        s->kind = (uint8_t)kind;
        s->x = x;
        s->y = y;
        s->vx = vx;
        s->vy = vy;
        s->dmg = dmg;
        s->life = life;
        s->pierce = pierce;
        return;
    }
}

// O XP vai para o jogador `who` quando nao ha espaco para a gema.
static void drop_gem(float x, float y, int val, int kind, int who)
{
    for (int i = 0; i < MAX_GEMS; i++) {
        if (gems[i].alive)
            continue;
        gems[i].alive = 1;
        gems[i].x = x;
        gems[i].y = y;
        gems[i].val = val;
        gems[i].kind = (uint8_t)kind;
        gems[i].magnet = 0;
        return;
    }
    if (kind == 0 && who >= 0)
        Pl[who].xp += val;
}

static void kill_enemy(int i)
{
    Enemy *e = &enemies[i];
    const EnemyDef *d = &ENEMY_DEFS[e->type];
    const int who = nearest_player(e->x, e->y);
    e->alive = 0;
    kills++;
    // Gema de XP: verde (1 XP) comum, azul (2 XP) rara, vermelha (5 XP) lendaria.
    // Base 80% / 17% / 3%; as raras ficam mais comuns conforme a dificuldade (minutos de jogo).
    // Inimigos grandes e o chefe continuam largando o XP alto deles (gema vermelha).
    int gem_xp = d->xp;
    if (e->type < 4) {
        const int minute = frames / 3600;
        const int red = 30 + minute * 3;            // por mil: 3% -> ~12% aos 30 min
        const int blue = 170 + minute * 6;          // por mil: 17% -> ~35% aos 30 min
        const int roll = rnd(1000);
        gem_xp = roll < red ? 5 : (roll < red + blue ? 2 : 1);
    }
    drop_gem(e->x, e->y, gem_xp, 0, who);
    if (e->type == 4 && rnd(100) < 18)
        drop_gem(e->x + 14.0f, e->y, 0, 2, who);
    else if (e->type == 4 && rnd(100) < 28)
        drop_gem(e->x + 14.0f, e->y, 0, 1, who);
    else if (e->type < 4 && rnd(100) < 1)
        drop_gem(e->x + 10.0f, e->y, 0, 1, who);
    if (e->type == 5) {
        drop_gem(e->x + 20.0f, e->y, 0, 2, who);
        state = ST_WIN;
    }
}

static void damage_enemy(int i, int dmg)
{
    Enemy *e = &enemies[i];
    e->hp -= dmg;
    e->flash = 3;
    if (e->hp <= 0)
        kill_enemy(i);
}

// Aparencia do monstro, escolhida UMA vez ao nascer e conforme o minuto,
// para ele nao trocar de sprite e nao aparecer antes da hora.
// tipo 0: 0 Zumbi, 1 Vampiro | tipo 2: 0 Esqueleto, 1 Mumia
// tipo 4: 0 Mantichana, 1 Venus, 2 Lama, 3 Lobisomem
static uint8_t pick_variant(int type, int minute)
{
    if (type == 0)
        return (uint8_t)rnd(2);
    if (type == 2) {
        if (minute < 17)
            return 0;
        if (minute < 22)
            return (uint8_t)(rnd(100) < 50);
        return (uint8_t)(rnd(100) < 70);
    }
    if (type == 4) {
        if (minute < 12)
            return rnd(2) ? 0 : 2;
        if (minute < 21) {
            const int r = rnd(3);
            return r == 0 ? 2 : (r == 1 ? 3 : 0);
        }
        return rnd(100) < 70 ? 1 : (rnd(2) ? 2 : 0);
    }
    return 0;
}

static void spawn_enemy(int type)
{
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (enemies[i].alive)
            continue;
        Enemy *e = &enemies[i];
        const int a = rnd(128);
        const float r = spawn_radius + (float)rnd(120);
        const int minute = frames / 3600;
        int hp = ENEMY_DEFS[type].hp;
        if (type < 5)
            hp = hp * (100 + minute * 15) / 100;
        // Com mais jogadores, os inimigos aguentam mais.
        const int np = count_active();
        if (np > 1)
            hp = hp * (100 + 35 * (np - 1)) / 100;
        e->alive = 1;
        e->type = (uint8_t)type;
        e->variant = pick_variant(type, minute);
        e->x = cam_x + cos_t(a) * r;
        e->y = cam_y + sin_t(a) * r;
        e->hp = hp;
        e->maxhp = hp;
        e->flash = 0;
        e->orb_cd = 0;
        return;
    }
}

static int pick_type(int minute)
{
    const int r = rnd(100);
    if (minute < 1)
        return r < 85 ? 0 : 1;
    if (minute < 3)
        return r < 50 ? 0 : (r < 75 ? 1 : 2);
    if (minute < 6)
        return r < 30 ? 0 : (r < 50 ? 1 : (r < 85 ? 2 : 3));
    return r < 15 ? 0 : (r < 35 ? 1 : (r < 65 ? 2 : 3));
}

static int nearest_enemy(float x, float y, const int *skip, int nskip)
{
    int best = -1;
    float best_d = 700.0f * 700.0f;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive)
            continue;
        bool skipped = false;
        for (int k = 0; k < nskip; k++)
            if (skip[k] == i)
                skipped = true;
        if (skipped)
            continue;
        const float dx = enemies[i].x - x;
        const float dy = enemies[i].y - y;
        const float d = dx * dx + dy * dy;
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

static void add_flash(float x, float y)
{
    for (int i = 0; i < MAX_FLASH; i++) {
        if (flashes[i].timer > 0)
            continue;
        flashes[i].x = x;
        flashes[i].y = y;
        flashes[i].timer = 10;
        return;
    }
}

static void fire_wand(Player *p)
{
    const int lvl = p->wl[0];
    const int n = 1 + lvl / 2;
    int used[6];
    for (int k = 0; k < n && k < 6; k++) {
        const int t = nearest_enemy(p->x, p->y, used, k);
        if (t < 0)
            break;
        used[k] = t;
        float dx = enemies[t].x - p->x;
        float dy = enemies[t].y - p->y;
        normalize(&dx, &dy);
        add_shot(0, p->x, p->y, dx * 7.0f, dy * 7.0f, dmg_of(p, 5 + lvl * 2), 80, 1 + lvl / 4);
    }
}

static void fire_knives(Player *p)
{
    const int lvl = p->wl[1];
    const int n = 1 + lvl / 2;
    const float px = -p->fy;
    const float py = p->fx;
    for (int k = 0; k < n; k++) {
        const float off = ((float)k - (float)(n - 1) / 2.0f) * 12.0f;
        add_shot(1, p->x + px * off, p->y + py * off, p->fx * 10.0f, p->fy * 10.0f, dmg_of(p, 4 + lvl * 2), 50,
            2 + lvl / 2);
    }
}

static void fire_lightning(Player *p)
{
    const int lvl = p->wl[4];
    const int n = 1 + lvl / 2;
    for (int k = 0; k < n; k++) {
        for (int tries = 0; tries < 12; tries++) {
            const int i = rnd(MAX_ENEMIES);
            if (!enemies[i].alive)
                continue;
            const float dx = enemies[i].x - p->x;
            const float dy = enemies[i].y - p->y;
            if (dx < -(float)W / 2 || dx > (float)W / 2 || dy < -(float)H / 2 || dy > (float)H / 2)
                continue;
            add_flash(enemies[i].x, enemies[i].y);
            damage_enemy(i, dmg_of(p, 12 + lvl * 4));
            break;
        }
    }
}

static void fire_fireball(Player *p)
{
    const int lvl = p->wl[5];
    const int t = nearest_enemy(p->x, p->y, NULL, 0);
    if (t < 0)
        return;
    float dx = enemies[t].x - p->x;
    float dy = enemies[t].y - p->y;
    normalize(&dx, &dy);
    const float speed = 5.5f + (float)lvl * 0.35f;
    add_shot(2, p->x, p->y, dx * speed, dy * speed,
             dmg_of(p, 12 + lvl * 5), 100, 2 + lvl / 2);
}

static void fire_pentagram(Player *p)
{
    const int lvl = p->wl[6];
    const float reach_x = area_of(p, (float)W * 0.58f);
    const float reach_y = area_of(p, (float)H * 0.58f);
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &enemies[i];
        if (!e->alive)
            continue;
        const float dx = e->x - p->x;
        const float dy = e->y - p->y;
        if (dx < -reach_x || dx > reach_x || dy < -reach_y || dy > reach_y)
            continue;
        add_flash(e->x, e->y);
        damage_enemy(i, dmg_of(p, 18 + lvl * 8));
    }
}

static void fire_whip(Player *p)
{
    const int lvl = p->wl[7];
    const float reach = area_of(p, 78.0f + (float)lvl * 12.0f);
    const float half_height = area_of(p, 24.0f + (float)lvl * 3.0f);
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &enemies[i];
        if (!e->alive)
            continue;
        const float dx = e->x - p->x;
        const float dy = e->y - p->y;
        const bool in_front = p->face_left ? (dx <= 12.0f && dx >= -reach) : (dx >= -12.0f && dx <= reach);
        if (in_front && dy >= -half_height && dy <= half_height) {
            add_flash(e->x, e->y);
            damage_enemy(i, dmg_of(p, 8 + lvl * 4));
        }
    }
}

static void update_weapons(Player *p)
{
    // Varinha
    if (p->wl[0] > 0 && --p->cd[0] <= 0) {
        p->cd[0] = cd_of(p, 45);
        fire_wand(p);
    }
    // Facas
    if (p->wl[1] > 0 && --p->cd[1] <= 0) {
        p->cd[1] = cd_of(p, 36);
        fire_knives(p);
    }
    // Livro: gira sempre
    if (p->wl[2] > 0) {
        const int lvl = p->wl[2];
        const int n = 1 + lvl / 2;
        const float radius = area_of(p, 70.0f + (float)lvl * 4.0f);
        p->orbit += 1.0f + 0.2f * (float)lvl;
        for (int b = 0; b < n; b++) {
            const int a = (int)p->orbit + b * 128 / n;
            const float bx = p->x + cos_t(a) * radius;
            const float by = p->y + sin_t(a) * radius;
            for (int i = 0; i < MAX_ENEMIES; i++) {
                Enemy *e = &enemies[i];
                if (!e->alive || e->orb_cd > 0)
                    continue;
                const float dx = e->x - bx;
                const float dy = e->y - by;
                const float rr = ENEMY_DEFS[e->type].radius + 14.0f;
                if (dx * dx + dy * dy < rr * rr) {
                    e->orb_cd = 24;
                    damage_enemy(i, dmg_of(p, 6 + lvl * 2));
                }
            }
        }
    }
    // Alho: pulso de dano em area
    if (p->wl[3] > 0 && --p->cd[3] <= 0) {
        const int lvl = p->wl[3];
        const float radius = area_of(p, 55.0f + (float)lvl * 10.0f);
        p->cd[3] = cd_of(p, 30);
        for (int i = 0; i < MAX_ENEMIES; i++) {
            Enemy *e = &enemies[i];
            if (!e->alive)
                continue;
            float dx = e->x - p->x;
            float dy = e->y - p->y;
            const float rr = radius + ENEMY_DEFS[e->type].radius;
            if (dx * dx + dy * dy < rr * rr) {
                normalize(&dx, &dy);
                if (e->type < 4) {
                    e->x += dx * 8.0f;
                    e->y += dy * 8.0f;
                }
                damage_enemy(i, dmg_of(p, 3 + lvl));
            }
        }
    }
    // Relampago
    if (p->wl[4] > 0 && --p->cd[4] <= 0) {
        p->cd[4] = cd_of(p, 90);
        fire_lightning(p);
    }
    // Fogo: projétil explosivo que persegue o inimigo mais próximo.
    if (p->wl[5] > 0 && --p->cd[5] <= 0) {
        p->cd[5] = cd_of(p, 72);
        fire_fireball(p);
    }
    // Pentagrama: explosão mágica nos inimigos que estão na tela.
    if (p->wl[6] > 0 && --p->cd[6] <= 0) {
        p->cd[6] = cd_of(p, 210);
        fire_pentagram(p);
    }
    // Chicote: golpe horizontal na direção em que o herói está virado.
    if (p->wl[7] > 0 && --p->cd[7] <= 0) {
        p->cd[7] = cd_of(p, 48);
        fire_whip(p);
    }
}

static void update_shots(void)
{
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        if (!s->alive)
            continue;
        s->x += s->vx;
        s->y += s->vy;
        if (--s->life <= 0) {
            s->alive = 0;
            continue;
        }
        for (int j = 0; j < MAX_ENEMIES; j++) {
            Enemy *e = &enemies[j];
            if (!e->alive)
                continue;
            const float dx = e->x - s->x;
            const float dy = e->y - s->y;
            const float rr = ENEMY_DEFS[e->type].radius + 6.0f;
            if (dx * dx + dy * dy >= rr * rr)
                continue;
            bool already = false;
            for (int k = 0; k < s->nhit; k++)
                if (s->hit[k] == j)
                    already = true;
            if (already)
                continue;
            if (s->nhit < 4)
                s->hit[s->nhit++] = (int16_t)j;
            damage_enemy(j, s->dmg);
            if (s->kind == 2) {
                const float splash = 34.0f;
                for (int q = 0; q < MAX_ENEMIES; q++) {
                    if (q == j || !enemies[q].alive)
                        continue;
                    const float ax = enemies[q].x - s->x;
                    const float ay = enemies[q].y - s->y;
                    if (ax * ax + ay * ay <= splash * splash)
                        damage_enemy(q, s->dmg / 2);
                }
                s->alive = 0;
                break;
            }
            if (--s->pierce <= 0) {
                s->alive = 0;
                break;
            }
        }
    }
}

static void update_enemies(void)
{
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &enemies[i];
        if (!e->alive)
            continue;
        const EnemyDef *d = &ENEMY_DEFS[e->type];
        if (e->orb_cd > 0)
            e->orb_cd--;
        if (e->flash > 0)
            e->flash--;
        const int t = nearest_player(e->x, e->y);
        if (t < 0)
            continue;
        float dx = Pl[t].x - e->x;
        float dy = Pl[t].y - e->y;
        const float dist2 = dx * dx + dy * dy;
        if (dist2 > 1500.0f * 1500.0f && e->type < 5) {
            // Longe demais: reaparece na borda da tela.
            const int a = rnd(128);
            e->x = cam_x + cos_t(a) * spawn_radius;
            e->y = cam_y + sin_t(a) * spawn_radius;
            continue;
        }
        normalize(&dx, &dy);
        const float sp = d->speed * (0.9f + (float)(i & 7) * 0.02f);
        e->x += dx * sp;
        e->y += dy * sp;
        // Ziguezague leve e diferente para cada monstro: evita que todos
        // fiquem empilhados no mesmo ponto (parecia que sumiam/apareciam).
        if (dist2 > 90.0f * 90.0f && e->type < 5) {
            const float w = cos_t(frames * 2 + i * 23) * sp * 0.45f;
            e->x += -dy * w;
            e->y += dx * w;
        }
        // Inimigos de chao (zumbi, esqueleto, grande) batem nas paredes/arvores; morcego e fantasma voam.
        if (e->type == 0 || e->type == 2 || e->type == 4) {
            const float ox = e->x, oy = e->y;
            col_objects(&e->x, &e->y, d->radius * 0.6f);
            const float qx = e->x - ox, qy = e->y - oy;
            const float ql = qx * qx + qy * qy;
            if (ql > 0.0004f) {
                // Bateu num obstaculo: contorna pela lateral em vez de ficar preso
                // (preso longe do jogador, ele seria teletransportado e pareceria sumir).
                // O lado escolhido fica fixo ate passar do obstaculo.
                const float inv = 1.0f / fsqrt(ql);
                float tx = -qy * inv, ty = qx * inv;
                if (en_side[i] == 0) {
                    const float side = tx * dx + ty * dy;
                    en_side[i] = side < -0.15f ? -1 : (side > 0.15f ? 1 : ((i & 1) ? 1 : -1));
                }
                en_free[i] = 0;
                if (en_side[i] < 0) { tx = -tx; ty = -ty; }
                e->x += tx * sp * 1.2f;
                e->y += ty * sp * 1.2f;
                col_objects(&e->x, &e->y, d->radius * 0.6f);
            } else if (en_side[i] != 0 && ++en_free[i] > 25) {
                en_side[i] = 0;
            }
        }
        // Dano de contato em qualquer jogador encostado.
        const float rr = d->radius + 12.0f;
        for (int k = 0; k < MAX_PLAYERS; k++) {
            Player *q = &Pl[k];
            if (!is_alive(q) || q->iframes > 0)
                continue;
            const float qx = q->x - e->x;
            const float qy = q->y - e->y;
            if (qx * qx + qy * qy < rr * rr) {
                q->hp -= d->dmg;
                q->iframes = 25;
            }
        }
    }
}

// Um frango revive os aliados caidos, ao lado de quem o pegou.
static void revive_all(const Player *src)
{
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player *q = &Pl[i];
        if (!q->active || q->hp > 0)
            continue;
        q->hp = q->maxhp / 2;
        if (q->hp < 1)
            q->hp = 1;
        q->x = src->x + (float)(i * 10 - 15);
        q->y = src->y;
        q->iframes = 120;
    }
}

/* Evolucoes: arma nivel 8 + passivo compativel + bau apos 10 minutos. */
static const int EVO_PASSIVE[NUM_WEAPONS] = { 4, 7, 8, 5, 9, 0, 10, 3 };
static const char *const EVO_NAME[NUM_WEAPONS] = {
    "Varinha Sagrada", "Mil Facas", "Vesperas Santas", "Devorador de Almas",
    "La Borra", "Pentavolucao", "Bola de Fogo Infernal", "Lagrima Sangrenta"
};

static int evolve_one(Player *p)
{
    int choices[NUM_WEAPONS];
    int n = 0;
    if (frames < 10 * 3600)
        return 0;
    for (int w = 0; w < NUM_WEAPONS; w++) {
        const int req = EVO_PASSIVE[w];
        if (p->wl[w] >= MAX_WEAPON_LEVEL && p->pl[req] > 0 && !p->evolved[w])
            choices[n++] = w;
    }
    if (n == 0)
        return 0;
    const int w = choices[rnd(n)];
    p->evolved[w] = 1;
    p->wl[w] = MAX_WEAPON_LEVEL + 1;
    return w + 1;
}

static void update_gems(void)
{
    for (int i = 0; i < MAX_GEMS; i++) {
        Gem *g = &gems[i];
        if (!g->alive)
            continue;
        const int t = nearest_player(g->x, g->y);
        if (t < 0)
            continue;
        Player *p = &Pl[t];
        const float pickup = 45.0f + 25.0f * (float)p->pl[2];
        float dx = p->x - g->x;
        float dy = p->y - g->y;
        const float d2 = dx * dx + dy * dy;
        if (d2 < pickup * pickup)
            g->magnet = 1;
        if (g->magnet) {
            normalize(&dx, &dy);
            g->x += dx * 8.0f;
            g->y += dy * 8.0f;
        }
        if (d2 < 14.0f * 14.0f) {
            g->alive = 0;
            if (g->kind == 0) {
                p->xp += g->val;
            } else if (g->kind == 2) {
                p->coins++;
                const int evolved_weapon = evolve_one(p);
                if (evolved_weapon == 0) {
                    p->hp += 35;
                    if (p->hp > p->maxhp) p->hp = p->maxhp;
                    p->xp += 5;
                }
                revive_all(p);
            } else {
                p->hp += 25;
                if (p->hp > p->maxhp)
                    p->hp = p->maxhp;
                revive_all(p);
            }
        }
    }
}

static void build_options(const Player *p)
{
    int cand[NUM_WEAPONS + NUM_PASSIVES + 1][2];
    int count = 0;
    // Limites do inventario: no maximo 6 armas e 6 passivas (1 slot cada).
    int n_weap = 0, n_pass = 0;
    for (int i = 0; i < NUM_WEAPONS; i++) n_weap += p->wl[i] > 0;
    for (int i = 0; i < NUM_PASSIVES; i++) n_pass += p->pl[i] > 0;
    for (int i = 0; i < NUM_WEAPONS; i++) {
        if (p->wl[i] < MAX_WEAPON_LEVEL && (n_weap < 6 || p->wl[i] > 0)) {
            cand[count][0] = 0;
            cand[count][1] = i;
            count++;
        }
    }
    for (int i = 0; i < NUM_PASSIVES; i++) {
        if (p->pl[i] < MAX_PASSIVE_LEVEL && (n_pass < 6 || p->pl[i] > 0)) {
            cand[count][0] = 1;
            cand[count][1] = i;
            count++;
        }
    }
    cand[count][0] = 2;
    cand[count][1] = 0;
    count++;
    opt_n = count < 3 ? count : 3;
    for (int k = 0; k < opt_n; k++) {
        const int j = k + rnd(count - k);
        const int tk = cand[j][0];
        const int ti = cand[j][1];
        cand[j][0] = cand[k][0];
        cand[j][1] = cand[k][1];
        cand[k][0] = tk;
        cand[k][1] = ti;
        opt_kind[k] = tk;
        opt_idx[k] = ti;
    }
    opt_sel = 0;
}

static void apply_option(Player *p, int k)
{
    const int idx = opt_idx[k];
    if (opt_kind[k] == 0) {
        p->wl[idx]++;
        if (p->wl[idx] == 1)
            p->cd[idx] = 0;
    } else if (opt_kind[k] == 1) {
        p->pl[idx]++;
        if (idx == 3) {
            p->maxhp += 15;
            p->hp += 15;
        }
    } else {
        p->hp += 30;
        if (p->hp > p->maxhp)
            p->hp = p->maxhp;
    }
}

// ---------------------------------------------------------------- salvamento automatico
// O jogo grava a partida em game:/save.dat: a cada AUTOSAVE_FRAMES, ao pausar e ao sair com BACK.
// O arquivo tem um cabecalho (magia, versao, tamanhos das structs, checksum) e depois uma copia
// binaria do estado. Se qualquer coisa nao bater (arquivo cortado, versao nova do jogo), o save e ignorado.
// O save e apagado ao morrer ou vencer. Pelo menu: CONTINUAR; na selecao de heroi: botao Y.

#define SAVE_MAGIC 0x53333630u // "S360"
#define SAVE_VERSION 1u

typedef struct {
    uint32_t magic, version;
    uint32_t sz_player, sz_enemy, sz_shot, sz_gem, sz_flash;
    uint32_t body_size, checksum;
} SaveHeader;

typedef struct {
    int frames, kills, spawn_timer, boss_spawned;
    float spawn_radius;
    uint32_t rng_state;
    int joined[MAX_PLAYERS];
    int hero_pick[MAX_PLAYERS];
    Player pl[MAX_PLAYERS];
    Enemy enemies[MAX_ENEMIES];
    Shot shots[MAX_SHOTS];
    Gem gems[MAX_GEMS];
    Flash flashes[MAX_FLASH];
} SaveBody;

static SaveBody save_buf; // estatico: e grande demais para a pilha

static uint32_t save_checksum(const void *data, size_t n)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t h = 2166136261u; // FNV-1a
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static void save_make_header(SaveHeader *h)
{
    memset(h, 0, sizeof *h);
    h->magic = SAVE_MAGIC;
    h->version = SAVE_VERSION;
    h->sz_player = (uint32_t)sizeof(Player);
    h->sz_enemy = (uint32_t)sizeof(Enemy);
    h->sz_shot = (uint32_t)sizeof(Shot);
    h->sz_gem = (uint32_t)sizeof(Gem);
    h->sz_flash = (uint32_t)sizeof(Flash);
    h->body_size = (uint32_t)sizeof(SaveBody);
}

// Le e valida o arquivo; deixa o conteudo em save_buf.
static bool save_read(void)
{
    FILE *f = fopen(SAVE_PATH, "rb");
    if (!f) {
        save_valid = false;
        return false;
    }
    SaveHeader h, want;
    bool ok = fread(&h, sizeof h, 1, f) == 1;
    save_make_header(&want);
    if (ok) {
        want.checksum = h.checksum; // o checksum e o unico campo que nao conhecemos antes de ler
        ok = memcmp(&h, &want, sizeof h) == 0;
    }
    if (ok)
        ok = fread(&save_buf, sizeof save_buf, 1, f) == 1;
    fclose(f);
    if (ok)
        ok = save_checksum(&save_buf, sizeof save_buf) == h.checksum;
    if (ok)
        ok = save_buf.frames >= 0 && save_buf.frames < BOSS_TIME + 60 * 60 * 10;
    save_valid = ok;
    return ok;
}

static bool save_game(void)
{
    if (net_on)
        return false; // partida online nao grava nem apaga o save da campanha
    memset(&save_buf, 0, sizeof save_buf);
    save_buf.frames = frames;
    save_buf.kills = kills;
    save_buf.spawn_timer = spawn_timer;
    save_buf.boss_spawned = boss_spawned ? 1 : 0;
    save_buf.spawn_radius = spawn_radius;
    save_buf.rng_state = rng_state;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        save_buf.joined[i] = joined[i] ? 1 : 0;
        save_buf.hero_pick[i] = hero_pick[i];
    }
    memcpy(save_buf.pl, Pl, sizeof Pl);
    memcpy(save_buf.enemies, enemies, sizeof enemies);
    memcpy(save_buf.shots, shots, sizeof shots);
    memcpy(save_buf.gems, gems, sizeof gems);
    memcpy(save_buf.flashes, flashes, sizeof flashes);

    SaveHeader h;
    save_make_header(&h);
    h.checksum = save_checksum(&save_buf, sizeof save_buf);

    bool ok = false;
    FILE *f = fopen(SAVE_PATH, "wb");
    if (f) {
        ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(&save_buf, sizeof save_buf, 1, f) == 1;
        if (fclose(f) != 0)
            ok = false;
    }
    if (!ok)
        xsdk_log_write("survivors: falha ao gravar " SAVE_PATH);
    save_valid = ok;
    save_fail = !ok;
    save_toast = 120;
    autosave_timer = AUTOSAVE_FRAMES;
    return ok;
}

// Invalida o save (arquivo vazio) quando a partida acaba.
static void save_clear(void)
{
    FILE *f = fopen(SAVE_PATH, "wb");
    if (f)
        fclose(f);
    save_valid = false;
}

// Carrega o save e entra na partida. Devolve false se nao houver save utilizavel.
static bool save_load_game(void)
{
    if (!save_read())
        return false;
    const SaveBody *b = &save_buf;
    map_open = false;
    frames = b->frames;
    kills = b->kills;
    spawn_timer = b->spawn_timer;
    boss_spawned = b->boss_spawned != 0;
    spawn_radius = b->spawn_radius;
    rng_state = b->rng_state ? b->rng_state : 2463534242u;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        joined[i] = b->joined[i] != 0;
        hero_pick[i] = b->hero_pick[i] >= 0 && b->hero_pick[i] < NUM_HEROES ? b->hero_pick[i] : i;
    }
    memcpy(Pl, b->pl, sizeof Pl);
    memcpy(enemies, b->enemies, sizeof enemies);
    memcpy(shots, b->shots, sizeof shots);
    memcpy(gems, b->gems, sizeof gems);
    memcpy(flashes, b->flashes, sizeof flashes);
    if (count_alive() == 0) { // save de uma partida ja perdida
        save_clear();
        reset_game();
        return false;
    }
    update_camera();
    autosave_timer = AUTOSAVE_FRAMES;
    save_toast = 0;
    state = ST_PLAY;
    // Se o save foi feito no meio da escolha de nivel, volta para ela.
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (Pl[i].active && Pl[i].pending > 0) {
            lu_player = i;
            build_options(&Pl[i]);
            state = ST_LEVELUP;
            break;
        }
    }
    return true;
}

static void update_play(const Pad *pads)
{
    frames++;

    // Movimento de cada jogador vivo
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player *p = &Pl[i];
        if (!is_alive(p))
            continue;
        const Pad *pd = &pads[i];
        float mx = 0.0f;
        float my = 0.0f;
        if (pd->connected) {
            mx = (float)pd->lx / 32768.0f;
            my = -(float)pd->ly / 32768.0f;
            if (pd->raw & BTN_LEFT)
                mx -= 1.0f;
            if (pd->raw & BTN_RIGHT)
                mx += 1.0f;
            if (pd->raw & BTN_UP)
                my -= 1.0f;
            if (pd->raw & BTN_DOWN)
                my += 1.0f;
        }
        const float len = fsqrt(mx * mx + my * my);
        if (len < 0.22f) {
            mx = 0.0f;
            my = 0.0f;
        } else if (len > 1.0f) {
            mx /= len;
            my /= len;
        }
        const float speed = 2.7f * (float)(100 + 8 * p->pl[1]) / 100.0f;
        if (mx != 0.0f || my != 0.0f) {
            p->x += mx * speed;
            p->y += my * speed;
            col_objects(&p->x, &p->y, 14.0f);
            col_bounds(&p->x, &p->y, 14.0f);
            p->fx = mx;
            p->fy = my;
            normalize(&p->fx, &p->fy);
            if (p->fx > 0.2f)
                p->face_left = 0;
            else if (p->fx < -0.2f)
                p->face_left = 1;
            p->anim++;
        } else {
            p->anim = 0;
        }
        if (p->iframes > 0)
            p->iframes--;
        p->regen += 0.0025f * (float)p->pl[5];
        if (p->regen >= 1.0f) {
            p->regen -= 1.0f;
            if (p->hp < p->maxhp)
                p->hp++;
        }
    }
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (Pl[i].active && !is_alive(&Pl[i]) && Pl[i].iframes > 0)
            Pl[i].iframes--;

    // Com mais de um vivo, ninguem sai da tela.
    if (count_alive() > 1) {
        const float lx = (float)W / 2.0f - 30.0f;
        const float ly = (float)H / 2.0f - 50.0f;
        for (int i = 0; i < MAX_PLAYERS; i++) {
            Player *p = &Pl[i];
            if (!is_alive(p))
                continue;
            if (p->x < cam_x - lx)
                p->x = cam_x - lx;
            if (p->x > cam_x + lx)
                p->x = cam_x + lx;
            if (p->y < cam_y - ly)
                p->y = cam_y - ly;
            if (p->y > cam_y + ly)
                p->y = cam_y + ly;
        }
    }
    update_camera();

    for (int i = 0; i < MAX_PLAYERS; i++)
        if (is_alive(&Pl[i]))
            update_weapons(&Pl[i]);
    update_shots();

    // Cronograma roteirizado da Mad Forest. A tabela registra a ordem
    // solicitada para 00:00-21:00: zumbi, morcego, esqueleto, fantasma e
    // inimigo grande/elite (tipo 4, usado para mudman/lobisomem/mumia/chefes).
    // Cada linha contem quantidades por minuto nessa mesma ordem.
    static const uint8_t mad_forest_waves[22][5] = {
        {0, 8, 0, 0, 0},   // 00:00 morcegos
        {5, 4, 0, 0, 0},   // 01:00 zumbis e morcegos
        {0, 14, 0, 0, 0},  // 02:00 enxame de morcegos
        {0, 5, 7, 0, 1},   // 03:00 esqueletos, morcegos e chefe morcego
        {0, 0, 7, 5, 0},   // 04:00 esqueletos e fantasmas
        {0, 0, 0, 0, 9},   // 05:00 homens de lama e Mantichana
        {6, 8, 0, 0, 5},   // 06:00 zumbis, lama e morcegos
        {0, 12, 0, 0, 5},  // 07:00 morcegos, lama e invasao
        {5, 8, 0, 0, 1},   // 08:00 zumbis e chefe morcego gigante
        {5, 8, 0, 0, 0},   // 09:00 morcegos e zumbis
        {0, 0, 0, 0, 10},  // 10:00 homens de lama e Mantichana
        {0, 0, 16, 0, 0},  // 11:00 muitos esqueletos
        {0, 0, 5, 7, 5},   // 12:00 lobisomens, fantasmas e esqueletos
        {0, 0, 0, 14, 5},  // 13:00 invasao de fantasmas e lobisomens
        {0, 10, 0, 0, 7},  // 14:00 morcegos gigantes e lobisomens
        {0, 8, 0, 0, 12},  // 15:00 lobisomens, morcegos, lama e chefe
        {0, 0, 0, 0, 10},  // 16:00 Mantichana e lama
        {0, 0, 0, 0, 10},  // 17:00 primeiras mumias gigantes
        {0, 0, 0, 0, 12},  // 18:00 mumias e lama
        {0, 0, 0, 0, 15},  // 19:00 mais mumias e lama
        {8, 8, 0, 0, 15},  // 20:00 mumias, lama, morcegos e chefe
        {0, 0, 0, 0, 18},  // 21:00 invasao de plantas e chefe Venus
    };
    const int minute = frames / 3600;
    const int np = count_active();
    if (minute <= 21) {
        if (frames % 3600 == 0) {
            const int extra = np > 1 ? (np - 1) * 2 : 0;
            for (int t = 0; t < 5; t++) {
                int amount = mad_forest_waves[minute][t];
                amount += (amount + 3) / 4; // ~25% mais monstros por onda
                if (amount > 0 && t != 4) amount += extra;
                for (int k = 0; k < amount; k++) spawn_enemy(t);
            }
        }
    } else if (minute <= 29) {
        // Ondas finais roteirizadas da Mad Forest, conforme a sequencia pedida.
        // Tipo 4 alterna os sprites de inimigos grandes (Mantichana, Venus,
        // lama e lobisomem); tipo 2 alterna esqueletos e mumias.
        if (frames % 3600 == 0) {
            switch (minute) {
            case 22: // Plantas e mumias gigantes
                for (int k = 0; k < 10 + np * 2; k++) spawn_enemy(4);
                for (int k = 0; k < 10 + np * 2; k++) spawn_enemy(2);
                break;
            case 23: // Muitas plantas e mumias gigantes
                for (int k = 0; k < 18 + np * 3; k++) spawn_enemy(4);
                for (int k = 0; k < 16 + np * 2; k++) spawn_enemy(2);
                break;
            case 24: // Plantas, mumias e chefe Venus
                for (int k = 0; k < 14 + np * 2; k++) spawn_enemy(4);
                for (int k = 0; k < 12 + np * 2; k++) spawn_enemy(2);
                // Reforco de elite para representar a Venus chefe.
                for (int k = 0; k < 5; k++) spawn_enemy(4);
                break;
            case 25: // Venus, chefe gigante azul e parede de plantas
                for (int k = 0; k < 22 + np * 3; k++) spawn_enemy(4);
                break;
            case 26: // Venus e parede de plantas
                for (int k = 0; k < 20 + np * 3; k++) spawn_enemy(4);
                break;
            case 27: // Mumias, homens de lama e invasao de fantasmas
                for (int k = 0; k < 8 + np * 2; k++) spawn_enemy(2);
                for (int k = 0; k < 8 + np * 2; k++) spawn_enemy(4);
                for (int k = 0; k < 8 + np * 2; k++) spawn_enemy(3);
                break;
            case 28: // Morcegos gigantes e morcegos comuns
                for (int k = 0; k < 18 + np * 3; k++) spawn_enemy(1);
                break;
            case 29: // Muitos morcegos e grande invasao
                for (int k = 0; k < 26 + np * 4; k++) spawn_enemy(1);
                break;
            default:
                break;
            }
        }
        if (minute == 27 && frames == 27 * 3600 + 30 * 60) {
            // Segunda leva da invasao de fantasmas aos 27:30.
            for (int k = 0; k < 12 + np * 3; k++) spawn_enemy(3);
        }
        if (minute == 29 && frames == 29 * 3600 + 30 * 60) {
            // Reforco da grande invasao de morcegos aos 29:30.
            for (int k = 0; k < 18 + np * 4; k++) spawn_enemy(1);
        }
    }
    // Spawn continuo: entre as ondas de cada minuto sempre chega um monstro de
    // vez em quando, SOMENTE dos tipos que pertencem ao minuto atual.
    // Moderado (intervalo longo e limite de monstros vivos) para nao ficar roubado.
    if (!boss_spawned && minute <= 29) {
        if (--spawn_timer <= 0) {
            int interval = 70 - minute * 2;
            if (interval < 28) interval = 28;
            interval = interval * 10 / (10 + 4 * (np > 0 ? np - 1 : 0));
            spawn_timer = interval;
            int alive_n = 0;
            for (int i = 0; i < MAX_ENEMIES; i++) alive_n += enemies[i].alive;
            if (alive_n < 170) {
                int pick = 1;
                if (minute <= 21) {
                    int total = 0;
                    for (int t = 0; t < 5; t++) total += mad_forest_waves[minute][t];
                    if (total > 0) {
                        int r = rnd(total);
                        for (int t = 0; t < 5; t++) {
                            if (r < mad_forest_waves[minute][t]) { pick = t; break; }
                            r -= mad_forest_waves[minute][t];
                        }
                    }
                } else {
                    static const uint8_t late[8][3] = {
                        {4, 2, 2}, {4, 2, 4}, {4, 2, 4}, {4, 4, 4},
                        {4, 4, 4}, {2, 4, 3}, {1, 1, 1}, {1, 1, 1},
                    };
                    pick = late[minute - 22][rnd(3)];
                }
                spawn_enemy(pick);
            }
        }
    }
    if (!boss_spawned && frames >= BOSS_TIME) {
        // 30:00: limpa a tela e entra a Morte Vermelha.
        for (int i = 0; i < MAX_ENEMIES; i++)
            enemies[i].alive = 0;
        boss_spawned = true;
        spawn_enemy(5);
    }

    update_enemies();
    update_gems();

    for (int i = 0; i < MAX_FLASH; i++)
        if (flashes[i].timer > 0)
            flashes[i].timer--;

    // Subida de nivel de cada jogador
    for (int i = 0; i < MAX_PLAYERS; i++) {
        Player *p = &Pl[i];
        if (!is_alive(p))
            continue;
        while (p->xp >= xp_needed(p->level)) {
            p->xp -= xp_needed(p->level);
            p->level++;
            p->pending++;
        }
    }
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (Pl[i].active && Pl[i].hp < 0)
            Pl[i].hp = 0;
    if (count_alive() == 0) {
        state = ST_OVER;
        return;
    }
    if (state == ST_PLAY) {
        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (Pl[i].active && Pl[i].pending > 0) {
                lu_player = i;
                build_options(&Pl[i]);
                state = ST_LEVELUP;
                break;
            }
        }
    }
}

// O controle que manda no menu de nivel: o do jogador, ou outro se ele foi desligado.
static const Pad *menu_pad(const Pad *pads, int player)
{
    if (pads[player].connected)
        return &pads[player];
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (pads[i].connected)
            return &pads[i];
    return &pads[player];
}

static bool any_pressed(const Pad *pads, uint32_t mask)
{
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (pads[i].connected && (pads[i].pressed & mask))
            return true;
    return false;
}


// ---------------------------------------------------------------- online: sala e partida

static const char *online_err_text(void)
{
    switch (online_err) {
    case ERRO_SAIU: return "O outro jogador saiu da partida.";
    case ERRO_TEMPO: return "Sem resposta do outro jogador.";
    case ERRO_SEM_SALA: return "Sala nao encontrada. Confira o codigo.";
    case ERRO_CHEIA: return "A sala ja esta cheia.";
    default: return rede_falha();
    }
}

static uint32_t net_resolution(void)
{
    return (W << 16) | (H & 0xFFFFu);
}

static void lobby_init(void)
{
    lobby_hero = hero_pick[0];
    lobby_ready = false;
    peer_ready = false;
    peer_hero = -1;
    lobby_bad = false;
    peer_res = net_resolution();
}

static void net_stop(void)
{
    net_on = false;
    rede_entrada_parar();
    rede_cancelar();
    map_open = false;
}

static void net_start(void)
{
    net_slot = rede_sou_host() ? 0 : 1;
    for (int i = 0; i < MAX_PLAYERS; i++)
        joined[i] = false;
    joined[0] = true;
    joined[1] = true;
    hero_pick[net_slot] = lobby_hero;
    hero_pick[1 - net_slot] = peer_hero >= 0 ? peer_hero : 0;
    const uint32_t seed = rede_seed();
    rng_state = seed ? seed : 2463534242u;
    reset_game();
    frames = 0;
    state = ST_PLAY;
    net_on = true;
    net_frame = 0;
    net_prev[0] = net_prev[1] = 0;
    net_stall = 0;
    online_msg = 0;
    rede_entrada_iniciar();
    for (int i = 0; i < NET_DELAY; i++)
        rede_entrada_gerar(0, 0, 0);
}

// Devolve true quando a partida comecou.
static bool lobby_update(const Pad *pads)
{
    RedeMsg m;
    while (rede_receber(&m)) {
        if (m.tipo != MSG_ACAO)
            continue;
        peer_ready = m.acao == 1;
        peer_hero = m.slot % NUM_HEROES;
        peer_res = m.seed;
    }
    if (rede_estado() != R_JOGANDO)
        return false;
    if (!lobby_ready) {
        if (any_pressed(pads, BTN_RIGHT))
            lobby_hero = (lobby_hero + 1) % NUM_HEROES;
        if (any_pressed(pads, BTN_LEFT))
            lobby_hero = (lobby_hero + NUM_HEROES - 1) % NUM_HEROES;
        if (any_pressed(pads, BTN_DOWN))
            lobby_hero = (lobby_hero + 6) % NUM_HEROES;
        if (any_pressed(pads, BTN_UP))
            lobby_hero = (lobby_hero + NUM_HEROES - 6) % NUM_HEROES;
        if (any_pressed(pads, BTN_CONFIRM) || any_pressed(pads, BTN_START)) {
            lobby_ready = true;
            (void)rede_enviar(MSG_ACAO, 1, lobby_hero, net_resolution());
        }
    }
    if (lobby_ready && peer_ready) {
        if (peer_res != net_resolution()) {
            lobby_bad = true;
            return false;
        }
        net_start();
        return true;
    }
    return false;
}

static void step(const Pad *pads)
{
    switch (state) {
    case ST_MENU:
        if (menu_msg > 0)
            menu_msg--;
        {
            const int n_items = save_valid ? 6 : 5; // 5 = CONTINUAR (so com save)
            if (menu_sel >= n_items)
                menu_sel = 0;
            if (any_pressed(pads, BTN_UP))
                menu_sel = (menu_sel + n_items - 1) % n_items;
            if (any_pressed(pads, BTN_DOWN))
                menu_sel = (menu_sel + 1) % n_items;
        }
        if (any_pressed(pads, BTN_CONFIRM) || any_pressed(pads, BTN_START)) {
            if (menu_sel == 5) {
                if (!save_load_game())
                    menu_sel = 0;
            } else if (menu_sel == 0)
                state = ST_TITLE;
            else if (menu_sel == 1) {
                online_sel = 0;
                online_msg = 0;
                online_page = 0;
                state = ST_ONLINE;
            } else if (menu_sel == 4)
                want_quit = true;
            else
                menu_msg = 150;
        }
        frames++;
        break;
    case ST_ONLINE: {
        rede_atualizar();
        if (online_msg > 0) online_msg--;
        if (online_page == 0) {
            if (any_pressed(pads, BTN_UP)) online_sel = (online_sel + 2) % 3;
            if (any_pressed(pads, BTN_DOWN)) online_sel = (online_sel + 1) % 3;
            if (any_pressed(pads, BTN_B)) { state = ST_MENU; menu_sel = 1; }
            else if (any_pressed(pads, BTN_CONFIRM) || any_pressed(pads, BTN_START)) {
                if (online_sel == 0) { online_digit_pos = 0; online_page = 2; }
                else if (online_sel == 1) {
                    online_code = rede_codigo_novo();
                    if (rede_sala_criar(online_code)) online_page = 1;
                    else { online_err = ERRO_NENHUM; online_msg = 240; }
                } else { state = ST_MENU; menu_sel = 1; }
            }
        } else if (online_page == 2) {
            if (any_pressed(pads, BTN_LEFT)) online_digit_pos = (online_digit_pos + 5) % 6;
            if (any_pressed(pads, BTN_RIGHT)) online_digit_pos = (online_digit_pos + 1) % 6;
            if (any_pressed(pads, BTN_UP)) online_digits[online_digit_pos] = (online_digits[online_digit_pos] + 1) % 10;
            if (any_pressed(pads, BTN_DOWN)) online_digits[online_digit_pos] = (online_digits[online_digit_pos] + 9) % 10;
            if (any_pressed(pads, BTN_B)) online_page = 0;
            if (any_pressed(pads, BTN_CONFIRM) || any_pressed(pads, BTN_START)) {
                uint32_t code = 0;
                for (int i = 0; i < 6; i++) code = code * 10u + (uint32_t)online_digits[i];
                if (rede_sala_entrar(code)) { online_code = code; online_page = 1; }
                else { online_err = ERRO_NENHUM; online_msg = 240; }
            }
        } else {
            if (online_page == 1 && rede_estado() == R_JOGANDO) {
                online_page = 3;
                lobby_init();
            }
            if (online_page == 3 && lobby_update(pads))
                break; // a partida comecou: nada de frames++ aqui
            if (rede_estado() == R_ERRO) {
                online_err = rede_erro();
                online_msg = 240;
            }
            if (any_pressed(pads, BTN_B)) { rede_cancelar(); online_page = 0; }
        }
        frames++;
        break;
    }
    case ST_TITLE: {
        bool start = false;
        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (!pads[i].connected)
                continue;
            if (pads[i].pressed & BTN_RIGHT)
                hero_pick[i] = (hero_pick[i] + 1) % NUM_HEROES;
            if (pads[i].pressed & BTN_LEFT)
                hero_pick[i] = (hero_pick[i] + NUM_HEROES - 1) % NUM_HEROES;
            if (pads[i].pressed & BTN_DOWN)
                hero_pick[i] = (hero_pick[i] + 6) % NUM_HEROES;
            if (pads[i].pressed & BTN_UP)
                hero_pick[i] = (hero_pick[i] + NUM_HEROES - 6) % NUM_HEROES;
            if ((pads[i].pressed & BTN_Y) && save_valid && save_load_game())
                return;
            if (pads[i].pressed & BTN_CONFIRM)
                joined[i] = true;
            if ((pads[i].pressed & BTN_B) && i > 0)
                joined[i] = false;
            if ((pads[i].pressed & BTN_B) && i == 0 && ttl.ready) {
                state = ST_MENU;
                return;
            }
            if (pads[i].pressed & BTN_START) {
                joined[i] = true;
                start = true;
            }
        }
        if (start) {
            // Quem ficou sem controle ligado nao entra.
            for (int i = 0; i < MAX_PLAYERS; i++)
                if (!pads[i].connected)
                    joined[i] = false;
            rng_state ^= (uint32_t)frames * 2654435761u + 12345u;
            if (rng_state == 0)
                rng_state = 2463534242u;
            reset_game();
            state = ST_PLAY;
        } else {
            frames++;
        }
        break;
    }
    case ST_PLAY:
        if (any_pressed(pads, BTN_BACK)) { map_open = !map_open; break; }
        if (map_open) break;
        if (any_pressed(pads, BTN_START)) {
            pause_sel = 0;
            pause_settings = false;
            state = ST_PAUSE;
            save_game(); // pausar tambem salva
            break;
        }
        // Entrar no meio da partida: A em um controle que ainda nao joga.
        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (Pl[i].active || !pads[i].connected || !(pads[i].pressed & BTN_CONFIRM))
                continue;
            joined[i] = true;
            new_player(&Pl[i], cam_x + (float)(i * 12 - 18), cam_y);
            Pl[i].hero = (uint8_t)hero_pick[i];
        }
        update_play(pads);
        if (save_toast > 0)
            save_toast--;
        if (state == ST_PLAY && --autosave_timer <= 0)
            save_game();
        break;
    case ST_LEVELUP: {
        const Pad *mp = menu_pad(pads, lu_player);
        Player *p = &Pl[lu_player];
        if (mp->pressed & BTN_UP)
            opt_sel = (opt_sel + opt_n - 1) % opt_n;
        if (mp->pressed & BTN_DOWN)
            opt_sel = (opt_sel + 1) % opt_n;
        if (mp->pressed & BTN_CONFIRM) {
            apply_option(p, opt_sel);
            p->pending--;
            if (p->pending > 0) {
                build_options(p);
            } else {
                int next = -1;
                for (int i = 0; i < MAX_PLAYERS; i++) {
                    if (Pl[i].active && Pl[i].pending > 0) {
                        next = i;
                        break;
                    }
                }
                if (next >= 0) {
                    lu_player = next;
                    build_options(&Pl[next]);
                } else {
                    state = ST_PLAY;
                }
            }
        }
        break;
    }
    case ST_PAUSE:
        // O mundo continua sendo desenhado, mas update_play nao roda:
        // inimigos, projeteis, animacoes e camera ficam exatamente congelados.
        if (pause_settings) {
            if (any_pressed(pads, BTN_B) || any_pressed(pads, BTN_START))
                pause_settings = false;
        } else {
            if (any_pressed(pads, BTN_UP))
                pause_sel = (pause_sel + 3) % 3;
            if (any_pressed(pads, BTN_DOWN))
                pause_sel = (pause_sel + 1) % 3;
            if (any_pressed(pads, BTN_B) || any_pressed(pads, BTN_START)) {
                state = ST_PLAY;
                pause_settings = false;
            } else if (any_pressed(pads, BTN_CONFIRM)) {
                if (pause_sel == 0) {
                    state = ST_PLAY;
                } else if (pause_sel == 1) {
                    pause_settings = true;
                } else {
                    // Sair da partida e voltar ao menu principal.
                    map_open = false;
                    pause_settings = false;
                    state = ST_MENU;
                    menu_sel = 0;
                }
            }
        }
        break;
    case ST_OVER:
    case ST_WIN:
        if (save_valid && !net_on)
            save_clear();
        if (any_pressed(pads, BTN_CONFIRM)) {
            reset_game();
            state = ST_PLAY;
        } else if (any_pressed(pads, BTN_START)) {
            state = ttl.ready ? ST_MENU : ST_TITLE;
        }
        break;
    }
}


static void net_decode(Pad *p, const RedeEntrada *e, uint32_t *prev)
{
    p->connected = true;
    p->raw = e->botoes;
    p->lx = (int)e->lx * 256;
    p->ly = (int)e->ly * 256;
    uint32_t b = p->raw;
    if (p->ly > 16000)
        b |= BTN_UP;
    if (p->ly < -16000)
        b |= BTN_DOWN;
    if (p->lx > 16000)
        b |= BTN_RIGHT;
    if (p->lx < -16000)
        b |= BTN_LEFT;
    p->buttons = b;
    p->pressed = b & ~*prev;
    *prev = b;
}

// Resumo do estado da partida, para os dois consoles confirmarem que continuam iguais.
static uint32_t net_hash(void)
{
    uint32_t h = 2166136261u;
#define NET_MIX(v) h = (h ^ (uint32_t)(v)) * 16777619u
    NET_MIX(frames);
    NET_MIX(kills);
    NET_MIX(rng_state);
    NET_MIX(spawn_timer);
    for (int i = 0; i < MAX_PLAYERS; i++) {
        NET_MIX(Pl[i].active);
        NET_MIX(f2u(Pl[i].x));
        NET_MIX(f2u(Pl[i].y));
        NET_MIX(Pl[i].hp);
        NET_MIX(Pl[i].level);
        NET_MIX(Pl[i].xp);
    }
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive)
            continue;
        NET_MIX(i);
        NET_MIX(f2u(enemies[i].x));
        NET_MIX(f2u(enemies[i].y));
    }
#undef NET_MIX
    return h;
}

// Um quadro da partida online: gera a entrada local, espera a do outro e so entao roda o jogo.
static void net_tick(const Pad *pads)
{
    rede_atualizar();
    if (rede_estado() != R_JOGANDO) {
        online_err = rede_erro();
        net_stop();
        state = ST_ONLINE;
        online_page = 0;
        online_sel = 0;
        online_msg = 300;
        return;
    }
    const Pad *lp = &pads[0];
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (pads[i].connected) {
            lp = &pads[i];
            break;
        }
    }
    if (rede_entrada_geradas() - net_frame < (uint32_t)NET_DELAY) {
        const uint32_t raw = lp->connected ? (lp->raw & ~BTN_BACK) & 0xFFFFu : 0u;
        rede_entrada_gerar((uint16_t)raw, lp->connected ? (lp->lx >> 8) : 0, lp->connected ? (lp->ly >> 8) : 0);
    }
    RedeEntrada mine, theirs;
    if (!rede_entrada_local(net_frame, &mine) || !rede_entrada_par(net_frame, &theirs)) {
        net_stall++;
        return;
    }
    net_stall = 0;
    Pad sp[MAX_PLAYERS];
    memset(sp, 0, sizeof sp);
    net_decode(&sp[net_slot], &mine, &net_prev[net_slot]);
    net_decode(&sp[1 - net_slot], &theirs, &net_prev[1 - net_slot]);
    step(sp);
    net_frame++;
    if (net_frame % 120u == 0)
        rede_entrada_hash(net_frame, net_hash());
    if (state == ST_MENU || state == ST_TITLE)
        net_stop(); // saiu pelo menu de pausa ou pela tela de fim de jogo
}

// ---------------------------------------------------------------- tela

static void clip_cells(char *s, int max_cells)
{
    int n = 0;
    for (char *q = s; *q; q++) {
        if (((unsigned char)*q & 0xC0) != 0x80) {
            if (n == max_cells) {
                *q = 0;
                return;
            }
            n++;
        }
    }
}

static void draw_hero(float sx, float sy, uint32_t cape)
{
    glyph_at(sx, sy + 8.0f, 4, cape, "\xE2\x96\xB2");        // capa
    glyph_at(sx, sy - 12.0f, 2, 0xFFF3DCC8, "\xE2\x97\x8F"); // rosto palido
    glyph_at(sx, sy - 1.0f, 1, 0xFFFFFFFF, "\xE2\x96\xBC");  // gola
    glyph_at(sx - 5.0f, sy - 12.0f, 1, 0xFFFF2020, ".");        // olhos
    glyph_at(sx + 5.0f, sy - 12.0f, 1, 0xFFFF2020, ".");
}

static void draw_world(void)
{
    const float cx = (float)W / 2.0f - cam_x;
    const float cy = (float)H / 2.0f - cam_y;
    const bool coop = count_active() > 1;

    // Mapa amplo da Mad Forest: textura ocupa o mundo e a camera acompanha o jogador.
    if (map_ready) {
        const float map_left = -MAP_WORLD_W * 0.5f + cx;
        const float map_top = -MAP_WORLD_H * 0.5f + cy;
        spr_draw_in(&map_tex, MAP_W, MAP_H, 0, 0, MAP_W, MAP_H, map_left, map_top,
                    MAP_WORLD_W, MAP_WORLD_H, false, 0xFFFFFFFFu);
    } else {
        spr_rect(0, 0, (float)W, (float)H, 0xFF17351Bu);
    }

    // Gemas
    for (int i = 0; i < MAX_GEMS; i++) {
        const Gem *g = &gems[i];
        if (!g->alive)
            continue;
        if (g->kind == 1) {
            if (spr.ready) spr_item(3, g->x + cx, g->y + cy, 40.0f);
            else glyph_at(g->x + cx, g->y + cy, 2, 0xFFFF5A7A, "+");
            continue;
        }
        if (g->kind == 2) {
            if (spr.ready) spr_item(4, g->x + cx, g->y + cy, 36.0f);
            else glyph_at(g->x + cx, g->y + cy, 3, 0xFFFFD34E, "▣");
            continue;
        }
        if (spr.ready) {
            const int tier = g->val >= 5 ? 2 : (g->val >= 2 ? 1 : 0);
            spr_item(tier, g->x + cx, g->y + cy, 30.0f);
            continue;
        }
        const uint32_t col = g->val >= 5 ? 0xFFFF4F4F : (g->val >= 2 ? 0xFF4F9BFF : 0xFF40E040);
        glyph_at(g->x + cx, g->y + cy, 1, col, "\xE2\x97\x86");
    }

    // Alho: tres linhas concentricas douradas, com distorcao organica animada.
    // O efeito e desenhado atras do personagem e nao possui sprite no centro.
    for (int pi = 0; pi < MAX_PLAYERS; pi++) {
        const Player *p = &Pl[pi];
        if (!is_alive(p) || p->wl[3] <= 0)
            continue;

        const int level = p->wl[3] > MAX_WEAPON_LEVEL ? MAX_WEAPON_LEVEL : p->wl[3];
        const bool evolved = p->evolved[3] != 0;
        const float radius = area_of(p, 55.0f + (float)level * 10.0f + (evolved ? 18.0f : 0.0f));
        const float wobble = 2.2f + (float)level * 0.42f;
        const float ring_scale[3] = { 0.64f, 0.82f, 1.0f };

        for (int ring = 0; ring < 3; ring++) {
            for (int k = 0; k < 40; k++) {
                const int a = k * 128 / 40;
                const int wave_a = k * 3 + frames * (2 + ring) + ring * 17;
                const int wave_b = k * 5 - frames * (2 + ring) + 31;
                const float distortion = cos_t(wave_a) * wobble + sin_t(wave_b) * wobble * 0.42f;
                const float pulse = sin_t(frames * 2 + ring * 19) * 1.4f;
                const float r = radius * ring_scale[ring] + distortion + pulse;
                const float x = p->x + cx + cos_t(a + frames / 5 + ring * 3) * r;
                const float y = p->y + cy + sin_t(a + frames / 5 + ring * 3) * r;

                uint32_t color;
                if (evolved) {
                    // Evolucao: ouro envelhecido e brilho contido.
                    color = ring == 2 ? 0xBFAF852Fu : 0xA8D6A43Bu;
                } else if (level >= 7) {
                    // Penultimo e ultimo nivel ficam menos luminosos.
                    color = ring == 2 ? 0xC9E6B83Fu : 0xB8C99B32u;
                } else {
                    color = ring == 2 ? 0xEFFFCE45u : (ring == 1 ? 0xDDE9B83Bu : 0xBFD39A2Fu);
                }
                glyph_at(x, y, 1, color, ".");
            }
        }
    }

    // Inimigos
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const Enemy *e = &enemies[i];
        if (!e->alive)
            continue;
        const EnemyDef *d = &ENEMY_DEFS[e->type];
        if (e->type == 1 && spr.ready)
            spr_bat(e->x + cx, e->y + cy, frames / 3 + i, e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        else if (e->type == 2 && spr.ready && e->variant == 1) {
            const int t = nearest_player(e->x, e->y);
            spr_mummy(e->x + cx, e->y + cy, frames / 5 + i, t >= 0 && Pl[t].x < e->x,
                      e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        } else if (e->type == 2 && spr.ready) {
            const int t = nearest_player(e->x, e->y);
            spr_skeleton(e->x + cx, e->y + cy, frames / 5 + i, t >= 0 && Pl[t].x < e->x,
                         e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        } else if (e->type == 0 && spr.ready && e->variant == 0) {
            const int t = nearest_player(e->x, e->y);
            spr_zombie(e->x + cx, e->y + cy, frames / 5 + i, t >= 0 && Pl[t].x < e->x,
                       e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        } else if (e->type == 0 && spr.ready) {
            const int t = nearest_player(e->x, e->y);
            spr_vampire(e->x + cx, e->y + cy, frames / 5 + i, t >= 0 && Pl[t].x < e->x,
                        e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        } else if (e->type == 3 && spr.ready) {
            const int t = nearest_player(e->x, e->y);
            spr_ghost(e->x + cx, e->y + cy, frames / 6 + i, t >= 0 && Pl[t].x < e->x,
                      e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        } else if (e->type == 4 && spr.ready && e->variant == 0) {
            const int t = nearest_player(e->x, e->y);
            spr_mantichana(e->x + cx, e->y + cy, frames / 5 + i, t >= 0 && Pl[t].x < e->x,
                           e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        } else if (e->type == 4 && spr.ready && e->variant == 1) {
            const int t = nearest_player(e->x, e->y);
            spr_venus(e->x + cx, e->y + cy, frames / 5 + i, t >= 0 && Pl[t].x < e->x,
                      e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        } else if (e->type == 4 && spr.ready && e->variant == 2) {
            const int t = nearest_player(e->x, e->y);
            spr_mud(e->x + cx, e->y + cy, frames / 5 + i, t >= 0 && Pl[t].x < e->x,
                    e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        } else if (e->type == 4 && spr.ready && e->variant == 3) {
            const int t = nearest_player(e->x, e->y);
            spr_werewolf(e->x + cx, e->y + cy, frames / 5 + i, t >= 0 && Pl[t].x < e->x,
                         e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        } else if (e->type == 5 && spr.ready) {
            const int t = nearest_player(e->x, e->y);
            spr_reaper(e->x + cx, e->y + cy, frames / 5 + i, t >= 0 && Pl[t].x < e->x,
                       e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        } else if (e->type == 4 && spr.ready) {
            const int t = nearest_player(e->x, e->y);
            spr_werewolf(e->x + cx, e->y + cy, frames / 5 + i, t >= 0 && Pl[t].x < e->x,
                         e->flash > 0 ? 0xFFFFA0A0 : 0xFFFFFFFF);
        } else
            glyph_at(e->x + cx, e->y + cy, d->scale, e->flash > 0 ? 0xFFFFFFFF : d->color, d->glyph);
        if (e->type == 5) {
            const int cells = 20;
            const int filled = e->hp * cells / e->maxhp;
            draw_bar((int)W / 2 - cells * 5, 110, 1, cells, filled < 1 ? 1 : filled, 0xFFFF2A2A, 0xFF301010);
        }
    }

    // Tiros
    for (int i = 0; i < MAX_SHOTS; i++) {
        const Shot *s = &shots[i];
        if (!s->alive)
            continue;
        if (s->kind == 0)
            glyph_at(s->x + cx, s->y + cy, 1, 0xFF7FF0FF, "\xE2\x97\x8F");
        else if (s->kind == 2)
            glyph_at(s->x + cx, s->y + cy, 2, 0xFFFF7020, "\xE2\x97\x8F");
        else
            glyph_at(s->x + cx, s->y + cy, 1, 0xFFFFFFFF, "\xE2\x96\xAC");
    }

    // Livros de cada jogador
    for (int pi = 0; pi < MAX_PLAYERS; pi++) {
        const Player *p = &Pl[pi];
        if (!is_alive(p) || p->wl[2] <= 0)
            continue;
        const int lvl = p->wl[2];
        const int n = 1 + lvl / 2;
        const float radius = area_of(p, 70.0f + (float)lvl * 4.0f);
        for (int b = 0; b < n; b++) {
            const int a = (int)p->orbit + b * 128 / n;
            const float bsx = p->x + cx + cos_t(a) * radius;
            const float bsy = p->y + cy + sin_t(a) * radius;
            if (spr.ready) {
                // Animacao vai e volta (fechado -> abre -> fecha), cada livro defasado dos outros.
                const int period = 2 * (SPR_BIBLE_FRAMES - 1);
                const int ph = (frames / 4 + b * 7) % period;
                spr_bible(ph < SPR_BIBLE_FRAMES ? ph : period - ph, bsx, bsy, 80.0f);
            } else {
                glyph_at(bsx, bsy, 2, 0xFF4FA3FF, "\xE2\x96\xA0");
            }
        }
    }

    // Raios
    for (int i = 0; i < MAX_FLASH; i++) {
        if (flashes[i].timer <= 0)
            continue;
        for (int k = 0; k < 6; k++)
            glyph_at(flashes[i].x + cx, flashes[i].y + cy - (float)(k * 60), 3, 0xFFFFF27A, "|");
    }

    // Jogadores
    for (int pi = 0; pi < MAX_PLAYERS; pi++) {
        const Player *p = &Pl[pi];
        if (!p->active)
            continue;
        const float sx = p->x + cx;
        const float sy = p->y + cy;
        if (p->hp <= 0) {
            glyph_at(sx, sy, 3, 0xFF606070, "x");
            tx((int)sx - 10, (int)sy - 52, 1, 0xFF606070, PLAYER_TAG[pi]);
            continue;
        }
        // Marcador circular colorido para identificar cada heroi durante a batalha.
        for (int ring = 0; ring < 16; ring++) {
            const int a = ring * 128 / 16;
            glyph_at(sx + cos_t(a) * 25.0f, sy + 27.0f + sin_t(a) * 10.0f,
                     1, PLAYER_COLOR[pi], ".");
        }
        if (p->iframes <= 0 || (frames / 3) % 2 == 0) {
            if (spr.ready)
                spr_hero(sx, sy, p->hero, p->anim > 0 ? (p->anim / 6) % SPR_FRAMES : 0, p->face_left != 0, 0xFFFFFFFF);
            else
                draw_hero(sx, sy, PLAYER_COLOR[pi]);
        }
        if (coop)
            tx((int)sx - 10, (int)sy - 62, 1, PLAYER_COLOR[pi], PLAYER_TAG[pi]);
        const int cells = 6;
        const int filled = p->hp * cells / p->maxhp;
        draw_bar((int)sx - cells * 5, (int)sy + 44, 1, cells, filled, 0xFFE03030, 0xFF301010);
    }
}

// Inventario: linha de cima = armas, linha de baixo = passivas (6 slots cada) + painel LV/moedas/abates.
static void draw_inventory(const Player *p, float x, float y)
{
    char buf[32];
    spr_draw(0, SPR_HUD_Y, 398, 127, x, y, 398.0f, 127.0f, false, 0xFFFFFFFFu);
    spr_draw(400, SPR_HUD_Y, 128, 108, x + 398.0f, y + 10.0f, 128.0f, 108.0f, false, 0xFFFFFFFFu);
    int n = 0;
    for (int i = 0; i < NUM_WEAPONS && n < 6; i++) {
        if (p->wl[i] <= 0)
            continue;
        const float cx = x + 38.0f + 60.5f * (float)n, cy = y + 35.0f;
        spr_icon(i, cx - 23.0f, cy - 23.0f, 46.0f, 0xFFFFFFFFu);
        if (p->evolved[i]) snprintf(buf, sizeof buf, "EVO");
        else snprintf(buf, sizeof buf, "%d", p->wl[i]);
        tx((int)cx + 4, (int)cy + 12, 1, p->evolved[i] ? 0xFFFFD34E : 0xFFFFFFFF, buf);
        n++;
    }
    n = 0;
    for (int i = 0; i < NUM_PASSIVES && n < 6; i++) {
        if (p->pl[i] <= 0)
            continue;
        const float cx = x + 38.0f + 60.5f * (float)n, cy = y + 92.0f;
        spr_icon(8 + i, cx - 23.0f, cy - 23.0f, 46.0f, 0xFFFFFFFFu);
        snprintf(buf, sizeof buf, "%d", p->pl[i]);
        tx((int)cx + 12, (int)cy + 12, 1, 0xFFFFFFFF, buf);
        n++;
    }
    snprintf(buf, sizeof buf, "LV %d", p->level);
    tx((int)(x + 398.0f + 16.0f), (int)(y + 10.0f + 9.0f), 2, 0xFFFFFFFF, buf);
    snprintf(buf, sizeof buf, "%d", p->coins);
    tx((int)(x + 398.0f + 58.0f), (int)(y + 10.0f + 46.0f), 2, 0xFFFFD34E, buf);
    snprintf(buf, sizeof buf, "%d", kills);
    tx((int)(x + 398.0f + 58.0f), (int)(y + 10.0f + 80.0f), 2, 0xFFFFFFFF, buf);
}
static void draw_hud_inventories(float y_top)
{
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (!Pl[i].active)
            continue;
        const float x = (i & 1) ? (float)W - (float)HUD_W - 12.0f : 12.0f;
        const float y = y_top + (float)(i / 2) * ((float)HUD_H + 4.0f);
        draw_inventory(&Pl[i], x, y);
    }
}
static void draw_hud_solo(const Player *p)
{
    char buf[200];
    const int cells = (int)W / 10;
    const int need = xp_needed(p->level);
    draw_bar(0, 0, 1, cells, p->xp * cells / need, 0xFF3F7FFF, 0xFF16162A);

    if (spr.ready)
        snprintf(buf, sizeof buf, "Vida %d/%d", p->hp, p->maxhp);
    else
        snprintf(buf, sizeof buf, "Nível %d   Vida %d/%d", p->level, p->hp, p->maxhp);
    tx(10, spr.ready ? 24 + HUD_H : 26, 2, 0xFFFFFFFF, buf);

    if (spr.ready)
        return; // com sprites, o inventario (draw_inventory) mostra armas e passivas
    int n = 0;
    buf[0] = 0;
    for (int i = 0; i < NUM_WEAPONS; i++)
        if (p->wl[i] > 0 && n < 150)
            n += snprintf(buf + n, sizeof buf - (size_t)n, "%s %d   ", WEAPON_SHORT[i], p->wl[i]);
    tx(10, 70, 2, 0xFF9FD0FF, buf);

    n = 0;
    buf[0] = 0;
    for (int i = 0; i < NUM_WEAPONS; i++)
        if (p->evolved[i] && n < 150)
            n += snprintf(buf + n, sizeof buf - (size_t)n, "%s EVO   ", WEAPON_SHORT[i]);
    for (int i = 0; i < NUM_PASSIVES; i++)
        if (p->pl[i] > 0 && n < 150)
            n += snprintf(buf + n, sizeof buf - (size_t)n, "%s %d   ", PASSIVE_SHORT[i], p->pl[i]);
    tx(10, 108, 2, 0xFFB0E0A0, buf);
}

// Um bloco por jogador, em quatro colunas na parte de baixo da tela.
static void draw_hud_panel(int x, int y, int w, int h)
{
    // Moldura dourada e interior azul-marinho no estilo da interface do lobby.
    if (!spr.ready)
        return;
    spr_rect((float)x, (float)y, (float)w, (float)h, 0xFFB87520);
    spr_rect((float)x + 3.0f, (float)y + 3.0f, (float)w - 6.0f, (float)h - 6.0f, 0xFFFFD65A);
    spr_rect((float)x + 7.0f, (float)y + 7.0f, (float)w - 14.0f, (float)h - 14.0f, 0xFF111A43);
}

static void draw_hud_coop(void)
{
    char buf[200];
    const int active = count_active();
    const bool two_sides = active <= 2;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        const Player *p = &Pl[i];
        if (!p->active)
            continue;
        int x0, panel_w;
        if (two_sides) {
            panel_w = 310;
            x0 = (i == 0) ? 18 : (int)W - panel_w - 18;
        } else {
            panel_w = (int)W / 4 - 14;
            x0 = i * ((int)W / 4) + 7;
        }
        const int y0 = (int)H - 112;
        const uint32_t col = PLAYER_COLOR[i];
        draw_hud_panel(x0, y0, panel_w, 98);
        if (spr.ready)
            spr_portrait((float)x0 + 12.0f, (float)y0 + 10.0f, p->hero, 72.0f, 0xFFFFFFFF);
        if (p->hp <= 0) {
            snprintf(buf, sizeof buf, "%s CAÍDO", PLAYER_TAG[i]);
            tx(x0 + 92, y0 + 26, 2, 0xFFAAAAAA, buf);
            tx(x0 + 92, y0 + 56, 1, 0xFFFFD65A, "Aguarde um Frango");
            continue;
        }
        snprintf(buf, sizeof buf, "%s  Nv.%d", PLAYER_TAG[i], p->level);
        tx(x0 + 92, y0 + 13, 2, col, buf);
        snprintf(buf, sizeof buf, "%d / %d", p->hp, p->maxhp);
        tx(x0 + 92, y0 + 39, 2, 0xFFFFFFFF, buf);
        draw_bar(x0 + 92, y0 + 62, 1, two_sides ? 20 : 11,
                 p->hp * (two_sides ? 20 : 11) / p->maxhp, 0xFFE33A42, 0xFF49202B);
        const int need = xp_needed(p->level);
        tx(x0 + 92, y0 + 78, 1, 0xFFFFD65A, "EXP");
        draw_bar(x0 + 132, y0 + 78, 1, two_sides ? 15 : 7,
                 p->xp * (two_sides ? 15 : 7) / need, col, 0xFF252B48);
    }
}

static void draw_hud(void)
{
    char buf[200];
    const int secs = frames / 60;
    snprintf(buf, sizeof buf, "%02d:%02d", secs / 60, secs % 60);
    tx_center(24, 3, 0xFFFFFFFF, buf);

    if (!spr.ready) {
        snprintf(buf, sizeof buf, "Abates: %d", kills);
        tx_right(26, 2, 0xFFFFD23F, buf);
    }

    if (spr.ready)
        draw_hud_inventories(count_active() > 1 ? 10.0f : 22.0f);

    if (count_active() > 1) {
        draw_hud_coop();
    } else {
        for (int i = 0; i < MAX_PLAYERS; i++)
            if (Pl[i].active)
                draw_hud_solo(&Pl[i]);
    }

    if (boss_spawned && frames < BOSS_TIME + 600)
        tx_center(160, 4, 0xFFFF4040, "A MORTE CHEGOU!");

    if (save_toast > 0 || (state == ST_PAUSE && !save_fail))
        tx_right((int)H - 40, 2, save_fail ? 0xFFFF6060 : 0xFFB0FFB0, save_fail ? "Falha ao salvar" : "Jogo salvo");
}

static void draw_levelup(void)
{
    char buf[120];
    const Player *p = &Pl[lu_player];
    draw_dim(0xB0000000);
    if (count_active() > 1) {
        snprintf(buf, sizeof buf, "NÍVEL! %s", PLAYER_TAG[lu_player]);
        tx_center(70, 6, PLAYER_COLOR[lu_player], buf);
    } else {
        tx_center(70, 6, 0xFFFFD23F, "NÍVEL!");
    }
    const int panel_cols = 14;
    char panel[64];
    int pn = 0;
    for (int i = 0; i < panel_cols; i++) {
        memcpy(panel + pn, G_FULL, 3);
        pn += 3;
    }
    panel[pn] = 0;
    const int px = ((int)W - panel_cols * 60) / 2;
    for (int k = 0; k < opt_n; k++) {
        const int y0 = 190 + k * 130;
        const bool sel = k == opt_sel;
        tx(px, y0, 6, sel ? 0xFF3050B0 : 0xFF1C1C34, panel);
        const char *name;
        if (opt_kind[k] == 0)
            name = WEAPON_NAME[opt_idx[k]];
        else if (opt_kind[k] == 1)
            name = PASSIVE_NAME[opt_idx[k]];
        else
            name = "Frango";
        {
            const int icon = opt_kind[k] == 0 ? opt_idx[k] : (opt_kind[k] == 1 ? 8 + opt_idx[k] : 19);
            spr_icon(icon, (float)(px + 14), (float)(y0 + 10), 80.0f, sel ? 0xFFFFFFFFu : 0xFFB4B4B4u);
        }
        tx(px + 110, y0 + 6, 3, sel ? 0xFFFFFFFF : 0xFFB0B0C8, name);
        if (opt_kind[k] == 0) {
            const int lvl = p->wl[opt_idx[k]];
            if (lvl == 0)
                snprintf(buf, sizeof buf, "NOVO: %s", WEAPON_DESC[opt_idx[k]]);
            else
                snprintf(buf, sizeof buf, "Nível %d > %d", lvl, lvl + 1);
        } else if (opt_kind[k] == 1) {
            snprintf(buf, sizeof buf, "%s (nível %d)", PASSIVE_DESC[opt_idx[k]], p->pl[opt_idx[k]] + 1);
        } else {
            snprintf(buf, sizeof buf, "Recupera 30 de vida");
        }
        tx(px + 110, y0 + 70, 2, sel ? 0xFFFFE98A : 0xFF8A8AA0, buf);
    }
    if (frames < 10 * 3600)
        tx_center((int)H - 78, 2, 0xFFFFD34E, "Evoluções liberadas após 10 minutos");
    else
        tx_center((int)H - 78, 2, 0xFFFFD34E, "Arma nível 8 + passivo compatível + baú");
    tx_center((int)H - 50, 2, 0xFFA0A0B8, "Direcional: escolher   A: confirmar");
}

static void render_title(void)
{
    // Selecao em grade com os 12 retratos originais do atlas do jogo.
    char buf[120];
    const float sx = (float)W / 1280.0f;
    const float sy = (float)H / 720.0f;
    draw_dim(0xD0000000u);
    spr_rect(28.0f*sx, 18.0f*sy, 1224.0f*sx, 684.0f*sy, 0xFF8A4A16u);
    spr_rect(33.0f*sx, 23.0f*sy, 1214.0f*sx, 674.0f*sy, 0xFFFFD45Au);
    spr_rect(40.0f*sx, 30.0f*sy, 1200.0f*sx, 660.0f*sy, 0xFF10152Fu);

    tx_center(62, 6, 0xFFFFD23F, "ESCOLHA SEU PERSONAGEM");
    tx_center(112, 2, 0xFFFFFFFFu, "12 herois disponiveis  |  Use o direcional para escolher");

    for (int hero = 0; hero < NUM_HEROES; hero++) {
        const int col = hero % 6;
        const int row = hero / 6;
        const float x = (52.0f + (float)col * 198.0f) * sx;
        const float y = (145.0f + (float)row * 228.0f) * sy;
        const float cw = 184.0f * sx;
        const float ch = 210.0f * sy;
        uint32_t border = 0xFF39415Fu;
        uint32_t fill = 0xFF202744u;
        int owner = -1;
        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (pad_on[i] && hero_pick[i] == hero) {
                owner = i;
                border = PLAYER_COLOR[i];
                fill = joined[i] ? 0xFF35466Bu : 0xFF293452u;
                break;
            }
        }
        spr_rect(x, y, cw, ch, border);
        spr_rect(x + 3.0f*sx, y + 3.0f*sy, cw - 6.0f*sx, ch - 6.0f*sy, fill);
        spr_rect(x + 8.0f*sx, y + 8.0f*sy, cw - 16.0f*sx, 3.0f*sy,
                 owner >= 0 ? PLAYER_COLOR[owner] : 0xFF596486u);

        // Retrato oficial do personagem no sprites.raw, sem imagens externas.
        spr_portrait(x + (cw - 104.0f*sx) / 2.0f, y + 24.0f*sy,
                     hero, 104.0f*sx, 0xFFFFFFFFu);

        snprintf(buf, sizeof buf, "%s", HERO_NAME[hero]);
        tx_center_at((int)(x + cw/2.0f), (int)(y + 150.0f*sy), 2,
                     owner >= 0 ? 0xFFFFFFFFu : 0xFFD0D5E8u, buf);
        if (owner >= 0) {
            snprintf(buf, sizeof buf, "%s%s", PLAYER_TAG[owner], joined[owner] ? "  PRONTO" : "  ESCOLHENDO");
            tx_center_at((int)(x + cw/2.0f), (int)(y + 181.0f*sy), 1,
                         PLAYER_COLOR[owner], buf);
        } else {
            tx_center_at((int)(x + cw/2.0f), (int)(y + 181.0f*sy), 1,
                         0xFF7E89A8u, "DISPONIVEL");
        }
    }

    tx_center(612, 2, 0xFFFFD65Au, "J1: direcional escolhe  |  A: confirmar  |  START: iniciar");
    tx_center(646, 2, 0xFFAAB4D0u, "Outros controles: A para entrar  |  B para sair  |  B no J1 para voltar");
    if (save_valid)
        tx_center(680, 2, 0xFFB0FFB0u, "Y: continuar o jogo salvo");
}

static void draw_menu_button(float x, float y, float w, float h, const char *label, bool selected)
{
    const uint32_t pulse = ((frames / 15) % 2 == 0) ? 0xFFFFE98Au : 0xFFFFFFFFu;
    spr_rect(x, y, w, h, 0xFF172B91u);
    spr_rect(x, y, w, 5, 0xFFFFC34Au);
    spr_rect(x, y + h - 5, w, 5, 0xFF9B4A16u);
    spr_rect(x, y, 5, h, 0xFFFFC34Au);
    spr_rect(x + w - 5, y, 5, h, 0xFFFFC34Au);
    if (selected) {
        spr_rect(x - 5, y - 5, w + 10, 3, pulse);
        spr_rect(x - 5, y + h + 2, w + 10, 3, pulse);
        spr_rect(x - 5, y - 5, 3, h + 10, pulse);
        spr_rect(x + w + 2, y - 5, 3, h + 10, pulse);
    }
    tx_center_at((int)(x + w / 2), (int)(y + h / 2 - 12), 3, 0xFFFFFFFFu, label);
}

static void render_menu(void)
{
    spr_draw_in(&ttl.tex, TITLE_W, TITLE_H, 0, 0, 1280, 720, 0.0f, 0.0f, (float)W, (float)H, false, 0xFFFFFFFF);
    // Botao ONLINE adicional; os botoes originais continuam no fundo.
    const float sx = (float)W / 1280.0f;
    const float sy = (float)H / 720.0f;
    draw_menu_button(850.0f * sx, 410.0f * sy, 270.0f * sx, 68.0f * sy,
                     "ONLINE", menu_sel == 1);
    if (save_valid)
        draw_menu_button(850.0f * sx, 495.0f * sy, 270.0f * sx, 68.0f * sy,
                         "CONTINUAR", menu_sel == 5);
    // Realce os botoes originais que ja estao desenhados na imagem de fundo.
    {
        static const int BX[5] = { 465, 0, 510, 510, 510 };
        static const int BY[5] = { 295, 0, 417, 503, 588 };
        static const int BW[5] = { 350, 0, 260, 260, 260 };
        static const int BH[5] = { 92, 0, 64, 64, 64 };
        if (menu_sel != 1 && menu_sel < 5) {
            const float x = BX[menu_sel] * sx, y = BY[menu_sel] * sy;
            const float w = BW[menu_sel] * sx, h = BH[menu_sel] * sy;
            const uint32_t pulse = ((frames / 15) % 2 == 0) ? 0xFFFFE98Au : 0xFFFFFFFFu;
            spr_rect(x - 6, y - 6, w + 12, 4, pulse);
            spr_rect(x - 6, y + h + 2, w + 12, 4, pulse);
            spr_rect(x - 6, y - 6, 4, h + 12, pulse);
            spr_rect(x + w + 2, y - 6, 4, h + 12, pulse);
        }
    }
    if (menu_msg > 0)
        tx_center(660, 3, 0xFFFFE98A, "Em breve!");
    else
        tx_center(680, 2, 0xFFE0C0C0, "Direcional: escolher   A: confirmar");
}

static void render_online(void)
{
    const float sx = (float)W / 1280.0f;
    const float sy = (float)H / 720.0f;
    char buf[128];
    spr_draw_in(&ttl.tex, TITLE_W, TITLE_H, 0, 0, 1280, 720, 0.0f, 0.0f, (float)W, (float)H, false, 0xFFFFFFFF);
    spr_rect(0, 0, (float)W, (float)H, 0xA0000000u);
    spr_rect(300.0f * sx, 34.0f * sy, 680.0f * sx, 100.0f * sy, 0xFF101A48u);
    spr_rect(300.0f * sx, 34.0f * sy, 680.0f * sx, 6.0f * sy, 0xFFFFC34Au);
    tx_center(58, 5, 0xFFFFFFFFu, "ONLINE");
    if (online_page == 0) {
        draw_menu_button(340.0f * sx, 230.0f * sy, 600.0f * sx, 105.0f * sy, "ENTRAR NA SALA", online_sel == 0);
        draw_menu_button(340.0f * sx, 375.0f * sy, 600.0f * sx, 105.0f * sy, "CRIAR SALA", online_sel == 1);
        draw_menu_button(500.0f * sx, 560.0f * sy, 280.0f * sx, 72.0f * sy, "SAIR", online_sel == 2);
        tx_center(680, 2, 0xFFE0C0C0u, "A: selecionar   B: voltar");
    } else if (online_page == 2) {
        tx_center(230, 3, 0xFFFFFFFFu, "DIGITE O CODIGO DA SALA");
        for (int i = 0; i < 6; i++) {
            snprintf(buf, sizeof buf, "%d", online_digits[i]);
            tx_center_at((int)(W / 2 - 150 * sx + i * 60 * sx), (int)(340 * sy), 6,
                         i == online_digit_pos ? 0xFFFFE98Au : 0xFFFFFFFFu, buf);
        }
        tx_center(470, 2, 0xFFE0C0C0u, "CIMA/BAIXO: alterar   ESQUERDA/DIREITA: escolher");
        tx_center(520, 2, 0xFFE0C0C0u, "A: conectar   B: voltar");
    } else {
        snprintf(buf, sizeof buf, "CODIGO DA SALA: %06u", (unsigned)online_code);
        tx_center(230, 4, 0xFFFFE98Au, buf);
        if (online_page == 3) {
            const int other = rede_sou_host() ? 2 : 1;
            tx_center(300, 3, 0xFF7FF0FFu, "CONECTADO! ESCOLHA SEU PERSONAGEM");
            const float size = 150.0f * sy;
            spr_portrait((float)W / 2.0f - size / 2.0f, 345.0f * sy, lobby_hero, size, 0xFFFFFFFFu);
            if (lobby_ready)
                snprintf(buf, sizeof buf, "%s", HERO_NAME[lobby_hero]);
            else
                snprintf(buf, sizeof buf, "<  %s  >", HERO_NAME[lobby_hero]);
            tx_center(505, 3, 0xFFFFE98Au, buf);
            if (lobby_ready)
                tx_center(550, 2, 0xFF7FF0FFu, "VOCE ESTA PRONTO");
            else
                tx_center(550, 2, 0xFFFFFFFFu, "ESQUERDA/DIREITA: trocar   A: PRONTO");
            if (peer_ready && peer_hero >= 0)
                snprintf(buf, sizeof buf, "J%d: PRONTO (%s)", other, HERO_NAME[peer_hero]);
            else
                snprintf(buf, sizeof buf, "J%d: escolhendo...", other);
            tx_center(590, 2, peer_ready ? 0xFF7FF0FFu : 0xFFE0C0C0u, buf);
            if (lobby_bad)
                tx_center(625, 2, 0xFFFF7777u, "RESOLUCOES DIFERENTES: nao da para jogar junto.");
            tx_center(680, 2, 0xFFE0C0C0u, "B: sair da sala");
        } else {
            tx_center(340, 3, 0xFFFFFFFFu, "CONECTANDO...");
            tx_center(410, 2, 0xFFE0C0C0u, "Aguarde o outro jogador entrar.");
            tx_center(470, 2, 0xFFE0C0C0u, "B: cancelar");
        }
    }
    if (online_msg > 0 || rede_estado() == R_ERRO) {
        snprintf(buf, sizeof buf, "%s", online_err_text());
        tx_center(online_page == 3 ? 150 : 645, 2, 0xFFFF7777u, buf);
    }
}

static void render_map_overlay(void)
{
    if (map_ready)
        spr_draw_in(&map_tex, MAP_W, MAP_H, 0, 0, MAP_W, MAP_H, 0.0f, 0.0f, (float)W, (float)H, false, 0xFFFFFFFFu);
    else { draw_dim(0xE0000000u); tx_center((int)H/2, 3, 0xFFFFFFFFu, "MAPA NAO CARREGADO"); }
    // Marcador aproximado da posicao do grupo no mapa completo.
    const float px = ((cam_x + MAP_WORLD_W * 0.5f) / MAP_WORLD_W) * (float)W;
    const float py = ((cam_y + MAP_WORLD_H * 0.5f) / MAP_WORLD_H) * (float)H;
    spr_rect(px - 7.0f, py - 7.0f, 14.0f, 14.0f, 0xFFFF3030u);
    tx_center(24, 2, 0xFFFFFFFFu, "MAD FOREST - MAPA COMPLETO");
    tx_center((int)H - 34, 2, 0xFFFFFFFFu, "BACK: VOLTAR AO JOGO");
}

static void render(void)
{
    char buf[120];
    if (state == ST_MENU) {
        render_menu();
        return;
    }
    if (state == ST_ONLINE) {
        render_online();
        return;
    }
    if (state == ST_TITLE) {
        render_title();
        return;
    }
    if (state == ST_PLAY && map_open) { render_map_overlay(); return; }
    draw_world();
    draw_hud();
    if (state == ST_LEVELUP) {
        draw_levelup();
    } else if (state == ST_PAUSE) {
        const float sx = (float)W / 1280.0f;
        const float sy = (float)H / 720.0f;
        draw_dim(0x90000000u);
        // Painel ornamentado sobre o quadro real da partida.
        spr_rect(350.0f*sx, 112.0f*sy, 580.0f*sx, 496.0f*sy, 0xFF8A4A16u);
        spr_rect(355.0f*sx, 117.0f*sy, 570.0f*sx, 486.0f*sy, 0xFFFFD45Au);
        spr_rect(363.0f*sx, 125.0f*sy, 554.0f*sx, 470.0f*sy, 0xF00D1020u);
        spr_rect(382.0f*sx, 145.0f*sy, 516.0f*sx, 4.0f*sy, 0xFFFFD45Au);
        tx_center(158, 5, 0xFFFFE58Au, pause_settings ? "CONFIGURACOES" : "PAUSADO");
        if (pause_settings) {
            tx_center(290, 3, 0xFFFFFFFFu, "CONTROLES");
            tx_center(355, 2, 0xFFFFD98Au, "DIRECIONAL / ANALOGICO: mover");
            tx_center(405, 2, 0xFFFFD98Au, "A: selecionar   B: voltar");
            tx_center(510, 2, 0xFFE5D6B8u, "START ou B: retornar");
        } else {
            draw_menu_button(430.0f*sx, 238.0f*sy, 420.0f*sx, 72.0f*sy, "CONTINUAR", pause_sel == 0);
            draw_menu_button(430.0f*sx, 337.0f*sy, 420.0f*sx, 72.0f*sy, "CONFIGURACOES", pause_sel == 1);
            draw_menu_button(430.0f*sx, 436.0f*sy, 420.0f*sx, 72.0f*sy, "SAIR", pause_sel == 2);
            tx_center(555, 2, 0xFFE5D6B8u, "DIRECIONAL: mover   A: selecionar");
            tx_center(590, 2, 0xFFE5D6B8u, "B / START: continuar");
        }
    } else if (state == ST_OVER || state == ST_WIN) {
        const int secs = frames / 60;
        draw_dim(0xB0000000);
        if (state == ST_WIN)
            tx_center(110, 8, 0xFFFFD23F, "VITÓRIA!");
        else
            tx_center(110, 7, 0xFFFF4040, count_active() > 1 ? "VOCÊS MORRERAM" : "VOCÊ MORREU");
        snprintf(buf, sizeof buf, "Tempo: %02d:%02d   Abates: %d", secs / 60, secs % 60, kills);
        tx_center(270, 3, 0xFFFFFFFF, buf);
        int line = 0;
        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (!Pl[i].active)
                continue;
            snprintf(buf, sizeof buf, "%s  Nível %d", PLAYER_TAG[i], Pl[i].level);
            tx_center(340 + line * 40, 3, PLAYER_COLOR[i], buf);
            line++;
        }
        tx_center(540, 3, 0xFF7FF0FF, "A: jogar de novo   START: menu");
    }
    if (net_on) {
        snprintf(buf, sizeof buf, "ONLINE - VOCE E O J%d", net_slot + 1);
        tx(12, (int)H - 22, 1, 0xFF9FE8FFu, buf);
        if (net_stall > 20)
            tx_center(90, 3, 0xFFFFE070u, "AGUARDANDO O OUTRO JOGADOR...");
        if (rede_entrada_desync())
            tx_center(130, 2, 0xFFFF6060u, "ATENCAO: AS DUAS PARTIDAS FICARAM DIFERENTES");
    }
}

// ---------------------------------------------------------------- loop principal

static uint32_t clear_color(void)
{
    if (state == ST_MENU)
        return 0xFF000000u;
    return state == ST_TITLE ? 0xFF1A0508u : 0xFF1F5A28u;
}

static void run(void)
{
    uint32_t prev[MAX_PLAYERS] = { 0 };
    uint32_t last_result[MAX_PLAYERS];
    for (int i = 0; i < MAX_PLAYERS; i++)
        last_result[i] = ERROR_SUCCESS;

    reset_game();
    for (;;) {
        Pad pads[MAX_PLAYERS];
        bool quit = false;
        for (int i = 0; i < MAX_PLAYERS; i++) {
            INPUT_STATE input = { 0 };
            const uint32_t result = XamInputGetState((uint32_t)i, 0, &input);
            if (result != last_result[i])
                xsdk_log_write("survivors: controle %d: XamInputGetState returned 0x%08X", i + 1, (unsigned)result);
            last_result[i] = result;
            if (result != ERROR_SUCCESS)
                input = (INPUT_STATE){ 0 };

            const INPUT_GAMEPAD *g = &input.gamepad;
            Pad *pd = &pads[i];
            pd->connected = result == ERROR_SUCCESS;
            pd->raw = g->buttons;
            pd->lx = g->thumb_lx;
            pd->ly = g->thumb_ly;
            // O analogico tambem navega nos menus.
            uint32_t buttons = g->buttons;
            if (g->thumb_ly > 16000)
                buttons |= BTN_UP;
            if (g->thumb_ly < -16000)
                buttons |= BTN_DOWN;
            if (g->thumb_lx > 16000)
                buttons |= BTN_RIGHT;
            if (g->thumb_lx < -16000)
                buttons |= BTN_LEFT;
            pd->buttons = buttons;
            pd->pressed = buttons & ~prev[i];
            prev[i] = buttons;
            pad_on[i] = pd->connected;
        }
        // BACK sai: o do controle 1, ou o de qualquer um se o 1 nao esta ligado.
        if (pads[0].connected) {
            quit = (pads[0].raw & INPUT_GAMEPAD_BACK) != 0;
        } else {
            for (int i = 1; i < MAX_PLAYERS; i++)
                if (pads[i].connected && (pads[i].raw & INPUT_GAMEPAD_BACK))
                    quit = true;
        }
        if (quit) {
            if (state == ST_PLAY || state == ST_LEVELUP || state == ST_PAUSE)
                save_game();
            break;
        }

        if (net_on)
            net_tick(pads);
        else
            step(pads);
        if (want_quit)
            break;

        uint32_t address;
        const NTSTATUS status = xsdk_present_begin(&address, BEGIN_TIMEOUT_MS);
        if (!NT_SUCCESS(status)) {
            xsdk_log_write("survivors: xsdk_present_begin failed: 0x%08X", (unsigned)status);
            break;
        }
        (void)xsdk_gpu_set_target(W, H);
        render();
        xsdk_gpu_resolve(address, W, H, clear_color());
        xsdk_present_end();
    }
}

int main(void)
{
    xsdk_log_write("survivors: iniciando");

    const NTSTATUS splash = xsdk_splash_show(SPLASH_MS);
    if (!NT_SUCCESS(splash))
        xsdk_log_write("survivors: xsdk_splash_show failed: 0x%08X", (unsigned)splash);

    NTSTATUS status = xsdk_gpu_open();
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("survivors: xsdk_gpu_open failed: 0x%08X", (unsigned)status);
        return 1;
    }

    uint32_t width = 0;
    uint32_t height = 0;
    status = xsdk_present_open(XSDK_DISPLAY_720P, BUFFERS, SWAP_INTERVAL, &width, &height);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("survivors: xsdk_present_open failed: 0x%08X", (unsigned)status);
        return 1;
    }
    W = width;
    H = height;
    xsdk_log_write("survivors: a tela e %ux%u", (unsigned)width, (unsigned)height);

    (void)xsdk_text_open();
    (void)sprites_open();
    (void)map_open_texture();
    title_open();
    (void)save_read();
    if (!ttl.ready)
        state = ST_TITLE;

    HANDLE feeder = 0;
    HANDLE loader = 0;
    music_start(&feeder, &loader);

    run();

    music_stop(feeder, loader);
    (void)xsdk_gpu_wait(xsdk_gpu_fence(), 1000);
    title_close();
    map_close_texture();
    sprites_close();
    (void)xsdk_text_close();

    xsdk_present_close();
    status = xsdk_gpu_close();
    if (!NT_SUCCESS(status))
        xsdk_log_write("survivors: xsdk_gpu_close failed: 0x%08X", (unsigned)status);
    xsdk_log_write("survivors: fim");
    return 0;
}

// Survivors 360: jogo no estilo Vampire Survivors para Xbox 360 (xsdk).
// Tudo e desenhado com o texto do xsdk (xsdk_text_draw): cada inimigo, gema e tiro e um glifo colorido.
// Coop local de 1 a 4 jogadores (um por controle). Musica de fundo tocada de game:/music.raw.
// Controles: analogico esquerdo ou direcional move, A confirma/entra, START pausa/comeca, BACK sai.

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
#include "xsdk/splash.h"
#include "xsdk/text.h"
#include "xsdk/thread.h"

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
#define BTN_CONFIRM 0x1000u
#define BTN_B 0x2000u

#define MAX_PLAYERS 4
#define MUSIC_PATH "game:/music.raw"
#define MUSIC_VOLUME 0.45f

#define MAX_ENEMIES 320
#define MAX_GEMS 220
#define MAX_SHOTS 96
#define MAX_FLASH 16
#define NUM_WEAPONS 5
#define NUM_PASSIVES 6
#define MAX_WEAPON_LEVEL 6
#define MAX_PASSIVE_LEVEL 5
#define BOSS_TIME (30 * 60 * 60)

#define G_FULL "\xE2\x96\x88"
#define G_SHADE "\xE2\x96\x91"

typedef enum { ST_TITLE, ST_PLAY, ST_LEVELUP, ST_PAUSE, ST_OVER, ST_WIN } State;

typedef struct {
    float x, y;
    int hp, maxhp;
    uint8_t type, flash, orb_cd, alive;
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
    { "\xE2\x97\x8F", 2, 0xFF6BCB4E, 6, 0.85f, 6, 1, 12.0f },      // 0 Zumbi
    { "\xE2\x96\xB2", 2, 0xFFD94FD9, 3, 1.80f, 4, 1, 10.0f },      // 1 Morcego
    { "\xE2\x96\xA0", 2, 0xFFEDEDED, 16, 1.10f, 8, 2, 12.0f },     // 2 Esqueleto
    { "\xE2\x97\x86", 3, 0xFF6FE3FF, 32, 1.30f, 10, 3, 15.0f },    // 3 Fantasma
    { "\xE2\x97\x8F", 5, 0xFFFF9B2E, 260, 0.80f, 20, 20, 28.0f },  // 4 Brutamontes
    { "\xE2\x97\x8F", 9, 0xFFFF2A2A, 5000, 1.00f, 30, 100, 52.0f }, // 5 A Morte (chefe)
};

static const char *const WEAPON_NAME[NUM_WEAPONS] = { "Varinha Mágica", "Facas", "Livro Sagrado", "Alho", "Relâmpago" };
static const char *const WEAPON_SHORT[NUM_WEAPONS] = { "Varinha", "Faca", "Livro", "Alho", "Raio" };
static const char *const WEAPON_DESC[NUM_WEAPONS] = {
    "Dispara no inimigo mais próximo",
    "Arremessa na direção em que você anda",
    "Livros giram ao seu redor",
    "Aura que fere e afasta os inimigos",
    "Raios caem em inimigos aleatórios",
};
static const char *const PASSIVE_NAME[NUM_PASSIVES] = { "Força", "Asas", "Ímã", "Coração", "Tomo", "Regeneração" };
static const char *const PASSIVE_SHORT[NUM_PASSIVES] = { "Força", "Veloc", "Ímã", "Vida", "Recarga", "Regen" };
static const char *const PASSIVE_DESC[NUM_PASSIVES] = {
    "+10% de dano",
    "+8% de velocidade",
    "Atrai gemas de mais longe",
    "+15 de vida máxima",
    "-7% de recarga das armas",
    "Recupera vida aos poucos",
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
static State state = ST_TITLE;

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
    int cd[NUM_WEAPONS];
    float orbit;
    int pending;
    uint8_t active;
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
static int lu_player;

static const uint32_t PLAYER_COLOR[MAX_PLAYERS] = { 0xFFFFD23F, 0xFF4FC3FF, 0xFF6BE86B, 0xFFFF6BD6 };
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
        cam_x = sx / (float)n;
        cam_y = sy / (float)n;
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
    return base * (100 + 10 * p->pl[0]) / 100;
}

static int cd_of(const Player *p, int base)
{
    return base * (100 - 7 * p->pl[4]) / 100;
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
    memset(enemies, 0, sizeof enemies);
    memset(shots, 0, sizeof shots);
    memset(gems, 0, sizeof gems);
    memset(flashes, 0, sizeof flashes);
    memset(Pl, 0, sizeof Pl);
    bool any = false;
    for (int i = 0; i < MAX_PLAYERS; i++)
        any = any || joined[i];
    if (!any)
        joined[0] = true;
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (joined[i])
            new_player(&Pl[i], ((float)i - 1.5f) * 40.0f, 0.0f);
    kills = 0;
    frames = 0;
    spawn_timer = 30;
    boss_spawned = false;
    spawn_radius = fsqrt((float)W * (float)W / 4.0f + (float)H * (float)H / 4.0f) + 60.0f;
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
    drop_gem(e->x, e->y, d->xp, 0, who);
    if (e->type == 4 && rnd(100) < 40)
        drop_gem(e->x + 14.0f, e->y, 0, 1, who);
    else if (e->type < 4 && rnd(100) < 1)
        drop_gem(e->x + 10.0f, e->y, 0, 1, who);
    if (e->type == 5)
        state = ST_WIN;
}

static void damage_enemy(int i, int dmg)
{
    Enemy *e = &enemies[i];
    e->hp -= dmg;
    e->flash = 3;
    if (e->hp <= 0)
        kill_enemy(i);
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
        const float radius = 70.0f + (float)lvl * 4.0f;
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
        const float radius = 55.0f + (float)lvl * 10.0f;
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
        if (dist2 > 1500.0f * 1500.0f && e->type < 4) {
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
    for (int i = 0; i < NUM_WEAPONS; i++) {
        if (p->wl[i] < MAX_WEAPON_LEVEL) {
            cand[count][0] = 0;
            cand[count][1] = i;
            count++;
        }
    }
    for (int i = 0; i < NUM_PASSIVES; i++) {
        if (p->pl[i] < MAX_PASSIVE_LEVEL) {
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
            p->fx = mx;
            p->fy = my;
            normalize(&p->fx, &p->fy);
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

    // Surgimento de inimigos
    const int minute = frames / 3600;
    const int np = count_active();
    if (--spawn_timer <= 0) {
        int interval = 34 - minute;
        if (interval < 7)
            interval = 7;
        spawn_timer = interval;
        const int n = (1 + minute / 3) + (np > 1 ? (np - 1) * (1 + minute / 6) : 0);
        for (int k = 0; k < n; k++)
            spawn_enemy(pick_type(minute));
    }
    if (minute >= 2 && frames % 5400 == 0) {
        const int n = (1 + minute / 6) * (np > 2 ? 2 : 1);
        for (int k = 0; k < n; k++)
            spawn_enemy(4);
    }
    if (!boss_spawned && frames >= BOSS_TIME) {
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

static void step(const Pad *pads)
{
    switch (state) {
    case ST_TITLE: {
        bool start = false;
        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (!pads[i].connected)
                continue;
            if (pads[i].pressed & BTN_CONFIRM)
                joined[i] = true;
            if ((pads[i].pressed & BTN_B) && i > 0)
                joined[i] = false;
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
        if (any_pressed(pads, BTN_START)) {
            state = ST_PAUSE;
            break;
        }
        // Entrar no meio da partida: A em um controle que ainda nao joga.
        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (Pl[i].active || !pads[i].connected || !(pads[i].pressed & BTN_CONFIRM))
                continue;
            joined[i] = true;
            new_player(&Pl[i], cam_x + (float)(i * 12 - 18), cam_y);
        }
        update_play(pads);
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
        if (any_pressed(pads, BTN_START))
            state = ST_PLAY;
        break;
    case ST_OVER:
    case ST_WIN:
        if (any_pressed(pads, BTN_CONFIRM)) {
            reset_game();
            state = ST_PLAY;
        } else if (any_pressed(pads, BTN_START)) {
            state = ST_TITLE;
        }
        break;
    }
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

static void draw_world(void)
{
    const float cx = (float)W / 2.0f - cam_x;
    const float cy = (float)H / 2.0f - cam_y;
    const bool coop = count_active() > 1;

    // Chao: pontinhos que rolam com a camera.
    const int tile = 96;
    int gx0 = (int)((cam_x - (float)W / 2.0f) / (float)tile) - 1;
    int gy0 = (int)((cam_y - (float)H / 2.0f) / (float)tile) - 1;
    if (cam_x < 0.0f)
        gx0 -= 1;
    if (cam_y < 0.0f)
        gy0 -= 1;
    const int nx = (int)W / tile + 3;
    const int ny = (int)H / tile + 3;
    for (int j = 0; j < ny; j++) {
        for (int i = 0; i < nx; i++) {
            const int gx = gx0 + i;
            const int gy = gy0 + j;
            const uint32_t h = ((uint32_t)gx * 73856093u) ^ ((uint32_t)gy * 19349663u);
            const uint32_t k = (h >> 4) & 7u;
            if (k >= 6u)
                continue;
            glyph_at((float)(gx * tile) + cx + (float)((h >> 8) & 31u), (float)(gy * tile) + cy + (float)((h >> 13) & 31u),
                1, 0xFF2E2E44, k < 4u ? "." : ",");
        }
    }

    // Gemas
    for (int i = 0; i < MAX_GEMS; i++) {
        const Gem *g = &gems[i];
        if (!g->alive)
            continue;
        if (g->kind == 1) {
            glyph_at(g->x + cx, g->y + cy, 2, 0xFFFF5A7A, "+");
            continue;
        }
        const uint32_t col = g->val >= 10 ? 0xFFFF4F4F : (g->val >= 3 ? 0xFF4FE04F : 0xFF4F9BFF);
        glyph_at(g->x + cx, g->y + cy, 1, col, "\xE2\x97\x86");
    }

    // Alho: anel de pontos de cada jogador
    for (int pi = 0; pi < MAX_PLAYERS; pi++) {
        const Player *p = &Pl[pi];
        if (!is_alive(p) || p->wl[3] <= 0)
            continue;
        const float radius = 55.0f + (float)p->wl[3] * 10.0f;
        for (int k = 0; k < 20; k++) {
            const int a = k * 128 / 20 + frames / 3;
            glyph_at(p->x + cx + cos_t(a) * radius, p->y + cy + sin_t(a) * radius, 2, 0xFF86E086, ".");
        }
    }

    // Inimigos
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const Enemy *e = &enemies[i];
        if (!e->alive)
            continue;
        const EnemyDef *d = &ENEMY_DEFS[e->type];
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
        const float radius = 70.0f + (float)lvl * 4.0f;
        for (int b = 0; b < n; b++) {
            const int a = (int)p->orbit + b * 128 / n;
            glyph_at(p->x + cx + cos_t(a) * radius, p->y + cy + sin_t(a) * radius, 2, 0xFF4FA3FF, "\xE2\x96\xA0");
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
        if (p->iframes <= 0 || (frames / 3) % 2 == 0)
            glyph_at(sx, sy, 3, PLAYER_COLOR[pi], "@");
        if (coop)
            tx((int)sx - 10, (int)sy - 52, 1, PLAYER_COLOR[pi], PLAYER_TAG[pi]);
        const int cells = 6;
        const int filled = p->hp * cells / p->maxhp;
        draw_bar((int)sx - cells * 5, (int)sy + 34, 1, cells, filled, 0xFFE03030, 0xFF301010);
    }
}

static void draw_hud_solo(const Player *p)
{
    char buf[200];
    const int cells = (int)W / 10;
    const int need = xp_needed(p->level);
    draw_bar(0, 0, 1, cells, p->xp * cells / need, 0xFF3F7FFF, 0xFF16162A);

    snprintf(buf, sizeof buf, "Nível %d   Vida %d/%d", p->level, p->hp, p->maxhp);
    tx(10, 26, 2, 0xFFFFFFFF, buf);

    int n = 0;
    buf[0] = 0;
    for (int i = 0; i < NUM_WEAPONS; i++)
        if (p->wl[i] > 0 && n < 150)
            n += snprintf(buf + n, sizeof buf - (size_t)n, "%s %d   ", WEAPON_SHORT[i], p->wl[i]);
    tx(10, 70, 2, 0xFF9FD0FF, buf);

    n = 0;
    buf[0] = 0;
    for (int i = 0; i < NUM_PASSIVES; i++)
        if (p->pl[i] > 0 && n < 150)
            n += snprintf(buf + n, sizeof buf - (size_t)n, "%s %d   ", PASSIVE_SHORT[i], p->pl[i]);
    tx(10, 108, 2, 0xFFB0E0A0, buf);
}

// Um bloco por jogador, em quatro colunas na parte de baixo da tela.
static void draw_hud_coop(void)
{
    char buf[200];
    for (int i = 0; i < MAX_PLAYERS; i++) {
        const Player *p = &Pl[i];
        if (!p->active)
            continue;
        const int x0 = i * ((int)W / 4) + 8;
        const int y0 = (int)H - 106;
        const uint32_t col = PLAYER_COLOR[i];
        if (p->hp <= 0) {
            snprintf(buf, sizeof buf, "%s CAÍDO - ache um Frango", PLAYER_TAG[i]);
            tx(x0, y0 + 28, 1, 0xFF909098, buf);
            continue;
        }
        const int need = xp_needed(p->level);
        draw_bar(x0, y0, 1, 30, p->xp * 30 / need, col, 0xFF16162A);
        snprintf(buf, sizeof buf, "%s Nível %d  Vida %d/%d", PLAYER_TAG[i], p->level, p->hp, p->maxhp);
        clip_cells(buf, 30);
        tx(x0, y0 + 28, 1, col, buf);
        int n = 0;
        buf[0] = 0;
        for (int k = 0; k < NUM_WEAPONS; k++)
            if (p->wl[k] > 0 && n < 150)
                n += snprintf(buf + n, sizeof buf - (size_t)n, "%s %d ", WEAPON_SHORT[k], p->wl[k]);
        clip_cells(buf, 30);
        tx(x0, y0 + 50, 1, 0xFF9FD0FF, buf);
        n = 0;
        buf[0] = 0;
        for (int k = 0; k < NUM_PASSIVES; k++)
            if (p->pl[k] > 0 && n < 150)
                n += snprintf(buf + n, sizeof buf - (size_t)n, "%s %d ", PASSIVE_SHORT[k], p->pl[k]);
        clip_cells(buf, 30);
        tx(x0, y0 + 72, 1, 0xFFB0E0A0, buf);
    }
}

static void draw_hud(void)
{
    char buf[200];
    const int secs = frames / 60;
    snprintf(buf, sizeof buf, "%02d:%02d", secs / 60, secs % 60);
    tx_center(24, 3, 0xFFFFFFFF, buf);

    snprintf(buf, sizeof buf, "Abates: %d", kills);
    tx_right(26, 2, 0xFFFFD23F, buf);

    if (count_active() > 1) {
        draw_hud_coop();
    } else {
        for (int i = 0; i < MAX_PLAYERS; i++)
            if (Pl[i].active)
                draw_hud_solo(&Pl[i]);
    }

    if (boss_spawned && frames < BOSS_TIME + 600)
        tx_center(160, 4, 0xFFFF4040, "A MORTE CHEGOU!");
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
        tx(px + 20, y0 + 6, 3, sel ? 0xFFFFFFFF : 0xFFB0B0C8, name);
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
        tx(px + 20, y0 + 70, 2, sel ? 0xFFFFE98A : 0xFF8A8AA0, buf);
    }
    tx_center((int)H - 50, 2, 0xFFA0A0B8, "Direcional: escolher   A: confirmar");
}

static void render_title(void)
{
    char buf[120];
    tx_center(100, 7, 0xFFFFD23F, "SURVIVORS 360");
    tx_center(250, 3, 0xFFFFFFFF, "Sobreviva por 30 minutos");
    for (int i = 0; i < MAX_PLAYERS; i++) {
        const int y = 330 + i * 40;
        if (joined[i]) {
            snprintf(buf, sizeof buf, "%s  PRONTO", PLAYER_TAG[i]);
            tx_center(y, 2, PLAYER_COLOR[i], buf);
        } else if (pad_on[i]) {
            snprintf(buf, sizeof buf, "%s  aperte A para entrar", PLAYER_TAG[i]);
            tx_center(y, 2, 0xFFA0A0B8, buf);
        } else {
            snprintf(buf, sizeof buf, "%s  sem controle", PLAYER_TAG[i]);
            tx_center(y, 2, 0xFF505068, buf);
        }
    }
    if ((frames / 30) % 2 == 0)
        tx_center(510, 3, 0xFF7FF0FF, "Pressione START");
    tx_center(590, 2, 0xFFA0A0B8, "Analógico esquerdo: mover   A: entrar   B: sair da fila");
    tx_center(630, 2, 0xFFA0A0B8, "As armas atacam sozinhas. Colete gemas e suba de nível.");
    tx_center(670, 2, 0xFFA0A0B8, "START: pausar   BACK: sair   Frango revive aliados");
}

static void render(void)
{
    char buf[120];
    if (state == ST_TITLE) {
        render_title();
        return;
    }
    draw_world();
    draw_hud();
    if (state == ST_LEVELUP) {
        draw_levelup();
    } else if (state == ST_PAUSE) {
        draw_dim(0xB0000000);
        tx_center(240, 8, 0xFFFFFFFF, "PAUSA");
        tx_center(420, 3, 0xFFA0A0B8, "START: continuar   BACK: sair");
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
}

// ---------------------------------------------------------------- loop principal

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
        if (quit)
            break;

        step(pads);

        uint32_t address;
        const NTSTATUS status = xsdk_present_begin(&address, BEGIN_TIMEOUT_MS);
        if (!NT_SUCCESS(status)) {
            xsdk_log_write("survivors: xsdk_present_begin failed: 0x%08X", (unsigned)status);
            break;
        }
        (void)xsdk_gpu_set_target(W, H);
        render();
        xsdk_gpu_resolve(address, W, H, 0xFF101018);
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

    HANDLE feeder = 0;
    HANDLE loader = 0;
    music_start(&feeder, &loader);

    run();

    music_stop(feeder, loader);
    (void)xsdk_text_close();

    xsdk_present_close();
    status = xsdk_gpu_close();
    if (!NT_SUCCESS(status))
        xsdk_log_write("survivors: xsdk_gpu_close failed: 0x%08X", (unsigned)status);
    xsdk_log_write("survivors: fim");
    return 0;
}

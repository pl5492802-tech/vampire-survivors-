// colisao.h - fisica das paredes, ruinas, arvores e da borda da floresta (Mad Forest).
// Os objetos estao em coordenadas da imagem de preview do mapa (1100 x 619) e sao
// convertidos para o mundo (5000 x 2816, centro em 0,0). Se trocar a imagem do mapa por
// outra de mesma proporcao (16:9) a colisao continua valendo.
// Precisa de fsqrt() definido antes do include.
#ifndef COLISAO_H
#define COLISAO_H

#define COL_SX (5000.0f / 1100.0f)
#define COL_SY (2816.0f / 619.0f)
#define CPX(p) ((p) * COL_SX - 2500.0f)
#define CPY(p) ((p) * COL_SY - 1408.0f)

typedef struct { float x0, y0, x1, y1; } ColRect;
typedef struct { float x, y, rx, ry; } ColEll;

// Retangulos (x0,y0,x1,y1): so a parte de baixo (pe) das paredes bloqueia, como numa visao 3/4.
#define WALL(x0, y0, x1, y1) { CPX(x0), CPY((y0) + ((y1) - (y0)) * 0.35f), CPX(x1), CPY(y1) }
// Pilar do arco: lado esquerdo e direito; o vao do meio fica livre para passar.
#define ARCH_L(cx, base, w, h) { CPX((cx) - (w) * 0.5f), CPY((base) - (h) * 0.45f), CPX((cx) - (w) * 0.5f + (w) * 0.24f), CPY(base) }
#define ARCH_R(cx, base, w, h) { CPX((cx) + (w) * 0.5f - (w) * 0.24f), CPY((base) - (h) * 0.45f), CPX((cx) + (w) * 0.5f), CPY(base) }
#define PILLAR(cx, base, w, h) { CPX((cx) - (w) * 0.5f), CPY((base) - (h) * 0.4f), CPX((cx) + (w) * 0.5f), CPY(base) }

static const ColRect col_rects[] = {
    // muros
    WALL(290, 60, 372, 92), WALL(722, 62, 810, 92), WALL(880, 60, 960, 90),
    WALL(238, 535, 395, 560), WALL(840, 535, 960, 565), WALL(672, 318, 782, 348),
    WALL(865, 195, 925, 232), WALL(40, 395, 100, 425), WALL(1010, 400, 1080, 450),
    // muralha do castelo (o portao fica aberto no meio)
    WALL(492, 50, 529, 90), WALL(565, 50, 602, 90),
    // arcos
    ARCH_L(78, 235, 68, 62), ARCH_R(78, 235, 68, 62),
    ARCH_L(290, 305, 54, 46), ARCH_R(290, 305, 54, 46),
    ARCH_L(428, 428, 56, 44), ARCH_R(428, 428, 56, 44),
    ARCH_L(1050, 255, 62, 56), ARCH_R(1050, 255, 62, 56),
    ARCH_L(548, 570, 60, 58), ARCH_R(548, 570, 60, 58),
    // pilares
    PILLAR(492, 296, 10, 28), PILLAR(608, 296, 10, 28), PILLAR(265, 200, 9, 24),
    PILLAR(842, 470, 11, 40), PILLAR(485, 168, 9, 24), PILLAR(1015, 440, 9, 38),
    PILLAR(60, 428, 9, 26),
};

// Elipses (x, y, rx, ry em preview): arvores secas (tronco) e fonte.
#define TREE(x, y, s) { CPX(x), CPY((y) - 1.0f), (5.0f * (s)) * COL_SX, (3.2f * (s)) * COL_SY }
static const ColEll col_ells[] = {
    TREE(250, 135, 1.0f), TREE(440, 108, 1.0f), TREE(790, 128, 1.0f), TREE(655, 236, 1.0f),
    TREE(790, 278, 1.0f), TREE(210, 282, 1.0f), TREE(440, 358, 1.0f), TREE(900, 392, 1.2f),
    TREE(165, 398, 1.0f), TREE(290, 512, 1.2f), TREE(490, 442, 0.9f), TREE(780, 540, 1.1f),
    TREE(388, 178, 0.8f), TREE(62, 368, 0.9f), TREE(1000, 250, 0.7f),
    // fonte central
    { CPX(548), CPY(283), 36.0f * COL_SX, 20.0f * COL_SY },
};

#define COL_N_RECTS ((int)(sizeof col_rects / sizeof col_rects[0]))
#define COL_N_ELLS ((int)(sizeof col_ells / sizeof col_ells[0]))

// Empurra um circulo de raio r (em *px,*py) para fora de paredes, arvores e fonte.
static void col_objects(float *px, float *py, float r)
{
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < COL_N_RECTS; i++) {
            const ColRect *c = &col_rects[i];
            float cx = *px < c->x0 ? c->x0 : (*px > c->x1 ? c->x1 : *px);
            float cy = *py < c->y0 ? c->y0 : (*py > c->y1 ? c->y1 : *py);
            float dx = *px - cx, dy = *py - cy;
            const float d2 = dx * dx + dy * dy;
            if (d2 >= r * r)
                continue;
            if (d2 > 0.0001f) {
                const float d = fsqrt(d2);
                *px = cx + dx / d * r;
                *py = cy + dy / d * r;
            } else {
                // centro dentro do retangulo: sai pelo lado mais proximo
                const float l = *px - c->x0, rr = c->x1 - *px, t = *py - c->y0, b = c->y1 - *py;
                float m = l; int side = 0;
                if (rr < m) { m = rr; side = 1; }
                if (t < m) { m = t; side = 2; }
                if (b < m) { side = 3; }
                if (side == 0) *px = c->x0 - r;
                else if (side == 1) *px = c->x1 + r;
                else if (side == 2) *py = c->y0 - r;
                else *py = c->y1 + r;
            }
        }
        for (int i = 0; i < COL_N_ELLS; i++) {
            const ColEll *e = &col_ells[i];
            const float ax = e->rx + r, ay = e->ry + r;
            const float ex = (*px - e->x) / ax, ey = (*py - e->y) / ay;
            const float f = ex * ex + ey * ey;
            if (f >= 1.0f)
                continue;
            if (f < 0.000001f) {
                *py = e->y + ay;
            } else {
                const float d = fsqrt(f);
                *px = e->x + ex / d * ax;
                *py = e->y + ey / d * ay;
            }
        }
    }
}

// Borda da floresta: o jogador nao sai da clareira (superelipse), desliza ao longo dela.
static void col_bounds(float *px, float *py, float r)
{
    const float cx = CPX(550.0f), cy = CPY(322.0f);
    const float rx = 515.0f * COL_SX * 0.96f - r, ry = 232.0f * COL_SY * 0.96f - r;
    const float ex = (*px - cx) / rx, ey = (*py - cy) / ry;
    const float ex2 = ex * ex, ey2 = ey * ey;
    const float f = ex2 * ex2 + ey2 * ey2;
    if (f > 1.0f) {
        const float k = 1.0f / fsqrt(fsqrt(f));
        *px = cx + ex * k * rx;
        *py = cy + ey * k * ry;
    }
}

// Limita a camera ao mapa para nao mostrar o vazio fora dele.
static float col_cam_x(float x, float half_w)
{
    const float lim = 2500.0f - half_w;
    return x < -lim ? -lim : (x > lim ? lim : x);
}
static float col_cam_y(float y, float half_h)
{
    const float lim = 1408.0f - half_h;
    return y < -lim ? -lim : (y > lim ? lim : y);
}

#endif

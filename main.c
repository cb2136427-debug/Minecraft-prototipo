#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <libpad.h>
#include <dmaKit.h>
#include <gsKit.h>
#include <malloc.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

static u32 seed = 1337;
static int sticks, table;
#define FOC 320.0f
#define WATER_Y 6
enum {AIR, GRASS, DIRT, STONE, WOOD, LEAVES, WATER, SAND, COAL, PLANKS, OUT=255};

static GSGLOBAL *gs;
static GSTEXTURE tex[10];
static struct { int cx, cz, ok; u8 b[16][16][16]; } chunk[3][3];
static struct { int x, y, z; u8 b; } edit[2048];
static int nedit, inv[10], slot, hp = 10;
static float px = 8, py = 15, pz = 8, vy, yaw, pitch, cyw = 1, syw, cp = 1, sp;
static char padbuf[256] __attribute__((aligned(64)));

/* ---------- mundo ---------- */
static u32 hashi(int x, int y, int z) {
    u32 h = (u32)x * 374761393u + (u32)y * 1274126177u + (u32)z * 668265263u + seed;
    h = (h ^ (h >> 13)) * 1103515245u;
    return h ^ (h >> 16);
}
static int fdiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static float noise(int x, int z, int s) {
    int ix = fdiv(x, s), iz = fdiv(z, s);
    float fx = (float)(x - ix * s) / s, fz = (float)(z - iz * s) / s;
    float a = hashi(ix, 0, iz) % 256, b = hashi(ix + 1, 0, iz) % 256;
    float c = hashi(ix, 0, iz + 1) % 256, d = hashi(ix + 1, 0, iz + 1) % 256;
    float t = a + (b - a) * fx, u = c + (d - c) * fx;
    return (t + (u - t) * fz) / 255.0f;
}
static int height(int x, int z) {
    float m = noise(x, z, 32);
    return 4 + (int)(m * m * 9.0f + noise(x, z, 8) * 2.0f);
}
static void gen(int i, int j, int cx, int cz) {
    int x, y, z, k;
    u8 (*b)[16][16] = chunk[i][j].b;
    for (x = 0; x < 16; x++) for (z = 0; z < 16; z++) {
        int wx = cx * 16 + x, wz = cz * 16 + z, h = height(wx, wz);
        for (y = 0; y < 16; y++) {
            int t = AIR;
            if (y < h - 3) t = hashi(wx, y, wz) % 20 ? STONE : COAL;
            else if (y < h) t = DIRT;
            else if (y == h) t = h <= WATER_Y ? SAND : GRASS;
            else if (y <= WATER_Y) t = WATER;
            if (y > 0 && y < h - 2 && hashi(wx / 3, y / 2, wz / 3) % 9 == 0) t = AIR;
            b[x][y][z] = t;
        }
    }
    for (x = 2; x < 14; x++) for (z = 2; z < 14; z++) {
        int wx = cx * 16 + x, wz = cz * 16 + z, h = height(wx, wz);
        if (h <= WATER_Y || h > 10 || hashi(wx, 99, wz) % 61) continue;
        for (k = -1; k <= 1; k++) for (y = -1; y <= 1; y++) {
            b[x + k][h + 3][z + y] = LEAVES;
            b[x + k][h + 4][z + y] = LEAVES;
        }
        b[x][h + 5][z] = LEAVES;
        for (y = 1; y <= 3; y++) b[x][h + y][z] = WOOD;
    }
    for (k = 0; k < nedit; k++) {
        x = edit[k].x - cx * 16; z = edit[k].z - cz * 16;
        if (x >= 0 && x < 16 && z >= 0 && z < 16) b[x][edit[k].y][z] = edit[k].b;
    }
    chunk[i][j].cx = cx; chunk[i][j].cz = cz; chunk[i][j].ok = 1;
}
static void load_chunks(void) {
    int pcx = fdiv((int)floorf(px), 16), pcz = fdiv((int)floorf(pz), 16), x, z;
    for (x = pcx - 1; x <= pcx + 1; x++) for (z = pcz - 1; z <= pcz + 1; z++) {
        int i = x - fdiv(x, 3) * 3, j = z - fdiv(z, 3) * 3;
        if (!chunk[i][j].ok || chunk[i][j].cx != x || chunk[i][j].cz != z) gen(i, j, x, z);
    }
}
static int get(int x, int y, int z) {
    int cx = fdiv(x, 16), cz = fdiv(z, 16), i = cx - fdiv(cx, 3) * 3, j = cz - fdiv(cz, 3) * 3;
    if (y >= 16) return AIR;
    if (y < 0 || !chunk[i][j].ok || chunk[i][j].cx != cx || chunk[i][j].cz != cz) return OUT;
    return chunk[i][j].b[x - cx * 16][y][z - cz * 16];
}
static int set(int x, int y, int z, int t) {
    int k, cx = fdiv(x, 16), cz = fdiv(z, 16);
    if (y < 0 || y > 15 || get(x, y, z) == OUT) return 0;
    for (k = 0; k < nedit; k++)
        if (edit[k].x == x && edit[k].y == y && edit[k].z == z) break;
    if (k == 2048) return 0;
    if (k == nedit) nedit++;
    edit[k].x = x; edit[k].y = y; edit[k].z = z; edit[k].b = t;
    chunk[cx - fdiv(cx, 3) * 3][cz - fdiv(cz, 3) * 3].b[x - cx * 16][y][z - cz * 16] = t;
    return 1;
}
static int solid(int t) { return t != AIR && t != WATER; }

/* ---------- texturas ---------- */
static void make_textures(void) {
    static const u8 col[10][3] = {{80,160,50},{130,90,55},{130,90,55},{125,125,125},{105,80,45},
        {45,110,35},{50,90,200},{215,200,140},{125,125,125},{175,140,85}};
    int i, x, y;
    for (i = 0; i < 10; i++) {
        GSTEXTURE *t = &tex[i];
        u32 *m;
        memset(t, 0, sizeof(*t));
        t->Width = 16; t->Height = 16; t->PSM = GS_PSM_CT32; t->Filter = GS_FILTER_NEAREST;
        m = memalign(128, 16 * 16 * 4);
        for (y = 0; y < 16; y++) for (x = 0; x < 16; x++) {
            int r = col[i][0], g = col[i][1], b = col[i][2], n = (int)(hashi(x, i, y) % 31) - 15;
            if (i == 1 && y < 4) { r = 80; g = 160; b = 50; }
            if (i == 4 && x % 4 == 0) n -= 25;
            if (i == 8 && hashi(x / 2, 50, y / 2) % 5 == 0) { r = 35; g = 35; b = 35; }
            if (i == 9 && y % 4 == 0) n -= 35;
            m[y * 16 + x] = (u32)(r + n) | (u32)(g + n) << 8 | (u32)(b + n) << 16 | 0x80000000u;
        }
        t->Mem = (void *)m;
        t->Vram = gsKit_vram_alloc(gs, gsKit_texture_size(16, 16, GS_PSM_CT32), GSKIT_ALLOC_USERBUFFER);
        gsKit_texture_upload(gs, t);
    }
}

/* ---------- render ---------- */
typedef struct { float x, y, z, u, v; } V;
static void view(float x, float y, float z, V *o) {
    float dx = x - px, dy = y - (py + 1.6f), dz = z - pz, f = dx * syw + dz * cyw;
    o->x = dx * cyw - dz * syw;
    o->y = dy * cp - f * sp;
    o->z = f * cp + dy * sp;
}
static int clip(V *in, int n, V *out, float a, float b, float c, float d) {
    int i, m = 0;
    for (i = 0; i < n; i++) {
        V p = in[i], q = in[(i + 1) % n];
        float dp = a * p.x + b * p.y + c * p.z + d, dq = a * q.x + b * q.y + c * q.z + d;
        if (dp >= 0) out[m++] = p;
        if ((dp >= 0) != (dq >= 0)) {
            float t = dp / (dp - dq);
            V r = {p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.z + (q.z - p.z) * t,
                   p.u + (q.u - p.u) * t, p.v + (q.v - p.v) * t};
            out[m++] = r;
        }
    }
    return m;
}
#define SX(p) (320.0f + (p).x / (p).z * FOC)
#define SY(p) (224.0f - (p).y / (p).z * FOC)
#define SZ(p) ((int)(1000000.0f / (p).z))
static void quad(V *q, GSTEXTURE *t, u64 c) {
    V a[12], b[12];
    int i, n;
    n = clip(q, 4, a, 0, 0, 1, -0.1f);
    n = clip(a, n, b, 1, 0, 1.15f, 0);
    n = clip(b, n, a, -1, 0, 1.15f, 0);
    n = clip(a, n, b, 0, 1, 0.85f, 0);
    n = clip(b, n, a, 0, -1, 0.85f, 0);
    for (i = 1; i + 1 < n; i++)
        gsKit_prim_triangle_goraud_texture_3d(gs, t,
            SX(a[0]), SY(a[0]), SZ(a[0]), a[0].u, a[0].v,
            SX(a[i]), SY(a[i]), SZ(a[i]), a[i].u, a[i].v,
            SX(a[i+1]), SY(a[i+1]), SZ(a[i+1]), a[i+1].u, a[i+1].v, c, c, c);
}
static const int dir[6][3] = {{0,1,0},{0,-1,0},{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}};
static const u8 corner[6][4][3] = {
    {{0,1,1},{1,1,1},{1,1,0},{0,1,0}}, {{0,0,0},{1,0,0},{1,0,1},{0,0,1}},
    {{1,1,1},{1,1,0},{1,0,0},{1,0,1}}, {{0,1,0},{0,1,1},{0,0,1},{0,0,0}},
    {{0,1,1},{1,1,1},{1,0,1},{0,0,1}}, {{1,1,0},{0,1,0},{0,0,0},{1,0,0}}};
static const float uv[4][2] = {{0,0},{16,0},{16,16},{0,16}};

static void draw_world(float light) {
    static const int shade[6] = {128, 60, 100, 100, 85, 85};
    int x, y, z, f, k, bx = (int)floorf(px), bz = (int)floorf(pz);
    for (x = bx - 16; x <= bx + 16; x++) for (z = bz - 16; z <= bz + 16; z++) {
        if ((x - px) * syw + (z - pz) * cyw < -3) continue;
        for (y = 0; y < 16; y++) {
            int t = get(x, y, z);
            if (t == AIR || t == OUT) continue;
            for (f = 0; f < 6; f++) {
                int n = get(x + dir[f][0], y + dir[f][1], z + dir[f][2]), id, s;
                V q[4];
                if (!(n == AIR || (n == WATER && t != WATER))) continue;
                for (k = 0; k < 4; k++) {
                    view(x + corner[f][k][0], y + corner[f][k][1], z + corner[f][k][2], &q[k]);
                    q[k].u = uv[k][0]; q[k].v = uv[k][1];
                }
                id = t == GRASS ? (f == 0 ? 0 : f == 1 ? 2 : 1) : t;
                s = (int)(shade[f] * light);
                quad(q, &tex[id], GS_SETREG_RGBAQ(s, s, s, 0x80, 0));
            }
        }
    }
}
static void rect(float x, float y, float w, float h, int r, int g, int b) {
    gsKit_prim_sprite(gs, x, y, x + w, y + h, 0xFFFFFF, GS_SETREG_RGBAQ(r, g, b, 0x80, 0));
}
static void draw_hud(void) {
    int i;
    rect(312, 223, 16, 2, 255, 255, 255);
    rect(319, 216, 2, 16, 255, 255, 255);
    for (i = 0; i < hp; i++) rect(140 + i * 18, 372, 14, 14, 210, 30, 30);
    for (i = 0; i < 9; i++) {
        int x = 140 + i * 40, id = i + 1, n = inv[id] > 32 ? 32 : inv[id];
        rect(x, 392, 36, 40, i == slot ? 255 : 60, i == slot ? 255 : 60, i == slot ? 255 : 60);
        gsKit_prim_sprite_texture(gs, &tex[id == GRASS ? 1 : id], x + 2, 394, 0, 0,
            x + 34, 426, 16, 16, 0xFFFFFF, GS_SETREG_RGBAQ(128, 128, 128, 0x80, 0));
        rect(x + 2, 428, n, 3, 255, 255, 0);
    }
}
static void draw_target(int *h) {
    int f, k;
    for (f = 0; f < 6; f++) for (k = 0; k < 4; k++) {
        const u8 *a = corner[f][k], *b = corner[f][(k + 1) % 4];
        V p, q;
        view(h[0] + a[0], h[1] + a[1], h[2] + a[2], &p);
        view(h[0] + b[0], h[1] + b[1], h[2] + b[2], &q);
        if (p.z > 0.2f && q.z > 0.2f)
            gsKit_prim_line_3d(gs, SX(p), SY(p), SZ(p) + 4000, SX(q), SY(q), SZ(q) + 4000,
                               GS_SETREG_RGBAQ(0, 0, 0, 0x80, 0));
    }
}

/* ---------- jugador ---------- */
static int hits(float x, float y, float z) {
    int i, j, k;
    for (i = (int)floorf(x - 0.3f); i <= (int)floorf(x + 0.3f); i++)
        for (j = (int)floorf(y); j <= (int)floorf(y + 1.8f); j++)
            for (k = (int)floorf(z - 0.3f); k <= (int)floorf(z + 0.3f); k++)
                if (solid(get(i, j, k))) return 1;
    return 0;
}
static int raycast(int *h, int *prev) {
    float d, dx = syw * cp, dy = sp, dz = cyw * cp;
    prev[0] = (int)floorf(px); prev[1] = (int)floorf(py + 1.6f); prev[2] = (int)floorf(pz);
    for (d = 0; d < 5.0f; d += 0.05f) {
        h[0] = (int)floorf(px + dx * d);
        h[1] = (int)floorf(py + 1.6f + dy * d);
        h[2] = (int)floorf(pz + dz * d);
        if (solid(get(h[0], h[1], h[2])) && get(h[0], h[1], h[2]) != OUT) return 1;
        memcpy(prev, h, 3 * sizeof(int));
    }
    return 0;
}
static float axis(u8 v) { int a = v - 128; return a > 40 || a < -40 ? a / 128.0f : 0; }

static void init(void) {
    SifInitRpc(0);
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
    SifLoadModule("rom0:MCMAN", 0, NULL);
    SifLoadModule("rom0:MCSERV", 0, NULL);
    padInit(0);
    padPortOpen(0, 0, padbuf);

    gs = gsKit_init_global_custom(4 * 1024 * 1024, GS_RENDER_QUEUE_PER_POOLSIZE);
    gs->Mode = GS_MODE_NTSC; gs->Width = 640; gs->Height = 448;
    gs->PSM = GS_PSM_CT24; gs->PSMZ = GS_PSMZ_24;
    gs->ZBuffering = GS_SETTING_ON; gs->DoubleBuffering = GS_SETTING_ON;
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gsKit_init_screen(gs);
    gsKit_mode_switch(gs, GS_ONESHOT);
    gsKit_set_test(gs, GS_ZTEST_ON);
    make_textures();
}

#include "extra.h"

int main(void) {
    struct padButtonStatus pad;
    u16 old = 0;
    int analog = 0, frame = 0;
    init();
    spawn();

    for (;;) {
        u16 btn = 0, hit;
        float lx = 0, ly = 0, mx, mz, light;
        int h[3], prev[3], st = padGetState(0, 0), aim;

        if (st == PAD_STATE_STABLE || st == PAD_STATE_FINDCTP1) {
            if (!analog) {
                padSetMainMode(0, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK);
                analog = 1;
            } else if (padRead(0, 0, &pad)) {
                btn = 0xffff ^ pad.btns;
                lx = axis(pad.ljoy_h); ly = axis(pad.ljoy_v);
                yaw += axis(pad.rjoy_h) * 0.06f;
                pitch -= axis(pad.rjoy_v) * 0.04f;
            }
        }
        hit = btn & ~old; old = btn;
        if (menu(hit)) continue;
        if (pitch > 1.4f) pitch = 1.4f;
        if (pitch < -1.4f) pitch = -1.4f;
        cyw = cosf(yaw); syw = sinf(yaw); cp = cosf(pitch); sp = sinf(pitch);

        load_chunks();
        mx = (lx * cyw - ly * syw) * 0.09f;
        mz = (-lx * syw - ly * cyw) * 0.09f;
        if (!hits(px + mx, py, pz)) px += mx;
        if (!hits(px, py, pz + mz)) pz += mz;

        if ((btn & PAD_CROSS) && vy == 0 && hits(px, py - 0.05f, pz)) vy = 0.17f;
        vy -= 0.012f;
        if (vy < -0.4f) vy = -0.4f;
        if (get((int)floorf(px), (int)floorf(py), (int)floorf(pz)) == WATER) {
            vy *= 0.8f;
            if (btn & PAD_CROSS) vy = 0.06f;
        }
        if (!hits(px, py + vy, pz)) py += vy;
        else {
            if (vy < -0.3f) hp--;
            if (vy < 0) py = floorf(py + vy) + 1.0f;
            vy = 0;
        }
        if (hp <= 0 || py < -5) { spawn(); }

        aim = raycast(h, prev);
        if (aim && (hit & PAD_L1) && inv[slot + 1] > 0) {
            int t = get(prev[0], prev[1], prev[2]);
            if (!solid(t) && set(prev[0], prev[1], prev[2], slot + 1)) {
                if (hits(px, py, pz)) set(prev[0], prev[1], prev[2], t);
                else inv[slot + 1]--;
            }
        }
        if (hit & PAD_L2) slot = (slot + 8) % 9;
        if (hit & PAD_R2) slot = (slot + 1) % 9;

        light = 0.65f + 0.35f * cosf(++frame * 0.0006f);
        gsKit_clear(gs, GS_SETREG_RGBAQ((int)(130 * light), (int)(180 * light), (int)(255 * light), 0x80, 0));
        draw_world(light);
        mobs(light < 0.55f);
        if (aim) draw_target(h);
        action(btn, hit, aim, h);
        draw_hud();
        hud_text();
        gsKit_queue_exec(gs);
        gsKit_sync_flip(gs);
    }
    return 0;
}

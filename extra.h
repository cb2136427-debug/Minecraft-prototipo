/* texto 3x5, menus, crafteo, mobs y guardado */
static const u16 AZ[26] = {025755,065656,034443,065556,074647,074644,034553,055755,072227,011152,
 055655,044447,057755,065555,025552,065644,025563,065655,034216,072222,055557,055552,055775,055255,055222,071247};
static const u16 NUM[10] = {075557,026227,071747,071717,055711,074717,074757,071111,075757,075717};
static int state, sel, pick, sword, mining, cool, mx0, my0, mz0, msgt;
static const char *msg = "";

static void text(int x, int y, int s, const char *p) {
    for (; *p; p++, x += 4 * s) {
        u16 g = *p >= 'A' && *p <= 'Z' ? AZ[*p - 'A'] : *p >= '0' && *p <= '9' ? NUM[*p - '0'] : 0;
        int i;
        for (i = 0; i < 15; i++)
            if (g & (1 << (14 - i))) rect(x + (i % 3) * s, y + (i / 3) * s, s, s, 255, 255, 255);
    }
}

typedef struct { float x, y, z, vy; int hp, zombie; } Mob;
static Mob mob[6];

static void spawn(void) {
    px = 8.5f; pz = 8.5f; py = 16; vy = 0; hp = 10;
    load_chunks();
    while (py > 1 && !solid(get(8, (int)py - 1, 8))) py -= 1;
}
static void new_world(u32 s) {
    seed = s; nedit = 0; pick = sword = sticks = table = 0;
    memset(inv, 0, sizeof(inv)); memset(mob, 0, sizeof(mob)); memset(chunk, 0, sizeof(chunk));
    spawn();
}
static int file_io(const char *path, int write) {
    struct { u32 seed; float x, y, z; int hp, inv[10], pick, sword, sticks, table, n; } s;
    FILE *f = fopen(path, write ? "wb" : "rb");
    int ok;
    if (!f) return 0;
    if (write) {
        s.seed = seed; s.x = px; s.y = py; s.z = pz; s.hp = hp; s.pick = pick; s.sword = sword; s.sticks = sticks; s.table = table; s.n = nedit;
        memcpy(s.inv, inv, sizeof(inv));
        ok = fwrite(&s, sizeof(s), 1, f) == 1 && fwrite(edit, sizeof(edit[0]), nedit, f) == (size_t)nedit;
    } else {
        ok = fread(&s, sizeof(s), 1, f) == 1 && s.n >= 0 && s.n <= 2048;
        if (ok) {
            new_world(s.seed);
            nedit = fread(edit, sizeof(edit[0]), s.n, f);
            px = s.x; py = s.y; pz = s.z; hp = s.hp; pick = s.pick; sword = s.sword; sticks = s.sticks; table = s.table;
            memcpy(inv, s.inv, sizeof(inv));
            memset(chunk, 0, sizeof(chunk)); load_chunks();
        }
    }
    if (fclose(f)) ok = 0;
    return ok;
}
static int save_load(int write) {
    if (write) mkdir("mc0:MINECRAFT", 0777);
    if (file_io("mc0:MINECRAFT/save.dat", write)) return 1;
    if (write) mkdir("mass:MINECRAFT", 0777);
    return file_io("mass:MINECRAFT/save.dat", write);
}

static void craft(int r) {
    int ok = 0;
    if (r == 0 && inv[WOOD] >= 1) { inv[WOOD]--; inv[PLANKS] += 4; ok = 1; }
    if (r == 1 && inv[PLANKS] >= 2) { inv[PLANKS] -= 2; sticks += 4; ok = 1; }
    if (r == 2 && !table && inv[PLANKS] >= 4) { inv[PLANKS] -= 4; table = ok = 1; }
    if (r == 3 && table && !pick && inv[PLANKS] >= 3 && sticks >= 2) { inv[PLANKS] -= 3; sticks -= 2; pick = ok = 1; }
    if (r == 4 && table && !sword && inv[PLANKS] >= 2 && sticks >= 1) { inv[PLANKS] -= 2; sticks--; sword = ok = 1; }
    msg = ok ? "LISTO" : "NO SE PUEDE"; msgt = 90;
}

static int menu(u16 hit) {
    static const char *item[4][5] = {
        {"NUEVO MUNDO", "CARGAR MUNDO"}, {0},
        {"CONTINUAR", "GUARDAR Y SALIR"},
        {"MADERA 1 A TABLAS 4", "TABLAS 2 A PALOS 4", "MESA 4 TABLAS", "PICO 3 TABLAS 2 PALOS", "ESPADA 2 TABLAS 1 PALO"}};
    static u32 ticks;
    int i, n;
    ticks++;
    if (state == 1) {
        if (hit & PAD_START) { state = 2; sel = 0; }
        else if (hit & PAD_TRIANGLE) { state = 3; sel = 0; }
        else return 0;
        hit = 0;
    }
    n = state == 3 ? 5 : 2;
    if (hit & PAD_UP) sel = (sel + n - 1) % n;
    if (hit & PAD_DOWN) sel = (sel + 1) % n;
    if (state == 3 && (hit & (PAD_TRIANGLE | PAD_CIRCLE))) state = 1;
    else if (hit & PAD_CROSS) {
        if (state == 0 && sel == 0) { new_world(ticks * 2654435761u); state = 1; }
        else if (state == 0) { if (save_load(0)) state = 1; else { msg = "NO HAY PARTIDA"; msgt = 120; } }
        else if (state == 2 && sel == 0) state = 1;
        else if (state == 2) {
            if (save_load(1)) { state = 0; sel = 0; msg = "GUARDADO"; }
            else msg = "ERROR AL GUARDAR";
            msgt = 120;
        } else craft(sel);
    }
    n = state == 3 ? 5 : 2;
    gsKit_clear(gs, GS_SETREG_RGBAQ(40, 30, 20, 0x80, 0));
    text(140, 60, 8, state == 0 ? "MINECRAFT PS2" : state == 2 ? "PAUSA" : "CRAFTEO");
    if (state != 1)
        for (i = 0; i < n; i++) {
            if (i == sel) rect(100, 152 + i * 34, 12, 12, 255, 220, 0);
            text(130, 150 + i * 34, 4, item[state][i]);
        }
    if (state == 3) {
        text(130, 340, 3, "PALOS"); text(210, 340, 3, (char[]){'0' + sticks / 10 % 10, '0' + sticks % 10, 0});
        text(130, 365, 3, table ? "MESA LISTA" : "PICO Y ESPADA PIDEN MESA");
    }
    if (msgt > 0) { msgt--; text(130, 400, 3, msg); }
    gsKit_queue_exec(gs);
    gsKit_sync_flip(gs);
    return 1;
}

static void mobs(int night) {
    int i, f, k;
    for (i = 0; i < 6; i++) {
        Mob *m = &mob[i];
        float dx = px - m->x, dz = pz - m->z, d = sqrtf(dx * dx + dz * dz), sx = 0, sz = 0, w, t;
        if (m->hp <= 0 || d > 20 || m->zombie != night) {
            if (rand() % 120) { m->hp = 0; continue; }
            m->x = px + rand() % 17 - 8; m->z = pz + rand() % 17 - 8; m->y = 15; m->vy = 0;
            m->zombie = night; m->hp = 4;
            while (m->y > 1 && !solid(get((int)floorf(m->x), (int)m->y - 1, (int)floorf(m->z)))) m->y -= 1;
            continue;
        }
        if (d > 0.9f && d < 10 && m->zombie) { sx = dx / d * 0.035f; sz = dz / d * 0.035f; }
        if (!m->zombie) { sx = sinf(i * 2 + m->x * 0.3f) * 0.015f; sz = cosf(i + m->z * 0.3f) * 0.015f; }
        m->vy -= 0.012f;
        if (!hits(m->x, m->y + m->vy, m->z)) m->y += m->vy;
        else { m->y = floorf(m->y); m->vy = 0; if (hits(m->x, m->y, m->z)) m->y += 1; }
        if (!hits(m->x + sx, m->y, m->z + sz)) { m->x += sx; m->z += sz; }
        else if (m->vy == 0) m->vy = 0.17f;
        if (m->zombie && d < 1.2f && fabsf(py - m->y) < 1.5f && !cool) { hp--; cool = 60; }
        w = m->zombie ? 0.6f : 0.8f; t = m->zombie ? 1.7f : 0.8f;
        for (f = 0; f < 6; f++) {
            V q[4];
            for (k = 0; k < 4; k++) {
                view(m->x + (corner[f][k][0] - 0.5f) * w, m->y + corner[f][k][1] * t,
                     m->z + (corner[f][k][2] - 0.5f) * w, &q[k]);
                q[k].u = uv[k][0]; q[k].v = uv[k][1];
            }
            quad(q, &tex[m->zombie ? STONE : SAND],
                 m->zombie ? GS_SETREG_RGBAQ(50, 140, 60, 0x80, 0) : GS_SETREG_RGBAQ(150, 90, 110, 0x80, 0));
        }
    }
}

static void action(u16 btn, u16 hit, int aim, int *h) {
    int i, t, need;
    if (cool) cool--;
    if (hit & PAD_R1)
        for (i = 0; i < 6; i++) {
            float dx = mob[i].x - px, dz = mob[i].z - pz, d = sqrtf(dx * dx + dz * dz);
            if (mob[i].hp > 0 && d < 3 && d > 0.01f && (dx * syw + dz * cyw) / d > 0.9f) {
                mob[i].hp -= sword ? 3 : 1;
                if (mob[i].hp <= 0 && !mob[i].zombie && hp < 10) hp++;
                mining = 0;
                return;
            }
        }
    if (!aim || !(btn & PAD_R1) || h[1] <= 0) { mining = 0; return; }
    if (h[0] != mx0 || h[1] != my0 || h[2] != mz0) mining = 0;
    mx0 = h[0]; my0 = h[1]; mz0 = h[2];
    t = get(h[0], h[1], h[2]);
    need = t == STONE || t == COAL ? (pick ? 25 : 90) : t == WOOD || t == PLANKS ? 45 : 18;
    if (++mining >= need) { if (set(h[0], h[1], h[2], AIR)) inv[t]++; mining = 0; }
    rect(290, 250, mining * 60 / need, 6, 255, 255, 255);
}
static void hud_text(void) {
    int i;
    for (i = 0; i < 9; i++) {
        int n = inv[i + 1] % 100;
        if (n) text(142 + i * 40, 416, 2, (char[]){'0' + n / 10, '0' + n % 10, 0});
    }
    if (pick) text(140, 355, 2, "PICO");
    if (sword) text(200, 355, 2, "ESPADA");
}

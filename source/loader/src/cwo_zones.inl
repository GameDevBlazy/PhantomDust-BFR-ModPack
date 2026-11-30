// ---- v5.208 STAGE ZONES (owner 2026-11-25: map methods - "shallow water ... 20% slower", coloured emitters "white (aura
// refill or +50%), black (-50% regen), yellow (reversed controls), green (-90% speed)"). Offline matches only. Independently
// authored. Zones come from CwoStageZones.txt in the loader folder, one per line:
//     STAGE KIND VALUE c X Y Z RADIUS HEIGHT          (upright cylinder, Y = its floor)
//     STAGE KIND VALUE b X0 Z0 X1 Z1 Y0 Y1            (box)
// STAGE = a stage file name (st03, mx304 ...); KIND = speed (VALUE %), recover (aura recovery VALUE %), invert, refill
// (VALUE aura per second), shallow (= speed VALUE, default -20).
// Game facts (Ghidra pass 065 + capstone of the clean exe, 2026-11-26, MODLOG):
//   FUN_14024d5c0(block, status, value, frames): frames != 0 SETS the timed part block +0x61bc + 12*status = value and its
//   timer +0x61c0 + 12*status = frames (it does not stack); FUN_14024d4d0 reads permanent + timed + environment, capped by
//   0x1402dcf30[status]: status 1 = move speed % (cap 90), 3 = aura recovery % (cap 90), 35 = inverted controls (cap 1;
//   on-hit effect 37 writes +0x6360 / +0x6364 = the timed part of status 35). block = actor + 0x40; aura = block +0x1C
//   (float), its maximum block +0x18 (int); position actor +0x12E40.
// While a fighter is inside a zone the timed part is refreshed every 6 frames with 12 frames left, so it ends by itself
// about 0.4 s after the fighter walks out. A skill's own timed value of the same status is replaced while inside.
// v5.213 (owner 2026-11-29: smoke "if a character walks in that smoke ... the thinnest one would be minus 20%. The medium one
// would be minus 40%, and the more thick one would be minus 60%"): KIND homing = the game's homing accuracy, status 2 (Dense Fog
// 192 = environment property 2 value -30, "Reduces everyone's homing accuracy by 30%"; Ghidra pass 065: the cast FUN_1402626d0
// takes FUN_14024d4d0(block, 2) + 100 as the shot's homing %; cap 0x1402dcf30[2] = 90).
struct ZnZone { char file[16]; int kind; float v; int box; float a[6]; float to[3]; bool to_y, to_spawn; };
enum { ZN_SPEED = 1, ZN_RECOVER, ZN_INVERT, ZN_REFILL, ZN_HOMING, ZN_GRAVITY, ZN_SLOWSHOT, ZN_TIME, ZN_TOSS, ZN_SLOWTIME, ZN_TELEPORT, ZN_MUTE, ZN_LADDER };
static ZnZone g_zn[256];                                   // v5.219.1 64 -> 256 (two test labs: 75 lines)
static int g_zn_n = -1;
static unsigned g_zn_frame, g_zn_logs;
static bool g_zn_inside[256][8];

static void zn_load() {
    g_zn_n = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoStageZones.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") != 0 || !fp) { logf("stage zones: no CwoStageZones.txt - off"); return; }
    char line[256];
    while (fgets(line, sizeof(line), fp) && g_zn_n < 256) {
        ZnZone z = {};
        char kind[16] = "", shape[4] = "";
        if (line[0] == '#' || sscanf_s(line, "%15s %15s %f %3s %f %f %f %f %f %f", z.file, (unsigned)sizeof(z.file), kind,
                                       (unsigned)sizeof(kind), &z.v, shape, (unsigned)sizeof(shape), &z.a[0], &z.a[1], &z.a[2],
                                       &z.a[3], &z.a[4], &z.a[5]) < 9) continue;
        if (!_stricmp(kind, "speed")) z.kind = ZN_SPEED;
        else if (!_stricmp(kind, "shallow")) { z.kind = ZN_SPEED; if (z.v == 0) z.v = -20; }
        else if (!_stricmp(kind, "recover")) z.kind = ZN_RECOVER;
        else if (!_stricmp(kind, "invert")) z.kind = ZN_INVERT;
        else if (!_stricmp(kind, "refill")) z.kind = ZN_REFILL;
        else if (!_stricmp(kind, "homing") || !_stricmp(kind, "smoke")) z.kind = ZN_HOMING;
        else if (!_stricmp(kind, "gravity")) z.kind = ZN_GRAVITY;       // v5.213 VALUE % of the game's gravity (25 floats, 300 drops fast)
        else if (!_stricmp(kind, "slowshot")) z.kind = ZN_SLOWSHOT;     // v5.213 skill objects move at VALUE % inside (cwo_slowshot.inl)
        else if (!_stricmp(kind, "time")) z.kind = ZN_TIME;             // v5.214.5 VALUE: 0 stops the clock, 50 half, 200 double speed,
                                                                         //   -2 doubles the time left, -3 (v5.215) halves it
        else if (!_stricmp(kind, "toss")) z.kind = ZN_TOSS;             // v5.214.6 VALUE = the tossed body's damage (cwo_debrisbody.inl)
        else if (!_stricmp(kind, "slowtime")) z.kind = ZN_SLOWTIME;     // v5.215 VALUE % slower: the fighter's whole movement (cwo_movers.inl)
        else if (!_stricmp(kind, "teleport")) z.kind = ZN_TELEPORT;
        else if (!_stricmp(kind, "ladder")) { z.kind = ZN_LADDER; if (z.v <= 0) z.v = 1.5f; }   // v5.228.0 VALUE m/s, a box: Y1 = the top
        else if (!_stricmp(kind, "sound")) z.kind = ZN_MUTE;            // v5.217.2 VALUE 0 = sound effects off, 1 = back on     // v5.216 to=X,Z or to=X,Y,Z: stepping in sends the fighter there
        z.box = shape[0] == 'b' || shape[0] == 'B';
        bool ok = z.kind != 0 && (shape[0] == 'c' || shape[0] == 'C' || z.box);
        if ((z.kind == ZN_SPEED || z.kind == ZN_RECOVER || z.kind == ZN_HOMING) && (z.v < -90 || z.v > 90)) ok = false;   // the game's cap
        if (z.kind == ZN_REFILL && (z.v <= 0 || z.v > 100)) ok = false;
        if (z.kind == ZN_GRAVITY && (z.v < 5 || z.v > 500)) ok = false;
        if (z.kind == ZN_SLOWSHOT && (z.v < 5 || z.v > 95)) ok = false;
        if (z.kind == ZN_TIME && !(z.v == -2 || z.v == -3 || (z.v >= 0 && z.v <= 400))) ok = false;
        if (z.kind == ZN_SLOWTIME && (z.v < -95 || z.v > -10)) ok = false;
        if (z.kind == ZN_TELEPORT) {
            const char *t = strstr(line, "to=");
            float a3[3] = {};
            int got = t ? sscanf_s(t, "to=%f,%f,%f", &a3[0], &a3[1], &a3[2]) : 0;
            if (t && !_strnicmp(t, "to=spawn", 8)) z.to_spawn = true;          // v5.216.2 back to the fighter's own start point
            else if (got == 2) { z.to[0] = a3[0]; z.to[2] = a3[1]; z.to_y = false; }
            else if (got == 3) { z.to[0] = a3[0]; z.to[1] = a3[1]; z.to[2] = a3[2]; z.to_y = true; }
            else ok = false;
        }
        if (z.kind == ZN_TOSS && (z.v < 0 || z.v > 20)) ok = false;
        if (z.kind == ZN_LADDER && (!z.box || z.v > 6)) ok = false;
        if (!z.box && (z.a[3] <= 0 || z.a[4] <= 0)) ok = false;
        if (!ok) { logf("stage zones: line refused: %s", line); continue; }
        g_zn[g_zn_n++] = z;
    }
    fclose(fp);
    logf("stage zones: %d zone(s)", g_zn_n);
}

static const char *zn_stage_name(char *buf, size_t n) {         // the stage being played: its pack file or stNN
    int st = *(int *)(g_base + RVA_STAGE);
    if (st == LIST_STAGE) {
        LONG k = g_mx_cur;
        if (k >= 0 && k < g_mx_count) return g_mx[k].file;
        return NULL;
    }
    sprintf_s(buf, n, "st%02d", st);
    return buf;
}

static bool zn_in(const ZnZone &z, const float *p) {
    if (!_finite(p[0]) || !_finite(p[1]) || !_finite(p[2])) return false;   // v5.218.1
    if (z.box) {
        float x0 = z.a[0] < z.a[2] ? z.a[0] : z.a[2], x1 = z.a[0] < z.a[2] ? z.a[2] : z.a[0];
        float z0 = z.a[1] < z.a[3] ? z.a[1] : z.a[3], z1 = z.a[1] < z.a[3] ? z.a[3] : z.a[1];
        return p[0] >= x0 && p[0] <= x1 && p[2] >= z0 && p[2] <= z1 && p[1] >= z.a[4] && p[1] <= z.a[5];
    }
    float dx = p[0] - z.a[0], dz = p[2] - z.a[2];
    return dx * dx + dz * dz <= z.a[3] * z.a[3] && p[1] >= z.a[1] - 2.0f && p[1] <= z.a[1] + z.a[4];
}

// v5.213 GRAVITY ZONES (owner 2026-11-29). Game facts as cwo_lowgrav.inl (FUN_140254590: velocity +0x12E84 -= gravity +0x12E80, the
// game's own gravity per motion: 0.12, the jump's 0.288, a skill's). Below 100 %: only while falling (the jump keeps its height,
// then floats down, fall speed at most 2.2); above 100 %: rising and falling (a shorter jump, a fast drop). Outside the zone the
// game's own value comes back.
static float g_zn_gset[8], g_zn_gorig[8];
static void zn_gravity(const char *stage) {
    __try {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        for (int f = 0; f < nf; f++) {
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20)) continue;
            const float *pos = (const float *)(a + 0x12E40);
            float pct = 0;
            for (int i = 0; i < g_zn_n && pct == 0; i++)
                if (g_zn[i].kind == ZN_GRAVITY && !_stricmp(g_zn[i].file, stage) && zn_in(g_zn[i], pos)) pct = g_zn[i].v;
            float *g = (float *)(a + 0x12E80), *vy = (float *)(a + 0x12E84);
            bool ours = g_zn_gset[f] != 0 && *g == g_zn_gset[f];
            if (!ours) { g_zn_gset[f] = 0; g_zn_gorig[f] = *g; }
            if (pct == 0) { if (ours) { *g = g_zn_gorig[f]; g_zn_gset[f] = 0; } continue; }
            if (g_zn_gorig[f] <= 0 || g_zn_gorig[f] > 2.0f) continue;
            if (pct < 100) {
                if (*vy < 0) { float v = g_zn_gorig[f] * pct / 100.0f; *g = v; g_zn_gset[f] = v; if (*vy < -2.2f) *vy = -2.2f; }
                else if (ours) { *g = g_zn_gorig[f]; g_zn_gset[f] = 0; }
            } else { float v = g_zn_gorig[f] * pct / 100.0f; *g = v; g_zn_gset[f] = v; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// v5.215 (owner 2026-11-29): the v5.214.3 smoke fog is gone. Ghidra pass 065: the stage
// light's fog goes to the renderer through FUN_140199360 -> FUN_140020660(state, value) with states 0x5C-0x60 / 0x8A, and the
// PC renderer's state setter FUN_140020660 has no case for any of them (its cases: 0x39-0x4B, 0x53, 0x8F-0x93) - fog is never
// drawn on PC. The smoke is now the game's own stage smoke particles in the stage file (pdvkEbSmoke emitters, build_feature_lab.py).

// v5.214.5 TIME PADS (owner 2026-11-29). The match clock *0x1404bc8c0 counts down to 0 from
// the match length *0x1404bc638 (recorded: ed_clock_hold, cwo_edgar.inl). While any fighter stands on a time pad, each step the clock
// took is undone (0), half undone (50) or taken again (200); the gold pad (-2) doubles the time left once per visit (at most 99 min).
// v5.215 (owner 2026-11-29): the clock
// takes one step a frame, so half of a step rounded up to a whole step stopped it - the part kept back is now added up (0.5 a
// frame = a step every other frame); the purple pad (-3) halves the time left once per visit (not below 10 s).
static int g_zn_clock_prev = -1;
static float g_zn_clock_acc;
static bool g_zn_dbl_in, g_zn_half_in;
static void zn_time(const char *stage) {
    __try {
        int *clock = (int *)(g_base + 0x4bc8c0);
        int now = *clock, took = g_zn_clock_prev >= 0 ? g_zn_clock_prev - now : 0;
        float v = -1;
        bool dbl = false, half = false;
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        for (int f = 0; f < nf; f++) {
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20)) continue;
            for (int i = 0; i < g_zn_n; i++)
                if (g_zn[i].kind == ZN_TIME && !_stricmp(g_zn[i].file, stage) && zn_in(g_zn[i], (const float *)(a + 0x12E40))) {
                    if (g_zn[i].v == -2) dbl = true; else if (g_zn[i].v == -3) half = true; else v = g_zn[i].v;
                }
        }
        if (dbl && !g_zn_dbl_in) {
            int full = *(int *)(g_base + 0x4bc638), nv = now * 2, cap = full > 0 ? full * 20 : now;
            if (cap > 99 * 60 * 60) cap = 99 * 60 * 60;
            *clock = nv > cap ? cap : nv;
            logf("stage zones: time doubled (%d -> %d)", now, *clock);
        }
        g_zn_dbl_in = dbl;
        if (half && !g_zn_half_in && now > 600) {
            int nv = now / 2;
            *clock = nv < 600 ? 600 : nv;
            logf("stage zones: time halved (%d -> %d)", now, *clock);
        }
        g_zn_half_in = half;
        // v5.217.1 (owner 2026-11-29: green "doesn't have the time limit ... 1 minute will literally be 120 seconds"): this runs every
        // drawn frame and the clock steps only on some of them - the part kept back was thrown away on the frames without a step,
        // so half speed never added up to a whole step. It is kept now while the fighter stays on the pad.
        if (v >= 0 && took > 0 && took < 100) {
            g_zn_clock_acc += took * (100.0f - v) / 100.0f;          // steps to give back (negative: steps to take again)
            int whole = (int)g_zn_clock_acc;
            g_zn_clock_acc -= (float)whole;
            *clock += whole;
            if (*clock < 0) *clock = 0;
        } else if (v < 0) g_zn_clock_acc = 0;
        g_zn_clock_prev = *clock;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// v5.217.2 SOUND PADS (owner 2026-11-29). Game facts (Ghidra pass 065): every sound-effect start (FUN_140240870 / 140240a00 / 140240c10 /
// 1402413a0) scales its volume by the float *0x1405336b8, which FUN_1402400f0 sets from the options' effect volume. A fighter stepping
// on a sound 0 pad sets it to 0 (kept at 0 every frame) - new sound effects are silent; a sound 1 pad, the end of the match or leaving
// the stage puts the options' value back. The music is not touched.
static bool g_zn_muted;
static float g_zn_vol_saved = -1;
static void zn_sound(const char *stage) {
    float *vol = (float *)(g_base + 0x5336b8);
    __try {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        for (int f = 0; f < nf && stage; f++) {
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20)) continue;
            for (int i = 0; i < g_zn_n; i++)
                if (g_zn[i].kind == ZN_MUTE && !_stricmp(g_zn[i].file, stage) && zn_in(g_zn[i], (const float *)(a + 0x12E40))) {
                    bool m = g_zn[i].v == 0;
                    if (m != g_zn_muted) logf("stage zones: sound effects %s (fighter %d)", m ? "off" : "back on", f + 1);
                    g_zn_muted = m;
                }
        }
        if (g_zn_muted && stage) {
            if (*vol != 0.0f) { g_zn_vol_saved = *vol; *vol = 0.0f; }
        } else if (g_zn_vol_saved >= 0) { *vol = g_zn_vol_saved; g_zn_vol_saved = -1; g_zn_muted = false; }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void zn_step() {                                          // game thread, every drawn frame
    if (g_zn_n < 0) zn_load();
    if (g_zn_vol_saved >= 0 && (!g_in_match || ed_online())) { g_zn_muted = false; zn_sound(NULL); }   // match over: sound back
    if (g_zn_n <= 0 || !g_in_match || ed_online()) { memset(g_zn_inside, 0, sizeof(g_zn_inside)); g_zn_clock_prev = -1; g_zn_clock_acc = 0; return; }
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage) return;
    bool refresh = (++g_zn_frame % 6) == 0;
    zn_gravity(stage);
    zn_time(stage);
    zn_sound(stage);
    PFN_SET_STATUS set = (PFN_SET_STATUS)(g_base + RVA_SET_STATUS);
    __try {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        for (int i = 0; i < g_zn_n; i++) {
            const ZnZone &z = g_zn[i];
            if (_stricmp(z.file, stage) || z.kind == ZN_GRAVITY || z.kind == ZN_SLOWSHOT || z.kind == ZN_TIME || z.kind == ZN_TOSS || z.kind == ZN_LADDER) continue;
            for (int f = 0; f < nf; f++) {
                ULONG_PTR a = acts[f];
                if (!a || !*(int *)(a + 0x20)) continue;
                bool in = zn_in(z, (const float *)(a + 0x12E40));
                if (in != g_zn_inside[i][f]) {
                    g_zn_inside[i][f] = in;
                    if (g_zn_logs++ < 200) logf("stage zones: fighter %d %s zone %d (%s %.0f) on %s", f + 1, in ? "entered" : "left", i + 1,
                                                z.kind == ZN_SPEED ? "speed" : z.kind == ZN_RECOVER ? "recover" : z.kind == ZN_INVERT ? "invert" : z.kind == ZN_HOMING ? "homing" :
                                                z.kind == ZN_SLOWTIME ? "slow motion" : z.kind == ZN_TELEPORT ? "teleport" : z.kind == ZN_MUTE ? "sound" : "refill",
                                                z.v, stage);
                }
                if (!in) continue;
                ULONG_PTR block = a + 0x40;
                if (z.kind == ZN_REFILL) {                       // aura up by v per second (about 60 drawn frames)
                    float *au = (float *)(block + 0x1C); int mx = *(int *)(block + 0x18);
                    if (mx > 0 && *au < (float)mx) { *au += z.v / 60.0f; if (*au > (float)mx) *au = (float)mx; }
                } else if (refresh) {
                    if (z.kind == ZN_SPEED) set(block, 1, (int)z.v, 12);
                    else if (z.kind == ZN_RECOVER) set(block, 3, (int)z.v, 12);
                    else if (z.kind == ZN_INVERT) set(block, 35, 1, 12);
                    else if (z.kind == ZN_HOMING) set(block, 2, (int)z.v, 12);
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_zn_logs++ < 200) logf("stage zones: fighter read failed - skipped this frame");
    }
}

// v5.215 SLOW MOTION ZONES (owner 2026-11-29): the share of time (0.05-0.9) a fighter at p runs at in a slowtime zone of the stage being played, else 1.
// v5.228.0 LADDERS (owner 2026-11-30). A ladder zone (box: X0 Z0 X1 Z1 Y0 Y1, Y1 = the top it leads to, VALUE = metres a second, default 1.5): a fighter inside it
// below the top floats up at that speed; at the top it is held there (its fall speed and one gravity step made up) so it can walk off onto
// the floor it reached; walking out of the box lets the game's gravity take it again. Applied inside the fighter update (cwo_movers.inl
// mv_upd_w, before the motion and collision steps: a move written from the frame step is lost - recorded v5.213), fall speed +0x12E84 = 0
// while climbing, gravity +0x12E80 (cwo_lowgrav.inl facts). Offline only.
static ULONGLONG g_zn_lad_t[8];
static int g_zn_lad_log;
static bool zn_ladder(int f, ULONG_PTR a, float *m) {
    if (g_zn_n <= 0 || !g_in_match || ed_online() || f < 0 || f >= 8) return false;
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage) return false;
    const float *p = (const float *)(a + 0x12E40);
    for (int i = 0; i < g_zn_n; i++) {
        const ZnZone &z = g_zn[i];
        if (z.kind != ZN_LADDER || _stricmp(z.file, stage) || !zn_in(z, p)) continue;
        if (*(int *)(a + 0x24) == 0) return false;                   // a downed fighter does not climb
        ULONGLONG now = GetTickCount64();
        float dt = g_zn_lad_t[f] && now - g_zn_lad_t[f] < 200 ? (float)(now - g_zn_lad_t[f]) / 1000.0f : 1.0f / 30.0f;
        g_zn_lad_t[f] = now;
        float top = z.a[4] > z.a[5] ? z.a[4] : z.a[5], g = *(float *)(a + 0x12E80);
        if (!(g >= 0 && g < 2.0f)) g = 0.12f;
        float up = z.v * 10.0f * dt;                                  // PD units: 10 a metre
        if (p[1] + up < top) m[1] += up + g;
        else m[1] += (top + 0.5f - p[1]) > 0 ? (top + 0.5f - p[1]) : 0.0f;
        *(float *)(a + 0x12E84) = 0.0f;
        if (g_zn_lad_log < 20) { g_zn_lad_log++; logf("ladder: fighter %d climbs at (%.0f, %.0f, %.0f) to %.0f", f + 1, p[0], p[1], p[2], top); }
        return true;
    }
    g_zn_lad_t[f] = 0;
    return false;
}
static float zn_slowtime(const float *p) {
    if (g_zn_n <= 0 || !g_in_match || ed_online()) return 1.0f;
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage) return 1.0f;
    for (int i = 0; i < g_zn_n; i++)
        if (g_zn[i].kind == ZN_SLOWTIME && !_stricmp(g_zn[i].file, stage) && zn_in(g_zn[i], p)) return (100.0f + g_zn[i].v) / 100.0f;
    return 1.0f;
}

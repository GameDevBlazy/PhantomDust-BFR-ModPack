// ---- v5.231.0 EFFECT GALLERY (v5.231.1: tiles 0.8 s apart per room, effects held 10 s after showing, only held effects start;
// free owners copy all 128 joint entries - see cwo_outfitfx.inl)
// ---- (owner 2026-12-01).
// Stage mx375 (30_PD_UE_Stage_Bridge/tools/build_effect_gallery.py) + CwoFxGallery.txt:
//     STAGE eff K SKILL REQUEST SCALE PARTS USERS      an effect (every effect request a skill uses, once): its first skill, the
//                                                      request, the size it floats at, its parts (tracks, '+' joined), the skills using it
//     STAGE room N KIND X0 Z0 X1 Z1 CX CY CZ FIRST COUNT   a room (KIND 0: the effect floats at CX CY CZ; 1: on the object nearest CX CZ)
//     STAGE tile N KIND X0 Z0 X1 Z1                    a floor tile of room N: prev / next / m10 / p10 / part / size / hueb / huef / mode
//                                                      / reset / point
//     STAGE opoint NAME LX LY LZ                       a point in the object's own space (the OBJECT room's POINT tile)
// Game facts (recorded): effects start / loop / move / stop through FxGame (cwo_loader.cpp; Ghidra pass 065, pd-effect-instances);
// an effect is loaded with FUN_140189e80(mgr, request, 0) (one holder) and let go with FUN_14018d280(request) (cwo_effectlab.inl);
// a part = a track (effect_tracks_2026-10-24.csv; pdpEffect names START / SHOT / HIT / HITEFFECT / DEFENCE / DESTROY); a part that
// hangs on joints must have an owner whose joint table is filled - an EMPTY table crashed the game (MODLOG 2026-12-01, pass 6), so
// the gallery's effect owner is a free owner number whose every joint points at the effect's own matrix (ofx_spare / ofx_spare_fill,
// cwo_outfitfx.inl v5.228.0); colours = a recoloured copy under a loader number (fx_colour_req, cwo_fxcolour.inl).
// Objects (Ghidra FUN_1401efba0 / FUN_1401f00f0, 2026-12-02): an object's own effect keeps a point in the object's own space (EF00
// entry +4/+8/+0xC -> effect +0x60..0x68); every frame world = that point through the object's matrix: identity with the object's
// position (+0x1E0) as its last row, turned by FUN_140290a40(matrix, +0x1EC, +0x1F0, +0x1F4). The OBJECT room does exactly that with
// the loader's effect, so it stays on the crate's top / corner / side while the crate is pushed, thrown or turned.
// Offline matches only (display only: nothing hits anybody). MODS.
struct FgEff { int skill, req, nparts, parts[8], nusers, users[6]; float scale; };
struct FgRoom { int n, kind, first, count; float r[4], c[3]; int sel, part, size, hue, mode, point; ULONGLONG last_tile; };
struct FgTile { int room, kind; float r[4]; };
struct FgPoint { char name[32]; float p[3]; };
enum { FG_PREV = 1, FG_NEXT, FG_M10, FG_P10, FG_PART, FG_SIZE, FG_HUEB, FG_HUEF, FG_MODE, FG_RESET, FG_POINT };
static const char *FG_KINDS[] = {"", "prev", "next", "m10", "p10", "part", "size", "hueb", "huef", "mode", "reset", "point"};
static const char *FG_PART_NAME[8] = {"START - on the hands / body", "SHOT - the projectile", "HIT - the impact", "HIT EFFECT - on the one hit",
                                      "DEFENCE - held", "DESTROY - the release / end", "part 6", "part 7"};
static const char *FG_MODE_NAME[4] = {"the game's own colours", "AUTO", "TURN", "PAINT"};
static const float FG_SIZES[3] = {1.0f, 0.5f, 2.0f};
static char g_fg_file[16];
static FgEff *g_fg_eff;
static int g_fg_ne = -1;
static FgRoom g_fg_room[160];
static int g_fg_nr;
static FgTile *g_fg_tile;
static int g_fg_nt;
static FgPoint g_fg_pt[24];
static int g_fg_np;
static bool *g_fg_in;
// what runs now: one room's effect (its parts), and the requests the gallery holds loaded (let go 4 s after they stop showing)
static unsigned g_fg_h[8];
static int g_fg_nh, g_fg_run_room = -1, g_fg_run_req, g_fg_run_key, g_fg_fail;
static __declspec(align(16)) float g_fg_m[16];
struct FgHold { int req; ULONGLONG drop_at; };
static FgHold g_fg_hold[16];
static int g_fg_nhold;
static ULONG_PTR g_fg_obj;                                      // the OBJECT room's crate (a live stage object), 0 = not found
static bool g_fg_obj_gone;
static char g_fg_note[80];
static const int FG_TAG = 0x46470001;                            // the gallery's spare owner tag (ofx_spare)
static const ULONG_PTR FN_FG_OBJ_MATRIX = 0x290a40;              // FUN_140290a40(matrix, a, b, c): the object's turn
typedef void(__fastcall *PFN_FG_TURN)(float *, int, int, int);

static void fg_load() {
    g_fg_ne = 0; g_fg_nr = 0; g_fg_nt = 0; g_fg_np = 0; g_fg_file[0] = 0;
    if (!g_fg_eff) g_fg_eff = (FgEff *)calloc(420, sizeof(FgEff));
    if (!g_fg_tile) g_fg_tile = (FgTile *)calloc(1400, sizeof(FgTile));
    if (!g_fg_in) g_fg_in = (bool *)calloc(1400, sizeof(bool));
    if (!g_fg_eff || !g_fg_tile || !g_fg_in) return;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoFxGallery.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") != 0 || !fp) return;
    char line[256], st[16], kind[16];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || sscanf_s(line, "%15s %15s", st, (unsigned)sizeof(st), kind, (unsigned)sizeof(kind)) < 2) continue;
        if (!g_fg_file[0]) strcpy_s(g_fg_file, st);
        if (_stricmp(st, g_fg_file)) continue;                    // one gallery stage
        if (!_stricmp(kind, "eff") && g_fg_ne < 420) {
            FgEff &e = g_fg_eff[g_fg_ne];
            memset(&e, 0, sizeof(e));
            char parts[48] = {0}, users[64] = {0};
            int k = -1;
            if (sscanf_s(line, "%*s %*s %d %d %d %f %47s %63s", &k, &e.skill, &e.req, &e.scale, parts, (unsigned)sizeof(parts), users, (unsigned)sizeof(users)) < 5) continue;
            if (k != g_fg_ne || e.skill <= 0 || e.req <= 0) continue;
            for (char *c = parts; *c && e.nparts < 8;) { int t = atoi(c); if (t >= 0 && t < 8) e.parts[e.nparts++] = t; while (*c && *c != '+') c++; if (*c) c++; }
            for (char *c = users; *c && e.nusers < 6;) { e.users[e.nusers++] = atoi(c); while (*c && *c != '+') c++; if (*c) c++; }
            if (!e.nparts) e.parts[e.nparts++] = 0;
            if (e.scale < 0.05f || e.scale > 4.0f) e.scale = 1.0f;
            g_fg_ne++;
        } else if (!_stricmp(kind, "room") && g_fg_nr < 160) {
            FgRoom R = {};
            if (sscanf_s(line, "%*s %*s %d %d %f %f %f %f %f %f %f %d %d", &R.n, &R.kind, &R.r[0], &R.r[1], &R.r[2], &R.r[3], &R.c[0], &R.c[1], &R.c[2],
                         &R.first, &R.count) == 11 && R.count > 0) { R.part = -1; g_fg_room[g_fg_nr++] = R; }
        } else if (!_stricmp(kind, "tile") && g_fg_nt < 1400) {
            FgTile T = {};
            char k2[16];
            if (sscanf_s(line, "%*s %*s %d %15s %f %f %f %f", &T.room, k2, (unsigned)sizeof(k2), &T.r[0], &T.r[1], &T.r[2], &T.r[3]) == 6) {
                for (int i = 1; i <= FG_POINT; i++) if (!_stricmp(k2, FG_KINDS[i])) T.kind = i;
                if (T.kind) g_fg_tile[g_fg_nt++] = T;
            }
        } else if (!_stricmp(kind, "opoint") && g_fg_np < 24) {
            FgPoint P = {};
            if (sscanf_s(line, "%*s %*s %31s %f %f %f", P.name, (unsigned)sizeof(P.name), &P.p[0], &P.p[1], &P.p[2]) == 4) {
                for (char *c = P.name; *c; c++) if (*c == '_') *c = ' ';
                g_fg_pt[g_fg_np++] = P;
            }
        }
    }
    fclose(fp);
    for (int i = 0; i < g_fg_nr; i++) {                           // rooms pointing past the effect list are dropped
        FgRoom &R = g_fg_room[i];
        if (R.first < 0 || R.first >= g_fg_ne) R.count = 0;
        else if (R.first + R.count > g_fg_ne) R.count = g_fg_ne - R.first;
    }
    logf("effect gallery: %s - %d effect(s), %d room(s), %d tile(s), %d object point(s)", g_fg_file, g_fg_ne, g_fg_nr, g_fg_nt, g_fg_np);
}

static bool fg_in(const float *r, const float *p) { return _finite(p[0]) && p[0] >= r[0] && p[0] <= r[2] && p[2] >= r[1] && p[2] <= r[3]; }
static int fg_room_at(const float *p) {
    for (int i = 0; i < g_fg_nr; i++) if (g_fg_room[i].count > 0 && fg_in(g_fg_room[i].r, p)) return i;
    return -1;
}
static const FgEff *fg_cur(const FgRoom &R) { return R.count > 0 ? &g_fg_eff[R.first + (R.sel % R.count)] : NULL; }

static bool fg_hold(ULONG_PTR mgr, int req) {                    // asked for once; a pending let-go is called off; false = not held
    for (int i = 0; i < g_fg_nhold; i++) if (g_fg_hold[i].req == req) { g_fg_hold[i].drop_at = 0; return true; }
    if (g_fg_nhold >= 16) return false;                          // v5.231.1: full - wait for a let-go (never show what is not held)
    typedef INT64(__fastcall *PFN_FG_LOAD)(ULONG_PTR, int, int);
    ((PFN_FG_LOAD)(g_base + 0x189e80))(mgr, req, 0);
    g_fg_hold[g_fg_nhold++] = {req, 0};
    return true;
}
static void fg_let_go(int req, ULONGLONG at) {
    for (int i = 0; i < g_fg_nhold; i++) if (g_fg_hold[i].req == req && !g_fg_hold[i].drop_at) g_fg_hold[i].drop_at = at;
}
static void fg_drops(ULONGLONG now) {                            // the gallery's holders go back once nothing of them is shown
    typedef void(__fastcall *PFN_FG_REL)(int);
    for (int i = 0; i < g_fg_nhold;) {
        if (g_fg_hold[i].drop_at && now >= g_fg_hold[i].drop_at) {
            __try { ((PFN_FG_REL)(g_base + 0x18d280))(g_fg_hold[i].req); } __except (EXCEPTION_EXECUTE_HANDLER) {}
            g_fg_hold[i] = g_fg_hold[--g_fg_nhold];
            continue;
        }
        i++;
    }
}
static void fg_stop(const FxGame &g, ULONGLONG now) {
    for (int k = 0; k < g_fg_nh; k++) if (fx_alive(g, g_fg_h[k])) g.stop(g_fg_h[k]);
    g_fg_nh = 0;
    if (g_fg_run_req > 0) fg_let_go(g_fg_run_req, now + 10000);   // v5.231.1: 10 s (stopped particles keep flying a while)
    g_fg_run_room = -1; g_fg_run_req = 0; g_fg_run_key = 0; g_fg_fail = 0;
}
// the live crate: the stage object nearest the room's spot (looked up again when it is gone from the list)
static ULONG_PTR fg_find_object(float x, float z) {
    __try {
        ULONG_PTR *list = *(ULONG_PTR **)(g_base + RVA_INSTANCES);
        int n = *(unsigned short *)(g_base + RVA_INSTANCE_COUNT);
        if (!list || n <= 0 || n > 4096) return 0;
        ULONG_PTR best = 0; float bd = 40.0f * 40.0f;
        for (int i = 0; i < n; i++) {
            ULONG_PTR o = list[i];
            if (!o) continue;
            const float *p = (const float *)(o + OBJ_POS);
            float dx = p[0] - x, dz = p[2] - z, d = dx * dx + dz * dz;
            if (_finite(d) && d < bd) { bd = d; best = o; }
        }
        return best;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static bool fg_object_alive(ULONG_PTR o) {
    __try {
        ULONG_PTR *list = *(ULONG_PTR **)(g_base + RVA_INSTANCES);
        int n = *(unsigned short *)(g_base + RVA_INSTANCE_COUNT);
        for (int i = 0; list && i < n && i < 4096; i++) if (list[i] == o) return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}

static void fg_matrix(const FgRoom &R, const FgEff &e) {        // the effect's matrix: floating at the room's spot, or on the object
    float s = e.scale * FG_SIZES[R.size % 3];
    memset(g_fg_m, 0, sizeof(g_fg_m));
    g_fg_m[0] = g_fg_m[5] = g_fg_m[10] = s; g_fg_m[15] = 1.0f;
    g_fg_m[12] = R.c[0]; g_fg_m[13] = R.c[1]; g_fg_m[14] = R.c[2];
    if (R.kind != 1) return;
    if (g_fg_obj && !fg_object_alive(g_fg_obj)) { g_fg_obj = 0; g_fg_obj_gone = true; }
    if (!g_fg_obj) { g_fg_obj = fg_find_object(R.c[0], R.c[2]); if (g_fg_obj) g_fg_obj_gone = false; }
    if (!g_fg_obj || g_fg_np <= 0) return;
    __try {
        __declspec(align(16)) float M[16];
        memcpy(M, (const float *)(g_base + RVA_IDENTITY), sizeof(M));    // as FUN_1401f00f0: identity, the position as its last row,
        const float *pos = (const float *)(g_fg_obj + OBJ_POS);          // then the object's turn
        M[12] = pos[0]; M[13] = pos[1]; M[14] = pos[2];
        ((PFN_FG_TURN)(g_base + FN_FG_OBJ_MATRIX))(M, *(int *)(g_fg_obj + 0x1EC), *(int *)(g_fg_obj + 0x1F0), *(int *)(g_fg_obj + 0x1F4));
        const float *lp = g_fg_pt[R.point % g_fg_np].p;
        float w[3];
        for (int j = 0; j < 3; j++) w[j] = lp[0] * M[j] + lp[1] * M[4 + j] + lp[2] * M[8 + j] + M[12 + j];
        if (!_finite(w[0]) || !_finite(w[1]) || !_finite(w[2])) return;
        for (int r = 0; r < 3; r++) for (int j = 0; j < 3; j++) g_fg_m[r * 4 + j] = M[r * 4 + j] * s;   // the effect turns with the crate
        g_fg_m[12] = w[0]; g_fg_m[13] = w[1]; g_fg_m[14] = w[2];
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void fg_tile(FgRoom &R, int kind) {
    const FgEff *e = fg_cur(R);
    switch (kind) {
    case FG_PREV: R.sel = (R.sel + R.count - 1) % R.count; R.part = -1; break;
    case FG_NEXT: R.sel = (R.sel + 1) % R.count; R.part = -1; break;
    case FG_M10: R.sel = (R.sel + R.count - (10 % R.count)) % R.count; R.part = -1; break;
    case FG_P10: R.sel = (R.sel + 10) % R.count; R.part = -1; break;
    case FG_PART: if (e) R.part = R.part + 1 >= e->nparts ? -1 : R.part + 1; break;   // ALL, then each part it has
    case FG_SIZE: R.size = (R.size + 1) % 3; break;
    case FG_HUEB: R.hue = (R.hue + 330) % 360; if (!R.mode) R.mode = 3; break;
    case FG_HUEF: R.hue = (R.hue + 30) % 360; if (!R.mode) R.mode = 3; break;
    case FG_MODE: R.mode = (R.mode + 1) % 4; break;
    case FG_RESET: R.part = -1; R.size = 0; R.hue = 0; R.mode = 0; break;
    case FG_POINT: if (g_fg_np > 0) R.point = (R.point + 1) % g_fg_np; break;
    }
    logf("effect gallery: room %d %s -> effect %d of %d (skill %d), part %d, size x%.1f, colour %s hue %d%s%s", R.n, FG_KINDS[kind], R.sel + 1, R.count,
         fg_cur(R) ? fg_cur(R)->skill : 0, R.part, FG_SIZES[R.size % 3], FG_MODE_NAME[R.mode & 3], R.hue,
         R.kind == 1 && g_fg_np ? " at " : "", R.kind == 1 && g_fg_np ? g_fg_pt[R.point % g_fg_np].name : "");
}

static void fg_step() {                                          // game thread, every drawn frame (beside sl_step)
    if (g_fg_ne < 0) fg_load();
    if (g_fg_nr <= 0) return;
    ULONGLONG now = GetTickCount64();
    FxGame g;
    bool ok_game = fx_game(&g);
    char buf[16];
    const char *stage = g_in_match && !ed_online() ? zn_stage_name(buf, sizeof(buf)) : NULL;
    if (!stage || _stricmp(stage, g_fg_file) || !ok_game) {
        if (g_fg_nh || g_fg_nhold || g_fg_run_room >= 0) {
            if (!g_in_match) { g_fg_nh = 0; g_fg_nhold = 0; g_fg_run_room = -1; g_fg_run_req = 0; }   // the match freed its effects
            else if (ok_game) { fg_stop(g, now); for (int i = 0; i < g_fg_nhold; i++) if (!g_fg_hold[i].drop_at) g_fg_hold[i].drop_at = now + 4000; fg_drops(now); }
        }
        g_fg_obj = 0; g_fg_obj_gone = false;
        memset(g_fg_in, 0, sizeof(bool) * 1400);
        return;
    }
    __try {
        ULONG_PTR a = cwo_actors()[0];
        if (!a || !*(int *)(a + 0x20)) return;
        const float *p = (const float *)(a + 0x12E40);
        // the tiles (stepping on one = one change)
        for (int t = 0; t < g_fg_nt; t++) {
            bool in = fg_in(g_fg_tile[t].r, p) && p[1] < 80.0f;
            if (in && !g_fg_in[t]) {                              // v5.231.1: one change per room every 0.8 s (a run across
                for (int i = 0; i < g_fg_nr; i++)                   // the tiles must not flip effects in and out - see fg_hold)
                    if (g_fg_room[i].n == g_fg_tile[t].room && g_fg_room[i].count > 0) {
                        if (now - g_fg_room[i].last_tile >= 800) { g_fg_room[i].last_tile = now; fg_tile(g_fg_room[i], g_fg_tile[t].kind); }
                        break;
                    }
            }
            g_fg_in[t] = in;
        }
        int ri = fg_room_at(p);
        if (ri < 0) { if (g_fg_nh || g_fg_run_room >= 0) fg_stop(g, now); fg_drops(now); return; }
        FgRoom &R = g_fg_room[ri];
        const FgEff *e = fg_cur(R);
        if (!e) return;
        // the request shown: the effect's own, or its recoloured copy (a loader number, recoloured as it loads)
        int req = e->req;
        if (R.mode > 0) {
            FxColour c = {R.hue, 100, 100, R.mode - 1};
            int cr = fx_colour_req(9300 + ri, e->req, c);
            if (cr > 0) req = cr; else sprintf_s(g_fg_note, "no colour slot left - shown in its own colours");
        }
        int key = ((ri * 7 + R.sel) * 11 + (R.part + 1)) * 4 + (R.size % 3);
        key = key * 31 + req;
        if (g_fg_run_room != ri || g_fg_run_key != key) { fg_stop(g, now); g_fg_run_room = ri; g_fg_run_key = key; g_fg_run_req = req; g_fg_note[0] = 0; }
        fg_drops(now);
        if (!fg_hold(g.mgr, req)) { sprintf_s(g_fg_note, "loading... (wait a moment)"); return; }
        fg_matrix(R, *e);
        int own = ofx_spare(FG_TAG);
        if (own < 0) { sprintf_s(g_fg_note, "no free effect owner (4 fighters in the match)"); return; }
        ofx_spare_fill(g, own, g_fg_m);
        bool any = false;
        for (int k = 0; k < g_fg_nh; k++) if (fx_alive(g, g_fg_h[k])) { any = true; g.move(g_fg_h[k], g_fg_m); sfx_pin(g, g_fg_h[k], g_fg_m); }
        if (any) return;
        if (el_fx_kind(req) != 3) return;                             // still loading
        if (g_fg_fail > 240) return;                                 // nothing of it starts here: tried for 4 s
        g_fg_nh = 0;
        for (int k = 0; k < e->nparts && g_fg_nh < 8; k++) {
            if (R.part >= 0 && k != R.part) continue;
            unsigned h = g.start(g.mgr, own, req, e->parts[k], g_fg_m, 0);
            if (h == FX_NONE) continue;
            g.loop(h);
            sfx_pin(g, h, g_fg_m);
            g_fg_h[g_fg_nh++] = h;
        }
        if (!g_fg_nh) { if (++g_fg_fail == 240) { sprintf_s(g_fg_note, "this part does not start floating"); logf("effect gallery: room %d effect %d (skill %d) part %d - nothing started", R.n, req, e->skill, R.part); } }
        else logf("effect gallery: room %d - effect %d (skill %d) %d part(s) floating%s", R.n, req, e->skill, g_fg_nh, R.kind == 1 ? " on the crate" : "");
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void fg_draw() {                                          // render thread: the label panel while player 1 is in a gallery room
    if (g_fg_nr <= 0 || !g_in_match || ed_online()) return;
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage || _stricmp(stage, g_fg_file)) return;
    ULONG_PTR a = cwo_actors()[0];
    if (!a || !*(int *)(a + 0x20)) return;
    int ri = fg_room_at((const float *)(a + 0x12E40));
    if (ri < 0) return;
    const FgRoom &R = g_fg_room[ri];
    const FgEff *e = fg_cur(R);
    if (!e) return;
    int glyphs = *(int *)(g_base + RVA_GLYPHS), cap = *(int *)(g_base + RVA_GLYPH_CAP);
    if (glyphs > cap - 300 || *(int *)(g_base + RVA_OFS_X) != 0 || *(int *)(g_base + RVA_OFS_Y) != 0) return;
    int *space = (int *)(g_base + RVA_FONT_SPACE), *gap = (int *)(g_base + RVA_FONT_GAP);
    int *fh = (int *)(g_base + RVA_FONT_H), *fw = (int *)(g_base + RVA_FONT_W), *x0 = (int *)(g_base + RVA_FONT_X0);
    DWORD *rgba = (DWORD *)(g_base + RVA_FONT_RGBA);
    int s_space = *space, s_gap = *gap, s_h = *fh, s_w = *fw, s_x0 = *x0;
    DWORD s_rgba[4]; memcpy(s_rgba, rgba, sizeof(s_rgba));
    PFN_TEXT text = (PFN_TEXT)(g_base + RVA_TEXT);
    auto put = [&](int px, int py, const char *s, DWORD col, int h, int w) {       // narrowed until it fits the panel (no overlap)
        int n = (int)strlen(s);
        while (w > 3 && n * (w + 1) > 232) w--;
        *space = 0; *gap = 2; *fh = h; *fw = w; set_rgba(rgba, 0xFF000000); text(px + 1, py + 1, s); set_rgba(rgba, col); text(px, py, s); };
    static const DWORD SCHOOL_COL[7] = {0xFFE0E0E0, 0xFFFFA0A0, 0xFFF0F0A0, 0xFFA0F0A0, 0xFFA0A0FF, 0xFFFFA0F0, 0xFFD8DCE4};
    const int PY = 32 + ah_top_free();
    __try {
        const char *rec = *(const char **)(g_base + 0x4bdc50);
        int sch = rec ? *(const short *)(rec + 0x90 * (ULONG_PTR)e->skill + 0x12) : 0;
        int shown = rec ? *(const short *)(rec + 0x90 * (ULONG_PTR)e->skill + 0x02) : e->skill;
        DWORD col = SCHOOL_COL[sch >= 0 && sch <= 6 ? sch : 0];
        game_box(196, PY, 248, R.kind == 1 ? 96 : 86, 0xB0000000);
        game_box(196, PY, 248, 2, col);
        char l[96];
        if (R.kind == 1) sprintf_s(l, "EFFECT GALLERY - ON AN OBJECT   %d / %d", R.sel + 1, R.count);
        else sprintf_s(l, "EFFECT GALLERY - ROOM %d / %d   effect %d of %d", R.n, 137, R.sel + 1, R.count);
        put(204, PY + 5, l, col, 12, 6);
        sprintf_s(l, "SKILL ID %03d  %.28s", shown, sc_skill_name(e->skill));
        put(204, PY + 20, l, 0xFFFFFFFF, 14, 7);
        int pack = -1;
        unsigned char *ent = fx_ei_find(e->req);
        if (ent) pack = *(unsigned short *)(ent + 2);
        char also[48] = "";
        for (int u = 0, n = 0; u < e->nusers && n < 2; u++) if (e->users[u] != e->skill) {
            char one[20]; sprintf_s(one, "%s%d", n ? ", " : "  also skill ", rec ? *(const short *)(rec + 0x90 * (ULONG_PTR)e->users[u] + 0x02) : e->users[u]);
            strcat_s(also, one); n++;
        }
        if (pack >= 0) sprintf_s(l, "from: %s  effect %d  Effect\\a%d.e%s", sch >= 0 && sch < 7 ? EL_SCHOOL[sch] : "", e->req, pack, also);
        else sprintf_s(l, "from: %s  effect %d%s", sch >= 0 && sch < 7 ? EL_SCHOOL[sch] : "", e->req, also);
        put(204, PY + 37, l, 0xFFC8C8C8, 10, 5);
        if (R.part < 0) {
            char pl[48] = "";
            for (int k = 0; k < e->nparts; k++) { char one[12]; sprintf_s(one, "%s%d", k ? "+" : "", e->parts[k]); strcat_s(pl, one); }
            sprintf_s(l, "PART: ALL (%s) - PART steps through them", pl);
        } else sprintf_s(l, "PART %d: %s", e->parts[R.part], FG_PART_NAME[e->parts[R.part] & 7]);
        put(204, PY + 49, l, 0xFFFFE080, 10, 5);
        if (R.mode) sprintf_s(l, "COLOR: %s  hue %d   SIZE x%.1f", FG_MODE_NAME[R.mode & 3], R.hue, FG_SIZES[R.size % 3]);
        else sprintf_s(l, "COLOR: the game's own   SIZE x%.1f", FG_SIZES[R.size % 3]);
        put(204, PY + 61, l, 0xFFC8C8C8, 10, 5);
        if (R.kind == 1) {
            sprintf_s(l, "POINT: %s%s", g_fg_np ? g_fg_pt[R.point % g_fg_np].name : "-", g_fg_obj ? " of the crate" : g_fg_obj_gone ? " (the crate is broken)" : " (no crate found)");
            put(204, PY + 73, l, 0xFF80E0FF, 10, 5);
        }
        if (g_fg_note[0]) put(204, PY + (R.kind == 1 ? 84 : 73), g_fg_note, 0xFFFF9080, 9, 5);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    memcpy(rgba, s_rgba, sizeof(s_rgba));
    *space = s_space; *gap = s_gap; *fh = s_h; *fw = s_w; *x0 = s_x0;
}

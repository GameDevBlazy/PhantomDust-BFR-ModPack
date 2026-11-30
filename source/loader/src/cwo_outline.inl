// ---- v5.213 OUTLINES (owner 2026-11-29).
// Offline matches only, display only. Independently authored. CwoOutline.txt in the loader folder:
//   STAGE obj PREFIX SKILL PART  x0 y0 z0 x1 y1 z1  PER_EDGE SIZE%
//       every object named PREFIX* gets SKILL's effect PART along the 12 edges of its box (x0..x1 / y0..y1 / z0..z1 in the
//       object's own units), PER_EDGE points per edge (1-6) plus the corners; the outline turns and moves with the object
//       (a moving platform keeps its outline)
//   STAGE zone SKILL PART SIZE%  x0 z0 x1 z1 y0 y1
//       a fighter inside the box (PD world units) is outlined over the whole body: the effect on his skeleton's joints
// Game facts (recorded; cwo_stagefx.inl, cwo_outfitfx.inl, memory pd-effect-instances): the game's own effect instances - start
// FUN_14018a040(manager, owner, request, part, matrix, 0), loop / move, pinned to a matrix that lives as long as the effect
// (sfx_pin); parts 1 (flying) and 3 (hit) follow the matrix, part 0 hangs on the owner's hand; request of skill N =
// g.effect_of(its profile, N); a fighter's joints: manager + 0xF070 + 0x800 * owner, entry +8, bone b at + (b + 1) * 0x40,
// position at +48; an object's place +0x1E0 and turn +0x1EC (cwo_forge.inl; the turn matrix f_rotmat, rows = its axes).
struct OlLine { char file[16]; int zone; char prefix[16]; int skill, part, per, size; float b[6]; };
struct OlInst { unsigned h; int fail; __declspec(align(16)) float m[16]; };
static const int OL_MAX = 160;
static OlLine g_ol[16];
static int g_ol_n = -1;
static OlInst g_oli[OL_MAX];
static char g_ol_stage[16];
static int g_ol_nobj = -1, g_ol_obj[16][16], g_ol_objn[16];
static unsigned g_ol_logs;

static void ol_load() {
    g_ol_n = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoOutline.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") == 0 && fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp) && g_ol_n < 16) {
            if (line[0] == '#') continue;
            OlLine o = {};
            char kind[8] = "";
            if (sscanf_s(line, "%15s %7s", o.file, (unsigned)sizeof(o.file), kind, (unsigned)sizeof(kind)) < 2) continue;
            const char *q = strstr(line, kind) + strlen(kind);
            bool ok = false;
            if (!_stricmp(kind, "obj")) {
                ok = sscanf_s(q, "%15s %d %d %f %f %f %f %f %f %d %d", o.prefix, (unsigned)sizeof(o.prefix), &o.skill, &o.part,
                              &o.b[0], &o.b[1], &o.b[2], &o.b[3], &o.b[4], &o.b[5], &o.per, &o.size) == 11;
                if (o.per < 1) o.per = 1; if (o.per > 6) o.per = 6;
            } else if (!_stricmp(kind, "zone")) {
                o.zone = 1;
                ok = sscanf_s(q, "%d %d %d %f %f %f %f %f %f", &o.skill, &o.part, &o.size, &o.b[0], &o.b[1], &o.b[2], &o.b[3], &o.b[4], &o.b[5]) == 9;
            }
            if (ok && (o.skill <= 0 || o.part < 0 || o.part > 5 || o.size < 5 || o.size > 500)) ok = false;
            if (!ok) { logf("outlines: line refused: %s", line); continue; }
            g_ol[g_ol_n++] = o;
        }
        fclose(fp);
    }
    logf("outlines: %d line(s)%s", g_ol_n, g_ol_n ? "" : " - off");
}

static int ol_zone_skill(ULONG_PTR a) {                          // the skill of the outline pad fighter a stands on (0 none)
    if (g_ol_n <= 0 || !a || !g_in_match || ed_online()) return 0;
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage) return 0;
    __try {
        const float *fp = (const float *)(a + ACTOR_POS);
        for (int l = 0; l < g_ol_n; l++) {
            const OlLine &L = g_ol[l];
            if (!L.zone || _stricmp(L.file, stage)) continue;
            if (fp[0] >= fminf(L.b[0], L.b[2]) && fp[0] <= fmaxf(L.b[0], L.b[2]) && fp[2] >= fminf(L.b[1], L.b[3]) && fp[2] <= fmaxf(L.b[1], L.b[3]) &&
                fp[1] >= L.b[4] && fp[1] <= L.b[5]) return L.skill;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}

static void ol_stop_all(const FxGame &g) {
    for (int i = 0; i < OL_MAX; i++) { if (fx_alive(g, g_oli[i].h)) g.stop(g_oli[i].h); g_oli[i].h = FX_NONE; g_oli[i].fail = 0; }
}

static void ol_put(const FxGame &g, int slot, int owner, int req, int part, const float *pos, float sc) {
    if (slot >= OL_MAX) return;
    OlInst &in = g_oli[slot];
    memset(in.m, 0, sizeof(in.m));
    in.m[0] = in.m[5] = in.m[10] = sc; in.m[15] = 1.0f;
    in.m[12] = pos[0]; in.m[13] = pos[1]; in.m[14] = pos[2];
    if (fx_alive(g, in.h)) { g.move(in.h, in.m); sfx_pin(g, in.h, in.m); return; }
    if (in.fail > 120) return;
    unsigned h = g.start(g.mgr, owner, req, part, in.m, 0);
    if (h == FX_NONE) {
        if (++in.fail == 20) { typedef INT64 (__fastcall *PFN_FX_LOAD)(ULONG_PTR, int, int); ((PFN_FX_LOAD)(g_base + 0x189e80))(g.mgr, req, 0); }
        return;
    }
    g.loop(h); sfx_pin(g, h, in.m);
    in.h = h; in.fail = 0;
}
static void ol_hide(const FxGame &g, int slot) {
    if (slot < OL_MAX && fx_alive(g, g_oli[slot].h)) { g.stop(g_oli[slot].h); g_oli[slot].h = FX_NONE; }
}

static void ol_step() {                                           // game thread, every drawn frame (after the movers)
    if (g_ol_n < 0) ol_load();
    if (g_ol_n == 0) return;
    FxGame g;
    if (!fx_game(&g)) return;
    char buf[16];
    const char *stage = (g_in_match && !ed_online()) ? zn_stage_name(buf, sizeof(buf)) : NULL;
    int ph = 0; __try { ph = *(int *)(g_base + 0x4bc950); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (ph < 1 || ph > 8) stage = NULL;                          // a real match only, not the stage preview / the match end
    if (!stage || _stricmp(stage, g_ol_stage)) {
        __try { ol_stop_all(g); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        strncpy_s(g_ol_stage, stage ? stage : "", _TRUNCATE);
        g_ol_nobj = -1;
        if (!stage) return;
    }
    __try {
        void **inst = *(void ***)(g_base + RVA_INSTANCES);
        int n = *(unsigned short *)(g_base + RVA_INSTANCE_COUNT);
        if (g_ol_nobj < 0 && inst && n > 0) {
            g_ol_nobj = 0;
            for (int l = 0; l < g_ol_n; l++) {
                g_ol_objn[l] = 0;
                if (_stricmp(g_ol[l].file, stage) || g_ol[l].zone) continue;
                g_ol_objn[l] = mv_find(inst, n, g_ol[l].prefix, g_ol_obj[l], 16);
                g_ol_nobj += g_ol_objn[l];
                logf("outlines: '%s*' %d object(s) outlined with skill %d part %d on %s", g_ol[l].prefix, g_ol_objn[l], g_ol[l].skill, g_ol[l].part, stage);
            }
        }
        int slot = 0;
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 4) nf = 4;
        for (int l = 0; l < g_ol_n && slot < OL_MAX; l++) {
            const OlLine &L = g_ol[l];
            if (_stricmp(L.file, stage)) continue;
            short prof = *(short *)(g.skills + 0x14 + (ULONG_PTR)L.skill * 0x90);
            int req = prof > 0 ? g.effect_of(prof, L.skill) : 0;
            if (req <= 0) continue;
            float sc = L.size / 100.0f;
            // in game 2026-11-29: on a fighter's own owner number an effect's parts hang on that fighter's joints (the outline followed the
            // fighter, not the object); on a free owner number some parts (Bullet of Fire 1, Psycho Wave 3) are not drawn - the ones the
            // stage effects already show this way are used (Freeze Gas 183 part 1, Ice Storm 104, Glacial Wall 123, Dense Fog 192)
            if (!L.zone) {                                       // the box edges of every object, in its own frame
                for (int j = 0; j < g_ol_objn[l] && slot < OL_MAX; j++) {
                    int i = g_ol_obj[l][j];
                    if (!inst || i >= n || !inst[i]) continue;
                    const char *o = (const char *)inst[i];
                    const float *p = (const float *)(o + OBJ_POS);
                    const int *ri = (const int *)(o + OBJ_ROT);
                    float r[3] = {(float)ri[0] / ANGLE_UNITS, (float)ri[1] / ANGLE_UNITS, (float)ri[2] / ANGLE_UNITS}, M[9];
                    f_rotmat(r, M);
                    const float *b = L.b;
                    for (int e = 0; e < 12 && slot < OL_MAX; e++) {
                        int axis = e / 4, c = e % 4;                 // edges along x, y, z; c picks the other two ends
                        for (int k = 0; k <= L.per && slot < OL_MAX; k++) {
                            if (k == L.per && axis != 0) continue;   // corners once (on the x edges)
                            float t = (float)k / L.per, q[3];
                            int a1 = (axis + 1) % 3, a2 = (axis + 2) % 3;
                            q[axis] = b[axis] + (b[3 + axis] - b[axis]) * t;
                            q[a1] = (c & 1) ? b[3 + a1] : b[a1];
                            q[a2] = (c & 2) ? b[3 + a2] : b[a2];
                            if (axis != 0 && k == 0) continue;       // the x edges already hold these corners
                            float w[3];
                            for (int d = 0; d < 3; d++) w[d] = p[d] + q[0] * M[d] + q[1] * M[3 + d] + q[2] * M[6 + d];
                            ol_put(g, slot++, spx_owner(g), req, L.part, w, sc);
                        }
                    }
                }
            } else if (false) {                                  // v5.214.5: a fighter on a pad wears it the Create an Outfit way (ol_zone_skill)
                for (int f = 0; f < nf; f++) {
                    ULONG_PTR a = acts[f];
                    int base_slot = slot; slot += 24;
                    bool in = false;
                    const float *fp = NULL;
                    if (a && *(int *)(a + ACTOR_ACTIVE)) {
                        fp = (const float *)(a + ACTOR_POS);
                        in = fp[0] >= fminf(L.b[0], L.b[2]) && fp[0] <= fmaxf(L.b[0], L.b[2]) && fp[2] >= fminf(L.b[1], L.b[3]) &&
                             fp[2] <= fmaxf(L.b[1], L.b[3]) && fp[1] >= L.b[4] && fp[1] <= L.b[5];
                    }
                    if (!in) { for (int k = 0; k < 24; k++) ol_hide(g, base_slot + k); continue; }
                    int pidx = *(int *)(a + 0x14);
                    ULONG_PTR jb = *(ULONG_PTR *)(g.mgr + 0xF070 + 0x800 * (ULONG_PTR)pidx + 8);
                    int k = 0;
                    if (!jb) {                                    // v5.213 (in game: the joint table is empty outside skill use) - the body's
                        // shape instead: rings at the feet, knees, waist, chest, shoulders and head, turned with the fighter (a fighter
                        // is about 34 units tall), 24 points that follow him
                        static const float RING[6][3] = {{2.0f, 6.0f, 5}, {9.0f, 5.0f, 4}, {16.0f, 6.0f, 4}, {22.0f, 7.0f, 4}, {27.0f, 8.0f, 4}, {33.0f, 3.5f, 3}};
                        float face = (float)*(int *)(a + ACTOR_FACING) / 65536.0f * 6.2831853f;
                        for (int ri = 0; ri < 6 && k < 24; ri++) {
                            int n = (int)RING[ri][2];
                            for (int j = 0; j < n && k < 24; j++) {
                                float an = face + 6.2831853f * j / n + ri * 0.4f;
                                float q[3] = {fp[0] + RING[ri][1] * cosf(an), fp[1] + RING[ri][0], fp[2] + RING[ri][1] * sinf(an)};
                                ol_put(g, base_slot + k++, spx_owner(g), req, L.part, q, sc);   // a free owner number: the point stays where it is put
                            }
                        }
                    }
                    for (int bone = 0; jb && bone < 64 && k < 24; bone += 2) {   // every 2nd joint, up to 24 points over the body
                        if (!jb) break;
                        const float *q = (const float *)(jb + (ULONG_PTR)(bone + 1) * 0x40 + 48);
                        float dx = q[0] - fp[0], dy = q[1] - fp[1], dz = q[2] - fp[2];
                        if (dx * dx + dy * dy + dz * dz > 3600.0f || (q[0] == 0 && q[1] == 0 && q[2] == 0)) continue;
                        ol_put(g, base_slot + k++, pidx, req, L.part, q, sc);
                    }
                    static ULONGLONG s_ol_log[4];
                    if (f < 4 && GetTickCount64() > s_ol_log[f]) {
                        s_ol_log[f] = GetTickCount64() + 5000;
                        int live = 0; for (int q = 0; q < k; q++) if (fx_alive(g, g_oli[base_slot + q].h)) live++;
                        logf("outlines: fighter %d on the pad - owner %d, joint table %p, %d joint point(s), %d effect(s) running (request %d part %d)",
                             f + 1, pidx, (void *)jb, k, live, req, L.part);
                    }
                    for (; k < 24; k++) ol_hide(g, base_slot + k);
                }
            }
        }
        for (; slot < OL_MAX; slot++) ol_hide(g, slot);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_ol_logs++ < 5) logf("outlines: a fighter or object could not be read - skipped this frame");
    }
}

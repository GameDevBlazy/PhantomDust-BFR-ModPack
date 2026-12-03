// ---- v5.232.0 FOOTPRINTS IN THE SAND (owner 2026-12-02; "I can't wait to see footprints").
// Game facts (Ghidra full pass 065 via pd_fn, clean exe 9ba7411b; MODLOG 2026-12-02): every fighter's feet are checked each frame by
// FUN_140230790 (its foot records at rec + 0x80 + 0x58 * foot: +0 the foot joint's matrix pointer, +8 the foot's world position);
// when a foot touches the ground FUN_140256390 finds the collision triangle under it and returns its kind, and the call at exe
// 0x230aaf (the other at 0x230c9c) hands it to FUN_140230cd0(rec, kind) - the footfall: the step sound (table 0x1402f6270) and the
// step effect (kinds 3 / 9 / 12 = pdvkPlySandType1, the sand puff; 5 / 6 / 8 / 11 / 21 dust; 13 water). rec + 0x128 = the foot
// (0 / 1), rec + 0x60 = the fighter number, rec + 100 = 0 for a fighter (non-zero: another kind of body).
// What this does: both calls go through fpr_footfall (after the game's own step is done); a footfall on a SAND kind (CwoFootprints
// .txt, default 12 / 9 / 3) is queued, and every frame the next print of the stage's footprint pool (stage objects named PREFIX*,
// e.g. Crash Site's 24 'fp_') is moved there (object set-position / set-rotation, as the moving objects of cwo_movers.inl), its toe
// along the fighter's stride; after LIFE seconds it sinks SINK units into the sand over FADE seconds and is parked under the map.
// CwoFootprints.txt:  STAGE PREFIX [life=8] [fade=3] [sink=1.2] [kinds=12,9,3] [gap=5] [mute=1]
// Offline matches only (display only: the prints have no collision you can stand on and are not liftable). MODS.
struct FpLine { char file[16], prefix[16]; float life, fade, sink, gap; unsigned kinds; int mute; };
struct FpPrint { int inst; float p[3], yaw; ULONGLONG t; bool live; };
struct FpEvent { int fighter, foot; float p[3]; };
static FpLine g_fp[16];
static int g_fp_n = -1;
static FpPrint g_fpp[64];
static int g_fpp_n, g_fpp_next, g_fp_line = -1;
static char g_fp_stage[16];
static FpEvent g_fpq[32];
static volatile LONG g_fpq_n;
static float g_fp_last[8][2][3];                                 // per fighter, per foot: where its last print went
static bool g_fp_have[8][2];
static float g_fp_lastyaw[8];
static int g_fp_hook = 0;                                        // 1 the footfall goes through the loader, -1 refused
static unsigned g_fp_logs;
typedef void(__fastcall *PFN_FP_STEP)(ULONG_PTR, unsigned char);
static PFN_FP_STEP g_fp_orig;
static const ULONG_PTR FP_SITE_A = 0x230aaf, FP_SITE_B = 0x230c9c, FP_TARGET = 0x230cd0;

static void fpr_load() {
    g_fp_n = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoFootprints.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") != 0 || !fp) return;
    char line[256];
    while (fgets(line, sizeof(line), fp) && g_fp_n < 16) {
        if (line[0] == '#') continue;
        FpLine L = {};
        int used = 0;
        if (sscanf_s(line, "%15s %15s%n", L.file, (unsigned)sizeof(L.file), L.prefix, (unsigned)sizeof(L.prefix), &used) < 2) continue;
        L.life = 8.0f; L.fade = 3.0f; L.sink = 1.2f; L.gap = 5.0f; L.kinds = (1u << 12) | (1u << 9) | (1u << 3);
        const char *q = line + used;
        char tok[64]; int adv = 0;
        while (sscanf_s(q, " %63s%n", tok, (unsigned)sizeof(tok), &adv) == 1) {
            q += adv;
            float a;
            if (sscanf_s(tok, "life=%f", &a) == 1 && a > 0.5f && a < 120) L.life = a;
            else if (sscanf_s(tok, "fade=%f", &a) == 1 && a >= 0 && a < 60) L.fade = a;
            else if (sscanf_s(tok, "sink=%f", &a) == 1 && a >= 0 && a < 20) L.sink = a;
            else if (sscanf_s(tok, "gap=%f", &a) == 1 && a >= 0 && a < 40) L.gap = a;
            else if (sscanf_s(tok, "mute=%f", &a) == 1) L.mute = a != 0;   // v5.233.6 sand steps make no sound / puff on this stage
            else if (!strncmp(tok, "kinds=", 6)) {
                L.kinds = 0;
                for (const char *c = tok + 6; *c;) { int k = atoi(c); if (k >= 0 && k < 32) L.kinds |= 1u << k; while (*c && *c != ',') c++; if (*c) c++; }
            } else if (tok[0] == '#') break;
        }
        g_fp[g_fp_n++] = L;
    }
    fclose(fp);
    logf("footprints: %d stage line(s)", g_fp_n);
}

static void __fastcall fpr_footfall(ULONG_PTR rec, unsigned char kind) {   // game thread, inside the fighters' foot check
    // v5.233.6 (owner 2026-12-02 on the Crash Site: "the sand texture that we're standing on is making all type of sound effects noises.
    // Please remove that sound effect from that texture. It's terrible hearing it"): FUN_140230cd0 is the footfall's sound (table
    // 0x1402f6270) and puff - on a stage whose footprint line has mute=1, a step on one of its print kinds skips it (the print stays)
    bool mute_ = false;
    __try { mute_ = g_fp_line >= 0 && g_fp[g_fp_line].mute && (g_fp[g_fp_line].kinds & (1u << (kind & 31))) && *(int *)(rec + 100) == 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    // v5.233.12 (owner 2026-12-02): every footfall the mute lets through on a
    // mute stage is logged (the first 40 per stage), with the calling site (exe+230aaf floor ray / exe+230c9c nearest object)
    __try {
        static int s_n, s_line = -2;
        if (g_fp_line != s_line) { s_line = g_fp_line; s_n = 0; }
        if (!mute_ && g_fp_line >= 0 && g_fp[g_fp_line].mute && *(int *)(rec + 100) == 0 && s_n < 40) {
            s_n++;
            logf("footprints: footfall NOT muted - kind %d, fighter %d, foot %d, from exe+%llx", (int)kind, *(int *)(rec + 0x60),
                 *(int *)(rec + 0x128), (unsigned long long)((ULONG_PTR)_ReturnAddress() - g_base));
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (!mute_) g_fp_orig(rec, kind);                            // the game's own step first (sound, puff)
    __try {
        if (g_fp_line < 0 || !(g_fp[g_fp_line].kinds & (1u << (kind & 31)))) return;
        if (*(int *)(rec + 100) != 0) return;                    // fighters only
        int fighter = *(int *)(rec + 0x60), foot = *(int *)(rec + 0x128);
        if (fighter < 0 || fighter > 7 || foot < 0 || foot > 1) return;
        // v5.232.1 (in game 12-02 round 19: every print logged near (0, 0, 0)): the foot record's +8 is the foot's place RELATIVE to
        // its fighter (FUN_140124780 takes the fighter's own matrix off) - the world place = the fighter's position + it
        const float *rel = (const float *)(rec + 0x80 + 0x58 * (ULONG_PTR)foot + 8);
        ULONG_PTR act = cwo_actors()[fighter & 7];
        if (!act) return;
        const float *ap = (const float *)(act + 0x12E40);
        float p[3] = {ap[0] + rel[0], ap[1] + rel[1], ap[2] + rel[2]};
        if (!_finite(p[0]) || !_finite(p[1]) || !_finite(p[2]) || fabsf(rel[0]) > 30.0f || fabsf(rel[2]) > 30.0f) return;
        LONG k = g_fpq_n;
        if (k >= 32) return;
        FpEvent &e = g_fpq[k];
        e.fighter = fighter; e.foot = foot; e.p[0] = p[0]; e.p[1] = p[1]; e.p[2] = p[2];
        g_fpq_n = k + 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void fpr_install() {                                       // once: both footfall calls through the loader (refused unless stock)
    if (g_fp_hook) return;
    g_fp_orig = (PFN_FP_STEP)(g_base + FP_TARGET);
    bool a = mv_hook_call(FP_SITE_A, FP_TARGET, (void *)fpr_footfall);
    bool b = mv_hook_call(FP_SITE_B, FP_TARGET, (void *)fpr_footfall);
    g_fp_hook = a ? 1 : -1;
    logf("footprints: the footfall calls (exe+%llx %s, exe+%llx %s)", (unsigned long long)FP_SITE_A, a ? "hooked" : "not stock - off",
         (unsigned long long)FP_SITE_B, b ? "hooked" : "not stock - left alone");
}

static void fpr_put(int i, const float *p, float yaw) {
    void **inst = *(void ***)(g_base + RVA_INSTANCES);
    int n = *(unsigned short *)(g_base + RVA_INSTANCE_COUNT);
    if (!inst || i < 0 || i >= n || !inst[i]) return;
    char *o = (char *)inst[i];
    const int *ri = (const int *)(o + OBJ_ROT);
    float rr[3] = {(float)ri[0] / ANGLE_UNITS, yaw, (float)ri[2] / ANGLE_UNITS};
    float pp[3] = {p[0], p[1], p[2]};
    PFN_SETPOS sp = *(PFN_SETPOS *)(*(char **)o + VT_SET_POSITION);
    PFN_SETROT sr = *(PFN_SETROT *)(*(char **)o + VT_SET_ROTATION);
    sp(o, pp); sr(o, rr);
}

static void fpr_step() {                                          // game thread, every drawn frame (after mv_step)
    if (g_fp_n < 0) fpr_load();
    if (g_fp_n <= 0) return;
    if (!g_fp_hook) fpr_install();
    char buf[16];
    const char *stage = (g_in_match && !ed_online()) ? zn_stage_name(buf, sizeof(buf)) : NULL;
    int li = -1;
    if (stage) for (int i = 0; i < g_fp_n; i++) if (!_stricmp(g_fp[i].file, stage)) { li = i; break; }
    if (li < 0 || _stricmp(stage, g_fp_stage)) {                 // a new match / stage: find the pool again
        g_fp_line = -1; g_fpp_n = 0; g_fpp_next = 0; g_fpq_n = 0;
        memset(g_fp_have, 0, sizeof(g_fp_have));
        strncpy_s(g_fp_stage, li >= 0 ? stage : "", _TRUNCATE);
        if (li < 0) return;
        __try {
            void **inst = *(void ***)(g_base + RVA_INSTANCES);
            int n = *(unsigned short *)(g_base + RVA_INSTANCE_COUNT);
            int idx[64];
            int c = inst && n > 0 ? mv_find(inst, n, g_fp[li].prefix, idx, 64) : 0;
            for (int k = 0; k < c; k++) { FpPrint &P = g_fpp[k]; memset(&P, 0, sizeof(P)); P.inst = idx[k];
                                         const float *op = (const float *)((char *)inst[idx[k]] + OBJ_POS); P.p[0] = op[0]; P.p[1] = op[1]; P.p[2] = op[2]; }
            g_fpp_n = c;
        } __except (EXCEPTION_EXECUTE_HANDLER) { g_fpp_n = 0; }
        g_fp_line = g_fpp_n > 0 ? li : -1;
        // v5.232.2 (round 20: "a pool of 0" - looked up before the stage's objects had spawned): no pool yet -> look again next frame
        static unsigned s_tries;
        if (!g_fpp_n && ++s_tries < 1800) { g_fp_stage[0] = 0; return; }
        s_tries = 0;
        logf("footprints: %s - a pool of %d print(s) named %s*%s", stage, g_fpp_n, g_fp[li].prefix, g_fp_hook == 1 ? "" : " (footfall hook off)");
        return;
    }
    if (g_fp_line < 0) return;
    const FpLine &L = g_fp[g_fp_line];
    ULONGLONG now = GetTickCount64();
    __try {
        ULONG_PTR *acts = cwo_actors();
        LONG nq = g_fpq_n;
        for (LONG q = 0; q < nq && q < 32; q++) {                // the footfalls of this frame -> prints
            FpEvent e = g_fpq[q];
            float *lp = g_fp_last[e.fighter][e.foot];
            if (g_fp_have[e.fighter][e.foot] && hypotf(e.p[0] - lp[0], e.p[2] - lp[2]) < L.gap) continue;   // the same foot standing
            // the toe along the stride: from the other foot's last print (or this foot's), else the fighter's facing
            float yaw = g_fp_lastyaw[e.fighter];
            const float *op = g_fp_have[e.fighter][!e.foot] ? g_fp_last[e.fighter][!e.foot] : g_fp_have[e.fighter][e.foot] ? lp : NULL;
            if (op && hypotf(e.p[0] - op[0], e.p[2] - op[2]) > 2.0f) yaw = atan2f(e.p[0] - op[0], e.p[2] - op[2]);
            else if (acts && acts[e.fighter & 7]) yaw = (float)*(int *)(acts[e.fighter & 7] + 0x12E68) / ANGLE_UNITS;
            g_fp_lastyaw[e.fighter] = yaw;
            float ground = e.p[1];
            if (acts && acts[e.fighter & 7]) { float fy = *(float *)(acts[e.fighter & 7] + 0x12E40 + 4); if (_finite(fy) && fabsf(fy - e.p[1]) < 12.0f) ground = fy; }
            FpPrint &P = g_fpp[g_fpp_next];
            g_fpp_next = (g_fpp_next + 1) % g_fpp_n;
            P.p[0] = e.p[0]; P.p[1] = ground + 0.05f; P.p[2] = e.p[2]; P.yaw = yaw; P.t = now; P.live = true;
            fpr_put(P.inst, P.p, P.yaw);
            {   // v5.232.3 read back the print's own position (is it really there?)
                static unsigned s_rb;
                void **inst = *(void ***)(g_base + RVA_INSTANCES);
                if (s_rb < 12 && inst && inst[P.inst]) { const float *q = (const float *)((char *)inst[P.inst] + OBJ_POS); s_rb++;
                    logf("footprints: print %d (instance %d) now at (%.1f, %.1f, %.1f)", g_fpp_next, P.inst, q[0], q[1], q[2]); }
            }
            lp[0] = e.p[0]; lp[1] = e.p[1]; lp[2] = e.p[2]; g_fp_have[e.fighter][e.foot] = true;
            if (g_fp_logs < 40) { g_fp_logs++; logf("footprints: fighter %d foot %d at (%.0f, %.1f, %.0f), toe %.0f deg", e.fighter, e.foot, P.p[0], P.p[1], P.p[2], yaw * 57.2958f); }
        }
        g_fpq_n = 0;
        for (int k = 0; k < g_fpp_n; k++) {                      // ageing: sink, then park under the map
            FpPrint &P = g_fpp[k];
            if (!P.live) continue;
            float age = (now - P.t) / 1000.0f, rest = L.life - L.fade;
            if (age >= L.life) { P.live = false; float park[3] = {P.p[0], P.p[1] - 40.0f, P.p[2]}; fpr_put(P.inst, park, P.yaw); continue; }   // v5.232.5 parked just under the sand (300 under = below the fall-out line)
            if (age > rest && L.fade > 0) {
                float p2[3] = {P.p[0], P.p[1] - L.sink * (age - rest) / L.fade, P.p[2]};
                fpr_put(P.inst, p2, P.yaw);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_fp_logs++ < 3) logf("footprints: a print could not be moved - off for this match");
        g_fp_line = -1;
    }
}

// ---- v5.232.0 TEST WALK (owner 2026-12-02). The agent's offline test sessions cannot press a stick (CwoAutoPad drives buttons only), so a test-only file walks
// player 1 for a shot: CwoTestWalk.txt  STAGE X0 Z0 X1 Z1 SECONDS [DELAY]  - after DELAY seconds of the match player 1 is moved along
// the line (the fighter update's own move queue, mv_shift_fighter: inside the update, no sweep), turned along it (actor +0x12E68), with
// the game's own slow walk playing (animation slot 11 WALK_SLOW, ED_ANIM / table 0x1402db400; set through FUN_140257310 as the Effect
// Lab's motions, again whenever the fight's standing logic takes him back). His feet are animated, so the game's own footfalls fire.
// Offline only; the file is a test switch (removed after the test, like CwoTestReload.txt).
struct TwLine { char file[16]; float a[2], b[2], secs, delay, y0; };
static TwLine g_tw;
static int g_tw_ok = -1;
static ULONGLONG g_tw_t0;
static char g_tw_stage[16];
static void tw_step() {
    if (g_tw_ok < 0) {
        g_tw_ok = 0;
        wchar_t path[MAX_PATH]; swprintf_s(path, MAX_PATH, L"%sCwoTestWalk.txt", g_dir);
        FILE *fp = NULL;
        if (_wfopen_s(&fp, path, L"r") == 0 && fp) {
            char line[200];
            while (fgets(line, sizeof(line), fp)) {
                if (line[0] == '#') continue;
                g_tw.delay = 0; g_tw.y0 = 0;
                if (sscanf_s(line, "%15s %f %f %f %f %f %f %f", g_tw.file, (unsigned)sizeof(g_tw.file), &g_tw.a[0], &g_tw.a[1], &g_tw.b[0], &g_tw.b[1],
                             &g_tw.secs, &g_tw.delay, &g_tw.y0) >= 6 && g_tw.secs > 1) { g_tw_ok = 1; break; }
            }
            fclose(fp);
            if (g_tw_ok) logf("test walk: %s (%.0f, %.0f) -> (%.0f, %.0f) in %.0f s after %.0f s", g_tw.file, g_tw.a[0], g_tw.a[1], g_tw.b[0], g_tw.b[1], g_tw.secs, g_tw.delay);
        }
    }
    if (g_tw_ok != 1) return;
    char buf[16];
    const char *stage = (g_in_match && !ed_online()) ? zn_stage_name(buf, sizeof(buf)) : NULL;
    if (!stage || _stricmp(stage, g_tw.file)) { g_tw_stage[0] = 0; return; }
    ULONGLONG now = GetTickCount64();
    if (_stricmp(g_tw_stage, stage)) { strncpy_s(g_tw_stage, stage, _TRUNCATE); g_tw_t0 = now; }
    float t = (now - g_tw_t0) / 1000.0f - g_tw.delay;
    if (t < 0 || t > g_tw.secs + 0.5f) return;
    __try {
        ULONG_PTR me = cwo_actors()[0];
        if (!me || !*(int *)(me + 0x20)) return;
        float u = t / g_tw.secs; if (u > 1) u = 1;
        float want[2] = {g_tw.a[0] + (g_tw.b[0] - g_tw.a[0]) * u, g_tw.a[1] + (g_tw.b[1] - g_tw.a[1]) * u};
        const float *p = (const float *)(me + 0x12E40);
        // v5.233.1 (owner 2026-12-02 on the round-38 clip: "he was teleporting all over the place ... from point A to point C, D, E, F,
        // G at the same time ... That is like mandatory"): the move was (where he should be - where he was READ), but the moves queued
        // earlier were not yet applied when he was read, so they piled up and overshot, and the 4 m re-placing threw him about. Now
        // he is placed once (the first 0.6 s, at the line's height) and after that each frame queues exactly one frame's step along
        // the line (want now - want last frame): A to B at an even pace, never re-placed.
        static float s_prev[2]; static bool s_have;
        if (t < 0.6f) { float p0[3] = {want[0], g_tw.y0 > 0.0f ? g_tw.y0 : p[1], want[1]}; mv_place_fighter(0, p0); s_prev[0] = want[0]; s_prev[1] = want[1]; s_have = true; return; }
        if (!s_have) { s_prev[0] = want[0]; s_prev[1] = want[1]; s_have = true; }
        float d[3] = {want[0] - s_prev[0], 0.0f, want[1] - s_prev[1]};
        s_prev[0] = want[0]; s_prev[1] = want[1];
        if (fabsf(d[0]) < 40.0f && fabsf(d[2]) < 40.0f) mv_shift_fighter(0, d);
        (void)p;
        float yaw = atan2f(g_tw.b[0] - g_tw.a[0], g_tw.b[1] - g_tw.a[1]);
        *(int *)(me + 0x12E68) = (int)(yaw * ANGLE_UNITS);
        const ULONG_PTR mo = me + 0x12f00;
        // v5.232.1 (round 19: the motion was set again every frame - the fight's standing logic takes it back each update): as the
        // Effect Lab's motions, it carries on at the time its track had reached (track *(motion + 0xa60) + 0x18), looping its length
        static float s_at; static int s_len;
        int cur = *(int *)(mo + 0xc4);
        ULONG_PTR trk = *(ULONG_PTR *)(mo + 0xa60);
        if (cur == 11 && trk) { float at = *(float *)(trk + 0x18); if (at >= 0.0f && at < 4000.0f) s_at = at; }
        if (u < 1 && cur != 11 && *(ULONG_PTR *)(mo + 0x108 + 11 * 0x10)) {
            typedef void(__fastcall *PFN_TW_MOT)(ULONG_PTR, int, int, float, int, float, float);
            if (!s_len) { s_len = *(int *)(me + 0x13014 + 11 * 0x10); if (s_len < 4 || s_len > 3000) s_len = 40; }
            ((PFN_TW_MOT)(g_base + 0x257310))(mo, 11, 0, 0.0f, 1, -1.0f, -1.0f);
            ULONG_PTR t2 = *(ULONG_PTR *)(mo + 0xa60);
            // v5.232.3 (round 22: "again at frame 0.0" every frame - the slot never stays, so its own time never ran): the walk's
            // time is the loader's clock (30 frames a second, looping the motion's length)
            if (t2) *(float *)(t2 + 0x18) = fmodf(t * 30.0f, (float)s_len);
            static unsigned s_n; if (s_n++ < 20) logf("test walk: WALK_SLOW (again at frame %.1f of %d, t %.1f s)", s_at, s_len, t);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// ---- v5.232.0 TEST CAMERA (owner 2026-12-02).
// The game's own event camera (cwo_freecam.inl facts, Ghidra batch_065): while *0x1404bc630 != 0 the battle draw FUN_14012bfc0 builds
// the view as a look-at from the eye *0x14059e150 to the target *0x14059e130. CwoTestCam.txt (a test switch, removed after a shot):
//     STAGE                                  the stage it plays on (first line)
//     T  EX EY EZ  TX TY TZ                  a key: at T seconds of the match the eye and the target (up to 32 keys, T rising)
// Between keys the camera glides (smoothstep). After the last key the game's camera comes back. Offline only.
struct TcamKey { float t, e[3], g[3]; };
static TcamKey g_tc[32];
static int g_tcam_n = -1, g_tcam_on;
static char g_tcam_file[16], g_tcam_stage[16];
static ULONGLONG g_tcam_t0;
static const ULONG_PTR TCAM_FLAG = 0x4bc630, TCAM_TGT = 0x59e130, TCAM_EYE = 0x59e150;
// v5.232.9 (rounds 26-28: the eye reached *0x14058bdf0 but the screen kept the fighter's view): the battle draw FUN_14012bfc0 builds
// the view from the event eye / target only while the event camera's MODE *0x140534798 != 0 (set 1-5 by FUN_140274e10 ... 140275590,
// 0 by FUN_140275650); its per-mode step (table 0x1402dd1a0, called from FUN_14012b110) runs only outside split screen
// (*0x1404bc9d4 == 0), so in Map Test (split screen, one view) nothing else writes them. Mode 1 while on, 0 again after.
static const ULONG_PTR TCAM_MODE = 0x534798;
static void tcam_step() {
    if (g_tcam_n < 0) {
        g_tcam_n = 0;
        wchar_t path[MAX_PATH]; swprintf_s(path, MAX_PATH, L"%sCwoTestCam.txt", g_dir);
        FILE *fp = NULL;
        if (_wfopen_s(&fp, path, L"r") == 0 && fp) {
            char line[200];
            while (fgets(line, sizeof(line), fp)) {
                if (line[0] == '#' || line[0] == '\n') continue;
                if (!g_tcam_file[0]) { sscanf_s(line, "%15s", g_tcam_file, (unsigned)sizeof(g_tcam_file)); continue; }
                TcamKey k;
                if (g_tcam_n < 32 && sscanf_s(line, "%f %f %f %f %f %f %f", &k.t, &k.e[0], &k.e[1], &k.e[2], &k.g[0], &k.g[1], &k.g[2]) == 7) g_tc[g_tcam_n++] = k;
            }
            fclose(fp);
            if (g_tcam_n) logf("test camera: %s, %d key(s), %.1f s", g_tcam_file, g_tcam_n, g_tc[g_tcam_n - 1].t);
        }
    }
    if (g_tcam_n <= 0) return;
    char buf[16];
    const char *stage = (g_in_match && !ed_online()) ? zn_stage_name(buf, sizeof(buf)) : NULL;
    int *flag = (int *)(g_base + TCAM_FLAG);
    int *mode = (int *)(g_base + TCAM_MODE);
    if (!stage || _stricmp(stage, g_tcam_file)) { if (g_tcam_on) { *flag = 0; *mode = 0; g_tcam_on = 0; } g_tcam_stage[0] = 0; return; }
    ULONGLONG now = GetTickCount64();
    if (_stricmp(g_tcam_stage, stage)) { strncpy_s(g_tcam_stage, stage, _TRUNCATE); g_tcam_t0 = now; }
    float t = (now - g_tcam_t0) / 1000.0f;
    if (t < g_tc[0].t || t > g_tc[g_tcam_n - 1].t) { if (g_tcam_on) { *flag = 0; *mode = 0; g_tcam_on = 0; logf("test camera: the game's camera back (t %.1f s)", t); } return; }
    int k = 0;
    while (k < g_tcam_n - 2 && t > g_tc[k + 1].t) k++;
    const TcamKey &a = g_tc[k], &b = g_tc[k + 1 < g_tcam_n ? k + 1 : k];
    float u = b.t > a.t ? (t - a.t) / (b.t - a.t) : 1.0f;
    if (u < 0) u = 0; if (u > 1) u = 1;
    u = u * u * (3.0f - 2.0f * u);
    float *eye = (float *)(g_base + TCAM_EYE), *tgt = (float *)(g_base + TCAM_TGT);
    for (int j = 0; j < 3; j++) { eye[j] = a.e[j] + (b.e[j] - a.e[j]) * u; tgt[j] = a.g[j] + (b.g[j] - a.g[j]) * u; }
    // v5.232.4 (rounds 20-23: the view never followed the keys): as the free camera (cwo_freecam.inl fc_write v5.227.1) every view is
    // drawn from its fighter's own camera - player 1's eye +0x13f2c / target +0x13f38 get the key too and its view matrix +0x13f50 is
    // rebuilt with the game's look-at FUN_1402912d0(out, target, eye)
    // v5.232.6 (round 25: still the game's view): every present fighter's camera gets the key (the view is drawn from the viewed
    // fighter's camera, which in Map Test need not be ed_player(0))
    __try {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        typedef void(__fastcall *PFN_TC_LOOKAT)(float *, const float *, const float *);
        for (int f = 0; f < nf; f++) {
            ULONG_PTR pa = acts[f];
            if (!pa || !*(int *)(pa + 0x20)) continue;
            memcpy((void *)(pa + 0x13f2c), eye, 12);
            memcpy((void *)(pa + 0x13f38), tgt, 12);
            ((PFN_TC_LOOKAT)(g_base + 0x2912d0))((float *)(pa + 0x13f50), tgt, eye);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (!g_tcam_on) { g_tcam_on = 1; logf("test camera: on (t %.1f s)", t); }
    *flag = 1;
    if (*(int *)(g_base + 0x4bc9d4) != 0) *mode = 1;           // split screen only (outside it the mode's own step would run)
}

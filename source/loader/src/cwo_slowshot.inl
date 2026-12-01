// ---- v5.213 SLOW-SHOT BOXES (owner 2026-11-29). Offline matches only.
// Independently authored. Boxes = CwoStageZones.txt lines of kind slowshot ("STAGE slowshot PERCENT b X0 Z0 X1 Z1 Y0 Y1").
// Game facts (Ghidra pass 065 + capstone, clean 9ba7411b, 2026-11-29): every skill object is stepped each frame by FUN_1402638d0,
// which counts its frames (+0x1C), keeps its last place (+0x140 = +0x100) and then jumps to its kind's update (the object's
// handler row +0x1E0, slot +8: attack kinds at 0x1403fb240 + kind * 0x18, other families at 0x1403fb190 + family * 0x18, set by
// FUN_140263a00). The object's matrix is +0xD0..+0x10F (place = +0x100); the shot update FUN_140264710 moves it by its speed
// (record +0x7E / +0x80 / 10.8 per frame) along +0xF0 and copies the matrix to its effect (handle +0x30).
// What this does: the update slots of those rows are replaced (in the game's own table, refused unless each holds a function of
// the exe) by wrappers that run the game's update and then, if the object was or is inside a slow box of the stage being played,
// keep only PERCENT of this frame's move (place = last place + move x PERCENT); its frame count is held back in the same measure,
// so a slowed shot lives long enough to leave the box. Runs inside the game's own step (no race with it).
typedef void(__fastcall *PFN_SS_UPD)(void *);
static const ULONG_PTR SS_ATK_TABLE = 0x3fb240, SS_FAM_TABLE = 0x3fb190;
static const int SS_NATK = 21, SS_NFAM = 7;
static PFN_SS_UPD g_slw_orig[SS_NATK + SS_NFAM];
static int g_slw_state;                                           // 1 on, -1 refused
static unsigned g_slw_logs;
struct SsAcc { ULONG_PTR obj; float acc; };
static SsAcc g_slw_acc[64];

static float ss_factor(const float *p) {                         // PERCENT / 100 of the first slow box holding p, else 1
    if (g_zn_n <= 0 || !g_in_match || ed_online()) return 1.0f;
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage) return 1.0f;
    for (int i = 0; i < g_zn_n; i++)
        if (g_zn[i].kind == ZN_SLOWSHOT && !_stricmp(g_zn[i].file, stage) && zn_in(g_zn[i], p)) return g_zn[i].v / 100.0f;
    return 1.0f;
}

static void hc_seen(char *o);                                    // v5.217 cwo_debrisbody.inl
// v5.230.2 RICOCHET WALLS (owner 2026-11-30): zone
// boxes of kind ricochet. Only objects moved by the game's own shot update (FUN_140264710: they fly along their matrix's forward row
// +0xF0 by their speed) bounce: melee, mines and area skills (other updates) pass through as before. A shot whose place enters the box
// is put back on its last place, and its forward row is mirrored across the face it came through (VALUE 0) or turned straight back
// (VALUE 1); the side row turns with it so the matrix stays a rotation; the effect follows at once.
static const ULONG_PTR RVA_SHOT_UPDATE = 0x264710;
static unsigned g_rc_logs;
static bool ss_is_shot(char *o) {
    ULONG_PTR row = *(ULONG_PTR *)(o + 0x1E0);
    ULONG_PTR t0 = g_base + SS_ATK_TABLE;
    if (row < t0 || row >= t0 + 0x18 * SS_NATK || (row - t0) % 0x18) return false;
    int k = (int)((row - t0) / 0x18);
    return g_slw_orig[k] == (PFN_SS_UPD)(g_base + RVA_SHOT_UPDATE);
}
static bool ss_ricochet(char *o) {
    if (g_zn_n <= 0 || !g_in_match || ed_online() || !ss_is_shot(o)) return false;
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage) return false;
    float *pos = (float *)(o + 0x100), *last = (float *)(o + 0x140);
    for (int i = 0; i < g_zn_n; i++) {
        const ZnZone &z = g_zn[i];
        if (z.kind != ZN_RICOCHET || _stricmp(z.file, stage) || !zn_in(z, pos) || zn_in(z, last)) continue;
        float *f = (float *)(o + 0xF0), *r = (float *)(o + 0xD0);
        float x0 = z.a[0] < z.a[2] ? z.a[0] : z.a[2], x1 = z.a[0] < z.a[2] ? z.a[2] : z.a[0];
        float z0 = z.a[1] < z.a[3] ? z.a[1] : z.a[3], z1 = z.a[1] < z.a[3] ? z.a[3] : z.a[1];
        int ax = (last[0] < x0 || last[0] > x1) ? 0 : (last[2] < z0 || last[2] > z1) ? 2 : 1;   // the face it came through
        if (z.v >= 1) { for (int c = 0; c < 3; c++) { f[c] = -f[c]; r[c] = -r[c]; } }          // straight back at the shooter
        else { f[ax] = -f[ax]; r[ax] = -r[ax]; for (int c = 0; c < 3; c++) r[c] = -r[c]; }      // mirrored off the face
        memcpy(pos, last, 12);
        unsigned h = *(unsigned *)(o + 0x30);
        FxGame g;
        if (h != FX_NONE && fx_game(&g) && fx_alive(g, h)) memcpy((void *)(g.mgr + 0x60 + (ULONG_PTR)(h & 0xFFF) * 0xF0 + 0x50), o + 0xD0, 64);
        if (g_rc_logs++ < 40) logf("ricochet: skill %d bounced %s at (%.0f, %.0f, %.0f)", *(int *)(o + 0x14), z.v >= 1 ? "back" : "off the wall", pos[0], pos[1], pos[2]);
        return true;
    }
    return false;
}
static void ss_after(char *o) {
    hc_seen(o);
    if (ss_ricochet(o)) return;
    float *pos = (float *)(o + 0x100);
    const float *last = (const float *)(o + 0x140);
    float k = ss_factor(pos);
    if (k >= 1.0f) k = ss_factor(last);
    if (k >= 1.0f) return;
    for (int c = 0; c < 3; c++) pos[c] = last[c] + (pos[c] - last[c]) * k;
    int slot = -1;                                               // its own frame count runs at the same pace
    for (int i = 0; i < 64; i++) if (g_slw_acc[i].obj == (ULONG_PTR)o) { slot = i; break; }
    if (slot < 0) for (int i = 0; i < 64; i++) if (!g_slw_acc[i].obj) { slot = i; g_slw_acc[i].obj = (ULONG_PTR)o; g_slw_acc[i].acc = 0; break; }
    if (slot >= 0) {
        g_slw_acc[slot].acc += 1.0f - k;
        if (g_slw_acc[slot].acc >= 1.0f) { g_slw_acc[slot].acc -= 1.0f; (*(int *)(o + 0x1C))--; }
    }
    unsigned h = *(unsigned *)(o + 0x30);                        // its effect follows at once (the update copied the old place)
    FxGame g;
    if (h != FX_NONE && fx_game(&g) && fx_alive(g, h)) memcpy((void *)(g.mgr + 0x60 + (ULONG_PTR)(h & 0xFFF) * 0xF0 + 0x50), o + 0xD0, 64);
    if (g_slw_logs++ < 20) logf("slow shots: skill %d slowed to %.0f%% at (%.0f, %.0f, %.0f)", *(int *)(o + 0x14), k * 100.0f, pos[0], pos[1], pos[2]);
}

#define SS_WRAP(k) static void __fastcall ss_w##k(void *o) { g_slw_orig[k](o); __try { ss_after((char *)o); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
SS_WRAP(0) SS_WRAP(1) SS_WRAP(2) SS_WRAP(3) SS_WRAP(4) SS_WRAP(5) SS_WRAP(6) SS_WRAP(7) SS_WRAP(8) SS_WRAP(9) SS_WRAP(10)
SS_WRAP(11) SS_WRAP(12) SS_WRAP(13) SS_WRAP(14) SS_WRAP(15) SS_WRAP(16) SS_WRAP(17) SS_WRAP(18) SS_WRAP(19) SS_WRAP(20)
SS_WRAP(21) SS_WRAP(22) SS_WRAP(23) SS_WRAP(24) SS_WRAP(25) SS_WRAP(26) SS_WRAP(27)
static void *const SS_FN[SS_NATK + SS_NFAM] = {(void *)ss_w0, (void *)ss_w1, (void *)ss_w2, (void *)ss_w3, (void *)ss_w4, (void *)ss_w5,
    (void *)ss_w6, (void *)ss_w7, (void *)ss_w8, (void *)ss_w9, (void *)ss_w10, (void *)ss_w11, (void *)ss_w12, (void *)ss_w13, (void *)ss_w14,
    (void *)ss_w15, (void *)ss_w16, (void *)ss_w17, (void *)ss_w18, (void *)ss_w19, (void *)ss_w20, (void *)ss_w21, (void *)ss_w22,
    (void *)ss_w23, (void *)ss_w24, (void *)ss_w25, (void *)ss_w26, (void *)ss_w27};

static void ss_install() {
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(g_base + ((IMAGE_DOS_HEADER *)g_base)->e_lfanew);
    ULONG_PTR lo = g_base + 0x1000, hi = g_base + nt->OptionalHeader.SizeOfImage;
    ULONG_PTR *slots[SS_NATK + SS_NFAM];
    for (int k = 0; k < SS_NATK + SS_NFAM; k++) {
        ULONG_PTR row = k < SS_NATK ? SS_ATK_TABLE + 0x18 * (ULONG_PTR)k : SS_FAM_TABLE + 0x18 * (ULONG_PTR)(k - SS_NATK);
        slots[k] = (ULONG_PTR *)(g_base + row + 8);
        ULONG_PTR f = *slots[k];
        if (f && (f < lo || f >= hi)) { g_slw_state = -1; logf("slow shots: handler row %d holds %p (not the exe) - off", k, (void *)f); return; }
        g_slw_orig[k] = (PFN_SS_UPD)f;
    }
    DWORD old;
    if (!VirtualProtect((void *)(g_base + SS_FAM_TABLE), SS_ATK_TABLE - SS_FAM_TABLE + 0x18 * SS_NATK, PAGE_READWRITE, &old)) {
        g_slw_state = -1; logf("slow shots: the handler table could not be opened - off"); return;
    }
    int n = 0;
    for (int k = 0; k < SS_NATK + SS_NFAM; k++) if (g_slw_orig[k]) { *slots[k] = (ULONG_PTR)SS_FN[k]; n++; }
    VirtualProtect((void *)(g_base + SS_FAM_TABLE), SS_ATK_TABLE - SS_FAM_TABLE + 0x18 * SS_NATK, old, &old);
    g_slw_state = 1;
    logf("slow shots: %d skill-object updates go through the loader (slowshot boxes in CwoStageZones.txt)", n);
}

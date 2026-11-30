// ---- v5.214 SKY SQUARES (owner 2026-11-29). Offline matches only, display only. Independently authored.
// CwoSkySwap.txt in the loader folder: STAGE GROUP X0 Z0 X1 Z1   (a square; stepping on it shows that .alr group as the sky)
// Game facts (Ghidra pass 065 + capstone, clean 9ba7411b, 2026-11-29): the stage loader FUN_140204e60 makes the sky object
// pdMapSky (vtable 0x14048ca48) with its model at +0x40 and the group to draw at +0x48 = 2 (MODLOG 2026-11-07: group 2 = the sky);
// its draw, vtable slot 4 = FUN_1401c87f0, ends with FUN_140293860(model +0x40, group +0x48) around the camera. The stage builder
// packs the other skies into the stage file as extra groups (set_sky.py / alr_transplant), so any of them can be drawn there.
// What this does: slot 4 of that vtable (refused unless it holds FUN_1401c87f0) runs the game's draw after putting the chosen
// group in +0x48; the choice is the square a fighter last stood on (none yet: the stage's own group 2).
struct SkyTile { char file[16]; int group; float a[4]; };
static SkyTile g_skt[32];
static int g_skt_n = -1, g_sky_state;
static volatile LONG g_sky_group = -1;
static char g_sky_stage[16];
static const ULONG_PTR SKY_VT = 0x48ca48, SKY_DRAW = 0x1c87f0;
typedef void(__fastcall *PFN_SKY_DRAW)(void *);
static PFN_SKY_DRAW g_sky_orig;

static void sky_load() {
    g_skt_n = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoSkySwap.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") == 0 && fp) {
        char line[160];
        while (fgets(line, sizeof(line), fp) && g_skt_n < 32) {
            if (line[0] == '#') continue;
            SkyTile t = {};
            if (sscanf_s(line, "%15s %d %f %f %f %f", t.file, (unsigned)sizeof(t.file), &t.group, &t.a[0], &t.a[1], &t.a[2], &t.a[3]) < 6) continue;
            if (t.group < 0 || t.group > 4095) continue;
            g_skt[g_skt_n++] = t;
        }
        fclose(fp);
    }
    logf("sky squares: %d square(s)%s", g_skt_n, g_skt_n ? "" : " - off");
}

static void __fastcall sky_draw_w(void *o) {
    LONG gsel = g_sky_group;
    if (gsel >= 0) { __try { *(int *)((char *)o + 0x48) = (int)gsel; } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    g_sky_orig(o);
}

static void sky_install() {
    ULONG_PTR *slot = (ULONG_PTR *)(g_base + SKY_VT + 8 * 4);
    if (*slot != g_base + SKY_DRAW) { g_sky_state = -1; logf("sky squares: the sky's draw slot is not the stock one - off"); return; }
    g_sky_orig = (PFN_SKY_DRAW)(g_base + SKY_DRAW);
    DWORD old;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) { g_sky_state = -1; return; }
    *slot = (ULONG_PTR)sky_draw_w;
    VirtualProtect(slot, 8, old, &old);
    g_sky_state = 1;
    logf("sky squares: the sky's draw goes through the loader");
}

static void sky_step() {                                          // every frame: the square a fighter stands on picks the sky
    if (g_skt_n < 0) sky_load();
    if (g_skt_n <= 0 || g_sky_state != 1) return;
    char buf[16];
    const char *stage = (g_in_match && !ed_online()) ? zn_stage_name(buf, sizeof(buf)) : NULL;
    if (!stage || _stricmp(stage, g_sky_stage)) {                // a new match: the stage's own sky until a square is stepped on
        InterlockedExchange(&g_sky_group, -1);
        strncpy_s(g_sky_stage, stage ? stage : "", _TRUNCATE);
        if (!stage) return;
    }
    __try {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        for (int f = 0; f < nf; f++) {
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20)) continue;
            const float *p = (const float *)(a + 0x12E40);
            for (int i = 0; i < g_skt_n; i++) {
                const SkyTile &t = g_skt[i];
                if (_stricmp(t.file, stage)) continue;
                if (p[0] < fminf(t.a[0], t.a[2]) || p[0] > fmaxf(t.a[0], t.a[2]) || p[2] < fminf(t.a[1], t.a[3]) || p[2] > fmaxf(t.a[1], t.a[3])) continue;
                if (g_sky_group != t.group) { InterlockedExchange(&g_sky_group, t.group); logf("sky squares: fighter %d on a square - sky group %d", f + 1, t.group); }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

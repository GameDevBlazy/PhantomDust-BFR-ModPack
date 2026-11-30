// ---- v5.211 CHANGE MAP NOW (owner 2026-11-26). Offline only. Pause menu: op 132 = row text "Map: <name>",
// op 133 = A: next stage of the list (Map Slot 7 packs) and load it now.
// Game facts (pass 065, MODLOG 2026-11-26 steps 1-8): scene = *0x1404c01d0 (pdStage); teardown FUN_140202b00 + scene +0x48 = 0
// (as the destructor FUN_1401d17c0 does); reload FUN_1401d1850(scene, 0) -> FUN_1401d1950 -> FUN_1401d1a60 load; the battle's
// own FUN_1401d1b90 steps it to ready; fighters back to their starts with FUN_14012a5e0 + position (the fall FUN_140251d80 way).
// Runs on the game thread (ms_step in the frame list), never inside the menu call. UNTESTED in game.
typedef void(__fastcall *PFN_V0)();
typedef void(__fastcall *PFN_SCENE_RELOAD)(ULONG_PTR scene, char mode);
static const ULONG_PTR RVA_SCENE = 0x4c01d0, RVA_TEARDOWN = 0x202b00, RVA_RELOAD = 0x1d1850;
static volatile LONG g_ms_pending = -1;                         // the g_mx index to switch to
static char g_ms_txt[64];

static INT64 ms_native(int op) {
    LONG k = g_mx_cur;
    if (op == 133 && !ed_online() && g_mx_count > 0 && *(int *)(g_base + RVA_STAGE) == LIST_STAGE) {
        LONG nk = (k + 1) % g_mx_count;
        InterlockedExchange(&g_ms_pending, nk);
        k = nk;
    }
    sprintf_s(g_ms_txt, "Map: %s", (k >= 0 && k < g_mx_count) ? g_mx[k].name : "-");
    return (INT64)(ULONG_PTR)g_ms_txt;
}

static int g_ms_reseat;                                         // 1 = put the fighters on the new starts once loaded
static void ms_reseat() {
    // the stage's start entries *0x1405300a8 (0x50 bytes, position +0) and count *(byte *)0x14052dd62 (cwo_redmoon facts);
    // each fighter's start number actor +0x18 (the fall FUN_140251d80 reads it); position + previous position written together
    const char *e = *(const char **)(g_base + RVA_CP_ENTRIES);
    int n = *(const unsigned char *)(g_base + RVA_CP_COUNT);
    if (!e || n <= 0) return;
    ULONG_PTR *acts = cwo_actors();
    int nf = cwo_nfighters(); if (nf > 8) nf = 8;
    for (int f = 0; f < nf; f++) {
        ULONG_PTR a = acts[f];
        if (!a) continue;
        int si = *(int *)(a + 0x18); if (si < 0 || si >= n) si = f % n;
        const float *p = (const float *)(e + (ULONG_PTR)si * CP_ENTRY);
        float q[3] = {p[0], p[1] + 10.0f, p[2]};
        memcpy((void *)(a + 0x12E40), q, 12); memcpy((void *)(a + 0x12E4C), q, 12);
    }
    logf("change map: %d fighter(s) on the new starts", nf);
}

static void ms_step() {                                          // game thread, every drawn frame
    if (g_ms_reseat) {
        __try {
            ULONG_PTR sc = *(ULONG_PTR *)(g_base + RVA_SCENE);
            if (sc && *(char *)(sc + 0x40) == 5) { g_ms_reseat = 0; ms_reseat(); }
        } __except (EXCEPTION_EXECUTE_HANDLER) { g_ms_reseat = 0; }
    }
    LONG k = InterlockedExchange(&g_ms_pending, -1);
    if (k < 0 || !g_in_match || ed_online()) return;
    __try {
        ULONG_PTR scene = *(ULONG_PTR *)(g_base + RVA_SCENE);
        if (!scene || *(char *)(scene + 0x40) != 5) { logf("change map: stage not ready - not switched"); return; }
        logf("change map: %s -> %s", g_mx_cur >= 0 ? g_mx[g_mx_cur].file : "-", g_mx[k].file);
        mx_apply(k); mx_save_choice(k);                          // the Map Slot 7 choice (the list's own route)
        ((PFN_V0)(g_base + RVA_TEARDOWN))();
        *(ULONG_PTR *)(scene + 0x48) = 0;
        ((PFN_SCENE_RELOAD)(g_base + RVA_RELOAD))(scene, 0);
        g_ms_reseat = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { logf("change map: failed - fault caught"); }
}
INT64 ms_native_fwd(int op) { return ms_native(op); }   // forge.inl calls this (forge is compiled first)

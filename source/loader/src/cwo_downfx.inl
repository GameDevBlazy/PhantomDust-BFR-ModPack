// ---- v5.228.0 DOWNED: the last hit's effect stays on the body, and the fighter says a line (owner 2026-11-30; "Maybe we can have some type of dialogue pop up for characters when their health
// reach zero. Um, it must be exclusive to the character, like the character will say something, a dialogue will pop up. Um, from their HUD,
// saying, like, I'm down, or ... sorry I tried, or I guess this is it ... I'll come up with some catchphrases"). Offline matches only
// (display only; online would need its own AGENTS.md exception). Independently authored.
// Game facts used (recorded): FUN_140274d20(attacker, target, skill, damage, ...) runs for every landed hit (cwo_bfrnet.inl hook, which now
// also keeps the skill per target); a fighter is downed while +0x24 == 0 and still in (+0x20) (cwo_downglow.inl / cwo_cpurevive.inl);
// effects = the game's own instances (start / loop / move / stop; the effect of skill N = g.effect_of(profile, N), part 3 = its hit,
// loaded on demand with FUN_140189e80 - cwo_downglow.inl, cwo_outfitfx.inl). Owners 0-3 only (four owner tables).
// CwoDownedFx.txt: "effects 1" / "lines 1" switch the two (both on by default). CwoDownedLines.txt: "NAME | line | line ..." per character
// (the name as the game shows it), "* | ..." for every character without its own; one line is picked at random each time.
static unsigned g_df_h[4] = {FX_NONE, FX_NONE, FX_NONE, FX_NONE};
static int g_df_fail[4], g_df_skill[4], g_df_track[4];
static bool g_df_down[8], g_df_loaded_cfg, g_df_fx = true, g_df_lines = true;
static ULONGLONG g_df_cfg_t;
struct DfLine { char name[24]; char lines[6][72]; int n; };
static DfLine g_dfl[64];
static int g_dfl_n;
struct DfSay { int f; char text[96]; ULONGLONG t0; };
static DfSay g_df_say[8];

static void df_cfg() {
    ULONGLONG now = GetTickCount64();
    if (g_df_loaded_cfg && now < g_df_cfg_t) return;
    g_df_cfg_t = now + 5000; g_df_loaded_cfg = true;
    if (g_bfr_edition) { g_df_fx = g_df_lines = false; return; } // BFR: off until the owner moves it over (new feature, MODS first)
    wchar_t p[MAX_PATH]; FILE *f = NULL; char line[512];
    swprintf_s(p, MAX_PATH, L"%sCwoDownedFx.txt", g_dir);
    if (cwo_wfopen(&f, p, L"r") == 0 && f) {
        while (fgets(line, sizeof(line), f)) { int v; if (sscanf_s(line, "effects %d", &v) == 1) g_df_fx = v != 0; if (sscanf_s(line, "lines %d", &v) == 1) g_df_lines = v != 0; }
        fclose(f);
    }
    swprintf_s(p, MAX_PATH, L"%sCwoDownedLines.txt", g_dir);
    f = NULL;
    if (cwo_wfopen(&f, p, L"r") != 0 || !f) {                     // first run: the owner's three as the lines for everyone
        if (cwo_wfopen(&f, p, L"w") == 0 && f) {
            fprintf(f, "# What a fighter says when their life reaches 0 (one line picked at random). One character a row:\n"
                       "# NAME | line | line | ...   (NAME as the game shows it, e.g. Edgar). * = every character without its own row.\n"
                       "* | I'm down! | Sorry... I tried. | I guess this is it...\n");
            fclose(f);
        }
        f = NULL;
        if (cwo_wfopen(&f, p, L"r") != 0 || !f) return;
    }
    g_dfl_n = 0;
    while (fgets(line, sizeof(line), f) && g_dfl_n < 64) {
        if (line[0] == '#' || !strchr(line, '|')) continue;
        for (char *c = line; *c; c++) if (*c == '\r' || *c == '\n') *c = 0;
        DfLine L = {};
        char *ctx = NULL, *tok = strtok_s(line, "|", &ctx);
        int k = 0;
        while (tok) {
            while (*tok == ' ' || *tok == '\t') tok++;
            size_t n = strlen(tok); while (n && (tok[n - 1] == ' ' || tok[n - 1] == '\t')) tok[--n] = 0;
            if (k == 0) strncpy_s(L.name, tok, _TRUNCATE);
            else if (*tok && L.n < 6) { strncpy_s(L.lines[L.n], tok, _TRUNCATE); for (char *c = L.lines[L.n]; *c; c++) if ((unsigned char)*c < 32 || (unsigned char)*c > 126) *c = '?'; L.n++; }
            k++; tok = strtok_s(NULL, "|", &ctx);
        }
        if (L.name[0] && L.n > 0) g_dfl[g_dfl_n++] = L;
    }
    fclose(f);
}

static const char *ah_name(int p, char *buf, size_t n);          // cwo_arenahud.inl: the name the HUD shows
static void df_say(int f) {
    if (!g_df_lines) return;
    char nm[40]; ah_name(f, nm, sizeof(nm));
    const DfLine *pick = NULL;
    for (int i = 0; i < g_dfl_n && !pick; i++) if (!_stricmp(g_dfl[i].name, nm)) pick = &g_dfl[i];
    for (int i = 0; i < g_dfl_n && !pick; i++) if (!strcmp(g_dfl[i].name, "*")) pick = &g_dfl[i];
    if (!pick) return;
    for (int s = 0; s < 8; s++) {
        DfSay &d = g_df_say[s];
        if (d.t0 && GetTickCount64() - d.t0 < 4000 && d.f != f) continue;
        d.f = f; d.t0 = GetTickCount64();
        sprintf_s(d.text, "%.20s: %s", nm, pick->lines[rand() % pick->n]);
        logf("downed: fighter %d says \"%s\"", f + 1, d.text);
        return;
    }
}

static void df_step() {                                           // game thread, every drawn frame
    df_cfg();
    bool off = !g_in_match || ed_online();
    FxGame g;
    bool fxok = fx_game(&g);
    __try {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        for (int f = 0; f < 8; f++) {
            ULONG_PTR a = f < nf ? acts[f] : 0;
            bool down = !off && a && *(int *)(a + 0x20) && *(int *)(a + 0x24) == 0;
            if (down && !g_df_down[f]) {                          // just went down
                df_say(f);
                if (f < 4) { g_df_skill[f] = g_lh_sk[f]; g_df_track[f] = 0; g_df_fail[f] = 0;
                             if (g_df_skill[f] > 0) logf("downed: fighter %d - the last hit was skill %d, its effect stays on the body", f + 1, g_df_skill[f]); }
            }
            if (!down && g_df_down[f] && f < 4) {
                if (fxok && g_df_h[f] != FX_NONE && fx_alive(g, g_df_h[f])) g.stop(g_df_h[f]);
                g_df_h[f] = FX_NONE; g_df_skill[f] = 0;
            }
            if (off) { g_lh_sk[f] = 0; }
            g_df_down[f] = down;
            if (!down || f >= 4 || !g_df_fx || !fxok || g_df_skill[f] <= 0) continue;
            int pidx = *(int *)(a + 0x14);
            if (pidx < 0 || pidx > 3) continue;
            static __declspec(align(16)) float s_m[4][16];
            float *m = s_m[f];
            const float *pos = (const float *)(a + ACTOR_POS);
            memset(m, 0, 64);
            m[0] = m[5] = m[10] = 0.8f; m[15] = 1.0f;
            m[12] = pos[0]; m[13] = pos[1] + 4.0f; m[14] = pos[2];     // the body lying on the floor
            if (fx_alive(g, g_df_h[f])) { g.move(g_df_h[f], m); sfx_pin(g, g_df_h[f], m); continue; }
            if (g_df_fail[f] > 400) continue;
            int sk = g_df_skill[f];
            int nrec = *(int *)(*(char **)(g_base + 0x4bdc40) + 4);
            if (sk >= nrec) { g_df_fail[f] = 999; continue; }
            short prof = *(short *)(g.skills + 0x14 + (ULONG_PTR)sk * 0x90);
            int req = prof > 0 ? g.effect_of(prof, sk) : 0;
            if (req <= 0) { g_df_fail[f] = 999; continue; }
            static const int TRK[4] = {3, 1, 4, 0};                   // the impact first, then the flying part, the held part, its own
            unsigned h = g.start(g.mgr, pidx, req, TRK[g_df_track[f] & 3], m, 0);
            if (h == FX_NONE) {
                if (++g_df_fail[f] == 20) { typedef INT64 (__fastcall *PFN_FX_LOAD)(ULONG_PTR, int, int); ((PFN_FX_LOAD)(g_base + 0x189e80))(g.mgr, req, 0); }
                if (g_df_fail[f] % 60 == 0) g_df_track[f]++;
                continue;
            }
            g.loop(h); sfx_pin(g, h, m);
            g_df_h[f] = h; g_df_fail[f] = 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// the line, in a speech box by that fighter's HUD panel (HUD preset 7: under its panel; the game's HUD: your side's column on the left,
// the others' on the right) for 3.5 seconds
static void df_draw() {
    if (!g_in_match || ed_online() || !g_df_lines) return;
    ULONGLONG now = GetTickCount64();
    bool any = false;
    for (int s = 0; s < 8; s++) if (g_df_say[s].t0 && now - g_df_say[s].t0 < 3500) any = true;
    if (!any) return;
    int glyphs = *(int *)(g_base + RVA_GLYPHS), cap = *(int *)(g_base + RVA_GLYPH_CAP);
    if (glyphs > cap - 300 || *(int *)(g_base + RVA_OFS_X) != 0 || *(int *)(g_base + RVA_OFS_Y) != 0) return;
    int *space = (int *)(g_base + RVA_FONT_SPACE), *gap = (int *)(g_base + RVA_FONT_GAP);
    int *fh = (int *)(g_base + RVA_FONT_H), *fw = (int *)(g_base + RVA_FONT_W), *x0 = (int *)(g_base + RVA_FONT_X0);
    DWORD *rgba = (DWORD *)(g_base + RVA_FONT_RGBA);
    int s_space = *space, s_gap = *gap, s_h = *fh, s_w = *fw, s_x0 = *x0;
    DWORD s_rgba[4]; memcpy(s_rgba, rgba, sizeof(s_rgba));
    PFN_TEXT text = (PFN_TEXT)(g_base + RVA_TEXT);
    __try {
        ULONG_PTR *acts = cwo_actors();
        int my_team = acts[0] ? *(int *)(acts[0] + 0x1C) : 0, nl = 0, nr = 0;
        for (int s = 0; s < 8; s++) {
            const DfSay &d = g_df_say[s];
            if (!d.t0 || now - d.t0 >= 3500) continue;
            ULONG_PTR a = d.f >= 0 && d.f < 8 ? acts[d.f] : 0;
            bool right = a && *(int *)(a + 0x1C) != my_team;
            int fx, fy, w = (int)strlen(d.text) * 7 + 12, x, y;
            if (ah_face_pos((unsigned)d.f, &fx, &fy)) { y = fy + 31; x = right ? fx + 28 - w : fx; }
            else { y = 150 + 18 * (right ? nr++ : nl++); x = right ? 640 - 12 - w : 12; }
            if (x < 2) x = 2;
            game_box(x, y, w, 15, 0xE0101010);
            game_box(x, y, w, 1, 0xFFF57E27); game_box(x, y + 14, w, 1, 0xFFF57E27);
            game_box(x, y, 1, 15, 0xFFF57E27); game_box(x + w - 1, y, 1, 15, 0xFFF57E27);
            *space = 0; *gap = 1; *fh = 10; *fw = 6;
            set_rgba(rgba, 0xFF000000); text(x + 7, y + 3, d.text);
            set_rgba(rgba, 0xFFFFFFFF); text(x + 6, y + 2, d.text);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    memcpy(rgba, s_rgba, sizeof(s_rgba));
    *space = s_space; *gap = s_gap; *fh = s_h; *fw = s_w; *x0 = s_x0;
}

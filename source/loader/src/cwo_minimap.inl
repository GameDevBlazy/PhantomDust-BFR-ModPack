// ---- v5.218 MINIMAP (owner 2026-11-29). Offline matches only, display only, this machine only. Independently authored.
// CwoMinimap.txt in the loader folder:
//     STAGE area X0 Z0 X1 Z1          the part of the stage the map shows (PD units, north = +z up)
//     STAGE room N X0 Z0 X1 Z1        a room outline with its number
// Drawn with the game's own text queue (the filled glyph stretched into boxes, as the loader's other panels): a dark panel, every room
// outlined in green with its number, the room the first player stands in filled, a dot for every fighter (player 1 yellow, player 2
// cyan, the others grey).
struct MmRoom { char file[16]; int n; float r[4]; char name[24]; };
static MmRoom g_mm[48];
static float g_mm_area[4];
static char g_mm_area_file[16];
static int g_mm_n = -1;

static void mm_load() {
    g_mm_n = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoMinimap.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") != 0 || !fp) return;
    char line[160], st[16], kind[16];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#') continue;
        if (sscanf_s(line, "%15s %15s", st, (unsigned)sizeof(st), kind, (unsigned)sizeof(kind)) < 2) continue;
        if (!_stricmp(kind, "area")) {
            float a[4];
            if (sscanf_s(line, "%*s %*s %f %f %f %f", &a[0], &a[1], &a[2], &a[3]) == 4) { memcpy(g_mm_area, a, 16); strcpy_s(g_mm_area_file, st); }
        } else if (!_stricmp(kind, "room") && g_mm_n < 48) {
            MmRoom m = {};
            if (sscanf_s(line, "%*s %*s %d %f %f %f %f %23s", &m.n, &m.r[0], &m.r[1], &m.r[2], &m.r[3], m.name, (unsigned)sizeof(m.name)) >= 5) {
                if (m.name[0] == '#') m.name[0] = 0;
                for (char *c = m.name; *c; c++) if (*c == '_') *c = ' ';
                strcpy_s(m.file, st); g_mm[g_mm_n++] = m;
            }
        }
    }
    fclose(fp);
    logf("minimap: %d room(s) for %s", g_mm_n, g_mm_area_file[0] ? g_mm_area_file : "no stage");
}

static void mm_draw() {
    if (g_mm_n < 0) mm_load();
    if (g_mm_n <= 0 || !g_in_match || ed_online()) return;
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage || _stricmp(stage, g_mm_area_file)) return;
    int glyphs = *(int *)(g_base + RVA_GLYPHS), cap = *(int *)(g_base + RVA_GLYPH_CAP);
    if (glyphs > cap - 300 || *(int *)(g_base + RVA_OFS_X) != 0 || *(int *)(g_base + RVA_OFS_Y) != 0) return;
    int *space = (int *)(g_base + RVA_FONT_SPACE), *gap = (int *)(g_base + RVA_FONT_GAP);
    int *fh = (int *)(g_base + RVA_FONT_H), *fw = (int *)(g_base + RVA_FONT_W), *x0 = (int *)(g_base + RVA_FONT_X0);
    DWORD *rgba = (DWORD *)(g_base + RVA_FONT_RGBA);
    int s_space = *space, s_gap = *gap, s_h = *fh, s_w = *fw, s_x0 = *x0;
    DWORD s_rgba[4]; memcpy(s_rgba, rgba, sizeof(s_rgba));
    PFN_TEXT text = (PFN_TEXT)(g_base + RVA_TEXT);
    auto box = [&](int px, int py, int w, int h, DWORD col) {
        if (w < 1) w = 1; if (h < 1) h = 1;
        *space = 0; *gap = 0; *fh = h; *fw = w; set_rgba(rgba, col); text(px, py, "\x81\xa1");
    };
    auto put = [&](int px, int py, const char *s, DWORD col) { *space = 0; *gap = 1; *fh = 9; *fw = 5; set_rgba(rgba, 0xFF000000); text(px + 1, py + 1, s); set_rgba(rgba, col); text(px, py, s); };
    // v5.218.1 (owner): the very corner, under / right of player 2's hand; outlines with the game's own
    // rectangle (game_box), so they end where the room ends; the room you are in written beside it
    // v5.218.7 (owner): these 640 x 480 units are the 4:3 middle of the 16:9 drawing area (FUN_140021e70: area w / h at *0x1404baf98 /
    // *0x1404baf9c, cwo_ultrawide.inl) - the screen's right edge is at 320 + 240 x (area w / area h) units (746.7 on 16:9)
    float arw = *(float *)(g_base + 0x4baf98), arh = *(float *)(g_base + 0x4baf9c);   // floats (cwo_ultrawide.inl)
    int right = (arw > 0 && arh > 0) ? (int)(320.0f + 240.0f * arw / arh) : 640;
    if (right < 640 || right > 1200) right = 640;
    const int PS = 62, PX = right - 2 - PS, PY = 480 - 2 - PS;
    float ax0 = g_mm_area[0], aw = g_mm_area[2] - g_mm_area[0], ah = g_mm_area[3] - g_mm_area[1];
    if (aw <= 0 || ah <= 0) return;
    float sc = (float)PS / (aw > ah ? aw : ah);
    auto mx = [&](float x) { return PX + (int)((x - ax0) * sc); };
    auto mz = [&](float z) { return PY + (int)((g_mm_area[3] - z) * sc); };   // north up
    __try {
        ULONG_PTR *acts = cwo_actors();
        const float *p1 = acts[0] && *(int *)(acts[0] + 0x20) ? (const float *)(acts[0] + 0x12E40) : NULL;
        game_box(PX - 3, PY - 3, PS + 6, PS + 6, 0xB0000000);
        const MmRoom *cur = NULL;
        for (int i = 0; i < g_mm_n; i++) {
            const MmRoom &m = g_mm[i];
            if (_stricmp(m.file, stage)) continue;
            int a = mx(m.r[0]), b = mz(m.r[3]), c = mx(m.r[2]), d = mz(m.r[1]);
            bool here = p1 && p1[0] >= m.r[0] && p1[0] <= m.r[2] && p1[2] >= m.r[1] && p1[2] <= m.r[3];
            if (here) { game_box(a, b, c - a, d - b, 0x8040C060); cur = &m; }
            DWORD g = 0xFF50E070;
            game_box(a, b, c - a + 1, 1, g); game_box(a, d, c - a + 1, 1, g); game_box(a, b, 1, d - b + 1, g); game_box(c, b, 1, d - b + 1, g);
        }
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        for (int f = nf - 1; f >= 0; f--) {
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20)) continue;
            const float *p = (const float *)(a + 0x12E40);
            DWORD col = f == 0 ? 0xFFFFE040 : f == 1 ? 0xFF40E0FF : 0xFFA0A0A0;
            int x = mx(p[0]), y = mz(p[2]);
            if (x < PX - 2 || x > PX + PS + 2 || y < PY - 2 || y > PY + PS + 2) continue;
            game_box(x - 2, y - 2, 4, 4, 0xFF000000);
            game_box(x - 1, y - 1, 2, 2, col);
        }
        char lab[48];
        if (cur) sprintf_s(lab, "ROOM %d %s", cur->n, cur->name); else strcpy_s(lab, "HUB");
        put(PX - 6 - (int)strlen(lab) * 6, PY + PS - 8, lab, 0xFFB0F0B0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    memcpy(rgba, s_rgba, sizeof(s_rgba));
    *space = s_space; *gap = s_gap; *fh = s_h; *fw = s_w; *x0 = s_x0;
}

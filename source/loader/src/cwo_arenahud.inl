// ---- v5.222 ARENA TOP HUD = HUD preset 7 (owner 2026-11-29, a picture of the HUD he wants, "Updated Phantom Dust HUD": six panels
// locked to the very top edge, P1-P3 on the left, P4-P6 on the right, the match timer in the centre; each panel: portrait, name,
// "HP - 20 segmented lines (Green -> Yellow -> Orange -> Red -> Black)", "AU (Aura) - current aura amount (1-99, dynamic bars)",
// "Capsule - spawn capsules (max 3) + remaining count (x#)", "Status - Buff / Debuff / Stat effect (+Speed, -Speed, +DEF, -DEF ...)").
// Offline matches, full screen (not split screen); online the preset falls back to the game's own HUD (cwo_hud.inl hud_step).
// Display only; nothing in the game is written. Independently authored.
// Game facts used (recorded: MODLOG + cwo_hudface.inl / cwo_madeguard.inl / cwo_edgar.inl headers, Ghidra full pass 065):
//   fighter *(0x1404bc9d8 + 8p) +0x4c life, +0x50 its cap, +0x1c team; battle data (cwo_bdata) +0x18 aura level (the aura bars, the
//   game's panel FUN_140155310 draws local_110 = +0x18), +0x1c current aura (float, the panel's "%02d"); status sum
//   FUN_14024d4d0(battle data, n): 0 power, 1 speed, 2 target, 3 recovery (> 0 up, < 0 down), 4 stop, 5 freeze, 6 poison,
//   33 special (no damage taken), 35 reverse, 36 confusion; capsule spots cwo_caps +0xD10 + (p * 3 + k) * 0x48 (+0xC state 2 =
//   lying), cards drawn from the 30-card deck cwo_caps +0xC80 + 4p; match clock *0x1404bc8c0 (30 ticks a second); names
//   0x1404bca30 + p * 0x41 (the panel's own source), the signed-in name *0x140533cd8; the 640 x 480 units are the 4:3 middle of
//   the drawing area (area w / h floats *0x1404baf98 / 9c). The game's own panels / badge / side panels go off screen through
//   the preset rows (x 900); the skill wheel stays where the game puts it; the faces come from the HUD face sprites (hf_panel).
static const int AH_PRESET = 7;
static const int AH_ROW_H = 30, AH_ROW_GAP = 1, AH_FACE = 28;
static int g_ah_side[8], g_ah_slot[8];                           // per fighter: 0 left / 1 right, its row
static bool g_ah_live;
static float g_ah_L = 0, g_ah_R = 640;
static bool ah_split() { __try { return *(int *)(g_base + 0x4bca04) == 4; } __except (EXCEPTION_EXECUTE_HANDLER) { return true; } }
static bool ah_live() { return g_ah_live; }
static int ah_face_size() { return AH_FACE; }
// v5.228.0 (owner 2026-11-30): the panels show only in the
// countdown and the fight (match phase *0x1404bc950 5 / 6; 7 = the result, cwo_intro.inl), and only for fighters the game itself
// still lists (battle data entry set, as FUN_140150c30 skips an empty one); fighters 5 / 6 only in a six-fighter match
static bool ah_phase_ok() { int ph = 0; __try { ph = *(int *)(g_base + 0x4bc950); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } return ph == 5 || ph == 6; }
static bool ah_on() { return g_hud_applied == AH_PRESET && g_in_match && !ed_online() && !ah_split() && ah_phase_ok(); }
static bool ah_listed(int f) {
    if (f >= 4 && !g_six_match) return false;
    __try { ULONG_PTR b = cwo_bdata()[f]; return b && *(int *)b != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static float ah_panel_w() { return (g_ah_R - g_ah_L) * 0.355f; }
static void ah_layout() {                                         // who sits where: your team left, the others right, 3 a side
    float arw = 0, arh = 0;
    __try { arw = *(float *)(g_base + 0x4baf98); arh = *(float *)(g_base + 0x4baf9c); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    float half = (arw > 0 && arh > 0) ? 240.0f * arw / arh : 320.0f;
    if (half < 320.0f || half > 900.0f) half = 320.0f;
    g_ah_L = 320.0f - half; g_ah_R = 320.0f + half;
    ULONG_PTR *acts = cwo_actors();
    int nf = cwo_nfighters(); if (nf > 6) nf = 6;
    int my_team = acts[0] ? *(int *)(acts[0] + 0x1C) : 0, n[2] = {0, 0};
    for (int f = 0; f < 8; f++) g_ah_side[f] = g_ah_slot[f] = -1;
    for (int pass = 0; pass < 2; pass++)
        for (int f = 0; f < nf; f++) {
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20) || g_ah_side[f] >= 0 || !ah_listed(f)) continue;
            int s = (*(int *)(a + 0x1C) == my_team) ? 0 : 1;
            if (pass == 0 && n[s] >= 3) continue;                // a full side: the other one in the second pass
            if (pass == 1) s = n[0] < 3 ? 0 : 1;
            if (n[s] >= 3) continue;
            g_ah_side[f] = s; g_ah_slot[f] = n[s]++;
        }
}
// hf_panel (cwo_hudface.inl): where fighter p's face goes in this preset (false = not drawn here)
static bool ah_face_pos(unsigned p, int *x, int *y) {
    if (!g_ah_live || p >= 8 || g_ah_side[p] < 0) return false;
    *y = 1 + g_ah_slot[p] * (AH_ROW_H + AH_ROW_GAP) + 1;
    *x = g_ah_side[p] == 0 ? (int)g_ah_L + 2 : (int)g_ah_R - 2 - AH_FACE;
    return true;
}
static const char *ah_name(int p, char *buf, size_t n) {
    buf[0] = 0;
    __try {
        const char *nm = (const char *)(g_base + 0x4bca30 + 0x41 * (ULONG_PTR)p);
        if (p < 4 && nm[0]) strncpy_s(buf, n, nm, _TRUNCATE);
        if (!buf[0] && p == 0) { const char *me = *(const char **)(g_base + 0x533cd8); if (me && me[0]) strncpy_s(buf, n, me, _TRUNCATE); }
        if (!buf[0]) {                                            // the character's shown name (charaset row)
            unsigned w = *(unsigned *)(g_base + 0x4bc420 + 0x48 * (ULONG_PTR)p + 8);
            int row = (int)(w & 0xFFFF);
            char *b = *(char **)(g_base + 0x590190);
            if (b) {
                int rows = *(int *)(b + 4), pool = *(int *)(b + 8), rs = rows > 0 ? (pool - 16) / rows : 0;
                if (row >= 0 && row < rows && rs >= 0x3C && rs <= 0x100) strncpy_s(buf, n, b + pool + *(int *)(b + 16 + rs * row + 4), _TRUNCATE);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    for (char *c = buf; *c; c++) if ((unsigned char)*c < 32 || (unsigned char)*c > 126) *c = '?';
    if (!buf[0]) sprintf_s(buf, n, "PLAYER %d", p + 1);
    return buf;
}
// v5.228.0 the game's own HUD colours (owner 2026-11-30: preset 7 "needs to pretty much retain the original look of the Phantom Dust HUD
// ... retain the same colors and hopefully use the same, um, life bar colors as well"). Game facts (Ghidra FUN_140155310, the side
// panel; colour table 0x1402f2a40, read from the clean 9ba7411b): your side (argument 5 = 0) - frame 0xfff57e27, life bar entries
// 0x11 / 0x12 / 0x13 for life 1-20 / 21-40 / 41-60 (0xffad3a03, 0xffb06b05, 0xffcc9835); the other side - frame 0xff89bc18, entries
// 0x1a / 0x1b / 0x1c (0xff89bc18, 0xff7fb20e, 0xff75a804); above 20 the segments not lit show the tier below; the part just lost
// drains in 0xffc80000.
static const DWORD AH_OWN_FRAME = 0xFFF57E27, AH_FOE_FRAME = 0xFF89BC18, AH_DRAIN = 0xFFC80000;
static const DWORD AH_OWN_TIER[3] = {0xFFAD3A03, 0xFFB06B05, 0xFFCC9835}, AH_FOE_TIER[3] = {0xFF89BC18, 0xFF7FB20E, 0xFF75A804};
static float g_ah_drain[8];
typedef int(__fastcall *PFN_AH_STATUS)(INT64, int);
static int ah_status(ULONG_PTR bd, int n) { __try { return ((PFN_AH_STATUS)(g_base + 0x24d4d0))((INT64)bd, n); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }

static void ah_draw() {                                           // CwoOverlayFrame, with the other loader drawings
    g_ah_live = false;
    if (!ah_on()) return;
    int glyphs = *(int *)(g_base + RVA_GLYPHS), cap = *(int *)(g_base + RVA_GLYPH_CAP);
    if (glyphs > cap - 900 || *(int *)(g_base + RVA_OFS_X) != 0 || *(int *)(g_base + RVA_OFS_Y) != 0) return;
    int *space = (int *)(g_base + RVA_FONT_SPACE), *gap = (int *)(g_base + RVA_FONT_GAP);
    int *fh = (int *)(g_base + RVA_FONT_H), *fw = (int *)(g_base + RVA_FONT_W), *x0 = (int *)(g_base + RVA_FONT_X0);
    DWORD *rgba = (DWORD *)(g_base + RVA_FONT_RGBA);
    int s_space = *space, s_gap = *gap, s_h = *fh, s_w = *fw, s_x0 = *x0;
    DWORD s_rgba[4]; memcpy(s_rgba, rgba, sizeof(s_rgba));
    PFN_TEXT text = (PFN_TEXT)(g_base + RVA_TEXT);
    auto put = [&](int px, int py, const char *s, DWORD col, int h, int w) {
        *space = 0; *gap = 1; *fh = h; *fw = w; set_rgba(rgba, 0xFF000000); text(px + 1, py + 1, s); set_rgba(rgba, col); text(px, py, s); };
    auto tw = [&](const char *s, int w) { return (int)strlen(s) * (w + 1); };
    const DWORD BACK = 0xC8140A06, DARK = 0xFF202020, ORANGE = AH_OWN_FRAME;
    __try {
        ah_layout();
        g_ah_live = true;
        ULONG_PTR *acts = cwo_actors(), *bds = cwo_bdata();
        int nf = cwo_nfighters(); if (nf > 6) nf = 6;
        const int PW = (int)ah_panel_w();
        for (int f = 0; f < nf; f++) {
            ULONG_PTR a = acts[f];
            if (!a || g_ah_side[f] < 0) continue;
            ULONG_PTR bd = bds[f];
            bool right = g_ah_side[f] == 1;
            const DWORD FRAME = right ? AH_FOE_FRAME : AH_OWN_FRAME;          // your side orange, the others green (the game's)
            const DWORD *TIER = right ? AH_FOE_TIER : AH_OWN_TIER;
            int y = 1 + g_ah_slot[f] * (AH_ROW_H + AH_ROW_GAP);
            int px = right ? (int)g_ah_R - PW : (int)g_ah_L;
            // the frame: a dark body with an orange rim; the face square stays open (the face sprite is drawn under the overlay)
            int fx = right ? px + PW - 2 - AH_FACE : px + 2;
            int bx = right ? px : px + AH_FACE + 4, bw = PW - AH_FACE - 4;
            game_box(bx, y, bw, AH_ROW_H, BACK);
            game_box(px, y, PW, 1, FRAME); game_box(px, y + AH_ROW_H - 1, PW, 1, FRAME);
            game_box(px, y, 1, AH_ROW_H, FRAME); game_box(px + PW - 1, y, 1, AH_ROW_H, FRAME);
            game_box(right ? fx - 2 : fx + AH_FACE + 1, y, 1, AH_ROW_H, FRAME);
            // name
            char nm[40]; ah_name(f, nm, sizeof(nm));
            if (strlen(nm) > 18) nm[18] = 0;
            int cx0 = right ? px + 24 : px + AH_FACE + 8;          // the content area (between the face / status icon and the far edge)
            int cx1 = right ? fx - 6 : px + PW - 6;
            if (right) put(cx1 - tw(nm, 5), y + 1, nm, FRAME, 8, 5); else put(cx0, y + 1, nm, FRAME, 8, 5);
            // HP: 20 segments
            int life = *(int *)(a + 0x4c), lcap = *(int *)(a + 0x50);
            if (lcap <= 0) lcap = life > 0 ? life : 1;
            // the game's way: one segment a life point, 20 a row; above 20 the row shows the tier (21-40, 41-60) over the one below
            if (life < 0) life = 0;
            int tier = life > 0 ? (life - 1) / 20 : 0; if (tier > 2) tier = 2;
            int lit = life - tier * 20; if (lit > 20) lit = 20;
            float &dr = g_ah_drain[f];
            if (dr < (float)life || dr > 200.0f) dr = (float)life;
            else if (dr > (float)life) { dr -= 0.25f; if (dr < (float)life) dr = (float)life; }   // the lost part drains away
            int drl = (int)(dr + 0.999f) - tier * 20; if (drl > 20) drl = 20;
            const int SEG = 4, SEGW = 3;                            // a segment every 4 units, 3 wide
            int barx = cx0 + 13;
            put(cx0, y + 11, "HP", 0xFFE8E8E8, 7, 4);
            for (int i = 0; i < 20; i++) {
                DWORD c = i < lit ? TIER[tier] : i < drl ? AH_DRAIN : tier > 0 ? TIER[tier - 1] : DARK;
                game_box(barx + i * SEG, y + 11, SEGW, 6, c);
            }
            // AU: one segment a point of the aura level, filled up to the current aura (at most 20 shown, scaled above)
            int lvl = bd ? *(int *)(bd + 0x18) : 0;
            float cur = bd ? *(float *)(bd + 0x1c) : 0.0f;
            if (lvl < 0) lvl = 0;
            int nseg = lvl > 20 ? 20 : lvl, full = lvl > 0 ? (int)(cur * nseg / (float)lvl + 0.001f) : 0;
            put(cx0, y + 20, "AU", 0xFFE8E8E8, 7, 4);
            for (int i = 0; i < nseg; i++) game_box(barx + i * SEG, y + 20, SEGW, 6, i < full ? FRAME : DARK);
            char au[8]; sprintf_s(au, "%02d", (int)cur);              // the game's "%02d"
            put(barx + 20 * SEG + 2, y + 19, au, 0xFFF0F0F0, 7, 4);
            // capsules: the 3 spots (lit = a capsule of yours lying out) + the cards left in the 30-card deck
            int out = 0, left = -1;
            __try {
                for (int k = 0; k < 3; k++) if (*(int *)(cwo_caps(0xD10 + (ULONG_PTR)(f * 3 + k) * 0x48) + 0xC) == 2) out++;
                int drawn = *(int *)cwo_caps(0xC80 + 4 * (ULONG_PTR)f);
                left = drawn >= 0 && drawn <= 30 ? 30 - drawn : -1;
            } __except (EXCEPTION_EXECUTE_HANDLER) {}
            int capx = barx + 20 * SEG + 16;
            for (int k = 0; k < 3; k++) game_box(capx + k * 7, y + 13, 5, 5, k < out ? 0xFFFFB020 : DARK);
            char cl[8]; if (left >= 0) sprintf_s(cl, "x%d", left); else strcpy_s(cl, "x-");
            put(capx + 22, y + 12, cl, 0xFFF0F0F0, 7, 4);
            // status: one icon - speed up / down, power up / down, special (no damage) = shield, any other = purple ring
            int sx = right ? px + 6 : cx1 - 12, sy = y + 3;
            if (bd) {
                int spd = ah_status(bd, 1), pow = ah_status(bd, 0), spc = ah_status(bd, 33), other = 0;
                static const int OTH[] = {2, 3, 4, 5, 6, 35, 36};
                for (int k : OTH) if (ah_status(bd, k) != 0) other = 1;
                DWORD ic = 0; const char *g = NULL;
                if (spc > 0) { ic = 0xFF3080F0; g = "D"; }               // +DEF (no damage taken)
                else if (spd > 0) { ic = 0xFF30C040; g = "S"; }
                else if (spd < 0) { ic = 0xFFE03020; g = "S"; }
                else if (pow > 0) { ic = 0xFF30C040; g = "P"; }
                else if (pow < 0) { ic = 0xFFE03020; g = "P"; }
                else if (other) { ic = 0xFF9040E0; g = "!"; }
                if (g) {
                    game_box(sx, sy, 12, 12, 0xFF000000); game_box(sx + 1, sy + 1, 10, 10, ic);
                    bool up = (spc > 0) || spd > 0 || (spd == 0 && pow > 0);
                    bool down = spc <= 0 && (spd < 0 || (spd == 0 && pow < 0));
                    put(sx + 3, sy + 2, g, 0xFFFFFFFF, 8, 5);
                    if (up) game_box(sx + 4, sy - 2, 4, 2, ic);          // a small notch on top = up
                    if (down) game_box(sx + 4, sy + 12, 4, 2, ic);       // under = down
                }
            }
        }
        // the match timer, top centre
        int clock = 0; __try { clock = *(int *)(g_base + 0x4bc8c0); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        if (clock < 0) clock = 0;
        int secs = clock / 30;
        char tm[16]; sprintf_s(tm, "%02d:%02d", secs / 60, secs % 60);
        const int TW = 86, TX = 320 - TW / 2;
        game_box(TX, 1, TW, 26, BACK);
        game_box(TX, 1, TW, 1, AH_OWN_FRAME); game_box(TX, 26, TW, 1, AH_OWN_FRAME); game_box(TX, 1, 1, 26, AH_OWN_FRAME); game_box(TX + TW - 1, 1, 1, 26, AH_OWN_FRAME);
        put(320 - tw(tm, 9) / 2, 6, tm, ORANGE, 16, 9);
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_ah_live = false; }
    memcpy(rgba, s_rgba, sizeof(s_rgba));
    *space = s_space; *gap = s_gap; *fh = s_h; *fw = s_w; *x0 = s_x0;
}
// the loader's own top-centre texts (status line, Skill Lab panel) go below the panels while this HUD shows
static int ah_top_free() { return g_ah_live ? 1 + 3 * (AH_ROW_H + AH_ROW_GAP) + 2 : 0; }

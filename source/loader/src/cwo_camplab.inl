// ---- v5.230.0 CAMPAIGN LAB (mx323) brought to life (owner 2026-11-30). Offline Single Play only. MODS only.
// Independently authored.
// Game facts used (recorded in MODLOG): Single Play's CPU record +0x46 = the program com\ai\<name> (chkprog000.ssb = the practice dummy
// that stands in its idle motion; eneprog006.ssb fights - cwo_lobby.inl v5.5); fighter +0x20 in the battle, +0x24 1 standing / 0 down,
// +0x4c life / +0x50 its cap, +0x12E40 position, +0x13F20 the index it is locked on to (cwo_mirror.inl); status flag n =
// fighter + 0x40 + 0x61b8 + 12 n: 8 = can't be locked on, 33 = takes no damage (FUN_140270b00); FUN_140251f80(fighter) = the game's
// revive (back to its spawn, half life); the talk bubble = the window object's slots (cwo_downfx.inl v5.229.4, FUN_14016ba20).
// The cast (CAST tile, Single Play's next start, as the Skill Lab's CHARACTERS room): you, fighter 2 = the GUARD (mission / quest foe,
// fights; waits in a sealed room until a mission starts), fighters 3-4 = the PEOPLE (practice-dummy program, held at their spots, not
// lockable, no damage), fighters 5-6 = the ARENA PAIR (fighting programs, kept in the glass arena, locked on to each other, revived).
// CwoCampLab.txt (written by tools/build_campaign_lab.py):
//   STAGE cast NAME NAME NAME NAME           Single Play character names for fighters 3-6
//   STAGE npc F X Y Z NAME|line|line ...     fighter F (3 or 4) stands at X Y Z and says the lines in turn
//   STAGE quest F M|offer|clear|fail         fighter F offers mission M (1-based) with its own lines
//   STAGE mission NAME|goal|TIME YOU FOE     a terminal mission (TIME 0 = none), pictures in this order on the terminal wall
//   STAGE arena X Y Z FX FY FZ               where you are sent / where the Guard comes
//   STAGE back X Y Z | STAGE wait X Y Z      where you return / the Guard's waiting room
//   STAGE cage X0 Z0 X1 Z1 Y                 the arena pair stays inside
//   STAGE room KIND X0 Z0 X1 Z1              terminal / shop: the panel shows while you stand inside
//   STAGE shop ID ID ...                     the shop's skills (record numbers)
//   STAGE tile KIND X0 Z0 X1 Z1 [Y]          mprev mnext time you foe start accept sprev snext buy cast
struct CmNpc { int f; float p[3]; char name[24]; char lines[6][80]; int n, quest; char qline[3][80]; };
struct CmMis { char name[40], goal[72]; int time, you, foe; };
struct CmTile { int kind; float r[4], y; };
enum { CM_MPREV = 1, CM_MNEXT, CM_TIME, CM_YOU, CM_FOE, CM_START, CM_ACCEPT, CM_SPREV, CM_SNEXT, CM_BUY, CM_CAST };
static const char *CM_TILE_KEYS[] = {"", "mprev", "mnext", "time", "you", "foe", "start", "accept", "sprev", "snext", "buy", "cast"};
static char g_cm_file[16];
static CmNpc g_cm_npc[4];
static CmMis g_cm_mis[12];
static CmTile g_cm_tile[40];
static int g_cm_nnpc, g_cm_nmis, g_cm_nt, g_cm_loaded = -1, g_cm_nshop, g_cm_shop[64], g_cm_ssel, g_cm_msel;
static char g_cm_cast[4][24];
static float g_cm_arena[3], g_cm_foep[3], g_cm_back[3], g_cm_wait[3], g_cm_cage[4], g_cm_cage_y, g_cm_room[2][4];
static bool g_cm_has[5], g_cm_in[40];
static const int CM_TIMES[] = {0, 60, 90, 120, 180}, CM_LIVES[] = {5, 10, 15, 20, 30};
static int g_cm_ti = 2, g_cm_yi = 1, g_cm_fi = 3;                  // the terminal's conditions (index into the lists)
static int g_cm_run, g_cm_runmis = -1, g_cm_qnpc = -1, g_cm_rtime;     // 0 idle, 1 running, 2 result shown
static ULONGLONG g_cm_t0, g_cm_res_t, g_cm_cage_t, g_cm_talk_t;
static bool g_cm_won;
static int g_cm_talk = -1, g_cm_line, g_cm_bslot = -1, g_cm_reply = -1;   // reply: 0 offer, 1 clear, 2 fail lines of the quest NPC
static unsigned g_cm_logs;

static float cm_num(char *&s) { while (*s == ' ' || *s == '\t') s++; float v = (float)atof(s); while (*s && *s != ' ' && *s != '\t') s++; return v; }
static void cm_word(char *&s, char *out, size_t n) {
    while (*s == ' ' || *s == '\t') s++;
    size_t k = 0; while (*s && *s != ' ' && *s != '\t' && *s != '\n' && *s != '\r') { if (k + 1 < n) out[k++] = *s; s++; }
    out[k] = 0;
}
static int cm_split(char *s, char parts[][80], int maxn) {         // "a|b|c" -> parts (trimmed)
    int n = 0;
    while (s && *s && n < maxn) {
        char *bar = strchr(s, '|'); if (bar) *bar = 0;
        while (*s == ' ') s++;
        strncpy_s(parts[n], 80, s, _TRUNCATE);
        size_t L = strlen(parts[n]); while (L && (parts[n][L - 1] == ' ' || parts[n][L - 1] == '\n' || parts[n][L - 1] == '\r')) parts[n][--L] = 0;
        n++; s = bar ? bar + 1 : NULL;
    }
    return n;
}
static void cm_load() {
    g_cm_loaded = 0;
    wchar_t p[MAX_PATH]; ed_path("CwoCampLab.txt", p);
    FILE *f = NULL;
    if (cwo_wfopen(&f, p, L"r") != 0 || !f) return;
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        char *s = line, st[16], kw[16];
        cm_word(s, st, sizeof(st)); cm_word(s, kw, sizeof(kw));
        if (!st[0] || !kw[0]) continue;
        strcpy_s(g_cm_file, st);
        if (!strcmp(kw, "cast")) { for (int i = 0; i < 4; i++) cm_word(s, g_cm_cast[i], 24); }
        else if (!strcmp(kw, "npc") && g_cm_nnpc < 4) {
            CmNpc &N = g_cm_npc[g_cm_nnpc]; memset(&N, 0, sizeof(N)); N.quest = -1;
            N.f = (int)cm_num(s); N.p[0] = cm_num(s); N.p[1] = cm_num(s); N.p[2] = cm_num(s);
            char parts[8][80]; int n = cm_split(s, parts, 7);
            if (n < 2) continue;
            strncpy_s(N.name, parts[0], _TRUNCATE);
            for (int i = 1; i < n && N.n < 6; i++) strcpy_s(N.lines[N.n++], parts[i]);
            g_cm_nnpc++;
        } else if (!strcmp(kw, "quest")) {
            int fq = (int)cm_num(s);
            char parts[5][80]; int n = cm_split(s, parts, 4);
            for (int i = 0; i < g_cm_nnpc; i++) if (g_cm_npc[i].f == fq && n >= 4) {
                g_cm_npc[i].quest = atoi(parts[0]) - 1;
                for (int k = 0; k < 3; k++) strcpy_s(g_cm_npc[i].qline[k], parts[k + 1]);
            }
        } else if (!strcmp(kw, "mission") && g_cm_nmis < 12) {
            CmMis &M = g_cm_mis[g_cm_nmis];
            char parts[4][80]; int n = cm_split(s, parts, 3);
            if (n < 3) continue;
            strncpy_s(M.name, parts[0], _TRUNCATE); strncpy_s(M.goal, parts[1], _TRUNCATE);
            if (sscanf_s(parts[2], "%d %d %d", &M.time, &M.you, &M.foe) != 3) { M.time = 90; M.you = 10; M.foe = 20; }
            g_cm_nmis++;
        } else if (!strcmp(kw, "arena")) { for (int k = 0; k < 3; k++) g_cm_arena[k] = cm_num(s); for (int k = 0; k < 3; k++) g_cm_foep[k] = cm_num(s); g_cm_has[0] = true; }
        else if (!strcmp(kw, "back")) { for (int k = 0; k < 3; k++) g_cm_back[k] = cm_num(s); g_cm_has[1] = true; }
        else if (!strcmp(kw, "wait")) { for (int k = 0; k < 3; k++) g_cm_wait[k] = cm_num(s); g_cm_has[2] = true; }
        else if (!strcmp(kw, "cage")) { for (int k = 0; k < 4; k++) g_cm_cage[k] = cm_num(s); g_cm_cage_y = cm_num(s); g_cm_has[3] = true; }
        else if (!strcmp(kw, "room")) {
            char kind[12]; cm_word(s, kind, sizeof(kind));
            int r = !strcmp(kind, "terminal") ? 0 : !strcmp(kind, "shop") ? 1 : -1;
            if (r >= 0) for (int k = 0; k < 4; k++) g_cm_room[r][k] = cm_num(s);
        } else if (!strcmp(kw, "shop")) { while (*s && g_cm_nshop < 64) { int id = (int)cm_num(s); if (id > 0) g_cm_shop[g_cm_nshop++] = id; else break; } }
        else if (!strcmp(kw, "tile") && g_cm_nt < 40) {
            char kind[12]; cm_word(s, kind, sizeof(kind));
            CmTile &T = g_cm_tile[g_cm_nt]; T.kind = 0;
            for (int k = 1; k <= CM_CAST; k++) if (!strcmp(kind, CM_TILE_KEYS[k])) T.kind = k;
            for (int k = 0; k < 4; k++) T.r[k] = cm_num(s);
            T.y = *s ? cm_num(s) : -1e9f;
            if (T.kind) g_cm_nt++;
        }
    }
    fclose(f);
    g_cm_loaded = g_cm_file[0] ? 1 : 0;
    logf("campaign lab: %s - %d people, %d missions, %d shop skills, %d tiles", g_cm_file, g_cm_nnpc, g_cm_nmis, g_cm_nshop, g_cm_nt);
}

static bool cm_in2(const float *r, const float *p) { return p[0] >= r[0] && p[0] <= r[2] && p[2] >= r[1] && p[2] <= r[3]; }
static void cm_flag(ULONG_PTR a, int n, int v) { *(int *)(a + 0x40 + 0x61b8 + 12 * (ULONG_PTR)n) = v; }
static bool cm_standing(ULONG_PTR a) { return a && *(int *)(a + 0x20) && *(int *)(a + 0x24) == 1; }
static void cm_life(ULONG_PTR a, int v) { if (a && v > 0) { *(int *)(a + 0x4c) = v; *(int *)(a + 0x50) = v; } }
static void cm_place(int f, ULONG_PTR a, const float *p) { mv_place_fighter(f, p); if (a) mv_set_home(a, p); }
static float cm_d2(const float *a, const float *b) { float dx = a[0] - b[0], dz = a[2] - b[2]; return dx * dx + dz * dz; }
static void cm_say(const char *m) { set_status(m); if (g_cm_logs++ < 300) logf("campaign lab: %s", m); }

static bool cm_is_lab_start() { return lob_row_is_slot7(g_lob_stage) && g_lob_var == 2 && !g_bfr_edition; }
static void cm_cpu_role(int i, char *c) {                          // lob_fill: fighters 3-4 = the people (the practice dummy)
    if (!c || !cm_is_lab_start() || (i != 2 && i != 3)) return;
    memset(c + 0x31, 0, 0x15); memset(c + 0x46, 0, 0x16);
    strcpy_s(c + 0x46, 0x16, "chkprog000.ssb");
    *(int *)(c + 0x18) = 0;
    logf("campaign lab: fighter %d is one of the people (practice-dummy program)", i + 1);
}

static void cm_cast() {                                            // the CAST tile: Single Play's next start = the campaign cast
    if (!g_lob_loaded) lob_load();
    lob_chars_ready();
    int set = 0;
    for (int i = 0; i < 4; i++) {
        int ch = -1;
        for (int k = 0; k < g_lob_nch && ch < 0; k++) if (!_stricmp(g_lob_ch[k].name, g_cm_cast[i])) ch = k;
        if (ch < 0) ch = (2 + i) % (g_lob_nch > 0 ? g_lob_nch : 1);
        LobSlot &s = g_lob[2 + i];
        s.ch = ch; s.outfit = 0; s.ars = g_lob[1].ars; s.team = 2 + i; s.cpu = 1; set++;
    }
    g_sp_type = SP_ROYALE; g_sp_br_n = 6;
    lob_save();
    cm_say("CAMPAIGN LAB: the cast is set (6 fighters) - leave the match and press Start Game");
}

static void cm_start(int mis, int qnpc) {
    ULONG_PTR *acts = cwo_actors();
    int nf = cwo_nfighters();
    if (mis < 0 || mis >= g_cm_nmis || nf < 2 || !acts[1] || !g_cm_has[0]) { cm_say("MISSION: needs the Guard (fighter 2) - stand on CAST, then Start Game"); return; }
    const CmMis &M = g_cm_mis[mis];
    int t = qnpc >= 0 ? M.time : CM_TIMES[g_cm_ti], you = qnpc >= 0 ? M.you : CM_LIVES[g_cm_yi], foe = qnpc >= 0 ? M.foe : CM_LIVES[g_cm_fi];
    ULONG_PTR me = acts[0], g = acts[1];
    if (!cm_standing(g)) ((PFN_REVIVE)(g_base + RVA_CR_REVIVE))(g);
    cm_life(me, you); cm_life(g, foe);
    cm_flag(g, 8, 0); cm_flag(g, 33, 0); cm_flag(me, 8, 0);
    cm_place(1, g, g_cm_foep); cm_place(0, me, g_cm_arena);
    *(int *)(g + 0x13F20) = 0;                                       // the Guard locks on to you
    g_cm_run = 1; g_cm_runmis = mis; g_cm_qnpc = qnpc; g_cm_rtime = t; g_cm_t0 = GetTickCount64();
    char m[120]; sprintf_s(m, "MISSION START: %.30s - %.40s", M.name, M.goal); cm_say(m);
}

static void cm_end(ULONG_PTR *acts) {                              // after the result: everyone back, lives full
    ULONG_PTR me = acts[0], g = acts[1];
    if (g && !cm_standing(g)) ((PFN_REVIVE)(g_base + RVA_CR_REVIVE))(g);
    if (me && !cm_standing(me)) ((PFN_REVIVE)(g_base + RVA_CR_REVIVE))(me);
    cm_life(me, 20); cm_life(g, 20);
    if (g_cm_has[1]) cm_place(0, me, g_cm_back);
    if (g_cm_has[2] && g) cm_place(1, g, g_cm_wait);
    if (g_cm_qnpc >= 0) { g_cm_talk = g_cm_qnpc; g_cm_reply = g_cm_won ? 1 : 2; g_cm_talk_t = GetTickCount64(); }
    g_cm_run = 0; g_cm_runmis = -1; g_cm_qnpc = -1;
}

static void cm_tile(int kind) {
    char m[120];
    switch (kind) {
    case CM_MPREV: case CM_MNEXT:
        if (g_cm_nmis > 0) g_cm_msel = (g_cm_msel + (kind == CM_MNEXT ? 1 : g_cm_nmis - 1)) % g_cm_nmis;
        if (g_cm_nmis > 0) { const CmMis &M = g_cm_mis[g_cm_msel]; g_cm_ti = 0; for (int i = 0; i < 5; i++) if (CM_TIMES[i] == M.time) g_cm_ti = i;
            for (int i = 0; i < 5; i++) { if (CM_LIVES[i] == M.you) g_cm_yi = i; if (CM_LIVES[i] == M.foe) g_cm_fi = i; } }
        break;
    case CM_TIME: g_cm_ti = (g_cm_ti + 1) % 5; break;
    case CM_YOU: g_cm_yi = (g_cm_yi + 1) % 5; break;
    case CM_FOE: g_cm_fi = (g_cm_fi + 1) % 5; break;
    case CM_START: if (g_cm_run == 0) cm_start(g_cm_msel, -1); break;
    case CM_ACCEPT:
        if (g_cm_run == 0 && g_cm_talk >= 0 && g_cm_npc[g_cm_talk].quest >= 0) cm_start(g_cm_npc[g_cm_talk].quest, g_cm_talk);
        else if (g_cm_run == 0) cm_say("ACCEPT: talk to someone who asks for help first");
        break;
    case CM_SPREV: case CM_SNEXT: if (g_cm_nshop > 0) g_cm_ssel = (g_cm_ssel + (kind == CM_SNEXT ? 1 : g_cm_nshop - 1)) % g_cm_nshop; break;
    case CM_BUY:
        if (g_cm_nshop > 0) {
            ULONG_PTR a = cwo_actors()[0];
            int id = g_cm_shop[g_cm_ssel];
            if (a) sl_give(0, a, id, false);
            sprintf_s(m, "SHOP: %.28s - its capsule is in front of you", sc_skill_name(id)); cm_say(m);
        }
        break;
    case CM_CAST: cm_cast(); break;
    }
}

static void cm_step() {                                            // render path, game thread, every drawn frame
    if (g_cm_loaded < 0) cm_load();
    if (g_cm_loaded <= 0) return;
    if (!g_in_match || ed_online()) {
        g_cm_run = 0; g_cm_talk = -1; g_cm_reply = -1; memset(g_cm_in, 0, sizeof(g_cm_in)); return;
    }
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage || _stricmp(stage, g_cm_file)) return;
    __try {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        ULONG_PTR me = acts[0];
        if (!me || !*(int *)(me + 0x20)) return;
        const float *mp = (const float *)(me + 0x12E40);
        ULONGLONG now = GetTickCount64();
        // the people: held at their spots, not lockable, no damage, life kept full
        for (int i = 0; i < g_cm_nnpc; i++) {
            int f = g_cm_npc[i].f - 1;
            if (f < 2 || f >= nf || !acts[f]) continue;
            ULONG_PTR a = acts[f];
            cm_flag(a, 8, 1); cm_flag(a, 33, 1);
            if (cm_d2((const float *)(a + 0x12E40), g_cm_npc[i].p) > 12.0f * 12.0f) cm_place(f, a, g_cm_npc[i].p);
            if (!cm_standing(a)) ((PFN_REVIVE)(g_base + RVA_CR_REVIVE))(a);
        }
        // the Guard: in his sealed waiting room unless a mission runs
        if (nf > 1 && acts[1] && g_cm_run != 1) {
            ULONG_PTR g = acts[1];
            cm_flag(g, 8, 1); cm_flag(g, 33, 1);
            if (g_cm_has[2] && cm_d2((const float *)(g + 0x12E40), g_cm_wait) > 20.0f * 20.0f) cm_place(1, g, g_cm_wait);
        }
        // you: nobody locks on to you outside a mission (the arena pair, the waiting Guard)
        cm_flag(me, 8, g_cm_run == 1 ? 0 : 1);
        // the arena pair: kept in the glass arena, locked on to each other, both stood up again 4 s after one goes down
        if (nf >= 6 && g_cm_has[3] && acts[4] && acts[5]) {
            for (int c = 4; c <= 5; c++) {
                ULONG_PTR a = acts[c];
                *(int *)(a + 0x13F20) = c == 4 ? 5 : 4;
                const float *p = (const float *)(a + 0x12E40);
                float in[4] = {g_cm_cage[0] + 10, g_cm_cage[1] + 10, g_cm_cage[2] - 10, g_cm_cage[3] - 10};
                if (!cm_in2(in, p) && cm_standing(a)) {
                    float to[3] = {(g_cm_cage[0] + g_cm_cage[2]) / 2 + (c == 4 ? -60.0f : 60.0f), g_cm_cage_y, (g_cm_cage[1] + g_cm_cage[3]) / 2};
                    cm_place(c, a, to);
                }
            }
            bool down = !cm_standing(acts[4]) || !cm_standing(acts[5]);
            if (down && !g_cm_cage_t) g_cm_cage_t = now;
            if (g_cm_cage_t && now - g_cm_cage_t > 4000) {
                for (int c = 4; c <= 5; c++) {
                    ULONG_PTR a = acts[c];
                    if (!cm_standing(a)) ((PFN_REVIVE)(g_base + RVA_CR_REVIVE))(a);
                    cm_life(a, 20);
                    float to[3] = {(g_cm_cage[0] + g_cm_cage[2]) / 2 + (c == 4 ? -60.0f : 60.0f), g_cm_cage_y, (g_cm_cage[1] + g_cm_cage[3]) / 2};
                    cm_place(c, a, to);
                }
                g_cm_cage_t = 0;
                if (g_cm_logs++ < 300) logf("campaign lab: the arena pair stood up for the next round");
            }
        }
        // tiles (on stepping onto one)
        for (int t = 0; t < g_cm_nt; t++) {
            const CmTile &T = g_cm_tile[t];
            bool in = cm_in2(T.r, mp) && (T.y < -1e8f || fabsf(mp[1] - T.y) < 25.0f);
            if (in && !g_cm_in[t]) cm_tile(T.kind);
            g_cm_in[t] = in;
        }
        // talking: the nearest person within 4 m, a line every 3.5 s (a quest giver then offers its mission)
        if (g_cm_run == 0) {
            int nearest = -1; float best = 40.0f * 40.0f;
            for (int i = 0; i < g_cm_nnpc; i++) { float d = cm_d2(mp, g_cm_npc[i].p); if (d < best && fabsf(mp[1] - g_cm_npc[i].p[1]) < 40.0f) { best = d; nearest = i; } }
            if (nearest != g_cm_talk && g_cm_reply < 0) { g_cm_talk = nearest; g_cm_line = 0; g_cm_talk_t = now; }
            if (g_cm_reply >= 0 && now - g_cm_talk_t > 5000) { g_cm_reply = -1; g_cm_talk = nearest; g_cm_line = 0; g_cm_talk_t = now; }
            if (g_cm_talk >= 0 && g_cm_reply < 0 && now - g_cm_talk_t > 3500) {
                const CmNpc &N = g_cm_npc[g_cm_talk];
                int last = N.n + (N.quest >= 0 ? 1 : 0);
                if (g_cm_line + 1 < last) { g_cm_line++; g_cm_talk_t = now; }
            }
        }
        // a mission running: the result, then everyone back
        if (g_cm_run == 1) {
            ULONG_PTR g = nf > 1 ? acts[1] : 0;
            bool won = g && (!cm_standing(g) || *(int *)(g + 0x4c) <= 0);
            bool lost = !cm_standing(me) || *(int *)(me + 0x4c) <= 0 || (g_cm_rtime > 0 && now - g_cm_t0 > (ULONGLONG)g_cm_rtime * 1000);
            if (won || lost) {
                g_cm_won = won && !lost; g_cm_run = 2; g_cm_res_t = now;
                cm_say(g_cm_won ? "MISSION CLEAR" : "MISSION FAILED");
            }
        } else if (g_cm_run == 2 && now - g_cm_res_t > 4000) cm_end(acts);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void cm_bubble_close() {
    if (g_cm_bslot < 0) return;
    __try { ULONG_PTR wu = *(ULONG_PTR *)(g_base + RVA_WU); if (wu) { ULONG_PTR e = wu + (ULONG_PTR)g_cm_bslot * 0x9c; *(int *)(e + 0x78) = 0; *(int *)(e + 0xac) = 0; } }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_cm_bslot = -1;
}

static void cm_draw() {                                            // panels, the talk bubble, the mission banner
    if (g_cm_loaded <= 0 || !g_in_match || ed_online()) { cm_bubble_close(); return; }
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage || _stricmp(stage, g_cm_file)) { cm_bubble_close(); return; }
    ULONG_PTR me = cwo_actors()[0];
    if (!me || !*(int *)(me + 0x20)) return;
    const float *mp = (const float *)(me + 0x12E40);
    int glyphs = *(int *)(g_base + RVA_GLYPHS), cap = *(int *)(g_base + RVA_GLYPH_CAP);
    if (glyphs > cap - 400 || *(int *)(g_base + RVA_OFS_X) != 0 || *(int *)(g_base + RVA_OFS_Y) != 0) return;
    int *space = (int *)(g_base + RVA_FONT_SPACE), *gap = (int *)(g_base + RVA_FONT_GAP);
    int *fh = (int *)(g_base + RVA_FONT_H), *fw = (int *)(g_base + RVA_FONT_W), *x0 = (int *)(g_base + RVA_FONT_X0);
    DWORD *rgba = (DWORD *)(g_base + RVA_FONT_RGBA);
    int s_space = *space, s_gap = *gap, s_h = *fh, s_w = *fw, s_x0 = *x0;
    DWORD s_rgba[4]; memcpy(s_rgba, rgba, sizeof(s_rgba));
    PFN_TEXT text = (PFN_TEXT)(g_base + RVA_TEXT);
    auto put = [&](int px, int py, const char *s, DWORD col, int h, int w, int width) {
        int n = (int)strlen(s);
        while (w > 3 && n * (w + 1) > width) w--;
        *space = 0; *gap = 1; *fh = h; *fw = w; set_rgba(rgba, 0xFF000000); text(px + 1, py + 1, s); set_rgba(rgba, col); text(px, py, s); };
    const int PY = 32 + ah_top_free();
    const DWORD GOLD = 0xFFFFE080;
    __try {
        char l1[96], l2[96], l3[96], l4[96];
        ULONGLONG now = GetTickCount64();
        if (g_cm_run >= 1 && g_cm_runmis >= 0) {                     // the mission banner
            const CmMis &M = g_cm_mis[g_cm_runmis];
            game_box(170, PY, 300, 44, 0xB0000000); game_box(170, PY, 300, 2, GOLD);
            if (g_cm_run == 1) {
                int left = g_cm_rtime > 0 ? g_cm_rtime - (int)((now - g_cm_t0) / 1000) : -1;
                if (left >= 0) sprintf_s(l1, "MISSION: %.30s   %d:%02d", M.name, left / 60, left % 60); else sprintf_s(l1, "MISSION: %.30s", M.name);
                put(178, PY + 6, l1, GOLD, 12, 6, 284);
                put(178, PY + 24, M.goal, 0xFFFFFFFF, 10, 5, 284);
            } else {
                put(178, PY + 10, g_cm_won ? "MISSION CLEAR" : "MISSION FAILED", g_cm_won ? 0xFF80FF80 : 0xFFFF8080, 18, 10, 284);
            }
        } else if (cm_in2(g_cm_room[0], mp) && g_cm_nmis > 0) {      // the terminal: mission picture + conditions
            const CmMis &M = g_cm_mis[g_cm_msel];
            game_box(176, PY, 288, 84, 0xB0000000); game_box(176, PY, 288, 2, GOLD);
            sprintf_s(l1, "MISSION TERMINAL - picture %d of %d", g_cm_msel + 1, g_cm_nmis);
            put(184, PY + 5, l1, GOLD, 12, 6, 272);
            sprintf_s(l2, "%.40s", M.name); put(184, PY + 22, l2, 0xFFFFFFFF, 14, 7, 272);
            put(184, PY + 40, M.goal, 0xFFC8C8C8, 10, 5, 272);
            if (CM_TIMES[g_cm_ti]) sprintf_s(l3, "TIME %d s   YOUR LIFE %d   FOE LIFE %d", CM_TIMES[g_cm_ti], CM_LIVES[g_cm_yi], CM_LIVES[g_cm_fi]);
            else sprintf_s(l3, "TIME none   YOUR LIFE %d   FOE LIFE %d", CM_LIVES[g_cm_yi], CM_LIVES[g_cm_fi]);
            put(184, PY + 54, l3, 0xFFFFFFFF, 10, 5, 272);
            put(184, PY + 68, "tiles: < > picture, TIME, YOU, FOE, START", GOLD, 9, 5, 272);
        } else if (cm_in2(g_cm_room[1], mp) && g_cm_nshop > 0) {     // the shop
            int id = g_cm_shop[g_cm_ssel];
            const char *r = sl_rec(id);
            static const char *CAPS[7] = {"", "ATTACK", "DEFENCE", "ERASE", "STATUS", "SPECIAL", "ENVIRONMENT"};
            int ct = r ? *(short *)(r + 0x0E) : 0, cost = r ? *(short *)(r + 0x28) : 0, uses = r ? *(short *)(r + 0x30) : 0;
            game_box(176, PY, 288, 70, 0xB0000000); game_box(176, PY, 288, 2, GOLD);
            sprintf_s(l1, "SKILL SHOP - %d of %d", g_cm_ssel + 1, g_cm_nshop); put(184, PY + 5, l1, GOLD, 12, 6, 272);
            sprintf_s(l2, "%.32s", sc_skill_name(id)); put(184, PY + 22, l2, 0xFFFFFFFF, 14, 7, 272);
            char us[12]; if (uses > 0) sprintf_s(us, "%d", uses); else strcpy_s(us, "unlimited");
            sprintf_s(l3, "%s capsule   aura %d   uses %s", ct >= 0 && ct <= 6 ? CAPS[ct] : "?", cost, us); put(184, PY + 40, l3, 0xFFC8C8C8, 10, 5, 272);
            put(184, PY + 54, "tiles: < > browse, BUY = the capsule here", GOLD, 9, 5, 272);
        } else if (cwo_nfighters() < 6 && g_cm_run == 0) {
            put(150, PY + 2, "CAMPAIGN LAB: stand on CAST by the start for the campaign's people", GOLD, 9, 5, 340);
        }
        // the talk bubble (the campaign's own window, cwo_downfx.inl's way); the text on top
        const CmNpc *N = g_cm_run == 0 && g_cm_talk >= 0 ? &g_cm_npc[g_cm_talk] : NULL;
        if (N) {
            const char *say = g_cm_reply >= 0 ? N->qline[g_cm_reply] : g_cm_line < N->n ? N->lines[g_cm_line] : N->qline[0];
            int bx = 120, by = 372, bw = 400, bh = 40;
            if (g_cm_bslot < 0) {
                ULONG_PTR wu = df_wu();
                for (int slot = 1; slot >= 0 && wu && g_cm_bslot < 0; slot--)
                    if (*(int *)(wu + (ULONG_PTR)slot * 0x9c + 0x78) == 0 && ((PFN_WU_OPEN)(g_base + RVA_WU_OPEN))(0, slot, 1, 9, bx, by, bw, bh, NULL, 0, 0, 0)) {
                        g_cm_bslot = slot; *(DWORD *)(wu + (ULONG_PTR)slot * 0x9c + 0x108) = DF_TINT; *(DWORD *)(wu + (ULONG_PTR)slot * 0x9c + 0x104) = DF_TINT2;
                    }
            }
            if (g_cm_bslot < 0) df_lookalike(bx, by, bw, bh, false);
            sprintf_s(l4, "%.22s", N->name);
            put(bx + 10, by + 4, l4, GOLD, 11, 6, bw - 20);
            put(bx + 10, by + 21, say, 0xFFFFFFFF, 11, 6, bw - 20);
            if (g_cm_reply < 0 && N->quest >= 0 && g_cm_line + 1 >= N->n + 1) put(bx + 10, by + 44, "ACCEPT: step on the gold tile in front", GOLD, 9, 5, bw - 20);
        } else cm_bubble_close();
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    memcpy(rgba, s_rgba, sizeof(s_rgba));
    *space = s_space; *gap = s_gap; *fh = s_h; *fw = s_w; *x0 = s_x0;
}

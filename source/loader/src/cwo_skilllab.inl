// ---- v5.219 SKILL LAB (owner 2026-11-29;
// asked which way: "School rooms + dial"). Offline matches only. MODS. Independently authored.
// CwoSkillLab.txt in the loader folder:
//     STAGE room N SCHOOL X0 Z0 X1 Z1 NAME        a school room (SCHOOL = the record's school +0x12: 0 none / Aura, 1 Psycho, 2 Optical,
//                                                 3 Nature, 4 Ki, 5 Faith, 6 Illusion)
//     STAGE tile N KIND X0 Z0 X1 Z1               a tile of room N: m10 / m1 / p1 / p10 (the dial), give, unlimited, normal, guard
// Game facts (Ghidra pass 065 + capstone, clean 9ba7411b; recorded): skill records *0x1404bdc50 + 0x90 id (+0x02 the number shown in game,
// +0x0E capsule type 1 attack / 2 defence / 3 erase / 4 status / 5 special / 6 environment, +0x12 school, +0x28 aura cost, +0x30 uses,
// 0 = unlimited), count *(*0x1404bdc40 + 4); hand slot k = fighter + 0x388 + 0x50 k (+8 uses left, -1 unlimited; +0x30 the skill;
// +0x3c / +0x40 -1 when idle); FUN_140262670(slot, skill) puts a card in an idle slot (-1 = empty: +8 = 0, +0x30 = 0, the HUD redraws
// it via slot +0x28 -> +0x340 = 1); capsule spots cwo_caps +0xD10 + (p*3+k)*0x48 (place, +0xC state 0 waiting / 2 lying, +0x10
// countdown, +0x18 skill), a lying one taken back with FUN_14014fd10 (cwo_stagecap.inl), the deck place cwo_caps +0xC80 + 4p.
// What it does: the dial shows the room's skills one by one (sorted by the number shown in game) in a panel at the top of the screen;
// "give" empties your hand (the game's own empty card) and puts the dialled skill's capsule 2.5 m in front of you (one of your capsule
// spots; after you take it the spot gets its own place and card back); "unlimited" keeps every card you hold at unlimited uses until
// "normal" (or the end of the match) puts the record's uses back; "guard" brings the dummy Guard 4 m in front of you and keeps him there.
struct SlRoom { char file[16]; int n, school; float r[4]; char name[24]; int ids[1200]; int nids, sel; bool built; };
struct SlTile { char file[16]; int room, kind, arg; float r[4]; };
enum { SL_M10 = 1, SL_M1, SL_P1, SL_P10, SL_GIVE, SL_UNLIM, SL_NORMAL, SL_GUARD, SL_TARGET, SL_CYCLE, SL_WEAR, SL_UNWEAR, SL_ADD, SL_CLEAR,
       SL_CTYPE, SL_APPLY, SL_REMOVE, SL_SPLIT, SL_PLACE, SL_WHERE, SL_LIFE1, SL_COL, SL_VIS };
// v5.228.0 (owner 2026-11-30): the Aura room's WHERE tile picks where the worn
// skill sits on the target - its own place (the skill's own joints), the body's middle, the right hand, the left hand, both hands, the
// feet or the head (cwo_outfitfx.inl: a free effect owner whose every joint is that point, so the pieces the skill hangs on a hand go there)
static const char *SL_WHERE_NAMES[7] = {"its own place", "the body (middle)", "the right hand", "the left hand", "both hands", "the feet", "the head"};
static int g_sl_wear_at[4];
// v5.221 rooms by SCHOOL: 7 Auras (every skill), 8 Characters (the Single Play characters), 9 Capsules (every skill), 10 Visions (no dial)
// v5.220 the AURA room (owner 2026-11-29): a room line with SCHOOL 7 dials every named skill; tiles
// colN (N = SL_AURA_COL row) give the target that aura colour (col0 = its own again), cycle runs through all of them, wear puts the
// dialled skill's effect on the target in place of its aura (the Create an Outfit body effect, cwo_outfitfx.inl), unwear takes it off,
// target switches the target between the Guard (start) and yourself. Colours: the game's own school auras (auradefault.ssb, recorded
// 2026-10-27, AURA_COLOUR_LIST), the Illusion silver (cwo_school6.inl) and Create a School hues; written through native 2.46 (ofx_aura_native).
static const DWORD SL_AURA_COL[] = {0, 0xFF787878, 0xFFA05050, 0xFF787850, 0xFF507850, 0xFF5050A0, 0xFF805078, 0xFF8C9098,
                                    0xFFB00000, 0xFFB05800, 0xFFB09200, 0xFF00B000, 0xFF00B0B0, 0xFF003AB0, 0xFF7500B0, 0xFFB00075};
static const char *SL_AURA_NAME[] = {"its own", "none (white)", "Psycho", "Optical", "Nature", "Ki", "Faith", "Illusion silver",
                                     "red", "orange", "gold", "green", "cyan", "cobalt", "violet", "pink"};
static const int SL_NCOL = sizeof(SL_AURA_COL) / sizeof(SL_AURA_COL[0]);
static int g_sl_colidx[4];                                        // per fighter: the room's colour row (0 = its own)
static bool g_sla_cycle[4], g_sl_tgt_me;
static int g_sl_wear[4], g_sl_colsel;
static int g_slc_type = 1, g_slc_skill[7];
struct SlCapFx { unsigned h; int skill, track, fail; __declspec(align(16)) float m[16];  int owner; };
static SlCapFx g_slc[12];
static SlRoom *g_sl_rooms;
static int g_sl_nr = -1;
static SlTile g_sl_tiles[128];
static int g_sl_nt;
static bool g_sl_in[128][8], g_sl_unlim[8];
struct SlDrop { int k, phase, card, skill; float pos[3]; };
static SlDrop g_sl_drop[4];
static unsigned g_sl_logs;
typedef void(__fastcall *PFN_SL_SETCARD)(void *, int);
static const ULONG_PTR RVA_SL_SETCARD = 0x262670;

static void sl_load() {
    g_sl_nr = 0; g_sl_nt = 0;
    if (!g_sl_rooms) g_sl_rooms = (SlRoom *)calloc(16, sizeof(SlRoom));
    if (!g_sl_rooms) return;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoSkillLab.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") != 0 || !fp) return;
    char line[200], st[16], kind[16];
    static const char *KINDS[] = {"", "m10", "m1", "p1", "p10", "give", "unlimited", "normal", "guard", "target", "cycle", "wear", "unwear",
                                  "add", "clear", "ctype", "apply", "remove", "split", "place", "where", "life1"};
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || sscanf_s(line, "%15s %15s", st, (unsigned)sizeof(st), kind, (unsigned)sizeof(kind)) < 2) continue;
        if (!_stricmp(kind, "room") && g_sl_nr < 16) {
            SlRoom &R = g_sl_rooms[g_sl_nr];
            memset(&R, 0, sizeof(R));
            if (sscanf_s(line, "%*s %*s %d %d %f %f %f %f %23s", &R.n, &R.school, &R.r[0], &R.r[1], &R.r[2], &R.r[3], R.name, (unsigned)sizeof(R.name)) >= 6) {
                for (char *c = R.name; *c; c++) if (*c == '_') *c = ' ';
                strcpy_s(R.file, st); g_sl_nr++;
            }
        } else if (!_stricmp(kind, "tile") && g_sl_nt < 128) {
            SlTile T = {};
            char k2[16];
            if (sscanf_s(line, "%*s %*s %d %15s %f %f %f %f", &T.room, k2, (unsigned)sizeof(k2), &T.r[0], &T.r[1], &T.r[2], &T.r[3]) == 6) {
                for (int i = 1; i <= SL_LIFE1; i++) if (!_stricmp(k2, KINDS[i])) T.kind = i;
                if (!_strnicmp(k2, "vis", 3) && k2[3] >= '0' && k2[3] <= '9') { T.arg = atoi(k2 + 3); T.kind = SL_VIS; }
                if (!_strnicmp(k2, "col", 3) && k2[3] >= '0' && k2[3] <= '9') { T.arg = atoi(k2 + 3); if (T.arg >= 0 && T.arg < SL_NCOL) T.kind = SL_COL; }
                if (T.kind) { strcpy_s(T.file, st); g_sl_tiles[g_sl_nt++] = T; }
            }
        }
    }
    fclose(fp);
    logf("skill lab: %d room(s), %d tile(s)", g_sl_nr, g_sl_nt);
}

static bool sl_in(const float *r, const float *p) {
    return _finite(p[0]) && p[0] >= r[0] && p[0] <= r[2] && p[2] >= r[1] && p[2] <= r[3];
}
static const char *sl_rec(int id) {
    const char *recs = *(const char **)(g_base + 0x4bdc50);
    return recs ? recs + 0x90 * (ULONG_PTR)id : NULL;
}
static void sl_build(SlRoom &R) {                                // the room's skills, sorted by the number shown in game
    R.nids = 0; R.sel = 0; R.built = true;
    if (R.school == 10) { logf("skill lab: room %d (%s) - Visions", R.n, R.name); return; }
    if (R.school == 8) {                                         // v5.221 the characters Single Play can start with
        if (!g_lob_loaded) lob_load();
        lob_chars_ready();
        for (int i = 0; i < g_lob_nch && R.nids < 1200; i++) R.ids[R.nids++] = i;
        logf("skill lab: room %d (%s) - %d character(s)", R.n, R.name, R.nids);
        return;
    }
    __try {
        int nrec = *(int *)(*(char **)(g_base + 0x4bdc40) + 4);
        if (nrec > 1200) nrec = 1200;
        for (int id = 0; id < nrec && R.nids < 1200; id++) {
            const char *r = sl_rec(id);
            if (!r || *(const short *)r < 0) continue;
            int sch = *(const short *)(r + 0x12);
            bool mine = R.school == 7 || R.school == 9 || (R.school == 0 ? (sch <= 0 || sch > 6) : sch == R.school);
            if (!mine) continue;
            const char *nm = sc_skill_name(id);                  // v5.219.3 every named skill (the live table names only some of them)
            if (!nm || !nm[0] || !strncmp(nm, "skill ", 6)) continue;
            R.ids[R.nids++] = id;
        }
        for (int i = 1; i < R.nids; i++) {                       // insertion sort by the shown number
            int v = R.ids[i], j = i - 1;
            short sv = *(const short *)(sl_rec(v) + 2);
            while (j >= 0 && *(const short *)(sl_rec(R.ids[j]) + 2) > sv) { R.ids[j + 1] = R.ids[j]; j--; }
            R.ids[j + 1] = v;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    logf("skill lab: room %d (%s) - %d skill(s)", R.n, R.name, R.nids);
}

static void sl_give(int f, ULONG_PTR a, int skill, bool empty_hand = true) {
    __try {
        for (int k = 0; k < 4 && empty_hand; k++) {                             // the hand: every idle slot gets the game's empty card
            char *sl = (char *)(a + 0x388 + 0x50 * (ULONG_PTR)k);
            if (*(int *)(sl + 0x3c) == -1 && *(int *)(sl + 0x40) == -1) ((PFN_SL_SETCARD)(g_base + RVA_SL_SETCARD))(sl, -1);
        }
        if (f >= 4) return;                                       // the capsule table has rows for fighters 1-4
        SlDrop &d = g_sl_drop[f];
        if (d.phase) return;                                      // the last one is still lying there
        int k = -1;
        for (int i = 0; i < 3 && k < 0; i++) if (*(int *)(cwo_caps(0xD10 + (ULONG_PTR)(f * 3 + i) * 0x48) + 0xC) == 0) k = i;
        if (k < 0) {                                              // none waiting: take one of yours back (its card returns afterwards)
            for (int i = 0; i < 3 && k < 0; i++) {
                char *sp = cwo_caps(0xD10 + (ULONG_PTR)(f * 3 + i) * 0x48);
                if (*(int *)(sp + 0xC) == 2) { d.card = *(int *)(sp + 0x18); ((PFN_CAPS_TAKE)(g_base + RVA_CAPS_TAKE))(cwo_caps(0), f, i, 0); k = i; }
            }
            if (k < 0) return;
        } else d.card = *(int *)(cwo_caps(0xD10 + (ULONG_PTR)(f * 3 + k) * 0x48) + 0x18);
        char *s = cwo_caps(0xD10 + (ULONG_PTR)(f * 3 + k) * 0x48);
        memcpy(d.pos, s, 12);
        const float *p = (const float *)(a + 0x12E40);
        float hd = (float)*(int *)(a + 0x12E58) / 5215.18896f;
        float to[3] = {p[0] + sinf(hd) * 25.0f, p[1] + 10.0f, p[2] + cosf(hd) * 25.0f};
        memcpy(s, to, 12);
        *(int *)(s + 0x18) = skill;
        *(int *)(s + 0x10) = 1;                                   // countdown 1: the game brings it next tick
        d.k = k; d.phase = 1; d.skill = skill;
        if (g_sl_logs++ < 200) logf("skill lab: fighter %d - hand emptied, skill %d's capsule in front (spot %d)", f + 1, skill, k);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void sl_drops() {                                          // a taken capsule: its spot gets its own place and card back
    for (int f = 0; f < 4; f++) {
        SlDrop &d = g_sl_drop[f];
        if (!d.phase) continue;
        __try {
            char *s = cwo_caps(0xD10 + (ULONG_PTR)(f * 3 + d.k) * 0x48);
            int st = *(int *)(s + 0xC);
            if (d.phase == 1 && st == 2) d.phase = 2;
            else if (d.phase == 2 && st != 2) {
                int card = *(int *)(s + 0x18);
                memcpy(s, d.pos, 12);
                if (card == -1) (*(int *)cwo_caps(0xC80 + 4 * (ULONG_PTR)f))--;
                *(int *)(s + 0x18) = d.card;
                d.phase = 0;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { d.phase = 0; }
    }
}

static void sl_unlimited(ULONG_PTR *acts, int nf) {               // held cards at unlimited uses; "normal" puts the record's uses back
    for (int f = 0; f < nf && f < 8; f++) {
        ULONG_PTR a = acts[f];
        if (!a || !*(int *)(a + 0x20) || !g_sl_unlim[f]) continue;
        for (int k = 0; k < 4; k++) {
            int *uses = (int *)(a + 0x388 + 0x50 * (ULONG_PTR)k + 8);
            if (*uses > 0) *uses = -1;
        }
    }
}
static void sl_normal(ULONG_PTR a) {
    for (int k = 0; k < 4; k++) {
        char *sl = (char *)(a + 0x388 + 0x50 * (ULONG_PTR)k);
        if (*(int *)(sl + 8) != -1) continue;
        const char *r = sl_rec(*(int *)(sl + 0x30));
        short u = r ? *(const short *)(r + 0x30) : 0;
        if (u > 0) *(int *)(sl + 8) = u;
    }
}

static int sl_target(ULONG_PTR *acts, int nf, int f) {           // the Aura room's target: the Guard, else the one on the tile
    if (!g_sl_tgt_me) {
        for (int g = 0; g < nf && g < 4; g++) if (g_gt_guard[g] && acts[g] && *(int *)(acts[g] + 0x20)) return g;
        for (int g = 0; g < nf && g < 4; g++) if (g != f && acts[g] && *(int *)(acts[g] + 0x20)) return g;   // no Guard (Single Play): the other fighter
    }
    return f < 4 ? f : -1;
}
static void sl_aura_tile(const SlTile &T, const SlRoom &R, ULONG_PTR *acts, int nf, int f) {
    char msg[96];
    if (T.kind == SL_TARGET) {
        g_sl_tgt_me = !g_sl_tgt_me;
        if (f == 0) set_status(g_sl_tgt_me ? "AURA ROOM: the tiles now change YOU" : "AURA ROOM: the tiles now change THE GUARD");
        return;
    }
    int t = sl_target(acts, nf, f);
    if (t < 0) return;
    const char *who = t == f ? "you" : g_gt_guard[t] ? "the Guard" : "the other fighter";
    if (T.kind == SL_COL) {
        g_sl_colidx[t] = T.arg; g_sla_cycle[t] = false; g_sl_colsel = T.arg;
        sprintf_s(msg, "AURA ROOM: %s - aura %s", who, SL_AURA_NAME[T.arg]);
    } else if (T.kind == SL_CYCLE) {
        g_sla_cycle[t] = !g_sla_cycle[t];
        sprintf_s(msg, "AURA ROOM: %s - every aura colour in turn %s", who, g_sla_cycle[t] ? "ON" : "OFF");
    } else if (T.kind == SL_WEAR && R.nids > 0) {
        g_sl_wear[t] = R.ids[R.sel];
        sprintf_s(msg, "AURA ROOM: %s - wears %.28s", who, sc_skill_name(g_sl_wear[t]));
    } else if (T.kind == SL_LIFE1) {                             // v5.228.0 the downed test (owner 2026-11-30: "a test stage for ... the downed
        ULONG_PTR ta = acts[t];                                    // characters"): the target at 1 life - your next hit downs it, so its line
        if (!ta || !*(int *)(ta + 0x20) || *(int *)(ta + 0x24) == 0) return;   // and that hit's effect (cwo_downfx.inl) can be seen
        *(int *)(ta + 0x4c) = 1;
        sprintf_s(msg, "AURA ROOM: %s at 1 life - hit with any skill: down, its line, the hit's effect stays", who);
    } else if (T.kind == SL_WHERE) {
        g_sl_wear_at[t] = (g_sl_wear_at[t] + 1) % 7;
        sprintf_s(msg, "AURA ROOM: %s - the worn skill on %s", who, SL_WHERE_NAMES[g_sl_wear_at[t]]);
    } else if (T.kind == SL_UNWEAR) {
        g_sl_wear[t] = 0;
        sprintf_s(msg, "AURA ROOM: %s - the skill aura is off", who);
    } else return;
    if (f == 0) set_status(msg);
    if (g_sl_logs++ < 200) logf("skill lab: %s", msg);
}
static int sl_wear_at(ULONG_PTR a) {                              // v5.228.0 where on the body (0 its own place)
    if (!a) return 0;
    ULONG_PTR *acts = cwo_actors();
    for (int f = 0; f < 4; f++) if (acts[f] == a) return g_sl_wear_at[f];
    return 0;
}
static int sl_wear_skill(ULONG_PTR a) {                           // cwo_outfitfx.inl: the skill fighter a wears in the Aura room (0 none)
    if (!a || !g_in_match || ed_online()) return 0;
    ULONG_PTR *acts = cwo_actors();
    for (int f = 0; f < 4; f++) if (acts[f] == a) return g_sl_wear[f];
    return 0;
}
// v5.220.2 (seen in game 2026-11-29: the slot colour +0xC8 read back red while the aura's wisps drew green): the aura script copies
// table B[slot +0xCC] to +0xC8 each frame before the draw (cwo_sfx.inl facts), so the room works the game's way: a school colour
// = that slot's table index (+0xCC = 1 Psycho ... 5 Faith, the stock tables), any other colour = table entry 0 (A burst, B main;
// the "no school" entry, shared - the last one chosen wins) with +0xCC = 0. Each slot's own index is put back when it is cleared.
static int g_sl_cc_orig[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
static bool g_sl_tab_mine;
static void sl_aura_apply(DWORD *rgb8) {                          // cwo_outfitfx.inl ofx_aura_step: the room's colours, every frame
    (void)rgb8;
    if (!g_in_match || ed_online()) {
        for (int k = 0; k < 8; k++) g_sl_cc_orig[k] = -1;
        if (g_sl_tab_mine) { sfx_colour_off(); g_sl_tab_mine = false; }
        return;
    }
    ULONG_PTR mgr = *(ULONG_PTR *)(g_base + 0x52ad00);
    if (!mgr) return;
    ULONG_PTR *acts = cwo_actors();
    DWORD tick = (DWORD)(GetTickCount64() / 1500);
    bool tab_used = false;
    for (int f = 0; f < 4; f++) {
        ULONG_PTR a = acts[f];
        if (!a || !*(int *)(a + 0x20)) continue;
        int k = *(int *)(a + 0x14);
        if (k < 0 || k >= 8) continue;
        int ci = g_sla_cycle[f] ? 1 + (int)((tick + f) % (DWORD)(SL_NCOL - 1)) : g_sl_colidx[f];
        DWORD c = ci > 0 ? SL_AURA_COL[ci] : 0;
        if (g_sl_wear[f] && !ci) c = 0xFF000000;                 // a worn skill takes the aura's place (black adds nothing)
        int *cc = (int *)(mgr + 0x120 * (ULONG_PTR)k + 0xCC);
        if (!c) { if (g_sl_cc_orig[k] >= 0) { *cc = g_sl_cc_orig[k]; g_sl_cc_orig[k] = -1; } continue; }
        if (g_sl_cc_orig[k] < 0) g_sl_cc_orig[k] = *cc;
        if (ci >= 2 && ci <= 6) { *cc = ci - 1; continue; }       // Psycho .. Faith: the game's own entries
        DWORD *t = sfx_find_tables(mgr);
        if (!t) continue;
        DWORD burst = 0xFF000000 | (((c >> 16 & 0xFF) * 2 / 3) << 16) | (((c >> 8 & 0xFF) * 2 / 3) << 8) | ((c & 0xFF) * 2 / 3);
        if (!g_sfx_tab_saved) g_sfx_tab_saved = true;
        t[0] = burst; t[6] = c; g_sfx_tab_last[0] = burst; g_sfx_tab_last[1] = c;
        *cc = 0; tab_used = true;
    }
    if (tab_used) g_sl_tab_mine = true;
    else if (g_sl_tab_mine) { sfx_colour_off(); g_sl_tab_mine = false; }
}

// ---- v5.221 CHARACTERS room (owner 2026-11-29). The game cannot add a fighter in the middle of a match (its fighters are set up at the start:
// the 3 VS 3 / Single Play fill, cwo_lobby.inl), so the room sets up Single Play's next start: ADD puts the dialled character in the
// next free slot (3-6) as a CPU and the game type becomes Battle Royale with that many fighters; CLEAR goes back to One-on-One (you +
// fighter 2). Leave the match and press Start Game - the same stage (Skill Lab) starts with them. The list = Single Play's characters
// (the 15 players + created characters); enemy characters are not in Single Play's list.
static int sl_roster_n() { return g_sp_type == SP_ROYALE && g_sp_br_n > 2 ? g_sp_br_n - 2 : 0; }
static void sl_char_tile(int kind, const SlRoom &R, int f) {
    if (!g_lob_loaded) lob_load();
    lob_chars_ready();
    char msg[120];
    if (kind == SL_ADD) {
        int n = sl_roster_n();
        if (R.nids <= 0) return;
        if (2 + n >= 6) { if (f == 0) set_status("CHARACTERS: 6 fighters already - CLEAR first"); return; }
        int slot = 2 + n, ch = R.ids[R.sel];
        g_lob[slot].ch = ch; g_lob[slot].outfit = 0; g_lob[slot].ars = g_lob[1].ars; g_lob[slot].team = slot % 4; g_lob[slot].cpu = 1;
        g_sp_type = SP_ROYALE; g_sp_br_n = 3 + n;
        lob_save();
        sprintf_s(msg, "CHARACTERS: %.20s added - %d fighters next start (leave, Start Game)", ch < g_lob_nch ? g_lob_ch[ch].name : "?", 3 + n);
    } else {
        g_sp_type = SP_ONE; g_sp_br_n = 4;
        lob_save();
        strcpy_s(msg, "CHARACTERS: all but P1 and P2 removed (next start: One-on-One)");
    }
    if (f == 0) set_status(msg);
    if (g_sl_logs++ < 200) logf("skill lab: %s", msg);
}

// ---- v5.221 CAPSULES room (owner 2026-11-29): CTYPE picks a capsule type (record +0x0E: 1 attack ... 6 environment), the dial any skill, APPLY puts that skill's effect
// (projectile part 1, else hit 3, else 0 / 4 - the outline / stage-effect way, looped, pinned to the capsule) on every lying capsule of
// that type in the match, REMOVE takes it off. Capsule spots cwo_caps +0xD10 + i * 0x48 (+0xC state 2 = lying, +0x18 the skill).
static const char *SL_CTYPES[7] = {"", "ATTACK", "DEFENCE", "ERASE", "STATUS", "SPECIAL", "ENVIRONMENT"};
static void sl_caps_tile(int kind, const SlRoom &R, int f) {
    char msg[120];
    if (kind == SL_CTYPE) { g_slc_type = g_slc_type % 6 + 1; sprintf_s(msg, "CAPSULES: %s capsules picked", SL_CTYPES[g_slc_type]); }
    else if (kind == SL_APPLY && R.nids > 0) {
        g_slc_skill[g_slc_type] = R.ids[R.sel];
        sprintf_s(msg, "CAPSULES: %s capsules wear %.24s", SL_CTYPES[g_slc_type], sc_skill_name(R.ids[R.sel]));
    } else if (kind == SL_REMOVE) { g_slc_skill[g_slc_type] = 0; sprintf_s(msg, "CAPSULES: %s capsules back to normal", SL_CTYPES[g_slc_type]); }
    else return;
    if (f == 0) set_status(msg);
    if (g_sl_logs++ < 200) logf("skill lab: %s", msg);
}
static void sl_caps_stop() {
    FxGame g;
    if (fx_game(&g)) for (int i = 0; i < 12; i++) __try { if (fx_alive(g, g_slc[i].h)) g.stop(g_slc[i].h); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    for (int i = 0; i < 12; i++) { g_slc[i].h = FX_NONE; g_slc[i].skill = 0; }
}
static void sl_caps_step() {                                      // game thread, every drawn frame
    bool any = false;
    for (int t = 1; t <= 6; t++) if (g_slc_skill[t]) any = true;
    if (!any) { bool live = false; for (int i = 0; i < 12; i++) if (g_slc[i].skill) live = true; if (live) sl_caps_stop(); return; }
    int ph = 0; __try { ph = *(int *)(g_base + 0x4bc950); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (ph < 1 || ph > 8) return;
    FxGame g;
    if (!fx_game(&g)) return;
    static const int TR[4] = {1, 3, 0, 4};
    __try {
        int nrec = *(int *)(*(char **)(g_base + 0x4bdc40) + 4);
        // v5.228.0 (owner 2026-11-30): an effect's pieces hung on a joint took
        // player 1's hand (the stage-effect owner); the lying capsule nearest to player 1 gets a free owner whose joints are the capsule
        // (ofx_spare: there are only 4 owner tables, so one capsule at a time - the one you walk up to)
        int nearc = -1; float nd = 1e12f;
        ULONG_PTR p1 = cwo_actors()[0];
        if (p1) {
            const float *pp = (const float *)(p1 + ACTOR_POS);
            for (int i = 0; i < 12; i++) {
                char *sp = cwo_caps(0xD10 + (ULONG_PTR)i * 0x48);
                int st = *(int *)(sp + 0xC), sk = *(int *)(sp + 0x18);
                if (st != 2 || sk <= 0 || sk >= nrec) continue;
                const char *r = sl_rec(sk); int ct = r ? *(const short *)(r + 0x0E) : 0;
                if (ct < 1 || ct > 6 || !g_slc_skill[ct]) continue;
                const float *q = (const float *)sp; float dx = q[0] - pp[0], dz = q[2] - pp[2], d = dx * dx + dz * dz;
                if (d < nd) { nd = d; nearc = i; }
            }
        }
        for (int i = 0; i < 12; i++) {
            SlCapFx &c = g_slc[i];
            char *sp = cwo_caps(0xD10 + (ULONG_PTR)i * 0x48);
            int st = *(int *)(sp + 0xC), sk = *(int *)(sp + 0x18), want = 0;
            if (st == 2 && sk > 0 && sk < nrec) { const char *r = sl_rec(sk); int ct = r ? *(const short *)(r + 0x0E) : 0; if (ct >= 1 && ct <= 6) want = g_slc_skill[ct]; }
            if (want != c.skill) { if (fx_alive(g, c.h)) g.stop(c.h); c.h = FX_NONE; c.skill = want; c.track = 0; c.fail = 0; }
            if (!want) continue;
            memset(c.m, 0, sizeof(c.m));
            c.m[0] = c.m[5] = c.m[10] = 1.0f; c.m[15] = 1.0f;
            const float *pos = (const float *)sp;
            c.m[12] = pos[0]; c.m[13] = pos[1] + 10.0f; c.m[14] = pos[2];
            int own = spx_owner(g);
            if (i == nearc) { int sp2 = ofx_spare(5000 + i); if (sp2 >= 0) { ofx_spare_fill(g, sp2, c.m); own = sp2; } }
            if (fx_alive(g, c.h) && c.owner != own) { g.stop(c.h); c.h = FX_NONE; }
            if (fx_alive(g, c.h)) { g.move(c.h, c.m); sfx_pin(g, c.h, c.m); continue; }
            if (c.fail > 400) continue;
            short prof = *(short *)(g.skills + 0x14 + (ULONG_PTR)want * 0x90);
            int req = prof > 0 ? g.effect_of(prof, want) : 0;
            if (req <= 0) { c.fail = 999; continue; }
            unsigned h = g.start(g.mgr, own, req, own != spx_owner(g) ? (c.track == 0 ? 0 : TR[c.track & 3]) : TR[c.track & 3], c.m, 0);
            c.owner = own;
            if (h == FX_NONE) {
                if (++c.fail == 20) { typedef INT64 (__fastcall *PFN_FX_LOAD)(ULONG_PTR, int, int); ((PFN_FX_LOAD)(g_base + 0x189e80))(g.mgr, req, 0); }
                if (c.fail % 60 == 0) c.track++;                      // that part does not start: the next one
                continue;
            }
            g.loop(h); sfx_pin(g, h, c.m); c.h = h; c.fail = 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// ---- v5.221 VISIONS room (owner 2026-11-29: Visions / shaders "a place to test them with before / after, on / off"): visN tiles pick
// the post pass's preset N (cwo_post.inl PP_VIS: 0 off, 1 clarity, 2 vivid, 3 cinematic, 4 soft, 5 noir, 6 anime, 7 realistic, 8 retro)
// for this match only; SPLIT shows the picture without it on the left half and with it on the right (a white line between).
static const char *SL_VIS_NAMES[9] = {"OFF", "clarity", "vivid", "cinematic", "soft", "noir", "anime", "realistic", "retro"};
static void sl_vis_tile(const SlTile &T, int f) {
    char msg[96];
    if (T.kind == SL_SPLIT) {
        InterlockedExchange(&g_pp_lab_split, !g_pp_lab_split);
        sprintf_s(msg, "VISIONS: before | after %s", g_pp_lab_split ? "ON (left without, right with)" : "OFF");
    } else {
        const int NV = (int)(sizeof(PP_VIS) / sizeof(PP_VIS[0]));
        int k;
        if (T.arg == 98 || T.arg == 99) {                         // v5.228.0 BACK / NEXT: every look in turn (OFF skipped)
            int cur = g_pp_lab_vis > 0 ? (int)g_pp_lab_vis : 0;
            k = T.arg == 99 ? cur % (NV - 1) + 1 : (cur <= 1 ? NV - 1 : cur - 1);
        } else k = T.arg >= 0 && T.arg < NV ? T.arg : 0;
        InterlockedExchange(&g_pp_lab_vis, k);
        sprintf_s(msg, "VISIONS: %s%s", k <= 8 ? SL_VIS_NAMES[k] : PP_VIS[k].name, k ? " (this match only)" : " - no Vision");
    }
    if (f == 0) set_status(msg);
    if (g_sl_logs++ < 200) logf("skill lab: %s", msg);
}

// v5.225.0 (owner 2026-11-29): the GUARD tile's place is set
// again on every drawn frame for half a second - one place can be used up by an update that is then undone by the 60 FPS restore
static float g_slg_to[8][3];
static ULONGLONG g_slg_until[8];
static void sl_guard_go(int g, ULONG_PTR a, const float *to) {
    if (g < 0 || g >= 8) return;
    memcpy(g_slg_to[g], to, 12); g_slg_until[g] = GetTickCount64() + 500;
    mv_place_fighter(g, to); if (a) mv_set_home(a, to);
}
static void sl_guard_repeat(ULONG_PTR *acts, int nf) {
    ULONGLONG now = GetTickCount64();
    for (int g = 0; g < nf && g < 8; g++) {
        if (!g_slg_until[g]) continue;
        if (now > g_slg_until[g] || !g_in_match || !acts[g] || !*(int *)(acts[g] + 0x20)) { g_slg_until[g] = 0; continue; }
        mv_place_fighter(g, g_slg_to[g]); mv_set_home(acts[g], g_slg_to[g]);
    }
}
static void sl_step() {                                           // render path, game thread
    if (g_sl_nr < 0) sl_load();
    if (g_sl_nr <= 0) return;
    if (!g_in_match || ed_online()) {
        for (int i = 0; i < g_sl_nr; i++) g_sl_rooms[i].built = false;
        memset(g_sl_in, 0, sizeof(g_sl_in)); memset(g_sl_unlim, 0, sizeof(g_sl_unlim)); memset(g_sl_drop, 0, sizeof(g_sl_drop));
        memset(g_sl_colidx, 0, sizeof(g_sl_colidx)); for (int k = 0; k < 8; k++) g_sl_cc_orig[k] = -1;
        if (g_sl_tab_mine) { sfx_colour_off(); g_sl_tab_mine = false; } memset(g_sla_cycle, 0, sizeof(g_sla_cycle)); memset(g_sl_wear, 0, sizeof(g_sl_wear)); g_sl_tgt_me = false;
        InterlockedExchange(&g_pp_lab_vis, -1); InterlockedExchange(&g_pp_lab_split, 0);   // v5.221 Visions room: this match only
        memset(g_slc_skill, 0, sizeof(g_slc_skill)); for (int i = 0; i < 12; i++) { g_slc[i].h = FX_NONE; g_slc[i].skill = 0; }
        return;
    }
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage) return;
    __try {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        for (int i = 0; i < g_sl_nr; i++) if (!_stricmp(g_sl_rooms[i].file, stage) && !g_sl_rooms[i].built) sl_build(g_sl_rooms[i]);
        for (int t = 0; t < g_sl_nt; t++) {
            const SlTile &T = g_sl_tiles[t];
            if (_stricmp(T.file, stage)) continue;
            SlRoom *R = NULL;
            for (int i = 0; i < g_sl_nr; i++) if (g_sl_rooms[i].n == T.room && !_stricmp(g_sl_rooms[i].file, stage)) R = &g_sl_rooms[i];
            if (!R) continue;
            for (int f = 0; f < nf; f++) {
                ULONG_PTR a = acts[f];
                if (!a || !*(int *)(a + 0x20) || g_gt_guard[f]) { g_sl_in[t][f] = false; continue; }
                bool in = sl_in(T.r, (const float *)(a + 0x12E40));
                if (in && !g_sl_in[t][f]) {
                    int step = T.kind == SL_M10 ? -10 : T.kind == SL_M1 ? -1 : T.kind == SL_P1 ? 1 : T.kind == SL_P10 ? 10 : 0;
                    if (step && R->nids > 0) R->sel = ((R->sel + step) % R->nids + R->nids) % R->nids;
                    else if (T.kind == SL_GIVE && R->nids > 0) sl_give(f, a, R->ids[R->sel]);
                    else if (T.kind == SL_UNLIM) { g_sl_unlim[f] = true; if (f == 0) set_status("SKILL LAB: unlimited uses ON (test mode)"); }
                    else if (T.kind == SL_NORMAL) { g_sl_unlim[f] = false; sl_normal(a); if (f == 0) set_status("SKILL LAB: uses back to normal"); }
                    else if (T.kind == SL_ADD || T.kind == SL_CLEAR) sl_char_tile(T.kind, *R, f);
                    else if (T.kind == SL_CTYPE || T.kind == SL_APPLY || T.kind == SL_REMOVE) sl_caps_tile(T.kind, *R, f);
                    else if (T.kind == SL_PLACE) {                // v5.224.2 a capsule of the picked type in front of you (hand kept)
                        int sk = 0;
                        for (int i = 0; i < R->nids && !sk; i++) { const char *r = sl_rec(R->ids[i]); if (r && *(const short *)(r + 0x0E) == g_slc_type) sk = R->ids[i]; }
                        if (sk) { sl_give(f, a, sk, false); if (f == 0) { char m[96]; sprintf_s(m, "CAPSULES: a %s capsule (%.24s) in front of you", SL_CTYPES[g_slc_type], sc_skill_name(sk)); set_status(m); } }
                    }
                    else if (T.kind == SL_VIS || T.kind == SL_SPLIT) sl_vis_tile(T, f);
                    else if ((T.kind >= SL_TARGET && T.kind <= SL_UNWEAR) || T.kind == SL_COL || T.kind == SL_WHERE || T.kind == SL_LIFE1) sl_aura_tile(T, *R, acts, nf, f);
                    else if (T.kind == SL_GUARD) {
                        bool any_dummy = false;                   // no Guard (Single Play): the other fighters come instead
                        for (int g = 0; g < nf; g++) if (g_gt_guard[g] && acts[g] && *(int *)(acts[g] + 0x20)) any_dummy = true;
                        for (int g = 0; g < nf; g++) {
                            if (any_dummy ? !g_gt_guard[g] : g == f) continue;
                            if (!acts[g] || !*(int *)(acts[g] + 0x20)) continue;
                            const float *p = (const float *)(a + 0x12E40);
                            float hd = (float)*(int *)(a + 0x12E58) / 5215.18896f;
                            float to[3] = {p[0] + sinf(hd) * 40.0f, p[1], p[2] + cosf(hd) * 40.0f};
                            sl_guard_go(g, acts[g], to);        // v5.225.0 placed again for 0.5 s (his own update can miss one)
                            if (f == 0) set_status("SKILL LAB: the Guard is here");
                        }
                    }
                }
                g_sl_in[t][f] = in;
            }
        }
        sl_unlimited(acts, nf);
        sl_guard_repeat(acts, nf);
        sl_drops();
        sl_caps_step();
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// v5.223 JAPANESE NAMES (owner 2026-11-29): CwoJaNames.txt "id<TAB>name"
// in Shift-JIS, made by 13_Independent_Research_Tools/ja_skill_names.py from the game's own gsdata_ja.dat (text id = record +0;
// text entries 0x34018, strings from 0x35284 - read from the clean files). The loader's text call draws with the game's debug font,
// a Shift-JIS sheet (dbfont.dds: kana + kanji; the status box has drawn its 0x81A1 glyph since v0.3.2), so the bytes go straight in.
// Stock skills only (the game has no Japanese name for BFR / Illusion / created skills): nothing is drawn for those.
static char (*g_sl_ja)[48];
static int g_sl_ja_state = -1;                                    // -1 not read, 0 none, 1 read
// v5.224.5 (owner 2026-11-29: the Skill Lab goes into the BFR pack): no name file is shipped (it would be game data) - the loader reads
// the player's OWN gsdata_ja.dat beside the game (same layout as ja_skill_names.py: record i at +0x18 + 0x90 i, first short = text id;
// 393 text entries at 0x34018 {id, name offset, desc offset}; UTF-8 strings from 0x35284) and turns each name into Shift-JIS
static void sl_ja_from_game() {
    wchar_t exe[MAX_PATH], path[MAX_PATH];
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH)) return;
    wchar_t *sl = wcsrchr(exe, L'\\'); if (sl) *sl = 0;
    swprintf_s(path, MAX_PATH, L"%s\\Assets\\Data\\gstorage\\gsdata_ja.dat", exe);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"rb") != 0 || !fp) { logf("skill lab: no gsdata_ja.dat beside the game - no Japanese names"); return; }
    fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET);
    unsigned char *b = n > 0x40000 && n < 0x800000 ? (unsigned char *)malloc(n) : NULL;
    if (b && fread(b, 1, n, fp) != (size_t)n) { free(b); b = NULL; }
    fclose(fp);
    if (!b) return;
    const long TEXT = 0x34018, POOL = 0x35284;
    int got = 0;
    if (*(unsigned *)b == 0x44004 && n > POOL) {
        if (!g_sl_ja) g_sl_ja = (char (*)[48])calloc(1200, 48);
        for (int i = 1; g_sl_ja && i < 753; i++) {
            long r = 0x18 + 0x90L * i;
            if (r + 2 > n) break;
            short tid = *(short *)(b + r);
            if (tid <= 0) continue;
            for (int k = 0; k < 393; k++) {
                const int *e = (const int *)(b + TEXT + 12 * k);
                if (e[0] != tid) continue;
                long o = POOL + e[1];
                if (e[1] < 0 || o >= n) break;
                wchar_t w[48]; char sj[48];
                int wl = MultiByteToWideChar(CP_UTF8, 0, (const char *)b + o, -1, w, 48);
                int sl2 = wl > 0 ? WideCharToMultiByte(932, 0, w, -1, sj, 48, NULL, NULL) : 0;
                if (sl2 > 1) { strncpy_s(g_sl_ja[i], 48, sj, _TRUNCATE); got++; }
                break;
            }
        }
    }
    free(b);
    g_sl_ja_state = got ? 1 : 0;
    logf("skill lab: %d Japanese name(s) from the game's own gsdata_ja.dat", got);
}
static void sl_ja_load() {
    g_sl_ja_state = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoJaNames.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"rb") != 0 || !fp) { sl_ja_from_game(); return; }
    if (!g_sl_ja) g_sl_ja = (char (*)[48])calloc(1200, 48);
    int n = 0;
    char line[160];
    while (g_sl_ja && fgets(line, sizeof(line), fp)) {
        if (line[0] == '#') continue;
        char *tab = strchr(line, '\t');
        if (!tab) continue;
        int id = atoi(line);
        if (id <= 0 || id >= 1200) continue;
        char *s = tab + 1, *e = s + strlen(s);
        while (e > s && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
        strncpy_s(g_sl_ja[id], 48, s, _TRUNCATE);
        n++;
    }
    fclose(fp);
    g_sl_ja_state = n ? 1 : 0;
    logf("skill lab: %d Japanese name(s)", n);
}
static const char *sl_ja_name(int id) {
    if (g_sl_ja_state < 0) sl_ja_load();
    if (g_sl_ja_state <= 0 || id <= 0 || id >= 1200 || !g_sl_ja[id][0]) return NULL;
    return g_sl_ja[id];
}

static void sl_draw() {                                           // the dial panel while player 1 is in a skill room
    if (g_sl_nr <= 0 || !g_in_match || ed_online()) return;
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage) return;
    ULONG_PTR a = cwo_actors()[0];
    if (!a || !*(int *)(a + 0x20)) return;
    const float *p = (const float *)(a + 0x12E40);
    SlRoom *R = NULL;
    for (int i = 0; i < g_sl_nr; i++) if (!_stricmp(g_sl_rooms[i].file, stage) && sl_in(g_sl_rooms[i].r, p)) R = &g_sl_rooms[i];
    if (!R || !R->built) return;
    int glyphs = *(int *)(g_base + RVA_GLYPHS), cap = *(int *)(g_base + RVA_GLYPH_CAP);
    if (glyphs > cap - 300 || *(int *)(g_base + RVA_OFS_X) != 0 || *(int *)(g_base + RVA_OFS_Y) != 0) return;
    int *space = (int *)(g_base + RVA_FONT_SPACE), *gap = (int *)(g_base + RVA_FONT_GAP);
    int *fh = (int *)(g_base + RVA_FONT_H), *fw = (int *)(g_base + RVA_FONT_W), *x0 = (int *)(g_base + RVA_FONT_X0);
    DWORD *rgba = (DWORD *)(g_base + RVA_FONT_RGBA);
    int s_space = *space, s_gap = *gap, s_h = *fh, s_w = *fw, s_x0 = *x0;
    DWORD s_rgba[4]; memcpy(s_rgba, rgba, sizeof(s_rgba));
    PFN_TEXT text = (PFN_TEXT)(g_base + RVA_TEXT);
    // v5.220.4 (owner 2026-11-29): every line is
    // narrowed until it fits inside the panel (232 of its 248 units; measured in game: a glyph advances about its width + 1)
    auto put = [&](int px, int py, const char *s, DWORD col, int h, int w) {
        int n = (int)strlen(s);
        while (w > 3 && n * (w + 1) > 232) w--;
        *space = 0; *gap = 2; *fh = h; *fw = w; set_rgba(rgba, 0xFF000000); text(px + 1, py + 1, s); set_rgba(rgba, col); text(px, py, s); };
    static const DWORD SCHOOL_COL[11] = {0xFFE0E0E0, 0xFFFFA0A0, 0xFFF0F0A0, 0xFFA0F0A0, 0xFFA0A0FF, 0xFFFFA0F0, 0xFFD8DCE4, 0xFFFFE080,
                                         0xFF90D0F0, 0xFFF0C090, 0xFFC0A0FF};
    static const char *CAPS[7] = {"", "ATTACK", "DEFENCE", "ERASE", "STATUS", "SPECIAL", "ENVIRONMENT"};
    const int PY = 32 + ah_top_free();                            // v5.222 + below the Arena Top HUD                                            // v5.220: below the status line (it drew over the panel at 4)
    __try {
        DWORD col = SCHOOL_COL[R->school >= 0 && R->school <= 10 ? R->school : 0];
        game_box(196, PY, 248, 74, 0xB0000000);
        game_box(196, PY, 248, 2, col);
        char l1[64], l2[64], l3[64];
        sprintf_s(l1, "SKILL LAB - %s", R->name);
        put(204, PY + 5, l1, col, 12, 6);
        if (R->school == 10) {                                      // v5.221 the Visions room
            LONG v = g_pp_lab_vis;
            sprintf_s(l2, "VISION: %s", v > 0 && v <= 8 ? SL_VIS_NAMES[v] : "OFF (your own Visions)");
            put(204, PY + 22, l2, 0xFFFFFFFF, 14, 7);
            sprintf_s(l3, "before | after: %s", g_pp_lab_split ? "ON - left without, right with" : "OFF");
            put(204, PY + 41, l3, 0xFFC8C8C8, 10, 5);
            put(204, PY + 52, "a tile per Vision - for this match only", 0xFFFFE080, 9, 5);
        } else if (R->school == 8) {                                // v5.221 the Characters room
            int ch = R->nids > 0 ? R->ids[R->sel] : -1;
            sprintf_s(l2, "CHARACTER  %.24s", ch >= 0 && ch < g_lob_nch ? g_lob_ch[ch].name : "-");
            put(204, PY + 22, l2, 0xFFFFFFFF, 14, 7);
            int n = sl_roster_n();
            sprintf_s(l3, "next start: %d fighters (%s)  (%d / %d)", 2 + n, n ? "Battle Royale" : "One-on-One", R->sel + 1, R->nids);
            put(204, PY + 41, l3, 0xFFC8C8C8, 10, 5);
            put(204, PY + 52, "ADD / CLEAR, then leave the match + Start Game", 0xFFFFE080, 9, 5);
        } else if (R->nids <= 0) { put(204, PY + 23, "no skills of this school in the game", 0xFFFFFFFF, 12, 6); }
        else {
            int id = R->ids[R->sel];
            const char *r = sl_rec(id);
            int shown = r ? *(const short *)(r + 2) : id, ct = r ? *(const short *)(r + 0x0E) : 0, cost = r ? *(const short *)(r + 0x28) : 0;
            int uses = r ? *(const short *)(r + 0x30) : 0;
            sprintf_s(l2, "SKILL ID %03d  %.28s", shown, sc_skill_name(id));
            put(204, PY + 20, l2, 0xFFFFFFFF, 14, 7);
            const char *ja = sl_ja_name(id);                        // v5.223 the game's Japanese name under it
            if (ja) put(204, PY + 36, ja, 0xFFFFE8C0, 12, 6);
            char us[12]; if (uses > 0) sprintf_s(us, "%d", uses); else strcpy_s(us, "unlimited");
            sprintf_s(l3, "%s capsule  aura %d  uses %s  (%d / %d)", ct >= 0 && ct <= 6 ? CAPS[ct] : "?", cost, us, R->sel + 1, R->nids);
            put(204, PY + 52, l3, 0xFFC8C8C8, 10, 5);
            if (R->school == 9) {                                   // v5.221 the Capsules room
                char l4[96];
                int w = g_slc_skill[g_slc_type];
                sprintf_s(l4, "%s capsules wear: %.24s", SL_CTYPES[g_slc_type], w ? sc_skill_name(w) : "nothing (normal)");
                put(204, PY + 63, l4, 0xFFFFE080, 9, 5);
            } else if (R->school == 7) {                            // v5.220 the Aura room: who the tiles change and what they wear
                ULONG_PTR *acts = cwo_actors();
                int t = sl_target(acts, cwo_nfighters(), 0);
                char l4[96];
                sprintf_s(l4, "TARGET %s  aura %s%s", t == 0 ? "YOU" : t >= 0 && g_gt_guard[t] ? "GUARD" : "CPU", t >= 0 && g_sla_cycle[t] ? "cycling" : SL_AURA_NAME[t >= 0 ? g_sl_colidx[t] : 0],
                          t >= 0 && g_sl_wear[t] ? "  wears a skill" : "");
                put(204, PY + 63, l4, 0xFFFFE080, 9, 5);
            } else put(204, PY + 63, g_sl_unlim[0] ? "UNLIMITED USES ON" : "", 0xFF80FF80, 9, 5);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    memcpy(rgba, s_rgba, sizeof(s_rgba));
    *space = s_space; *gap = s_gap; *fh = s_h; *fw = s_w; *x0 = s_x0;
}

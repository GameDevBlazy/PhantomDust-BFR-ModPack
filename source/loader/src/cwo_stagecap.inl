// ---- v5.213 STAGE CAPSULES (owner 2026-11-29). Offline matches only. Independently authored.
// CwoStageCapsules.txt in the loader folder: STAGE X Y Z RESPAWN_S SKILL[,SKILL...]   (up to 8 lines, up to 8 skills each)
// Game facts (recorded: IGT-058 Skywalk patch, loader drop_skill / drop_watch; Ghidra pass 065 2026-11-29):
//   capsule table *0x140584f80 (cwo_caps): fighter p's spot k at +0xD10 + (p * 3 + k) * 0x48 {place f32[3]; +0xC state 0 waiting /
//   2 lying there; +0x10 countdown; +0x18 the skill}; a waiting spot given a place, a skill and countdown 1 gets its capsule from
//   the game next tick; when it is taken the spot's own place and card go back (deck count +0xC80 - 1 if the card drawn was -1).
//   A full hand: the game's own skill effect FUN_140263180 takes a lying capsule with FUN_14014fd10(capsule table, fighter, spot, 0)
//   and puts its skill in a hand slot with the capture FUN_140261a00 - the same two calls are used here.
// What this does: for every fighter, each listed capsule takes one of that fighter's WAITING spots and shows there with a skill
// picked at random from the line (so it never comes out of an arsenal); taken, the spot gets its own place and card back and the
// capsule comes again RESPAWN_S later with a new pick. A fighter standing on it with a full hand gets it in hand slot 1 (top),
// replacing that card, and the capsule is taken the game's way.
struct ScLine { char file[16]; float x, y, z, respawn; int sk[8], nsk; };
struct ScRun { int k, phase, skill; float pos[3]; int card; ULONGLONG next; int borrowed, bk; };
static ScLine g_sc_l[8];
static int g_sc_ln = -1;
static ScRun g_sc_r[8][8];                                       // line x fighter
static char g_sc_stage[16];
static unsigned g_sc_logs;
static const ULONG_PTR RVA_CAPS_TAKE = 0x14fd10;
typedef void(__fastcall *PFN_CAPS_TAKE)(void *, int, int, int);

static void stc_load() {
    g_sc_ln = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoStageCapsules.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") == 0 && fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp) && g_sc_ln < 8) {
            if (line[0] == '#') continue;
            ScLine L = {};
            char list[128] = "";
            if (sscanf_s(line, "%15s %f %f %f %f %127s", L.file, (unsigned)sizeof(L.file), &L.x, &L.y, &L.z, &L.respawn, list, (unsigned)sizeof(list)) < 6) continue;
            char *ctx = NULL;
            for (char *t = strtok_s(list, ",", &ctx); t && L.nsk < 8; t = strtok_s(NULL, ",", &ctx)) { int v = atoi(t); if (v > 0 && v < 1128) L.sk[L.nsk++] = v; }
            if (L.nsk == 0 || L.respawn < 1 || L.respawn > 600) { logf("stage capsules: line '%s' refused (1-8 skills, respawn 1-600 s)", L.file); continue; }
            g_sc_l[g_sc_ln++] = L;
        }
        fclose(fp);
    }
    logf("stage capsules: %d line(s)%s", g_sc_ln, g_sc_ln ? "" : " - off");
}

static char *stc_spot(int p, int k) { return cwo_caps(0xD10 + (ULONG_PTR)(p * 3 + k) * 0x48); }

static void stc_step() {                                          // render path, every frame (as drop_watch)
    if (g_sc_ln < 0) stc_load();
    if (g_sc_ln == 0) return;
    char buf[16];
    const char *stage = (g_in_match && !ed_online()) ? zn_stage_name(buf, sizeof(buf)) : NULL;
    if (!stage || _stricmp(stage, g_sc_stage)) {                 // a new match: nothing of ours is in the spots (the game reset them)
        memset(g_sc_r, 0, sizeof(g_sc_r));
        for (int l = 0; l < 8; l++) for (int p = 0; p < 8; p++) { g_sc_r[l][p].k = -1; g_sc_r[l][p].next = GetTickCount64() + 5000; }
        strncpy_s(g_sc_stage, stage ? stage : "", _TRUNCATE);
        if (!stage) return;
    }
    ULONGLONG now = GetTickCount64();
    __try {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 4) nf = 4;            // the capsule table has rows for fighters 1-4
        for (int l = 0; l < g_sc_ln; l++) {
            const ScLine &L = g_sc_l[l];
            if (_stricmp(L.file, stage)) continue;
            for (int p = 0; p < nf; p++) {
                ScRun &r = g_sc_r[l][p];
                ULONG_PTR a = acts[p];
                if (!a || !*(int *)(a + 0x20)) continue;
                if (r.k < 0) {                                   // waiting to show: take one of the fighter's waiting spots
                    if (now < r.next) continue;
                    int k = -1;
                    for (int i = 0; i < 3 && k < 0; i++) {
                        bool ours = false;
                        for (int l2 = 0; l2 < g_sc_ln; l2++) if (g_sc_r[l2][p].k == i) ours = true;
                        if (!ours && *(int *)(stc_spot(p, i) + 0xC) == 0) k = i;
                    }
                    static ULONGLONG s_diag[8];
                    if (now > s_diag[p]) {
                        s_diag[p] = now + 10000;
                        logf("stage capsules: fighter %d spots - states %d / %d / %d, skills %d / %d / %d", p + 1,
                             *(int *)(stc_spot(p, 0) + 0xC), *(int *)(stc_spot(p, 1) + 0xC), *(int *)(stc_spot(p, 2) + 0xC),
                             *(int *)(stc_spot(p, 0) + 0x18), *(int *)(stc_spot(p, 1) + 0x18), *(int *)(stc_spot(p, 2) + 0x18));
                    }
                    if (false && k < 0 && now >= r.next + 3000) {   // v5.214.3 off (owner: it "took from the player's arsenal list")         // none free for 3 s: borrow one, the game's own take (FUN_14014fd10)
                        for (int i = 0; i < 3 && k < 0; i++) {
                            bool ours = false;
                            for (int l2 = 0; l2 < g_sc_ln; l2++) if (g_sc_r[l2][p].k == i) ours = true;
                            char *sp = stc_spot(p, i);
                            if (!ours && *(int *)(sp + 0xC) == 2) {
                                r.card = *(int *)(sp + 0x18);   // its card comes back in this spot afterwards
                                ((PFN_CAPS_TAKE)(g_base + RVA_CAPS_TAKE))(cwo_caps(0), p, i, 0);
                                r.borrowed = 1; r.bk = i;
                                if (g_sc_logs++ < 200) logf("stage capsules: fighter %d - no free spot; spot %d's capsule (skill %d) taken back to make room", p + 1, i, r.card);
                                break;
                            }
                        }
                        r.next = now;                             // look again next frame (the spot is waiting now)
                        continue;
                    }
                    if (k < 0) continue;
                    char *s = stc_spot(p, k);
                    memcpy(r.pos, s, 12);
                    if (!(r.borrowed && r.bk == k)) r.card = *(int *)(s + 0x18);   // a borrowed spot gets back the card it had
                    r.borrowed = 0;
                    r.skill = L.sk[rand() % L.nsk];
                    float to[3] = {L.x, L.y, L.z};
                    memcpy(s, to, 12);
                    *(int *)(s + 0x18) = r.skill;
                    *(int *)(s + 0x10) = 1;
                    r.k = k; r.phase = 1;
                    if (g_sc_logs++ < 200) logf("stage capsules: fighter %d spot %d shows skill %d at (%.0f, %.0f, %.0f)", p + 1, k, r.skill, L.x, L.y, L.z);
                    continue;
                }
                char *s = stc_spot(p, r.k);
                int state = *(int *)(s + 0xC);
                if (r.phase == 1 && state == 2) r.phase = 2;
                if (r.phase == 2 && state == 2) {                // lying there: a fighter on it with a full hand takes it into slot 1
                    const float *fp = (const float *)(a + 0x12E40);
                    float dx = fp[0] - L.x, dz = fp[2] - L.z, dy = fp[1] - L.y;
                    if (dx * dx + dz * dz < 15.0f * 15.0f && dy > -15.0f && dy < 25.0f && sc_fighter_free(a)) {
                        bool full = true;
                        for (int i = 0; i < 4; i++) if (sc_slot_free(sc_hand_slot(a, i))) full = false;
                        char *sl = sc_hand_slot(a, 0);
                        if (full && *(int *)(sl + 0x3c) == -1 && *(int *)(sl + 0x40) == -1) {
                            int was = *(int *)(sl + 0x30);
                            if (sc_capture(sl, r.skill)) {
                                ((PFN_CAPS_TAKE)(g_base + RVA_CAPS_TAKE))(cwo_caps(0), p, r.k, 0);
                                if (g_sc_logs++ < 200) logf("stage capsules: fighter %d had a full hand - skill %d replaces slot 1 (was %d)", p + 1, r.skill, was);
                            }
                        }
                    }
                    continue;
                }
                if (r.phase == 2 && state != 2) {                // taken: the spot's own place and card back
                    int card = *(int *)(s + 0x18);
                    memcpy(s, r.pos, 12);
                    if (card == -1) (*(int *)cwo_caps(0xC80 + 4 * (ULONG_PTR)p))--;   // fighter p's deck place (FUN_140263180: 0x140585c00 + 4 p)
                    *(int *)(s + 0x18) = r.card;
                    if (g_sc_logs++ < 200) logf("stage capsules: fighter %d took skill %d; spot %d restored", p + 1, r.skill, r.k);
                    r.k = -1; r.phase = 0; r.next = now + (ULONGLONG)(L.respawn * 1000.0f);
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_sc_logs++ < 5) logf("stage capsules: a capsule spot could not be read - skipped this frame");
    }
}

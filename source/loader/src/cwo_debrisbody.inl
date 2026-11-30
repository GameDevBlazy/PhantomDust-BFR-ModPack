// ---- v5.214 THROWN BODY (a community suggestion the owner passed on 2026-11-29: "use Vacuum bullet for that and once a player is
// hit there hit box turns into debris so anything that they intersect with takes damage. And then once they fall and get up the
// hit box is turned back to the players upon the i-frames"; the owner). Offline matches only. MODS.
// Independently authored. CwoThrownBody.txt in the loader folder: SKILL DAMAGE RADIUS_M  (one line per skill that throws a body)
// Game facts (Ghidra pass 065 + capstone, clean 9ba7411b, 2026-11-29): the hit applier FUN_14026f870(target part, skill object)
// calls the on-hit step FUN_140272bc0(target status block = part[0x17], skill object, ..) once per landed hit (not when defended),
// from exe+26fba3 (its only call); skill object +0x14 = the skill; status block +0x61a0 = the fighter (cwo_stagefx.inl). A fighter
// is free again (stood up, its own control back) when FUN_1402517c0's test holds (sc_fighter_free: state +0x12F04 & ~9 == 0, no
// queued use). Damage FUN_14024d7a0(block, -n); the game's own hit reaction FUN_140258690 (spx_react, knocked down).
// What this does: the call at exe+26fba3 goes through the loader (refused unless stock); a landed hit of a listed skill marks the
// target as a thrown body. While it flies and lies there (until it is free again, at most 6 s), every other fighter it comes within
// RADIUS of is hit once: DAMAGE health (0 = none) and the game's own knock-down. When the thrown fighter stands up its body is its
// own again.
struct TbLine { int skill, damage; float radius; };
struct TbBody { bool on; int line; ULONGLONG t0; unsigned hit_mask; int damage; };
static TbLine g_tb[8];
static int g_tb_n = -1, g_tb_state;
static TbBody g_tbb[8];
static unsigned g_tb_logs;
static const ULONG_PTR TB_SITE = 0x26fba3, TB_TARGET = 0x272bc0;
typedef INT64(__fastcall *PFN_TB_ONHIT)(void *, void *, void *, void *);
static PFN_TB_ONHIT g_tb_orig;

static void tb_load() {
    g_tb_n = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoThrownBody.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") == 0 && fp) {
        char line[128];
        while (fgets(line, sizeof(line), fp) && g_tb_n < 8) {
            if (line[0] == '#') continue;
            TbLine t = {};
            if (sscanf_s(line, "%d %d %f", &t.skill, &t.damage, &t.radius) < 3) continue;
            if (t.skill <= 0 || t.skill >= 1128 || t.damage < 0 || t.damage > 20 || t.radius < 0.5f || t.radius > 6) {
                logf("thrown body: line refused (skill 1-1127, damage 0-20, radius 0.5-6 m): %s", line); continue;
            }
            g_tb[g_tb_n++] = t;
        }
        fclose(fp);
    }
    logf("thrown body: %d skill(s)%s", g_tb_n, g_tb_n ? "" : " - off");
}

static INT64 __fastcall tb_onhit_w(void *block, void *obj, void *c, void *d) {
    INT64 r = g_tb_orig(block, obj, c, d);
    __try {
        if (g_tb_n > 0 && g_in_match && !ed_online()) {
            int skill = *(int *)((char *)obj + 0x14);
            for (int l = 0; l < g_tb_n; l++) {
                if (g_tb[l].skill != skill) continue;
                ULONG_PTR fighter = *(ULONG_PTR *)((char *)block + 0x61a0);
                ULONG_PTR *acts = cwo_actors();
                for (int f = 0; f < 8; f++) {
                    if (acts[f] != fighter) continue;
                    g_tbb[f].on = true; g_tbb[f].line = l; g_tbb[f].t0 = GetTickCount64(); g_tbb[f].hit_mask = 1u << f; g_tbb[f].damage = g_tb[l].damage;
                    if (g_tb_logs++ < 200) logf("thrown body: fighter %d hit by skill %d - its body is debris until it stands up", f + 1, skill);
                    break;
                }
                break;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}

static void tb_install() {
    const unsigned char *s = (const unsigned char *)(g_base + TB_SITE);
    if (s[0] != 0xE8 || g_base + TB_SITE + 5 + *(const int *)(s + 1) != g_base + TB_TARGET) {
        g_tb_state = -1; logf("thrown body: the on-hit call (exe+%llx) is not the stock call - off", (unsigned long long)TB_SITE); return;
    }
    ULONG_PTR stub = sixf2_near_alloc(0x40, PAGE_EXECUTE_READWRITE);
    if (!stub) { g_tb_state = -1; logf("thrown body: no memory within reach - off"); return; }
    unsigned char *st = (unsigned char *)stub;
    void *fn = (void *)tb_onhit_w;
    st[0] = 0x48; st[1] = 0xB8; memcpy(st + 2, &fn, 8); st[10] = 0xFF; st[11] = 0xE0;
    g_tb_orig = (PFN_TB_ONHIT)(g_base + TB_TARGET);
    long long dd = (long long)stub - (long long)(g_base + TB_SITE + 5);
    if (dd < INT_MIN || dd > INT_MAX) { g_tb_state = -1; return; }
    int rel = (int)dd;
    DWORD old;
    if (!VirtualProtect((void *)(g_base + TB_SITE + 1), 4, PAGE_EXECUTE_READWRITE, &old)) { g_tb_state = -1; return; }
    memcpy((void *)(g_base + TB_SITE + 1), &rel, 4);
    VirtualProtect((void *)(g_base + TB_SITE + 1), 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    g_tb_state = 1;
    logf("thrown body: the on-hit call (exe+%llx) goes through the loader", (unsigned long long)TB_SITE);
}

// v5.214.6 TOSS TILES (a community suggestion the owner passed on 2026-11-29, Sharky: thrown objects hurt by their weight, "a
// player's body throwing another player against another player should probably take like ... 3 damage ... make a step tile that the
// character steps on, and it will toss the targeted character that you are looking at"): CwoStageZones.txt kind toss DAMAGE. A
// fighter stepping onto the tile tosses the fighter it is locked on to (fighter +0x13F20 = the lock target, cwo_mirror.inl): the
// game's own knock-away reaction (FUN_140258690, profile 61 = Hyperkick's kick-away, the skill records' +0x6E) and an upward speed
// (+0x12E84); while it flies its body is a thrown body that hits for DAMAGE.
static bool g_tt_on[8];
static void tt_step(ULONG_PTR *acts, int nf) {
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage) return;
    for (int f = 0; f < nf; f++) {
        ULONG_PTR a = acts[f];
        if (!a || !*(int *)(a + 0x20)) { g_tt_on[f] = false; continue; }
        int dmg = -1;
        for (int i = 0; i < g_zn_n; i++)
            if (g_zn[i].kind == ZN_TOSS && !_stricmp(g_zn[i].file, stage) && zn_in(g_zn[i], (const float *)(a + 0x12E40))) dmg = (int)g_zn[i].v;
        bool on = dmg >= 0 && !g_gt_dummy_at[f] && !g_gt_guard[f];                 // v5.216.1 a dummy Guard never works the tile (it tossed player 1)
        if (on && !g_tt_on[f]) {
            int t = *(int *)(a + 0x13F20);
            ULONG_PTR v = t >= 0 && t < nf && t != f ? acts[t] : 0;
            if (v && *(int *)(v + 0x20)) {
                ULONG_PTR m = v + 0x12F00;
                if (*(ULONG_PTR *)(m + 0xBD0) == v) ((PFN_HIT_REACT)(g_base + RVA_HIT_REACT))(m, 61, -1, *(int *)(a + 0x12E68), 0, 0);
                *(float *)(v + 0x12E84) = 6.0f;
                g_tbb[t].on = true; g_tbb[t].line = 0; g_tbb[t].t0 = GetTickCount64(); g_tbb[t].hit_mask = 1u << t; g_tbb[t].damage = dmg;
                logf("toss tile: fighter %d tossed fighter %d (its body hits for %d)", f + 1, t + 1, dmg);
            } else logf("toss tile: fighter %d stepped on it - no lock-on target", f + 1);
        }
        g_tt_on[f] = on;
    }
}

// v5.217 HUMAN CANNONBALL v2 (owner 2026-11-29). Skill 481 has 2 uses
// (record +0x30 = uses, CwoNewSkills r30=2). Its own shot never flies: the loader sees the skill object of 481 as it is cast (every
// skill object update passes cwo_slowshot.inl; frame count +0x1C <= 3 = a new cast, caster = the fighter nearest its first place
// +0x140) and moves it 500 m down. First use: the caster's lock target (+0x13F20) is lifted 3 m and held there (put back at that
// place inside its own update, fall speed 0; the game's hit reaction once). Second use within 10 s, locked on another fighter: the
// held body flies at that fighter (0.6 s, an arc) and hits it for the CwoThrownBody damage of 481 (3) and the game's knock-down;
// locked on nobody or the same fighter, or after 10 s: the held body is let go and falls.
static const int HC_SKILL = 481;
struct HcHold { bool on, flying, pk; int held, to; ULONGLONG t0, tfly; float at[3], from[3], base[3]; };
static HcHold g_hc[8];
static struct { ULONG_PTR o; int fc; } g_hc_obj[32];
static unsigned g_hc_next, g_hc_logs;
static int hc_damage() { for (int l = 0; l < g_tb_n; l++) if (g_tb[l].skill == HC_SKILL) return g_tb[l].damage; return 3; }
static void hc_cast(int c, ULONG_PTR *acts, int nf) {
    // v5.218.7 (owner 2026-11-29):
    // 1st use: the locked-on fighter rises slowly (3 m in 0.8 s) and is held; 2nd use while locked on someone else: thrown at that one;
    // 2nd use on nobody / the same fighter, or 10 s without one: let go. (5.218.3's 'the fighter beside you' way is gone.)
    ULONG_PTR a = acts[c];
    int t = *(int *)(a + 0x13F20);
    bool tok = t >= 0 && t < nf && t != c && acts[t] && *(int *)(acts[t] + 0x20);
    HcHold &h = g_hc[c];
    if (h.on && !h.flying) {
        if (tok && t != h.held) {
            h.flying = true; h.to = t; h.tfly = GetTickCount64();
            memcpy(h.from, (const void *)(acts[h.held] + 0x12E40), 12);
            if (g_hc_logs++ < 200) logf("psycho hurl: fighter %d throws fighter %d at fighter %d", c + 1, h.held + 1, t + 1);
        } else {
            h.on = false;
            if (g_hc_logs++ < 200) logf("psycho hurl: fighter %d lets fighter %d fall (%s)", c + 1, h.held + 1, tok ? "same target" : "no target");
        }
        return;
    }
    if (h.on) return;                                             // still flying
    if (!tok) { if (g_hc_logs++ < 200) logf("psycho hurl: fighter %d used it with no target", c + 1); return; }
    for (int k = 0; k < 8; k++) if (g_hc[k].on && g_hc[k].held == t) return;   // already held by someone
    h.on = true; h.flying = false; h.pk = true; h.held = t; h.t0 = GetTickCount64();
    memcpy(h.base, (const void *)(acts[t] + 0x12E40), 12); memcpy(h.at, h.base, 12);
    spx_react(acts[t]);
    if (g_hc_logs++ < 200) logf("psycho hurl: fighter %d lifts fighter %d (lock on another and use it again to throw)", c + 1, t + 1);
}
static void hc_seen(char *o) {                                    // game thread: one skill object's update
    if (*(int *)(o + 0x14) != HC_SKILL || !g_in_match || ed_online()) return;
    int fc = *(int *)(o + 0x1C);
    int slot = -1;
    for (int i = 0; i < 32; i++) if (g_hc_obj[i].o == (ULONG_PTR)o) { slot = i; break; }
    bool fresh = slot < 0 ? fc <= 3 : fc < g_hc_obj[slot].fc;
    if (slot < 0) { slot = g_hc_next++ % 32; g_hc_obj[slot].o = (ULONG_PTR)o; }
    g_hc_obj[slot].fc = fc;
    float *pos = (float *)(o + 0x100), *last = (float *)(o + 0x140);
    if (fresh) {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        int best = -1; float bd = 1e30f;
        for (int f = 0; f < nf; f++) {
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20)) continue;
            const float *p = (const float *)(a + 0x12E40);
            float dx = p[0] - last[0], dz = p[2] - last[2], dd = dx * dx + dz * dz;
            if (dd < bd) { bd = dd; best = f; }
        }
        if (best >= 0 && bd < 400.0f * 400.0f) hc_cast(best, acts, nf);
    }
    pos[1] = last[1] = -5000.0f;                                  // its own shot never reaches anybody
}
static void hc_step(ULONG_PTR *acts, int nf) {
    ULONGLONG now = GetTickCount64();
    for (int c = 0; c < nf; c++) {
        HcHold &h = g_hc[c];
        if (!h.on) continue;
        ULONG_PTR v = h.held < nf ? acts[h.held] : 0;
        if (!acts[c] || !*(int *)(acts[c] + 0x20) || !v || !*(int *)(v + 0x20)) { h.on = false; continue; }
        if (!h.flying && h.pk && now - h.t0 < 800) {              // rising slowly (eased), then held at the top
            float t = (float)(now - h.t0) / 800.0f, e = t * t * (3.0f - 2.0f * t);
            h.at[0] = h.base[0]; h.at[1] = h.base[1] + 30.0f * e; h.at[2] = h.base[2];
            mv_place_fighter(h.held, h.at);
            continue;
        }
        if (!h.flying && h.pk) { h.at[0] = h.base[0]; h.at[1] = h.base[1] + 30.0f; h.at[2] = h.base[2]; }
        if (!h.flying) {
            if (now - h.t0 > 10000) {
                h.on = false;
                if (g_hc_logs++ < 200) logf("psycho hurl: 10 s without a target - fighter %d falls", h.held + 1);
                continue;
            }
            mv_place_fighter(h.held, h.at);
            continue;
        }
        ULONG_PTR tv = h.to < nf ? acts[h.to] : 0;
        if (!tv || !*(int *)(tv + 0x20)) { h.on = false; continue; }
        const float *q = (const float *)(tv + 0x12E40);
        float t = (float)(now - h.tfly) / 600.0f;
        if (t >= 1.0f) {
            int dmg = hc_damage();
            if (dmg > 0) ((PFN_HEALTH)(g_base + RVA_HEALTH_ADD))(tv + 0x40, -dmg);
            bool d1 = spx_react(tv), d2 = spx_react(v);
            h.on = false;
            if (g_hc_logs++ < 200) logf("psycho hurl: fighter %d crashed into fighter %d (-%d health%s%s)", h.held + 1, h.to + 1, dmg,
                                        d1 ? ", knocked down" : "", d2 ? ", the thrown one too" : "");
            continue;
        }
        float p[3];
        for (int k = 0; k < 3; k++) p[k] = h.from[k] + (q[k] + (k == 1 ? 10.0f : 0.0f) - h.from[k]) * t;
        p[1] += 40.0f * 4.0f * t * (1.0f - t);                    // an arc, 4 m at the top
        mv_place_fighter(h.held, p);
    }
}

static void tb_step() {                                          // every frame: thrown bodies hit whoever they reach
    if (g_tb_n < 0) tb_load();
    if (g_tb_state != 1) return;
    if (!g_in_match || ed_online()) { memset(g_tbb, 0, sizeof(g_tbb)); memset(g_hc, 0, sizeof(g_hc)); for (int f = 0; f < 8; f++) g_mv_still[f] = false; return; }
    ULONGLONG now = GetTickCount64();
    __try {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        if (g_zn_n > 0) tt_step(acts, nf);
        hc_step(acts, nf);
        // v5.216.1 (in game 2026-11-29, the owner's matches: the placed Guard walked onto the toss tile 4 s in): a placed dummy Guard
        // stays on its spot - when it has drifted more than 2 m and is not flying or down, it is put back (inside its fighter update)
        // v5.218.4 (owner 2026-11-29: the Guard is "teleported extremely fast back and forth from his original start point ... He's in
        // two places at once"; the log: his place every second alternated his spot / the half-way point / his start point - his own
        // steps kept taking him back while this put him on his spot): a standing placed Guard now runs NO motion / collision step at all
        // (cwo_movers.inl g_mv_still), so nothing of his own moves him; he is put back on his spot at most once a second, and moves
        // normally again while he is thrown, held, hit or down.
        for (int f = 0; f < nf; f++) {
            bool held = false;
            for (int k = 0; k < 8; k++) if (g_hc[k].on && g_hc[k].held == f) held = true;
            ULONG_PTR a0 = acts[f];
            g_mv_still[f] = g_gt_dummy_at[f] && g_gt_dummy_done[f] && !g_tbb[f].on && !held && a0 && *(int *)(a0 + 0x20) && sc_fighter_free(a0);
            if (!g_gt_dummy_at[f] || !g_gt_dummy_done[f] || g_tbb[f].on || held) continue;
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20)) continue;
            const float *p = (const float *)(a + 0x12E40);
            float d[3] = {g_gt_dummy_xz[f][0] - p[0], 0.0f, g_gt_dummy_xz[f][1] - p[2]};
            if (!sc_fighter_free(a) && d[0] * d[0] + d[2] * d[2] < 40000.0f) continue;   // v5.224.1 busy nearby: leave him; 20 m+ off: back

            if (!_finite(d[0]) || !_finite(d[2])) continue;
            // v5.218.1 cause of the dead Guard: this runs every drawn frame, but the queued move is used only when his own update runs - while it
            // did not run (the countdown) the same 'back home' move was added frame after frame, he was thrown far off (falls, -3 each) until
            // his place was no longer a number. Now his place is SET (mv_place_fighter: one place, not a sum of moves).
            static ULONGLONG s_back[8];
            if (d[0] * d[0] + d[2] * d[2] > 400.0f && GetTickCount64() - s_back[f] > 1000) {
                float home[3] = {g_gt_dummy_xz[f][0], p[1], g_gt_dummy_xz[f][1]};
                mv_place_fighter(f, home); mv_set_home(a, home); s_back[f] = GetTickCount64();
            }
            static float s_last[8][3];                            // v5.224.1 every jump of more than 10 m is logged (with why it was not held)
            if (s_last[f][0] != 0 || s_last[f][2] != 0) {
                float jx = p[0] - s_last[f][0], jz = p[2] - s_last[f][2];
                static unsigned s_jn;
                if (jx * jx + jz * jz > 10000.0f && s_jn++ < 60)
                    logf("dummy Guard: fighter %d jumped (%.0f, %.0f) -> (%.0f, %.0f, %.0f), his spot (%.0f, %.0f), state %d, still %d",
                         f + 1, s_last[f][0], s_last[f][2], p[0], p[1], p[2], g_gt_dummy_xz[f][0], g_gt_dummy_xz[f][1], *(int *)(a + 0x12F04), (int)g_mv_still[f]);
            }
            memcpy(s_last[f], p, 12);
            static ULONGLONG s_tlog[8];                          // v5.218.1 the Guard's first seconds, for the log
            ULONGLONG nw = GetTickCount64();
            if (!s_tlog[f] || nw - s_tlog[f] > 1000) {
                static unsigned s_n;
                if (s_n++ < 30) logf("dummy Guard: fighter %d at (%.0f, %.0f, %.0f) life %d state %d", f + 1, p[0], p[1], p[2],
                                     *(int *)(a + 0x4C), *(int *)(a + 0x12F04));
                s_tlog[f] = nw;
            }
        }
        for (int f = 0; f < nf; f++) {
            TbBody &b = g_tbb[f];
            if (!b.on) continue;
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20) || now - b.t0 > 6000 || (now - b.t0 > 400 && sc_fighter_free(a))) {
                b.on = false;
                if (g_tb_logs++ < 200) logf("thrown body: fighter %d is up again - its body is its own", f + 1);
                continue;
            }
            const TbLine L = g_tb_n > 0 ? g_tb[b.line] : TbLine{0, b.damage, 1.5f};
            int dmg = b.damage;
            const float *p = (const float *)(a + 0x12E40);
            for (int o = 0; o < nf; o++) {
                ULONG_PTR v = acts[o];
                if (o == f || (b.hit_mask & (1u << o)) || !v || !*(int *)(v + 0x20)) continue;
                const float *q = (const float *)(v + 0x12E40);
                float dx = q[0] - p[0], dz = q[2] - p[2], dy = q[1] - p[1];
                if (dx * dx + dz * dz > L.radius * L.radius * 100.0f || dy < -25.0f || dy > 25.0f) continue;
                b.hit_mask |= 1u << o;
                if (dmg > 0) ((PFN_HEALTH)(g_base + RVA_HEALTH_ADD))(v + 0x40, -dmg);
                bool down = spx_react(v);
                if (g_tb_logs++ < 200) logf("thrown body: fighter %d crashed into fighter %d (-%d health%s)", f + 1, o + 1, dmg, down ? ", knocked down" : "");
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_tb_logs++ < 5) logf("thrown body: a fighter could not be read - skipped this frame");
    }
}

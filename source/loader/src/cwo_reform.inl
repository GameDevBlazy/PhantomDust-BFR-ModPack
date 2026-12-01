// ---- v5.213 REFORMING BREAKABLES (owner 2026-11-29). Offline matches only. Independently authored.
// CwoReform.txt in the loader folder, one line per kind of object:  STAGE PREFIX DELAY_S DURATION_S
//   the objects named PREFIX* on that stage come back DELAY_S seconds after they break; their pieces glide back from where they
//   lie to where they broke off over DURATION_S seconds, then the object is whole again (model, collision, its own effects).
// Game facts (Ghidra pass 065 + capstone of the clean exe 9ba7411b, 2026-11-29; report 16_Reports/BREAK_DEBRIS_2026-11-10.md
// and 08_Stages_and_Environments/DEBRIS_REMOVAL_RULES_2026-10-21.md):
//   - the break FUN_1401e8960(comp, hit point, hit velocity) throws every root-parented frame of the broken model as its own
//     piece: FUN_1401e7f20 makes a pdStageObjRollBase (0x460 bytes), vtable +0x40 / +0x48 / +0x50 set it up at the frame and give
//     it the launch speed, and the call at exe+1e934f (FUN_1401cbbc0(.., .., piece, 0x904e2a)) hands it to the game - rbx there
//     is the breaking object's crumble part, and the object = rbx - 0x30 + *(int *)(*(rbx - 0x30) + 4) (FUN_1401e9420);
//   - a piece is 8 points (stride 0x28 from +0x108), each kept twice (+0 / +0xC, the current one picked by byte +0x40a), its own
//     motion at +0x120 + 0x28 k, the body's at +0xFC; +0x406 counts its life (removed after 300 ticks, +8 |= 0x80000), and on
//     removal the game marks its frame +0x58: +0x38 |= 1, +1 |= 2 (FUN_1401f9900);
//   - the object's state = +0x58 (its 3 collision copies +0xA8, filed unless +0x134); the game's state change FUN_1401fdbb0 takes
//     the current copy out (FUN_1401d50b0), steps the state, files the new copy (FUN_1401d4ff0); the crumble part's wanted state is
//     the byte at rbx - 0x18; its effects: list +0xE0 ended by FUN_1401efe50, block per state +0xC8 started by FUN_1401efd10.
// What this does: the call at exe+1e934f goes through the loader (refused unless it is the stock call); a piece of a listed object
// is remembered with its 8 points as it was launched (= where it broke off). While the object waits and while it reforms, its
// pieces' life count is held at 0 (they do not fade); then each point glides from where it lies back home; at the end the pieces
// are removed the game's way and the object is put back in its first state the way FUN_1401fdbb0 changes state (collision out /
// state / collision in), its effects restarted, the crumble part's wanted state put back. It can break again.
struct RfLine { char file[16], prefix[16]; float delay, dur; };
struct RfPiece { ULONG_PTR p, vt; float home[8][2][3], from[8][2][3]; };
struct RfObj { int inst, line, phase, np; ULONG_PTR obj, comp; unsigned state0; ULONGLONG t_break, t_start; RfPiece pc[24];
               bool hidden; float pos0[3]; signed char want0; void *out_copy; };
static RfLine g_rf[16];
static int g_rf_n = -1, g_rf_state;                              // g_rf_state 1 = the call goes through the loader, -1 refused
static RfObj g_rfo[48];
static int g_rfo_n = -1;
static char g_rf_stage[16];
static unsigned g_rf_logs;
static ULONG_PTR g_rf_stub;                                      // the stub; its +0x40 keeps rbx of the last call
static const ULONG_PTR RF_SITE = 0x1e934f, RF_TARGET = 0x1cbbc0;
typedef void(__fastcall *PFN_RF_ADD)(void *, void *, void *, void *, void *, void *, void *, void *);
static PFN_RF_ADD g_rf_orig;

static void rf_load() {
    g_rf_n = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoReform.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") == 0 && fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp) && g_rf_n < 16) {
            if (line[0] == '#') continue;
            RfLine r = {};
            if (sscanf_s(line, "%15s %15s %f %f", r.file, (unsigned)sizeof(r.file), r.prefix, (unsigned)sizeof(r.prefix), &r.delay, &r.dur) < 4) continue;
            if (r.delay < 1 || r.delay > 600 || r.dur < 0.5f || r.dur > 30) { logf("reforming objects: line '%s %s' refused (delay 1-600 s, duration 0.5-30 s)", r.file, r.prefix); continue; }
            g_rf[g_rf_n++] = r;
        }
        fclose(fp);
    }
    logf("reforming objects: %d line(s)%s", g_rf_n, g_rf_n ? "" : " - off");
}

static ULONG_PTR rf_obj_of(ULONG_PTR comp) { return comp - 0x30 + *(int *)(*(ULONG_PTR *)(comp - 0x30) + 4); }
static float *rf_pt(ULONG_PTR p, int i, int b) { return (float *)(p + 0x108 + 0x28 * (ULONG_PTR)i + 0xC * (ULONG_PTR)b); }

static void rf_seen(ULONG_PTR comp, ULONG_PTR piece) {           // game thread, inside the break: one piece was launched
    if (g_rfo_n <= 0 || !piece || !comp) return;
    __try {
        ULONG_PTR obj = rf_obj_of(comp);
        for (int k = 0; k < g_rfo_n; k++) {
            RfObj &o = g_rfo[k];
            if (o.obj != obj) continue;
            if (o.phase == 0) { o.phase = 1; o.t_break = GetTickCount64(); o.np = 0; }
            if (o.want0 == -2) o.want0 = *(signed char *)(comp - 0x18);
            o.comp = comp;
            if (o.phase != 1 || o.np >= 24) return;
            RfPiece &pc = o.pc[o.np++];
            pc.p = piece; pc.vt = *(ULONG_PTR *)piece;
            for (int i = 0; i < 8; i++) for (int b = 0; b < 2; b++) memcpy(pc.home[i][b], rf_pt(piece, i, b), 12);
            return;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void __fastcall rf_add_w(void *a, void *b, void *c, void *d, void *e, void *f, void *g, void *h) {
    if (g_rfo_n > 0) rf_seen(*(ULONG_PTR *)(g_rf_stub + 0x40), (ULONG_PTR)c);
    g_rf_orig(a, b, c, d, e, f, g, h);
}

static void rf_brk_install();
static void rf_install() {
    const unsigned char *s = (const unsigned char *)(g_base + RF_SITE);
    if (s[0] != 0xE8 || g_base + RF_SITE + 5 + *(const int *)(s + 1) != g_base + RF_TARGET) {
        g_rf_state = -1; logf("reforming objects: the call at exe+%llx is not the stock call - off", (unsigned long long)RF_SITE); return;
    }
    ULONG_PTR stub = sixf2_near_alloc(0x80, PAGE_EXECUTE_READWRITE);
    if (!stub) { g_rf_state = -1; logf("reforming objects: no memory within reach for the stub - off"); return; }
    unsigned char *st = (unsigned char *)stub;
    int slot = 0x40 - 7;                                          // mov [rip + slot], rbx ; mov rax, imm64 ; jmp rax
    st[0] = 0x48; st[1] = 0x89; st[2] = 0x1D; memcpy(st + 3, &slot, 4);
    void *fn = (void *)rf_add_w;
    st[7] = 0x48; st[8] = 0xB8; memcpy(st + 9, &fn, 8); st[17] = 0xFF; st[18] = 0xE0;
    g_rf_orig = (PFN_RF_ADD)(g_base + RF_TARGET);
    g_rf_stub = stub;
    long long d = (long long)stub - (long long)(g_base + RF_SITE + 5);
    if (d < INT_MIN || d > INT_MAX) { g_rf_state = -1; logf("reforming objects: stub out of reach - off"); return; }
    int rel = (int)d;
    DWORD old;
    if (!VirtualProtect((void *)(g_base + RF_SITE + 1), 4, PAGE_EXECUTE_READWRITE, &old)) { g_rf_state = -1; return; }
    memcpy((void *)(g_base + RF_SITE + 1), &rel, 4);
    VirtualProtect((void *)(g_base + RF_SITE + 1), 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    g_rf_state = 1;
    logf("reforming objects: the break's piece hand-over (exe+%llx) goes through the loader", (unsigned long long)RF_SITE);
    rf_brk_install();
}

// v5.216.3 (owner 2026-11-29). Game facts (Ghidra pass 065 + capstone, and a read of the owner's own match -
// tables / signs / lockers / benches / desks broken = NULL in the instance list exe+0x5322c8, poles kept at state 0 after reforming):
// the crumble class (vtable 0x1404830a8, every class (2,3) object) breaks in FUN_1401e83c0 (slot 27, thunk 0x1401e5f58) or
// FUN_1401e85b0 (slot 26, thunk 0x1401e5f68, a hit with a place); at the end, when the crumble part's next state (byte comp - 0x18)
// is -1 - the object has no broken model, only pieces - it sets object +8 |= 0x80000 and the game deletes the object. A pole has a
// stump state, so it stayed. What this does: both slots go through the loader; after the game's break, a listed object that was
// marked for deletion is kept: the mark is taken off, the object is moved 300 m down out of sight and its collision taken out;
// when it reforms it is put back at its place with its collision and can break again.
static const ULONG_PTR RF_VT = 0x4830a8;
static const int RF_SLOT_HIT = 26, RF_SLOT_BREAK = 27;
static const ULONG_PTR RF_THUNK_HIT = 0x1e5f68, RF_THUNK_BREAK = 0x1e5f58;
typedef void(__fastcall *PFN_RF_BRK)(void *, void *, void *, void *);
static PFN_RF_BRK g_rf_brk_orig[2];
static int g_rf_brk_state;
static void rf_after_break(void *p) {
    if (g_rfo_n <= 0 || !p) return;
    __try {
        ULONG_PTR comp = (ULONG_PTR)p - *(int *)((char *)p - 4) - 0x10;
        ULONG_PTR obj = rf_obj_of(comp);
        for (int k = 0; k < g_rfo_n; k++) {
            RfObj &o = g_rfo[k];
            if (o.obj != obj) continue;
            if (!(*(unsigned *)(obj + 8) & 0x80000)) return;      // it has a broken state of its own (poles): nothing to keep
            *(unsigned *)(obj + 8) &= ~0x80000u;
            if (o.phase == 0) { o.phase = 1; o.t_break = GetTickCount64(); }
            o.comp = comp;
            o.hidden = true;
            memcpy(o.pos0, (const void *)(obj + OBJ_POS), 12);
            float far_[3] = {o.pos0[0], o.pos0[1] - 3000.0f, o.pos0[2]};
            (*(PFN_SETPOS *)(*(char **)obj + VT_SET_POSITION))((void *)obj, far_);
            FColApi api;
            f_col_api(api);
            unsigned cur = *(unsigned *)(obj + OBJ_COL_STATE);
            void *c = cur < 3 ? *(void **)(obj + OBJ_COL_COPY + 8 * (ULONG_PTR)cur) : NULL;
            o.out_copy = NULL;
            if (c && *(int *)(obj + OBJ_COL_UNFILED) == 0) { api.unfile(c); o.out_copy = c; }
            if (g_rf_logs++ < 200) logf("reforming objects: '%s' instance %d broke with no broken model - kept out of sight until it reforms", g_rf[o.line].prefix, o.inst);
            return;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static bool rf_solid(void *p) {                                   // v5.230.6 a solid mover's object (cwo_movers.inl): no break
    if (!p || g_mv_nsolid <= 0) return false;
    __try {
        ULONG_PTR comp = (ULONG_PTR)p - *(int *)((char *)p - 4) - 0x10;
        if (mv_is_solid(rf_obj_of(comp))) {
            static unsigned s_logs;
            if (s_logs++ < 20) logf("moving objects: a solid object (%p) was hit - kept whole (no break)", (void *)rf_obj_of(comp));
            return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}
static void __fastcall rf_brk_hit_w(void *p, void *b, void *c, void *d) { if (rf_solid(p)) return; g_rf_brk_orig[0](p, b, c, d); rf_after_break(p); }
static void __fastcall rf_brk_w(void *p, void *b, void *c, void *d) { if (rf_solid(p)) return; g_rf_brk_orig[1](p, b, c, d); rf_after_break(p); }
static void rf_brk_install() {
    ULONG_PTR *vt = (ULONG_PTR *)(g_base + RF_VT);
    if (vt[RF_SLOT_HIT] != g_base + RF_THUNK_HIT || vt[RF_SLOT_BREAK] != g_base + RF_THUNK_BREAK) {
        g_rf_brk_state = -1; logf("reforming objects: the crumble class's break slots are not the stock ones - broken tables stay gone"); return;
    }
    g_rf_brk_orig[0] = (PFN_RF_BRK)vt[RF_SLOT_HIT];
    g_rf_brk_orig[1] = (PFN_RF_BRK)vt[RF_SLOT_BREAK];
    DWORD old;
    if (!VirtualProtect(vt + RF_SLOT_HIT, 16, PAGE_READWRITE, &old)) { g_rf_brk_state = -1; return; }
    vt[RF_SLOT_HIT] = (ULONG_PTR)rf_brk_hit_w;
    vt[RF_SLOT_BREAK] = (ULONG_PTR)rf_brk_w;
    VirtualProtect(vt + RF_SLOT_HIT, 16, old, &old);
    g_rf_brk_state = 1;
    logf("reforming objects: the crumble class's two break steps go through the loader (objects without a broken model are kept)");
}

static bool rf_piece_ok(const RfPiece &pc) {
    return *(ULONG_PTR *)pc.p == pc.vt && !(*(unsigned *)(pc.p + 8) & 0x80000);
}

static void rf_restore(RfObj &o, char *obj) {                     // the object whole again: the way FUN_1401fdbb0 changes state
    for (int j = 0; j < o.np; j++) {
        RfPiece &pc = o.pc[j];
        if (!rf_piece_ok(pc)) continue;
        *(unsigned *)(pc.p + 8) |= 0x80000;                       // removed, as the game removes a piece at the end of its life
        ULONG_PTR fr = *(ULONG_PTR *)(pc.p + 0x58);
        if (fr) { *(unsigned *)(fr + 0x38) |= 1; *(unsigned char *)(fr + 1) |= 2; }
    }
    FColApi api;
    f_col_api(api);
    unsigned cur = *(unsigned *)(obj + OBJ_COL_STATE);
    bool filed = *(int *)(obj + OBJ_COL_UNFILED) == 0;
    if (cur != o.state0 && cur < 3 && o.state0 < 3) {
        void *c_old = *(void **)(obj + OBJ_COL_COPY + 8 * (ULONG_PTR)cur), *c_new = *(void **)(obj + OBJ_COL_COPY + 8 * (ULONG_PTR)o.state0);
        // v5.218.2 (owner: the game froze in room 7 a second after a table came back - log 15:32:59 "state 1 -> 0"): a kept table's
        // collision copy was already taken out when it was hidden, and its first state's copy was then filed twice (here and below) -
        // a copy filed twice loops the game's collision list. Each copy is now taken out / filed once.
        if (filed && c_old && !(o.hidden && c_old == o.out_copy)) api.unfile(c_old);
        *(unsigned *)(obj + OBJ_COL_STATE) = o.state0;
        if (filed && c_new) api.file(c_new);
        void **list = (void **)(obj + OBJ_FX_LIST);
        if (*list) api.fx_end(*list);
        void *block = *(void **)(obj + OBJ_FX_BLOCK + 8 * (ULONG_PTR)o.state0);
        if (block) api.fx_start(obj, block, NULL, NULL, 1, 0, (void **)(obj + OBJ_FX_LIST));
    }
    if (o.hidden) {                                              // v5.216.3 back from out of sight, with its collision
        (*(PFN_SETPOS *)(*(char **)obj + VT_SET_POSITION))((void *)obj, o.pos0);
        if (cur == o.state0 && o.out_copy && filed) api.file(o.out_copy);   // same state: the copy hidden with it goes back in (once)
        o.hidden = false; o.out_copy = NULL;
    }
    if (o.comp && o.want0 != -2) *(signed char *)(o.comp - 0x18) = o.want0;   // its own next state again (-1 for an object without one)
    *(unsigned char *)(obj + 0x4F) = 0;                          // FUN_1401e83c0 / 85b0 break only while this byte is 0
    if (g_rf_logs++ < 200) logf("reforming objects: '%s' instance %d is whole again (%d piece(s) home, state %u -> %u)", g_rf[o.line].prefix, o.inst, o.np, cur, o.state0);
    o.phase = 0; o.np = 0;
}

static void rf_step() {                                           // game thread, every drawn frame
    if (g_rf_n < 0) rf_load();
    if (g_rf_n == 0 || g_rf_state != 1) return;
    char buf[16];
    const char *stage = (g_in_match && !ed_online()) ? zn_stage_name(buf, sizeof(buf)) : NULL;
    if (!stage || _stricmp(stage, g_rf_stage)) {                  // a new match / stage: find the listed objects again
        g_rfo_n = -1;
        strncpy_s(g_rf_stage, stage ? stage : "", _TRUNCATE);
        if (!stage) return;
    }
    ULONGLONG now = GetTickCount64();
    __try {
        void **inst = *(void ***)(g_base + RVA_INSTANCES);
        int n = *(unsigned short *)(g_base + RVA_INSTANCE_COUNT);
        if (!inst || n <= 0) return;
        if (g_rfo_n < 0) {
            int c = 0;
            for (int l = 0; l < g_rf_n && c < 48; l++) {
                if (_stricmp(g_rf[l].file, stage)) continue;
                int idx[48];
                int k = mv_find(inst, n, g_rf[l].prefix, idx, 48 - c);
                for (int j = 0; j < k; j++) {
                    RfObj &o = g_rfo[c++];
                    memset(&o, 0, sizeof(o));
                    o.inst = idx[j]; o.line = l; o.obj = (ULONG_PTR)inst[idx[j]];
                    o.state0 = *(unsigned *)(o.obj + OBJ_COL_STATE);
                    o.want0 = -2;                                 // read from the crumble part at its first break
                }
            }
            g_rfo_n = c;
            if (c) logf("reforming objects: %d object(s) on %s come back after they break", c, stage);
        }
        for (int k = 0; k < g_rfo_n; k++) {
            RfObj &o = g_rfo[k];
            if (o.inst >= n || (ULONG_PTR)inst[o.inst] != o.obj) continue;
            char *obj = (char *)o.obj;
            const RfLine &L = g_rf[o.line];
            if (o.phase == 0) {
                if (*(unsigned *)(obj + OBJ_COL_STATE) != o.state0) { o.phase = 1; o.t_break = now; }   // broke without pieces
                continue;
            }
            for (int j = 0; j < o.np; j++) if (rf_piece_ok(o.pc[j])) *(unsigned short *)(o.pc[j].p + 0x406) = 0;   // no fading
            if (o.phase == 1) {
                if (now - o.t_break < (ULONGLONG)(L.delay * 1000.0f)) continue;
                for (int j = 0; j < o.np; j++) {
                    RfPiece &pc = o.pc[j];
                    if (!rf_piece_ok(pc)) continue;
                    for (int i = 0; i < 8; i++) for (int b = 0; b < 2; b++) memcpy(pc.from[i][b], rf_pt(pc.p, i, b), 12);
                }
                o.phase = 2; o.t_start = now;
                if (g_rf_logs++ < 200) logf("reforming objects: '%s' instance %d reforms (%d piece(s))", L.prefix, o.inst, o.np);
            }
            if (o.phase == 2) {
                float t = (float)(now - o.t_start) / (L.dur * 1000.0f);
                if (t >= 1.0f) { rf_restore(o, obj); continue; }
                float e = t * t * (3.0f - 2.0f * t);              // eases in and out
                for (int j = 0; j < o.np; j++) {
                    RfPiece &pc = o.pc[j];
                    if (!rf_piece_ok(pc)) continue;
                    for (int i = 0; i < 8; i++) {
                        for (int b = 0; b < 2; b++) {
                            float *q = rf_pt(pc.p, i, b);
                            for (int c = 0; c < 3; c++) q[c] = pc.from[i][b][c] + (pc.home[i][b][c] - pc.from[i][b][c]) * e;
                        }
                        memset((void *)(pc.p + 0x120 + 0x28 * (ULONG_PTR)i), 0, 12);   // no motion of its own while it glides
                    }
                    memset((void *)(pc.p + 0xFC), 0, 12);
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_rf_logs++ < 5) logf("reforming objects: an object or piece could not be read - off for this match");
        g_rfo_n = 0;
    }
}

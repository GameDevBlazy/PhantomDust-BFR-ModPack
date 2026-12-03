// ---- v5.209 MOVING STAGE OBJECTS (owner 2026-11-25). Offline matches only. Independently authored. CwoMovers.txt in the loader folder, one line per mover:
//     STAGE PREFIX SPEED MODE DAMAGE SPACING RADIUS  X1 Y1 Z1  X2 Y2 Z2 ...   (2 to 16 path points, PD units)  [options]
// SPEED metres / second; MODE loop (back to point 1), pingpong, or door (v5.213); DAMAGE health taken from a fighter it runs
// into (0 = none); SPACING metres between the objects named PREFIX* (the cars of a train, in stage-file order, car 1 in front);
// RADIUS metres = how close a fighter must be to a car's centre line to be hit.
// Game facts (all recorded): placed instances at RVA_INSTANCES, names / rows as the Stage Creator reads them; the object's own
// SetPosition / SetRotation (vtable +0x158 / +0x168, cwo_floatobj.inl); collision follows the object the Stage Creator way
// (cwo_forge.inl f_col_sync: out of the quadtree FUN_1401d50b0, copy remade FUN_1401d4e10 from the new matrix, filed again
// FUN_1401d4ff0); health change FUN_14024d7a0(status block, delta) (on-hit effect 43 / the fall's -3); fighter position
// actor +0x12E40 and previous position +0x12E4C (written together, as the drop tests and the fall FUN_140251d80 do).
// A fighter that is hit loses DAMAGE health once per 1.5 s and is pushed to the side of the track, clear of the car.
//
// v5.213 (owner 2026-11-29; doors "slide open or close based off a press of a button or
// colliding with an object that will make the door move, sort of like a trap"). Options after the points, key=value:
//   carry=1           a fighter standing on top rides along (same speed, turns with it); carry=0 (default) it slides under
//   top=U             the standing surface, U units above the object's position (default 15 = a Highway car's roof)
//   box=x0,z0,x1,z1   the top's footprint in the object's own units (default: +-RADIUS across, +-SPACING/2 along)
//   yaw=D             keep the object turned D degrees (platforms, doors, lifts) instead of facing the way it travels
//   trigger=zone|target|mover   (door mode) what opens it: a fighter inside the trigger box (a pressure plate / trip line);
//                     an object named tname=PREFIX* breaking or being moved 1 m (hit the switch, throw it); or a car of another
//                     mover line named tname=PREFIX* inside the trigger box (a car runs into the trap)
//   tbox=x0,z0,x1,z1,y0,y1      the trigger box in PD world units
//   hold=S            (door) seconds it stays at its last point before going back (0 = stays)
//   push=1            (default for doors) a fighter in its way is pushed clear without damage
//   knock=1           (v5.229.2) a fighter it hits is also knocked down - Rail Gun's reaction 46 (v5.229.3; knock=N = profile N)
// The old fault the owner saw (a fighter on a car's roof "continuously moves pretty fast"): the hit test counted a fighter on
// top as hit and pushed him off every 1.5 s. A fighter at the top's height is never hit now; with carry=1 he rides.
// Before v5.213 only the first line for a stage moved; now every line for the stage moves (up to 16).
struct MvLine { char file[16]; char prefix[16]; float speed, damage, spacing, radius; int mode, np; float p[64][3];
                int carry, has_yaw, push, trig, has_box, count; float top, yaw, box[4], tbox[6], hold; char tname[16]; int knock; float chord;
                float offset, floor_y, inbox[4]; int has_inbox, fidx; char follow[16]; int solid;
                float wait, run, ease, nose, trail, sink, grow, at, stopopen, crush; };
// v5.230.16 (owner 2026-12-01 on the gold memory trail: "it should look smooth, not static like ... it should fade out and not look like
// it's just a static trail"): a TRAIL line (follow= a train, offset= its rear end):
//   trail=L          its N objects are dropped one after another at the train's tail and STAY where they were dropped (they do not
//                    ride with the train); each is picked up again at the tail after the train has gone L units further, so the
//                    trail is L units long and every piece of it ages from the train back
//   sink=U           a piece sinks U units into the track by the end of its life (age^1.3), so the trail fades out towards its end
//   grow=F           a new piece rises out of the track over the first F of its life (0..1; default 0 = at full height at once)
// When the train stands, the whole trail sinks away within 1.5 s; when it sets off again the trail grows anew from the tail.
// v5.230.10 (owner 2026-12-01; "start off slow"; "when I stand in front of it, the character does not get ran over. It
// just scoots the character ... as long as the train is moving, it should knock the character down"):
//   wait=S run=S     a timetable: it stands S seconds from the start of the match, then runs, stands again, ... (a cycle of wait + run)
//   ease=S           seconds it takes to get up to speed and to slow down again (inside each run)
//   nose=U           the front car is also hit-tested U units ahead of its middle - its nose's own collision held a fighter just
//                    outside the old hit zone (half of SPACING), so he was shoved along instead of hit (log 2026-12-01 05:5x: every
//                    hit was a side hit, |x| ~21.7)
// A line that is standing (or creeping under 0.5 m/s) hits nobody: its collision still blocks, as a wall does.
enum { MV_LOOP = 0, MV_PINGPONG = 1, MV_DOOR = 2, MV_MIMIC = 3 };
enum { MV_T_NONE = 0, MV_T_ZONE, MV_T_TARGET, MV_T_MOVER, MV_T_CLOCK };
struct MvRun { int cnt; int inst[32]; float len, seg[64]; ULONGLONG t0; ULONGLONG hit[8]; float prev[32][4]; bool have_prev;
               int door; float s; ULONGLONG open_until, last_ms; int tcnt; int tinst[8]; float tpos[8][3]; unsigned tstate[8];
               float cars[32][4]; int nc; float mim[32][3]; float fprev[3]; int mim_f;
               float rest; int tk[32]; unsigned char thide[32]; int tk_on; };   // v5.230.16 trail state
typedef void(__fastcall *PFN_HEALTH)(ULONG_PTR block, int delta);
static const ULONG_PTR RVA_HEALTH_ADD = 0x24d7a0;
static const int MV_MAX = 96;                                  // v5.230.2 (was 16: the labs and traffic filled it)
static MvLine g_mv[MV_MAX];
static MvRun g_mvr[MV_MAX];
static int g_mv_n = -1, g_mv_on = 0;
static char g_mv_stage[16];
static unsigned g_mv_logs, g_mv_frame;

static void mv_opts(MvLine &m, const char *q) {
    m.top = 15.0f; m.push = m.mode == MV_DOOR;
    char tok[96];
    int adv = 0;
    while (sscanf_s(q, " %95s%n", tok, (unsigned)sizeof(tok), &adv) == 1) {
        q += adv;
        float a, b, c, d, e, f;
        if (sscanf_s(tok, "carry=%f", &a) == 1) m.carry = a != 0;
        else if (sscanf_s(tok, "top=%f", &a) == 1) m.top = a;
        else if (sscanf_s(tok, "yaw=%f", &a) == 1) { m.has_yaw = 1; m.yaw = a * 0.0174533f; }
        else if (sscanf_s(tok, "hold=%f", &a) == 1) m.hold = a;
        else if (sscanf_s(tok, "count=%f", &a) == 1) m.count = (int)a;   // v5.214.6 only the first N objects of the prefix move
        else if (sscanf_s(tok, "push=%f", &a) == 1) m.push = a != 0;
        else if (sscanf_s(tok, "box=%f,%f,%f,%f", &a, &b, &c, &d) == 4) { m.has_box = 1; m.box[0] = a; m.box[1] = b; m.box[2] = c; m.box[3] = d; }
        else if (sscanf_s(tok, "knock=%d", &m.knock) == 1) {}
        else if (sscanf_s(tok, "chord=%f", &m.chord) == 1) {}
        // v5.230.4 (owner 2026-11-30):
        else if (sscanf_s(tok, "offset=%f", &m.offset) == 1) {}         // this line sits N units behind on the path
        else if (sscanf_s(tok, "follow=%15s", m.follow, (unsigned)sizeof(m.follow)) == 1) {}   // run on that line's clock (doors on their coach)
        else if (sscanf_s(tok, "floor=%f", &m.floor_y) == 1) {}
        else if (sscanf_s(tok, "wait=%f", &m.wait) == 1) {}
        else if (sscanf_s(tok, "run=%f", &m.run) == 1) {}
        else if (sscanf_s(tok, "ease=%f", &m.ease) == 1) {}
        else if (sscanf_s(tok, "nose=%f", &m.nose) == 1) {}
        else if (sscanf_s(tok, "trail=%f", &m.trail) == 1) {}
        else if (sscanf_s(tok, "sink=%f", &m.sink) == 1) {}
        else if (sscanf_s(tok, "grow=%f", &m.grow) == 1) {}
        else if (sscanf_s(tok, "solid=%d", &m.solid) == 1) {}           // v5.230.6 its objects never break (the coaches; their doors do)         // the inside floor's height: a fighter on it rides and is never hit
        else if (sscanf_s(tok, "inbox=%f,%f,%f,%f", &a, &b, &c, &d) == 4) { m.has_inbox = 1; m.inbox[0] = a; m.inbox[1] = b; m.inbox[2] = c; m.inbox[3] = d; }          // v5.230.1 heading from a point chord/2 behind to chord/2 ahead (a car on two bogies)          // v5.229.2 a hit fighter is knocked down too
        else if (sscanf_s(tok, "tbox=%f,%f,%f,%f,%f,%f", &a, &b, &c, &d, &e, &f) == 6) { m.tbox[0] = a; m.tbox[1] = b; m.tbox[2] = c; m.tbox[3] = d; m.tbox[4] = e; m.tbox[5] = f; }
        else if (!strncmp(tok, "tname=", 6)) strncpy_s(m.tname, tok + 6, _TRUNCATE);
        else if (!strcmp(tok, "trigger=zone")) m.trig = MV_T_ZONE;
        else if (!strcmp(tok, "trigger=target")) m.trig = MV_T_TARGET;
        else if (!strcmp(tok, "trigger=mover")) m.trig = MV_T_MOVER;
        // v5.233.0 (owner 2026-12-02): trigger=clock at=S - a door line that sets off once the match clock shows S seconds or less (the running clock
        // *0x1404bc8c0, 30 ticks a second, counted down by FUN_14012b7a0 - recorded, cwo_edgar.inl ed_ban_step)
        else if (!strcmp(tok, "trigger=clock")) m.trig = MV_T_CLOCK;
        else if (sscanf_s(tok, "at=%f", &m.at) == 1) {}
        // v5.233.4 (owner 2026-12-02 / "it should open on both sides"): stopopen=S on a door line that follows a train - at each stop one coach (picked
        // at random per stop, the same coach for every door line of that train, so both sides open) slides its door S units along the
        // car, and slides it shut starting 2 s before the train sets off
        else if (sscanf_s(tok, "stopopen=%f", &m.stopopen) == 1) {}
        else if (sscanf_s(tok, "crush=%f", &m.crush) == 1) {}       // v5.233.8 squeezed between it and its first point (the wall): D damage
        else if (tok[0] == '#') break;
    }
}

static void mv_load() {
    g_mv_n = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoMovers.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") == 0 && fp) {
        char line[4096];                                         // v5.230.1 up to 64 path points
        while (fgets(line, sizeof(line), fp) && g_mv_n < MV_MAX) {
            if (line[0] == '#') continue;
            MvLine m = {};
            char mode[16] = "";
            int used = 0;
            if (sscanf_s(line, "%15s %15s %f %15s %f %f %f%n", m.file, (unsigned)sizeof(m.file), m.prefix, (unsigned)sizeof(m.prefix),
                         &m.speed, mode, (unsigned)sizeof(mode), &m.damage, &m.spacing, &m.radius, &used) < 7) continue;
            m.mode = !_stricmp(mode, "pingpong") ? MV_PINGPONG : !_stricmp(mode, "door") ? MV_DOOR : !_stricmp(mode, "mimic") ? MV_MIMIC : MV_LOOP;
            const char *q = line + used;
            int adv = 0;
            while (m.np < 64 && sscanf_s(q, "%f %f %f%n", &m.p[m.np][0], &m.p[m.np][1], &m.p[m.np][2], &adv) == 3) { m.np++; q += adv; }
            mv_opts(m, q);
            bool ok = m.np >= 2 && m.speed > 0 && m.speed <= 60 && m.damage >= 0 && m.damage <= 20 && m.spacing >= 0 && m.radius >= 0 && m.radius <= 20;
            if (ok && (m.mode == MV_DOOR || m.mode == MV_MIMIC) && m.trig == MV_T_NONE) ok = false;
            if (ok && (m.trig == MV_T_TARGET || m.trig == MV_T_MOVER) && !m.tname[0]) ok = false;
            if (!ok) {
                logf("moving objects: line '%s %s' refused (2-16 points, speed 0-60 m/s, damage 0-20, radius 0-20 m; a door needs trigger=, target / mover need tname=)", m.file, m.prefix);
                continue;
            }
            g_mv[g_mv_n++] = m;
        }
        fclose(fp);
    }
    logf("moving objects: %d mover(s)%s", g_mv_n, g_mv_n ? "" : " - off");
}

// v5.230.10 how far along the path a line is T seconds after it started, and its speed then (units / s): no timetable = the old
// steady speed; with run= : stands `wait` s, then a run of `run` s (speeding up over `ease` s, steady, slowing over `ease` s), repeated
static float mv_dist(const MvLine &m, float t, float *vel) {
    float v = m.speed * 10.0f;
    if (m.run <= 0.0f) { if (vel) *vel = v; return t * v; }
    if (t < 0) t = 0;
    float w = m.wait > 0 ? m.wait : 0.0f, e = fminf(m.ease > 0 ? m.ease : 0.0f, m.run * 0.5f), cyc = w + m.run;
    float D = v * (m.run - e);                                   // one run's distance
    float n = floorf(t / cyc), u = t - n * cyc - w;              // seconds into this cycle's run (< 0: standing)
    float s = n * D, sp = 0.0f;
    if (u <= 0.0f) {}
    else if (e > 0 && u < e) { s += v * u * u / (2.0f * e); sp = v * u / e; }
    else if (u <= m.run - e) { s += v * (u - e * 0.5f); sp = v; }
    else { float q = m.run - u; s += D - (e > 0 ? v * q * q / (2.0f * e) : 0.0f); sp = e > 0 ? v * q / e : 0.0f; }
    if (vel) *vel = sp;
    return s;
}

static void mv_path_len(const MvLine &m, MvRun &r) {
    r.len = 0;
    int segs = m.np - 1 + (m.mode == MV_LOOP ? 1 : 0);               // loop: the last point back to the first
    for (int i = 0; i < segs; i++) {
        const float *a = m.p[i], *b = m.p[(i + 1) % m.np];
        float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
        r.seg[i] = sqrtf(dx * dx + dy * dy + dz * dz);
        r.len += r.seg[i];
    }
}

static void mv_at(const MvLine &m, const MvRun &r, float s, float *pos, float *yaw) {   // a point s units along the path, and the heading there
    int segs = m.np - 1 + (m.mode == MV_LOOP ? 1 : 0);
    if (r.len <= 0) { memcpy(pos, m.p[0], 12); *yaw = m.has_yaw ? m.yaw : 0; return; }
    bool back = false;
    if (m.mode == MV_PINGPONG) {
        float c = fmodf(s, 2 * r.len); if (c < 0) c += 2 * r.len;
        if (c > r.len) { c = 2 * r.len - c; back = true; }
        s = c;
    } else if (m.mode == MV_DOOR) { if (s < 0) s = 0; if (s > r.len) s = r.len; }
    else { s = fmodf(s, r.len); if (s < 0) s += r.len; }
    for (int i = 0; i < segs; i++) {
        if (s <= r.seg[i] || i == segs - 1) {
            const float *a = m.p[i], *b = m.p[(i + 1) % m.np];
            float t = r.seg[i] > 0 ? s / r.seg[i] : 0; if (t > 1) t = 1;
            for (int c = 0; c < 3; c++) pos[c] = a[c] + (b[c] - a[c]) * t;
            float dx = b[0] - a[0], dz = b[2] - a[2];
            if (back) { dx = -dx; dz = -dz; }
            *yaw = m.has_yaw ? m.yaw : (dx == 0 && dz == 0) ? 0 : atan2f(dx, dz);   // the object's own +z faces the way it travels
            return;
        }
        s -= r.seg[i];
    }
}

static void mv_col_sync(char *o) {                               // the Stage Creator's collision follow, for one instance
    FColApi api;
    f_col_api(api);
    __declspec(align(16)) static float mm[16];
    float r[3], L[9];
    const int *ri = (const int *)(o + OBJ_ROT);
    for (int k = 0; k < 3; k++) r[k] = (float)ri[k] / ANGLE_UNITS;
    f_rotmat(r, L);
    const float *pos = (const float *)(o + OBJ_POS);
    for (int i = 0; i < 3; i++) { mm[4 * i] = L[3 * i]; mm[4 * i + 1] = L[3 * i + 1]; mm[4 * i + 2] = L[3 * i + 2]; mm[4 * i + 3] = 0.0f; }
    mm[12] = pos[0]; mm[13] = pos[1]; mm[14] = pos[2]; mm[15] = 1.0f;
    unsigned state = *(unsigned *)(o + OBJ_COL_STATE);
    bool filed = *(int *)(o + OBJ_COL_UNFILED) == 0;
    for (int k = 0; k < 3; k++) {
        void *copy = *(void **)(o + OBJ_COL_COPY + 8 * k), *src = *(void **)(o + OBJ_COL_SRC + 8 * k);
        if (!copy || !src) continue;
        if (filed && k == (int)state) api.unfile(copy);
        float *keep = *api.matrix_top;
        *api.matrix_top = mm;
        api.remake(copy, src);
        *api.matrix_top = keep;
        if (filed && k == (int)state) api.file(copy);
    }
}

static int mv_find(void **inst, int n, const char *prefix, int *out, int max) {   // the instances named PREFIX*, in stage-file order
    int st = *(int *)(g_base + RVA_STAGE);
    if (!names_current(st)) load_names(st);
    size_t pl = strlen(prefix);
    int c = 0;
    for (int i = 0; i < n && c < max; i++) {
        if (!inst[i]) continue;
        int obj = f_row_obj(i);
        if (obj < 0 || obj >= g_name_count || _strnicmp(g_names[obj], prefix, pl)) continue;
        out[c++] = i;
    }
    return c;
}

static bool mv_in_tbox(const MvLine &m, const float *p) {
    float x0 = fminf(m.tbox[0], m.tbox[2]), x1 = fmaxf(m.tbox[0], m.tbox[2]);
    float z0 = fminf(m.tbox[1], m.tbox[3]), z1 = fmaxf(m.tbox[1], m.tbox[3]);
    return p[0] >= x0 && p[0] <= x1 && p[2] >= z0 && p[2] <= z1 && p[1] >= m.tbox[4] && p[1] <= m.tbox[5];
}

static bool mv_triggered(int li, void **inst, int n) {           // door lines: is the trigger pressed this frame?
    const MvLine &m = g_mv[li];
    MvRun &r = g_mvr[li];
    if (m.trig == MV_T_ZONE) {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        for (int f = 0; f < nf; f++) {
            ULONG_PTR a = acts[f];
            if (a && *(int *)(a + 0x20) && mv_in_tbox(m, (const float *)(a + 0x12E40))) return true;
        }
        return false;
    }
    if (m.trig == MV_T_TARGET) {                                 // the switch object broke (its collision state moved on) or was moved 1 m
        bool hit = false;
        for (int j = 0; j < r.tcnt; j++) {
            int i = r.tinst[j];
            if (i >= n || !inst[i]) continue;
            const char *o = (const char *)inst[i];
            const float *p = (const float *)(o + OBJ_POS);
            float dx = p[0] - r.tpos[j][0], dy = p[1] - r.tpos[j][1], dz = p[2] - r.tpos[j][2];
            unsigned stt = *(const unsigned *)(o + OBJ_COL_STATE);
            if (stt != r.tstate[j] || dx * dx + dy * dy + dz * dz > 100.0f) {
                r.tstate[j] = stt; memcpy(r.tpos[j], p, 12);     // re-armed from here (it fires again on the next change)
                hit = true;
            }
        }
        return hit;
    }
    if (m.trig == MV_T_CLOCK) {                                  // v5.233.0 the match clock at or below at= seconds
        // v5.233.2 (Feature Lab test 2026-12-02: it fired 0.4 s into a Map Test match - that clock ran 60 ticks a second, not 30, and
        // the match-start value armed it): the clock's own rate is measured (its drop over at least 2 s of real time) and the line is
        // armed only once the clock has been counting down for 2 s; seconds left = clock / that rate
        static ULONGLONG s_seen[MV_MAX], s_t0[MV_MAX]; static int s_c0[MV_MAX]; static float s_rate[MV_MAX];
        ULONGLONG t = GetTickCount64();
        int clock = 0; __try { clock = *(int *)(g_base + 0x4bc8c0); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        if (t - s_seen[li] > 5000 || clock > s_c0[li] || !s_t0[li]) { s_t0[li] = t; s_c0[li] = clock; s_rate[li] = 0; }   // a new match
        s_seen[li] = t;
        if (!s_rate[li] && t - s_t0[li] >= 2000 && s_c0[li] - clock > 0)
            s_rate[li] = (s_c0[li] - clock) * 1000.0f / (float)(t - s_t0[li]);
        if (s_rate[li] <= 0) return false;
        float left = clock / s_rate[li];
        bool fire = clock > 0 && left <= m.at;
        static bool s_logged[MV_MAX];
        if (fire && !s_logged[li]) { s_logged[li] = true; logf("moving objects: '%s*' clock trigger - clock %d at %.1f ticks/s = %.1f s left (at=%.0f)", m.prefix, clock, s_rate[li], left, m.at); }
        if (!fire) s_logged[li] = false;
        return fire;
    }
    if (m.trig == MV_T_MOVER) {                                  // a car of another line inside the trigger box
        for (int k = 0; k < g_mv_n; k++) {
            if (k == li || _stricmp(g_mv[k].file, m.file) || _strnicmp(g_mv[k].prefix, m.tname, strlen(m.tname))) continue;
            for (int c = 0; c < g_mvr[k].nc; c++) if (mv_in_tbox(m, g_mvr[k].cars[c])) return true;
        }
    }
    return false;
}

// v5.213 (in game 2026-11-29, my test sessions): a move written from here (CwoOverlayFrame runs on the render path, right before the
// game's debug-text flush) is lost: the fighter update FUN_14024ec80 reads the position, adds the move of the motion step
// FUN_140257510 and sweeps the collision step FUN_140254590 (prev +0x12E4C -> pos +0x12E40), then writes it back and copies pos
// into prev - a write in between is overwritten (the carry log showed the fighter's x unchanged while the deck went 11 m).
// So moves are queued here and applied inside the fighter update, just before its motion step: the call at exe+24eeeb
// (FUN_140257510(actor + 0x12F00), the only call there; capstone 2026-11-29) goes through mv_upd_w, which adds the queued move to
// the position and the previous position of that fighter, then calls the game's own step.
static float g_mv_pend[8][3];
static SRWLOCK g_mv_lock = SRWLOCK_INIT;
static int g_mv_upd_state;                                       // 1 on, -1 refused
static const ULONG_PTR MV_UPD_SITE = 0x24eeeb, MV_UPD_TARGET = 0x257510;
typedef void(__fastcall *PFN_MV_UPD)(void *, void *, void *, void *);
static PFN_MV_UPD g_mv_upd_orig;
static float g_mv_abs[8][3];                                     // v5.217 a place to put the fighter at (inside its update)
static bool g_mv_abs_on[8];
static void mv_place_fighter(int f, const float *p) {
    if (f < 0 || f >= 8) return;
    AcquireSRWLockExclusive(&g_mv_lock);
    memcpy(g_mv_abs[f], p, 12); g_mv_abs_on[f] = true;
    ReleaseSRWLockExclusive(&g_mv_lock);
}
static bool mv_take_place(int f, float *p) {
    if (f < 0 || f >= 8 || !g_mv_abs_on[f]) return false;
    memcpy(p, g_mv_abs[f], 12); g_mv_abs_on[f] = false; return true;
}
static void mv_shift_fighter(int f, const float *d) {            // queue a move for fighter f (render path)
    if (f < 0 || f >= 8) return;
    AcquireSRWLockExclusive(&g_mv_lock);
    for (int q = 0; q < 3; q++) g_mv_pend[f][q] += d[q];
    ReleaseSRWLockExclusive(&g_mv_lock);
}
// v5.215 SLOW MOTION (owner 2026-11-29). Game facts (Ghidra pass 065 + capstone, clean 9ba7411b): in the
// fighter update FUN_14024ec80 the controls / CPU and the action choice run first (FUN_140256580, FUN_1402526c0, FUN_140256e80),
// then the motion step FUN_140257510(actor + 0x12F00) (exe+24eeeb: the move of the animation) and the collision step
// FUN_140254590(actor + 0x12EB0) (exe+24eef7, its only call: gravity, the jump arc, the sweep prev -> pos). In a slowtime zone a
// fighter runs both steps on only SHARE of its updates (a running total), so everything it does - walking, jumps, dodges, its
// animation - plays at SHARE of the speed; its buttons are still read every update.
static bool g_mv_skip[8];
static volatile bool g_mv_still[8];                              // v5.218.4 a placed dummy Guard standing: no motion / collision step at all
static float g_mv_slow_acc[8];
static int g_mv_col_state;                                        // 1 on, -1 refused
static const ULONG_PTR MV_COL_SITE = 0x24eef7, MV_COL_TARGET = 0x254590;
static PFN_MV_UPD g_mv_col_orig;
static void __fastcall mv_upd_w(void *p, void *b, void *c, void *d) {   // game thread: inside the fighter update
    int me = -1;
    __try {
        ULONG_PTR a = (ULONG_PTR)p - 0x12F00;
        ULONG_PTR *acts = cwo_actors();
        for (int f = 0; f < 8; f++) {
            if (acts[f] != a) continue;
            me = f;
            float m[3];
            AcquireSRWLockExclusive(&g_mv_lock);
            memcpy(m, g_mv_pend[f], 12); memset(g_mv_pend[f], 0, 12);
            bool abs_on = g_mv_abs_on[f];
            float ab[3]; memcpy(ab, g_mv_abs[f], 12); g_mv_abs_on[f] = false;
            ReleaseSRWLockExclusive(&g_mv_lock);
            if (!abs_on) zn_ladder(f, a, m);                              // v5.228.0 ladders (cwo_zones.inl)
            if (abs_on) {
                const float *fp0 = (const float *)(a + 0x12E40);
                for (int q = 0; q < 3; q++) m[q] += ab[q] - fp0[q];
                *(float *)(a + 0x12E84) = 0.0f;                   // held: no fall speed of its own
            }
            if (m[0] != 0 || m[1] != 0 || m[2] != 0) {
                float *fp = (float *)(a + 0x12E40), *pp = (float *)(a + 0x12E4C);
                for (int q = 0; q < 3; q++) { fp[q] += m[q]; pp[q] += m[q]; }
            }
            g_mv_skip[f] = false;
            float share = g_mv_col_state == 1 ? zn_slowtime((const float *)(a + 0x12E40)) : 1.0f;
            if (share < 1.0f) {
                g_mv_slow_acc[f] += share;
                if (g_mv_slow_acc[f] >= 1.0f) g_mv_slow_acc[f] -= 1.0f; else g_mv_skip[f] = true;
            } else g_mv_slow_acc[f] = 1.0f;                       // the first update in a zone runs
            if (g_mv_still[f]) g_mv_skip[f] = true;
            break;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (me >= 0 && g_mv_skip[me]) return;
    g_mv_upd_orig(p, b, c, d);
}
static void __fastcall mv_col_w(void *p, void *b, void *c, void *d) {   // game thread: the collision step of the same update
    __try {
        ULONG_PTR a = (ULONG_PTR)p - 0x12EB0;
        ULONG_PTR *acts = cwo_actors();
        for (int f = 0; f < 8; f++) if (acts[f] == a) { if (g_mv_skip[f]) { g_mv_skip[f] = false; return; } break; }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_mv_col_orig(p, b, c, d);
}
static bool mv_hook_call(ULONG_PTR site, ULONG_PTR target, void *fn) {   // the call at exe+site goes through fn (refused unless stock)
    const unsigned char *s = (const unsigned char *)(g_base + site);
    if (s[0] != 0xE8 || g_base + site + 5 + *(const int *)(s + 1) != g_base + target) return false;
    ULONG_PTR stub = sixf2_near_alloc(0x40, PAGE_EXECUTE_READWRITE);
    if (!stub) return false;
    unsigned char *st = (unsigned char *)stub;
    st[0] = 0x48; st[1] = 0xB8; memcpy(st + 2, &fn, 8); st[10] = 0xFF; st[11] = 0xE0;   // mov rax, imm64 ; jmp rax
    long long dd = (long long)stub - (long long)(g_base + site + 5);
    if (dd < INT_MIN || dd > INT_MAX) return false;
    int rel = (int)dd;
    DWORD old;
    if (!VirtualProtect((void *)(g_base + site + 1), 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy((void *)(g_base + site + 1), &rel, 4);
    VirtualProtect((void *)(g_base + site + 1), 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    return true;
}
static void mv_upd_install() {
    const unsigned char *s = (const unsigned char *)(g_base + MV_UPD_SITE);
    if (s[0] != 0xE8 || g_base + MV_UPD_SITE + 5 + *(const int *)(s + 1) != g_base + MV_UPD_TARGET) {
        g_mv_upd_state = -1; logf("moving objects: the fighter update's motion call (exe+%llx) is not the stock call - riding off", (unsigned long long)MV_UPD_SITE); return;
    }
    ULONG_PTR stub = sixf2_near_alloc(0x40, PAGE_EXECUTE_READWRITE);
    if (!stub) { g_mv_upd_state = -1; logf("moving objects: no memory within reach - riding off"); return; }
    unsigned char *st = (unsigned char *)stub;
    void *fn = (void *)mv_upd_w;
    st[0] = 0x48; st[1] = 0xB8; memcpy(st + 2, &fn, 8); st[10] = 0xFF; st[11] = 0xE0;   // mov rax, imm64 ; jmp rax
    g_mv_upd_orig = (PFN_MV_UPD)(g_base + MV_UPD_TARGET);
    long long dd = (long long)stub - (long long)(g_base + MV_UPD_SITE + 5);
    if (dd < INT_MIN || dd > INT_MAX) { g_mv_upd_state = -1; return; }
    int rel = (int)dd;
    DWORD old;
    if (!VirtualProtect((void *)(g_base + MV_UPD_SITE + 1), 4, PAGE_EXECUTE_READWRITE, &old)) { g_mv_upd_state = -1; return; }
    memcpy((void *)(g_base + MV_UPD_SITE + 1), &rel, 4);
    VirtualProtect((void *)(g_base + MV_UPD_SITE + 1), 4, old, &old);
    g_mv_col_orig = (PFN_MV_UPD)(g_base + MV_COL_TARGET);
    g_mv_col_state = mv_hook_call(MV_COL_SITE, MV_COL_TARGET, (void *)mv_col_w) ? 1 : -1;
    logf("slow motion zones: the collision step (exe+%llx) %s", (unsigned long long)MV_COL_SITE, g_mv_col_state == 1 ? "goes through the loader" : "is not the stock call - off");
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    g_mv_upd_state = 1;
    logf("moving objects: the fighter update's motion call (exe+%llx) goes through the loader (riding moving pieces)", (unsigned long long)MV_UPD_SITE);
}

// v5.230.6 (in game 2026-11-30: Bullet of Fire broke a whole coach - the train's cars are crumble-class objects like their doors):
// the objects of a line with solid=1 never break - the crumble class's two break steps (cwo_reform.inl, vtable 0x1404830a8 slots
// 26 / 27, the break itself) are skipped for them. Filled every frame from the lines' own instances.
static ULONG_PTR g_mv_solid[64];
static int g_mv_nsolid;
static bool mv_is_solid(ULONG_PTR obj) {
    for (int k = 0; k < g_mv_nsolid; k++) if (g_mv_solid[k] == obj) return true;
    return false;
}
static void mv_line_step(int li, void **inst, int n, ULONGLONG now) {
    const MvLine &m = g_mv[li];
    MvRun &r = g_mvr[li];
    if (r.cnt < 0) {
        r.cnt = mv_find(inst, n, m.prefix, r.inst, 32);
        if (m.count > 0 && r.cnt > m.count) r.cnt = m.count;
        mv_path_len(m, r);
        r.t0 = now; r.last_ms = now; r.have_prev = false; r.door = 0; r.s = 0; r.open_until = 0;
        r.tcnt = 0;
        if (m.trig == MV_T_TARGET) {
            r.tcnt = mv_find(inst, n, m.tname, r.tinst, 8);
            for (int j = 0; j < r.tcnt; j++) {
                const char *o = (const char *)inst[r.tinst[j]];
                memcpy(r.tpos[j], o + OBJ_POS, 12); r.tstate[j] = *(const unsigned *)(o + OBJ_COL_STATE);
            }
        }
        logf("moving objects: '%s*' %d object(s) on a %.0f m path on %s (%s%s%s)", m.prefix, r.cnt, r.len / 10.0f, m.file,
             m.mode == MV_DOOR ? "door" : m.mode == MV_PINGPONG ? "pingpong" : "loop", m.carry ? ", carries fighters" : "",
             m.trig == MV_T_TARGET ? (r.tcnt ? ", switch found" : ", NO switch object found") : "");
    }
    float dt = (float)(now - r.last_ms) / 1000.0f; if (dt > 0.1f) dt = 0.1f;
    r.last_ms = now;
    // v5.217 MIMIC (owner 2026-11-29): MODE mimic, points 1 and 2 = the corners of the area it may move in (x / z), trigger=zone tbox = where the
    // fighter it copies stands. Each frame the first fighter in the trigger box moves, the objects move the same way (x / z, at most
    // 3 m a frame), kept inside the area; they keep their own height and turn.
    if (m.mode == MV_MIMIC) {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        int who = -1;
        for (int f = 0; f < nf && who < 0; f++) {
            ULONG_PTR a = acts[f];
            if (a && *(int *)(a + 0x20) && mv_in_tbox(m, (const float *)(a + 0x12E40))) who = f;
        }
        if (!r.have_prev) {
            for (int j = 0; j < r.cnt; j++) { int i = r.inst[j]; if (i < n && inst[i]) memcpy(r.mim[j], (char *)inst[i] + OBJ_POS, 12); }
            r.have_prev = true; r.mim_f = -1;
        }
        if (who < 0) { r.mim_f = -1; return; }
        const float *fp = (const float *)(acts[who] + 0x12E40);
        float d[2] = {0, 0};
        if (r.mim_f == who) { d[0] = fp[0] - r.fprev[0]; d[1] = fp[2] - r.fprev[2]; }
        r.mim_f = who; memcpy(r.fprev, fp, 12);
        if (d[0] * d[0] + d[1] * d[1] > 900.0f || (d[0] == 0 && d[1] == 0)) return;   // a teleport or no move
        float x0 = fminf(m.p[0][0], m.p[1][0]), x1 = fmaxf(m.p[0][0], m.p[1][0]);
        float z0 = fminf(m.p[0][2], m.p[1][2]), z1 = fmaxf(m.p[0][2], m.p[1][2]);
        for (int j = 0; j < r.cnt; j++) {
            int i = r.inst[j];
            if (i >= n || !inst[i]) continue;
            char *o = (char *)inst[i];
            r.mim[j][0] = fminf(x1, fmaxf(x0, r.mim[j][0] + d[0]));
            r.mim[j][2] = fminf(z1, fmaxf(z0, r.mim[j][2] + d[1]));
            (*(PFN_SETPOS *)(*(char **)o + VT_SET_POSITION))(o, r.mim[j]);
            mv_col_sync(o);
        }
        return;
    }
    float s0, vnow = m.speed * 10.0f;
    int open_j = -1; float open_s = 0.0f;                         // v5.233.4 a stop's open door (stopopen=)
    if (m.mode == MV_DOOR) {                                     // 0 rest, 1 going, 2 at the end, 3 coming back
        bool t = mv_triggered(li, inst, n);
        if (t && (r.door == 0 || r.door == 3)) { r.door = 1; if (g_mv_logs++ < 200) logf("moving objects: door '%s*' triggered", m.prefix); }
        if (t && r.door == 2 && m.hold > 0) r.open_until = now + (ULONGLONG)(m.hold * 1000.0f);   // held open while pressed
        float v = m.speed * 10.0f * dt;
        if (r.door == 1) { r.s += v; if (r.s >= r.len) { r.s = r.len; r.door = 2; r.open_until = now + (ULONGLONG)(m.hold * 1000.0f); } }
        else if (r.door == 2) { if (m.hold > 0 && now >= r.open_until) r.door = 3; }
        else if (r.door == 3) { r.s -= v; if (r.s <= 0) { r.s = 0; r.door = 0; } }
        s0 = r.s;
    } else s0 = mv_dist(m, (float)(now - r.t0) / 1000.0f, &vnow);    // v5.230.10 its timetable (wait / run / ease), if any
    if (m.follow[0] && m.mode != MV_DOOR) {                      // v5.230.4 another line's clock (found once by its prefix)
        int k = m.fidx - 1;
        if (k < 0) { for (int q = 0; q < g_mv_n; q++) if (q != li && !_stricmp(g_mv[q].prefix, m.follow) && !_stricmp(g_mv[q].file, m.file)) { k = q; break; }
                     const_cast<MvLine &>(m).fidx = k + 1; }
        if (k >= 0 && g_mvr[k].cnt >= 0) s0 = mv_dist(g_mv[k], (float)(now - g_mvr[k].t0) / 1000.0f, &vnow);   // v5.230.10 and its timetable
        if (k >= 0 && m.stopopen > 0 && g_mv[k].run > 0 && r.cnt > 0) {   // v5.233.4 the stop's open door
            const MvLine &tm = g_mv[k];
            float tf = (float)(now - g_mvr[k].t0) / 1000.0f, cyc = tm.wait + tm.run;
            float nst = floorf(tf / cyc), u = tf - nst * cyc;          // u < wait: standing at this stop
            open_j = -1; open_s = 0.0f;
            if (u < tm.wait && tm.wait > 3.0f) {
                unsigned h = (unsigned)nst * 2654435761u + 12345u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
                open_j = (int)(h % (unsigned)r.cnt);
                float shut = tm.wait - 2.0f;                         // closing starts 2 s before it sets off
                float a = u < shut ? fminf(1.0f, u / 0.8f) : fmaxf(0.0f, 1.0f - (u - shut) / 0.8f);
                open_s = m.stopopen * a;
                static int s_last = -2; static float s_lastn = -1;
                if (nst != s_lastn && g_mv_logs++ < 200) { s_lastn = nst; logf("moving objects: '%s*' stop %d - coach %d's door opens", m.prefix, (int)nst, open_j + 1); }
                (void)s_last;
            }
        }
    }
    if (m.run > 0 && m.mode != MV_DOOR) {                        // v5.230.10 log the timetable's changes (standing / running)
        bool moving_ = vnow > 0.0f;
        if (moving_ != (r.door != 0)) {
            r.door = moving_ ? 1 : 0;
            if (g_mv_logs++ < 200) logf("moving objects: '%s*' %s (%.1f s into the match)", m.prefix, moving_ ? "sets off" : "stands", (float)(now - r.t0) / 1000.0f);
        }
    }
    s0 -= m.offset;
    if (m.trail > 0) {                                           // v5.230.16 the trail fades out when the train stands, grows back when it runs
        if (!r.tk_on) r.rest = 1.0f;
        if (vnow >= 5.0f) r.rest = fmaxf(0.0f, r.rest - dt / 0.4f); else r.rest = fminf(1.0f, r.rest + dt / 1.5f);
    }
    bool col = m.carry || m.mode == MV_DOOR || (g_mv_frame % 2) == 0 || open_j >= 0;   // collision remade every frame for what you stand on / walk into
    r.nc = 0;
    for (int j = 0; j < r.cnt; j++) {
        int i = r.inst[j];
        if (i >= n || !inst[i]) continue;
        char *o = (char *)inst[i];
        if (m.solid && g_mv_nsolid < 64 && !mv_is_solid((ULONG_PTR)o)) g_mv_solid[g_mv_nsolid++] = (ULONG_PTR)o;
        float p[3], yaw;
        if (m.trail > 0 && j < 32) {                             // v5.230.16 dropped at the tail, left in place, sinking as it ages
            float fj = (float)j / (float)r.cnt, kf = floorf(s0 / m.trail - fj), pj = m.trail * (kf + fj);
            float age = (s0 - pj) / m.trail;                     // 0 just dropped .. 1 picked up again
            int kk = (int)kf;
            if (!r.tk_on) { r.tk[j] = kk; r.thide[j] = 1; }
            else if (kk != r.tk[j]) { r.tk[j] = kk; r.thide[j] = 0; }   // picked up and dropped anew at the tail
            if (r.rest >= 0.999f) r.thide[j] = 1;                // the train stood long enough: every piece has sunk away
            mv_at(m, r, pj, p, &yaw);
            float sk = 1.3f;
            if (!r.thide[j]) {
                sk = fmaxf(powf(age < 0 ? 0 : age, 1.3f), r.rest);
                if (m.grow > 0 && age < m.grow) sk = fmaxf(sk, 1.0f - age / m.grow);
            }
            p[1] -= sk * m.sink;
        } else
        mv_at(m, r, s0 - j * m.spacing * 10.0f + (j == open_j ? open_s : 0.0f), p, &yaw);
        if (m.chord > 0 && !m.has_yaw && m.trail <= 0) {                         // v5.230.1 (owner 2026-11-30: "the less pieces we have, the more non-immersive it looks
            float pa[3], pb[3], ya, yb;                          // when it makes the turn"): the car's line between its two bogies, so it turns smoothly
            float sj = s0 - j * m.spacing * 10.0f + (j == open_j ? open_s : 0.0f);
            mv_at(m, r, sj + m.chord * 0.5f, pa, &ya); mv_at(m, r, sj - m.chord * 0.5f, pb, &yb);
            float dx = pa[0] - pb[0], dz = pa[2] - pb[2];
            if (dx != 0 || dz != 0) yaw = atan2f(dx, dz);
            for (int c = 0; c < 3; c++) p[c] = (pa[c] + pb[c]) * 0.5f;   // the car's middle on the chord (inside the curve, as a real car)
        }
        const int *ri = (const int *)(o + OBJ_ROT);
        float rr[3] = {(float)ri[0] / ANGLE_UNITS, yaw, (float)ri[2] / ANGLE_UNITS};
        PFN_SETPOS sp = *(PFN_SETPOS *)(*(char **)o + VT_SET_POSITION);
        PFN_SETROT sr = *(PFN_SETROT *)(*(char **)o + VT_SET_ROTATION);
        sp(o, p); sr(o, rr);
        if (col) mv_col_sync(o);
        r.cars[r.nc][0] = p[0]; r.cars[r.nc][1] = p[1]; r.cars[r.nc][2] = p[2]; r.cars[r.nc][3] = yaw; r.nc++;
    }
    if (m.trail > 0) { r.tk_on = 1; if (r.nc && (g_mv_frame % 300) == 0 && g_mv_logs++ < 200)
        logf("moving objects: trail '%s*' %d piece(s), %.0f m, fade %.2f, speed %.1f m/s", m.prefix, r.nc, m.trail / 10.0f, r.rest, vnow / 10.0f); }
    ULONG_PTR *acts = cwo_actors();
    int nf = cwo_nfighters(); if (nf > 8) nf = 8;
    const float R = m.radius * 10.0f, half = m.spacing > 0 ? m.spacing * 5.0f : R;
    auto in_top = [&](const float *car, const float *fp, float *lx, float *lz) {   // over the top's footprint, at its height
        float dx = fp[0] - car[0], dz = fp[2] - car[2];
        float c = cosf(car[3]), s = sinf(car[3]);
        float x = dx * c - dz * s, z = dx * s + dz * c;          // into the object's own frame (its +z = heading)
        *lx = x; *lz = z;
        if (m.has_inbox) {                                       // v5.230.4 standing on the inside floor
            float dyf = fp[1] - (car[1] + m.floor_y);
            // v5.230.5 (in game 2026-11-30: a fighter riding inside was hit by its own coach) - the inside reaches from the floor to
            // the ceiling (top - floor - 2), so a jump or a knock-up inside the car still counts as inside
            float ceil_ = m.top > m.floor_y + 4.0f ? m.top - m.floor_y - 2.0f : 8.0f;
            if (dyf > -6.0f && dyf < ceil_ && x >= m.inbox[0] && x <= m.inbox[2] && z >= m.inbox[1] && z <= m.inbox[3]) return true;
        }
        float dy = fp[1] - (car[1] + m.top);
        if (dy < -6.0f || dy > 5.0f) return false;
        if (m.has_box) return x >= m.box[0] && x <= m.box[2] && z >= m.box[1] && z <= m.box[3];
        return fabsf(x) <= R && fabsf(z) <= half;
    };
    // carry: a fighter on the top moves with it - the change of the object's place and turn since the last frame, added to the
    // fighter's position and previous position (his own run / jump speed stays his)
    if (m.carry && r.have_prev) {
        for (int f = 0; f < nf; f++) {
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20)) continue;
            float *fp = (float *)(a + 0x12E40);
            for (int c = 0; c < r.nc; c++) {
                float lx, lz;
                if (!in_top(r.prev[c], fp, &lx, &lz)) {
                    static unsigned s_miss;
                    if (f == 0 && c == 0 && (s_miss++ % 180) == 0 && s_miss < 3600)
                        logf("moving objects: carry test '%s*': fighter 1 at local (%.1f, %.1f), %.1f above the top - not on it", m.prefix, lx, lz,
                             fp[1] - (r.prev[c][1] + m.top));
                    continue;
                }
                float c1 = cosf(r.cars[c][3]), s1 = sinf(r.cars[c][3]);
                float nx = r.cars[c][0] + lx * c1 + lz * s1, nz = r.cars[c][2] - lx * s1 + lz * c1;   // back out of the new frame
                float d[3] = {nx - fp[0], r.cars[c][1] - r.prev[c][1], nz - fp[2]};
                if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > 2500.0f) break;   // never more than 5 m in a frame (a jump of the path)
                mv_shift_fighter(f, d);
                static unsigned s_carry_logs;
                if ((s_carry_logs++ % 120) == 0 && s_carry_logs < 2400)
                    logf("moving objects: carry - fighter %d on '%s*' %d at local (%.1f, %.1f), moved (%.2f, %.2f, %.2f) to (%.1f, %.1f, %.1f)",
                         f + 1, m.prefix, c + 1, lx, lz, d[0], d[1], d[2], fp[0], fp[1], fp[2]);   // fp before the queued move
                break;
            }
        }
    }
    // v5.214.5 (owner 2026-11-29): a free-standing effect instance (the game's own effect manager slot:
    // +0 key, +0x40 pinned matrix pointer = 0, place = +0x50 matrix row 3, its start copies +0x90 row 3 and +0xD0 - memory
    // pd-effect-instances) whose place is on a carrying object's top moves with that object
    if (m.carry && r.have_prev) {
        __try {
            ULONG_PTR mgr = *(ULONG_PTR *)(g_base + RVA_FX_MGR);
            for (int sl = 0; mgr && sl < 256; sl++) {
                char *e = (char *)(mgr + 0x60 + (ULONG_PTR)sl * 0xF0);
                if (!*(unsigned *)e || *(ULONG_PTR *)(e + 0x40)) continue;
                float *pp = (float *)(e + 0x50 + 48);
                for (int c = 0; c < r.nc; c++) {
                    const float *car = r.prev[c];
                    float dx = pp[0] - car[0], dz = pp[2] - car[2];
                    float cs = cosf(car[3]), sn = sinf(car[3]);
                    float lx = dx * cs - dz * sn, lz = dx * sn + dz * cs, dy = pp[1] - (car[1] + m.top);
                    bool on = dy > -8.0f && dy < 60.0f && (m.has_box ? (lx >= m.box[0] && lx <= m.box[2] && lz >= m.box[1] && lz <= m.box[3])
                                                                       : (fabsf(lx) <= R && fabsf(lz) <= half));
                    if (!on) continue;
                    float c1 = cosf(r.cars[c][3]), s1 = sinf(r.cars[c][3]);
                    float d[3] = {r.cars[c][0] + lx * c1 + lz * s1 - pp[0], r.cars[c][1] - car[1], r.cars[c][2] - lx * s1 + lz * c1 - pp[2]};
                    float *p2 = (float *)(e + 0x90 + 48), *p3 = (float *)(e + 0xD0);
                    for (int q = 0; q < 3; q++) { pp[q] += d[q]; p2[q] += d[q]; p3[q] += d[q]; }
                    static unsigned s_fx_logs;
                    if (s_fx_logs++ < 20) logf("moving objects: effect slot %d rides '%s*' %d", sl, m.prefix, c + 1);
                    break;
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    // v5.233.10: checked BEFORE prev is overwritten (5.233.8 compared a position with itself - it never fired)
    // v5.233.8 (owner 2026-12-02): crush=D - while an object slides back toward its first
    // point (the wall it came out of), a fighter between it and that point (within R across its path, 6 m of height) loses D health
    // once a second and is squeezed out to the side
    if (m.crush > 0 && r.have_prev) {
        static ULONGLONG s_crush_next[8];
        for (int c = 0; c < r.nc; c++) {
            const float *cp = r.cars[c], *pv = r.prev[c], *w = m.p[0];
            float d_now = (cp[0] - w[0]) * (cp[0] - w[0]) + (cp[2] - w[2]) * (cp[2] - w[2]);
            float d_was = (pv[0] - w[0]) * (pv[0] - w[0]) + (pv[2] - w[2]) * (pv[2] - w[2]);
            if (d_now >= d_was - 0.0001f) continue;                 // not going back toward the wall this frame
            float ax = cp[0] - w[0], az = cp[2] - w[2], L = sqrtf(ax * ax + az * az);
            if (L < 1.0f) continue;
            ax /= L; az /= L;
            for (int f = 0; f < nf; f++) {
                ULONG_PTR a = acts[f];
                if (!a || !*(int *)(a + 0x20) || *(int *)(a + 0x24) <= 0 || now < s_crush_next[f]) continue;
                float *fp = (float *)(a + 0x12E40);
                float fx = fp[0] - w[0], fz = fp[2] - w[2];
                float along = fx * ax + fz * az, across = -fx * az + fz * ax;
                if (along < -5.0f || along > L + 2.0f || fabsf(across) > R || fp[1] < cp[1] - 10.0f || fp[1] > cp[1] + 60.0f) continue;
                ((PFN_HEALTH)(g_base + RVA_HEALTH_ADD))(a + 0x40, -(int)m.crush);
                float side = across >= 0 ? 1.0f : -1.0f, out = (R + 12.0f - fabsf(across)) * side;
                float d[3] = {-az * out, 0.0f, ax * out};
                mv_shift_fighter(f, d);
                s_crush_next[f] = now + 1000;
                if (g_mv_logs++ < 200) logf("moving objects: fighter %d squeezed by '%s*' against the wall: -%.0f health, out to the side", f + 1, m.prefix, m.crush);
            }
        }
    }
    for (int c = 0; c < r.nc; c++) memcpy(r.prev[c], r.cars[c], 16);
    r.have_prev = true;
    if ((m.damage <= 0 && !m.push) || R <= 0) return;
    // v5.233.4 (owner 2026-12-02): while a train with an inside (inbox=) stands, a fighter in the gap between two cars
    // (along the car beyond the inside's ends, within the train's width) is moved out sideways onto the platform side he is on -
    // the gaps were open space, so when the train set off he was 'hit' there and the knock-down threw him into a coach
    if (m.has_inbox && m.mode != MV_DOOR && vnow < 5.0f) {
        static ULONGLONG s_gap_next[8];
        for (int f = 0; f < nf; f++) {
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20) || now < s_gap_next[f]) continue;
            float *fp = (float *)(a + 0x12E40);
            for (int c = 0; c < r.nc; c++) {
                float dx = fp[0] - r.cars[c][0], dz = fp[2] - r.cars[c][2], dy = fp[1] - r.cars[c][1];
                float fx = sinf(r.cars[c][3]), fz = cosf(r.cars[c][3]);
                float along = dx * fx + dz * fz, across = dx * fz - dz * fx;
                float zin = fmaxf(fabsf(m.inbox[1]), fabsf(m.inbox[3]));
                // v5.233.5 (owner 2026-12-02): a fighter at the inside floor's height near a coach's end wall was taken for one in the gap and moved out
                // sideways THROUGH the wall - only fighters below the coach floor (on the platform / the track) are in a gap
                if (dy > m.floor_y - 2.0f) continue;
                if (fabsf(across) > R || dy < -10.0f || fabsf(along) <= zin || fabsf(along) > half + 8.0f) continue;
                float side = across >= 0 ? 1.0f : -1.0f, out = (R + 12.0f - fabsf(across)) * side;
                float d[3] = {fz * out, 0.0f, -fx * out};
                mv_shift_fighter(f, d);
                s_gap_next[f] = now + 300;
                if (g_mv_logs++ < 200) logf("moving objects: fighter %d in the gap by '%s*' car %d - moved out to the side (%.1f m)", f + 1, m.prefix, c + 1, fabsf(out) / 10.0f);
                break;
            }
        }
    }
    if (m.mode != MV_DOOR && vnow < 5.0f) return;                // v5.230.10 standing / creeping: hits nobody (its collision still blocks)
    for (int f = 0; f < nf; f++) {
        ULONG_PTR a = acts[f];
        if (!a || !*(int *)(a + 0x20) || now < r.hit[f]) continue;
        if (m.knock && *(int *)(a + 0x24) <= 0) continue;            // v5.229.3 a KO'd fighter (life 0) is never hit again - as the game's hits
        float *fp = (float *)(a + 0x12E40);
        if (!_finite(fp[0]) || !_finite(fp[1]) || !_finite(fp[2])) continue;
        for (int c = 0; c < r.nc; c++) {
            float lx, lz;
            if (in_top(r.cars[c], fp, &lx, &lz)) break;          // standing on it: never hit (v5.213)
            float dx = fp[0] - r.cars[c][0], dz = fp[2] - r.cars[c][2], dy = fp[1] - r.cars[c][1];
            float fx = sinf(r.cars[c][3]), fz = cosf(r.cars[c][3]);      // along the car / across it
            float along = dx * fx + dz * fz, across = dx * fz - dz * fx;
            float ahead = (c == 0 && m.nose > half) ? m.nose : half;     // v5.230.10 the front car's nose reaches further
            if (along > ahead || along < -half || fabsf(across) > R || dy < -10.0f || dy > m.top - 4.0f) continue;
            if (m.damage > 0) ((PFN_HEALTH)(g_base + RVA_HEALTH_ADD))(a + 0x40, -(int)m.damage);
            // v5.229.2 (owner 2026-11-30): knock=1 - the game's own hit reaction (FUN_140258690, spx_react:
            // knocked down, as an Ice Storm hit) after the damage; the push below still moves the fighter clear of the lane
            // v5.229.3 (owner 2026-11-30): the reaction is Rail Gun's own (skill 39 record +0x6E = 46, the straight
            // knock-down; Flame Sword's 64 spins) - knock=1 = 46, knock=N = profile N; angle = the fighter's own facing. A hit that takes
            // the last life leaves it at 0: the game's own KO keeps the fighter down after the fall (life 0 = downed, until revived).
            bool downed = false;
            float side = across >= 0 ? 1.0f : -1.0f, push = R + 15.0f - fabsf(across);
            if (m.knock) {
                // v5.230.11 (owner 2026-12-01). Game facts
                // (Ghidra pass 065): the hit reaction chooser FUN_14024fd80 gives a grounded target (+0x12E74 != 0, set by the collision
                // step FUN_140254590) the skill's +0x6E profile - Debris Bullet 35 = 46, the same as Rail Gun - and passes the hit's angle
                // = atan2(hitter - target) * 5215.19 (0x8000 a turn); FUN_140258690's flying reactions (state 0x11) take their flight
                // direction and the fighter's new facing from that angle and set the launch speeds (+0x28 / +0x12E84) from the profile.
                // Before, the loader passed the fighter's OWN facing (so the flight went any way - often into the car) and then moved
                // the fighter 2-4 m sideways by hand (the 'brush aside'). Now the angle points from the car to the fighter: it is
                // thrown away from the train, out to the side and a little forward, as a debris hit throws it; no hand push.
                float sx_ = fz * side, sz_ = -fx * side;                       // out of the car on the fighter's side
                float ox = sx_ + fx * 0.6f, oz = sz_ + fz * 0.6f;              // the flight: outward + a little the way the train runs
                int ang = (int)(atan2f(-ox, -oz) * 5215.18896f);              // the hit's angle = toward the hitter (the game's sense)
                __try {
                    ULONG_PTR mo = a + 0x12F00;
                    if (*(ULONG_PTR *)(mo + 0xBD0) == a) {
                        // profile 3 (in game 2026-12-01: 46 only dropped the fighter where it stood - gsdata profile 46 = type 11, motion 129
                        // in place, no flight - and the moving car then shoved the fallen body along the track). The game's own reaction
                        // profiles (gstorage gsdata +0x2B00C, 0x72 each): 3 = type 5, flying, speed 20 at elevation 50, the knock-away of
                        // a thrown object (Psycho Kinesis 41 / Power 274 / Snap 69 records +0x6E = 3; Debris Bullet's level-5 value)
                        ((PFN_HIT_REACT)(g_base + RVA_HIT_REACT))(mo, m.knock > 1 ? m.knock : 3, -1, ang, 0, 0);
                        downed = true;
                    }
                } __except (EXCEPTION_EXECUTE_HANDLER) {}
            }
            if (!downed) {
                float dpush[3] = {side * fz * push, 0.0f, -side * fx * push};
                mv_shift_fighter(f, dpush);
            } else push = 0.0f;
            // v5.230.13 (in game 2026-12-01: thrown 3-6 m clear, then hit again by car 3 while still getting up beside the curve): one
            // knock-down per pass - a fighter it knocked down is not hit again until the whole train has gone by (its length / speed)
            ULONGLONG pass_ms = (ULONGLONG)(1000.0f * (r.cnt > 0 ? r.cnt : 1) * (m.spacing > 0 ? m.spacing : 5.0f) / (m.speed > 0 ? m.speed : 5.0f)) + 1000;
            r.hit[f] = now + (downed ? (pass_ms > 2500 ? pass_ms : 2500) : m.damage > 0 ? 1500 : 200);
            if (g_mv_logs++ < 200) logf("moving objects: fighter %d %s by '%s*' %d (-%.0f health, pushed %.1f m aside%s) - at car-local (%.1f, %.1f), %.1f above the car base",
                                       f + 1, m.damage > 0 ? "hit" : "pushed", m.prefix, c + 1, m.damage, push / 10.0f, downed ? ", knocked down" : "", lx, lz, dy);
            break;
        }
    }
}

// v5.230.14 the place and heading of car CAR of the running line PREFIX on stage FILE (for effects that ride it, cwo_stagefx.inl)
static bool mv_car_pose(const char *file, const char *prefix, int car, float *pose) {
    if (g_mv_n <= 0 || !g_mv_on) return false;
    for (int i = 0; i < g_mv_n; i++) {
        if (_stricmp(g_mv[i].file, file) || _stricmp(g_mv[i].prefix, prefix)) continue;
        const MvRun &r = g_mvr[i];
        if (r.cnt <= 0 || car >= r.nc) return false;
        memcpy(pose, r.cars[car], 16);
        return true;
    }
    return false;
}

static bool cwo_test_reload_changed(const wchar_t *name, FILETIME *last);   // cwo_zones.inl
static void mv_step() {                                          // game thread, every drawn frame
    {                                                            // v5.230.16 test rounds: CwoMovers.txt saved again -> its lines are read
        static FILETIME s_mt; static unsigned s_f;               // again; the clocks keep running when the line count is the same
        if (g_mv_n >= 0 && (++s_f % 30) == 0 && cwo_test_reload_changed(L"CwoMovers.txt", &s_mt)) {
            int was = g_mv_n;
            mv_load();
            logf("moving objects: test reload (file saved)%s", g_mv_n == was ? ", clocks kept" : ", restarted");
            if (g_mv_n != was) g_mv_stage[0] = 0;
        }
    }
    if (g_mv_n < 0) mv_load();
    if (g_mv_n == 0) return;
    char buf[16];
    const char *stage = (g_in_match && !ed_online()) ? zn_stage_name(buf, sizeof(buf)) : NULL;
    int on = 0;
    if (stage) for (int i = 0; i < g_mv_n; i++) if (!_stricmp(g_mv[i].file, stage)) on++;
    if (!on || _stricmp(stage, g_mv_stage)) {
        if (on) logf("moving objects: on for %s (%d line(s))", stage, on);
        else if (g_mv_on) logf("moving objects: off");
        g_mv_on = on;
        strncpy_s(g_mv_stage, stage && on ? stage : "", _TRUNCATE);
        memset(g_mvr, 0, sizeof(g_mvr)); g_mv_nsolid = 0;
        for (int i = 0; i < MV_MAX; i++) g_mvr[i].cnt = -1;
    }
    if (!on) return;
    g_mv_frame++;
    ULONGLONG now = GetTickCount64();
    __try {
        void **inst = *(void ***)(g_base + RVA_INSTANCES);
        int n = *(unsigned short *)(g_base + RVA_INSTANCE_COUNT);
        if (!inst || n <= 0) return;
        for (int i = 0; i < g_mv_n; i++) if (!_stricmp(g_mv[i].file, stage) && g_mvr[i].cnt != 0) mv_line_step(i, inst, n, now);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_mv_logs++ < 3) logf("moving objects: an object could not be moved - off for this match");
        for (int i = 0; i < MV_MAX; i++) g_mvr[i].cnt = 0;
    }
}

// v5.215 (owner 2026-11-29): a dummy
// Guard with a place in CwoDummy.txt (cwo_gametype.inl) is moved there once, about half a second into the match (both the place and
// the previous place, inside the fighter update - no sweep through walls).
// v5.218.6 (owner 2026-11-29).
// Read of his live actor (read only, every 40 ms): we set place = previous place = his spot; one update later the game had him back at
// his start point (the 60 fps blend then drew the half-way point). Four more copies of his start were in the actor: +0x14320, +0x143E4,
// +0x16544, +0x1658C - the CPU's own home place, which his update keeps him at. They now get the spot too, so the game itself keeps him
// there.
static void mv_set_home(ULONG_PTR a, const float *p) {
    static const ULONG_PTR HOME[4] = {0x14320, 0x143E4, 0x16544, 0x1658C};
    for (int k = 0; k < 4; k++) {
        float *h = (float *)(a + HOME[k]);
        if (_finite(h[0]) && _finite(h[1]) && _finite(h[2])) memcpy(h, p, 12);
    }
}
static void mv_dummy_place() {
    static ULONGLONG t_match;
    static bool s_was;                                            // v5.225.0 a match that ends clears the Map Test Guard marks
    if (!g_in_match) { if (s_was) for (int f = 0; f < 8; f++) g_gt_guard[f] = false; s_was = false; }
    else s_was = true;
    if (!g_in_match || ed_online()) { t_match = 0; for (int f = 0; f < 8; f++) g_gt_dummy_done[f] = false; return; }
    ULONGLONG now = GetTickCount64();
    if (!t_match) t_match = now;
    // v5.218.1 (owner 2026-11-29; the log: life 11/20 4 s in, then
    // his place was not a number - every zone and mover counted him inside at once): placed only after the countdown (4 s), only
    // from a place that is a number, and his place / life is logged every second for 10 s
    if (now - t_match < 4000 || g_mv_upd_state != 1) return;
    __try {
        ULONG_PTR *acts = cwo_actors();
        for (int f = 0; f < 8; f++) {
            if (!g_gt_dummy_at[f] || g_gt_dummy_done[f]) continue;
            ULONG_PTR a = acts[f];
            if (!a || !*(int *)(a + 0x20)) continue;
            const float *p = (const float *)(a + 0x12E40);
            if (!_finite(p[0]) || !_finite(p[1]) || !_finite(p[2])) continue;
            float home[3] = {g_gt_dummy_xz[f][0], p[1], g_gt_dummy_xz[f][1]};
            mv_place_fighter(f, home);                            // v5.218.1 a place, not a move (see cwo_debrisbody.inl)
            mv_set_home(a, home);                                 // v5.218.6 and his own home place
            g_gt_dummy_done[f] = true;
            logf("dummy Guard: fighter %d moved to (%.0f, %.0f)", f + 1, g_gt_dummy_xz[f][0], g_gt_dummy_xz[f][1]);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// v5.216 TELEPORT PADS (owner 2026-11-29):
// CwoStageZones.txt kind teleport, "to=X,Z" (keeps the height) or "to=X,Y,Z". A fighter that steps onto the pad is moved there inside
// its fighter update (place and previous place together: no sweep through walls); 1.5 s before any pad takes it again, and a pad
// works again only after the fighter has stepped off it, so landing on another pad never bounces it back.
static bool g_tp_in[256][8];
static ULONGLONG g_tp_wait[8];
static float g_tp_spawn[8][3];                                   // v5.216.2 where each fighter stood when the match began
static bool g_tp_spawn_set[8];
static void mv_teleport_step() {
    if (g_zn_n <= 0 || !g_in_match || ed_online() || g_mv_upd_state != 1) { memset(g_tp_in, 0, sizeof(g_tp_in)); memset(g_tp_spawn_set, 0, sizeof(g_tp_spawn_set)); return; }
    char buf[16];
    const char *stage = zn_stage_name(buf, sizeof(buf));
    if (!stage) return;
    ULONGLONG now = GetTickCount64();
    __try {
        ULONG_PTR *acts = cwo_actors();
        int nf = cwo_nfighters(); if (nf > 8) nf = 8;
        for (int i = 0; i < g_zn_n && i < 256; i++) {
            const ZnZone &z = g_zn[i];
            if (z.kind != ZN_TELEPORT || _stricmp(z.file, stage)) continue;
            for (int f = 0; f < nf; f++) {
                ULONG_PTR a = acts[f];
                if (!a || !*(int *)(a + 0x20)) { g_tp_in[i][f] = false; continue; }
                const float *p = (const float *)(a + 0x12E40);
                if (!g_tp_spawn_set[f]) { memcpy(g_tp_spawn[f], p, 12); g_tp_spawn_set[f] = true; }
                bool in = zn_in(z, p);
                if (in && !g_tp_in[i][f] && now >= g_tp_wait[f]) {
                    const float *to = z.to_spawn ? g_tp_spawn[f] : z.to;
                    float d[3] = {to[0] - p[0], (z.to_y || z.to_spawn) ? to[1] - p[1] : 0.0f, to[2] - p[2]};
                    mv_shift_fighter(f, d);
                    g_tp_wait[f] = now + 1500;
                    for (int k = 0; k < 256; k++) g_tp_in[k][f] = true;        // every pad waits until it is stepped off
                    logf("teleport: fighter %d from (%.0f, %.0f) to (%.0f, %.0f)%s on %s", f + 1, p[0], p[2], to[0], to[2], z.to_spawn ? " (its start point)" : "", stage);
                    continue;
                }
                if (!in && now >= g_tp_wait[f]) g_tp_in[i][f] = false;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

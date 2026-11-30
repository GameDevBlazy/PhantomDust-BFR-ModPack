// ---- v5.206 FLOATING STAGE OBJECTS (owner 2026-11-24). Offline matches only, on the Map Slot 7
// packs listed in CwoFloatObjects.txt ("mxNNN name-prefix rise_m period_s spin_deg_per_s", one per line).
// Every placed object whose stage-file name (NM00) starts with the prefix bobs round the spot it was placed at (rise metres up
// and down, one cycle per period seconds, each object out of step with the next) and turns slowly about its vertical axis.
// Game facts used (already recorded, Stage Creator v2-v5, Ghidra pass 065): instances at RVA_INSTANCES / RVA_INSTANCE_COUNT,
// an instance's row -> its object index (f_row_obj), names from the stage file (load_names), position at +0x1E0, rotation ints at
// +0x1EC (radians x ANGLE_UNITS), the object's own setters vtable +0x158 (position) / +0x168 (rotation, radians).
// Collision is left where the object was placed (the bob is small; a floating object's own collision is its stand-in).
struct FlStage { char file[16]; char prefix[16]; float rise, period, spin; };
static FlStage g_fl[16];
static int g_fl_n = -1, g_fl_cur = -2, g_fl_cnt = -1;
static int g_fl_inst[256];
static float g_fl_base[256][3], g_fl_rot[256][3];
static ULONGLONG g_fl_t0;
static unsigned g_fl_logs;

static void fl_load() {
    g_fl_n = 0;
    wchar_t path[MAX_PATH];
    swprintf_s(path, MAX_PATH, L"%sCwoFloatObjects.txt", g_dir);
    FILE *fp = NULL;
    if (_wfopen_s(&fp, path, L"r") == 0 && fp) {
        char line[160];
        while (fgets(line, sizeof(line), fp) && g_fl_n < 16) {
            FlStage s = {}; s.rise = 0.3f; s.period = 4.0f; s.spin = 6.0f;
            if (line[0] == '#' || sscanf_s(line, "%15s %15s %f %f %f", s.file, (unsigned)sizeof(s.file), s.prefix, (unsigned)sizeof(s.prefix),
                                           &s.rise, &s.period, &s.spin) < 2) continue;
            if (s.rise < 0 || s.rise > 5 || s.period < 0.5f || s.period > 60 || s.spin < -90 || s.spin > 90) {
                logf("floating objects: line '%s %s' refused (rise 0-5 m, period 0.5-60 s, spin -90..90 deg/s)", s.file, s.prefix); continue;
            }
            g_fl[g_fl_n++] = s;
        }
        fclose(fp);
    }
    logf("floating objects: %d stage(s)%s", g_fl_n, g_fl_n ? "" : " - off");
}

static void fl_step() {                                          // game thread, every drawn frame
    if (g_fl_n < 0) fl_load();
    if (g_fl_n == 0) return;
    int idx = -1;
    if (g_in_match && !ed_online() && *(int *)(g_base + RVA_STAGE) == LIST_STAGE) {
        LONG k = g_mx_cur;
        if (k >= 0 && k < g_mx_count)
            for (int i = 0; i < g_fl_n; i++) if (!_stricmp(g_mx[k].file, g_fl[i].file)) { idx = i; break; }
    }
    if (idx != g_fl_cur) {
        if (idx >= 0) logf("floating objects: on for %s ('%s*', %.2f m, %.1f s, %.0f deg/s)", g_fl[idx].file, g_fl[idx].prefix, g_fl[idx].rise, g_fl[idx].period, g_fl[idx].spin);
        else if (g_fl_cur >= 0) logf("floating objects: off");
        g_fl_cur = idx;
        g_fl_cnt = -1;
    }
    if (idx < 0) return;
    __try {
        void **inst = *(void ***)(g_base + RVA_INSTANCES);
        int n = *(unsigned short *)(g_base + RVA_INSTANCE_COUNT);
        if (!inst || n <= 0) return;
        if (g_fl_cnt < 0) {                                       // first frame of the match: find the floating objects
            int stage = *(int *)(g_base + RVA_STAGE);
            if (!names_current(stage)) load_names(stage);
            size_t pl = strlen(g_fl[idx].prefix);
            g_fl_cnt = 0;
            for (int i = 0; i < n && g_fl_cnt < 256; i++) {
                if (!inst[i]) continue;
                int obj = f_row_obj(i);
                if (obj < 0 || obj >= g_name_count || _strnicmp(g_names[obj], g_fl[idx].prefix, pl)) continue;
                g_fl_inst[g_fl_cnt] = i;
                memcpy(g_fl_base[g_fl_cnt], (char *)inst[i] + OBJ_POS, 12);
                const int *r = (const int *)((char *)inst[i] + OBJ_ROT);
                for (int c = 0; c < 3; c++) g_fl_rot[g_fl_cnt][c] = (float)r[c] / ANGLE_UNITS;
                g_fl_cnt++;
            }
            g_fl_t0 = GetTickCount64();
            logf("floating objects: %d object(s) float on %s", g_fl_cnt, g_fl[idx].file);
        }
        float t = (float)(GetTickCount64() - g_fl_t0) / 1000.0f;
        const FlStage &s = g_fl[idx];
        for (int j = 0; j < g_fl_cnt; j++) {
            int i = g_fl_inst[j];
            if (i >= n) continue;
            char *o = (char *)inst[i];
            if (!o) continue;
            float ph = 6.2831853f * t / s.period + 1.7f * (float)j;
            float p[3] = {g_fl_base[j][0], g_fl_base[j][1] + s.rise * 10.0f * sinf(ph), g_fl_base[j][2]};
            float r[3] = {g_fl_rot[j][0], g_fl_rot[j][1] + (j % 2 ? 1.0f : -1.0f) * s.spin * 0.0174533f * t, g_fl_rot[j][2]};
            PFN_SETPOS sp = *(PFN_SETPOS *)(*(char **)o + VT_SET_POSITION);
            PFN_SETROT sr = *(PFN_SETROT *)(*(char **)o + VT_SET_ROTATION);
            sp(o, p);
            if (s.spin != 0.0f) sr(o, r);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_fl_logs++ < 3) logf("floating objects: an object could not be moved - off for this match");
        g_fl_cnt = 0;
    }
}

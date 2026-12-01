// ---- v5.207.0 our created stages in the game's debug Single Play stage list (owner 2026-11-24).
// Game facts used (recorded): the debug Single Play stage list shows the stage catalog rows (MODLOG 2026-10-23: its names come from
// setup/stageset/stageset_en.dat); the runtime catalog table is exe+0x509ba0, 0x28 per row (3 name pointers, stage +0x18,
// variants +0x1c, flag +0x20), the row count at exe+0x50a5d0, room for 64 rows (cwo_catalog.inl, capstone 2026-11-14); the chosen
// row: script native FUN_140213c00 (Ghidra full pass 065) stores it in DAT_14051775c (exe+0x51775c) and sets the session stage
// DAT_140527bc8 = the row's stage field and the lighting variant = rand() * the row's variants >> 15.
// What this does (MODS only: on when CwoDebugList.txt is in the loader's data folder; offline; once per session after the catalog is
// in): the catalog's debug-only rows (other games' stages, test rows, "Map Slot 1", "Map Slot 7") and new rows after the last one are
// given our stage packs - the pack's own name, stage 10 (Map Slot 7), 1 variant. When the chosen catalog row (exe+0x51775c) is one
// of them, the loader points Map Slot 7 at that pack (mx_apply, the same switch the stage lists use) before the stage loads.
// Rows the stage lists, the lobby and the story read (stock stages 1-8, 12-17, 22-26, row 10, Underground 30, Edgar's Dream rows
// 1 / 29) are never touched. Packs whose name says test / demo / fix / bridge and the PD remakes of other games' levels are left out.
static bool ed_online();
static const ULONG_PTR RVA_DBG_ROW = 0x51775c;           // (the split-screen / script route's chosen row; not the debug list's)
static const ULONG_PTR RVA_DBG_CURSOR = 0x509b88;       // pointer to the debug list's cursor {row, ?, ?, variant}
static const int DBG_REUSE[] = {9, 11, 18, 19, 20, 21, 27, 28};
static const int DBG_MAX_ROWS = 64;
static int g_dbg_pack[64];                                       // catalog row -> pack index (-1 = not ours)
static bool g_dbg_done, g_dbg_on, g_dbg_checked;
static int g_dbg_last_row = -1;
static char g_dbg_names[64][48];

static bool dbg_skip(const MxStage &m) {
    char low[64];
    strncpy_s(low, m.name, _TRUNCATE);
    for (char *p = low; *p; p++) *p = (char)tolower((unsigned char)*p);
    static const char *bad[] = {"test", "demo", "fix", "bridge", "pd remake"};
    for (const char *b : bad) if (strstr(low, b)) return true;
    return false;
}

static void dbg_list_step() {
    if (g_dbg_done && !g_dbg_on) return;
    __try {
        if (!g_dbg_checked) {
            wchar_t p[MAX_PATH];
            swprintf_s(p, MAX_PATH, L"%sCwoDebugList.txt", g_dir);
            g_dbg_on = GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
            g_dbg_checked = true;
            for (int i = 0; i < 64; i++) g_dbg_pack[i] = -1;
            if (!g_dbg_on) { g_dbg_done = true; return; }
        }
        if (ed_online()) return;
        if (!g_dbg_done) {
            int n = *(volatile int *)(g_base + RVA_STAGE_ROWS_N);
            if (n < 31 || n > DBG_MAX_ROWS || g_mx_count <= 0) return;   // the catalog (or the pack list) is not in yet
            if (g_store_mode && !g_cat_done) return;                    // wait for the late-start catalog check
            // the packs, newest last in mx_list: keep the newest that fit
            int cand[512], nc = 0;
            for (int k = 0; k < g_mx_count && nc < 512; k++) if (!dbg_skip(g_mx[k])) cand[nc++] = k;
            int slots[64], ns = 0;
            for (int r : DBG_REUSE) if (r < n) slots[ns++] = r;
            for (int r = n; r < DBG_MAX_ROWS; r++) slots[ns++] = r;
            int first = nc > ns ? nc - ns : 0;
            int used = 0, newn = n;
            for (int i = first; i < nc && used < ns; i++, used++) {
                int r = slots[used], k = cand[i];
                ULONG_PTR e = g_base + RVA_STAGE_ROWS + 0x28 * (ULONG_PTR)r;
                strncpy_s(g_dbg_names[r], g_mx[k].name, _TRUNCATE);
                for (int q = 0; q < 3; q++) *(const char **)(e + 8 * q) = g_dbg_names[r];
                *(int *)(e + 0x18) = LIST_STAGE;
                *(int *)(e + 0x1c) = 1;
                *(int *)(e + 0x20) = 0;
                g_dbg_pack[r] = k;
                if (r + 1 > newn) newn = r + 1;
            }
            if (newn != n) *(volatile int *)(g_base + RVA_STAGE_ROWS_N) = newn;
            g_dbg_done = true;
            int nre = 0;
            for (int r : DBG_REUSE) if (r < n) nre++;
            logf("debug stage list: %d of our stage packs as catalog rows (%d debug rows reused, rows %d -> %d); %d older packs did not fit",
                 used, used < nre ? used : nre, n, newn, first);
            return;
        }
        // the debug list's cursor (Ghidra full pass 065, FUN_140192780 = the debug Single Play stage list: *(int **)DAT_140509b88 ->
        // [0] the catalog row (Up / Down within the row count), [3] the lighting variant; on A it sets the stage DAT_1403e0304 =
        // the row's stage field). When the cursor moves onto one of our rows, Map Slot 7 takes that pack at once (as the split-screen
        // list does), so the stage the game loads on A is that pack. Only a change of the row acts (a stale value does nothing).
        int *cur = *(int **)(g_base + RVA_DBG_CURSOR);
        if (!cur) return;
        int row = cur[0];
        if (row == g_dbg_last_row) return;
        g_dbg_last_row = row;
        // v5.230.8 (in game 2026-12-01 01:12: Single Play chose Elemental Lab - Map Slot 7 = mx325 - then the loader's own walk
        // through the list put the cursor on row 11 and this switched Map Slot 7 to that row's pack, Five-Story Building): while a
        // SINGLE PLAY / lobby start is walking the lists, the lobby has already put its stage in Map Slot 7 - leave it
        if (g_lob_go && row >= 0 && row < 64 && g_dbg_pack[row] >= 0) {
            logf("debug stage list: row %d - the lobby's stage stays in Map Slot 7 (%s)", row, g_mx_cur >= 0 && g_mx_cur < g_mx_count ? g_mx[g_mx_cur].file : "?");
            return;
        }
        if (row >= 0 && row < 64 && g_dbg_pack[row] >= 0) {
            int k = g_dbg_pack[row];
            if (g_mx_cur != k) mx_apply(k);
            logf("debug stage list: row %d = '%s' (%s) -> Map Slot 7", row, g_mx[k].name, g_mx[k].file);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_dbg_done = true; g_dbg_on = false; logf("debug stage list: fault - left alone"); }
}

// ---- v5.227.1 VIEW STOCK VIEWER BOX (owner 2026-11-29 / 30: "the view stock ... has a better camera that we created for the view
// stock in the mods. I want that to be selectable in the BFR mod ... for multiplayer split screen, multiplayer live, and campaign, and
// it should be [toggleable] by clicking the left thumbstick"; "The view stock in referring to the viewer box in campaign").
// The MODS look (IGT-050 / 051, 2026-10-21): the skill's 3D preview box 560 x 420 at (40, 20) instead of 199 x 150 at (361, 66), the
// description box moved beside it, and preview/prevcam.dat's close-up shots following the projectile (two camera rows: mode 1 -> 2
// and 1 -> 4). Display only, this machine only; online too (the Lab's View Stock is an Edit Arsenal / Lab screen, AGENTS.md
// "Lobby features online" + "Sort by skill type online" scope - it shows the player's own skills).
// Game facts (the installed labostock_en.ssb listing + capstone on the clean 9ba7411b):
//  - labostock's draw export dmain calls the block at 0x3170 every frame: 5.132(x, y, w, h) (FUN_140218150 -> FUN_14016cf30, the
//    preview frame) and menu variables 0-3 = x, y, w, h (2.154) that the 3D preview uses; tools/build_viewstock_box.py turns those
//    eight numbers into loader op 135(k) (k 0 x, 1 y, 2 w, 3 h) and the description window's 2.101 numbers into op 135(4 / 5);
//  - preview/prevcam.dat (16 rows x 32 bytes, u32 mode + 7 floats; small_formats.py) is opened when a preview starts (FUN_140274e10);
//    the follow look = rows 9 and 13 mode 1 -> 2 and 4 (the MODS file, bytes 0x120 / 0x1A0).
// L3 on View Stock (menu id 63, *(*0x140533c58 + 0x105f4)) switches the look at once (box and description); the camera rows take the
// switch at the next preview start; the description box when it is next laid out (the next skill). CwoViewStock.txt keeps the choice ("big 1" = the viewer box, the default).
static volatile LONG g_vs_big = 1, g_vs_loaded;
static const int VS_STOCK[6] = {361, 66, 199, 150, 231, 343}, VS_BIG[6] = {40, 20, 560, 420, 175, 374};

static void vs_load() {
    if (InterlockedExchange(&g_vs_loaded, 1)) return;
    wchar_t p[MAX_PATH]; swprintf_s(p, MAX_PATH, L"%sCwoViewStock.txt", g_dir);
    FILE *f = NULL; char line[64] = "";
    if (cwo_wfopen(&f, p, L"r") == 0 && f) {
        while (fgets(line, sizeof(line), f)) { int v; if (sscanf_s(line, "big %d", &v) == 1) InterlockedExchange(&g_vs_big, v ? 1 : 0); }
        fclose(f);
    }
}
static void vs_save() {
    wchar_t p[MAX_PATH]; swprintf_s(p, MAX_PATH, L"%sCwoViewStock.txt", g_dir);
    FILE *f = NULL;
    if (cwo_wfopen(&f, p, L"w") == 0 && f) { fprintf(f, "# View Stock look (L3 on View Stock switches it): big 1 = the viewer box, big 0 = the game's own\nbig %ld\n", g_vs_big); fclose(f); }
}
static INT64 vs_native(INT64 *args) {                                   // op 135(k)
    vs_load();
    INT64 k = args[1];
    if (k < 0 || k > 5) return 0;
    return g_vs_big ? VS_BIG[k] : VS_STOCK[k];
}
static bool vs_on_view_stock() {
    __try { ULONG_PTR mm = *(ULONG_PTR *)(g_base + 0x533c58); return mm && *(short *)(mm + 0x105f4) == 63; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static void vs_toggle() {                                               // pad loop, View Stock up, not in a match
    vs_load();
    InterlockedExchange(&g_vs_big, g_vs_big ? 0 : 1);
    vs_save();
    set_status(g_vs_big ? "VIEW STOCK: the viewer box (L3: the game's own)" : "VIEW STOCK: the game's own box (L3: the viewer box)");
    logf("view stock: %s", g_vs_big ? "the viewer box" : "the game's own box");
}
// prevcam.dat: the follow-camera copy, made from the player's own file the first time it is needed
static bool vs_prevcam_path(LPCWSTR f, wchar_t *out) {
    if (!f) return false;
    size_t n = wcslen(f);
    if (n < 19 || _wcsicmp(f + n - 19, L"preview\\prevcam.dat")) return false;
    vs_load();
    if (!g_vs_big) {                                                    // the game's own file (the install, not an override)
        wchar_t rel[MAX_PATH];
        if (!sm_relative(f, rel, MAX_PATH)) return false;
        swprintf_s(out, MAX_PATH, L"%s%s", g_install, rel);
        return GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES;
    }
    swprintf_s(out, MAX_PATH, L"%scwo_prevcam_follow.dat", g_dir);
    if (GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES) return true;
    wchar_t rel[MAX_PATH], src[MAX_PATH];
    if (!sm_relative(f, rel, MAX_PATH)) return false;
    swprintf_s(src, MAX_PATH, L"%s%s", g_install, rel);
    HANDLE h = CreateFile2(src, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    unsigned char b[512]; DWORD got = 0;
    BOOL ok = ReadFile(h, b, sizeof(b), &got, NULL);
    CloseHandle(h);
    if (!ok || got != 512) return false;
    if (*(unsigned *)(b + 0x120) == 1) *(unsigned *)(b + 0x120) = 2;   // the close-up rows follow the projectile (IGT-051)
    if (*(unsigned *)(b + 0x1A0) == 1) *(unsigned *)(b + 0x1A0) = 4;
    if (!pf_write(out, b, 512)) return false;
    logf("view stock: the follow-camera prevcam.dat made from the player's own file");
    return true;
}

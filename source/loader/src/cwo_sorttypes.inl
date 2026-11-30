// ---- v5.226.0 SORT BY SKILL TYPE (owner 2026-11-29). Display only: it orders this machine's skill lists, nothing is sent.
// Game facts (Ghidra full pass 065 + capstone on the clean 9ba7411b; tools/build_sort_types.py has the script side):
//  - FUN_140172a80(Lab, list, count, which) sorts the Lab's skill lists in place (selection sort over shorts): keys = Lab +0x4a7c /
//    +0x4a80 / +0x4a84 (0 = none, 1 School, 2 Cost, 3 Strength, 4 Uses, 5 Range, 6 ID, 7 Rarity, 8 Amount, 9 Favorite), ID as the
//    last tie-break; count < 0 = all six lists (Lab +0x138c + 0x7d4 k, their counts at Lab +5000 + 0x7d4 k); a key of 10 or more
//    has no case in its switch (the compared value would be stale). Called by 5.23 (FUN_140216ac0, the SORT window's choice),
//    FUN_1401596c0 (after an edit) and FUN_140170e40 (a list opens). Prologue: 4 moves (20 bytes, no relative addressing).
//  - skill record (*0x1404bdc50 + 0x90 id): +0x00 text row (rows *0x1404bdc48, 12 bytes {9001, name - entry, description -
//    entry}), +0x4C ground / air rule (FUN_14024fce0: 0 ground states 0 / 1 / 8, 1 only the air states 5 / 7, 2 and 3 both),
//    +0x4E button effect (retain / lock), +0x52 family (0 Attack, 1 Erase, 2 Defense, 3 Movement, 4 Status, 5 Environment,
//    6 Copy), +0x7A attack kind (1 bomb, 2 from the sky, 5 crawler, 6 laser, 8 trap / mine / gas, 12 sword, 13 melee,
//    17 ricochet laser, 20 rain); the game's own text tags ([Crawl], [Rain], [Fall], [Arc], [Parabola], [Barrier], [Shelter])
//    and phrases ("Penetrates obstacles", "Pierce effect", "Retain", "Scrambles", "Ricochet").
// What this does: keys 10-31 are the types below. The wrapper hands the game's sort only the game's keys (ours as 0 = none), then
// moves the skills of each chosen type to the front of every list, keeping the game's order inside (the 1st key wins, then the
// 2nd, the 3rd). Op 134 gives the SORT window the type's name.
static const char *AS_NAMES[] = {"Attack", "Erase", "Defense", "Movement", "Status", "Environment", "Penetrate", "Pierce",
                                 "Crawl", "Mine / Trap", "Ricochet", "Rain", "Fall", "Air Only", "Air Usable", "Retain",
                                 "Scramble", "Laser", "Parabola", "Melee", "Barrier", "Copy"};
static const int AS_FIRST = 10, AS_N = (int)(sizeof(AS_NAMES) / sizeof(*AS_NAMES));   // keys 10 .. 31 (build_sort_types.py LAST)
static const ULONG_PTR AS_SORT_RVA = 0x172a80;
static const unsigned char AS_PROLOGUE[20] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x44, 0x89, 0x4c, 0x24, 0x20,
                                              0x44, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10};
typedef void(__fastcall *PFN_AS_SORT)(ULONG_PTR lab, short *list, int count, int which);
static PFN_AS_SORT g_as_orig;
static int g_as_state;                                            // 1 placed, -1 refused
static volatile LONG g_as_logged;

static INT64 as_native(INT64 *args) {                             // op 134(v): the SORT window's row text for key v
    INT64 v = args[1];
    if (v >= AS_FIRST && v < AS_FIRST + AS_N) return (INT64)(ULONG_PTR)AS_NAMES[v - AS_FIRST];
    return (INT64)(ULONG_PTR)"?";
}

static bool as_has(const char *d, const char *w) {               // case-blind phrase search in a description
    if (!d || !w) return false;
    size_t n = strlen(w);
    for (; *d; d++) if (!_strnicmp(d, w, n)) return true;
    return false;
}
static const char *as_desc(const char *recs, const char *rows, int id) {
    short row = *(const short *)(recs + 0x90 * (ULONG_PTR)id);
    if (row < 0 || !rows) return "";
    const char *e = rows + 12 * (ULONG_PTR)row;
    int off = *(const int *)(e + 8);
    if (off == 0 || off < -0x200000 || off > 0x200000) return "";
    return e + off;
}
static bool as_match(int id, int key, const char *recs, const char *rows, int nrec) {
    if (id <= 0 || id >= nrec) return false;
    const char *r = recs + 0x90 * (ULONG_PTR)id;
    short fam = *(const short *)(r + 0x52), kind = *(const short *)(r + 0x7A), air = *(const short *)(r + 0x4C);
    bool atk = fam == 0;
    const char *d = as_desc(recs, rows, id);
    switch (key - AS_FIRST) {
    case 0: return fam == 0;
    case 1: return fam == 1;
    case 2: return fam == 2;
    case 3: return fam == 3;
    case 4: return fam == 4;
    case 5: return fam == 5;
    case 6: return as_has(d, "Penetrates");
    case 7: return as_has(d, "Pierce effect") || (as_has(d, "Pierce") && !as_has(d, "Anti-Pierce"));
    case 8: return (atk && kind == 5) || as_has(d, "[Crawl]");
    case 9: return (atk && kind == 8) || as_has(d, "Mine");
    case 10: return (atk && kind == 17) || as_has(d, "Ricochet") || as_has(d, "Bounce");
    case 11: return (atk && kind == 20) || as_has(d, "[Rain]");
    case 12: return (atk && kind == 2) || as_has(d, "[Fall]");
    case 13: return air == 1;
    case 14: return air >= 1 && air <= 3;
    case 15: return as_has(d, "Retain") || *(const short *)(r + 0x4E) == 1;
    case 16: return as_has(d, "Scrambl");
    case 17: return (atk && (kind == 6 || kind == 17)) || as_has(d, "[Arc]") || as_has(d, "Laser");
    case 18: return (atk && kind == 1) || as_has(d, "[Parabola]");
    case 19: return atk && (kind == 12 || kind == 13);
    case 20: return fam == 2 && (as_has(d, "[Barrier]") || as_has(d, "[Shelter]") || as_has(d, "Wall"));
    case 21: return fam == 6;
    }
    return false;
}

static void as_front(short *list, int n, int key, const char *recs, const char *rows, int nrec) {   // stable: the type first
    if (!list || n < 2 || n > 1100) return;
    static short tmp[1100];
    int k = 0;
    for (int i = 0; i < n; i++) if (as_match(list[i], key, recs, rows, nrec)) tmp[k++] = list[i];
    for (int i = 0; i < n; i++) if (!as_match(list[i], key, recs, rows, nrec)) tmp[k++] = list[i];
    memcpy(list, tmp, (size_t)n * 2);
}

static void __fastcall as_sort(ULONG_PTR lab, short *list, int count, int which) {   // game thread (the detour)
    int *keys = (int *)(lab + 0x4a7c);
    int k[3] = {0, 0, 0};
    bool ours = false;
    __try {
        for (int i = 0; i < 3; i++) { k[i] = keys[i]; if (k[i] >= AS_FIRST && k[i] < AS_FIRST + AS_N) ours = true; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { ours = false; }
    if (!ours) { g_as_orig(lab, list, count, which); return; }
    for (int i = 0; i < 3; i++) if (k[i] >= AS_FIRST) keys[i] = 0;   // the game's sort with its own keys only
    g_as_orig(lab, list, count, which);
    for (int i = 0; i < 3; i++) keys[i] = k[i];
    __try {
        const char *recs = *(const char **)(g_base + 0x4bdc50), *rows = *(const char **)(g_base + 0x4bdc48);
        int nrec = *(int *)(*(char **)(g_base + 0x4bdc40) + 4);
        if (!recs || nrec <= 0) return;
        for (int i = 2; i >= 0; i--) {                            // the last chosen first: the 1st key ends up on top
            if (k[i] < AS_FIRST || k[i] >= AS_FIRST + AS_N) continue;
            if (count < 0) {
                for (int j = 0; j < 6; j++)
                    as_front((short *)(lab + 0x138c + 0x7d4 * (ULONG_PTR)j), *(int *)(lab + 5000 + 0x7d4 * (ULONG_PTR)j), k[i], recs, rows, nrec);
            } else as_front(list, count, k[i], recs, rows, nrec);
        }
        if (InterlockedIncrement(&g_as_logged) <= 20)
            logf("sort types: keys %d / %d / %d - %s%s%s first", k[0], k[1], k[2],
                 k[0] >= AS_FIRST ? AS_NAMES[k[0] - AS_FIRST] : "-", k[1] >= AS_FIRST ? ", then " : "",
                 k[1] >= AS_FIRST ? AS_NAMES[k[1] - AS_FIRST] : "");
    } __except (EXCEPTION_EXECUTE_HANDLER) { logf("sort types: fault - the game's own order kept"); }
}

static void as_install() {                                        // DllMain: before any game code runs (all or nothing)
    unsigned char *site = (unsigned char *)(g_base + AS_SORT_RVA);
    if (memcmp(site, AS_PROLOGUE, sizeof(AS_PROLOGUE))) { g_as_state = -1; logf("sort types: the sort is not the expected code - not placed"); return; }
    unsigned char *tr = (unsigned char *)VirtualAlloc(NULL, 0x100, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) { g_as_state = -1; return; }
    memcpy(tr, AS_PROLOGUE, sizeof(AS_PROLOGUE));                // the 4 moves, then jmp [rip] -> the sort's 5th instruction
    unsigned char jb[14] = {0xFF, 0x25, 0, 0, 0, 0};
    ULONG_PTR back = (ULONG_PTR)site + sizeof(AS_PROLOGUE), fn = (ULONG_PTR)&as_sort;
    memcpy(jb + 6, &back, 8);
    memcpy(tr + sizeof(AS_PROLOGUE), jb, 14);
    g_as_orig = (PFN_AS_SORT)tr;
    unsigned char j[14] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(j + 6, &fn, 8);
    DWORD old;
    if (!VirtualProtect(site, sizeof(j), PAGE_EXECUTE_READWRITE, &old)) { g_as_state = -1; return; }
    memcpy(site, j, sizeof(j));
    VirtualProtect(site, sizeof(j), old, &old);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    g_as_state = 1;
    logf("sort types: the Lab's skill sort calls the loader first (%d types, keys %d-%d, SORT window op 134)", AS_N, AS_FIRST, AS_FIRST + AS_N - 1);
}

static int as_self_test() {                                       // stand-in records + text rows: the type moves to the front, stable
    static char recs[0x90 * 8], rows[12 * 8 + 256];
    memset(recs, 0, sizeof(recs)); memset(rows, 0, sizeof(rows));
    const char *descs[8] = {"", "[Crawl] Add: Pierce effect", "Explodes on impact.", "[Rain] Penetrates obstacles.", "[Crawl] ", "", "", ""};
    char *pool = rows + 12 * 8;
    int at = 0;
    for (int i = 0; i < 8; i++) {
        *(short *)(recs + 0x90 * i) = (short)i;
        char *e = rows + 12 * i;
        *(int *)e = 9001;
        strcpy_s(pool + at, 256 - at, descs[i]);
        *(int *)(e + 8) = (int)((pool + at) - e);
        at += (int)strlen(descs[i]) + 1;
    }
    *(short *)(recs + 0x90 * 5 + 0x52) = 1;                      // 5 = an Erase skill
    *(short *)(recs + 0x90 * 6 + 0x7A) = 5;                      // 6 = an attack of kind 5 (crawler) without the tag
    *(short *)(recs + 0x90 * 7 + 0x4C) = 1;                      // 7 = air only
    short list[7] = {1, 2, 3, 4, 5, 6, 7};
    as_front(list, 7, AS_FIRST + 8, recs, rows, 8);              // Crawl: 1, 4, 6 first, the rest in order
    bool crawl = list[0] == 1 && list[1] == 4 && list[2] == 6 && list[3] == 2 && list[4] == 3 && list[5] == 5 && list[6] == 7;
    short l2[7] = {1, 2, 3, 4, 5, 6, 7};
    as_front(l2, 7, AS_FIRST + 6, recs, rows, 8);                // Penetrate: 3 first
    bool pen = l2[0] == 3 && l2[1] == 1;
    bool erase = as_match(5, AS_FIRST + 1, recs, rows, 8) && !as_match(1, AS_FIRST + 1, recs, rows, 8);
    bool air = as_match(7, AS_FIRST + 13, recs, rows, 8) && !as_match(6, AS_FIRST + 13, recs, rows, 8);
    bool pierce = as_match(1, AS_FIRST + 7, recs, rows, 8) && !as_match(2, AS_FIRST + 7, recs, rows, 8);
    INT64 a[2] = {134, AS_FIRST + 9};
    bool name = !strcmp((const char *)(ULONG_PTR)as_native(a), "Mine / Trap");
    bool ok = crawl && pen && erase && air && pierce && name && AS_FIRST + AS_N - 1 == 31;
    logf("self-test: sort types crawl %s, penetrate %s, erase %s, air %s, pierce %s, names %s", crawl ? "ok" : "FAILED", pen ? "ok" : "FAILED",
         erase ? "ok" : "FAILED", air ? "ok" : "FAILED", pierce ? "ok" : "FAILED", name ? "ok" : "FAILED");
    return ok ? 1 : -71;
}

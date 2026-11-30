// ---- v5.212 PLAYER 2's HUD OFF (owner 2026-11-26). Independently authored. The pause row 'HUD: PLAYER 2 OFF' (g_ph_mode == 1, cwo_loader.cpp hud_draw) could not work by
// skipping a whole HUD draw: the game draws both players' HUD in one call (log 2026-11-26: "drew the HUD 1 time(s)").
// Game facts (Ghidra pass 065 + capstone, 2026-11-27): the HUD draw FUN_140150c30 ends with a loop over the player panels:
// FUN_140153a10(hud, idx) sets up pass idx, then FUN_140151840 / FUN_140151f90 / FUN_140155040 (hud, + a stack argument) and
// FUN_140155160(hud, idx, ...) draw it; split screen = hud +0x2a0 != 0, where idx 1 = player 2's half. Each of the five is
// called ONLY from FUN_140150c30, by a 5-byte call at exe +1514d0 / +15151b / +15153a / +151542 / +151563.
// What this does: those five calls go through the loader (call targets moved to near stubs, refused unless every site holds the
// exact stock call); with PLAYER 2 OFF in split screen, pass 1's five draws are skipped; everything else as the game does it.
// Offline only (off in Xbox Live sessions). UNTESTED in game.
typedef void(__fastcall *PFN_P2)(void *, void *, void *, void *, void *, void *, void *, void *);
struct P2Site { ULONG_PTR rva, target; };
static const P2Site P2_SITES[5] = {{0x1514d0, 0x153a10}, {0x15151b, 0x151840}, {0x15153a, 0x151f90}, {0x151542, 0x155040},
                                   {0x151563, 0x155160}};
static PFN_P2 g_p2_orig[5];
static volatile LONG g_p2_pass = -1;
static int g_p2_state;                                          // 1 on, -1 refused
static bool ed_online();
static ULONG_PTR sixf2_near_alloc(SIZE_T n, DWORD prot);         // cwo_sixf2.inl

static bool p2_skip(void *hud) {
    if (g_ph_mode != 1 || g_p2_pass != 1 || ed_online()) return false;
    __try { return *(int *)((char *)hud + 0x2a0) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
#define P2_WRAP(k) static void __fastcall p2_w##k(void *a, void *b, void *c, void *d, void *e, void *f, void *g, void *h) { \
    if (k == 0) InterlockedExchange(&g_p2_pass, (LONG)(ULONG_PTR)b & 0xff);                                              \
    if (p2_skip(a)) return;                                                                                              \
    g_p2_orig[k](a, b, c, d, e, f, g, h); }
P2_WRAP(0) P2_WRAP(1) P2_WRAP(2) P2_WRAP(3) P2_WRAP(4)
static void *const P2_FN[5] = {(void *)p2_w0, (void *)p2_w1, (void *)p2_w2, (void *)p2_w3, (void *)p2_w4};

static void p2_install() {
    for (int k = 0; k < 5; k++) {
        const unsigned char *s = (const unsigned char *)(g_base + P2_SITES[k].rva);
        int rel = *(const int *)(s + 1);
        if (s[0] != 0xE8 || g_base + P2_SITES[k].rva + 5 + rel != g_base + P2_SITES[k].target) {
            g_p2_state = -1;
            logf("player 2 HUD: call %d at exe+%llx is not the stock call - PLAYER 2 OFF stays unavailable", k, (unsigned long long)P2_SITES[k].rva);
            return;
        }
    }
    ULONG_PTR stub = sixf2_near_alloc(0x100, PAGE_EXECUTE_READWRITE);
    if (!stub) { g_p2_state = -1; logf("player 2 HUD: no memory within reach for the stubs"); return; }
    for (int k = 0; k < 5; k++) {
        unsigned char *st = (unsigned char *)(stub + 0x20 * k);  // mov rax, imm64 ; jmp rax
        st[0] = 0x48; st[1] = 0xB8; memcpy(st + 2, &P2_FN[k], 8); st[10] = 0xFF; st[11] = 0xE0;
        g_p2_orig[k] = (PFN_P2)(g_base + P2_SITES[k].target);
    }
    for (int k = 0; k < 5; k++) {
        ULONG_PTR site = g_base + P2_SITES[k].rva;
        long long d = (long long)(stub + 0x20 * k) - (long long)(site + 5);
        if (d < INT_MIN || d > INT_MAX) { g_p2_state = -1; logf("player 2 HUD: stub out of reach"); return; }
    }
    for (int k = 0; k < 5; k++) {
        ULONG_PTR site = g_base + P2_SITES[k].rva;
        int rel = (int)((long long)(stub + 0x20 * k) - (long long)(site + 5));
        DWORD old;
        if (!VirtualProtect((void *)(site + 1), 4, PAGE_EXECUTE_READWRITE, &old)) { g_p2_state = -1; return; }
        memcpy((void *)(site + 1), &rel, 4);
        VirtualProtect((void *)(site + 1), 4, old, &old);
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    g_p2_state = 1;
    logf("player 2 HUD: the HUD's five panel calls go through the loader (PLAYER 2 OFF skips split screen's pass 1)");
}

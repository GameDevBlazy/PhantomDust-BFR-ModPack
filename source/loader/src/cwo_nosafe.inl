// ---- v5.227.0 NO SAFE GROUND, an Environment skill (owner 2026-11-30). MODS first, offline (a skill made with the Skill Creator: online
// it plays as an Aura Particle). The skill itself is CwoNewSkills.txt 482 (from Unison 332: Environment, type 0, value 0 = no effect
// of its own); this module gives it its effect.
// Game facts (Ghidra full pass 065 + capstone, clean 9ba7411b, 2026-11-30):
//  - FUN_14026f870 (the hit applier; FUN_14026f530 first) decides whether a landed hit counts: a fighter target (+0x10 == 0) in a
//    knocked state (+0x12F04 15 / 17 / 18) is hit only once per knock (+0x12E88, set after) and only by a skill whose hit
//    conditions FUN_14026f500(skill) carry bit 2 (target +0x12E74 == 0: on the ground) or bit 4 (+0x12E74 != 0: in the air);
//    otherwise bit 1 (standing) - or bit 8 while target +0x63F4 != 0. Pursuit (attack kind 14) has its own rule (only in the air);
//    attack kind 4 (area at the locked target) skips the test. Life < 1 (a KO'd fighter) is never hit.
//  - FUN_14026f500(skill): attack family (+0x52 == 0) -> the record's +0x78 (0 = 1, standing only), other families -> all bits.
//    The game's 374 skills: 240 attack skills 0, Backdraft Bullet 6, Gravity Press / Geyser Impact 7. Its only caller is
//    FUN_14026f870 (two calls). 0x2d bytes, no stack frame.
//  - the current environment skill = *0x1404BBED8 while the match state *0x1404BC950 == 6 (cwo_stagefx.inl env_watch).
// What this does: FUN_14026f500 jumps to the loader (refused unless its bytes are the stock ones); while the environment is No Safe
// Ground (offline), every attack skill's conditions get bits 1 | 2 | 4 - standing, knocked down on the ground and in the air, as
// Gravity Press has them; the one-hit-per-knock rule stays the game's. Otherwise the game's own value is returned unchanged.
static const ULONG_PTR NSG_RVA = 0x26f500;
static const unsigned char NSG_STOCK[14] = {0x48, 0x63, 0xc1, 0x48, 0x8d, 0x0c, 0xc0, 0x48, 0x8b, 0x05, 0x42, 0xe7, 0x24, 0x00};
static int g_nsg_skill = 482, g_nsg_state;
static volatile LONG g_nsg_logged;

static bool nsg_env_on() {
    __try { return *(int *)(g_base + 0x4bc950) == 6 && *(int *)(g_base + 0x4bbed8) == g_nsg_skill && g_nsg_skill > 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

static unsigned long long nsg_bits_of(const char *rec, bool env) {   // the game's rule, then the environment's
    if (*(const short *)(rec + 0x52) != 0) return 0xffffffffull;
    unsigned long long v = *(const unsigned short *)(rec + 0x78);
    if (!v) v = 1;
    if (env) v |= 7;
    return v;
}

static unsigned long long __fastcall nsg_hit_bits(int skill) {       // game thread: replaces FUN_14026f500
    const char *recs = *(const char **)(g_base + 0x4bdc50);
    const char *rec = recs + 0x90 * (LONG_PTR)skill;
    bool env = !ed_online() && nsg_env_on();
    unsigned long long v = nsg_bits_of(rec, env);
    if (env && InterlockedIncrement(&g_nsg_logged) <= 10)
        logf("No Safe Ground: skill %d hits standing, knocked-down and airborne fighters (bits %llx)", skill, v);
    return v;
}

static void nsg_install() {                                          // DllMain: before any game code runs (all or nothing)
    unsigned char *site = (unsigned char *)(g_base + NSG_RVA);
    if (memcmp(site, NSG_STOCK, sizeof(NSG_STOCK))) { g_nsg_state = -1; logf("No Safe Ground: the hit-condition code is not the expected one - not placed"); return; }
    unsigned char j[14] = {0xFF, 0x25, 0, 0, 0, 0};
    ULONG_PTR fn = (ULONG_PTR)&nsg_hit_bits;
    memcpy(j + 6, &fn, 8);
    DWORD old;
    if (!VirtualProtect(site, sizeof(j), PAGE_EXECUTE_READWRITE, &old)) { g_nsg_state = -1; return; }
    memcpy(site, j, sizeof(j));
    VirtualProtect(site, sizeof(j), old, &old);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    g_nsg_state = 1;
    logf("No Safe Ground: hit conditions through the loader (environment skill %d)", g_nsg_skill);
}

static int nsg_self_test() {                                         // the game's rule kept, the environment adds bits 2 and 4
    char r[0x90] = {};
    bool ok = nsg_bits_of(r, false) == 1 && nsg_bits_of(r, true) == 7;
    *(unsigned short *)(r + 0x78) = 6;                              // Backdraft Bullet: knocked down / air only
    ok = ok && nsg_bits_of(r, false) == 6 && nsg_bits_of(r, true) == 7;
    *(short *)(r + 0x52) = 5;                                       // not an attack: every condition, as the game
    ok = ok && nsg_bits_of(r, false) == 0xffffffffull && nsg_bits_of(r, true) == 0xffffffffull;
    logf("self-test: No Safe Ground hit bits %s", ok ? "ok" : "FAILED");
    return ok ? 1 : -72;
}

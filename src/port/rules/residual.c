// The damage of poison, burns and Leech Seed after a move (Battle_ApplyResidualEffects and the two presentations of it).
// What waits for the end of a turn is in turn_end.c.
#include "flow.h"

#define POISONED_OR_BURNED (STATUS_POISON | STATUS_BURN)

static s32 sSeedShown;

s32 PortRule_SeedShare(s32 max_hp) {
    s32 share = max_hp >> (RULE_IS(SEED_FRACTION, 1_8_OF_MAXIMUM_HP) ? 3 : 4);

    return (share == 0 && !RULE_IS(PSN_MIN_RESIDUAL_ZERO, CAN_BE_0)) ? 1 : share;
}

s32 PortRule_SeedUsesToxic(void) {
    return !RULE_IS(SEED_TOXIC_INTERACTION, NO_LEECH_SEED_ALWAYS_DRAINS);
}

// within one action, the seed before the poison
s32 Rules_SeedFirst(const BattleMonRuntime* mon) {
    return !RuleTurn_InStep() && (mon->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) &&
           (mon->pendingStatusCondition & POISONED_OR_BURNED) &&
           RULE_IS(SEED_ROUNDING_AND_ORDER, LEECH_SEED_FIRST_THEN_POISON);
}

void PortRule_PoisonDamage(void) {
    if (!Rules_SeedFirst(sBattleUser)) {
        Battle_ApplyPoisonOrBurnDamage();
    }
}

// The game keeps the HP after poison in statusHp and after the seed in seedHp. Seed first: poison works on seedHp.
void PortRule_SeedDamage(void) {
    u16 current = sBattleUser->currentHp;
    u16 seeded;

    if (!Rules_SeedFirst(sBattleUser)) {
        Battle_ApplyLeechSeedDamage();
        return;
    }
    sBattleUser->seedHp = current != 0xFFFF ? current : sBattleUser->displayHp;
    Battle_ApplyLeechSeedDamage();
    seeded = sBattleUser->seedHp;
    sBattleUser->currentHp = seeded;
    Battle_ApplyPoisonOrBurnDamage();
    sBattleUser->currentHp = current;
    sBattleUser->seedHp = seeded;
    sBattleTarget->statusHp = sBattleTarget->seedHp;
}

// The presentation: whether the poison or burn is shown now, and Leech Seed after it
s32 PortRule_PoisonIsShown(BattleMonRuntime* mon) {
    return PortRule_ShowsStatusDamage(mon) && !(Rules_SeedFirst(mon) && !sSeedShown);
}

s32 PortRule_SeedFollowsPoison(BattleMonRuntime* mon) {
    return PortRule_ShowsSeedDamage(mon) && !Rules_SeedFirst(mon);
}

// Leech Seed has been shown: whether the poison or burn comes now
s32 PortRule_PoisonFollowsSeed(BattleMonRuntime* mon) {
    if (!Rules_SeedFirst(mon) || sSeedShown || mon->displayHp == 0) {
        return FALSE;
    }
    sSeedShown = TRUE;
    return TRUE;
}

void Rules_ResidualShowBegins(void) {
    sSeedShown = FALSE;
}

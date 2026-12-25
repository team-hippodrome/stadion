// Stat stages (BattleEffect_RaiseOwnStat, BattleEffect_LowerStat, BattleEffect_ApplyStatBoost for Rage) and what goes
// with them: the cuts of paralysis and burns, and gym badges.
#include "rule_answers.h"

#define STAT_ACCURACY 4 // BattleMonRuntime.statChanges: Attack, Defense, Speed, Special, accuracy, evasion

// Red/Blue: any stat change cuts the Pokémon whose turn it isn't. A stat that was just worked out anew has no cut yet,
// so one's own Agility or Swords Dance removes it.
static s32 ParalysisCutsTheIdle(s32 stat) {
    return (stat >= STAT_ACCURACY)
               ? RULE_IS(STAT_ACCURACY_DROP_RECUTS_STATUS, YES_TO_THE_POKEMON_WHOSE_TURN)
               : RULE_IS(STAT_STAGE_RECALC_REAPPLIES_STATUS_PARALYSIS, AGILITY_REMOVES_IT_STAT_MOVES);
}

static s32 BurnCutsTheIdle(s32 stat) {
    return (stat >= STAT_ACCURACY)
               ? RULE_IS(STAT_ACCURACY_DROP_RECUTS_STATUS, YES_TO_THE_POKEMON_WHOSE_TURN)
               : RULE_IS(STAT_STAGE_RECALC_REAPPLIES_STATUS_BURN, SWORDS_DANCE_REMOVES_IT_STAT_MOVES);
}

// After a stage of a Pokémon changed: whether the Speed cut of its paralysis is made (again)
static s32 ParalysisCutsTheChanged(s32 speed_changed, s32 stat) {
    if (speed_changed) {
        return !RULE_IS(STAT_STAGE_RECALC_REAPPLIES_STATUS_PARALYSIS, ANY_CHANGE_OF_SPEED_REMOVES_IT);
    }
    if (stat >= STAT_ACCURACY) {
        return RULE_IS(STAT_ACCURACY_DROP_RECUTS_STATUS, CHANGED_POKEMON);
    }
    return RULE_IS(STAT_STAGE_RECALC_REAPPLIES_STATUS_PARALYSIS, ANY_CHANGE_REPEATS);
}

// the same for the Attack cut of a burn
static s32 BurnCutsTheChanged(s32 attack_changed, s32 stat) {
    if (attack_changed) {
        return !RULE_IS(STAT_STAGE_RECALC_REAPPLIES_STATUS_BURN, ANY_CHANGE_OF_ATTACK_REMOVES_IT);
    }
    if (stat >= STAT_ACCURACY) {
        return RULE_IS(STAT_ACCURACY_DROP_RECUTS_STATUS, CHANGED_POKEMON);
    }
    return RULE_IS(STAT_STAGE_RECALC_REAPPLIES_STATUS_BURN, ANY_CHANGE_REPEATS);
}

// a stat was lowered by the other side
s32 PortRule_DropRepeatsParalysisCut(s32 speed_changed, s32 stat) {
    return ParalysisCutsTheChanged(speed_changed, stat) || ParalysisCutsTheIdle(stat);
}

s32 PortRule_DropRepeatsBurnCut(s32 attack_changed, s32 stat) {
    return BurnCutsTheChanged(attack_changed, stat) || BurnCutsTheIdle(stat);
}

// a Pokémon raised its own stat. rage: by being hit, on the other side's turn
s32 PortRule_RaiseRepeatsParalysisCut(s32 speed_changed, s32 stat, s32 rage) {
    if (rage && !RULE_IS(RAGE_STAT_RAISE_SIDE_EFFECTS, THE_RAGING_POKEMONS_OWN_CUTS)) {
        return FALSE;
    }
    return !(speed_changed && ParalysisCutsTheIdle(stat)) && ParalysisCutsTheChanged(speed_changed, stat);
}

s32 PortRule_RaiseRepeatsBurnCut(s32 attack_changed, s32 stat, s32 rage) {
    // no side effects: a burn still halves the Attack that Rage has just worked out anew
    if (rage && RULE_IS(RAGE_STAT_RAISE_SIDE_EFFECTS, NONE)) {
        return attack_changed;
    }
    if (rage && !RULE_IS(RAGE_STAT_RAISE_SIDE_EFFECTS, THE_RAGING_POKEMONS_OWN_CUTS)) {
        return FALSE;
    }
    return !(attack_changed && BurnCutsTheIdle(stat)) && BurnCutsTheChanged(attack_changed, stat);
}

static void Boost(u16* stat) {
    s32 value = *stat + (*stat >> 3);

    *stat = value > PortRule_StatLimit() ? PortRule_StatLimit() : value;
}

// The four badges that raise a stat each count as won. Only against the computer, and only for the player.
s32 Rules_BadgesBoost(ActivePokemon* pokemon) {
    ActivePokemon* other = sActivePokemon[pokemon == sActivePokemon[0]];

    return RULE_IS(STAT_BADGE_BOOSTS, YES_1_8_PER_BADGE) && !IsCom(&pokemon->state.runtime) &&
           IsCom(&other->state.runtime);
}

void PortRule_BoostByBadges(ActivePokemon* pokemon) {
    BattleMonRuntime* mon = &pokemon->state.runtime;

    if (!Rules_BadgesBoost(pokemon)) {
        return;
    }
    Boost(&mon->modifiedAttack);
    Boost(&mon->modifiedDefense);
    Boost(&mon->modifiedSpeed);
    Boost(&mon->modifiedSpecial);
}

void PortRule_StatLowered(ActivePokemon* lowered) {
    PortRule_BoostByBadges(lowered);
}

void PortRule_StatRaised(ActivePokemon* raised, ActivePokemon* other, s32 stat, s32 rage) {
    if (rage && !RULE_IS(RAGE_STAT_RAISE_SIDE_EFFECTS, BADGE_BOOSTS_AND_THE_ATTACKERS_STATUS)) {
        return;
    }
    PortRule_BoostByBadges(raised);
    if (ParalysisCutsTheIdle(stat)) {
        ApplyParalysisSpeedCut(other);
    }
    if (BurnCutsTheIdle(stat)) {
        ApplyBurnAttackCut(other);
    }
}

// The stage moved but the stat itself is at 999 or 1 already, so "Nothing happened!": where the stage ends up
s32 PortRule_StageAtStatLimit(s32 stage, s32 stage_before) {
    if (RULE_IS(STAT_STAGE_AT_LIMIT_BEHAVIOUR, REFUSED_BEFORE_ANYTHING_CHANGES)) {
        return stage_before;
    }
    if (RULE_IS(STAT_STAGE_AT_LIMIT_BEHAVIOUR, REFUSED_AT_999_OR_1)) {
        return stage > stage_before ? stage - 1 : stage + 1;
    }
    return stage;
}

// the computer's stat drops, side effects included, fail in 64 of 256 cases before anything else is looked at
s32 PortRule_ComStatDropFails(BattleMonRuntime* user) {
    return RULE_IS(SM_LEER_GROWL_ACCURACY_NPC, YES_FOR_THE_COM_AND_WILD) && IsCom(user) && Battle_Random() < 64;
}

// a paralyzed or burned Pokémon enters without its cut
s32 PortRule_EntersUncut(ActivePokemon* pokemon) {
    return RULE_IS(STAT_AI_SWITCHIN_NO_STATUS_CUT, COM_POKEMON_ENTER_AT_FULL_SPEED) && IsCom(&pokemon->state.runtime);
}

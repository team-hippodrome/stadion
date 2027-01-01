// The computer opponent that scores by scripts: every move starts at 100, three scripts add and take away points, and
// it takes one of the moves with the most (pokefirered data/battle_ai_scripts.s; the scripts of leaders, the Elite Four
// and tournament trainers, which every trainer here has). Its errors are kept: some checks of what the player's Pokémon
// knows always give the same answer, so that moves which charge up always lose points.
//
// Switches and replacements are those of battle_ai_switch_items.c. Trainers' items are not imitated.
#include "com.h"

extern s32 BattleAI_PredictPlainDamage(BattleMonRuntime* arg0, BattleMonRuntime* arg1, s32 move);

enum { ATK, DEF, SPE, SPA, ACC, EVA, SPD };
#define NO_STAGE 7

// the effectiveness of a move type, times ten
static s32 Matchup(s32 type, const BattleMonRuntime* target) {
    const TypeEffectivenessEntry* row;
    s32 total = 10;

    for (row = (const TypeEffectivenessEntry*) PortRule_TypeChart(); row->attackType != 0xFF; row++) {
        if (row->attackType == type && (row->defenseType == target->types[0] || row->defenseType == target->types[1])) {
            total = total * row->multiplier / 10;
        }
    }
    return total;
}

static s32 IsSuperEffective(s32 move, const BattleMonRuntime* target) {
    return move != 0 && move < STRUGGLE && gMoveData[move - 1].power != 0 &&
           Matchup(gMoveData[move - 1].type, target) > 10;
}

static s32 HasType(const BattleMonRuntime* mon, s32 type) {
    return mon->types[0] == type || mon->types[1] == type;
}

static s32 IsPhysicalType(s32 type) {
    return type < FIRE;
}

static s32 HasPhysicalType(const BattleMonRuntime* mon) {
    return IsPhysicalType(mon->types[0]) || IsPhysicalType(mon->types[1]);
}

static s32 HasSpecialType(const BattleMonRuntime* mon) {
    return !IsPhysicalType(mon->types[0]) || !IsPhysicalType(mon->types[1]);
}

static s32 Stage(const BattleMonRuntime* mon, s32 stat) {
    return mon->statChanges[stat == SPD && !Rules_SpecialIsSplit() ? SPA : stat] - NO_STAGE;
}

static s32 HpPercent(const BattleMonRuntime* mon) {
    return mon->maxHp != 0 ? 100 * mon->displayHp / mon->maxHp : 0;
}

static s32 Chance(s32 of_256) {
    return Com_Random(255) < of_256;
}

// a teammate that could come in
static s32 IsReady(s32 slot) {
    return slot != Com_Slot(US) && Com_Party(US, slot) != NULL && Com_Party(US, slot)->hp != 0;
}

// ---- moves ----

typedef struct Thought {
    const BattleMonRuntime *own, *foe;
    s32 foe_is_faster;
    s32 last;      // the move the foe used last, 0: none
    s32 damage[4]; // what each move is expected to do; 0 for those the scripts do not compare
} Thought;

static s32 LastPower(const Thought* t) {
    return t->last != 0 ? gMoveData[t->last - 1].power : 0;
}

static s32 LastIsPhysical(const Thought* t) {
    return IsPhysicalType(gMoveData[t->last - 1].type);
}

static s32 IsStatDown(s32 effect) {
    return (effect >= EFFECT_ATTACK_DOWN1 && effect <= EFFECT_EVASION_DOWN1) ||
           (effect >= EFFECT_ATTACK_DOWN2 && effect <= EFFECT_EVASION_DOWN2);
}

// the stat that a move of the user's or the target's raises or lowers, or NONE
static s32 ChangedStat(s32 move) {
    s32 effect = gMoveData[move - 1].effect;

    if (move == AMNESIA) {
        return SPD;
    }
    if (effect >= EFFECT_ATTACK_UP1 && effect <= EFFECT_EVASION_UP1) {
        return effect - EFFECT_ATTACK_UP1;
    }
    if (effect >= EFFECT_ATTACK_UP2 && effect <= EFFECT_EVASION_UP2) {
        return effect - EFFECT_ATTACK_UP2;
    }
    if (effect >= EFFECT_ATTACK_DOWN1 && effect <= EFFECT_EVASION_DOWN1) {
        return effect - EFFECT_ATTACK_DOWN1;
    }
    if (effect >= EFFECT_ATTACK_DOWN2 && effect <= EFFECT_EVASION_DOWN2) {
        return effect - EFFECT_ATTACK_DOWN2;
    }
    return NONE;
}

// moves with a drawback or a delay, whose power the scripts do not count
static s32 HasDrawback(s32 move) {
    s32 effect = gMoveData[move - 1].effect;

    return effect == EFFECT_EXPLODE || effect == EFFECT_DREAM_EATER || effect == EFFECT_HYPER_BEAM ||
           (effect == EFFECT_CHARGE && move != DIG);
}

static s32 HasFixedDamage(s32 move) {
    s32 effect = gMoveData[move - 1].effect;

    return effect == EFFECT_SPECIAL_DAMAGE || effect == EFFECT_SUPER_FANG || effect == EFFECT_OHKO || move == COUNTER;
}

static s32 PowerCounts(s32 move) {
    return gMoveData[move - 1].power > 1 && !HasFixedDamage(move);
}

// the first script: moves that would do nothing
static s32 BadMove(const Thought* t, s32 move) {
    const BattleMonRuntime *own = t->own, *foe = t->foe;
    const MoveData* data = &gMoveData[move - 1];
    s32 immune = Matchup(data->type, foe) == 0;
    s32 stat = ChangedStat(move), i;

    if (PowerCounts(move) && !HasDrawback(move) && immune) {
        return -10;
    }
    if (stat != NONE) {
        return IsStatDown(data->effect) ? (Stage(foe, stat) == -6 ? -10 : 0) : (Stage(own, stat) == 6 ? -10 : 0);
    }
    switch (data->effect) {
        case EFFECT_SLEEP:
            return foe->pendingStatusCondition != 0 ? -10 : 0;
        case EFFECT_EXPLODE:
            if (immune) {
                return -10;
            }
            return Com_Living(US) > 1 ? 0 : Com_Living(FOE) > 1 ? -10 : -1;
        case EFFECT_DREAM_EATER:
            return !(foe->pendingStatusCondition & STATUS_SLEEP_MASK) ? -8 : immune ? -10 : 0;
        case EFFECT_HAZE:
            for (i = ATK; i <= SPD; i++) {
                if (Stage(own, i) < 0 || Stage(foe, i) > 0) {
                    return 0;
                }
            }
            return -10;
        case EFFECT_SWITCH_AND_TELEPORT:
            return move == TELEPORT || Com_Living(FOE) <= 1 ? -10 : 0;
        case EFFECT_POISON:
            return HasType(foe, STEEL) || HasType(foe, POISON) || foe->pendingStatusCondition != 0 ? -10 : 0;
        case EFFECT_PARALYZE:
            return immune || foe->pendingStatusCondition != 0 ? -10 : 0;
        case EFFECT_LIGHT_SCREEN:
            return (own->uniqueStatusFlags & UNIQUE_STATUS_LIGHT_SCREEN) ? -8 : 0;
        case EFFECT_REFLECT:
            return (own->uniqueStatusFlags & UNIQUE_STATUS_REFLECT) ? -8 : 0;
        case EFFECT_MIST:
            return (own->volatileStatusFlags & VOLATILE_STATUS_MIST) ? -8 : 0;
        case EFFECT_FOCUS_ENERGY:
            return (own->volatileStatusFlags & VOLATILE_STATUS_FOCUS_ENERGY) ? -10 : 0;
        case EFFECT_OHKO:
            return immune || own->level < foe->level ? -10 : 0;
        case EFFECT_CONFUSION:
            return (foe->immobilizedReason & IMMOBILIZED_CONFUSED) ? -5 : 0;
        case EFFECT_SUBSTITUTE:
            return (own->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) ? -8 : HpPercent(own) < 26 ? -10 : 0;
        case EFFECT_LEECH_SEED:
            return (foe->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) || HasType(foe, GRASS) ? -10 : 0;
        case EFFECT_DISABLE:
            return foe->disabledMove != 0 ? -8 : 0;
        case EFFECT_HYPER_BEAM:
        case EFFECT_SUPER_FANG:
        case EFFECT_BIDE:
            return immune ? -10 : 0;
        case EFFECT_CHARGE:
            return immune && (move == RAZOR_WIND || move == SKULL_BASH) ? -10 : 0;
        case EFFECT_SPECIAL_DAMAGE:
            return immune && move != DRAGON_RAGE ? -10 : 0;
    }
    return immune && move == COUNTER ? -10 : 0;
}

// raising the user's own stat
static s32 StatUpValue(const Thought* t, s32 stat) {
    s32 hp = HpPercent(t->own), score = 0;

    if (stat == SPE) {
        return !t->foe_is_faster ? -3 : Chance(70) ? 0 : 3;
    }
    if (stat == EVA) {
        if (hp >= 90 && !Chance(100)) {
            score += 3;
        }
        if (Stage(t->own, EVA) >= 3 && !Chance(128)) {
            score--;
        }
        if ((t->foe->uniqueStatusFlags & UNIQUE_STATUS_TOXIC) && (hp > 50 || !Chance(80)) && !Chance(50)) {
            score += 3;
        }
        if ((t->foe->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) && !Chance(70)) {
            score += 3;
        }
        if (hp <= 70 && Stage(t->own, EVA) != 0 && (hp < 40 || HpPercent(t->foe) < 40 || !Chance(70))) {
            score -= 2;
        }
        return score;
    }
    if (Stage(t->own, stat) >= 3) {
        score -= !Chance(100);
    } else if (hp == 100 && !Chance(128)) {
        score += 2;
    }
    if (stat == ATK || stat == SPA) {
        if (hp <= 70 && (hp < 40 || !Chance(stat == ATK ? 40 : 70))) {
            score -= 2;
        }
        return score;
    }
    // the defences: against the kind of attack the foe used last
    if (hp >= 70 && Chance(200)) {
        return score;
    }
    if (hp >= 40) {
        if (LastPower(t) == 0) {
            return Chance(60) ? score : score - 2;
        }
        if (LastIsPhysical(t) == (stat == DEF) && (Chance(60) || Chance(60))) {
            return score;
        }
    }
    return score - 2;
}

// lowering the foe's
static s32 StatDownValue(const Thought* t, s32 stat) {
    static const u8 kPhysical[] = { NORMAL, FIGHTING, GROUND, ROCK, BUG, STEEL }; // the script's list, not all
    s32 own_hp = HpPercent(t->own), foe_hp = HpPercent(t->foe), score = 0, i;

    if (stat == SPE) {
        return !t->foe_is_faster ? -3 : Chance(70) ? 0 : 2;
    }
    if (stat == ACC) {
        if ((own_hp < 70 || foe_hp <= 70) && !Chance(100)) {
            score--;
        }
        if (Stage(t->own, ACC) <= -2 && !Chance(80)) {
            score -= 2;
        }
        if ((t->foe->uniqueStatusFlags & UNIQUE_STATUS_TOXIC) && !Chance(70)) {
            score += 2;
        }
        if ((t->foe->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) && !Chance(70)) {
            score += 2;
        }
        if (own_hp <= 70 && Stage(t->foe, ACC) != 0 && (own_hp < 40 || foe_hp < 40 || !Chance(70))) {
            score -= 2;
        }
        return score;
    }
    if (stat == ATK || stat == SPA) {
        if (Stage(t->foe, ATK) != 0) { // the script for Sp. Atk looks at Attack here as well
            score -= own_hp > 90 ? 1 : 2;
            if (Stage(t->foe, stat) <= -3 && !Chance(50)) {
                score -= 2;
            }
        }
        if (foe_hp <= 70) {
            score -= 2;
        }
        if (stat == SPA) {
            return HasSpecialType(t->foe) || Chance(50) ? score : score - 2;
        }
        for (i = 0; i < ARRAY_COUNT(kPhysical); i++) {
            if (HasType(t->foe, kPhysical[i])) {
                return score;
            }
        }
        return Chance(50) ? score : score - 2;
    }
    if ((own_hp < 70 || Stage(t->foe, stat) <= -3) && !Chance(50)) {
        score -= 2;
    }
    return foe_hp > 70 ? score : score - 2;
}

static s32 IsWorthMirroring(s32 move) {
    static const u8 kMoves[] = { SLEEP_POWDER, LOVELY_KISS, SPORE,       HYPNOSIS, SING,          SAND_ATTACK,
                                 SMOKESCREEN,  TOXIC,       GUILLOTINE,  HORN_DRILL, FISSURE,     CONFUSE_RAY,
                                 SCREECH,      THUNDER_WAVE, GLARE,      POISONPOWDER, HYPER_BEAM };
    s32 i;

    for (i = 0; i < ARRAY_COUNT(kMoves); i++) {
        if (kMoves[i] == move) {
            return TRUE;
        }
    }
    return FALSE;
}

// a stage of Attack, Defense, Specials or evasion above the limit
static s32 AnyRaised(const BattleMonRuntime* mon) {
    return Stage(mon, ATK) > 2 || Stage(mon, DEF) > 2 || Stage(mon, SPA) > 2 || Stage(mon, SPD) > 2 ||
           Stage(mon, EVA) > 2;
}

static s32 AnyLowered(const BattleMonRuntime* mon) {
    return Stage(mon, ATK) < -2 || Stage(mon, DEF) < -2 || Stage(mon, SPA) < -2 || Stage(mon, SPD) < -2 ||
           Stage(mon, ACC) < -2;
}

static s32 HasAttack(const BattleMonRuntime* mon) {
    s32 i;

    for (i = 0; i < 4; i++) {
        if (mon->moves[i] != 0 && mon->moves[i] < STRUGGLE && gMoveData[mon->moves[i] - 1].power != 0) {
            return TRUE;
        }
    }
    return FALSE;
}

static s32 Knows(const BattleMonRuntime* mon, s32 move) {
    return mon->moves[0] == move || mon->moves[1] == move || mon->moves[2] == move || mon->moves[3] == move;
}

static s32 SubstituteValue(const Thought* t) {
    s32 hp = HpPercent(t->own), effect = t->last != 0 ? gMoveData[t->last - 1].effect : EFFECT_NO_ADDITIONAL;
    s32 score = 0;

    score -= hp <= 50 && !Chance(100);
    score -= hp <= 70 && !Chance(100);
    score -= hp <= 90 && !Chance(100);
    if (t->foe_is_faster) {
        return score;
    }
    if (((effect == EFFECT_SLEEP || effect == EFFECT_POISON || effect == EFFECT_PARALYZE) &&
         t->foe->pendingStatusCondition == 0) ||
        (effect == EFFECT_CONFUSION && !(t->foe->immobilizedReason & IMMOBILIZED_CONFUSED)) ||
        (effect == EFFECT_LEECH_SEED && !(t->foe->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED))) {
        score += !Chance(100);
    }
    return score;
}

static s32 CounterValue(const Thought* t) {
    s32 hp = HpPercent(t->own), score = 0;

    if ((t->foe->pendingStatusCondition & STATUS_SLEEP_MASK) || (t->foe->immobilizedReason & IMMOBILIZED_CONFUSED)) {
        return -1;
    }
    score -= hp <= 30 && !Chance(10);
    score -= hp <= 50 && !Chance(100);
    if (LastPower(t) != 0) {
        return !LastIsPhysical(t) ? score - 1 : score + !Chance(100);
    }
    return HasPhysicalType(t->foe) || Chance(50) ? score : score - 1;
}

// the second script: what a move is worth in this situation
static s32 Viability(const Thought* t, s32 move) {
    const BattleMonRuntime *own = t->own, *foe = t->foe;
    const MoveData* data = &gMoveData[move - 1];
    s32 own_hp = HpPercent(own), foe_hp = HpPercent(foe);
    s32 matchup = Matchup(data->type, foe), resisted = matchup != 0 && matchup < 10;
    s32 stat = ChangedStat(move), score = 0;

    if (stat != NONE) {
        return IsStatDown(data->effect) ? StatDownValue(t, stat) : StatUpValue(t, stat);
    }
    switch (move) { // Generation 1 has no effect number of its own for these
        case KARATE_CHOP:
        case RAZOR_LEAF:
        case CRABHAMMER:
        case SLASH:
            return resisted || (matchup <= 10 && Chance(128)) || Chance(128) ? 0 : 1;
        case REST:
            if (!t->foe_is_faster && own_hp == 100) {
                return -8;
            }
            if (t->foe_is_faster ? own_hp < 60 || (own_hp <= 70 && Chance(50))
                                 : own_hp < 40 || (own_hp <= 50 && Chance(70))) {
                return Chance(50) || Chance(10) ? 0 : 3;
            }
            return -3;
        case TOXIC:
        case LEECH_SEED:
            if (HasAttack(own)) {
                score -= own_hp <= 50 && !Chance(50) ? 3 : 0;
                score -= foe_hp <= 50 && !Chance(50) ? 3 : 0;
            }
            return score;
        case COUNTER:
            return CounterValue(t);
        case DIG:
            return -1;
    }
    switch (data->effect) {
        case EFFECT_SLEEP:
            return !Chance(128);
        case EFFECT_DRAIN_HP:
            return resisted && !Chance(50) ? -3 : 0;
        case EFFECT_EXPLODE:
            if (Stage(foe, EVA) >= 1) {
                score--;
                score -= Stage(foe, EVA) >= 4 && !Chance(128);
            }
            if (own_hp >= 80 && !t->foe_is_faster) {
                return Chance(50) ? score : score - 3;
            }
            if (own_hp > 50) {
                return Chance(50) ? score : score - 1;
            }
            score += !Chance(128);
            return score + (own_hp <= 30 && !Chance(50));
        case EFFECT_DREAM_EATER:
            return resisted ? -1 : 0;
        case EFFECT_MIRROR_MOVE:
            if (IsWorthMirroring(t->last)) {
                return t->foe_is_faster || Chance(128) ? 0 : 2;
            }
            return Chance(80) ? 0 : -1;
        case EFFECT_SWIFT:
            if (Stage(foe, EVA) > 4 || Stage(own, ACC) < -4) {
                score++;
            }
            return Stage(foe, EVA) > 2 || Stage(own, ACC) < -2 ? score + !Chance(100) : score;
        case EFFECT_HAZE:
            if ((AnyRaised(own) || AnyLowered(foe)) && !Chance(50)) {
                score -= 3;
            }
            if (AnyRaised(foe) || AnyLowered(own)) {
                return Chance(50) ? score : score + 3;
            }
            return Chance(50) ? score : score - 1;
        case EFFECT_BIDE:
            return own_hp > 90 ? 0 : -2;
        case EFFECT_SWITCH_AND_TELEPORT:
            return move == TELEPORT ? 0 : !AnyRaised(foe) ? -3 : Chance(128) ? 0 : 2;
        case EFFECT_CONVERSION:
            score = own_hp > 90 ? 0 : -2;
            return Rules_Turn() <= 1 || !Chance(200) ? score : score - 2;
        case EFFECT_HEAL:
            if (own_hp == 100) {
                return -3;
            }
            if (!t->foe_is_faster) {
                return -8;
            }
            if (own_hp >= 70 && !Chance(30)) {
                return -3;
            }
            return Chance(100) || Chance(20) ? 0 : 2;
        case EFFECT_LIGHT_SCREEN:
            return own_hp >= 50 && (HasSpecialType(foe) || Chance(50)) ? 0 : -2;
        case EFFECT_REFLECT:
            return own_hp >= 50 && (HasPhysicalType(foe) || Chance(50)) ? 0 : -2;
        case EFFECT_CHARGE:
            return -2;
        case EFFECT_FLY:
            return -1;
        case EFFECT_SUPER_FANG:
            return foe_hp > 50 ? 0 : -1;
        case EFFECT_TRAPPING:
            return (foe->uniqueStatusFlags & UNIQUE_STATUS_TOXIC) && !Chance(128);
        case EFFECT_CONFUSION:
            if (foe_hp > 70) {
                return 0;
            }
            score -= !Chance(128);
            score -= foe_hp <= 50;
            return score - (foe_hp <= 30);
        case EFFECT_POISON:
            return own_hp < 50 || foe_hp <= 50 ? -1 : 0;
        case EFFECT_PARALYZE:
            return !t->foe_is_faster ? (own_hp > 70 ? 0 : -1) : Chance(20) ? 0 : 3;
        case EFFECT_SUBSTITUTE:
            return SubstituteValue(t);
        case EFFECT_HYPER_BEAM:
            return resisted || (t->foe_is_faster ? own_hp >= 60 : own_hp > 40) ? -1 : 0;
        case EFFECT_DISABLE:
            return t->foe_is_faster ? 0 : LastPower(t) != 0 ? 1 : Chance(100) ? 0 : -1;
        default:
            return 0;
    }
}

// the third script: a knockout, or else the most damage
static s32 TryToFaint(const Thought* t, s32 i) {
    s32 move = t->own->moves[i], j;

    if (PowerCounts(move) && t->damage[i] >= t->foe->displayHp) {
        return gMoveData[move - 1].effect == EFFECT_EXPLODE ? 0 : move == QUICK_ATTACK ? 6 : 4;
    }
    for (j = 0; j < 4 && PowerCounts(move) && !HasDrawback(move); j++) {
        if (t->damage[j] > t->damage[i] && !HasDrawback(t->own->moves[j])) {
            return -1;
        }
    }
    return 0;
}

static s32 ExpectedDamage(const BattleMonRuntime* user, const BattleMonRuntime* target, s32 move) {
    s32 damage = BattleAI_PredictPlainDamage((BattleMonRuntime*) user, (BattleMonRuntime*) target, move);

    if (Matchup(gMoveData[move - 1].type, target) == 0) {
        return 0;
    }
    return damage;
}

s32 ComScripts_Move(void) {
    Thought t = { Com_Mon(US), Com_Mon(FOE) };
    s32 i, score, best = -1, count = 0, pick = 0;

    t.foe_is_faster = t.foe->modifiedSpeed > t.own->modifiedSpeed ||
                      (t.foe->modifiedSpeed == t.own->modifiedSpeed && Com_Random(1));
    t.last = t.foe->lastMove < STRUGGLE ? t.foe->lastMove : 0;
    for (i = 0; i < 4; i++) {
        s32 move = t.own->moves[i];

        if (move != 0 && move < STRUGGLE && PowerCounts(move)) {
            s32 damage = ExpectedDamage(t.own, t.foe, move) * (100 - Com_Random(15)) / 100;

            t.damage[i] = damage > 0 ? damage : 1;
        }
    }
    for (i = 0; i < 4; i++) {
        if (!Com_CanUse(t.own, i)) {
            continue;
        }
        score = 100 + BadMove(&t, t.own->moves[i]) + Viability(&t, t.own->moves[i]) + TryToFaint(&t, i);
        if (score > best) {
            best = score;
            count = 0;
        }
        // one of the best, each as likely as the others
        if (score == best && Com_Random(count++) == 0) {
            pick = i;
        }
    }
    return count != 0 ? pick : Com_AnyMove(t.own);
}

// ---- switching ----

static s32 Teammate(s32 slot, BattleMonRuntime* out) {
    if (!IsReady(slot)) {
        return FALSE;
    }
    Com_Fresh(Com_Party(US, slot), out);
    return TRUE;
}

// a teammate that is immune to a move, or resists it, and has a super effective one; each such move counts once in so
// many cases
static s32 Defender(s32 move, s32 immune, s32 one_in) {
    BattleMonRuntime mon;
    s32 i, j, matchup;

    for (i = 0; i < TEAM; i++) {
        if (!Teammate(i, &mon)) {
            continue;
        }
        matchup = Matchup(gMoveData[move - 1].type, &mon);
        if (immune ? matchup != 0 : matchup == 0 || matchup >= 10) {
            continue;
        }
        for (j = 0; j < 4; j++) {
            if (IsSuperEffective(mon.moves[j], Com_Mon(FOE)) && Com_Random(one_in - 1) == 0) {
                return i;
            }
        }
    }
    return NONE;
}

// a party slot to withdraw for, or NONE
s32 ComScripts_Switch(void) {
    const BattleMonRuntime* own = Com_Mon(US);
    s32 hit = StatusMoves_HitSinceMoved(Com_Active(US)), raised = 0, i, slot;

    if (hit == 0 || gMoveData[hit - 1].power == 0 || PortRule_MayNotSwitch((BattleMonRuntime*) own)) {
        return NONE;
    }
    for (i = 0; i < 4; i++) {
        if (IsSuperEffective(own->moves[i], Com_Mon(FOE)) && Com_Random(9) != 0) {
            return NONE;
        }
    }
    for (i = ATK; i <= (Rules_SpecialIsSplit() ? SPD : EVA); i++) {
        raised += Stage(own, i) > 0 ? Stage(own, i) : 0;
    }
    if (raised > 3) {
        return NONE;
    }
    slot = Defender(hit, TRUE, 2);
    return slot != NONE ? slot : Defender(hit, FALSE, 3);
}

// Who comes in after a faint. The original goes through the party from the Pokémon that is weakest to the foe's types,
// which looks like an error, and stops at the first with a super effective move. Its fallback, the most damage, goes by
// leftovers of the last attack there; here it is what each Pokémon would do.
s32 ComScripts_Replacement(void) {
    const BattleMonRuntime* foe = Com_Mon(FOE);
    BattleMonRuntime mon;
    s32 seen = 0, best, most, slot, i, j, value;

    for (;;) {
        best = NONE;
        most = 0;
        for (i = 0; i < TEAM; i++) {
            if ((seen >> i & 1) || !Teammate(i, &mon)) {
                continue;
            }
            value = Matchup(foe->types[0], &mon) * Matchup(foe->types[1], &mon);
            if (value > most) {
                most = value;
                best = i;
            }
        }
        if (best == NONE) {
            break;
        }
        Teammate(best, &mon);
        for (j = 0; j < 4; j++) {
            if (IsSuperEffective(mon.moves[j], foe)) {
                return best;
            }
        }
        seen |= 1 << best;
    }
    slot = NONE;
    most = -1;
    for (i = 0; i < TEAM; i++) {
        if (!Teammate(i, &mon)) {
            continue;
        }
        for (j = 0; j < 4; j++) {
            s32 move = mon.moves[j];

            value = move != 0 && move < STRUGGLE && PowerCounts(move) ? ExpectedDamage(&mon, foe, move) : 0;
            if (value > most) {
                most = value;
                slot = i;
            }
        }
    }
    return slot;
}

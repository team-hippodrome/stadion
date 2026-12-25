// A computer opponent that compares every move of the Pokémon in battle with every switch to another one, by the damage
// each side would deal (Stadium 2's, pokestadiumgs, reduced to the moves and effects of the first generation). Every
// trainer has the same, neutral profile, and it looks one turn ahead, two for a switch.
//
// It expects any attack that the player's Pokémon can learn or was seen to use.
#include "com.h"
#include "pokemon.h"
#include "src/gb_data.h"
#include "src/pokemon_stats.h"

#define OFFENCE 98
#define DEFENCE 58
#define EAGERNESS 128   // of the neutral profile, for effects
#define BASE_WEIGHT 48  // of the reasons for a switch
#define NEVER_BEST 0x80000000

extern s32 BattleAI_PredictPlainDamage(BattleMonRuntime* arg0, BattleMonRuntime* arg1, s32 move);
extern s32 PortRule_SleepClause(void);

static s32 sToxicTurns;
static s32 sPicking; // no battle stands yet

// ---- one move against one Pokémon ----

static s32 HpRatio(const BattleMonRuntime* mon) {
    return mon->maxHp != 0 ? mon->displayHp * 255 / mon->maxHp : 0;
}

// the damage in 255ths of the target's full HP, by its chance to hit
static s32 Attack(const BattleMonRuntime* user, const BattleMonRuntime* target, s32 move, s32 by_chance) {
    MoveData* data = &gMoveData[move - 1];
    s32 damage, ratio;

    if (data->power == 0 || target->maxHp == 0) {
        return 0;
    }
    if (data->effect == EFFECT_OHKO) {
        damage = user->modifiedSpeed > target->modifiedSpeed ? target->displayHp : 0;
    } else {
        damage = BattleAI_PredictPlainDamage((BattleMonRuntime*) user, (BattleMonRuntime*) target, move) * 93 / 100;
    }
    if (damage > target->displayHp) {
        damage = target->displayHp;
    }
    ratio = damage * 255 / target->maxHp;
    return by_chance ? ratio * data->accuracy / 255 : ratio;
}

static void Learnable(s32 species, u8* moves) {
    SpeciesLevelUpLearnset learnset;
    s32 i, move;

    Battle_DmaLoadLevelUpLearnset(species, (uintptr_t) &learnset);
    for (i = 0; i < 10; i++) {
        if (learnset.unk_00[i] != 0) {
            moves[learnset.unk_0A[i]] = TRUE;
        }
    }
    for (i = 0; i < 4; i++) {
        moves[gSpeciesData[species - 1].startingMoves[i]] = TRUE;
    }
    for (i = 0; i < 55; i++) { // TM01-TM50, HM01-HM05
        if (gSpeciesData[species - 1].tmHmLearnset[i / 8] >> (i % 8) & 1) {
            move = Move_GetIdFromTableIndex(i);
            moves[move] = TRUE;
        }
    }
}

// the most that the player's Pokémon of a party slot could do to target
static s32 Threat(s32 slot, const BattleMonRuntime* user, const BattleMonRuntime* target) {
    u8 moves[256];
    const u8* seen = Com_SeenMoves(slot);
    s32 move, ratio, most = 0;

    bzero(moves, sizeof(moves));
    Learnable(user->id, moves);
    for (move = 0; move < 4; move++) {
        moves[seen[move]] = TRUE;
    }
    for (move = 1; move < STRUGGLE; move++) {
        if (moves[move]) {
            ratio = Attack(user, target, move, TRUE);
            if (ratio > most) {
                most = ratio;
            }
        }
    }
    return most;
}

static s32 IsType(const BattleMonRuntime* mon, s32 type) {
    return mon->types[0] == type || mon->types[1] == type;
}

static s32 AnyFoeAsleep(void) {
    s32 i;

    if (sPicking) {
        return FALSE;
    }
    if (Com_Mon(FOE)->pendingStatusCondition & STATUS_SLEEP_MASK) {
        return TRUE;
    }
    for (i = 0; i < TEAM; i++) {
        BattleMon* mon = Com_Party(FOE, i);

        if (i != Com_Slot(FOE) && mon != NULL && mon->hp != 0 && (mon->statusCondition & STATUS_SLEEP_MASK) &&
            !Rules_SleeperIsExempt(Com_Active(FOE), i)) {
            return TRUE;
        }
    }
    return FALSE;
}

static s32 StatusValue(const BattleMonRuntime* target, s32 status, s32 move_type, s32 chance) {
    if (target->pendingStatusCondition != 0 || (target->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE)) {
        return 0;
    }
    if (status == STATUS_POISON && IsType(target, POISON)) {
        return 0;
    }
    if (status == STATUS_PARALYSIS && move_type == ELECTRIC && IsType(target, GROUND)) {
        return 0;
    }
    if (status == STATUS_SLEEP_MASK && PortRule_SleepClause() && AnyFoeAsleep()) {
        return 0;
    }
    return 38 * EAGERNESS * chance / 255;
}

// a stage that is raised (up) or cut; the further it already is, the less it is worth
static s32 StageValue(const BattleMonRuntime* mon, s32 stat, s32 steps, s32 up) {
    static const u8 kWeight[6] = { 3, 3, 2, 3, 5, 5 };
    s32 stage = mon->statChanges[stat];
    s32 room = up ? 13 - stage : stage - 1;

    return kWeight[stat] * room * (steps < room ? steps : room) * EAGERNESS;
}

// what a move is worth apart from its damage
static s32 EffectValue(const BattleMonRuntime* me, const BattleMonRuntime* foe, s32 move) {
    MoveData* data = &gMoveData[move - 1];
    s32 effect = data->effect, hits = data->accuracy;
    s32 secondary;

#define BY(percent) (percent * hits / 100)
    switch (effect) {
        case EFFECT_SLEEP:
            return StatusValue(foe, STATUS_SLEEP_MASK, data->type, hits);
        case EFFECT_POISON:
            return StatusValue(foe, STATUS_POISON, data->type, hits);
        case EFFECT_PARALYZE:
            return StatusValue(foe, STATUS_PARALYSIS, data->type, hits);
        case EFFECT_POISON_20_PERCENT:
        case EFFECT_TWINEEDLE:
            return StatusValue(foe, STATUS_POISON, data->type, BY(20));
        case EFFECT_POISON_40_PERCENT:
            return StatusValue(foe, STATUS_POISON, data->type, BY(40));
        case EFFECT_BURN_10_PERCENT:
        case EFFECT_BURN_30_PERCENT:
            secondary = effect == EFFECT_BURN_10_PERCENT ? BY(10) : BY(30);
            return IsType(foe, data->type) ? 0 : StatusValue(foe, STATUS_BURN, data->type, secondary);
        case EFFECT_FREEZE_10_PERCENT:
        case EFFECT_FREEZE_30_PERCENT:
            secondary = effect == EFFECT_FREEZE_10_PERCENT ? BY(10) : BY(30);
            return IsType(foe, data->type) ? 0 : StatusValue(foe, STATUS_FREEZE, data->type, secondary);
        case EFFECT_PARALYZE_10_PERCENT:
        case EFFECT_PARALYZE_30_PERCENT:
            secondary = effect == EFFECT_PARALYZE_10_PERCENT ? BY(10) : BY(30);
            return IsType(foe, data->type) ? 0 : StatusValue(foe, STATUS_PARALYSIS, data->type, secondary);
        case EFFECT_FLINCH_10_PERCENT:
        case EFFECT_FLINCH_30_PERCENT:
            secondary = effect == EFFECT_FLINCH_10_PERCENT ? BY(10) : BY(30);
            return me->modifiedSpeed > foe->modifiedSpeed ? 36 * EAGERNESS * secondary / 255 : 0;
        case EFFECT_CONFUSION:
        case EFFECT_CONFUSION_10_PERCENT:
            if (foe->immobilizedReason & IMMOBILIZED_CONFUSED) {
                return 0;
            }
            secondary = effect == EFFECT_CONFUSION ? hits : BY(10);
            return 48 * EAGERNESS * secondary / 255;
        case EFFECT_LEECH_SEED:
            return (foe->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) || IsType(foe, GRASS) ? 0
                                                                                                 : 48 * EAGERNESS;
        case EFFECT_SUBSTITUTE:
            return (me->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) || me->displayHp <= me->maxHp / 4
                       ? 0
                       : 48 * EAGERNESS;
        case EFFECT_REFLECT:
            return (me->uniqueStatusFlags & UNIQUE_STATUS_REFLECT) ? 0 : 48 * EAGERNESS;
        case EFFECT_LIGHT_SCREEN:
            return (me->uniqueStatusFlags & UNIQUE_STATUS_LIGHT_SCREEN) ? 0 : 48 * EAGERNESS;
        case EFFECT_FOCUS_ENERGY:
            return (me->volatileStatusFlags & VOLATILE_STATUS_FOCUS_ENERGY) ? 0 : 48 * EAGERNESS;
        case EFFECT_MIST:
            return (me->volatileStatusFlags & VOLATILE_STATUS_MIST) ? 0 : 48 * EAGERNESS;
        case EFFECT_DISABLE:
            return foe->disabledMove != 0 ? 0 : 48 * EAGERNESS;
        case EFFECT_HEAL:
            return me->displayHp < me->maxHp ? 10 * EAGERNESS : 0;
    }
#undef BY
    if (effect >= EFFECT_ATTACK_UP1 && effect <= EFFECT_EVASION_UP1) {
        return effect == EFFECT_SPEED_UP1 && me->modifiedSpeed > foe->modifiedSpeed
                   ? 0
                   : StageValue(me, effect - EFFECT_ATTACK_UP1, 1, TRUE);
    }
    if (effect >= EFFECT_ATTACK_UP2 && effect <= EFFECT_EVASION_UP2) {
        return effect == EFFECT_SPEED_UP2 && me->modifiedSpeed > foe->modifiedSpeed
                   ? 0
                   : StageValue(me, effect - EFFECT_ATTACK_UP2, 2, TRUE);
    }
    if (effect >= EFFECT_ATTACK_DOWN1 && effect <= EFFECT_EVASION_DOWN1) {
        return StageValue(foe, effect - EFFECT_ATTACK_DOWN1, 1, FALSE) * hits / 255;
    }
    if (effect >= EFFECT_ATTACK_DOWN2 && effect <= EFFECT_EVASION_DOWN2) {
        return StageValue(foe, effect - EFFECT_ATTACK_DOWN2, 2, FALSE) * hits / 255;
    }
    if (effect >= EFFECT_ATTACK_DOWN_33_PERCENT && effect <= EFFECT_SPECIAL_DOWN_33_PERCENT) {
        return StageValue(foe, effect - EFFECT_ATTACK_DOWN_33_PERCENT, 1, FALSE) * (hits * 33 / 100) / 255;
    }
    return 0;
}

// ---- the plans ----

// what is expected of a move in one turn
static s32 Exchange(const BattleMonRuntime* me, const BattleMonRuntime* foe, s32 foe_slot, s32 move) {
    s32 offence = Attack(me, foe, move, TRUE);
    s32 defence = Threat(foe_slot, foe, me);
    s32 first = move == QUICK_ATTACK || (move != COUNTER && me->modifiedSpeed > foe->modifiedSpeed);

    if (first && offence != 0 && offence >= HpRatio(foe)) {
        defence = 0; // it does not get to move
    } else if (!first && defence >= HpRatio(me)) {
        offence = 0;
    }
    return offence * OFFENCE - defence * DEFENCE + EffectValue(me, foe, move);
}

// reasons for and against staying that belong to the Pokémon, not to a move
static s32 StayBias(void) {
    const BattleMonRuntime* me = Com_Mon(US);
    s32 bias = 0, stage = me->statChanges[5];

    if (me->pendingStatusCondition & STATUS_FREEZE) {
        bias += BASE_WEIGHT * 255;
    } else if (me->pendingStatusCondition & STATUS_SLEEP_MASK) {
        bias += BASE_WEIGHT * 128;
    }
    bias -= sToxicTurns * BASE_WEIGHT * 32;
    if (stage >= 8) {
        bias += (stage * 64 - 0x1C0) * BASE_WEIGHT;
    }
    return bias;
}

// a move slot's score against the player's Pokémon of a party slot
static s32 MoveScore(s32 i, const BattleMonRuntime* foe, s32 foe_slot) {
    return Exchange(Com_Mon(US), foe, foe_slot, Com_Mon(US)->moves[i]) + StayBias();
}

// switching to a party slot: the hit it takes coming in, then its best move; FALSE if that hit would knock it out
static s32 SwitchScore(s32 j, const BattleMonRuntime* foe, s32 foe_slot, s32* score) {
    const BattleMonRuntime* active = Com_Mon(US);
    BattleMonRuntime in;
    s32 entry, hp, after, offence = 0, defence, best = 255, i, ratio, first = FALSE;

    Com_Fresh(Com_Party(US, j), &in);
    entry = Threat(foe_slot, foe, &in);
    hp = HpRatio(&in);
    after = hp - entry;
    if (after <= 0) {
        return FALSE;
    }
    for (i = 0; i < 4; i++) {
        if (Com_CanUse(&in, i)) {
            ratio = Attack(&in, foe, in.moves[i], TRUE);
            if (ratio > offence) {
                offence = ratio;
                first = in.moves[i] == QUICK_ATTACK || in.modifiedSpeed > foe->modifiedSpeed;
            }
        }
    }
    defence = entry;
    if (first && offence >= HpRatio(foe)) {
        defence = 0;
    } else if (!first && defence >= after) {
        offence = 0;
    }
    best = Threat(foe_slot, foe, active);
    *score = -entry * DEFENCE + offence * after / 255 * OFFENCE - defence * DEFENCE +
             (best - entry - 127 - 127) * BASE_WEIGHT * ((255 - HpRatio(active)) / 128) * ((255 - hp) / 64);
    return TRUE;
}

// ---- the player's switch ----

static s32 BestRatio(const BattleMonRuntime* user, const BattleMonRuntime* target, s32* best_move) {
    u8 moves[256];
    s32 move, ratio, most = 0;

    bzero(moves, sizeof(moves));
    Learnable(user->id, moves);
    for (move = 0; move < 4; move++) {
        moves[user->moves[move]] = TRUE;
    }
    for (move = 1; move < STRUGGLE; move++) {
        if (moves[move]) {
            ratio = Attack(user, target, move, FALSE);
            if (ratio > most) {
                most = ratio;
                if (best_move != NULL) {
                    *best_move = move;
                }
            }
        }
    }
    return most;
}

// The Pokémon the player is expected to send in, and the chance in 256 that the player does.
static s32 PredictSwitch(s32* chance) {
    const BattleMonRuntime *me = Com_Mon(US), *foe = Com_Mon(FOE);
    BattleMonRuntime in;
    s32 ours, theirs, move = 0, hit, score, best_score = NEVER_BEST, best = NONE, j;
    s32 r2, r3, damage;

    *chance = 0;
    if (!(RULE_IS(AI_PREDICTS_SWITCH, YES_UNLESS_THE_TRAINERS_PROFILE_FORBIDS) ||
          RULE_IS(AI_PREDICTS_SWITCH, YES_FOR_TRAINERS_WHOSE_PROFILE_ALLOWS)) || Com_Living(FOE) < 2 || (foe->immobilizedReason & IMMOBILIZED_ACTION_LOCKED)) {
        return NONE;
    }
    ours = BestRatio(me, foe, &move);
    theirs = BestRatio(foe, me, NULL);
    for (j = 0; j < TEAM; j++) {
        BattleMon* mon = Com_Party(FOE, j);

        if (j == Com_Slot(FOE) || mon == NULL || mon->hp == 0) {
            continue;
        }
        Com_Fresh(mon, &in);
        hit = move != 0 ? Attack(me, &in, move, FALSE) * in.maxHp / 255 : 0;
        damage = hit * 3 / 2;
        r2 = in.maxHp != 0 ? damage * 255 / in.maxHp : 0;
        r3 = BestRatio(&in, me, NULL);
        score = 0;
        if (damage >= in.displayHp) {
            score = -200;
        }
        if (ours > 0 && damage == 0) {
            score += Com_Random(40) + 40;
        }
        if (r3 >= 0xB3 && theirs < 0x80) {
            score += Com_Random(40) + 10;
            if (me->modifiedSpeed < in.modifiedSpeed) {
                score += 20;
            }
        }
        if (r2 >= 0xB3) {
            score -= Com_Random(40) + 10;
        }
        if (r2 < 0x80 && ours >= 0xB3) {
            score += Com_Random(40) + 10;
        }
        if (theirs >= HpRatio(me)) {
            score -= 0x50; // no need to leave
        }
        if (score > best_score || (score == best_score && Com_Random(1))) {
            best = j;
            best_score = score;
        }
    }
    if (best != NONE) {
        *chance = best_score < 0 ? 0 : best_score > 0xD9 ? 0xD9 : best_score;
    }
    return best;
}

// ---- the choice ----

s32 ComTeams_Choose(s32 may_switch) {
    const BattleMonRuntime *me = Com_Mon(US), *foe = Com_Mon(FOE);
    BattleMonRuntime incoming;
    s32 foe_slot = Com_Slot(FOE);
    s32 expected, chance, i, score, other, best_score = NEVER_BEST, best = 0;

    sToxicTurns = (me->uniqueStatusFlags & UNIQUE_STATUS_TOXIC) ? sToxicTurns + may_switch : 0;
    expected = PredictSwitch(&chance);
    if (expected != NONE) {
        Com_Fresh(Com_Party(FOE, expected), &incoming);
    }
    for (i = 0; i < 4 + TEAM; i++) {
        if (i < 4) {
            if (!Com_CanUse(me, i)) {
                continue;
            }
            score = MoveScore(i, foe, foe_slot);
            if (chance != 0) {
                other = MoveScore(i, &incoming, expected);
                score = score / 256 * (256 - chance) + other / 256 * chance;
            }
        } else {
            BattleMon* mon = Com_Party(US, i - 4);

            if (!may_switch || (me->immobilizedReason & IMMOBILIZED_ACTION_LOCKED) || i - 4 == Com_Slot(US) ||
                mon == NULL || mon->hp == 0 || !SwitchScore(i - 4, foe, foe_slot, &score)) {
                continue;
            }
            if (chance != 0 && SwitchScore(i - 4, &incoming, expected, &other)) {
                score = score / 256 * (256 - chance) + other / 256 * chance;
            }
        }
        if (score > best_score || (score == best_score && Com_Random(1))) {
            best = i;
            best_score = score;
        }
    }
    return best;
}

s32 ComTeams_BestMove(void) {
    return ComTeams_Choose(FALSE);
}

// after a knock-out: the Pokémon and move with the best exchange
s32 ComTeams_Replacement(void) {
    BattleMonRuntime in;
    s32 i, j, score, best_score = NEVER_BEST, best = NONE;

    sToxicTurns = 0;
    for (j = 0; j < TEAM; j++) {
        BattleMon* mon = Com_Party(US, j);

        if (j == Com_Slot(US) || mon == NULL || mon->hp == 0) {
            continue;
        }
        Com_Fresh(mon, &in);
        for (i = 0; i < 4; i++) {
            if (in.moves[i] == 0) {
                continue;
            }
            score = Exchange(&in, Com_Mon(FOE), Com_Slot(FOE), in.moves[i]);
            if (score > best_score || (score == best_score && Com_Random(1))) {
                best = j;
                best_score = score;
            }
        }
    }
    return best;
}

// ---- the team ----

#define BEST_TRIOS 8

static const u8 kTypes[] = { NORMAL, FIGHTING, FLYING, POISON, GROUND,  ROCK,   BUG,   GHOST,
                             FIRE,   WATER,    GRASS,  ELECTRIC, PSYCHIC, ICE, DRAGON };

// of a Pokémon against every one of the other teams
static s32 PickScore(const BattleMonRuntime* mine, TeamRoster* other, s32* score) {
    BattleMonRuntime theirs;
    s32 k, m, threat, value, most = 0;

    if (other == NULL) {
        return 0;
    }
    for (k = 0; k < other->rosterInfo->numberOfPokemonCanBePicked && k < TEAM; k++) {
        if (other->pokemonPicked[k].species.id == 0) {
            continue;
        }
        Com_Fresh(&other->pokemonPicked[k], &theirs);
        threat = BestRatio(&theirs, mine, NULL);
        for (m = 0; m < 4; m++) {
            s32 move = mine->moves[m];

            if (move != 0 && move < STRUGGLE) {
                MoveData* data = &gMoveData[move - 1];

                value = data->accuracy * Attack(mine, &theirs, move, FALSE) * OFFENCE / 255;
                if (data->power == 0) {
                    value += EffectValue(mine, &theirs, move);
                }
                most += value;
                if (move == SELFDESTRUCT || move == EXPLOSION) {
                    most -= 255 * DEFENCE;
                    continue;
                }
            }
            most -= threat * DEFENCE;
        }
    }
    *score += most;
    return most;
}

static s32 SharedResistances(const BattleMonRuntime* team, const u8* trio, s32 total) {
    s32 i, a, b, pairs;

    for (i = 0; i < ARRAY_COUNT(kTypes); i++) {
        s32 resists[3];

        for (a = 0; a < 3; a++) {
            resists[a] = Battle_GetTypeEffectiveness(kTypes[i], (BattleMonRuntime*) &team[trio[a]]) < 1.0f;
        }
        pairs = 0;
        for (a = 0; a < 3; a++) {
            for (b = a + 1; b < 3; b++) {
                pairs += resists[a] && resists[b];
            }
        }
        total = total > 0 ? total / 10 * (10 - pairs) : total / 10 * (10 + pairs);
    }
    return total;
}

void ComTeams_Pick(TeamRoster* player, TeamRoster* partner, TeamRoster* com, u8* order, s32 count) {
    BattleMonRuntime team[TEAM];
    s32 scores[TEAM];
    u8 best[BEST_TRIOS][3];
    s32 totals[BEST_TRIOS];
    s32 size = 0, kept = 0, i, j, k, n, at, lead;
    u8 slot_of[TEAM];
    u8 picks[TEAM];

    sPicking = TRUE;
    for (i = 0; i < com->rosterInfo->numberOfPokemonCanBePicked && i < TEAM; i++) {
        if (com->pokemonPicked[i].species.id != 0) {
            Com_Fresh(&com->pokemonPicked[i], &team[size]);
            scores[size] = 0;
            PickScore(&team[size], player, &scores[size]);
            PickScore(&team[size], partner, &scores[size]);
            slot_of[size++] = i;
        }
    }
    sPicking = FALSE;
    if (count > size) {
        return;
    }
    if (count == 3 && size > 3) {
        for (i = 0; i < 4; i++) {
            for (j = i + 1; j < size; j++) {
                for (k = j + 1; k < size; k++) {
                    u8 trio[3] = { i, j, k };
                    s32 total = SharedResistances(team, trio, scores[i] + scores[j] + scores[k]);

                    for (at = 0; at < kept; at++) {
                        if (total > totals[at] || (total == totals[at] && Com_Random(1))) {
                            break;
                        }
                    }
                    if (at == BEST_TRIOS) {
                        continue;
                    }
                    if (kept < BEST_TRIOS) {
                        kept++;
                    }
                    for (n = kept - 1; n > at; n--) {
                        totals[n] = totals[n - 1];
                        bcopy(best[n - 1], best[n], 3);
                    }
                    totals[at] = total;
                    bcopy(trio, best[at], 3);
                }
            }
        }
        at = Com_Random((kept < 4 ? kept : 4) - 1);
        bcopy(best[at], picks, 3);
    } else {
        for (i = 0; i < count; i++) {
            picks[i] = i;
        }
    }
    lead = 0;
    for (i = 1; i < count; i++) {
        if (scores[picks[i]] > scores[picks[lead]] ||
            (scores[picks[i]] == scores[picks[lead]] && team[picks[i]].maxHp > team[picks[lead]].maxHp)) {
            lead = i;
        }
    }
    n = picks[0];
    picks[0] = picks[lead];
    picks[lead] = n;
    for (i = 0; i < count; i++) {
        order[i] = slot_of[picks[i]];
    }
}

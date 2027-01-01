// The computer opponent that gives points: every move starts at ten, up to four simple rules add or take away, and it
// takes one of the moves with the lowest number (pokered engine/battle/trainer_ai.asm). Which rules a trainer uses, and
// whether it ever withdraws a Pokémon, goes by its class; here the class is read from the trainer's name. A trainer of
// no known class uses the rules about status and type and never switches. Trainers' items are not imitated.
#include "com.h"
#include "pokemon.h"

#include <ctype.h>

// the rules of a class
#define STATUS_RULE 1
#define SETUP_RULE 2
#define TYPE_RULE 4
#define MORE_RULE 8

enum { OTHER_CLASS, JUGGLER_CLASS, AGATHA_CLASS, COOL_F_CLASS, LORELEI_CLASS };

typedef struct TrainerClass {
    const char* name; // capital letters only
    u8 who;
    u8 first, ignoring, everyone; // the three tables of ai.class_rule_table
} TrainerClass;

#define S STATUS_RULE
#define U SETUP_RULE
#define T TYPE_RULE
#define M MORE_RULE
static const TrainerClass kClasses[] = {
    { "YOUNGSTER", 0, 0, 0, S },
    { "BUGCATCHER", 0, S, S, S },
    { "BUGBOY", 0, S, S, S },
    { "LASS", 0, S, S, S },
    { "SAILOR", 0, S | T, S | T, S | T },
    { "JRTRAINER", 0, S, S, S },
    { "POKEMANIAC", 0, S | U | T, S | U | T, S | U | T },
    { "SUPERNERD", 0, S | U, S | U, S | U },
    { "HIKER", 0, S, S, S },
    { "BIKER", 0, S, S, S },
    { "BURGLAR", 0, S | T, S | T, S | T },
    { "ENGINEER", 0, S, S, S | T },
    { "FISHER", 0, S | T, S | T, S | T },
    { "FISHERMAN", 0, S | T, S | T, S | T },
    { "SWIMMER", 0, S | T, S | T, S | T },
    { "CUEBALL", 0, 0, 0, S },
    { "GAMBLER", 0, S, S, S },
    { "BEAUTY", 0, S | T, S | T, S | T },
    { "PSYCHIC", 0, S | U, S | U, S | U },
    { "ROCKER", 0, S | T, S, S | T },
    { "JUGGLER", JUGGLER_CLASS, S, S, S },
    { "TAMER", 0, S, S, S },
    { "BIRDKEEPER", 0, S, S, S },
    { "BLACKBELT", 0, S, S, S },
    { "OAK", 0, S | T, S | T, S | U | T | M },
    { "PROFOAK", 0, S | T, S | T, S | U | T | M },
    { "CHIEF", 0, S | U, S | U, S | U | T | M },
    { "SCIENTIST", 0, S | U, S | U, S | U | M },
    { "GIOVANNI", 0, S | T, S | T, S | U | T },
    { "ROCKET", 0, S, S, S },
    { "COOLTRAINER", 0, S | T, S | T, S | T | M },
    { "COOLTRAINERM", 0, S | T, S | T, S | T | M },
    { "COOLM", 0, S | T, S | T, S | T | M },
    { "COOLTRAINERF", COOL_F_CLASS, S | T, S | T, S | T | M },
    { "COOLF", COOL_F_CLASS, S | T, S | T, S | T | M },
    { "BRUNO", 0, S, S, S | U | T },
    { "BROCK", 0, S, S, S | T },
    { "MISTY", 0, S | T, S | T, S | T | M },
    { "SURGE", 0, S | T, S, S | U | T },
    { "LTSURGE", 0, S | T, S, S | U | T },
    { "ERIKA", 0, S | T, S | T, S | T | M },
    { "KOGA", 0, S | T, S | T, S | T | M },
    { "BLAINE", 0, S | T, S, S | U | T },
    { "SABRINA", 0, S | T, S, S | T | M },
    { "GENTLEMAN", 0, S | U, S | U, S | U },
    { "RIVAL", 0, S | T, S | T, S | U | T | M },
    { "LORELEI", LORELEI_CLASS, S | U | T, S | U | T, S | U | T | M },
    { "CHANNELER", 0, S, S, S },
    { "AGATHA", AGATHA_CLASS, S, S, S | U | T | M },
    { "LANCE", 0, S | T, S | T, S | U | T | M },
};
#undef S
#undef U
#undef T
#undef M

static struct {
    s32 slot;    // of the Pokémon these two are about
    s32 moved;   // turns it has chosen a move since it came in
    s32 switched; // times its trainer has withdrawn it
} sState;

void ComPoints_Reset(void) {
    sState.slot = NONE;
}

static void Follow(void) {
    if (sState.slot != Com_Slot(US)) {
        sState.slot = Com_Slot(US);
        sState.moved = 0;
        sState.switched = 0;
    }
}

static const TrainerClass* Class(void) {
    static const TrainerClass kUnknown = { "", OTHER_CLASS, STATUS_RULE | TYPE_RULE, STATUS_RULE | TYPE_RULE,
                                           STATUS_RULE | TYPE_RULE };
    const char* from = Com_Trainer(US)->trainerName;
    char name[24];
    s32 i, n = 0;

    for (i = 0; i < 16 && from[i] != 0 && n < (s32) sizeof(name) - 1; i++) {
        if (isalpha((u8) from[i])) {
            name[n++] = toupper((u8) from[i]);
        }
    }
    name[n] = 0;
    for (i = 0; i < ARRAY_COUNT(kClasses); i++) {
        if (strcmp(name, kClasses[i].name) == 0) {
            return &kClasses[i];
        }
    }
    return &kUnknown;
}

static s32 Rules(void) {
    const TrainerClass* c = Class();

    if (RULE_IS(AI_CLASS_RULE_TABLE, EVERY_CLASS_HAS_THE_TYPE_RULE)) {
        return c->everyone;
    }
    if (RULE_IS(AI_CLASS_RULE_TABLE, FOUR_CLASSES_IGNORE_TYPES)) {
        return c->ignoring;
    }
    return RULE_IS(AI_CLASS_RULE_TABLE, THE_FIRST_TABLE) ? c->first : c->ignoring;
}

// ---- switching ----

s32 ComPoints_Switch(void) {
    const BattleMonRuntime* own = Com_Mon(US);
    s32 who = Class()->who;
    s32 expansion = RULE_IS(AI_SWITCH, THE_SAME_THREE_WITH_OTHER_CHANCES);
    s32 i;

    Follow();
    if (who == JUGGLER_CLASS) {
        if (sState.switched >= 3 || Com_Random(255) >= 64) {
            return NONE;
        }
    } else if (who == AGATHA_CLASS) {
        if (sState.switched >= (expansion ? 1 : 2) || Com_Random(255) >= (expansion ? 25 : 20)) {
            return NONE;
        }
    } else if (who == COOL_F_CLASS) {
        if (sState.switched >= 1 || (expansion && Com_Random(255) >= 64) || own->displayHp >= own->maxHp / 5) {
            return NONE;
        }
    } else {
        return NONE;
    }
    for (i = 0; i < TEAM; i++) {
        if (i != Com_Slot(US) && Com_Party(US, i) != NULL && Com_Party(US, i)->hp != 0) {
            sState.switched++;
            sState.slot = i; // (the count belongs to the Pokémon's turn in battle, which this one ends)
            sState.moved = 0;
            sState.switched = 0;
            return i;
        }
    }
    return NONE;
}

// ---- moves ----

// the multiplier of the first row of the type chart that matches, of ten; 16 without one
static s32 FirstRow(s32 type, const BattleMonRuntime* target) {
    const TypeEffectivenessEntry* row;

    for (row = (const TypeEffectivenessEntry*) PortRule_TypeChart(); row->attackType != 0xFF; row++) {
        if (row->attackType == type && (row->defenseType == target->types[0] || row->defenseType == target->types[1])) {
            if (RULE_IS(AI_DEWGONG_TYPE_BLIND, YES_40_OF_THE_TIME) && Class()->who == LORELEI_CLASS &&
                Com_Mon(US)->id == DEWGONG && Com_Random(255) < 102) {
                return 16;
            }
            return row->multiplier;
        }
    }
    return 16;
}

// Is there a move better than one that is resisted: another kind that does damage, or one that ignores the chart
static s32 IsBetter(s32 move, s32 type) {
    const MoveData* data = &gMoveData[move - 1];

    return data->effect == EFFECT_SUPER_FANG || data->effect == EFFECT_SPECIAL_DAMAGE || data->effect == EFFECT_FLY ||
           (data->type != type && data->power != 0);
}

static s32 HasBetterMove(const BattleMonRuntime* own, s32 type) {
    s32 i;

    if (RULE_IS(AI_BETTER_MOVE_SCAN_OVERRUN, UP_TO_255_BYTES_FAR_BEYOND)) {
        // What follows the four moves in the handheld's memory: the DVs of trainers' Pokémon, the level, the five stats
        // and the PP. Read as move numbers until a zero.
        u8 bytes[4 + 2 + 1 + 10 + 4];
        const u16 stats[5] = { own->maxHp, own->modifiedAttack, own->modifiedDefense, own->modifiedSpeed,
                               own->modifiedSpecial };
        s32 n = 0;

        for (i = 0; i < 4; i++) {
            bytes[n++] = own->moves[i];
        }
        bytes[n++] = 0x98;
        bytes[n++] = 0x88;
        bytes[n++] = own->level;
        for (i = 0; i < 5; i++) {
            bytes[n++] = stats[i] >> 8;
            bytes[n++] = stats[i] & 0xFF;
        }
        for (i = 0; i < 4; i++) {
            bytes[n++] = own->pp[i];
        }
        for (i = 0; i < n && bytes[i] != 0; i++) {
            if (bytes[i] <= STRUGGLE && IsBetter(bytes[i], type)) {
                return TRUE;
            }
        }
        return FALSE;
    }
    for (i = 0; i < 4 && own->moves[i] != 0; i++) {
        if (IsBetter(own->moves[i], type)) {
            return TRUE;
        }
    }
    return FALSE;
}

static s32 IsStatusMove(s32 effect) {
    return effect == EFFECT_SLEEP_UNUSED_01 || effect == EFFECT_SLEEP || effect == EFFECT_POISON ||
           effect == EFFECT_PARALYZE;
}

static s32 HasType(const BattleMonRuntime* mon, s32 type) {
    return mon->types[0] == type || mon->types[1] == type;
}

// the fourth rule's trainers also check whether a move can do anything
static s32 WouldFail(const MoveData* data, const BattleMonRuntime* own, const BattleMonRuntime* foe) {
    if (data->effect == EFFECT_DREAM_EATER) {
        return !(foe->pendingStatusCondition & STATUS_SLEEP_MASK);
    }
    if (data->effect == EFFECT_OHKO) {
        return own->modifiedSpeed < foe->modifiedSpeed;
    }
    if (data->power != 0) {
        return FALSE;
    }
    switch (data->effect) {
        case EFFECT_DISABLE:
            return foe->disabledMove != 0;
        case EFFECT_LEECH_SEED:
            return (foe->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED) || HasType(foe, GRASS);
        case EFFECT_FOCUS_ENERGY:
            return (own->volatileStatusFlags & VOLATILE_STATUS_FOCUS_ENERGY) != 0;
        case EFFECT_LIGHT_SCREEN:
            return (own->uniqueStatusFlags & 2) != 0;
        case EFFECT_REFLECT:
            return (own->uniqueStatusFlags & 4) != 0;
        case EFFECT_MIST:
            return (own->volatileStatusFlags & VOLATILE_STATUS_MIST) != 0;
        case EFFECT_CONFUSION:
            return (foe->immobilizedReason & IMMOBILIZED_CONFUSED) != 0;
        case EFFECT_HEAL:
            return own->displayHp == own->maxHp;
        case EFFECT_MIRROR_MOVE:
            return foe->lastMove == 0;
        case EFFECT_POISON:
            return HasType(foe, POISON) || foe->pendingStatusCondition != 0;
        case EFFECT_PARALYZE:
            return (data->type == ELECTRIC && HasType(foe, GROUND)) || foe->pendingStatusCondition != 0;
        case EFFECT_SLEEP:
            return foe->pendingStatusCondition != 0;
        default:
            return FALSE;
    }
}

static s32 IsSetUp(s32 effect, s32 expansion) {
    if (!expansion) { // two runs of effect numbers, which hold more than the stat moves
        return (effect >= EFFECT_ATTACK_UP1 && effect < EFFECT_BIDE) ||
               (effect >= EFFECT_ATTACK_UP2 && effect < EFFECT_POISON);
    }
    return effect == EFFECT_LEECH_SEED || effect == EFFECT_FOCUS_ENERGY || effect == EFFECT_REFLECT ||
           effect == EFFECT_LIGHT_SCREEN || effect == EFFECT_SUBSTITUTE ||
           (effect >= EFFECT_ATTACK_UP1 && effect <= EFFECT_EVASION_UP1) ||
           (effect >= EFFECT_ATTACK_DOWN1 && effect <= EFFECT_EVASION_DOWN1) ||
           (effect >= EFFECT_ATTACK_UP2 && effect <= EFFECT_EVASION_UP2) ||
           (effect >= EFFECT_ATTACK_DOWN2 && effect <= EFFECT_EVASION_DOWN2);
}

s32 ComPoints_Move(void) {
    const BattleMonRuntime* own = Com_Mon(US);
    const BattleMonRuntime* foe = Com_Mon(FOE);
    s32 expansion = RULE_IS(AI_MOVE_CHOICE, THE_SAME_SYSTEM_WITH_A_FOURTH);
    s32 rules, i, best = 255, count = 0, pick;
    s32 score[4];

    Follow();
    rules = Rules();
    if (!expansion) {
        rules &= ~MORE_RULE;
    }
    for (i = 0; i < 4; i++) {
        const MoveData* data;

        if (own->moves[i] == 0 || own->moves[i] >= STRUGGLE) {
            score[i] = 255;
            continue;
        }
        data = &gMoveData[own->moves[i] - 1];
        score[i] = 10;
        if (own->moves[i] == own->disabledMove || (own->pp[i] & 0x3F) == 0) {
            score[i] += 0x50;
        }
        if (rules & STATUS_RULE) {
            if (expansion ? WouldFail(data, own, foe) ||
                                (data->power == 0 && IsStatusMove(data->effect) && foe->pendingStatusCondition != 0)
                          : foe->pendingStatusCondition != 0 && data->power == 0 && IsStatusMove(data->effect)) {
                score[i] += 5;
            }
        }
        // the second move since it came in; the expansion's trainers do it on the first
        if ((rules & SETUP_RULE) && sState.moved == (expansion ? 0 : 1) && IsSetUp(data->effect, expansion)) {
            score[i]--;
        }
        if ((rules & TYPE_RULE) && !(expansion && data->power == 0)) {
            s32 row = FirstRow(data->type, foe);

            // the expansion compares with ten where "no row" is 16, so a neutral attack counts as super effective
            if (expansion ? row > 10 : row > 16) {
                score[i]--;
                if (expansion && data->effect == EFFECT_DRAIN_HP && own->displayHp < own->maxHp / 2) {
                    score[i]--;
                }
            } else if (row < (expansion ? 10 : 16) && HasBetterMove(own, data->type)) {
                score[i]++;
            }
        }
        if (rules & MORE_RULE) {
            if (data->effect == EFFECT_DREAM_EATER) {
                if (foe->pendingStatusCondition & STATUS_SLEEP_MASK) {
                    score[i] -= 2;
                }
            } else if (data->power == 0) {
                if (data->effect == EFFECT_HEAL) {
                    score[i] -= own->displayHp < own->maxHp / 2;
                } else if (data->effect == EFFECT_SLEEP || data->effect == EFFECT_POISON ||
                           data->effect == EFFECT_PARALYZE || data->effect == EFFECT_CONFUSION) {
                    score[i]--;
                }
            }
        }
    }
    sState.moved++;
    for (i = 0; i < 4; i++) {
        if (score[i] < best) {
            best = score[i];
            count = 0;
        }
        count += score[i] == best;
    }
    if (count == 0 || best == 255) {
        return 0;
    }
    pick = Com_Random(count - 1);
    for (i = 0; i < 4; i++) {
        if (score[i] == best && pick-- == 0) {
            break;
        }
    }
    return Com_CanUse(own, i) ? i : Com_AnyMove(own);
}

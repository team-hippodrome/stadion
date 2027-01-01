// A computer opponent that goes down a fixed list of priorities, in place of the engine's own, which gives every move a
// score. It picks its team, its switches and its moves; each of the three is a rule of its own, so any can be combined
// with the engine's.
//
// What it knows of the player: the species and levels of the team, HP, status and stat stages, and a move once it was
// used. Stats are worked out from the species with average DVs, and until four moves are known it expects any attack
// that the species can learn.
//
// The places where the original has a slip that decides something are marked "sic".
#include "com.h"
#include "rule_answers.h"
#include "math.h"
#include "pokemon.h"
#include "src/gb_data.h"
#include "src/pokemon_stats.h"
#include "StadionPort.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

#define SLOTS 12         // six of either trainer of a tag team
#define TEAM 6
#define MAX_STAGE 13
#define NORMAL_STAGE 7
#define EVASION 5        // statChanges
#define NONE (-1)

typedef struct Fighter {
    BattleMonRuntime mon; // as far as the computer knows it
    u32 level_up_attacks; // that its species learns, a bit each of kLevelUpAttacks
    s32 party_bit;
    s32 pick_score;
    s32 known_moves;      // moves before an empty slot or Mimic
    s32 toxic_turns;
    s32 rest_turns;       // of its sleep, if that comes from Rest
    s32 hp_before, damage_taken;
    s32 outsped, seeded;  // party bits of the opponents it moved before, and used Leech Seed on
    u8 last_moves[3];     // the newest first
} Fighter;

typedef struct Side {
    Fighter fighters[SLOTS];
    BattleMon* party[SLOTS]; // NULL: no such Pokémon
} Side;

static struct {
    s32 ready;
    Side com, player;
    Fighter *own, *foe; // the two in battle
    s32 player_slot;
    f32 switch_margin;  // by how much a teammate's match-up must be better to be worth a switch
    s32 choice;         // the last one: a move slot, or 4 + a party slot
} sCom;

static s32 Percent(void) {
    return BattleAI_RandomBelowInclusive(99);
}

// ---- the difficulty ----

enum { BEST, SOME_LUCK, LUCKY_TEAM, RANDOM_MOVES };

static s32 Level(void) {
    if (gSessionContext.mode == SESSION_MODE_ANYTHING_GOES) { // Hard, Normal, Easy
        return gSessionContext.aiDifficulty <= LUCKY_TEAM ? gSessionContext.aiDifficulty : BEST;
    }
    return (gSessionContext.ruleCategory == RULE_CATEGORY_PETIT_CUP ||
            gSessionContext.ruleCategory == RULE_CATEGORY_PIKA_CUP)
               ? SOME_LUCK
               : BEST;
}

// ---- small questions ----

static s32 IsAny(s32 move, const u8* moves) { // the list ends with 0
    for (; *moves != 0; moves++) {
        if (*moves == move) {
            return TRUE;
        }
    }
    return FALSE;
}

static const u8 kSleepMoves[] = { SING, SLEEP_POWDER, HYPNOSIS, LOVELY_KISS, SPORE, 0 };
static const u8 kHealingMoves[] = { RECOVER, SOFTBOILED, REST, 0 };
static const u8 kExplosions[] = { SELFDESTRUCT, EXPLOSION, 0 };
static const u8 kStatRaises[] = { SWORDS_DANCE, GROWTH,       MEDITATE, AGILITY, DOUBLE_TEAM, HARDEN,  MINIMIZE,
                                  WITHDRAW,     DEFENSE_CURL, BARRIER,  AMNESIA, ACID_ARMOR,  SHARPEN, 0 };
static const u8 kStatCuts[] = { SAND_ATTACK, TAIL_WHIP,   LEER,    GROWL, STRING_SHOT,
                                SCREECH,     SMOKESCREEN, KINESIS, FLASH, 0 };

static s32 HasType(const Fighter* f, s32 type) {
    return f->mon.types[0] == type || f->mon.types[1] == type;
}

static s32 HpPercent(const Fighter* f) {
    s32 percent;

    if (f->mon.displayHp == 0 || f->mon.maxHp == 0) {
        return 0;
    }
    percent = f->mon.displayHp * 100 / f->mon.maxHp;
    return percent != 0 ? percent : 1;
}

static s32 CountUnfainted(const Side* side) {
    s32 i, count = 0;

    for (i = 0; i < SLOTS; i++) {
        count += side->party[i] != NULL && side->fighters[i].mon.displayHp != 0;
    }
    return count;
}

static s32 CanUse(const Fighter* f, s32 move) {
    s32 i;

    for (i = 0; i < 4 && f->mon.moves[i] != 0; i++) {
        if (f->mon.moves[i] == move && (f->mon.pp[i] & 0x3F) && f->mon.disabledMove != move) {
            return TRUE;
        }
    }
    return FALSE;
}

// the first slot with a usable move of the list
static s32 SlotOf(const Fighter* f, const u8* moves) {
    s32 i;

    for (i = 0; i < 4 && f->mon.moves[i] != 0; i++) {
        if (IsAny(f->mon.moves[i], moves) && CanUse(f, f->mon.moves[i])) {
            return i;
        }
    }
    return NONE;
}

static s32 MovesFirst(const Fighter* f, const Fighter* other) {
    return (f->outsped & other->party_bit) || f->mon.modifiedSpeed > other->mon.modifiedSpeed;
}

// the other is in the air or underground, and out of reach this turn
static s32 OutOfReach(const Fighter* f, const Fighter* other) {
    return (other->mon.immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE) && MovesFirst(f, other);
}

static s32 FoeHasSubstitute(void) {
    return sCom.foe->mon.volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE;
}

// the stat that a move with this effect raises or cuts, as an index of statChanges
static s32 RaisedStat(s32 effect) {
    return (effect - EFFECT_ATTACK_UP1) & 7;
}

static s32 CutStat(s32 effect) {
    if (effect >= EFFECT_ATTACK_DOWN_33_PERCENT) {
        return (effect - EFFECT_ATTACK_DOWN_33_PERCENT) & 7;
    }
    return (effect >= EFFECT_ATTACK_DOWN2 ? effect - EFFECT_ATTACK_DOWN2 : effect - EFFECT_ATTACK_DOWN1) & 7;
}

static s32 SleepClauseAllows(const Side* side) {
    s32 i;

    if (side == &sCom.player && (sCom.foe->mon.pendingStatusCondition & STATUS_SLEEP_MASK)) {
        return FALSE;
    }
    for (i = 0; i < SLOTS; i++) {
        const Fighter* f = &side->fighters[i];

        if (side->party[i] != NULL && f->mon.displayHp != 0 && (f->mon.pendingStatusCondition & STATUS_SLEEP_MASK) &&
            f->rest_turns == 0) {
            return FALSE;
        }
    }
    return TRUE;
}

// ---- what a move does ----

static const u8 kCountedTwice[] = { DOUBLESLAP, COMET_PUNCH, BIND,         DOUBLE_KICK, FURY_ATTACK, WRAP,       TWINEEDLE, PIN_MISSILE,
                                    FIRE_SPIN,  MOVE_CLAMP,  SPIKE_CANNON, BARRAGE,     FURY_SWIPES, BONEMERANG, 0 };
static const u8 kCriticalMoves[] = { KARATE_CHOP, RAZOR_LEAF, CRABHAMMER, SLASH, 0 };
static const u8 kChargedMoves[] = { RAZOR_WIND, SOLARBEAM, SKULL_BASH, SKY_ATTACK, 0 };
static const u8 kNoDamage[] = { LEECH_SEED, SLEEP_POWDER, THUNDER_WAVE, HYPNOSIS,    TELEPORT, DOUBLE_TEAM, RECOVER, MINIMIZE,
                                CONFUSE_RAY, REFLECT,     SELFDESTRUCT, SOFTBOILED,  LOVELY_KISS, EXPLOSION, REST, 0 };

static s32 KnowsMove(const Fighter* f, s32 move) {
    return f->mon.moves[0] == move || f->mon.moves[1] == move || f->mon.moves[2] == move || f->mon.moves[3] == move;
}

// without a critical hit and with the highest random factor
static s32 DamageOf(Fighter* f, Fighter* target, s32 move) {
    s32 damage = BattleAI_PredictPlainDamage(&f->mon, &target->mon, move);

    if (IsAny(move, kNoDamage) ||
        (move == DREAM_EATER && !(target->mon.pendingStatusCondition & STATUS_SLEEP_MASK))) {
        return 0;
    }
    if (damage >= 6 && target->mon.statChanges[EVASION] >= 8 &&
        Percent() >= 140 - 10 * target->mon.statChanges[EVASION]) {
        return 1;
    }
    if (IsAny(move, kCountedTwice)) {
        return damage * 2;
    }
    if (IsAny(move, kCriticalMoves)) {
        return damage + damage / 2 + damage / 4;
    }
    if (IsAny(move, kChargedMoves) && (f->mon.modifiedSpeed < target->mon.modifiedSpeed ||
                                       KnowsMove(target, FLY) || KnowsMove(target, DIG))) {
        return 10;
    }
    if ((move == FISSURE && HasType(target, FLYING)) ||
        ((move == GUILLOTINE || move == HORN_DRILL) && HasType(target, GHOST))) {
        return 0;
    }
    return damage;
}

// percent, with the bonus for the user's own type
static s32 TypeMultiplier(const Fighter* f, Fighter* target, s32 move) {
    s32 type = gMoveData[move - 1].type;

    if (gMoveData[move - 1].power == 0) {
        return 100;
    }
    return (s32) ((HasType(f, type) ? 150 : 100) * Battle_GetTypeEffectiveness(type, &target->mon) + 0.01f);
}

// ---- what the player's Pokémon may know ----

// These besides the attacks from TMs and HMs
static const u8 kLevelUpAttacks[] = { AURORA_BEAM, FLAMETHROWER, THUNDERPUNCH, SLASH,       CRABHAMMER, PSYBEAM,
                                      HEADBUTT,    WATERFALL,    SLAM,         HORN_ATTACK, JUMP_KICK,  HI_JUMP_KICK,
                                      TRI_ATTACK,  DRILL_PECK,   HYDRO_PUMP,   PETAL_DANCE, HYPER_FANG, DIZZY_PUNCH,
                                      STOMP,       SLUDGE,       BONE_CLUB,    FIRE_PUNCH,  ICE_PUNCH };

static u32 LevelUpAttacks(s32 species) {
    SpeciesLevelUpLearnset learnset;
    u32 known = 0;
    s32 i, k;

    Battle_DmaLoadLevelUpLearnset(species, (uintptr_t) &learnset);
    for (k = 0; k < ARRAY_COUNT(kLevelUpAttacks); k++) {
        for (i = 0; i < 10; i++) {
            if (learnset.levels[i] != 0 && learnset.moves[i] == kLevelUpAttacks[k]) {
                known |= 1 << k;
            }
        }
        for (i = 0; i < 4; i++) {
            if (gSpeciesData[species - 1].startingMoves[i] == kLevelUpAttacks[k]) {
                known |= 1 << k;
            }
        }
    }
    return known;
}

// the most that f can do to target. Its moves when they are all known, else whatever it could have learned.
static s32 BestDamage(Fighter* f, Fighter* target) {
    s32 i, move, best = 0;

    if (f->mon.moves[3] != 0 || f < &sCom.player.fighters[0] || f >= &sCom.player.fighters[SLOTS]) {
        for (i = 0; i < 4 && f->mon.moves[i] != 0; i++) {
            if (CanUse(f, f->mon.moves[i])) {
                best = MAX(best, DamageOf(f, target, f->mon.moves[i]));
            }
        }
        return best;
    }
    for (i = 0; i < 55 + ARRAY_COUNT(kLevelUpAttacks); i++) {
        if (i < 55) {
            move = Move_GetIdFromTableIndex(i); // TM01-TM50, HM01-HM05
            if (!KnowsMove(f, move) && !(gSpeciesData[f->mon.id - 1].tmHmLearnset[i / 8] >> (i % 8) & 1)) {
                continue;
            }
        } else {
            move = kLevelUpAttacks[i - 55];
            if (!KnowsMove(f, move) && !(f->level_up_attacks >> (i - 55) & 1)) {
                continue;
            }
        }
        if (gMoveData[move - 1].power != 0 && move != PAY_DAY && move != COUNTER) {
            best = MAX(best, DamageOf(f, target, move)); // (an explosion counts as nothing)
        }
    }
    return best;
}

// ---- the two teams ----

static s32 StatFromSpecies(s32 base, s32 level) {
    return (((s32) sqrtf(65535.0f) / 4 + base * 2) * level) / 100 + 5;
}

static void Load(Fighter* f, BattleMon* mon, s32 slot, s32 known) {
    s32 i;

    bzero(f, sizeof(*f));
    f->party_bit = 1 << slot;
    f->mon.id = mon->species.id;
    f->mon.level = mon->level;
    f->mon.types[0] = mon->type1;
    f->mon.types[1] = mon->type2;
    for (i = 0; i < 8; i++) {
        f->mon.statChanges[i] = NORMAL_STAGE;
    }
    for (i = 0; i < 4 && mon->moves[i] != 0 && mon->moves[i] != MIMIC; i++) {}
    f->known_moves = i;
    if (known) {
        f->mon.displayHp = f->hp_before = mon->hp;
        f->mon.maxHp = mon->maxHp;
        f->mon.pendingStatusCondition = mon->statusCondition;
        f->mon.modifiedAttack = mon->attack;
        f->mon.modifiedDefense = mon->defense;
        f->mon.modifiedSpeed = mon->speed;
        f->mon.modifiedSpecial = mon->special;
        _bcopy(mon->moves, f->mon.moves, 4);
        _bcopy(mon->pp, f->mon.pp, 4);
    } else {
        const SpeciesData* species = &gSpeciesData[mon->species.id - 1];

        f->mon.maxHp = StatFromSpecies(species->baseHitPoints, mon->level) + mon->level + 5;
        f->mon.displayHp = f->mon.maxHp;
        f->mon.modifiedAttack = StatFromSpecies(species->baseAttack, mon->level);
        f->mon.modifiedDefense = StatFromSpecies(species->baseDefense, mon->level);
        f->mon.modifiedSpeed = StatFromSpecies(species->baseSpeed, mon->level);
        f->mon.modifiedSpecial = StatFromSpecies(species->baseSpecial, mon->level);
        f->level_up_attacks = LevelUpAttacks(mon->species.id);
    }
}

static void LoadTeam(Side* side, s32 first, TeamRoster* trainer, s32 count, s32 known) {
    s32 i;

    for (i = 0; trainer != NULL && i < MIN(count, TEAM); i++) {
        BattleMon* mon = &trainer->pokemonPicked[i];

        if (mon->species.id != 0 && mon->hp != 0 && mon->maxHp != 0 && mon->level != 0) {
            side->party[first + i] = mon;
            Load(&side->fighters[first + i], mon, first + i, known);
        }
    }
}

// The one that leaves battle: no stages, no effects.
static void Reset(Fighter* f, const BattleMon* mon) {
    s32 i;

    f->mon.unk_4A = f->mon.unk_4B = 0;
    f->mon.immobilizedReason = f->mon.volatileStatusFlags = f->mon.uniqueStatusFlags = 0;
    f->mon.disabledMoveState = f->mon.disabledMove = f->mon.scaleResize = 0;
    f->mon.modifiedAttack = mon->attack;
    f->mon.modifiedDefense = mon->defense;
    f->mon.modifiedSpeed = mon->speed;
    f->mon.modifiedSpecial = mon->special;
    for (i = 0; i < 8; i++) {
        f->mon.statChanges[i] = NORMAL_STAGE;
    }
}

// ---- choosing the team ----

static const u8 kTeamAttacks[] = {
    FLAMETHROWER, THUNDER,   SLASH,       PSYCHIC_M,    EARTHQUAKE, THUNDERBOLT, HEADBUTT,  FLY,        SELFDESTRUCT,
    EXPLOSION,    FIRE_BLAST, TRI_ATTACK, DRILL_PECK,   SURF,       BODY_SLAM,   HYDRO_PUMP, HYPER_BEAM, RAZOR_LEAF,
    BLIZZARD,     STOMP,     MEGA_DRAIN,  MEGA_KICK,    DREAM_EATER, ICE_BEAM,   CONFUSE_RAY, SPORE,     HYPNOSIS,
    THUNDER_WAVE, TOXIC,     SLEEP_POWDER, REST,        BARRIER,    LIGHT_SCREEN, LEECH_SEED, REFLECT,   LOVELY_KISS,
    SING,         DOUBLE_TEAM, BIDE,      MINIMIZE,     SWORDS_DANCE, FLASH,     SUBSTITUTE, 0
};

static s32 AccuracyOf(s32 move) { // when the team is picked
    return gMoveData[RULE_IS(AI_WRONG_MOVE_ACCURACY_INDEX, THAT_OF_THE_NEXT_MOVE) ? move : move - 1].accuracy;
}

static s32 MatchupScore(Fighter* f, Fighter* target) {
    s32 i, accuracy, score = 32768 + 16384 + 8192 + 4096; // (in battle: healthy, not frozen, badly poisoned or asleep)

    if (SlotOf(f, kHealingMoves) != NONE) {
        score += 512;
    }
    if (HasType(f, ICE) || HasType(f, POISON)) {
        score += 512;
    }
    if (f->mon.modifiedSpeed > target->mon.modifiedSpeed) {
        score += 768;
    }
    for (i = 0; i < 4 && f->mon.moves[i] != 0; i++) {
        s32 move = f->mon.moves[i];

        if (IsAny(move, kTeamAttacks) && CanUse(f, move)) {
            accuracy = AccuracyOf(move);
            score += TypeMultiplier(f, target, move) * 8 / 100 * (accuracy * accuracy / 650) / 100;
        }
    }
    return score;
}

static s32 PickLuck(void) {
    return (Percent() & 0xF) * 400;
}

static s32 SpeciesBonus(const Fighter* f, s32 level) {
    s32 i, bonus = 0;

    if (level != BEST && (f->mon.id == DITTO || f->mon.id == EXEGGUTOR || f->mon.id == PINSIR)) {
        bonus = 1000;
    }
    if (f->mon.id == DUGTRIO) {
        for (i = 0; i < SLOTS; i++) {
            const Fighter* foe = &sCom.player.fighters[i];

            if (sCom.player.party[i] != NULL && (HasType(foe, ELECTRIC) || HasType(foe, POISON))) {
                bonus = 5000;
            }
        }
    }
    if (level == BEST && f->mon.id != DITTO) {
        bonus += 50000;
    }
    return bonus;
}

// The highest sum of levels of a cup's three Pokémon; the computer also stays within five levels of it.
static s32 LevelSum(void) {
    switch (gSessionContext.ruleCategory) {
        case RULE_CATEGORY_NINTENDO_CUP_97:
            return 155;
        case RULE_CATEGORY_NINTENDO_CUP_98:
        case RULE_CATEGORY_NINTENDO_CUP_99:
#if !defined(VERSION_JP)
            if (!Port_NcAvailable()) {
                return 155;
            }
#endif
            return 0;
        case RULE_CATEGORY_PETIT_CUP:
            return 80;
        case RULE_CATEGORY_PIKA_CUP:
            return 50;
        default:
            return 0;
    }
}

static s32 FitsLevelSum(const u8* order, s32 picked, s32 next) {
    s32 i, sum, most = LevelSum();

    if (most == 0 || picked == 0 || picked >= 3) {
        return TRUE;
    }
    sum = sCom.com.fighters[order[0]].mon.level + sCom.com.fighters[next].mon.level;
    if (picked == 2) {
        sum += sCom.com.fighters[order[1]].mon.level;
        return sum <= most && sum >= most - 5;
    }
    for (i = 0; i < TEAM; i++) { // is there a third one for these two
        s32 all = sum + sCom.com.fighters[i].mon.level;

        if (sCom.com.party[i] != NULL && i != order[0] && i != next && all <= most && all >= most - 5) {
            return TRUE;
        }
    }
    return FALSE;
}

// Fills order with the party slots of count Pokémon, the lead first; if it finds no team, order stays as it is.
void PortRule_ComPicksTeam(TeamRoster* player, TeamRoster* partner, TeamRoster* com, u8* order, s32 count) {
    s32 i, k, n, best, lead = 0, taken = 0;
    s32 level = Level();
    u8 picks[TEAM];
    f32 ratio, best_ratio = 0.0f;

    sCom.ready = FALSE;
    if (Com_PicksByOthers(player, partner, com, order, count)) {
        return;
    }
    if (!RULE_IS(AI_TRAINER_SPECIFIC_PICKS, BY_MATCH_UP_WITH_SPECIAL_RULES)) {
        return;
    }
    bzero(&sCom, sizeof(sCom));
    LoadTeam(&sCom.com, 0, com, com->rosterInfo->numberOfPokemonCanBePicked, TRUE);
    LoadTeam(&sCom.player, 0, player, player->rosterInfo->numberOfPokemonCanBePicked, FALSE);
    LoadTeam(&sCom.player, TEAM, partner, partner != NULL ? partner->rosterInfo->numberOfPokemonCanBePicked : 0, FALSE);

    count = MIN(count, TEAM);
    for (n = 0; n < count; n++) {
        best = NONE;
        for (i = 0; i < TEAM; i++) {
            Fighter* f = &sCom.com.fighters[i];

            if (sCom.com.party[i] == NULL || (taken >> i & 1)) {
                continue;
            }
            f->pick_score = 0;
            for (k = 0; k < SLOTS; k++) {
                if (sCom.player.party[k] != NULL) {
                    f->pick_score += MatchupScore(f, &sCom.player.fighters[k]);
                }
            }
            if (Percent() < 40) {
                f->pick_score += PickLuck();
            }
            if (level >= LUCKY_TEAM) {
                f->pick_score += Percent() * 1000;
            } else if (level == SOME_LUCK) {
                f->pick_score += PickLuck();
            }
            f->pick_score += SpeciesBonus(f, level);
            if ((level != BEST || FitsLevelSum(picks, n, i)) &&
                (best == NONE || f->pick_score > sCom.com.fighters[best].pick_score)) {
                best = i;
            }
        }
        if (best == NONE) {
            return;
        }
        picks[n] = best;
        taken |= 1 << best;
    }

    // Half of the time the one with the best damage ratio leads
    for (n = 0; n < count; n++) {
        ratio = 0.0f;
        for (k = 0; k < SLOTS; k++) {
            if (sCom.player.party[k] != NULL) {
                s32 taking = BestDamage(&sCom.player.fighters[k], &sCom.com.fighters[picks[n]]);

                ratio += taking == 0
                             ? 2.0f
                             : (f32) BestDamage(&sCom.com.fighters[picks[n]], &sCom.player.fighters[k]) / (f32) taking;
            }
        }
        if (ratio > best_ratio) {
            best_ratio = ratio;
            lead = n;
        }
    }
    if (lead != 0 && Percent() < 50) {
        u8 first = picks[lead];

        picks[lead] = picks[0];
        picks[0] = first;
    }
    for (n = 0; n < count; n++) {
        order[n] = picks[n];
    }
}

// ---- switching ----

static s32 Explosion(const Fighter* f) {
    return OutOfReach(f, sCom.foe) ? NONE : SlotOf(f, kExplosions);
}

// the opponent, until its four moves are known, by its species
static s32 MayHaveSleepMove(void) {
    static const u8 kEarly[] = { CLEFAIRY,   LAPRAS,  CHANSEY, CLEFABLE, WIGGLYTUFF, JIGGLYPUFF, BELLSPROUT,
                                 WEEPINBELL, VICTREEBEL, BUTTERFREE, ODDISH, GLOOM, VILEPLUME, GENGAR,
                                 GASTLY,     HAUNTER, POLIWAG, POLIWHIRL, POLIWRATH, DROWZEE,  HYPNO,
                                 EXEGGCUTE,  JYNX,    PARASECT, PARAS,    0 };
    static const u8 kFromLevel50[] = { VENONAT, VENOMOTH, EXEGGCUTE, EXEGGUTOR, BULBASAUR, IVYSAUR, VENUSAUR, TANGELA, 0 };

    return SlotOf(sCom.foe, kSleepMoves) != NONE ||
           (sCom.foe->mon.moves[3] == 0 &&
            (IsAny(sCom.foe->mon.id, kEarly) || (sCom.foe->mon.level >= 50 && IsAny(sCom.foe->mon.id, kFromLevel50))));
}

// The party slot it wants in battle, which can be the present one, or NONE
static s32 WantedPokemon(void) {
    s32 i, demands, best = NONE, must = FALSE;
    f32 ratio[TEAM], to_beat = 0.0f;
    Fighter* own = sCom.own;

    if (own->mon.displayHp == 0 || (own->mon.pendingStatusCondition & STATUS_FREEZE) ||
        (own->mon.uniqueStatusFlags & 1 /* badly poisoned */) ||
        ((own->mon.pendingStatusCondition & STATUS_SLEEP_MASK) && own->mon.statChanges[EVASION] < 10)) {
        must = TRUE;
    }
    for (i = 0; i < TEAM; i++) {
        if (sCom.com.party[i] != NULL) {
            s32 taking = BestDamage(sCom.foe, &sCom.com.fighters[i]);

            ratio[i] =
                taking == 0 ? 255.0f : (f32) BestDamage(&sCom.com.fighters[i], sCom.foe) / (f32) taking;
            if (own == &sCom.com.fighters[i]) {
                to_beat = ratio[i];
            }
        }
    }

    // Each round drops one demand, until somebody meets the rest. Without need there is only the first round.
    for (demands = 0; demands == 0 || (must && best == NONE); demands++) {
        if (must && demands == 2) {
            to_beat = -1.0f;
        }
        for (i = 0; i < TEAM; i++) {
            Fighter* f = &sCom.com.fighters[i];

            if (sCom.com.party[i] == NULL || f->mon.displayHp == 0 ||
                (demands < 1 && (ratio[i] - to_beat < sCom.switch_margin || HpPercent(f) < 40)) ||
                (demands < 3 && ratio[i] < to_beat) ||
                (demands < 4 && (f->mon.pendingStatusCondition & STATUS_SLEEP_MASK)) ||
                (demands < 5 && (f->mon.uniqueStatusFlags & 1)) ||
                (demands < 6 && must && Explosion(f) == NONE) ||
                (demands < 7 && must && !MovesFirst(f, sCom.foe)) || (demands < 8 && HpPercent(f) < 55) ||
                (demands < 9 && (f->mon.pendingStatusCondition & STATUS_FREEZE))) {
                continue;
            }
            sCom.switch_margin = 10.0f;
            best = i;
            to_beat = ratio[i] - sCom.switch_margin; // sic: any later one that beats this passes the first demand
        }
        if (demands > 9) {
            break;
        }
    }
    if (!must && Percent() < 70 && SleepClauseAllows(&sCom.com) && MayHaveSleepMove()) {
        return NONE; // no new Pokémon to put to sleep
    }
    return best;
}

// ---- moves ----

// the strongest move, if it does more than this share of the opponent's HP
static s32 StrongestMove(s32 percent) {
    s32 i, damage, best = NONE, most = -1;

    for (i = 0; i < 4 && sCom.own->mon.moves[i] != 0; i++) {
        if (CanUse(sCom.own, sCom.own->mon.moves[i])) {
            damage = DamageOf(sCom.own, sCom.foe, sCom.own->mon.moves[i]);
            if (damage > most) {
                most = damage;
                best = i;
            }
        }
    }
    if (sCom.foe->mon.displayHp != 0 && most * 9 / 10 * 100 / sCom.foe->mon.displayHp > percent) {
        return best;
    }
    return NONE;
}

static s32 HealingMove(void) {
    s32 i;
    Fighter* own = sCom.own;

    if ((own->mon.uniqueStatusFlags & 1) || own->damage_taken > own->mon.maxHp / 2 ||
        IsAny(own->last_moves[0], kHealingMoves) || HpPercent(own) >= 40) {
        return NONE;
    }
    for (i = 0; i < 4 && own->mon.moves[i] != 0; i++) {
        s32 move = own->mon.moves[i];

        if (IsAny(move, kHealingMoves) && CanUse(own, move) &&
            (move != REST || (own->last_moves[1] != REST && own->last_moves[2] != REST))) {
            return i;
        }
    }
    return NONE;
}

static s32 StatRaise(s32 below_stage) {
    s32 i;
    Fighter* own = sCom.own;

    for (i = 0; i < 4 && own->mon.moves[i] != 0; i++) {
        s32 move = own->mon.moves[i];

        if (IsAny(move, kStatRaises) && CanUse(own, move) &&
            own->mon.statChanges[RaisedStat(gMoveData[move - 1].effect)] < below_stage) {
            return i;
        }
    }
    return NONE;
}

// while the opponent is out of reach
static s32 SetupMove(void) {
    static const u8 kIdle[] = { COUNTER, BIDE, MIRROR_MOVE, SPLASH, 0 };
    static const u8 kSubstitute[] = { SUBSTITUTE, 0 };
    s32 raise = StatRaise(9), idle = SlotOf(sCom.own, kIdle), doll = NONE;

    if (!FoeHasSubstitute() && HpPercent(sCom.own) >= 51) {
        doll = SlotOf(sCom.own, kSubstitute);
    }
    // whichever stands first
    if (raise == NONE || (idle != NONE && idle < raise)) {
        raise = idle;
    }
    return raise == NONE || (doll != NONE && doll < raise) ? doll : raise;
}

static s32 ToxicOrLeechSeed(void) {
    static const u8 kToxic[] = { TOXIC, 0 }, kSeed[] = { LEECH_SEED, 0 };
    s32 move;

    if (FoeHasSubstitute() || sCom.own->last_moves[0] == TOXIC) {
        return NONE;
    }
    move = StrongestMove(HpPercent(sCom.foe) * 5 / 4);
    if (move != NONE) {
        return move;
    }
    if (sCom.foe->mon.pendingStatusCondition == 0 && !HasType(sCom.foe, POISON)) {
        move = SlotOf(sCom.own, kToxic);
    }
    if (move == NONE && (sCom.foe->mon.pendingStatusCondition & STATUS_POISON) &&
        !(sCom.own->seeded & sCom.foe->party_bit) && !HasType(sCom.foe, GRASS)) {
        move = SlotOf(sCom.own, kSeed);
    }
    return move;
}

static s32 StatCut(void) {
    s32 i;
    Fighter* own = sCom.own;

    if (FoeHasSubstitute() || (sCom.foe->mon.volatileStatusFlags & VOLATILE_STATUS_MIST)) {
        return NONE;
    }
    for (i = 0; i < 4 && own->mon.moves[i] != 0; i++) {
        s32 move = own->mon.moves[i];

        if (IsAny(move, kStatCuts) && CanUse(own, move) && own->last_moves[0] != move &&
            sCom.foe->mon.statChanges[CutStat(gMoveData[move - 1].effect)] >= 6) {
            return i;
        }
    }
    return NONE;
}

static s32 ParalysisOrSleep(void) {
    static const u8 kParalysis[] = { THUNDER_WAVE, STUN_SPORE, GLARE, 0 };
    s32 i, move;
    Fighter *own = sCom.own, *foe = sCom.foe;

    if (foe->mon.pendingStatusCondition != 0 || OutOfReach(own, foe) || HpPercent(foe) < 30 || HpPercent(own) < 30) {
        return NONE;
    }
    move = SlotOf(own, kParalysis);
    if (move != NONE && !(own->mon.moves[move] == THUNDER_WAVE && HasType(foe, GROUND))) {
        return move;
    }
    if (!SleepClauseAllows(&sCom.player) || IsAny(own->last_moves[0], kSleepMoves)) {
        return NONE;
    }
    for (i = 0; i < 4 && own->mon.moves[i] != 0; i++) {
        move = own->mon.moves[i];
        if (IsAny(move, kSleepMoves) && CanUse(own, move) && (move == SPORE || foe->mon.statChanges[EVASION] < 9)) {
            return i;
        }
    }
    return NONE;
}

static s32 Between(s32 value, s32 low, s32 high) {
    return value >= low && value <= high;
}

// The last resort: whether a move would do anything at all now
static s32 IsUseful(s32 move) {
    s32 i;
    s32 effect = gMoveData[move - 1].effect;
    BattleMonRuntime *own = &sCom.own->mon, *foe = &sCom.foe->mon;
    s32 out_of_reach = OutOfReach(sCom.own, sCom.foe);

    if (TypeMultiplier(sCom.own, sCom.foe, move) == 0) {
        return FALSE;
    }
    if (Between(effect, EFFECT_ATTACK_UP1, EFFECT_EVASION_UP1) || Between(effect, EFFECT_ATTACK_UP2, EFFECT_EVASION_UP2)) {
        return foe->statChanges[RaisedStat(effect)] != MAX_STAGE; // sic: the opponent's
    }
    if (Between(effect, EFFECT_ATTACK_DOWN1, EFFECT_EVASION_DOWN1) ||
        Between(effect, EFFECT_ATTACK_DOWN2, EFFECT_EVASION_DOWN2)) {
        return !FoeHasSubstitute() && !(foe->volatileStatusFlags & VOLATILE_STATUS_MIST) && !out_of_reach &&
               foe->statChanges[CutStat(effect)] != 1;
    }
    switch (effect) {
        case EFFECT_SWITCH_AND_TELEPORT:
            return FALSE;
        case EFFECT_POISON:
            return !FoeHasSubstitute() && !HasType(sCom.foe, POISON) && foe->pendingStatusCondition == 0 &&
                   !out_of_reach;
        case EFFECT_DRAIN_HP:
            return !FoeHasSubstitute() && !out_of_reach;
        case EFFECT_EXPLODE:
        case EFFECT_CONVERSION:
        case EFFECT_MIMIC:
            return !out_of_reach;
        case EFFECT_BURN_10_PERCENT:
        case EFFECT_FREEZE_10_PERCENT:
        case EFFECT_PARALYZE_10_PERCENT:
        case EFFECT_BURN_30_PERCENT:
        case EFFECT_FREEZE_30_PERCENT:
        case EFFECT_PARALYZE_30_PERCENT:
            return !FoeHasSubstitute() && foe->pendingStatusCondition == 0 &&
                   !HasType(sCom.foe, gMoveData[move - 1].type);
        case EFFECT_DREAM_EATER:
            return (foe->pendingStatusCondition & STATUS_SLEEP_MASK) && !FoeHasSubstitute() && !out_of_reach;
        case EFFECT_HAZE:
            for (i = 0; i < 8; i++) {
                if (own->statChanges[i] != NORMAL_STAGE || foe->statChanges[i] != NORMAL_STAGE) {
                    return TRUE;
                }
            }
            return own->pendingStatusCondition != 0 || foe->pendingStatusCondition != 0 || own->disabledMove != 0 ||
                   foe->disabledMove != 0 || own->immobilizedReason != 0 || own->volatileStatusFlags != 0 ||
                   own->uniqueStatusFlags != 0 || foe->immobilizedReason != 0 || foe->volatileStatusFlags != 0 ||
                   foe->uniqueStatusFlags != 0;
        case EFFECT_TWO_TO_FIVE_ATTACKS:
        case EFFECT_UNUSED_1E:
        case EFFECT_ATTACK_TWICE:
        case EFFECT_TWINEEDLE:
            return !(foe->immobilizedReason & IMMOBILIZED_MULTI_HIT);
        case EFFECT_FLINCH_10_PERCENT:
        case EFFECT_FLINCH_30_PERCENT:
            return !FoeHasSubstitute();
        case EFFECT_SLEEP:
            return foe->pendingStatusCondition == 0 && !out_of_reach && SleepClauseAllows(&sCom.player);
        case EFFECT_OHKO:
            return MovesFirst(sCom.own, sCom.foe);
        case EFFECT_TRAPPING:
            return !(own->immobilizedReason & IMMOBILIZED_TRAPPING);
        case EFFECT_MIST:
            return !(own->volatileStatusFlags & VOLATILE_STATUS_MIST);
        case EFFECT_FOCUS_ENERGY:
            return !(own->volatileStatusFlags & VOLATILE_STATUS_FOCUS_ENERGY);
        case EFFECT_CONFUSION:
            return !FoeHasSubstitute() && !(foe->immobilizedReason & IMMOBILIZED_CONFUSED) && !out_of_reach;
        case EFFECT_HEAL:
            return own->displayHp != own->maxHp;
        case EFFECT_TRANSFORM:
            return !out_of_reach && !FoeHasSubstitute();
        case EFFECT_LIGHT_SCREEN:
            return !(own->uniqueStatusFlags & 2);
        case EFFECT_REFLECT:
            return !(own->uniqueStatusFlags & 4);
        case EFFECT_PARALYZE:
            return foe->pendingStatusCondition == 0 && !out_of_reach &&
                   !(gMoveData[move - 1].type == ELECTRIC && HasType(sCom.foe, GROUND));
        case EFFECT_SUBSTITUTE:
            return !FoeHasSubstitute() && own->displayHp >= own->maxHp / 4; // sic: the opponent's
        case EFFECT_LEECH_SEED:
            return !out_of_reach && !HasType(sCom.foe, GRASS) &&
                   !(foe->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED);
        case EFFECT_DISABLE:
            return !out_of_reach && foe->disabledMoveState == 0;
        default:
            return TRUE;
    }
}

// In place of Hyper Beam when that would not win at once and nothing threatens to knock it out: the strongest attack
// that does more than Hyper Beam would leave. Of two equal ones, the one in the earlier list.
static s32 InsteadOfHyperBeam(s32 slot) {
    static const u8 kSurest[] = { POUND,        KARATE_CHOP, PAY_DAY,     FIRE_PUNCH,   ICE_PUNCH,   THUNDERPUNCH, SCRATCH,
                                  VICEGRIP,     GUST,        WING_ATTACK, VINE_WHIP,    STOMP,       DOUBLE_KICK,  HEADBUTT,
                                  HORN_ATTACK,  BODY_SLAM,   DOUBLE_EDGE, POISON_STING, TWINEEDLE,   BITE,         ACID,
                                  EMBER,        FLAMETHROWER, WATER_GUN,  SURF,         ICE_BEAM,    PSYBEAM,      BUBBLEBEAM,
                                  AURORA_BEAM,  PECK,        DRILL_PECK,  SEISMIC_TOSS, STRENGTH,    ABSORB,       MEGA_DRAIN,
                                  DRAGON_RAGE,  THUNDERSHOCK, THUNDERBOLT, EARTHQUAKE,  DIG,         CONFUSION,    PSYCHIC_M,
                                  QUICK_ATTACK, NIGHT_SHADE, LICK,        SLUDGE,       WATERFALL,   SWIFT,        SPIKE_CANNON,
                                  CONSTRICT,    LEECH_LIFE,  BUBBLE,      DIZZY_PUNCH,  TRI_ATTACK,  SLASH,        0 };
    static const u8 kSure[] = { CUT, FLY, JUMP_KICK, TACKLE, RAZOR_LEAF, 0 };
    static const u8 kUnsure[] = { DOUBLESLAP, COMET_PUNCH, MEGA_PUNCH, ROLLING_KICK, FURY_ATTACK, WRAP,
                                  TAKE_DOWN,  PIN_MISSILE, SONICBOOM,  BLIZZARD,     LOW_KICK,    BONE_CLUB,
                                  FIRE_BLAST, HI_JUMP_KICK, BARRAGE,   CRABHAMMER,   BONEMERANG,  ROCK_SLIDE,
                                  HYPER_FANG, SUPER_FANG,  0 };
    static const u8 kLeastSure[] = { BIND,       SLAM,     MEGA_KICK,  HYDRO_PUMP,
                                     SUBMISSION, EGG_BOMB, MOVE_CLAMP, FURY_SWIPES, 0 };
    static const u8* const kLists[] = { kSurest, kSure, kUnsure, kLeastSure };
    s32 i, list, damage, left, most = -1;
    Fighter *own = sCom.own, *foe = sCom.foe;

    if (slot == NONE || own->mon.moves[slot] != HYPER_BEAM || BestDamage(foe, own) >= own->mon.displayHp) {
        return slot;
    }
    left = foe->mon.displayHp - DamageOf(own, foe, HYPER_BEAM) * 9 / 10;
    if (left <= 0) {
        return slot;
    }
    for (list = 0; list < ARRAY_COUNT(kLists); list++) {
        for (i = 0; i < 4 && own->mon.moves[i] != 0; i++) {
            if (IsAny(own->mon.moves[i], kLists[list]) &&
                (own->mon.moves[i] == QUICK_ATTACK || MovesFirst(own, foe))) {
                damage = DamageOf(own, foe, own->mon.moves[i]) * 9 / 10;
                if (damage > most && damage > left) {
                    most = damage;
                    slot = i;
                }
            }
        }
    }
    return slot;
}

static s32 NextUsableMove(void) {
    s32 i, any;

    for (any = 0; any < 2; any++) {
        for (i = 0; i < 4 && sCom.own->mon.moves[i] != 0; i++) {
            if (CanUse(sCom.own, sCom.own->mon.moves[i]) && (any || IsUseful(sCom.own->mon.moves[i]))) {
                return i;
            }
        }
    }
    return 0;
}

static s32 MoveByPriority(void) {
    Fighter *own = sCom.own, *foe = sCom.foe;
    s32 first = MovesFirst(own, foe);
    s32 move = NONE;

    // (sic: "!= 0" also holds for "none", so only a first move that would win keeps it from healing)
    if (first && !OutOfReach(own, foe) && !(foe->mon.pendingStatusCondition & (STATUS_FREEZE | STATUS_SLEEP_MASK)) &&
        StrongestMove(HpPercent(foe)) != 0) {
        move = HealingMove();
    }
    if (move == NONE) {
        if (OutOfReach(own, foe)) {
            move = SetupMove();
        } else {
            move = ToxicOrLeechSeed();
            if (move == NONE) {
                move = ParalysisOrSleep();
            }
            if (move == NONE && (SlotOf(foe, kHealingMoves) != NONE || HpPercent(foe) >= 21)) {
                move = StatCut();
            }
        }
    }
    if (move == NONE) {
        move = StrongestMove(50);
    }
    if (move == NONE && (StrongestMove(30) != 0 /* sic */ || SlotOf(foe, kHealingMoves) != NONE) &&
        (HpPercent(foe) >= 51 || HpPercent(own) >= 81)) {
        move = StatRaise(MAX_STAGE);
    }
    if (move == NONE && CountUnfainted(&sCom.com) >= 2 &&
        ((first && HpPercent(own) < 20) ||
         (!first && own->mon.displayHp / 2 < BestDamage(foe, own) * 90 / 100) ||
         (SlotOf(own, kHealingMoves) == NONE && HpPercent(own) < 40))) {
        move = Explosion(sCom.own);
    }
    if (move == NONE) {
        move = StrongestMove(0);
    }
    move = InsteadOfHyperBeam(move);
    return move != NONE ? move : NextUsableMove();
}

static s32 RandomMove(void) {
    Fighter* own = sCom.own;
    s32 i = Percent() % 4;
    s32 tries;

    for (tries = 0; tries < 100; tries++, i = (i + 1) % 4) {
        s32 move = own->mon.moves[i];

        if (move == 0 || !(own->mon.pp[i] & 0x3F) || own->mon.disabledMove == move) {
            continue;
        }
        if (IsAny(move, kExplosions) && ((tries < 10 && HpPercent(own) >= 51) || (tries < 50 && Percent() < 95) ||
                                         (tries < 80 && CountUnfainted(&sCom.com) == 1))) {
            continue;
        }
        if (IsAny(move, kSleepMoves) && tries < 30 && !SleepClauseAllows(&sCom.player)) {
            continue;
        }
        if (IsAny(move, kHealingMoves) && tries < 50 && HpPercent(own) >= 91) {
            continue;
        }
        if (move == DREAM_EATER && tries < 50 &&
            (!(sCom.foe->mon.pendingStatusCondition & STATUS_SLEEP_MASK) ||
             (Percent() < 80 && CountUnfainted(&sCom.player) != 1))) {
            continue;
        }
        return i;
    }
    return 0;
}

// ---- a turn ----

// What it sees of the opponent. Its moves come from PortRule_ComSawMoves.
static void SeeOpponent(Fighter* foe, const BattleMonRuntime* real) {
    BattleMonRuntime* m = &foe->mon;

    m->maxHp = real->maxHp;
    m->displayHp = real->displayHp;
    m->pendingStatusCondition = real->pendingStatusCondition;
    m->immobilizedReason = real->immobilizedReason;
    m->volatileStatusFlags = real->volatileStatusFlags;
    m->uniqueStatusFlags = real->uniqueStatusFlags;
    m->disabledMoveState = real->disabledMoveState;
    m->disabledMove = real->disabledMove;
    _bcopy(real->statChanges, m->statChanges, 8);
    if (real->uniqueStatusFlags & 8) { // transformed
        _bcopy(real->moves, m->moves, 4);
        _bcopy(real->pp, m->pp, 4);
    } else if (foe->known_moves < 4) { // sic: it knows what stands in the slot of Mimic, or after the last move
        m->moves[foe->known_moves] = real->moves[foe->known_moves];
        m->pp[foe->known_moves] = 16;
    }
}

static void LookAround(void) {
    ActivePokemon *own = sActivePokemon[1], *foe = sActivePokemon[0];
    BattleSessionTeams* teams = foe->sessionTeams;
    s32 i, slot;

    if (!sCom.ready) {
        TeamRoster* partner = teams->tagTeamSize == 2 ? teams->tagTeamMember[1] : NULL;

        bzero(&sCom, sizeof(sCom));
        LoadTeam(&sCom.com, 0, own->sessionTeams->tagTeamMember[0],
                 own->sessionTeams->tagTeamMember[0]->numberOfPokemonBrought, TRUE);
        LoadTeam(&sCom.player, 0, teams->tagTeamMember[0], teams->tagTeamMember[0]->numberOfPokemonBrought, FALSE);
        LoadTeam(&sCom.player, TEAM, partner, partner != NULL ? partner->numberOfPokemonBrought : 0, FALSE);
        sCom.switch_margin = Level() >= LUCKY_TEAM ? 10.0f : 0.5f;
        sCom.player_slot = NONE;
        sCom.choice = NONE;
        sCom.ready = TRUE;
    }

    sCom.own = &sCom.com.fighters[own->state.rosterIndex];
    sCom.own->mon = own->state.runtime;
    if (sCom.own->hp_before != sCom.own->mon.displayHp) {
        sCom.own->damage_taken = sCom.own->hp_before - sCom.own->mon.displayHp;
        if (sCom.own->mon.critFlagTaken != 0 && RULE_IS(CRIT_RECEIVED_CRIT_AI, YES_REMEMBERED_AT_HALF)) { // a critical hit
            sCom.own->damage_taken /= 2;
        }
        sCom.own->hp_before = sCom.own->mon.displayHp;
    }
    sCom.own->toxic_turns = (sCom.own->mon.uniqueStatusFlags & 1) ? sCom.own->toxic_turns + 1 : 0;

    slot = foe->state.rosterIndex + (foe->state.ownerTeamMemberIndex != 0 ? TEAM : 0);
    if (sCom.player_slot != NONE && slot != sCom.player_slot && sCom.player.party[sCom.player_slot] != NULL) {
        Reset(&sCom.player.fighters[sCom.player_slot], sCom.player.party[sCom.player_slot]); // sic: with its true stats
    }
    sCom.player_slot = slot;
    sCom.foe = &sCom.player.fighters[slot];
    SeeOpponent(sCom.foe, &foe->state.runtime);

    for (i = 0; i < TEAM; i++) {
        if (i < 3) {
            sCom.com.fighters[i].rest_turns = own->state.runtime.restTurnsLeft[i];
            sCom.player.fighters[TEAM + i].rest_turns = foe->state.runtime.restTurnsLeft[3 + i];
        }
        sCom.player.fighters[i].rest_turns = foe->state.runtime.restTurnsLeft[i];
    }
    if (sCom.switch_margin >= 0.5f) {
        sCom.switch_margin -= 0.05f;
    }
}

// The computer's decision: a move slot, or 4 + a party slot. games_own: the engine's.
s32 PortRule_ComChooses(s32 engines) {
    s32 games_own = Com_ChooseByOthers(engines); // the other computer opponents
    s32 fainted = sActivePokemon[1]->state.runtime.displayHp == 0;
    s32 choice = games_own, wanted;
    s32 by_priority = RULE_IS(AI_MOVE_CHOICE, A_FIXED_LIST_OF_PRIORITIES);
    s32 own_switches = fainted ? RULE_IS(RULE_TRAINER_SENDOUT_ORDER, THE_BEST_MATCH_UP_RELAXING)
                               : RULE_IS(AI_SWITCH, WHEN_FROZEN_BADLY_POISONED_ASLEEP);

    if (!by_priority && !RULE_IS(RULE_TRAINER_SENDOUT_ORDER, THE_BEST_MATCH_UP_RELAXING) &&
        !RULE_IS(AI_SWITCH, WHEN_FROZEN_BADLY_POISONED_ASLEEP)) {
        return games_own;
    }
    LookAround();
    if (own_switches) {
        wanted = WantedPokemon();
        choice = NONE;
        if (wanted != NONE && sCom.own != &sCom.com.fighters[wanted]) {
            if (!fainted && HpPercent(sCom.own) < 35 && CountUnfainted(&sCom.com) >= 2) {
                choice = Explosion(sCom.own); // a last service
            }
            if (choice == NONE) {
                Reset(sCom.own, sCom.com.party[wanted]); // sic: with the stats of the one that comes in
                choice = wanted + 4;
            }
        }
    } else if (games_own < 4) {
        choice = NONE;
    }
    if (choice == NONE) {
        if (!by_priority) {
            choice = games_own < 4 ? games_own : BattleAI_ChooseMoveWithoutSwitch();
        } else if (Level() == RANDOM_MOVES && HpPercent(sCom.foe) >= 31) {
            choice = RandomMove();
        } else {
            choice = MoveByPriority();
        }
    }
    sCom.choice = choice;
    return choice;
}

// BattleAI_RecordUsedMove: both sides have moved. order: 0 the computer goes first, 1 the player, 2 somebody switches.
void PortRule_ComSawMoves(s32 order) {
    const BattleMonRuntime *own, *foe;
    s32 i, pp;

    Com_SawMoves();
    if (!sCom.ready || sCom.own == NULL) {
        return;
    }
    own = &sActivePokemon[1]->state.runtime;
    foe = &sActivePokemon[0]->state.runtime;
    for (i = 0; i < 4 && foe->usedMove != 0 && foe->usedMove <= STRUGGLE; i++) {
        if (sCom.foe->mon.moves[i] == 0) {
            pp = gMoveData[foe->usedMove - 1].pp;
            sCom.foe->mon.moves[i] = foe->usedMove;
            sCom.foe->mon.pp[i] = pp + MIN(pp / 5, 7) * 3 - 1; // with three PP Ups
            break;
        }
        if (sCom.foe->mon.moves[i] == foe->usedMove && sCom.foe->mon.pp[i] != 0) {
            sCom.foe->mon.pp[i]--;
            break;
        }
    }
    if (order >= 2) {
        return;
    }
    if (sCom.choice >= 0 && sCom.choice < 4 && sCom.own->mon.moves[sCom.choice] == LEECH_SEED) {
        sCom.own->seeded |= sCom.foe->party_bit;
    }
    sCom.own->last_moves[2] = sCom.own->last_moves[1];
    sCom.own->last_moves[1] = sCom.own->last_moves[0];
    sCom.own->last_moves[0] = own->usedMove;
    if ((foe->uniqueStatusFlags & 8) || !PortRule_ComLearnsWhoIsFaster()) {
        return;
    }
    // Quick Attack and Counter say nothing about Speed
    if (order == 0 && (own->usedMove != QUICK_ATTACK || foe->usedMove == QUICK_ATTACK) &&
        (own->usedMove == COUNTER || foe->usedMove != COUNTER)) {
        sCom.own->outsped |= sCom.foe->party_bit;
    } else if (order == 1 && (foe->usedMove != QUICK_ATTACK || own->usedMove == QUICK_ATTACK) &&
               (foe->usedMove == COUNTER || own->usedMove != COUNTER)) {
        sCom.own->outsped &= ~sCom.foe->party_bit;
    }
}

// ---- for the engine's own way of thinking too ----

s32 PortRule_ComLearnsWhoIsFaster(void) {
    return !RULE_IS(AI_REMEMBERS_SPEED_ORDER, NO);
}

s32 PortRule_ComPredictsSwitch(void) {
    return !RULE_IS(AI_PREDICTS_SWITCH, NO_IT_JUDGES_THE_POKEMON);
}

// Super Fang halves this HP in the computer's estimate
s32 PortRule_ComSuperFangHp(const BattleMonRuntime* user, const BattleMonRuntime* target) {
    return RULE_IS(AI_SUPER_FANG_ESTIMATE, THE_TARGETS_HP) ? target->displayHp : user->displayHp;
}

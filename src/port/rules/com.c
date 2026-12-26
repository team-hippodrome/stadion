// Which computer opponent answers: the engine's own, the one that goes down a list of priorities (com_by_priority.c,
// which calls in here and has the last word), the one that gives points (com_by_points.c), the one that
// scores by scripts (com_by_scripts.c) or the one that compares all
// of its Pokémon (com_by_teams.c). Its moves, voluntary switches and replacements are each a rule of their own.
#include "com.h"

extern s32 BattleAI_RandomBelowInclusive(s32 arg0);
extern s32 BattleAI_ChooseMoveWithoutSwitch(void);
extern s32 PortRule_MoveBanned(s32 move);

static u8 sSeen[TEAM * 2][4];

s32 Com_Random(s32 below_or_equal) {
    return BattleAI_RandomBelowInclusive(below_or_equal);
}

ActivePokemon* Com_Active(s32 side) {
    return sActivePokemon[side == US ? 1 : 0];
}

TeamRoster* Com_Trainer(s32 side) {
    ActivePokemon* active = Com_Active(side);

    return active->sessionTeams->tagTeamMember[active->state.teamMemberIndex != 0 ? 1 : 0];
}

BattleMon* Com_Party(s32 side, s32 slot) {
    TeamRoster* trainer = Com_Trainer(side);
    BattleMon* mon;

    if (slot < 0 || slot >= TEAM || slot >= trainer->numberOfPokemonBrought) {
        return NULL;
    }
    mon = &trainer->pokemonPicked[slot];
    return mon->species.id != 0 ? mon : NULL;
}

s32 Com_Slot(s32 side) {
    return Com_Active(side)->state.rosterIndex;
}

s32 Com_Living(s32 side) {
    s32 i, count = 0;

    for (i = 0; i < TEAM; i++) {
        BattleMon* mon = Com_Party(side, i);

        count += mon != NULL && (i == Com_Slot(side) ? Com_Mon(side)->displayHp : mon->hp) != 0;
    }
    return count;
}

const BattleMonRuntime* Com_Mon(s32 side) {
    return &Com_Active(side)->state.runtime;
}

void Com_Fresh(const BattleMon* mon, BattleMonRuntime* out) {
    s32 i;

    bzero(out, sizeof(*out));
    out->id = mon->species.id;
    out->level = mon->level;
    out->types[0] = mon->type1;
    out->types[1] = mon->type2;
    out->displayHp = mon->hp;
    out->maxHp = mon->maxHp;
    out->pendingStatusCondition = mon->statusCondition;
    out->modifiedAttack = out->unmodifiedAttack = mon->attack;
    out->modifiedDefense = out->unmodifiedDefense = mon->defense;
    out->modifiedSpeed = out->unmodifiedSpeed = mon->speed;
    out->modifiedSpecial = out->unmodifiedSpecial = mon->special;
    if (mon->statusCondition & STATUS_BURN) {
        out->modifiedAttack /= 2;
    }
    if (mon->statusCondition & STATUS_PARALYSIS) {
        out->modifiedSpeed /= 4;
    }
    for (i = 0; i < 4; i++) {
        out->moves[i] = mon->moves[i];
        out->pp[i] = mon->pp[i];
    }
    for (i = 0; i < 8; i++) {
        out->statChanges[i] = 7;
    }
}

s32 Com_CanUse(const BattleMonRuntime* mon, s32 slot) {
    return mon->moves[slot] != 0 && mon->moves[slot] < STRUGGLE && (mon->pp[slot] & 0x3F) != 0 &&
           mon->moves[slot] != mon->disabledMove && !PortRule_MoveBanned(mon->moves[slot]);
}

s32 Com_AnyMove(const BattleMonRuntime* mon) {
    s32 i;

    for (i = 0; i < 4; i++) {
        if (Com_CanUse(mon, i)) {
            return i;
        }
    }
    return 0;
}

const u8* Com_SeenMoves(s32 slot) {
    return sSeen[slot + (Com_Active(FOE)->state.teamMemberIndex != 0 ? TEAM : 0)];
}

// both sides have moved
void Com_SawMoves(void) {
    s32 move = Com_Mon(FOE)->usedMove;
    u8* seen;
    s32 i;

    if (move == 0 || move >= STRUGGLE || (Com_Mon(FOE)->uniqueStatusFlags & 8)) {
        return;
    }
    seen = sSeen[Com_Slot(FOE) + (Com_Active(FOE)->state.teamMemberIndex != 0 ? TEAM : 0)];
    for (i = 0; i < 4; i++) {
        if (seen[i] == move) {
            return;
        }
        if (seen[i] == 0) {
            seen[i] = move;
            return;
        }
    }
}

// Before a battle. Whether the party was picked here.
s32 Com_PicksByOthers(TeamRoster* player, TeamRoster* partner, TeamRoster* com, u8* order, s32 count) {
    s32 i;

    bzero(sSeen, sizeof(sSeen));
    ComPoints_Reset();
    if (RULE_IS(AI_TRAINER_SPECIFIC_PICKS, NO_CHOICE_A_FIXED_PARTY)) {
        for (i = 0; i < count && i < TEAM; i++) {
            order[i] = i;
        }
        return TRUE;
    }
    if (RULE_IS(AI_TRAINER_SPECIFIC_PICKS, BY_MATCH_UP_WITH_NINE_PROFILE)) {
        ComTeams_Pick(player, partner, com, order, count);
        return TRUE;
    }
    return FALSE;
}

static s32 NextInOrder(void) {
    s32 i;

    for (i = 0; i < TEAM; i++) {
        if (i != Com_Slot(US) && Com_Party(US, i) != NULL && Com_Party(US, i)->hp != 0) {
            return i;
        }
    }
    return NONE;
}

// games_own: the engine's choice, a move slot or 4 + a party slot
s32 Com_ChooseByOthers(s32 games_own) {
    s32 points = RULE_IS(AI_MOVE_CHOICE, POINTS_PER_MOVE_FROM_UP) ||
                 RULE_IS(AI_MOVE_CHOICE, THE_SAME_SYSTEM_WITH_A_FOURTH);
    s32 compares = RULE_IS(AI_MOVE_CHOICE, SCORE_FOR_EVERY_MOVE_OF_EVERY);
    s32 switches_by_class = RULE_IS(AI_SWITCH, ONLY_JUGGLER_AGATHA_AND_COOLTRAINER_F) ||
                            RULE_IS(AI_SWITCH, THE_SAME_THREE_WITH_OTHER_CHANCES);
    s32 switches_by_score = RULE_IS(AI_SWITCH, WHEN_A_SWITCH_SCORES_HIGHER_THAN);
    s32 scripts = RULE_IS(AI_MOVE_CHOICE, POINTS_FROM_SCRIPTS);
    s32 switches_by_hit = RULE_IS(AI_SWITCH, WHEN_A_TEAMMATE_SUITS_BETTER);
    s32 choice = games_own, slot;

    if (Com_Mon(US)->displayHp == 0) {
        slot = NONE;
        if (RULE_IS(RULE_TRAINER_SENDOUT_ORDER, THE_NEXT_LIVING_POKEMON_IN_PARTY)) {
            slot = NextInOrder();
        } else if (RULE_IS(RULE_TRAINER_SENDOUT_ORDER, THE_BEST_SCORING_POKEMON_AND_MOVE)) {
            slot = ComTeams_Replacement();
        } else if (RULE_IS(RULE_TRAINER_SENDOUT_ORDER, A_SUPER_EFFECTIVE_MOVE_OR_THE_MOST_DAMAGE)) {
            slot = ComScripts_Replacement();
        }
        return slot != NONE ? slot + 4 : games_own;
    }
    if (switches_by_class || switches_by_hit) {
        slot = switches_by_class ? ComPoints_Switch() : ComScripts_Switch();
        if (slot != NONE) {
            return slot + 4;
        }
    } else if (switches_by_score) {
        slot = ComTeams_Choose(TRUE);
        if (slot >= 4) {
            return slot;
        }
    }
    // no switch by another rule's way, so a move
    if (choice >= 4 && (switches_by_class || switches_by_hit || switches_by_score)) {
        choice = points || scripts || compares ? Com_AnyMove(Com_Mon(US)) : BattleAI_ChooseMoveWithoutSwitch();
    }
    if (choice < 4) {
        if (points) {
            choice = ComPoints_Move();
        } else if (scripts) {
            choice = ComScripts_Move();
        } else if (compares) {
            choice = ComTeams_BestMove();
        }
    }
    return choice;
}

// the computer's choice, with a banned move replaced
s32 PortRule_ComUnbanned(s32 choice) {
    const BattleMonRuntime* mon = Com_Mon(US);

    return choice < 4 && PortRule_MoveBanned(mon->moves[choice]) ? Com_AnyMove(mon) : choice;
}

// ---- the computer and the player's order ----

#define COMMAND_SWITCH 2 // ActivePokemonState.selectedCommand

extern void Battle_InitPokemonRuntimeState(ActivePokemon* pokemon);

static ActivePokemonState sBeforeSwitch;
static s32 sShowsIncoming;

static s32 PlayerDecidesFirst(const ActivePokemon* player) {
    return RULE_IS(AI_REACTION_TO_PLAYER_SWITCH, YES) && !(player->teamRoster->isHuman & 2);
}

// whether the computer's choice has to wait for the player's
s32 PortRule_ComWaitsForPlayer(ActivePokemon* player) {
    return PlayerDecidesFirst(player) && player->state.selectedCommandOption != 3;
}

// whether this is the moment at which the computer chooses, in the frames since the menu opened
s32 PortRule_ComChoosesNow(f32 elapsed) {
    return RULE_IS(AI_REACTION_TO_PLAYER_SWITCH, YES) ? elapsed >= 1.0f : elapsed == 1.0f;
}

// While it chooses: the Pokémon the player is switching to stands where the one in battle stands.
void PortRule_ComLooksAtSwitch(ActivePokemon* player) {
    sShowsIncoming = PlayerDecidesFirst(player) && player->state.selectedCommandOption == 3 &&
                     player->state.selectedCommand == COMMAND_SWITCH;
    if (sShowsIncoming) {
        sBeforeSwitch = player->state;
        player->state.rosterIndex = player->state.actionChosen;
        Battle_InitPokemonRuntimeState(player);
        player->state.runtime.volatileStatusFlags = 0;
        player->state.runtime.uniqueStatusFlags = 0;
        player->state.runtime.immobilizedReason = 0;
        player->state.runtime.disabledMove = 0;
        player->state.runtime.usedMove = 0;
    }
}

void PortRule_ComLooksBack(ActivePokemon* player) {
    if (sShowsIncoming) {
        player->state = sBeforeSwitch;
        sShowsIncoming = FALSE;
    }
}

// ---- a free switch when the computer sends in its next Pokémon ----

s32 PortRule_ShiftOffersSwitch(ActivePokemon* player, ActivePokemon* com) {
    TeamRoster* team = player->teamRoster;
    s32 i;

    if (!RULE_IS(RULE_SHIFT_SET, YES_WITH_THE_SHIFT_BATTLE_STYLE) || (player->teamRoster->isHuman & 2) ||
        !(com->teamRoster->isHuman & 2) || player->sessionTeams->tagTeamSize != 1 ||
        player->state.runtime.displayHp == 0) {
        return FALSE;
    }
    for (i = 0; i < team->numberOfPokemonBrought; i++) {
        if (i != player->state.rosterIndex && team->pokemonPicked[i].hp != 0) {
            return TRUE;
        }
    }
    return FALSE;
}

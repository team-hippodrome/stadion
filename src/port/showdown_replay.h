#ifndef SHOWDOWN_REPLAY_H
#define SHOWDOWN_REPLAY_H
// Pokémon Showdown Gen 1 replays: the battle a log describes, turn by turn (showdown_replay.cpp), which the battle
// engine then plays (enhancements/showdown_battle.c). Shared by C++ and the C game code.
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SD_TEAM 6
#define SD_MAX_HITS 5

// SdMonState.status: the game's own bits (status.h)
#define SD_STATUS_SLEEP 0x07
#define SD_STATUS_POISON 0x08
#define SD_STATUS_BURN 0x10
#define SD_STATUS_FREEZE 0x20
#define SD_STATUS_PARALYSIS 0x40

// SdMonState.flags
#define SD_FLAG_CONFUSED 0x01
#define SD_FLAG_SUBSTITUTE 0x02
#define SD_FLAG_SEEDED 0x04
#define SD_FLAG_REFLECT 0x08
#define SD_FLAG_LIGHT_SCREEN 0x10
#define SD_FLAG_MIST 0x20
#define SD_FLAG_FOCUS_ENERGY 0x40
#define SD_FLAG_TOXIC 0x80

typedef struct SdMonState {
    int16_t hp; // Showdown's percentage: 0 fainted, 100 full, rounded up in between
    uint8_t status;
    uint8_t flags;
} SdMonState;

typedef enum SdActionKind {
    SD_ACT_NONE, // the log shows no action of this side
    SD_ACT_MOVE,
    SD_ACT_ASLEEP,
    SD_ACT_WOKE_UP, // waking up takes the turn
    SD_ACT_FROZEN,
    SD_ACT_PARALYZED,
    SD_ACT_TRAPPED, // by Wrap, Bind, Clamp, Fire Spin
    SD_ACT_FLINCHED,
    SD_ACT_RECHARGE,
    SD_ACT_DISABLED,
    SD_ACT_HURT_ITSELF, // in confusion
    SD_ACT_BIDE_STORING
} SdActionKind;

// what a move continues instead of being chosen anew
typedef enum SdContinue {
    SD_CONT_NONE,
    SD_CONT_TRAP,
    SD_CONT_THRASH,
    SD_CONT_CHARGE, // the second turn of Fly, Dig, Solar Beam...
    SD_CONT_BIDE,   // the turn Bide hits back
    SD_CONT_RAGE
} SdContinue;

typedef enum SdConfusion { SD_CONF_NONE, SD_CONF_ACTIVE, SD_CONF_ENDED } SdConfusion;

typedef struct SdAction {
    uint8_t kind;   // SdActionKind
    uint8_t move;   // the move used (0: the log does not say)
    uint8_t slot;   // its slot in the Pokémon's moves
    uint8_t called; // the move Metronome or Mirror Move turned into
    uint8_t cont;   // SdContinue
    uint8_t confusion; // SdConfusion, before the move
    uint8_t disableEnded;
    uint8_t missed; // it missed or failed
    uint8_t crit;
    uint8_t hits; // hitHp entries
    int16_t hitHp[SD_MAX_HITS]; // the target's HP after each hit; -1: a Substitute took it
    int16_t selfHp;     // the user's HP after it hurt itself (confusion, crash), -1: not
    uint8_t secondary;  // the move's side effect came up (a status, a lowered stat, confusion, flinching)
    uint8_t subBroke;   // the target's Substitute broke
    uint8_t gotMove;    // Mimic's move, or the move Disable hit
    uint8_t gotConfused; // Thrash or Petal Dance ended in confusion
    int16_t poisonHp;   // the user's HP after poison or a burn, -1: none
    int16_t seedHp;     // the user's HP after Leech Seed, -1: none
    SdMonState moved[2]; // both sides after the move, before poison, burn and Leech Seed
    SdMonState done[2];  // and after them
} SdAction;

typedef enum SdChoice { SD_CHOICE_NONE, SD_CHOICE_MOVE, SD_CHOICE_SWITCH } SdChoice;

typedef struct SdTurn {
    int16_t number;       // Showdown's turn
    int8_t first;         // the side that acts first (-1: unknown)
    uint8_t choice[2];    // SdChoice
    uint8_t arg[2];       // the move slot or the party slot
    int8_t replacement[2]; // the party slot sent out after a faint in this turn, -1: none
    SdMonState start[2];  // the Pokémon on the field when the turn starts
    SdMonState entered[2];  // the Pokémon the side switched to, as it came in
    SdMonState replaced[2]; // and the one sent out after a faint
    SdAction action[2];
} SdTurn;

typedef struct SdMon {
    uint8_t species; // Pokédex number
    uint8_t level;
    uint8_t moves[4];
    char nickname[11]; // empty: the species' own name
} SdMon;

typedef struct SdBattle {
    char trainer[2][11]; // names, in the characters the game's font has
    uint16_t trainerId[2]; // from the full names: a trainer's Pokémon keep their colours from replay to replay
    SdMon team[2][SD_TEAM];
    int teamSize[2];
    SdTurn* turns;
    int turnCount;
    int winner; // 1, 2, 3: a tie
} SdBattle;

#ifdef __cplusplus
}

#include <string>
#include <vector>

namespace ShowdownReplay {

struct Result {
    SdBattle battle{};         // battle.turns points into turns
    std::vector<SdTurn> turns;
    std::string p1, p2, format; // as the log spells them
    std::vector<std::string> warnings;
};

// The battle log of a replay page (.html), of a replay's JSON or of a raw log; empty when the text holds none
std::string ExtractLog(const std::string& text);
// A checksum of the log: the name of its copy in the replays folder
uint32_t IdOf(const std::string& log);
// Reads a log; false with error set when it cannot be played (not Gen 1, an unknown Pokémon...)
bool Convert(const std::string& log, Result& out, std::string& error);
// The turns as text, one line per action (tools, debugging)
std::string Describe(const Result& result);

} // namespace ShowdownReplay
#endif
#endif

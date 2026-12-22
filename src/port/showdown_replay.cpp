// Pokémon Showdown Gen 1 replays: reads a battle log into the turns the battle engine plays.
//
// The battle engine has a mechanics setting close to the Game Boy's rules (sBattleMechanicsSetting), but not every rule
// matches and Showdown's random rolls are its own. So this does not only say what each side chose: for every action it
// also records what the log shows it did (hit, critical hit, side effect, the HP after each hit) and the state of both
// Pokémon after it, and enhancements/showdown_battle.c makes the engine arrive there.
//
// A log only shows what was used: a Pokémon that never came in and a move that was never used are left out. HP is a
// percentage. Levels come from the log (100 when it names none); DVs and Stat Exp are taken as the maximum.
#include "showdown_replay.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <unordered_map>

#include "showdown_gen1_tsv.h" // kShowdownGen1Tsv: tools/showdown_replay/gen1.tsv (CMakeLists.txt)

namespace ShowdownReplay {
namespace {

constexpr int kOwnEffects = SD_FLAG_REFLECT | SD_FLAG_LIGHT_SCREEN | SD_FLAG_MIST | SD_FLAG_FOCUS_ENERGY;
constexpr int kMetronome = 118, kMirrorMove = 119, kStruggle = 165, kRage = 99, kBide = 117, kMimic = 102,
              kDreamEater = 138;
const std::set<int> kTrapMoves = { 20, 35, 83, 128 };                    // Bind, Wrap, Fire Spin, Clamp
const std::set<int> kThrashMoves = { 37, 80 };                          // Thrash, Petal Dance
const std::set<int> kChargeMoves = { 13, 19, 76, 91, 130, 143 }; // Razor Wind, Fly, Solar Beam, Dig, Skull Bash, Sky Attack
// names older logs use for the same move
const std::map<std::string, std::string> kMoveAliases = { { "VICEGRIP", "VISEGRIP" }, { "HIJUMPKICK", "HIGHJUMPKICK" } };

struct ConvertError {
    std::string what;
};

std::string Key(const std::string& name) {
    std::string out;
    for (size_t i = 0; i < name.size(); i++) {
        unsigned char c = name[i];
        if (c >= 'a' && c <= 'z') out += (char)(c - 32);
        else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) out += (char)c;
        else if (c == 0xE2 && name.compare(i, 3, "\xE2\x99\x80") == 0) out += 'F'; // Nidoran♀
        else if (c == 0xE2 && name.compare(i, 3, "\xE2\x99\x82") == 0) out += 'M'; // Nidoran♂
    }
    return out;
}

std::vector<std::string> Split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        size_t p = s.find(sep, start);
        out.push_back(s.substr(start, p == std::string::npos ? std::string::npos : p - start));
        if (p == std::string::npos) return out;
        start = p + 1;
    }
}

std::string Strip(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

bool StartsWith(const std::string& s, const char* p) {
    return s.compare(0, strlen(p), p) == 0;
}

// "move: Leech Seed" -> "LEECHSEED"
std::string EffectKey(const std::string& s) {
    return Key(StartsWith(s, "move:") ? s.substr(5) : s);
}

struct Data {
    std::unordered_map<std::string, int> species, moves;
    std::map<int, std::string> moveNames;
};

const Data& GetData() {
    static Data data;
    static std::once_flag once;
    std::call_once(once, [] {
        std::istringstream in(kShowdownGen1Tsv);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            auto f = Split(line, '\t');
            if (f.size() < 3) continue;
            int id = atoi(f[1].c_str());
            if (f[0] == "species") data.species[Key(f[2])] = id;
            else if (f[0] == "move") data.moves[Key(f[2])] = id, data.moveNames[id] = f[2];
        }
    });
    return data;
}

int MoveId(const std::string& name) {
    std::string k = Key(name);
    auto a = kMoveAliases.find(k);
    if (a != kMoveAliases.end()) k = a->second;
    auto it = GetData().moves.find(k);
    if (it == GetData().moves.end()) throw ConvertError{ "unknown move " + name };
    return it->second;
}

// a name in the characters the game's font has, at most 10 of them; empty when nothing is left
void GameName(const std::string& s, char (&out)[11]) {
    size_t n = 0;
    memset(out, 0, sizeof out);
    for (unsigned char c : s) {
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || strchr(" .-!?'", c) != nullptr;
        if (c != 0 && ok && n < 10) out[n++] = (char)c;
    }
    while (n > 0 && out[n - 1] == ' ') out[--n] = 0;
}

struct Mon {
    std::string name, species;
    int id = 0, level = 100;
    std::vector<int> moves;
    SdMonState state{ 100, 0, 0 }; // as it left the field
};

class Reader {
  public:
    std::string names[2], format;
    std::vector<std::unique_ptr<Mon>> teams[2];
    std::vector<SdTurn> turns;
    std::vector<std::string> warnings;
    int winner = 3;

    void Run(const std::vector<std::string>& lines) {
        for (std::string line : lines) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            auto f = Split(line, '|');
            if (f.size() < 2) continue;
            const std::string& tag = f[1];
            if (tag == "gen") {
                if (f.size() > 2 && atoi(f[2].c_str()) != 1) {
                    throw ConvertError{ "this is a Gen " + f[2] + " battle, only Gen 1 can be played" };
                }
                mGen = true;
            } else if (tag == "player" && f.size() > 3) {
                int s = SideOf(f[2]);
                if (s >= 0 && !f[3].empty() && names[s].empty()) names[s] = f[3];
            } else if (tag == "tier" && f.size() > 2) {
                format = f[2];
            } else if (tag == "turn") {
                BeginTurn(f.size() > 2 ? atoi(f[2].c_str()) : 0);
            } else if (tag == "win") {
                winner = f.size() > 2 && f[2] == names[1] ? 2 : 1;
                break;
            } else if (tag == "tie") {
                break;
            } else {
                Line(tag, f);
            }
        }
        CloseAction();
        CloseTurn();
        if (!mGen) throw ConvertError{ "the log names no generation" };
        // a last turn in which nobody did anything (a forfeit or a timer loss)
        while (!turns.empty()) {
            const SdTurn& t = turns.back();
            if (t.action[0].kind || t.action[1].kind || t.choice[0] || t.choice[1]) break;
            turns.pop_back();
        }
        if (turns.empty()) throw ConvertError{ "nothing happens in this battle" };
    }

  private:
    bool mGen = false;
    Mon* mActive[2] = {};
    SdMonState mState[2] = { { 100, 0, 0 }, { 100, 0, 0 } };
    int mActor = -1;          // the side whose action the lines belong to
    bool mResidual = false;   // its poison, burn or Leech Seed was seen: the move is over
    bool mFainted[2] = {};
    int mGranted = 0; // the own effect (kOwnEffects) the last move gave its user
    int mCharging[2] = {}, mLastMove[2] = {}, mRampage[2] = {};
    bool mTransformed[2] = {};

    static int SideOf(const std::string& ident) {
        return StartsWith(ident, "p1") ? 0 : StartsWith(ident, "p2") ? 1 : -1;
    }

    static int HpPercent(const std::string& field) {
        char* end;
        unsigned long h = strtoul(field.c_str(), &end, 10), m = 100;
        if (*end == '/') m = strtoul(end + 1, nullptr, 10);
        if (h == 0 || m == 0) return 0;
        if (m == 100) return (int)std::min(h, 100ul);
        unsigned long pc = (100 * h + m - 1) / m;
        return pc >= 100 && h < m ? 99 : (int)std::min(pc, 100ul);
    }

    static int StatusBits(const std::string& s) {
        if (s == "slp") return SD_STATUS_SLEEP;
        if (s == "psn" || s == "tox") return SD_STATUS_POISON;
        if (s == "brn") return SD_STATUS_BURN;
        if (s == "frz") return SD_STATUS_FREEZE;
        if (s == "par") return SD_STATUS_PARALYSIS;
        return 0;
    }

    // "66/100 par", "0 fnt"
    static void ReadCondition(const std::string& field, SdMonState& state) {
        auto parts = Split(Strip(field), ' ');
        state.hp = (int16_t)HpPercent(parts[0]);
        if (parts.size() > 1 && parts[1] == "fnt") state.hp = 0;
        state.status = parts.size() > 1 ? (uint8_t)StatusBits(parts[1]) : 0;
        if (state.hp == 0) state.status = 0;
    }

    SdTurn* Turn() { return turns.empty() ? nullptr : &turns.back(); }
    SdAction* Act(int side) { return turns.empty() || side < 0 ? nullptr : &turns.back().action[side]; }

    void BeginTurn(int number) {
        CloseAction();
        CloseTurn();
        SdTurn t;
        memset(&t, 0, sizeof t);
        t.number = (int16_t)number;
        t.first = -1;
        for (int s = 0; s < 2; s++) {
            t.replacement[s] = -1;
            t.start[s] = mState[s];
            t.action[s].selfHp = t.action[s].poisonHp = t.action[s].seedHp = -1;
            mFainted[s] = false;
        }
        turns.push_back(t);
    }

    void CloseTurn() {
        if (turns.empty()) return;
        SdTurn& t = turns.back();
        for (int s = 0; s < 2; s++) {
            int k = t.action[s].kind;
            // Thrash goes on only while it is used every turn
            if (k != SD_ACT_MOVE) mRampage[s] = 0;
            if (k != SD_ACT_MOVE && k != SD_ACT_NONE) mCharging[s] = 0;
        }
    }

    // the acting side's move and what follows it are over: the state both sides are left in
    void CloseAction() {
        if (SdAction* a = Act(mActor)) {
            for (int s = 0; s < 2; s++) {
                if (!mResidual) a->moved[s] = mState[s];
                a->done[s] = mState[s];
            }
        }
        mActor = -1;
        mResidual = false;
    }

    SdAction* StartAction(int side) {
        if (turns.empty()) return nullptr;
        if (mActor != side) {
            CloseAction();
            mActor = side;
            if (turns.back().first < 0) turns.back().first = (int8_t)side;
        }
        return Act(side);
    }

    void Residual() {
        SdAction* a = Act(mActor);
        if (a == nullptr || mResidual) return;
        mResidual = true;
        for (int s = 0; s < 2; s++) a->moved[s] = mState[s];
    }

    Mon* GetMon(int side, const std::string& ident, const std::string& details) {
        size_t colon = ident.find(':');
        std::string nick = Strip(colon == std::string::npos ? ident : ident.substr(colon + 1));
        for (auto& m : teams[side]) {
            if (m->name == nick) return m.get();
        }
        if (teams[side].size() == SD_TEAM) throw ConvertError{ "a team has more than six Pokemon" };
        auto parts = Split(details, ',');
        auto m = std::make_unique<Mon>();
        m->name = nick;
        m->species = Strip(parts[0]);
        auto it = GetData().species.find(Key(m->species));
        if (it == GetData().species.end()) throw ConvertError{ "unknown Pokemon " + m->species };
        m->id = it->second;
        for (size_t i = 1; i < parts.size(); i++) {
            std::string p = Strip(parts[i]);
            if (p.size() > 1 && p[0] == 'L') m->level = std::clamp(atoi(p.c_str() + 1), 1, 100);
        }
        teams[side].push_back(std::move(m));
        return teams[side].back().get();
    }

    int Row(int side, const Mon* m) const {
        for (size_t i = 0; i < teams[side].size(); i++) {
            if (teams[side][i].get() == m) return (int)i;
        }
        return 0;
    }

    // the slot of a move in the Pokémon's moves, which the log reveals one by one
    int UseMove(int side, int move) {
        // a transformed Pokémon uses its target's moves
        Mon* m = mTransformed[side] ? mActive[!side] : mActive[side];
        if (m == nullptr || move == kStruggle) return 0;
        auto it = std::find(m->moves.begin(), m->moves.end(), move);
        if (it != m->moves.end()) return (int)(it - m->moves.begin());
        if (m->moves.size() == 4) {
            // a move Mimic got: it takes Mimic's slot
            auto mimic = std::find(m->moves.begin(), m->moves.end(), kMimic);
            return mimic != m->moves.end() ? (int)(mimic - m->moves.begin()) : 0;
        }
        m->moves.push_back(move);
        return (int)m->moves.size() - 1;
    }

    void Choose(int side, SdChoice choice, int arg) {
        SdTurn* t = Turn();
        if (t == nullptr || t->choice[side] == SD_CHOICE_SWITCH) return;
        t->choice[side] = (uint8_t)choice;
        t->arg[side] = (uint8_t)arg;
    }

    void Switch(int side, const std::vector<std::string>& f) {
        Mon* m = GetMon(side, f[2], f[3]);
        CloseAction();
        if (mActive[side]) {
            mActive[side]->state = mState[side];
            mActive[side]->state.flags = 0;
        }
        mActive[side] = m;
        mState[side] = m->state;
        if (f.size() > 4) ReadCondition(f[4], mState[side]);
        mState[side].flags = 0;
        mCharging[side] = mLastMove[side] = mRampage[side] = 0;
        mTransformed[side] = false;
        SdTurn* t = Turn();
        if (t == nullptr) return;
        if (mFainted[side]) {
            t->replaced[side] = mState[side];
            t->replacement[side] = (int8_t)Row(side, m);
            mFainted[side] = false;
        } else {
            t->entered[side] = mState[side];
            Choose(side, SD_CHOICE_SWITCH, Row(side, m));
        }
    }

    void Move(int side, const std::vector<std::string>& f, const std::string& from) {
        int move = MoveId(f[3]), fromMove = 0;
        std::string fromKey = EffectKey(from);
        if (!fromKey.empty()) {
            auto it = GetData().moves.find(fromKey);
            if (it != GetData().moves.end()) fromMove = it->second;
        }
        SdAction* a = StartAction(side);
        if (a == nullptr) return;
        a->kind = SD_ACT_MOVE;
        if (fromMove == kMetronome || fromMove == kMirrorMove) {
            a->called = (uint8_t)move;
            if (a->move == 0) {
                a->move = (uint8_t)fromMove;
                a->slot = (uint8_t)UseMove(side, fromMove);
                Choose(side, SD_CHOICE_MOVE, a->slot);
            }
        } else {
            if (kTrapMoves.count(move) && (fromMove == move || fromKey == "PARTIALTRAPPINGLOCK")) a->cont = SD_CONT_TRAP;
            else if (kThrashMoves.count(move) && (fromMove == move || fromKey == "LOCKEDMOVE" || mRampage[side] == move))
                a->cont = SD_CONT_THRASH;
            else if (kChargeMoves.count(move) && mCharging[side] == move) a->cont = SD_CONT_CHARGE;
            else if (move == kRage && mLastMove[side] == kRage) a->cont = SD_CONT_RAGE;
            a->move = (uint8_t)move;
            a->slot = (uint8_t)UseMove(side, move);
            Choose(side, SD_CHOICE_MOVE, a->slot);
        }
        mRampage[side] = kThrashMoves.count(move) ? move : 0;
        mCharging[side] = 0;
        mLastMove[side] = move;
        for (size_t i = 4; i < f.size(); i++) {
            if (f[i] == "[miss]" || f[i] == "[notarget]") a->missed = 1;
        }
        mGranted = 0;
        // old logs have no line for these moves' effects, only for their failure ("-fail" takes it back)
        const auto& moveNames = GetData().moveNames;
        auto name = moveNames.find(move);
        int flag = name != moveNames.end() ? FlagOf(EffectKey(name->second)) : 0;
        if ((flag & kOwnEffects) && !(mState[side].flags & flag)) {
            SetFlag(side, flag, true);
            mGranted = flag;
        }
    }

    void Cant(int side, const std::vector<std::string>& f) {
        SdAction* a = StartAction(side);
        if (a == nullptr) return;
        std::string reason = f.size() > 3 ? EffectKey(f[3]) : "";
        if (reason == "SLP") a->kind = SD_ACT_ASLEEP;
        else if (reason == "FRZ") a->kind = SD_ACT_FROZEN;
        else if (reason == "PAR") a->kind = SD_ACT_PARALYZED;
        else if (reason == "PARTIALLYTRAPPED") a->kind = SD_ACT_TRAPPED;
        else if (reason == "RECHARGE") a->kind = SD_ACT_RECHARGE;
        else if (reason == "DISABLE") a->kind = SD_ACT_DISABLED;
        else if (reason == "FLINCH") {
            a->kind = SD_ACT_FLINCHED;
            if (Act(!side)->kind == SD_ACT_MOVE) Act(!side)->secondary = 1; // the other side's move did it
        } else {
            a->kind = SD_ACT_PARALYZED;
            warnings.push_back("turn " + std::to_string(turns.back().number) + ": cannot move because of " + reason);
        }
        if (a->kind == SD_ACT_DISABLED && f.size() > 4 && !f[4].empty()) {
            a->move = (uint8_t)MoveId(f[4]);
            a->slot = (uint8_t)UseMove(side, a->move);
        }
        Choose(side, SD_CHOICE_MOVE, a->slot);
    }

    void Damage(int side, const std::vector<std::string>& f, const std::string& from) {
        std::string cause = EffectKey(from);
        SdAction* a = Act(mActor);
        SdMonState after = mState[side];
        if (f.size() > 3) ReadCondition(f[3], after);
        after.flags = mState[side].flags;
        if (cause == "PSN" || cause == "TOX" || cause == "BRN") {
            if (side == mActor) {
                Residual();
                a->poisonHp = after.hp;
            }
        } else if (cause == "LEECHSEED") {
            if (side == mActor) {
                Residual();
                a->seedHp = after.hp;
            }
        } else if (cause == "CONFUSION" || (cause.empty() && side == mActor && a->confusion == SD_CONF_ACTIVE && !a->kind)) {
            if ((a = StartAction(side)) != nullptr) {
                a->kind = SD_ACT_HURT_ITSELF;
                a->selfHp = after.hp;
                Choose(side, SD_CHOICE_MOVE, 0);
            }
        } else if (cause.empty() && a != nullptr) {
            if (side != mActor) {
                if (a->hits < SD_MAX_HITS) a->hitHp[a->hits++] = after.hp;
            } else if (a->missed) {
                a->selfHp = after.hp; // Jump Kick
            }
        }
        mState[side] = after;
    }

    void SetFlag(int side, int flag, bool on) {
        if (on) mState[side].flags |= flag;
        else mState[side].flags &= ~flag;
    }

    static int FlagOf(const std::string& effect) {
        if (effect == "CONFUSION") return SD_FLAG_CONFUSED;
        if (effect == "SUBSTITUTE") return SD_FLAG_SUBSTITUTE;
        if (effect == "LEECHSEED") return SD_FLAG_SEEDED;
        if (effect == "REFLECT") return SD_FLAG_REFLECT;
        if (effect == "LIGHTSCREEN") return SD_FLAG_LIGHT_SCREEN;
        if (effect == "MIST") return SD_FLAG_MIST;
        if (effect == "FOCUSENERGY") return SD_FLAG_FOCUS_ENERGY;
        if (effect == "TOXICCOUNTER") return SD_FLAG_TOXIC;
        return 0;
    }

    void Line(const std::string& tag, const std::vector<std::string>& f) {
        int side = f.size() > 2 ? SideOf(f[2]) : -1;
        std::string from;
        bool silent = false;
        for (size_t i = 3; i < f.size(); i++) {
            if (StartsWith(f[i], "[from]")) from = Strip(f[i].substr(6));
            if (f[i] == "[silent]") silent = true;
        }
        if (tag == "-activate" && f.size() > 3 && EffectKey(f[3]) == "HAZE") {
            for (int s = 0; s < 2; s++) mState[s].flags &= SD_FLAG_SUBSTITUTE;
            return;
        }
        if (side < 0) return;
        if (tag == "switch" || tag == "drag") {
            if (f.size() > 3) Switch(side, f);
            return;
        }
        if (mActive[side] == nullptr) return;
        const std::string effect = f.size() > 3 ? EffectKey(f[3]) : "";
        SdAction* a = Act(mActor);
        if (tag == "move" && f.size() > 3) {
            Move(side, f, from);
        } else if (tag == "cant") {
            Cant(side, f);
        } else if (tag == "-damage") {
            Damage(side, f, from);
        } else if (tag == "-heal" || tag == "-sethp") {
            if (f.size() > 3) {
                uint8_t flags = mState[side].flags;
                ReadCondition(f[3], mState[side]);
                mState[side].flags = flags;
            }
        } else if (tag == "faint") {
            mState[side].hp = 0;
            mState[side].status = 0;
            mFainted[side] = true;
            mActive[side]->state = mState[side];
        } else if (tag == "-status") {
            mState[side].status = (uint8_t)StatusBits(f.size() > 3 ? f[3] : "");
            if (f.size() > 3) SetFlag(side, SD_FLAG_TOXIC, f[3] == "tox");
            if (a != nullptr && side != mActor) a->secondary = 1;
        } else if (tag == "-curestatus") {
            if (effect == "SLP" && !silent && Turn() != nullptr &&
                (mActor != side || (a != nullptr && (a->kind == SD_ACT_NONE || a->kind == SD_ACT_ASLEEP))) &&
                Act(side)->kind != SD_ACT_MOVE) {
                SdAction* w = StartAction(side);
                w->kind = SD_ACT_WOKE_UP;
                Choose(side, SD_CHOICE_MOVE, 0);
            }
            mState[side].status = 0;
        } else if (tag == "-miss" || tag == "-fail" || tag == "-immune") {
            // "-fail" names the Pokémon it failed on or the one that failed
            if (a != nullptr && a->kind == SD_ACT_MOVE && a->hits == 0 &&
                (tag != "-immune" || f.back() == "[ohko]" || a->move == kDreamEater || a->called == kDreamEater)) {
                // (the engine sees the types' immunities for itself)
                a->missed = 1;
                SetFlag(mActor, mGranted, false);
                mGranted = 0;
            }
        } else if (tag == "-crit") {
            if (a != nullptr) a->crit = 1;
        } else if (tag == "-prepare") {
            mCharging[side] = f.size() > 3 ? MoveId(f[3]) : 0;
        } else if (tag == "-activate") {
            if (effect == "CONFUSION") {
                if (SdAction* c = StartAction(side)) c->confusion = SD_CONF_ACTIVE;
            } else if (effect == "SUBSTITUTE" && a != nullptr && side != mActor) {
                if (a->hits < SD_MAX_HITS) a->hitHp[a->hits++] = -1;
            } else if (effect == "BIDE") {
                if (SdAction* b = StartAction(side)) {
                    b->kind = SD_ACT_BIDE_STORING;
                    b->move = kBide;
                    b->slot = (uint8_t)UseMove(side, kBide);
                    Choose(side, SD_CHOICE_MOVE, b->slot);
                }
            }
        } else if (tag == "-start") {
            if (int flag = FlagOf(effect)) {
                SetFlag(side, flag, true);
                if (flag == SD_FLAG_CONFUSED && a != nullptr) {
                    if (side != mActor) a->secondary = 1;
                    else a->gotConfused = 1, mRampage[side] = 0;
                }
            } else if ((effect == "MIMIC" || effect == "DISABLE") && f.size() > 4 && a != nullptr) {
                a->gotMove = (uint8_t)MoveId(f[4]);
                // the other Pokémon has the move Mimic copied, the disabled one has the move Disable hit
                UseMove(effect == "MIMIC" ? !side : side, a->gotMove);
            }
        } else if (tag == "-end") {
            int flag = FlagOf(effect);
            if (flag == SD_FLAG_CONFUSED && !silent) {
                if (SdAction* c = StartAction(side)) c->confusion = SD_CONF_ENDED;
            } else if (flag == SD_FLAG_SUBSTITUTE && a != nullptr && side != mActor) {
                a->subBroke = 1;
                if (a->hits < SD_MAX_HITS) a->hitHp[a->hits++] = -1;
            } else if (effect == "DISABLE" && !silent) {
                if (SdAction* d = StartAction(side)) d->disableEnded = 1;
            } else if (effect == "BIDE" && !silent) {
                if (SdAction* b = StartAction(side)) {
                    b->kind = SD_ACT_MOVE;
                    b->cont = SD_CONT_BIDE;
                    b->move = kBide;
                    b->slot = (uint8_t)UseMove(side, kBide);
                    Choose(side, SD_CHOICE_MOVE, b->slot);
                }
            }
            if (flag) SetFlag(side, flag, false);
        } else if (tag == "-unboost") {
            if (a != nullptr && side != mActor) a->secondary = 1;
        } else if (tag == "-transform") {
            mTransformed[side] = true;
        }
    }
};

std::string HtmlUnescape(const std::string& s) {
    static const std::pair<const char*, const char*> kEntities[] = { { "&amp;", "&" },   { "&lt;", "<" },    { "&gt;", ">" },
                                                                     { "&quot;", "\"" }, { "&#39;", "'" },   { "&#x27;", "'" },
                                                                     { "&#x2f;", "/" },  { "&#x2F;", "/" }, { "&apos;", "'" } };
    std::string out;
    for (size_t i = 0; i < s.size();) {
        bool done = false;
        for (auto& e : kEntities) {
            size_t n = strlen(e.first);
            if (s[i] == '&' && s.compare(i, n, e.first) == 0) {
                out += e.second;
                i += n;
                done = true;
                break;
            }
        }
        if (!done) out += s[i++];
    }
    return out;
}

// the string value of "log" in a replay's JSON (replay.pokemonshowdown.com/<id>.json)
std::string JsonLog(const std::string& text) {
    size_t p = text.find("\"log\"");
    if (p == std::string::npos || (p = text.find(':', p)) == std::string::npos) return "";
    if ((p = text.find('"', p)) == std::string::npos) return "";
    std::string out;
    for (p++; p < text.size() && text[p] != '"'; p++) {
        if (text[p] != '\\' || p + 1 >= text.size()) {
            out += text[p];
            continue;
        }
        char c = text[++p];
        if (c == 'n') out += '\n';
        else if (c == 'u' && p + 4 < text.size()) {
            unsigned v = (unsigned)strtoul(text.substr(p + 1, 4).c_str(), nullptr, 16);
            p += 4;
            if (v < 0x80) out += (char)v;
            else if (v < 0x800) out += (char)(0xC0 | v >> 6), out += (char)(0x80 | (v & 0x3F));
            else out += (char)(0xE0 | v >> 12), out += (char)(0x80 | (v >> 6 & 0x3F)), out += (char)(0x80 | (v & 0x3F));
        } else if (c != 'r' && c != 't') out += c;
    }
    return out;
}

} // namespace

std::string ExtractLog(const std::string& text) {
    std::string log = text;
    const char* marker = "class=\"battle-log-data\">";
    size_t a = text.find(marker), start = text.find_first_not_of(" \t\r\n\xEF\xBB\xBF");
    if (a != std::string::npos) {
        a += strlen(marker);
        size_t b = text.find("</script>", a);
        log = HtmlUnescape(text.substr(a, b == std::string::npos ? std::string::npos : b - a));
        // "\/" in the page's copy of the log
        std::string out;
        for (size_t i = 0; i < log.size(); i++) {
            if (log[i] != '\\' || i + 1 >= log.size() || log[i + 1] != '/') out += log[i];
        }
        log = out;
    } else if (start != std::string::npos && text[start] == '{') {
        log = JsonLog(text);
    }
    if (log.find("|turn|") == std::string::npos && log.find("|switch|") == std::string::npos) return "";
    return log;
}

uint32_t IdOf(const std::string& log) {
    uint32_t crc = 0xFFFFFFFFu;
    for (unsigned char c : log) {
        crc ^= c;
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

bool Convert(const std::string& log, Result& out, std::string& error) {
    Reader r;
    try {
        r.Run(Split(log, '\n'));
        for (int s = 0; s < 2; s++) {
            if (r.teams[s].empty()) throw ConvertError{ "a side has no Pokemon" };
        }
    } catch (const ConvertError& e) {
        error = e.what;
        return false;
    }
    out = Result{};
    out.turns = std::move(r.turns);
    out.warnings = std::move(r.warnings);
    out.p1 = r.names[0];
    out.p2 = r.names[1];
    out.format = r.format;
    SdBattle& b = out.battle;
    b.turnCount = (int)out.turns.size();
    b.winner = r.winner;
    for (int s = 0; s < 2; s++) {
        GameName(r.names[s], b.trainer[s]);
        b.trainerId[s] = (uint16_t)IdOf(r.names[s]);
        if (b.trainer[s][0] == 0) snprintf(b.trainer[s], sizeof b.trainer[s], "P%d", s + 1);
        b.teamSize[s] = (int)r.teams[s].size();
        for (size_t i = 0; i < r.teams[s].size(); i++) {
            const Mon& m = *r.teams[s][i];
            SdMon& o = b.team[s][i];
            o.species = (uint8_t)m.id;
            o.level = (uint8_t)m.level;
            for (size_t k = 0; k < m.moves.size(); k++) o.moves[k] = (uint8_t)m.moves[k];
            if (Key(m.name) != Key(m.species)) GameName(m.name, o.nickname);
        }
    }
    b.turns = out.turns.data();
    return true;
}

std::string Describe(const Result& r) {
    static const char* const kKinds[] = { "-",      "move",     "asleep",   "woke",     "frozen", "paralyzed",
                                          "trapped", "flinched", "recharge", "disabled", "hurt",   "biding" };
    static const char* const kConts[] = { "", " trap", " thrash", " charged", " bide", " rage" };
    std::string out = r.p1 + " vs " + r.p2 + " [" + r.format + "] winner " + std::to_string(r.battle.winner) + "\n";
    char buf[256];
    for (const SdTurn& t : r.turns) {
        snprintf(buf, sizeof buf, "turn %d first %d repl %d %d\n", t.number, t.first, t.replacement[0], t.replacement[1]);
        out += buf;
        for (int k = 0; k < 2; k++) {
            int s = t.first == 1 ? !k : k;
            const SdAction& a = t.action[s];
            if (t.choice[s] == SD_CHOICE_SWITCH) {
                snprintf(buf, sizeof buf, "  p%d switch %d (%d%%)\n", s + 1, t.arg[s], t.entered[s].hp);
                out += buf;
            }
            if (!a.kind) continue;
            const auto& names = GetData().moveNames;
            auto name = names.find(a.move), called = names.find(a.called);
            snprintf(buf, sizeof buf, "  p%d %s %s%s%s%s%s%s%s%s", s + 1, kKinds[a.kind],
                     name != names.end() ? name->second.c_str() : "", called != names.end() ? ">" : "",
                     called != names.end() ? called->second.c_str() : "", kConts[a.cont],
                     a.missed ? " miss" : "", a.crit ? " crit" : "", a.secondary ? " side" : "", a.subBroke ? " subbreak" : "");
            out += buf;
            for (int i = 0; i < a.hits; i++) out += " hit:" + std::to_string(a.hitHp[i]);
            snprintf(buf, sizeof buf, " | %d/%02X/%02X %d/%02X/%02X psn %d seed %d self %d\n", a.done[0].hp, a.done[0].status,
                     a.done[0].flags, a.done[1].hp, a.done[1].status, a.done[1].flags, a.poisonHp, a.seedHp, a.selfHp);
            out += buf;
        }
    }
    return out;
}

} // namespace ShowdownReplay

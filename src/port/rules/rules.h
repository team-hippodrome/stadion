// The battle rules as settings: the player's rule set and the rules changed from it (gRules.Choice), for the launcher
// and rules.cpp. The battle engine's side is port_rules.h; the tables come from rules.json (tools/gen_rules.py).
#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace Port {

struct RuleSet {
    const char* id;
    const char* name;
    const char* shortName;
    bool preset; // offered as a whole; the others' options can only be picked one by one
};

struct RuleOption {
    const char* id;
    bool works;        // false: still to be written, cannot be chosen
    uint32_t ruleSets; // the rule sets that have it, a bit each
    const char* label;
    const char* detail;
    bool In(int ruleSet) const { return (ruleSets >> ruleSet & 1) != 0; }
};

// how far up the page a rule stands
enum class RuleLevel { Top, Common, Uncommon, Edgecase };

// a rule matters only while the player has chosen one of these options of another one
struct RuleCondition {
    int rule;
    uint32_t options; // a bit each
    int alternative;  // all conditions of one alternative have to hold; one alternative is enough
};

struct Rule {
    const char* id;
    const char* title;
    const char* question;
    RuleLevel level;
    int chapter;
    int firstOption, optionCount;
    int firstCondition, conditionCount;
};

std::span<const RuleSet> RuleSets();
std::span<const Rule> Rules();
std::span<const RuleOption> RuleOptions(int rule);
std::span<const char* const> RuleChapters();
bool RuleWorks(int rule);  // it has options to choose from
bool RuleActive(int rule); // it matters with what is chosen for the others (rules.json "depends_on")

int RuleChoice(int rule); // the option the player has chosen
void ChooseRuleOption(int rule, int option);

// A rule set can be chosen once all its options work: how many of those that differ from this game's (and matter) do
struct RuleSetProgress {
    int working, total;
    bool Ready() const { return working == total; }
};
RuleSetProgress RuleSetState(int ruleSet);
void ChooseRuleSet(int ruleSet);
int ChosenRuleSet(); // the preset that all rules that matter match, or -1: a mix of the player's own

// The choice as one line of text: a rule set, then the rules that differ from it ("stadium1 hb.recharge_on_ko=no").
// Reading one skips what this version does not know. PORT_RULES overrides the setting (and is then not saved).
std::string RulesText();
bool ReadRulesText(const std::string& text); // false: not such a text, nothing changed

} // namespace Port

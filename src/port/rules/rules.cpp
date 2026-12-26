// The battle rules' settings and the answers of the running battle (rules.h, port_rules.h).
#include "rules.h"
#include "port_rules.h"
#include "../generated/rule_ids.h"

#include <libultraship/libultraship.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace Port {

namespace {

struct RuleAnswer {
    int rule, option;
};

#include "../generated/rule_table.inc"

constexpr const char* kSetting = "gRules.Choice";

using Answers = std::array<uint8_t, RULE_COUNT>;

int FindRuleSet(const std::string& id) {
    for (int s = 0; s < (int)std::size(kRuleSets); s++) {
        if (id == kRuleSets[s].id) return s;
    }
    return -1;
}

int FindRule(const std::string& id) {
    for (int r = 0; r < RULE_COUNT; r++) {
        if (id == kRules[r].id) return r;
    }
    return -1;
}

// A rule set has no option where a rule means nothing to it (Steel's weaknesses in a game without Steel). Should
// the player then make it matter, the newest rules that know it answer.
int OptionOf(int rule, int ruleSet) {
    const auto options = RuleOptions(rule);
    auto find = [&](int set) {
        for (int o = 0; o < (int)options.size(); o++) {
            if (options[o].In(set)) return o;
        }
        return -1;
    };
    int option = find(ruleSet);
    for (int set = (int)std::size(kRuleSets) - 1; option < 0 && set >= 0; set--) {
        if (kRuleSets[set].preset) option = find(set);
    }
    return std::max(option, 0);
}

Answers AnswersOf(int ruleSet) {
    Answers a;
    for (int r = 0; r < RULE_COUNT; r++) a[r] = (uint8_t)OptionOf(r, ruleSet);
    return a;
}

int AnswerIn(int rule, const Answers& a);
bool Active(int rule, const Answers& a);

// what a rule or an option depends on
bool Hold(int first, int count, const Answers& a) {
    const auto conditions = std::span(kRuleConditions).subspan(first, count);
    if (conditions.empty()) return true;
    for (size_t i = 0; i < conditions.size();) {
        const int alternative = conditions[i].alternative;
        bool holds = true;
        for (; i < conditions.size() && conditions[i].alternative == alternative; i++) {
            const RuleCondition& c = conditions[i];
            holds = holds && (c.options >> AnswerIn(c.rule, a) & 1) != 0 && Active(c.rule, a);
        }
        if (holds) return true;
    }
    return false;
}

// with these answers to the others, whether the rule matters
bool Active(int rule, const Answers& a) {
    return Hold(kRules[rule].firstCondition, kRules[rule].conditionCount, a);
}

bool There(int rule, int option, const Answers& a) {
    const RuleOption& o = RuleOptions(rule)[option];
    return Hold(o.firstCondition, o.conditionCount, a);
}

// The answer to a rule: a[rule], unless another rule's answer takes that option away. Then the nearest option above it that
// is there answers, or else below. a keeps what was chosen, for when it is there again.
int AnswerIn(int rule, const Answers& a) {
    for (int o = a[rule]; o >= 0; o--) {
        if (There(rule, o, a)) return o;
    }
    for (int o = a[rule] + 1; o < kRules[rule].optionCount; o++) {
        if (There(rule, o, a)) return o;
    }
    return a[rule];
}

Answers AnswersIn(const Answers& a) {
    Answers in;
    for (int r = 0; r < RULE_COUNT; r++) in[r] = (uint8_t)AnswerIn(r, a);
    return in;
}

struct Choice {
    int base = kOwnRuleSet; // what it is written down as a change of
    Answers answers = AnswersOf(kOwnRuleSet);
};

bool Parse(const std::string& text, Choice& out) {
    std::istringstream words(text);
    std::string word;
    if (!(words >> word) || (out.base = FindRuleSet(word)) < 0) return false;
    out.answers = AnswersOf(out.base);
    while (words >> word) {
        const size_t eq = word.find('=');
        const int rule = eq == std::string::npos ? -1 : FindRule(word.substr(0, eq));
        if (rule < 0) continue;
        const auto options = RuleOptions(rule);
        for (int o = 0; o < (int)options.size(); o++) {
            if (word.compare(eq + 1, std::string::npos, options[o].id) == 0) {
                out.answers[rule] = (uint8_t)o;
            }
        }
    }
    return true;
}

std::string Write(const Choice& c) {
    std::string text = kRuleSets[c.base].id;
    const Answers base = AnswersOf(c.base);
    for (int r = 0; r < RULE_COUNT; r++) {
        if (c.answers[r] != base[r]) text += std::string(" ") + kRules[r].id + "=" + RuleOptions(r)[c.answers[r]].id;
    }
    return text;
}

Choice& Current() {
    static Choice choice = [] {
        Choice c;
        const char* env = getenv("PORT_RULES");
        const std::string text = env != nullptr ? env : CVarGetString(kSetting, "");
        if (!text.empty() && !Parse(text, c)) {
            fprintf(stderr, "[rules] not a choice of rules: %s\n", text.c_str());
            c = Choice();
        }
        return c;
    }();
    return choice;
}

void Save() {
    Choice& c = Current();
    if (const int set = ChosenRuleSet(); set >= 0) c.base = set;
    if (getenv("PORT_RULES") != nullptr) return;
    CVarSetString(kSetting, Write(c).c_str());
    CVarSave();
}

Answers sBattle = AnswersOf(kOwnRuleSet);

} // namespace

std::span<const RuleSet> RuleSets() {
    return kRuleSets;
}
std::span<const Rule> Rules() {
    return kRules;
}
std::span<const RuleOption> RuleOptions(int rule) {
    return std::span(kRuleOptions).subspan(kRules[rule].firstOption, kRules[rule].optionCount);
}
std::span<const char* const> RuleChapters() {
    return kRuleChapters;
}

bool RuleActive(int rule) {
    return Active(rule, Current().answers);
}

bool RuleOptionThere(int rule, int option) {
    return There(rule, option, Current().answers);
}

int RuleChoice(int rule) {
    return AnswerIn(rule, Current().answers);
}

void ChooseRuleOption(int rule, int option) {
    if (!RuleOptionThere(rule, option)) return;
    Current().answers[rule] = (uint8_t)option;
    Save();
}

void ChooseRuleSet(int ruleSet) {
    Current() = { ruleSet, AnswersOf(ruleSet) };
    Save();
}

int ChosenRuleSet() {
    const Answers now = AnswersIn(Current().answers);
    for (int s = 0; s < (int)std::size(kRuleSets); s++) {
        if (!kRuleSets[s].preset) continue;
        const Answers set = AnswersIn(AnswersOf(s));
        bool same = true;
        for (int r = 0; r < RULE_COUNT && same; r++) same = now[r] == set[r] || !Active(r, now);
        if (same) return s;
    }
    return -1;
}

int OwnRuleSet() {
    return kOwnRuleSet;
}

bool RuleChanged(int rule) {
    static const Answers own = AnswersIn(AnswersOf(kOwnRuleSet));
    return RuleActive(rule) && (!Active(rule, own) || RuleChoice(rule) != own[rule]);
}

std::string RulesText() {
    return Write(Current());
}

bool ReadRulesText(const std::string& text) {
    Choice c;
    if (!Parse(text, c)) return false;
    Current() = c;
    Save();
    return true;
}

} // namespace Port

extern "C" void Port_FreezeRules(int replay) {
    using namespace Port;
    if (replay) {
        sBattle = AnswersOf(kOwnRuleSet);
        for (const RuleAnswer& a : kReplayAnswers) sBattle[a.rule] = (uint8_t)a.option;
    } else {
        sBattle = AnswersIn(Current().answers);
        if (ChosenRuleSet() != kOwnRuleSet) fprintf(stderr, "[rules] this battle: %s\n", RulesText().c_str());
    }
}

extern "C" int Port_RuleAnswer(int rule) {
    return Port::sBattle[rule];
}

extern "C" int Port_RuleChosen(int rule) {
    return Port::RuleChoice(rule);
}

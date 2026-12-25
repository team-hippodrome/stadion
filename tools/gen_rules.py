#!/usr/bin/env python3
"""Writes the tables of the battle rules from src/port/rules/rules.json:
  src/port/generated/rule_ids.h      the rules and their options, as enums (for the rule functions, C)
  src/port/generated/rule_table.inc  the same with their texts and rule sets (for rules.cpp)

Usage: tools/gen_rules.py            write them
       tools/gen_rules.py --check    fail if they are not what rules.json gives

rules.json holds every rule the games disagree on, with the answer ("option") of each rule set. Per rule:
  "level"       top, common, uncommon or edgecase: how far up the launcher's page it stands. Within a level the page
                keeps the file's order.
  "depends_on"  when the rule matters, {rule id: option id}: all of these have to be chosen, or the page hides the rule
                and a rule set matches whatever it says. A list of option ids means any of them; a list of such objects
                means any of those.
  "options"     each with the rule sets that have it. "works": a rule function in src/port/rules acts on it, and the
                launcher offers it. The others are still to be written; until then nobody can choose them.
"not_applicable" is the answer of a rule set to which the rule means nothing; it is never offered.
To make an option work, mark it, run this tool and write the function. Once an option works its id is in players'
settings: don't change it any more."""
import json, pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src/port/rules/rules.json"
IDS = ROOT / "src/port/generated/rule_ids.h"
TABLE = ROOT / "src/port/generated/rule_table.inc"
LEVELS = ["top", "common", "uncommon", "edgecase"]
OWN = "stadium1"  # this game: what every rule falls back to


def constant(text):
    return re.sub(r"[^A-Z0-9]+", "_", text.upper()).strip("_")


def string(text):
    return json.dumps(text, ensure_ascii=False)


def conditions(rule):
    """depends_on in its long form: a list of {rule id: [option ids]}, one of which has to hold"""
    found = rule.get("depends_on", [])
    return [{r: o if isinstance(o, list) else [o] for r, o in c.items()} for c in (found if isinstance(found, list) else [found])]


def load():
    data = json.loads(SOURCE.read_text(encoding="utf-8"))
    sets = [s["id"] for s in data["rule_sets"]]
    errors, seen, names = [], set(), set()
    for rule in data["rules"]:
        name = rule["id"]
        if name in seen or constant(name) in names:
            errors.append(f"{name}: there twice")
        seen.add(name)
        names.add(constant(name))
        answered = sorted(s for o in rule["options"] for s in o["sets"])
        if answered != sorted(sets):
            errors.append(f"{name}: each rule set needs exactly one option")
        if rule.get("level") not in LEVELS:
            errors.append(f"{name}: the level is one of {', '.join(LEVELS)}")
        keys = [o["id"] for o in rule["options"]]
        if len(keys) != len(set(keys)) or any(not re.fullmatch(r"[a-z0-9_]+", k) for k in keys):
            errors.append(f"{name}: option ids are unique, in lower case")
        works = [o for o in rule["options"] if o.get("works")]
        own = next((o for o in rule["options"] if OWN in o["sets"]), {"id": "not_applicable"})
        if works and not own.get("works") and own["id"] != "not_applicable":
            errors.append(f"{name}: the {OWN} option has to work too")
        if any(o["id"] == "not_applicable" for o in works):
            errors.append(f"{name}: not_applicable is nothing to choose")
        if len(works) == 1:
            errors.append(f"{name}: one working option is no choice")
    rules = {r["id"]: r for r in data["rules"]}
    ids = {name: [o["id"] for o in rule["options"]] for name, rule in rules.items()}
    for name, key in data["replay_viewer"].items():
        if key not in [o["id"] for o in rules.get(name, {"options": []})["options"] if o.get("works")]:
            errors.append(f"replay_viewer: {name} has no working option {key}")
    needs = {name: set() for name in rules}
    for name, rule in rules.items():
        for condition in conditions(rule):
            for other, options in condition.items():
                needs[name].add(other)
                for option in options:
                    if option not in ids.get(other, []):
                        errors.append(f"{name}: depends on {other}={option}, which does not exist")
    for name in rules:  # a rule may not depend on itself through others
        reached, todo = set(), list(needs[name])
        while todo:
            other = todo.pop()
            if other == name:
                errors.append(f"{name}: depends on itself")
                break
            if other not in reached:
                reached.add(other)
                todo += needs.get(other, ())
    if errors:
        sys.exit("rules.json:\n" + "\n".join(errors))
    return data


def ids(data):
    out = ["// Written by tools/gen_rules.py from src/port/rules/rules.json. Do not edit.",
           "#ifndef PORT_RULE_IDS_H", "#define PORT_RULE_IDS_H", "", "enum {"]
    out += [f"    RULE_{constant(r['id'])}," for r in data["rules"]]
    out += ["    RULE_COUNT", "};", "", "// the options that work"]
    for rule in data["rules"]:
        # (the unwritten ones too: a function may ask about another chapter's option before that one can be chosen)
        keys = [f"RULE_{constant(rule['id'])}__{constant(o['id'])} = {i}" for i, o in enumerate(rule["options"])]
        out.append("enum { " + ", ".join(keys) + " };")
    return "\n".join(out + ["", "#endif", ""])


def table(data):
    sets = [s["id"] for s in data["rule_sets"]]
    chapters = list(dict.fromkeys(r["category"] for r in data["rules"]))
    index = {r["id"]: i for i, r in enumerate(data["rules"])}
    out = ["// Written by tools/gen_rules.py from src/port/rules/rules.json. Do not edit.",
           f"constexpr int kOwnRuleSet = {sets.index(OWN)};", "const RuleSet kRuleSets[] = {"]
    out += [f"    {{ {string(s['id'])}, {string(s['name'])}, {string(s['short'])}, {str(s['preset']).lower()} }}," for s in data["rule_sets"]]
    out += ["};", "const char* const kRuleChapters[] = {"] + [f"    {string(c)}," for c in chapters] + ["};"]
    out.append("const RuleOption kRuleOptions[] = { // id, works, rule sets (bits), label, detail")
    first, firsts = 0, []
    for rule in data["rules"]:
        firsts.append(first)
        first += len(rule["options"])
        for o in rule["options"]:
            bits = sum(1 << sets.index(s) for s in o["sets"])
            works = str(o.get("works", False)).lower()
            out.append(f"    {{ {string(o['id'])}, {works}, 0x{bits:02X}, {string(o['label'])}, {string(o['detail'])} }},")
    out += ["};", "const RuleCondition kRuleConditions[] = { // rule, options (bits), which of the alternatives"]
    first_condition, spans = 0, []
    for rule in data["rules"]:
        rows = []
        for alternative, condition in enumerate(conditions(rule)):
            for other, wanted in condition.items():
                all_ids = [o["id"] for o in data["rules"][index[other]]["options"]]
                bits = sum(1 << all_ids.index(o) for o in wanted)
                rows.append(f"    {{ {index[other]}, 0x{bits:X}, {alternative} }}, // {rule['id']}: {other}={'/'.join(wanted)}")
        spans.append((first_condition, len(rows)))
        first_condition += len(rows)
        out += rows
    out += ["};", "const Rule kRules[] = { // id, title, question, level, chapter, options (first, count), conditions (first, count)"]
    for rule, at, span in zip(data["rules"], firsts, spans):
        out.append(f"    {{ {string(rule['id'])}, {string(rule['title'])}, {string(rule['question'])}, "
                   f"RuleLevel::{rule['level'].capitalize()}, {chapters.index(rule['category'])}, {at}, {len(rule['options'])}, "
                   f"{span[0]}, {span[1]} }},")
    out += ["};", "const RuleAnswer kReplayAnswers[] = {"]
    for name, key in data["replay_viewer"].items():
        keys = [o["id"] for o in data["rules"][index[name]]["options"]]
        out.append(f"    {{ {index[name]}, {keys.index(key)} }}, // {name}: {key}")
    return "\n".join(out + ["};", ""])


def main():
    data = load()
    stale = []
    for path, text in ((IDS, ids(data)), (TABLE, table(data))):
        if "--check" not in sys.argv[1:]:
            path.write_text(text, encoding="utf-8")
        elif not path.exists() or path.read_text(encoding="utf-8") != text:
            stale.append(str(path.relative_to(ROOT)))
    if stale:
        sys.exit("out of date, run tools/gen_rules.py: " + ", ".join(stale))
    working = sum(any("works" in o for o in r["options"]) for r in data["rules"])
    print(f"OK: {len(data['rules'])} rules, {working} of them work")


if __name__ == "__main__":
    main()

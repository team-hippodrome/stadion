#!/usr/bin/env python3
"""Writes the tables of the battle rules from src/port/rules/rules.json:
  src/port/generated/rule_ids.h      the rules and their options, as enums (for the rule functions, C)
  src/port/generated/rule_table.inc  the same with their texts and rule sets (for rules.cpp)
  translation/rules.csv              a row for every text, in the page's order, with its translations. They are found by
                                     the English text, so a text changed in rules.json starts again with empty cells
                                     (the launcher shows the English for these; git has the old ones).

Usage: tools/gen_rules.py            write them
       tools/gen_rules.py --check    fail if they are not what rules.json gives

rules.json holds every rule the games disagree on, with the answer ("option") of each rule set. Per rule:
  "level"       top, common, uncommon or edgecase: how far up the launcher's page it stands. Within a level the page
                keeps the file's order.
  "depends_on"  when the rule matters, {rule id: option id}: all of these have to be chosen, or the page hides the rule
                and a rule set matches whatever it says. A list of option ids means any of them; a list of such objects
                means any of those.
  "options"     each with the rule sets that have it. A rule function in src/port/rules acts on each of them. An option
                can have a "depends_on" of its own: without it the page leaves that option out. If it was the player's choice,
                the nearest option above it that is there answers (or else below), until it is there again.
A rule set to which a rule means nothing has none of its options. The rule then has a "depends_on", or a "note" with the
reason.
To add an option, write it there, run this tool and write the function. Its id is in players' settings from then on:
don't change it any more."""
import csv, io, json, pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src/port/rules/rules.json"
IDS = ROOT / "src/port/generated/rule_ids.h"
TABLE = ROOT / "src/port/generated/rule_table.inc"
TEXTS = ROOT / "translation/rules.csv"
LANGUAGES = ["es", "jp", "pt", "de", "ko", "fr", "it"]
LEVELS = ["top", "common", "uncommon", "edgecase"]
OWN = "stadium1"  # this game: what every rule falls back to


def constant(text):
    return re.sub(r"[^A-Z0-9]+", "_", text.upper()).strip("_")


def string(text):
    return json.dumps(text, ensure_ascii=False)


def conditions(entry):
    """depends_on of a rule or an option in its long form: a list of {rule id: [option ids]}, one of which has to hold"""
    found = entry.get("depends_on", [])
    return [{r: o if isinstance(o, list) else [o] for r, o in c.items()} for c in (found if isinstance(found, list) else [found])]


def answer(rules, name, rule_set):
    return next((o["id"] for o in rules.get(name, {"options": []})["options"] if rule_set in o["sets"]), None)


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
        if len(answered) != len(set(answered)) or not set(answered) <= set(sets):
            errors.append(f"{name}: a rule set has one option at most, and is one of {', '.join(sets)}")
        if len(answered) < len(sets) and not ("depends_on" in rule or "note" in rule):
            errors.append(f"{name}: no option for {', '.join(s for s in sets if s not in answered)}, and no note why")
        if rule.get("level") not in LEVELS:
            errors.append(f"{name}: the level is one of {', '.join(LEVELS)}")
        keys = [o["id"] for o in rule["options"]]
        if len(keys) != len(set(keys)) or any(not re.fullmatch(r"[a-z0-9_]+", k) for k in keys):
            errors.append(f"{name}: option ids are unique, in lower case")
        if len(keys) < 2:
            errors.append(f"{name}: one option is no choice")
    rules = {r["id"]: r for r in data["rules"]}
    ids = {name: [o["id"] for o in rule["options"]] for name, rule in rules.items()}
    for name, key in data["replay_viewer"].items():
        if key not in [o["id"] for o in rules.get(name, {"options": []})["options"]]:
            errors.append(f"replay_viewer: {name} has no option {key}")
    needs = {name: set() for name in rules}
    for name, rule in rules.items():
        for entry in (rule, *rule["options"]):
            for condition in conditions(entry):
                for other, options in condition.items():
                    needs[name].add(other)
                    for option in options:
                        if option not in ids.get(other, []):
                            errors.append(f"{name}: depends on {other}={option}, which does not exist")
        if all("depends_on" in o for o in rule["options"]):
            errors.append(f"{name}: one option has to be there always")
        for option in rule["options"]:
            for s in option["sets"]:
                if "depends_on" in option and not any(all(answer(rules, other, s) in keys for other, keys in c.items())
                                                      for c in conditions(option)):
                    errors.append(f"{name}: {s} has {option['id']}, but not what it depends on")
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
    out += ["    RULE_COUNT", "};", ""]
    for rule in data["rules"]:
        keys = [f"RULE_{constant(rule['id'])}__{constant(o['id'])} = {i}" for i, o in enumerate(rule["options"])]
        out.append("enum { " + ", ".join(keys) + " };")
    return "\n".join(out + ["", "#endif", ""])


def table(data):
    sets = [s["id"] for s in data["rule_sets"]]
    chapters = list(dict.fromkeys(r["category"] for r in data["rules"]))
    index = {r["id"]: i for i, r in enumerate(data["rules"])}
    out = ["// Written by tools/gen_rules.py from src/port/rules/rules.json. Do not edit.",
           f"constexpr int kOwnRuleSet = {sets.index(OWN)};", "const RuleSet kRuleSets[] = {"]
    out += [f"    {{ {string(s['id'])}, {string(s['name'])}, {string(s['short'])}, {str(s['preset']).lower()}, {string(s['about'])} }}," for s in data["rule_sets"]]
    out += ["};", "const char* const kRuleChapters[] = {"] + [f"    {string(c)}," for c in chapters] + ["};"]
    rows, spans = [], {}  # the conditions, and where those of a rule or an option stand: (first, count)
    for rule in data["rules"]:
        for option in (None, *rule["options"]):
            start, name = len(rows), rule["id"] if option is None else f"{rule['id']}={option['id']}"
            for alternative, condition in enumerate(conditions(option or rule)):
                for other, wanted in condition.items():
                    all_ids = [o["id"] for o in data["rules"][index[other]]["options"]]
                    bits = sum(1 << all_ids.index(o) for o in wanted)
                    rows.append(f"    {{ {index[other]}, 0x{bits:X}, {alternative} }}, // {name}: {other}={'/'.join(wanted)}")
            spans[name] = (start, len(rows) - start) if len(rows) > start else (0, 0)
    out.append("const RuleOption kRuleOptions[] = { // id, rule sets (bits), label, detail, conditions (first, count)")
    first, firsts = 0, []
    for rule in data["rules"]:
        firsts.append(first)
        first += len(rule["options"])
        for o in rule["options"]:
            bits = sum(1 << sets.index(s) for s in o["sets"])
            needs = ", %d, %d" % spans[f"{rule['id']}={o['id']}"] if "depends_on" in o else ""
            out.append(f"    {{ {string(o['id'])}, 0x{bits:03X}, {string(o['label'])}, {string(o['detail'])}{needs} }},")
    out += ["};", "const RuleCondition kRuleConditions[] = { // rule, options (bits), which of the alternatives"]
    out += rows
    out += ["};", "const Rule kRules[] = { // id, title, question, level, chapter, options (first, count), conditions (first, count)"]
    for rule, at in zip(data["rules"], firsts):
        needs = "%d, %d" % spans[rule["id"]]
        out.append(f"    {{ {string(rule['id'])}, {string(rule['title'])}, {string(rule['question'])}, "
                   f"RuleLevel::{rule['level'].capitalize()}, {chapters.index(rule['category'])}, {at}, {len(rule['options'])}, "
                   f"{needs} }},")
    out += ["};", "const RuleAnswer kReplayAnswers[] = {"]
    for name, key in data["replay_viewer"].items():
        keys = [o["id"] for o in data["rules"][index[name]]["options"]]
        out.append(f"    {{ {index[name]}, {keys.index(key)} }}, // {name}: {key}")
    return "\n".join(out + ["};", ""])


def texts(data):
    """rules.csv: the texts the launcher shows, each once, with the translations the file has"""
    where = {}  # text -> what it is, for the translator
    for s in data["rule_sets"]:
        where.setdefault(s["name"], "A rule set")
    for s in data["rule_sets"]:
        where.setdefault(s["short"], "A rule set, short (190 px hold several of them)")
    for s in data["rule_sets"]:
        where.setdefault(s["about"], "What that rule set is")
    for rule in data["rules"]:
        where.setdefault(rule["category"], "Heading")
    for rule in data["rules"]:
        where.setdefault(rule["title"], f"Title of {rule['id']}")
        where.setdefault(rule["question"], "Its question")
        for option in rule["options"]:
            where.setdefault(option["label"], f"Option of {rule['id']} (a button)")
            if option["detail"]:
                where.setdefault(option["detail"], "What that option means")
    known = {}
    if TEXTS.exists():
        with open(TEXTS, encoding="utf-8", newline="") as f:
            known = {row["en"]: row for row in csv.DictReader(f)}
    out = io.StringIO()
    rows = csv.writer(out, lineterminator="\n")
    rows.writerow(["en", *LANGUAGES, "note"])
    for text, note in where.items():
        rows.writerow([text, *(known.get(text, {}).get(language, "") for language in LANGUAGES), note])
    return out.getvalue()


def main():
    data = load()
    stale = []
    for path, text in ((IDS, ids(data)), (TABLE, table(data)), (TEXTS, texts(data))):
        if "--check" not in sys.argv[1:]:
            path.write_text(text, encoding="utf-8")
        elif not path.exists() or path.read_text(encoding="utf-8") != text:
            stale.append(str(path.relative_to(ROOT)))
    if stale:
        sys.exit("out of date, run tools/gen_rules.py: " + ", ".join(stale))
    print(f"OK: {len(data['rules'])} rules")


if __name__ == "__main__":
    main()

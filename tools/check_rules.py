#!/usr/bin/env python3
"""Keeps the battle rules (src/port/rules) in order, so that a few hundred of them stay readable:
- the generated tables are what rules.json gives;
- a rule function asks for the answer to its question and never which game's rules are on, and reads no setting;
- the game's code only calls PortRule_* functions, each call marked "PORT:", and never looks at answers itself;
- every hook is declared, written and called, and every option that works is acted on somewhere."""
import json, pathlib, re, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
RULES = ROOT / "src/port/rules"
sys.path.insert(0, str(ROOT / "tools"))
from gen_rules import OWN, constant  # noqa: E402

GAMES = re.compile(r"stadium_?[0-9z]|\bjp_rg|intl_rb|yellow|red_?blue|\bgen_?[0-9]|modern|crystal|\bkep\b|RuleSet", re.I)


def code(path):
    """a C file's lines without comments and strings"""
    text = path.read_text(encoding="utf-8", errors="replace")
    text = re.sub(r"/\*.*?\*/|//[^\n]*|\"(?:[^\"\\\n]|\\.)*\"", lambda m: "\n" * m.group().count("\n"), text, flags=re.S)
    return text.split("\n")


def main():
    errors = []
    if subprocess.run([sys.executable, ROOT / "tools/gen_rules.py", "--check"], stdout=subprocess.DEVNULL).returncode:
        errors.append("the generated tables are out of date (above)")

    rule_code, asked, defined = "", set(), set()
    for path in sorted(RULES.glob("*.c")):
        for number, line in enumerate(code(path), 1):
            where = f"{path.relative_to(ROOT)}:{number}"
            if GAMES.search(line):
                errors.append(f"{where}: names a game; ask for the option instead (RULE_IS): {line.strip()}")
            if re.search(r"CVar|getenv|Port_RuleAnswer", line):
                errors.append(f"{where}: reads a setting; ask with RULE_IS: {line.strip()}")
            asked |= {f"{r}__{o}" for r, o in re.findall(r"RULE_IS(?:_FOR)?\(\s*(\w+),\s*(\w+)\s*[,)]", line)}
            # a row of a move table (move_data.c) asks too
            asked |= {f"{r}__{o}" for r, o in re.findall(r"\b(?:TYPE|EFFECT|POWER|ACCURACY|PP)\(\s*([A-Z]\w*),\s*(\w+),", line)}
            asked |= {f"{r}__{o}" for r in re.findall(r"\bCATEGORY\(\s*([A-Z]\w*),", line) for o in ("SPECIAL", "PHYSICAL")}
            rule_code += line + "\n"
    defined = set(re.findall(r"^(?!static)[\w \*]*?\b(PortRule_\w+)\([^;]*\{$", rule_code, re.M))
    header = "\n".join(code(RULES / "port_rules.h"))
    declared = set(re.findall(r"\b(PortRule_\w+)\(", header))

    called = set()
    for path in sorted((ROOT / "game").rglob("*.[ch]")):
        text = path.read_text(encoding="utf-8", errors="replace")
        if not re.search(r"PortRule_|RULE_IS|Port_RuleAnswer|rule_ids|gRules", text):
            continue
        for number, line in enumerate(text.split("\n"), 1):
            where = f"{path.relative_to(ROOT)}:{number}"
            if re.search(r"RULE_IS|Port_RuleAnswer|rule_ids|rule_answers|gRules", line):
                errors.append(f"{where}: looks at the rules itself; call a PortRule_ function: {line.strip()}")
            hooks = re.findall(r"\bPortRule_\w+", line)
            called |= set(hooks)
            before = text.split("\n")[max(0, number - 2):number]
            if hooks and not any("PORT:" in l for l in before):
                errors.append(f"{where}: a hook without its PORT: mark: {line.strip()}")
    for name in sorted(declared ^ defined):
        errors.append(f"{name}: " + ("declared, not written" if name in declared else "written, not in port_rules.h"))
    for name in sorted(defined - called):
        errors.append(f"{name}: never called by the game")

    for rule in json.loads((RULES / "rules.json").read_text(encoding="utf-8"))["rules"]:
        works = [o for o in rule["options"] if o.get("works")]
        for option in works:
            # (this game's own option is what a function falls back to, so it may go unnamed)
            if OWN not in option["sets"] and f"{constant(rule['id'])}__{constant(option['id'])}" not in asked:
                errors.append(f"rules.json: {rule['id']}={option['id']} is marked as working, but no rule function asks for it")

    print("\n".join(errors) or "OK: the battle rules are in order")
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()

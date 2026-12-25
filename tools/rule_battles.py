#!/usr/bin/env python3
"""Plays a short scripted battle for each battle rule that works, once per option, and checks that the option does what
it says (src/port/rules/rules.json). Every rule not under test is on this game's own answer.

Usage: tools/rule_battles.py [rule ...] [--out DIR] [--jobs N]
Needs the built port (--bin, default build/stadion; on Linux linked with -DCMAKE_EXE_LINKER_FLAGS=-rdynamic, so that a
roll can be forced for one function) and the ROM ($ROM), and on Linux without a screen xvfb-run. A battle takes a few
seconds. A working option without a battle here is reported."""
import concurrent.futures, json, os, pathlib, shutil, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import battle_xcheck as bx  # noqa: E402

SLASH, SPLASH, SUBSTITUTE, DOUBLE_TEAM, HYPER_BEAM, SPORE = 163, 150, 164, 104, 63, 147
MEWTWO, CHANSEY, GENGAR, DITTO, SNORLAX, CATERPIE = 150, 113, 94, 132, 143, 10
RECHARGE, TOXIC, TRANSFORMED = 0x20, 0x01, 0x08  # game/include/status.h


def mon(species, *moves, level=100, **fields):
    text = f"species={species} level={level}" + "".join(f" m{i + 1}={m}" for i, m in enumerate(moves))
    return text + "".join(f" {k}={v}" for k, v in fields.items())


class Battle:
    """a: the side whose move is under test, b: the other. Moves always hit and are never critical unless `rolls` says
    otherwise (a random function, "@" its caller, and the values it gives in turn)."""

    def __init__(self, a, b, acts_a, acts_b, turns=1, **rolls):
        self.lines = [f"seed 1\nintro 0\nthink 1\nnomusic\nstop {turns}"]
        for side, (mons, acts) in enumerate(((a, acts_a), (b, acts_b))):
            for slot, text in enumerate(mons if isinstance(mons, list) else [mons]):
                self.lines.append(f"mon {side} {slot} {text}")
            self.lines.append(f"act {side} {acts}")
        forced = {"Battle_RandomAccuracy": 0, "Battle_Random@Battle_CheckCriticalHit": 255,
                  "Battle_Random@Battle_CheckMonCanAct": 255}
        forced.update({k.replace("_at_", "@"): v for k, v in rolls.items()})
        self.lines += [f"rule {name} {value}" for name, value in forced.items()]


FAST = {"spd": 900}
idle = mon(CHANSEY, SPLASH)
behind_doll = mon(CHANSEY, SUBSTITUTE, **FAST)
evasive = mon(CHANSEY, DOUBLE_TEAM, SPLASH, **FAST)


# what a battle is judged by: the state after its last action (see battle_xcheck.STATE for the names)
def a(field):
    return lambda s: s["0.rt." + field]


def b(field):
    return lambda s: s["1.rt." + field]


def flag(value, bit):
    return lambda s: bool(value(s) & bit)


def b_hurt(s):
    return s["1.rt.hp"] < s["1.rt.max_hp"]


owes_recharge = flag(a("unk_4D"), RECHARGE)
b_owes_recharge = flag(b("unk_4D"), RECHARGE)

# rule: (the battle, what to look at, {option: what it should be})
BATTLES = {
    "hb.recharge_on_ko": (Battle(mon(MEWTWO, HYPER_BEAM), [mon(CATERPIE, SPLASH, level=5), idle], "m0", "m0"),
                          owes_recharge, {"no": False, "yes": True}),
    "hb.recharge_on_miss": (Battle(mon(MEWTWO, HYPER_BEAM), idle, "m0", "m0", Battle_RandomAccuracy=255),
                            owes_recharge, {"no": False, "yes": True}),
    "hb.recharge_on_sub_break": (Battle(mon(MEWTWO, HYPER_BEAM), mon(CATERPIE, SUBSTITUTE, level=50, **FAST), "m0", "m0"),
                                 owes_recharge, {"no": False, "yes": True}),
    # five strikes, the second breaks the Substitute
    "multi.sub_break_mid": (Battle(mon(SNORLAX, 31, atk=120), mon(CHANSEY, SUBSTITUTE, maxhp=200, hp=200, **FAST), "m0", "m0",
                                   Battle_Random_at_BattleEffect_MultiHit=3),
                            lambda s: s["1.rt.hp"] < 150, {"strikes_go_on": True, "move_ends": False}),
    "explosion.on_miss": (Battle([mon(SNORLAX, 153), idle], mon(CATERPIE, SUBSTITUTE, level=50, **FAST), "m0", "m0"),
                          lambda s: s["0.rt.hp"] > 0, {"survives_breaking_substitute": True, "always_faints": False}),
    # one Double Team leaves a sure move 191 of 255, or 168
    "stat.stage_table_accuracy": (Battle(mon(MEWTWO, SLASH), evasive, "m0", "m0", Battle_RandomAccuracy=180),
                                  b_hurt, {"general_table": False, "accuracy_table": True}),
    "acc.swift_always_hits/accuracy": (Battle(mon(MEWTWO, 129), evasive, "m0", "m0", Battle_RandomAccuracy=200),
                                       b_hurt, {"normal_roll": False, "ignores_stages": True}),
    "sub.blocks_status/sleep": (Battle(mon(MEWTWO, SPORE), behind_doll, "m0", "m0"),
                                lambda s: s["1.rt.status"] != 0, {"works": True, "fails": False}),
    "sub.blocks_status/paralysis": (Battle(mon(MEWTWO, 86), behind_doll, "m0", "m0"),
                                    lambda s: s["1.rt.status"] != 0, {"works": True, "fails": False}),
    "sub.blocks_leech_seed": (Battle(mon(MEWTWO, 73), behind_doll, "m0", "m0"),
                              flag(b("unk_4D"), 0x80), {"works": True, "fails": False}),
    "sm.disable_blocked_by_sub": (Battle(mon(MEWTWO, 50), behind_doll, "m0", "m0"),
                                  lambda s: s["1.rt.unk_52"] != 0, {"works": True, "fails": False}),
    "type.typeless_damage/struggle": (Battle(mon(MEWTWO, 165), mon(GENGAR, SPLASH), "m0", "m0"),
                                      b_hurt, {"normal": False, "typeless": True}),
    # base Speed 130: 65 of 256, or 51
    "crit.rate_formula": (Battle(mon(MEWTWO, 33, atk=300), mon(CHANSEY, SPLASH, maxhp=600, hp=600, **{"def": 100}), "m0", "m0",
                                 Battle_Random_at_Battle_CheckCriticalHit=60),
                          lambda s: s["1.rt.hp"] < 470, {"half_speed": True, "speed_plus_76": False}),
    "crit.focus_energy": (Battle(mon(MEWTWO, 116, 33, atk=300), mon(CHANSEY, SPLASH, maxhp=600, hp=600, **{"def": 100}),
                                 "m0 m1", "m0 m0", turns=2, Battle_Random_at_Battle_CheckCriticalHit=30),
                          lambda s: s["1.rt.hp"] < 470, {"quarters": False, "raises": True}),
    "dmg.last_damage_cleared_by_status_moves": (Battle(mon(SNORLAX, 116), mon(MEWTWO, SLASH, **FAST), "m0", "m0"),
                                                lambda s: s["dmg"] > 0, {"few_moves": True, "often": False}),
    # two turns of storing, and the target is in the air when Bide lets go
    "bide.vs_fly_dig_sub": (Battle(mon(SNORLAX, 117), mon(CHANSEY, 33, 19, **FAST), "m0 m0 m0", "m0 m0 m1", turns=3,
                                   Battle_Random_at_BattleEffect_Bide=0),
                            b_hurt, {"hits": True, "fails": False}),
    # 191 of 255 on the first turn, 143 on the second
    "rampage.accuracy/thrash": (Battle(mon(SNORLAX, 37, atk=100), mon(CHANSEY, DOUBLE_TEAM, 156, **FAST), "m0 m0", "m0 m1",
                                       turns=2, Battle_RandomAccuracy=150),
                                b_hurt, {"compounds": False, "fresh": True}),
    "rampage.accuracy/rage": (Battle(mon(SNORLAX, 99, atk=100), mon(CHANSEY, DOUBLE_TEAM, 156, **FAST), "m0 m0", "m0 m1",
                                     turns=2, Battle_RandomAccuracy=150),
                              b_hurt, {"compounds": False, "fresh": True}),
    "slp.clause": (Battle(mon(MEWTWO, SPORE), [idle, mon(SNORLAX, SPLASH)], "m0 m0", "m0 s1", turns=2),
                   lambda s: s["1.rt.species"] == SNORLAX and s["1.rt.status"] != 0, {"off": True, "on": False}),
    # Chansey sleeps on the bench, Snorlax has just used Hyper Beam
    "slp.recharge_cleared_by_sleep": (Battle(mon(MEWTWO, SPORE, SPLASH, hp=700, maxhp=700),
                                             [idle, mon(SNORLAX, HYPER_BEAM, atk=50, **FAST)], "m0 m1 m0", "m0 s1 m0", turns=2),
                                      b_owes_recharge, {"always_cancelled": False, "kept_if_clause_blocks": True}),
    "slp.duration": (Battle(mon(SNORLAX, SPORE), mon(CHANSEY, SPLASH, **FAST), "m0", "m0", Battle_Random_at_BattleEffect_Sleep=7),
                     b("status"), {"one_to_seven": 7, "one_to_three": 3}),
    "sec.blizzard": (Battle(mon(MEWTWO, 59, spc=100), idle, "m0", "m0", Battle_Random_at_BattleEffect_SecondaryStatusChance=50),
                     lambda s: s["1.rt.status"] != 0, {"chance_30_percent": True, "chance_10_percent": False}),
    # a paralysis roll of 63 (25% is 64 of 256), then Flamethrower's burn on 25 (10% is 25.6)
    "rng.chances": (Battle(mon(MEWTWO, 53, spc=100, status=64), idle, "m0", "m0", Battle_Random_at_Battle_CheckMonCanAct=63,
                           Battle_Random_at_BattleEffect_SecondaryStatusChance=25),
                    lambda s: (b_hurt(s), s["1.rt.status"] != 0),
                    {"x_of_256": (True, True), "one_less": (True, False), "exact": (False, False)}),
    "rng.chances_confusion": (Battle(mon(MEWTWO, 60, spc=100), idle, "m0", "m0", Battle_Random_at_BattleEffect_ConfuseChance=25),
                              flag(b("unk_4C"), 0x80), {"yes": False, "no": True}),
    # Growl twice
    "acc.one_in_256_miss": (Battle(mon(MEWTWO, 45), idle, "m0 m0", "m0 m0", turns=2, Battle_RandomAccuracy="255,255,0"),
                            b("stage_atk"), {"yes": 7, "almost_never": 6, "no": 5}),
    "stat.stage_recalc_reapplies_status/paralysis": (Battle(mon(MEWTWO, 14, status=64), idle, "m0", "m0"),
                                                     lambda s: s["0.rt.spd"] < s["0.rt.unk_3C"] // 5,
                                                     {"any_change_repeats": True, "one_cut": False}),
    "stat.stage_recalc_reapplies_status/burn": (Battle(mon(MEWTWO, 97, status=16), idle, "m0", "m0"),
                                                lambda s: s["0.rt.atk"] < s["0.rt.unk_38"] // 3,
                                                {"any_change_repeats": True, "one_cut": False}),
    "stat.accuracy_drop_recuts_status": (Battle(mon(MEWTWO, DOUBLE_TEAM, status=64), idle, "m0", "m0"),
                                         lambda s: s["0.rt.spd"] < s["0.rt.unk_3C"] // 5,
                                         {"changed_pokemon": True, "no": False}),
    # Stomp without a flinch, right after the target's Hyper Beam
    "fln.clears_recharge": (Battle(mon(SNORLAX, 23), mon(CHANSEY, HYPER_BEAM, atk=20, **FAST), "m0", "m0",
                                   Battle_Random_at_BattleEffect_Flinch=255),
                            b_owes_recharge, {"every_hit": False, "never": True}),
    # Gengar would be at +2 evasion, but cannot move
    "type.immunity_applies_to_trapping": (Battle(mon(MEWTWO, 35), mon(GENGAR, DOUBLE_TEAM), "m0 m0", "m0 m0", turns=2),
                                          b("stage_eva"), {"held": 7, "not_held": 9}),
    "sm.haze_cures_user": (Battle(mon(MEWTWO, 114, status=8), idle, "m0", "m0"),
                           lambda s: s["0.rt.status"] == 0, {"no": False, "yes": True}),
    "psn.toxic_rest": (Battle(mon(SNORLAX, SPLASH, 156), mon(CHANSEY, 92, SPLASH, **FAST), "m0 m1", "m0 m1", turns=2),
                       flag(a("unk_4E"), TOXIC), {"counter_survives": True, "counter_ends": False}),
    "heal.rest_no_stat_fix": (Battle(mon(SNORLAX, 156, status=16, hp=50), idle, "m0", "m0"),
                              lambda s: s["0.rt.atk"] == s["0.rt.unk_38"], {"cut_stays": False, "cut_undone": True}),
    "sm.transform_ditto_block": (Battle(mon(DITTO, 144, **FAST), mon(DITTO, 144, SPLASH), "m0", "m1"),
                                 flag(a("unk_4E"), TRANSFORMED), {"allowed": True, "blocked": False}),
}


def play(out, binary, battle, rules):
    out.mkdir(parents=True, exist_ok=True)
    case = out / "script.txt"  # (battle_boot copies it to case.txt)
    case.write_text("\n".join(battle.lines) + "\n")
    command = [sys.executable, str(ROOT / "tools/battle_boot.py"), "--bin", binary, "--out", str(out), "--case", str(case), "--trace"]
    if sys.platform.startswith("linux") and "DISPLAY" not in os.environ and shutil.which("xvfb-run"):
        command = ["xvfb-run", "-a", "-s", "-screen 0 640x480x24"] + command
    env = dict(os.environ, PORT_RULES=rules, PORT_RENDER_EVERY="0", PORT_LOG_FILE=str(out / "port.log"))
    with open(out / "boot.log", "w") as log:
        subprocess.run(command, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=120)
    events = [r for r in bx.parse_trace(str(out / "trace.txt")) if r["t"] == "E" and r["name"] == "resolved"]
    return bx.decode_event(events[-1], "<")


def main():
    args = sys.argv[1:]
    option = lambda name, default: args[args.index(name) + 1] if name in args else default  # noqa: E731
    binary = os.path.abspath(option("--bin", str(ROOT / "build/stadion")))
    out = pathlib.Path(option("--out", None) or tempfile.mkdtemp(prefix="rule_battles_")).absolute()
    values = {option(n, None) for n in ("--bin", "--out", "--jobs")}
    wanted = [x for x in args if not x.startswith("--") and x not in values]

    failed, jobs = 0, []
    for rule in json.loads((ROOT / "src/port/rules/rules.json").read_text(encoding="utf-8"))["rules"]:
        keys = [o["id"] for o in rule["options"] if o.get("works")]
        if wanted and rule["id"] not in wanted:
            continue
        expected = BATTLES[rule["id"]][2] if rule["id"] in BATTLES else {}
        if set(expected) != set(keys):
            print(f"FAIL {rule['id']}: no battle for {sorted(set(keys) - set(expected))}")
            failed += 1
        jobs += [(rule["id"], key) for key in expected]

    def run(job):
        rule, key = job
        battle, look, expected = BATTLES[rule]
        try:
            got = look(play(out / rule.replace("/", "_") / key, binary, battle, f"stadium1 {rule}={key}"))
        except Exception as e:  # the game did not get that far
            got = f"{type(e).__name__}: {e}"
        return rule, key, got, expected[key]

    with concurrent.futures.ThreadPoolExecutor(int(option("--jobs", 4))) as pool:
        for rule, key, got, want in pool.map(run, jobs):
            failed += got != want
            print(f"{'ok  ' if got == want else 'FAIL'} {rule}={key}" + ("" if got == want else f": {got}, expected {want}"))
    print(f"{len(jobs)} battles, {failed} failed ({out})")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

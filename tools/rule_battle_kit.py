"""What a scripted battle for a battle rule is made of (tools/rule_battles.py)."""
import os, pathlib, shutil, subprocess, sys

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
    otherwise (a random function, "@" its caller, and the values it gives, over and over). acts_b None: the computer
    plays b. rules: other rules' answers that the rule under test needs."""

    def __init__(self, a, b, acts_a, acts_b, turns=1, rules="", **rolls):
        self.rules = rules
        self.lines = [f"seed 1\nintro 0\nthink 1\nnomusic\nstop {turns}"]
        for side, (mons, acts) in enumerate(((a, acts_a), (b, acts_b))):
            for slot, text in enumerate(mons if isinstance(mons, list) else [mons]):
                self.lines.append(f"mon {side} {slot} {text}")
            if acts is not None:
                self.lines.append(f"act {side} {acts}")
        forced = {"Battle_RandomAccuracy": 0, "Battle_Random@Battle_CheckCriticalHit": 255,
                  "Battle_Random@Battle_CheckMonCanAct": 255}
        forced.update({k.replace("_at_", "@"): v for k, v in rolls.items()})
        self.lines += [f"rule {name} {value}" for name, value in forced.items()]
        self.extra = []

    def also(self, *battles):
        """more battles for the same option; their states are in ["also"]"""
        self.extra = list(battles)
        return self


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

# The texts of an action: message queue n of its state (Battle_QueueMessage: byte 0 is the id, the string follows)
def text(state, n):
    queue = bytes.fromhex(state["mq.q%02X" % (0x48 + 0x40 * n)])[1:]
    return queue.split(b"\0")[0].decode("latin-1").replace("\n", " ").lower()


def texts(state):
    return [text(state, n) for n in range(16) if text(state, n)]


def action(s, words):
    """the first action with a text that has these words in it"""
    return next(e for e in s["all"] if any(words in t for t in texts(e)))


def play(out, binary, battle, rule):
    """the state after the last action, after every action as ["all"], and at the battle's end as ["over"]"""
    out.mkdir(parents=True, exist_ok=True)
    case = out / "script.txt"  # (battle_boot copies it to case.txt)
    case.write_text("\n".join(battle.lines) + "\n")
    command = [sys.executable, str(ROOT / "tools/battle_boot.py"), "--bin", binary, "--out", str(out), "--case", str(case), "--trace"]
    if sys.platform.startswith("linux") and "DISPLAY" not in os.environ and shutil.which("xvfb-run"):
        command = ["xvfb-run", "-a", "-s", "-screen 0 640x480x24"] + command
    env = dict(os.environ, PORT_RULES=f"stadium1 {battle.rules} {rule}", PORT_RENDER_EVERY="0", PORT_LOG_FILE=str(out / "port.log"),
               PORT_XCHECK_OVER="1")
    with open(out / "boot.log", "w") as log:
        subprocess.run(command, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=120)
    events = [bx.decode_event(r, "<") for r in bx.parse_trace(str(out / "trace.txt")) if r["t"] == "E"]
    states = [e for e in events if e["event"] in ("resolved", "turnend")]  # turnend: the damage at a turn's end
    over = [e for e in events if e["event"] == "over"]  # only of a battle that has ended
    also = [play(out / f"also{n}", binary, other, rule) for n, other in enumerate(battle.extra)]
    # turns: the state as each turn begins, the only one that has all of the turn before
    return dict(states[-1], all=states, turns=[e for e in events if e["event"] == "turn"], also=also,
                over=over[-1] if over else None, log=(out / "port.log").read_text(errors="replace"))

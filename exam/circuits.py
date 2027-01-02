"""The cases for circuits: netlists with a known answer, mistakes that have to be named, and circuits that a formula knows. And the faults that they have to notice.

  CASES   name: how to judge it, given the program: (right, error, limit, ms, remark)
  MODEL_CASES  the same, for the makers' own models, whose files have to be downloaded
  FAULTS  (name, what to change in src/, which cases have to notice)
"""
import hashlib, io, json, math, pathlib, re, shutil, tempfile, time, zipfile

HERE = pathlib.Path(__file__).resolve().parent
FILES = HERE / "circuits"
BUILD = HERE.parent / "build"  # where tools/box lets a program write, on a Mac too
KNOWN = {}
for line in (FILES / "known.tsv").read_text().splitlines()[2:]:
    file, name, value, unsure, limit, _ = line.split("\t")
    KNOWN.setdefault(file, {})[name] = float(value), float(unsure), float(limit)
KNOWN_YIELD = KNOWN.pop("20_montecarlo")  # of a thousand variants
MISTAKES = [line.split("\t") for line in (FILES / "mistakes.tsv").read_text().splitlines()[1:]]
NAMES = {  # of the netlists, in plain words
    "01_divider": "a divider", "02_filters": "two filters", "03_supply4c": "a supply rail with four capacitors", "04_bridge": "a bridge rectifier", "05a_buck_ideal": "a step-down converter with switches",
    "05b_buck_mos": "a step-down converter with MOSFETs", "06_boost": "a step-up converter", "07_ldo": "a regulator of transistors", "08_opamp": "an op-amp as amplifier and filter", "09_mosfet_sw": "a MOSFET that switches",
    "10_halfbridge": "a half bridge", "11_mirror_diff": "a mirror and a differential pair", "12_crystal": "a crystal that starts", "13_tvs": "a surge and its diode", "14_revpol_inrush": "a battery the wrong way round",
    "15_relay": "a relay and its diode", "16_i2c": "a slow bus", "17_tline": "a line that reflects", "18_comparator": "a comparator with hysteresis", "19_flyback": "a flyback converter"}
MODELS = {line.split("\t")[0]: line.split("\t")[1:] for line in (FILES / "models.tsv").read_text().splitlines() if not line.startswith(("#", "bench\t"))}
MODELS_KNOWN = {}  # what ngspice says with fine steps, and by how much that itself can be off
for line in (FILES / "models-known.tsv").read_text().splitlines():
    if line.startswith("#") or line.startswith("bench\t"): continue
    bench, name, value, unsure = line.split("\t")
    MODELS_KNOWN.setdefault(bench, {})[name] = float(value), float(unsure)
run = download = STORE = None  # the exam's own, given by exam/run


def solve(program, netlist, question="", *options, ok=(0,)):
    """The facts that it answers with: {(fact, of): {...}}, all of them, what it printed, what it ended with, and the time"""
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        folder = pathlib.Path(folder)
        net = netlist if isinstance(netlist, pathlib.Path) else folder / "net.cir"
        if net.parent == folder: net.write_text("* made by the exam\n" + netlist)
        ask = []
        if question: (folder / "question.txt").write_text(question); ask = [folder / "question.txt"]
        began = time.perf_counter()
        p = run(program, net, *ask, "--answer", folder / "a.json", *options, ok=None)
        ms = 1e3 * (time.perf_counter() - began)
        facts = json.loads((folder / "a.json").read_text())["facts"] if (folder / "a.json").exists() else []
    if ok and p.returncode not in ok:
        lacks = "; ".join(line for line in p.stdout.splitlines() if line.startswith("missing"))
        raise RuntimeError(f"stopped with {p.returncode}: {(lacks or p.stderr or p.stdout).strip()[-300:]}")
    return {(f["fact"], f.get("of", f.get("from", ""))): f for f in facts}, facts, p.stdout + p.stderr, p.returncode, ms


def verdict(pairs, ms=0, remark=""):
    """pairs: (name, value, what it says it can be off, known, unsure of that, limit as a part). Right when each is within its limit, and no further off than it says"""
    worst, limit, wrong = 0, 0, []
    for name, value, off, known, unsure, most in pairs:
        if value is None or not math.isfinite(value): wrong.append(f"{name} has no value"); continue
        size = abs(known) or 1
        error = abs(value - known) / size
        if error / most >= (worst / limit if limit else -1): worst, limit = error, most
        if error > most: wrong.append(f"{name} {value:g} for {known:g}")
        if off is None or not abs(value - known) <= off * (1 + 1e-9) + unsure + 1e-9 * size: wrong.append(f"{name} {value:.7g} for {known:.7g}: off by {abs(value - known):.2g}, and it says at most {off}")
    return not wrong, worst, limit, ms, "; ".join(wrong[:3]) or remark or f"{len(pairs)} values"


def netlist_of_known(file):
    def judge(program):
        facts, _, _, _, ms = solve(program, FILES / f"{file}.cir")
        pairs = []
        for name, (value, unsure, limit) in KNOWN[file].items():
            if ("meas", name) not in facts: continue
            f = facts["meas", name]
            pairs.append((name, f["is"], f["off"], value, unsure, limit))
        return verdict(pairs, ms) if pairs else (False, None, None, ms, "it says none of the values")
    return judge


def mistakes(program):
    """Each has to be named by its word: as a reason not to answer, or as "Odd" in the first lines. The one that only other programs fall for has to be answered right"""
    missed = []
    for file, wrong, word in MISTAKES:
        _, facts, said, code, _ = solve(program, FILES / "mistakes" / file, ok=None)
        names = re.sub(r" \(.*", "", word)
        if word.startswith(".tran"):
            good = code == 0 and abs(next((f["is"] for f in facts if f.get("of") == "vavg"), 0) / 4.937 - 1) < 1e-3
        else:
            told = [f["odd"] for f in facts if "odd" in f] if code == 0 else [said]
            good = any(names.lower() in t.lower() for t in told) or (file == "m03.cir" and any("diode the wrong way round" in t for t in told))
        if file in ("m04.cir", "m09.cir"): good &= "no steady current can leave" in said  # and why
        if not good: missed.append(f"{file}: {wrong}")
    return not missed, None, None, 0, "; ".join(missed) or f"{len(MISTAKES)} mistakes, each named"


REFUSED = {  # a line that can't be right: what has to be in the reason
    "R1 a 0 1k oops=3": "oops", "C1 a 0 1u ix=3": "ic", "Q1 a b 0 nosuch": "nosuch", "D1 a 0 dd\n.model dd D(IS=1n BX=5)": "bx", "M1 a b 0 0 mm L=1u WW=2u\n.model mm NMOS(VTO=1)": "ww",
    "M1 a b 0 0 mm\n.model mm NMOS(LEVEL=14)": "level 14", "X1 a 0 thing": "thing", "X1 a 0 one P=3\n.subckt one x y Q=2\nR1 x y {Q}\n.ends": "q", "X1 a one\n.subckt one x y\nR1 x y 1\n.ends": "pins", "B1 a 0 V=V(b)*nosuch": "nosuch", "B1 a 0 V=sinn(3)": "sinn",
    "K1 L1 L2 0.9\nL1 a 0 1u": "l2", "K1 L1 L2 1.2\nL1 a 0 1u\nL2 a b 1u": "1.2", "V9 a 0 PULSE(0 5 0 1n 1n 1u 2u": None, "V9 a 0 PWL(0 0 1u 5 1u 0)": "rise time", "V9 b 0 PWL(1u 5 0 0)": "back in time", ".include nosuch.lib": "nosuch.lib", ".trann 1u 1m": ".trann",
    "E1 b 0 LAPLACE {V(a)} {1/(1+s)}": "laplace", "Z1 a 0 1": "z1", ".meas tran x avg V(nosuch)": "nosuch", ".meas tran x average V(a)": "average", "R1 a 0 1k\nR1 a 0 2k": "twice", "R1 a 0 1,000": "comma", "C1 a 0 1u 5": "what 5 does", "R1 a 0 1k 3k": "3k", ".meas op x param='V(b)'\n.meas op x param='V(a)'": "name of its own", "B1 a2 0 V=V(tpyo)\nR1 a2 0 1": "nothing is joined", ".subckt open x y\nR1 x y 1": ".ends", ".param a={b}\n.param b={a}\nR1 x 0 {a}": "itself",
    "V9 a 0 7": "ring", "L1 a 0 1u": "ring", "C1 a zz 1n\nC2 zz 0 1n": "zz", ".options nosuch=3": "nosuch", "R1 a 0 {V(a)>1 ? 1k : }": None, "J1 a b 0 dd\n.model dd D": "j1", "S1 a 0 b 0 sw\n.model sw SW(RON=1 VTT=3)": "vt"}


def refused(program):
    wrong = []
    for line, word in REFUSED.items():
        _, _, said, code, _ = solve(program, f"Vin a 0 5\nRb a b 1k\nRg b2 0 1\nRh b2 a 1\n{line}\n.op\n.end\n", ok=None)
        if code not in (1,) or "can't" not in said or (word and word not in said.lower()): wrong.append(f"{line!r}: {said.strip().splitlines()[-1] if said.strip() else code}"[:160])
    return not wrong, None, None, 0, "; ".join(wrong[:4]) or f"{len(REFUSED)} lines, each refused by name"


# ---- by formula
K, Q0 = 1.380649e-23, 1.602176634e-19


def root(f, low, high):
    for _ in range(200):
        mid = (low + high) / 2
        low, high = (mid, high) if (f(mid) > 0) == (f(low) > 0) else (low, mid)
    return (low + high) / 2


def ringing(program):
    """A coil and a capacitor with a little resistance, after a hundred swings: how high it still is, and when. And with how many steps: the points within a step
    are worth as much as its ends, and without what makes them so it takes three times as many"""
    L, C, R = 1e-6, 1e-9, 0.05
    w0, a = 1 / math.sqrt(L * C), R / (2 * L)
    w = math.sqrt(w0 * w0 - a * a)
    v = lambda t: 5 * (1 - math.exp(-a * t) * (math.cos(w * t) + a / w * math.sin(w * t)))
    late = 100 * 2 * math.pi / w
    facts, _, said, _, ms = solve(program, f"V1 a 0 PULSE(0 5 0 1f 1f 1 2)\nR1 a b {R}\nL1 b c 1u\nC1 c 0 1n\n.tran 1n {late + 2e-7} uic\n"
                               f".meas tran top max V(c) from={late + 0.25 * 2e-7} to={late + 0.75 * 2e-7}\n.meas tran moment when V(c)=5 rise=101\n.meas tran early find V(c) at=33n\n.end\n", "", "--certain", "0.1")
    peak = math.pi * 201 / w
    # V(c) is 5 where cos + a/w sin is 0: w t = atan(-w/a) + n pi. It rises there for the 101st time at n = 201 from the first falling one
    zeros = [(math.atan2(-w, a) + n * math.pi) / w for n in range(0, 400)]
    rising = [z for z in zeros if z > 0 and v(z + 1e-10) > v(z - 1e-10)]
    f = {n: facts["meas", n] for n in ("top", "moment", "early")}
    steps = int(re.search(r"\| (\d+) steps", said)[1])
    if steps > 4000: return False, None, None, ms, f"{steps} steps, where 2,700 are enough"
    return verdict([("top", f["top"]["is"], f["top"]["off"], v(peak), 0, 1e-3), ("moment", f["moment"]["is"], f["moment"]["off"], rising[100], 1e-14, 2e-5), ("early", f["early"]["is"], f["early"]["off"], v(33e-9), 5e-5, 1e-3)], ms)


def junctions(program):
    """A diode, a bipolar transistor and a MOSFET at two temperatures, each against its equation solved here"""
    pairs, ms = [], 0
    for celsius in (27, 85):
        vt, T, T0 = K * (celsius + 273.15) / Q0, celsius + 273.15, 300.15
        r = T / T0
        up = lambda eg, xti: math.exp((r - 1) * eg / vt) * r ** xti
        i_s = 1e-14 * up(1.11, 3)
        vd = root(lambda v: (5 - v) / 1e3 - i_s * math.expm1(v / vt) - 1e-12 * v, 0, 1)
        qis = 1e-15 * up(1.11, 3)
        def q(vbe):  # the collector at 5 V, without resistors: base and collector amps
            bc = vbe - 5
            f, b = qis * math.expm1(vbe / vt), qis * math.expm1(bc / vt)
            qb = 1 / (1 - bc / 50)
            return f / 100 + 1e-12 * vbe + b + 1e-12 * bc, (f - b) / qb - b - 1e-12 * bc
        vbe = root(lambda v: (2 - v) / 1e5 - q(v)[0], 0, 1)
        kp = 1e-4 / r ** 1.5
        gap = lambda t: 1.16 - 7.02e-4 * t * t / (t + 1108)
        vto = 1.0  # without a bulk effect its shift is the gap's: half of its change, and half of that of phi
        if celsius != 27:
            phi = r * 0.6 - 3 * vt * math.log(r) - gap(T0) * r + gap(T)
            vto = 1.0 + 0.5 * (gap(T0) - gap(T)) + 0.5 * (phi - 0.6)
        im = root(lambda i: i - kp * 10 / 2 * max(3 - 100 * i - vto, 0) ** 2 * (1 + 0.02 * (5 - 100 * i)), 0, 0.02)
        facts, _, _, _, t = solve(program, f"""V1 a 0 5
R1 a d 1k
D1 d 0 dd
V2 c 0 5
V3 b1 0 2
Rb b1 b 100k
Q1 c b 0 qq
V4 m 0 5
V5 g 0 3
M1 m g s 0 mm W=10u L=1u
Rs s 0 100
.model dd D(IS=1e-14)
.model qq NPN(IS=1e-15 BF=100 BR=1 VAF=50)
.model mm NMOS(VTO=1 KP=1e-4 LAMBDA=0.02 IS=1e-30)
.temp {celsius}
.meas op vd param='v(d)'
.meas op ic param='-i(v2)'
.meas op vbe param='v(b)'
.meas op id param='v(s)/100'
.op
.end
""")
        ms += t
        for name, known in (("vd", vd), ("ic", q(vbe)[1]), ("vbe", vbe), ("id", im)):
            f = facts["meas", name]
            pairs.append((f"{name} at {celsius}", f["is"], f["off"], known, 1e-7 * abs(known), 1e-4))
    return verdict(pairs, ms)


def stored(program):
    """What a junction holds: the charge that it takes as its volts rise, its capacitance under volts, and how long it goes on conducting backwards: tt ln(1 + forward / backward)"""
    q = lambda v: 1e-9 * 0.8 / (1 - 0.45) * (1 - (1 - v / 0.8) ** (1 - 0.45))
    c = lambda v: 1e-9 / (1 - v / 0.8) ** 0.45
    i_f, i_r, tt = (10 - 0.0) / 1e3, 10 / 1e3, 1e-6
    facts, _, _, _, ms = solve(program, """V1 a 0 PULSE(0 -10 1u 1n 1n 1 2)
R1 a b 100
D1 b 0 dj
V2 c 0 DC -6 AC 1
R2 c d 1k
D2 d 0 dj
Ij 0 e PULSE(10m -10m 20u 1p 1p 1 2)
D3 e 0 dt
.model dj D(IS=1e-15 CJO=1n VJ=0.8 M=0.45)
.model dt D(IS=1e-14 TT=1u)
.tran 1u 40u
.ac dec 20 1k 1meg
.meas tran took integ I(V1) from=0.9u to=20u
.meas ac down find vm(d) at=300k
.meas tran lets trig V(e) val=-0.5 fall=1 targ V(e) val=-0.5 fall=1
.meas tran stops when V(e)=0 fall=1
.end
""")
    w = 2 * math.pi * 3e5 * 1e3 * c(-6)
    # It has let go when its charge is gone: the charge runs to -tt i_r with the time constant tt, from tt i_f, and is 0 after tt ln 2. At 0 V it holds next to nothing
    m = lambda n: facts["meas", n]
    return verdict([("charge", m("took")["is"], m("took")["off"], -q(-10), 2e-13, 1e-3), ("farads", m("down")["is"], m("down")["off"], 1 / math.hypot(1, w), 1e-6, 1e-4), ("lets go after", m("stops")["is"] - 20e-6, m("stops")["off"], tt * math.log(1 + i_f / i_r), 1e-12, 1e-3)], ms)


def swings_itself(program):
    """A capacitor that a resistor fills and a switch with hysteresis empties: its period by formula, and no source has an edge there"""
    top, bottom = 3.5, 1.5
    part = lambda r, to, a, b: r * 1e-8 * math.log((a - to) / (b - to))
    r2 = 1e4 * 100 / (1e4 + 100); v2 = 5 * 100 / (1e4 + 100)
    period = part(1e4, 5, bottom, top) + part(r2, v2, top, bottom)
    facts, _, _, _, ms = solve(program, """V1 a 0 5
R1 a b 10k
C1 b 0 10n IC=0
S1 b 0 b 0 sw
.model sw SW(RON=100 ROFF=1g VT=2.5 VH=1)
.tran 1u 5m uic
.meas tran t when V(b)=3 rise=2
.meas tran u when V(b)=3 rise=42
.meas tran top max V(b)
.end
""")
    m = lambda n: facts["meas", n]
    return verdict([("period", (m("u")["is"] - m("t")["is"]) / 40, (m("u")["off"] + m("t")["off"]) / 40, period, 1e-6 * period, 1e-4), ("top", m("top")["is"], m("top")["off"], top, 1e-6, 1e-4)], ms)


def more_certain(program):
    """A resistor and a capacitor behind a sine, at twenty moments, by formula: with --certain 0.01 as exactly as that"""
    w, tau = 2 * math.pi * 1e4, 1e-5
    k = 1 / math.hypot(1, w * tau); turn = math.atan(w * tau)
    v = lambda t: 2 * k * (math.sin(w * t - turn) + math.sin(turn) * math.exp(-t / tau))
    moments = [13.7e-6 * (i + 1) for i in range(20)]
    net = "V1 a 0 SIN(0 2 10k)\nR1 a b 1k\nC1 b 0 10n\n.tran 1u 300u\n" + "".join(f".meas tran m{i} find V(b) at={t}\n" for i, t in enumerate(moments)) + ".end\n"
    pairs = []
    for certain, limit in (("0.5", 1e-4), ("0.01", 1e-5)):
        facts, _, _, _, ms = solve(program, net, "", "--certain", certain)
        for i, t in enumerate(moments):
            f = facts["meas", f"m{i}"]
            pairs.append((f"at {t:g} s, --certain {certain}", v(t) + (f["is"] - v(t)), f["off"], v(t), 5e-6, limit * 2 * k / abs(v(t))))
    return verdict(pairs, ms)


def heat(program):
    """A capacitor charged through a resistor: half of what comes in turns into heat, whatever the resistor. And what parts say of their watts is what the supply gives"""
    facts, _, _, code, ms = solve(program, """V1 a 0 PULSE(0 10 1u 1n 1n 1 2)
R1 a b 100
C1 b 0 1u
V2 c 0 12
R2 c d 1k
D1 d e dd
Q1 e f 0 qq
Rf d f 47k
.model dd D(IS=1e-12 RS=2)
.model qq NPN(BF=120 RC=3 RB=20)
.tran 1u 2m
.meas tran joules integ W(R1)
.meas tran supply integ par('-V(a)*I(V1)')
.meas op gives param='-V(c)*I(V2)'
.meas op parts param='W(R2)+W(D1)+W(Q1)+W(Rf)'
.end
""", "limit W(R1) below 0.45 for 100u\nlimit I(R1) below 50m\n", ok=(3,))
    m = lambda n: facts["meas", n]
    # the average over 100 us is largest from the edge on: 1 W over 50 us of time constant in the square
    most = 0.5 * (1 - math.exp(-2)) * 1.0
    limit = {(f["of"] if "of" in f else f["from"]): f for f in facts.values() if f["fact"] == "limit"}
    w, i = limit["W(R1)"], limit["I(R1)"]
    right = verdict([("joules", m("joules")["is"], m("joules")["off"], 50e-6, 5e-9, 1e-3), ("supply", m("supply")["is"], m("supply")["off"], 100e-6, 5e-9, 1e-3), ("parts", m("parts")["is"], m("parts")["off"], m("gives")["is"], m("gives")["off"], 1e-6),
                     ("watts for 100 us", w["highest"], w["off"], most, 2e-5, 1e-3), ("amps", i["highest"], i["off"], 0.1, 2e-6, 1e-3)], ms)
    if (w["verdict"], i["verdict"], code) != ("kept", "broken", 3): return False, None, None, ms, f"{w['verdict']} and {i['verdict']}, and it ends with {code}"
    return right


def over_hertz(program):
    """What it says over frequency: a ringing filter by formula, and where it is 3 db down"""
    L, C, R = 1e-4, 1e-7, 5
    w0, q = 1 / math.sqrt(L * C), math.sqrt(L / C) / R
    size = lambda f: 1 / abs(complex(1 - (2 * math.pi * f / w0) ** 2, 2 * math.pi * f / w0 / q))
    top = w0 * math.sqrt(1 - 1 / (2 * q * q)) / 2 / math.pi
    low = size(10)
    facts, _, _, _, ms = solve(program, "V1 a 0 AC 1\nR1 a b 5\nL1 b c 100u\nC1 c 0 100n\n.end\n", "hertz 10 to 1meg\nwatch V(c)\n")
    peak, drops = facts["peak", "V(c)"], facts["drops", "V(c)"]
    at = root(lambda f: size(f) - low / 10 ** 0.15, top, 1e6)
    return verdict([("peak", peak["size"], peak["off size"], size(top), 0, 1e-6), ("its hertz", peak["at"], top * 1e-4, top, 0, 1e-4), ("3 db", drops["at"], drops["off at"], at, 0, 1e-5)], ms)


def again_and_again(program):
    """What repeats: an average and a ripple by formula, when it has settled; and that it says so when the run was too short for them. And a step-down converter whose coil runs empty
    and rings until the next pulse: it ends up doing something else in every second period, so there is no average over one, and no limit is kept in a state that it leaves by itself"""
    net = "V1 a 0 PULSE(0 10 0 1p 1p 4.999999u 10u)\nR1 a b 1k\nC1 b 0 100n\n.end\n"
    e = math.exp(-5e-6 / 1e-4)
    ripple, average = 10 * (1 - e) / (1 + e), 5.0
    done, _, _, _, ms = solve(program, net, "time 1.5m\nwatch V(b)\n")
    short, _, _, _, _ = solve(program, net, "time 0.15m\nwatch V(b)\n")
    if ("again", "V(b)") in short or ("moves", "V(b)") not in short or ("settled", "V(b)") in short: return False, None, None, ms, "after 1.5 time constants it still calls that settled"
    half = "VIN in 0 48\nS1 in sw g 0 sw\nVG g 0 PULSE(0 5 0 5n 5n 245n 500n)\nD1 0 sw dd\nL1 sw out 4.74u\nC1 out e 377n\nRESR e 0 22.5m\nRL out 0 62\n.model sw SW(RON=6.07m ROFF=1meg VT=2.5 VH=0)\n.model dd D(IS=416n N=1.124 RS=53.2m CJO=79.5p VJ=0.4 M=0.45)\n.end\n"
    seen, _, _, _, t = solve(program, half, "time 100u\nwatch I(L1)\n")
    _, every, said, code, more = solve(program, half, "repeats after 12.5u\nwatch V(out)\nlimit V(out) below 40\n", ok=None)
    ms += t + more
    if ("again", "I(L1)") in seen or ("moves", "I(L1)") not in seen: return False, None, None, ms, "it calls that the same again what alternates from period to period"
    if code != 1 or not any(f["fact"] == "grows" and -1.1 < f["times"] < -1 for f in every) or any(f["fact"] == "limit" for f in every): return False, None, None, ms, "a state that it leaves by itself counts as what it does"
    a, s = done["again", "V(b)"], done["settled", "V(b)"]
    # within 2% of 5 V: after ln(50) time constants, seen in whole periods
    after = 1e-4 * math.log(50)
    return verdict([("average", a["average"], a["off average"], average, 2e-6, 1e-3), ("ripple", a["ripple"], a["off ripple"], ripple, 1e-5, 1e-3), ("settled after", s["after"], 1e-5, after, 0, 0.03)], ms)


def hisses(program):
    """A resistor on a capacitor: kT over C, whatever the resistor. Two resistors share by their ohms. A diode: shot noise over its own resistance. An amplifier: ngspice 42 with the same models"""
    k, T = K, 300.15
    rms = lambda f: math.sqrt(2 * k * T / math.pi / 1e-9 * (math.atan(2 * math.pi * 1e4 * 1e-9 * f[1]) - math.atan(2 * math.pi * 1e4 * 1e-9 * f[0])))
    facts, every, _, _, ms = solve(program, """V1 a 0 DC 0 AC 1
R1 a b 10k
C1 b 0 1n
Vcc vcc 0 12
V2 in 0 DC 0 AC 1
Cin in q 10u
Rb1 vcc q 47k
Rb2 q 0 10k
Rc vcc c 4.7k
Q1 c q e qn
Re e 0 1k
Ce e 0 100u
M1 vcc q s 0 mm W=100u L=2u
Rs s 0 2k
I1 0 d 1m
D1 d 0 dd
Rp p 0 1k
Rq p 0 3k
Lr p2 0 1m
Cr p2 0 1n
Rr p2 0 100k
.model qn NPN(IS=1e-14 BF=200 VAF=80 RB=100 KF=1e-15 AF=1.1 CJE=10p CJC=3p TF=300p)
.model mm NMOS(VTO=0.7 KP=100u LAMBDA=0.02)
.model dd D(IS=1e-14)
.noise V(b) V1 dec 20 1 1g
.noise V(c) V2 dec 20 10 100k
.end
""", "noise V(s) 10 to 100k from V2\nnoise V(d) 1k to 2k\nnoise V(p) 1k to 2k\nnoise V(p2) 10 to 100meg\n")
    n = {f["of"]: f for f in every if f["fact"] == "noise"}
    vt = k * T / Q0
    diode = math.sqrt(2 * Q0 * 1e-3 * 1e3) * vt / 1e-3
    share = {p["part"]: p["share"] for p in n["V(p)"]["by"]}
    m = lambda o, known, unsure, limit: (o, n[o]["rms"], n[o]["off rms"], known, unsure * known, limit)
    right = verdict([m("V(b)", rms((1, 1e9)), 0, 1e-3), m("V(c)", 9.746248e-05, 1e-5, 1e-3), m("V(s)", 6.411081e-07, 1e-5, 1e-3), m("V(d)", diode, 3e-4, 1e-3), m("V(p)", math.sqrt(4 * k * T * 750 * 1e3), 0, 1e-3), m("V(p2)", math.sqrt(k * T / 1e-9), 1e-3, 2e-3),
                     ("the share of Rp", share["Rp"], 1e-3, 0.75, 0, 1e-3)], ms)
    if n["V(c)"]["by"][0]["part"] != "Q1": return False, None, None, ms, "it doesn't say that the transistor does most of it"
    return right


def holds_still(program):
    """Is it stable: an op-amp with a capacitor behind its output, by the roots of its equation and by its loop, seen at two places; a crystal by its amplifier's negative resistance; a latch that falls to one side"""
    c1, ro, c2 = 159.155e-12, 100, 10e-9
    a, b, c = c1 * ro * c2, c1 * (1 + ro / 1e4) + 1e-8 * ro * c2, 1e-8 * (1 + ro / 1e4) + 1e-3
    rate, swing = b / 2 / a, math.sqrt(c / a - (b / 2 / a) ** 2)
    def T(f): s = 2j * math.pi * f; z = 1 / (1e-4 + s * c2); return 1e-3 / (1e-8 + s * c1) * z / (z + ro)
    f1 = root(lambda f: abs(T(f)) - 1, 1e3, 1e8)
    left = 180 + math.degrees(math.atan2(T(f1).imag, T(f1).real))
    op = "V1 p 0 0\nG1 0 a p n 1m\nRa a 0 100meg\nCa a 0 159.155p\nE1 b 0 a 0 1\nRo b o 100\nVp o o2 0\nCL o2 0 10n\nRL o2 0 10k\nVq o2 n 0\n.end\n"
    facts, every, _, _, ms = solve(program, op, "stable\nloop Vp\nloop Vq 1 to 1e9\n")
    s = facts["stable", ""]
    loops = {f["of"]: f for f in every if f["fact"] == "loop" and "hertz" in f}
    pairs = [("swing", s["hertz"], 1e-5 * s["hertz"], swing / 2 / math.pi, 0, 1e-5), ("dies out", s["seconds"], 1e-3 * s["seconds"], 1 / rate, 0, 1e-3)]
    for o in ("Vp", "Vq"): pairs += [(f"gain 1 at, {o}", loops[o]["hertz"], 1, f1, 0, 1e-5), (f"degrees left, {o}", loops[o]["degrees left"], 0.01, left, 0, 1e-3), (f"gain at 1 Hz, {o}", loops[o]["low"], 1, abs(T(1)), 0, 1e-4)]
    # The crystal. What its amplifier gives back, from two nodes by hand
    C0, C1, C2, gm, Rf, Ro = 5e-12, 18e-12, 18e-12, 5e-3, 1e6, 2e3
    def gives(w):
        y = 1j * w * C0 + 1 / Rf
        p, q, r, t = 1j * w * C1 + y, -y, gm - y, 1j * w * C2 + 1 / Ro + y
        d = p * t - q * r
        return (t + q + r + p) / d  # 1 A into the one and out of the other
    L, Cm = 14e-3, 28.27e-15
    w0 = root(lambda w: (gives(w) + 1j * w * L + 1 / (1j * w * Cm)).imag, 2 * math.pi * 8.0e6, 2 * math.pi * 8.03e6)
    xtal = "Lm in a 14m\nCm a b 28.27f\nRm b out {}\nC0 in out 5p\nC1 in 0 18p\nC2 out 0 18p\nRf out in 1meg\nRo out 0 2k\nB1 out 0 I=1m*tanh(v(in)*5)\n.end\n"
    good, _, _, _, t1 = solve(program, xtal.format(40), "stable\nstarts Rm near 8meg\n")
    bad, _, _, _, t2 = solve(program, xtal.format(760), "stable\nstarts Rm near 8meg\n")
    if ("grows", "") not in good or good["starts", "Rm"]["verdict"] != "starts": return False, None, None, ms, "it says that a crystal with room to spare doesn't start"
    if ("grows", "") in bad or ("stable", "") not in bad or bad["starts", "Rm"]["verdict"] == "starts": return False, None, None, ms, "it says that a crystal that loses too much starts"
    pairs += [("the crystal gives", good["starts", "Rm"]["gives"], 1e-4 * 700, -gives(w0).real, 0, 1e-4), ("at", good["starts", "Rm"]["hertz"], 1, w0 / 2 / math.pi, 0, 1e-6)]
    # two amplifiers that hold each other, both in the middle: that falls over at (gain - 1) / RC
    latch, _, _, _, t3 = solve(program, "B1 a 0 I=2m*tanh(v(b))\nR1 a 0 1k\nC1 a 0 1n\nB2 b 0 I=2m*tanh(v(a))\nR2 b 0 1k\nC2 b 0 1n\n.end\n", "stable\n")
    if ("grows", "") not in latch or latch["grows", ""]["hertz"] != 0: return False, None, None, ms, "it doesn't see that a latch in the middle falls over"
    pairs.append(("the latch falls in", latch["grows", ""]["seconds"], 1e-9, 1e-6 / (2 - 1), 1e-9, 1e-3))
    # A step-down converter, as the average over its clock has it: the coil and the capacitor ring, and what is in their way ends it. To push what its parts can't do, such as amps against a diode, would say something else
    R, L, C, esr, on, off, duty = 20, 8.61e-6, 1.31e-6, 9.9e-3, 0.0972, 0.343 + 1.583 * 0.025865 / 1.53, 0.65
    facts, _, _, _, t = solve(program, f"VIN in 0 48\nS1 in sw g 0 sw\nVG g 0 PULSE(0 5 0 5n 5n 320n 500n)\nD1 0 sw dd\nL1 sw out {L}\nC1 out e {C}\nRESR e 0 {esr}\nRL out 0 {R}\n.model sw SW(RON={on} ROFF=1meg VT=2.5 VH=0)\n.model dd D(IS=381p N=1.583 RS=0.343 CJO=2.02p VJ=0.7 M=0.4 TT=17.1n)\n.end\n", "repeats after 5u\nstable\nwatch V(out)\n")
    f = facts.get(("stable", ""), {})
    if "seconds" not in f: return False, None, None, ms, "a converter that stays where it is counts as one that leaves"
    pairs += [("a converter dies out in", f["seconds"], 1e-6, 2 / (1 / R / C + (duty * on + (1 - duty) * off + esr) / L), 0, 2e-2), ("it rings at", f["hertz"], 1e3, 1 / (2 * math.pi * math.sqrt(L * C)), 0, 1e-2)]
    return verdict(pairs, ms + t1 + t2 + t3)


def thousand(program):
    """A reference and two resistors: the share of good ones by 20 million samples of the formula, the corners, and which tolerance decides. Two parts that differ alike. A regulator's load jump at its corners, each run again by itself"""
    net = "Vref ref 0 2.495\nE1 out 0 ref fb 1e6\nR1 out fb 10k\nR2 fb 0 10k\n.end\n"
    facts, every, _, code, ms = solve(program, net, "watch V(out)\nlimit V(out) 4.9401 to 5.0399\nvary R1 R2 1%\nvary Vref 0.5%\nvariants 20000\n", ok=(3,))
    s, w = facts["share", "V(out)"], facts["spread", "V(out)"]
    known = KNOWN_YIELD
    if not s["from %"] <= 100 * known["yield"][0] <= s["to %"]: return False, None, None, ms, f"{s['good %']}% good, between {s['from %']} and {s['to %']}, and it is {100 * known['yield'][0]:.2f}%"
    wide = s["to %"] - s["from %"]  # as wide as 20,000 samples make it: 4 sigma
    by = {d["what"]: d["share"] for d in facts["decides", "V(out)"]["by"]}
    pairs = [("lowest", w["from"], 1e-5, known["lo"][0], 1e-5, 1e-5), ("highest", w["to"], 1e-5, known["hi"][0], 1e-5, 1e-5), ("average", w["average"], 1e-3, known["mean"][0], 1e-3, 2e-4), ("sigma", w["sigma"], 1e-3, known["std"][0], 1e-4, 0.02),
             ("how wide the doubt is", wide, 0.1, 100 * 4 * math.sqrt(0.958 * 0.042 / 20000), 0.05, 0.1)] + [(f"share of {k}", v, 0.02, 1 / 3, 0, 0.04) for k, v in by.items()]
    change = facts["change", "V(out)"]
    if not change["good %"] > s["good %"] + 2: return False, None, None, ms, "a tighter tolerance helps nothing"
    pair, _, _, code, _ = solve(program, net, "limit V(out) 4.98 to 5.0\nvary R1 R2 1% together\n")
    if code != 0 or pair["share", "V(out)"]["verdict"] != "always": return False, None, None, ms, "two resistors that differ alike change nothing, and it says that they do"
    # a filter whose corner hangs on a .param, a model's number and the temperature
    odd = ".param k=2\nV1 a 0 1\nR1 a b {1k*k}\nD1 b 0 dd\n.model dd D(IS=1e-14 N=1)\n.end\n"
    at = lambda k, i_s, celsius: solve(program, f".param k={k}\n" + odd.split("\n", 1)[1].replace("IS=1e-14", f"IS={i_s}").replace(".end", f".temp {celsius}\n.end"), "watch V(b)\n")[0]["rest", "V(b)"]["volts"]
    more, _, _, _, t = solve(program, odd, "watch V(b)\nvary k 10%\nvary dd.is 0.5e-14 to 2e-14\nvary celsius -40 to 85\nvariants 100\n")
    pairs += [("the lowest diode", more["spread", "V(b)"]["from"], 1e-5, at(2.2, 2e-14, 85), 1e-5, 1e-5), ("the highest diode", more["spread", "V(b)"]["to"], 1e-5, at(1.8, 0.5e-14, -40), 1e-5, 1e-5)]
    return verdict(pairs, ms + t)


def can_take(program):
    """What a part can take. 2 A into 470 uF: the volts over what lets them through fall along a line, so its watts over 1 and 5 ms and how warm its chip gets are known. Amps of a sine as rms, a diode that holds back a peak"""
    T, P = 470e-6 * 24 / 2, 48.0
    rise = lambda r, tau, t: r * P * ((1 - t / T) + tau / T - math.exp(-t / tau) * (1 + tau / T))
    warm = lambda t: 40 + rise(0.4, 1e-3, t) + rise(1.5, 20e-3, t)
    top = max(range(1, 5000), key=lambda i: warm(i * T / 5000)) * T / 5000
    net = "Vin in 0 24\nRin in d 1u\nXq d out lets\n.subckt lets a b\nB1 a b I={min(2, 1000*v(a,b))}\n.ends\nCload out 0 470u\nV2 p 0 SIN(0 10 1k)\nR2 p q 100\nD2 q 0 dd\nR3 p 0 50\n.model dd D(IS=1e-14)\n.end\n"
    ask = "time 10m from nothing\npart Xq watts 60 for 1m watts 20 for 5m celsius 58 warm 0.4 1m 1.5 20m in 40\npart D2 volts 9.9 amps 0.1\npart R3 rms 0.15 watts 1.1 for 1m\npart Vin amps 1.9\nwatch T(Xq)\n"
    facts, every, _, code, ms = solve(program, net, ask, ok=(3,))
    l = {f["from"]: f for f in every if f["fact"] == "limit"}
    want = {"Xq watts for 0.001 s": (P * (1 - 0.5e-3 / T), "kept"), "Xq watts for 0.005 s": (P * (1 - 2.5e-3 / T), "broken"), "Xq celsius": (warm(top), "broken"), "D2 volts": (10.0, "broken"), "R3 rms amps": (0.2 / math.sqrt(2), "kept"), "R3 watts for 0.001 s": (1.0, "kept"), "Vin amps": (2.0, "broken")}
    for name, (v, says) in want.items():
        if name not in l: return False, None, None, ms, f"it says nothing of {name}"
        if l[name]["verdict"] != says: return False, None, None, ms, f"{name}: {l[name]['verdict']}, and it is {says}"
    _, _, said, code, _ = solve(program, net, "part M7 volts 5\n", ok=None)
    if code != 1 or "M7" not in said: return False, None, None, ms, "a part that isn't there"
    return verdict([(name, l[name]["highest"], l[name]["off"], v, 2e-4 * v, 1e-3) for name, (v, _) in want.items()], ms)


def as_it_switches(program):
    """Converters as they switch. One that switches off at a peak of its coil's current: a push on it comes back -D/(1-D) times as large, so above half it swings at half of its frequency. One with a ramp: its loop, by the formula
    for the average. And the average and ripple of what repeats, by formula, from a run that is far too short for them"""
    pairs, ms = [], 0
    for out in (4, 6):
        net = f"""Vin in 0 10
Vout out 0 {out}
S1 in sw c 0 latch
D1 0 sw ideal
L1 sw l 10u
Vs l out 0
Vclk k 0 PULSE(0 8 0 5n 5n 50n 5u)
Bc c 0 V=v(k)+limit(1000*(2-i(vs)),-5,1)
Rc c 0 1k
.model latch SW(RON=1u ROFF=10meg VT=0 VH=3)
.model ideal D(IS=1e-12 N=0.001)
.end
"""
        facts, _, _, _, t = solve(program, net, "repeats after 50u\nstable\nwatch I(L1)\n")
        ms += t
        d = out / 10
        f = facts["stable" if out < 5 else "grows", ""]
        pairs += [(f"a push, at {d}", f["times"], 1e-3, -d / (1 - d), 0, 1e-3), (f"ripple, at {d}", facts["again", "I(L1)"]["ripple"], 5e-3, (10 - out) * d * 5e-6 / 10e-6, 2e-3, 3e-3)]
    net = """Vin in 0 12
Bs sw0 0 V=12*(0.5+0.5*tanh(20000*(v(e)-v(r))))
Rs sw0 sw 20m
L1 sw l 22u
Rcoil l out 30m
C1 out c 100u
Resr c 0 50m
RL out 0 2
Vr r 0 PULSE(0 1.5 0 0.498u 1n 1n 0.5u)
Rt out2 fb 20k
Rb fb 0 10k
Vp out out2 0
Ge 0 e0 ref fb 0.3m
Vref ref 0 1.1
Re e0 0 1meg
Vq e0 e 0
Rc e ec 10k
Cc ec 0 10n
Cp e 0 220p
.end
"""
    def T(f):
        s = 2j * math.pi * f
        zc = 1 / (1 / 2 + 1 / (0.05 + 1 / (s * 1e-4))); zl = s * 22e-6 + 0.05
        return 12 * zc / (zc + zl) / 3 * 0.3e-3 / (1e-6 + 1 / (1e4 + 1 / (s * 10e-9)) + s * 220e-12) / 1.5 * 0.996
    facts, every, _, _, t = solve(program, net, "repeats after 300u\nstable\nloop Vp 1k to 200k\nloop Vq 1k to 200k\nwatch V(out)\nlosses\n")
    f1 = root(lambda f: abs(T(f)) - 1, 3e3, 1e5)
    for probe in ("Vp", "Vq"):  # the one where volts go on, the other where amps do
        l = next(f for f in every if f["fact"] == "loop" and f["of"] == probe and "hertz" in f)
        pairs += [(f"gain 1 at, {probe}", l["hertz"], l["off hertz"], f1, 0.005 * f1, 0.01), (f"degrees left, {probe}", l["degrees left"], l["off degrees"], 180 + math.degrees(math.atan2(T(f1).imag, T(f1).real)), 0.2, 0.02), (f"gain at 1 kHz, {probe}", l["low"], 0.2, abs(T(1e3)), 0, 0.01)]
    if ("stable", "") not in facts: return False, None, None, ms, "it says that a converter with a good margin isn't stable"
    lost = {f["of"]: f["watts"] for f in every if f["fact"] == "loses"}; given = sum(f["watts"] for f in every if f["fact"] == "gives")
    v = facts["again", "V(out)"]["average"]
    pairs += [("watts in and out", sum(lost.values()), 1e-3 * given, given, 0, 1e-3), ("watts of the load", lost["RL"], 2e-3 * v * v / 2, v * v / 2, 1e-3, 2e-3)]
    # a square wave into a resistor and a capacitor, of 50 periods' time constant, seen after one period
    e = math.exp(-5e-6 / 500e-6)
    facts, _, _, _, t2 = solve(program, "V1 a 0 PULSE(0 10 0 1p 1p 4.999999u 10u)\nR1 a b 1k\nC1 b 0 500n\n.end\n", "repeats after 10u\nwatch V(b)\nlimit V(b) 4.9 to 5.1\nstable\n")
    a = facts["again", "V(b)"]
    pairs += [("average", a["average"], a["off average"], 5.0, 2e-6, 1e-5), ("ripple", a["ripple"], a["off ripple"], 10 * (1 - e) / (1 + e), 1e-6, 1e-3), ("a push dies out in", facts["stable", ""]["seconds"], 1e-6, 500e-6, 0, 1e-3)]
    return verdict(pairs, ms + t + t2)


def from_datasheets(program):
    """Parts made from a few numbers of their makers' datasheets, and asked for points of the same curves that they didn't get. Read from the pictures by eye, which is good to about 2%"""
    parts = """diode  D4148   volts 0.61 at 1m  0.73 at 10m  0.875 at 100m  leaks 10n at 20  # Vishay 1N4148, document 81857, figures 2 and 3
mosfet B138    threshold 1.3 at 1m  ohms 1.0 at 4.5  0.7 at 10  amps 0.46 at 2.5  farads 27p 13p 6p at 25  body 0.8 at 0.44   # onsemi BSS138, table and figure 1
mosfet p P138  threshold 1.3 at 1m  ohms 1.0 at 4.5  0.7 at 10  amps 0.46 at 2.5
opto   S617    volts 1.35 at 60m  ratio 2.8 at 5m  3.3 at 10m  3.0 at 20m  2.57 at 30m  saturates 0.25 at 2.5m from 10m  reacts 2u  # Vishay SFH617A, document 83740, figure 5
zener  Z51     volts 5.1 at 5m  ohms 30  forward 0.72 at 10m
regulator L1117  volts 3.3  dropout 1.1 at 0.1  1.15 at 0.5  1.2 at 0.8  amps 1.25  quiet 5m  hum 75   # TI LM1117
"""
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        folder = pathlib.Path(folder)
        (folder / "parts.txt").write_text(parts)
        began = time.perf_counter()
        made = run(program, "--make", folder / "parts.txt", short=True)
        (folder / "made.lib").write_text(made.stdout)
        back = re.findall(r"^\*   (.*): (\S+), the datasheet has (\S+) ", made.stdout, re.M)
        if len(back) < 30: return False, None, None, 0, f"only {len(back)} numbers come back"
        pairs = [(what, float(gives), 6e-3 * float(given), float(given), 0, 6e-3) for what, gives, given in back]
        (folder / "net.cir").write_text("""* points that the models didn't get
.include made.lib
I1 0 a1 0.1m
D1 a1 0 D4148
I2 0 a2 10u
D2 a2 0 D4148
V3 a3 0 -80
D3 a3 0 D4148
Vg3 g3 0 3
Vd3 d3 0 3
M3 d3 g3 0 B138
Vg2 g2 0 2
M2 d3 g2 0a B138
V2 0a 0 0
Vg6 g6 0 6
Id6 0 d6 20m
M6 d6 g6 0 B138
Vg7 g7 0 3.5
Id7 0 d7 20m
M7 d7 g7 0 B138
Vg9 g9 0 -6
Id9 d9 0 20m
M9 d9 g9 0 P138
I5 0 x5 15m
X5 x5 0 c5 0 S617
V5 c5 0 5
.meas op a param='v(a1)'
.meas op b param='v(a2)'
.meas op c param='i(v3)'
.meas op d param='-i(vd3)-i(v2)'
.meas op e param='i(v2)'
.meas op f param='v(d6)/20m'
.meas op g param='v(d7)/20m'
.meas op h param='-v(d9)/20m'
.meas op i param='-i(v5)'
.end
""")
        p = run(program, folder / "net.cir", "--answer", folder / "a.json")
        ms = 1e3 * (time.perf_counter() - began)
        got = {f["of"]: f["is"] for f in json.loads((folder / "a.json").read_text())["facts"] if f["fact"] == "meas"}
    for name, what, known, limit in (("a", "diode at 0.1 mA", 0.505, 0.03), ("b", "diode at 10 uA", 0.383, 0.03), ("c", "diode backwards at 80 V", 15e-9, 0.2), ("d", "MOSFET at 3 V of gate", 0.80, 0.1), ("e", "MOSFET at 2 V of gate", 0.175, 0.1),
                                     ("f", "its ohms at 6 V", 0.84, 0.06), ("g", "its ohms at 3.5 V", 1.155, 0.06), ("h", "ohms of the p-channel at 6 V", 0.84, 0.06), ("i", "optocoupler at 15 mA", 48.5e-3, 0.06)):
        pairs.append((what, got[name], limit * known, known, 0, limit))
    return verdict(pairs, ms, f"{len(back)} numbers come back, and 9 points that the models didn't get are within their limits")


def from_files(program):
    """The copper of a board as `ac` writes it, in a circuit: the same ohms as `ac` says, and a ringing with them over time. And parts from S-parameter files: a filter against its own parts, over frequency and over time, and a line
    with losses and a nanosecond of delay"""
    pairs = []
    rows = [[float(x) for x in line.split("\t")] for line in (FILES / "loop.tsv").read_text().splitlines()[2:]]
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        folder = pathlib.Path(folder)
        (folder / "loop.sub").write_text((FILES / "loop.sub").read_text())
        meas = "".join(f".meas ac r{i} find vr(a) at={f}\n.meas ac s{i} find vm(a) at={f}\n" for i, (f, _, _) in enumerate(rows))
        (folder / "board.cir").write_text(f"* a board\n.include loop.sub\nI1 0 a AC 1\nX1 a c 0 d loop\nR9 a 0 1e12\nC1 c e 100n\nL1 e g 0.5n\nR1 g d 20m\n.ac dec 3 10k 100meg\n{meas}.end\n")
        facts, _, _, _, ms = solve(program, folder / "board.cir")
        for i, (f, ohms, size) in enumerate(rows):  # the file promises 0.01% of the volts of its coils, which near a resonance are more than what is left of them; and what it is compared with has five digits
            file_off = 2e-4 * (size + 2 * math.pi * f * 95e-9)
            pairs += [(f"ohms at {f:g}", facts["meas", f"r{i}"]["is"], file_off, ohms, 0, file_off / ohms), (f"size at {f:g}", facts["meas", f"s{i}"]["is"], file_off, size, 0, file_off / size)]
        # the same loop rings with 1 nF across its open side: as fast as small signals say it has to
        (folder / "ring.cir").write_text("* it rings\n.include loop.sub\nI1 0 a PULSE(0 1m 1n 0.1n 0.1n 30n 1) AC 1\nX1 a c 0 d loop\nR9 a 0 1e12\nC1 c e 100n\nL1 e g 0.5n\nR1 g d 20m\nC2 a 0 1n\n.ac dec 200 5meg 50meg\n.meas ac top max_at vm(a)\n.tran 1n 2u\n.meas tran t1 when i(l1)=0 cross=4\n.meas tran t2 when i(l1)=0 cross=24\n.end\n")
        facts, _, _, _, t1 = solve(program, folder / "ring.cir")
        pairs.append(("how fast it rings", 10 / (facts["meas", "t2"]["is"] - facts["meas", "t1"]["is"]), 1e5, facts["meas", "top"]["is"], 0, 5e-3))

        def chain(steps):
            m = [[1, 0], [0, 1]]
            for a in steps: m = [[sum(m[i][k] * a[k][j] for k in range(2)) for j in range(2)] for i in range(2)]
            return m
        def scatter(m, z=50):
            (a, b), (c, d) = m
            q = a + b / z + c * z + d
            return (a + b / z - c * z - d) / q, 2 * (a * d - b * c) / q, 2 / q, (-a + b / z - c * z + d) / q
        series, across = lambda z: [[1, z], [0, 1]], lambda y: [[1, 0], [y, 1]]
        def filter_(f):
            s = 2j * math.pi * f
            return chain([series(0.5 + s * 10e-9), across(1 / (0.1 + 1 / (s * 4e-12))), series(0.5 + s * 20e-9), across(1 / (0.1 + 1 / (s * 6e-12)) + 1 / 2000)])
        def line_(f):  # 1 ns of 50 ohms that loses more as the frequency rises
            g = complex(0.02 + 0.05 * math.sqrt(f / 1e9), 2 * math.pi * f * 1e-9 + 0.05 * math.sqrt(f / 1e9))
            e, i = math.e ** (g.real) * complex(math.cos(g.imag), math.sin(g.imag)), math.e ** (-g.real) * complex(math.cos(g.imag), -math.sin(g.imag))
            return [[(e + i) / 2, 50 * (e - i) / 2], [(e - i) / 2 / 50, (e + i) / 2]]
        def file(name, what, hertz, form):
            out = [f"! made by the exam", f"# MHz S {form} R 50"]
            for f in hertz:
                s = scatter(what(f))
                n = [s[0], s[2], s[1], s[3]]
                out.append(f"{f / 1e6:.12g} " + " ".join(f"{x.real:.12g} {x.imag:.12g}" if form == "RI" else f"{20 * math.log10(max(abs(x), 1e-9)) if form == 'DB' else abs(x):.12g} {math.degrees(math.atan2(x.imag, x.real)):.12g}" for x in n))
            (folder / name).write_text("\n".join(out) + "\n")
        file("filter.s2p", filter_, [1e6 * 10 ** (k / 200 * 3.5) for k in range(201)], "MA")
        file("line.s2p", line_, [1e7 * k for k in range(1, 401)], "DB")
        (folder / "net.cir").write_text("""* the same filter from its file and from its parts; and a line
V1 a 0 PULSE(0 1 1n 0.1n 0.1n 5n 100n) AC 1
R1 a b 50
Y1 b c 0 filter.s2p
R2 c 0 75
C2 c 0 2p
R3 a d 50
L1 d e1 10n
Ra e1 e 0.5
C5 e e2 4p
Rb e2 0 0.1
L2 e f1 20n
Rc f1 f 0.5
C6 f f2 6p
Rd f2 0 0.1
Re f 0 2k
R4 f 0 75
C4 f 0 2p
R5 a g 50
Y2 g h 0 line.s2p
R6 h 0 50
.tran 10p 30n
.ac dec 20 10meg 3g
.meas tran y1 find v(c) at=2n
.meas tran p1 find v(f) at=2n
.meas tran y2 find v(c) at=4n
.meas tran p2 find v(f) at=4n
.meas tran y3 max v(c)
.meas tran p3 max v(f)
.meas ac y4 find vp(c) at=500meg
.meas ac p4 find vp(f) at=500meg
.meas ac y5 when vm(c)=0.3
.meas ac p5 when vm(f)=0.3
.meas ac l1 find vm(h) at=1.234g
.meas ac l2 find vm(h) at=3g
.meas tran late trig v(g) val=0.25 rise=1 targ v(h) val=0.25 rise=1
.end
""")
        facts, every, _, _, t2 = solve(program, folder / "net.cir")
        m = lambda n: facts["meas", n]
        pairs += [(f"filter, {k}", m(f"y{k}")["is"], m(f"y{k}")["off"] + m(f"p{k}")["off"], m(f"p{k}")["is"], 1e-6, 1e-4) for k in (1, 2, 3, 4, 5)]
        pairs += [(f"line at {f:g}", m(n)["is"], 2e-3, abs(scatter(line_(f))[2]) / 2, 0, 5e-3) for n, f in (("l1", 1.234e9), ("l2", 3e9))]
        pairs.append(("how late the line is", m("late")["is"], 3e-11, 1.02e-9, 2e-11, 0.04))
        (folder / "wrong.cir").write_text("* a node too few\nV1 a 0 1\nY1 a 0 filter.s2p\n.end\n")
        _, _, said, code, _ = solve(program, folder / "wrong.cir", ok=None)
        if code != 1 or "needs 3" not in said: return False, None, None, ms, "a file with two ports on two nodes"
    return verdict(pairs, ms + t1 + t2)


def turned_round(program):
    """Which values give what I want: the filters of Butterworth's tables, a divider that E24 has exactly, a threshold with a part of a model and a .param in it. And each answer put in again by itself"""
    b = lambda x, n: 1 / math.sqrt(1 + x ** (2 * n))
    net = "V1 a 0 AC 2\nRs a b 50\nC1 b 0 2n\nL1 b c 10u\nC2 c 0 2n\nRL c 0 50\n.ac dec 20 100k 10meg\n" + "".join(f".meas ac m{i} find vm(c) at={f}\n" for i, f in enumerate((5e5, 1e6, 2e6))) + ".end\n"
    want = "".join(f"want m{i} {b(x, 3)}\n" for i, x in enumerate((0.5, 1, 2)))
    _, every, _, _, ms = solve(program, net, want + "by C1 L1 C2\n")
    x = next(f for f in every if f["fact"] == "found" and f["exactly"])["parts"]
    w = 2e6 * math.pi
    pairs = [("C1", x["C1"], 1e-6 * x["C1"], 1 / 50 / w, 0, 1e-6), ("L1", x["L1"], 1e-6 * x["L1"], 100 / w, 0, 1e-6), ("C2", x["C2"], 1e-6 * x["C2"], 1 / 50 / w, 0, 1e-6)]
    net = "Vref ref 0 0.8\nE1 out 0 ref fb 1e6\nR1 out fb {}\nR2 fb 0 {}\n.end\n"
    _, every, _, _, t = solve(program, net.format("31k", "10k"), "want V(out) 3.3\nby R1 R2 from E24\nwatch V(out)\nvary R1 R2 1%\n")
    bought = [f for f in every if f["fact"] == "found" and not f["exactly"]]
    r = bought[0]["parts"]
    e24 = [1.0, 1.1, 1.2, 1.3, 1.5, 1.6, 1.8, 2.0, 2.2, 2.4, 2.7, 3.0, 3.3, 3.6, 3.9, 4.3, 4.7, 5.1, 5.6, 6.2, 6.8, 7.5, 8.2, 9.1]
    for f in bought:  # all of them from the shop, the best first, and what they give is what the circuit gives with them in it
        for v in f["parts"].values():
            if min(abs(v / 10 ** math.floor(math.log10(v) + 1e-9) - e) for e in e24) > 1e-9: return False, None, None, ms, f"{v} isn't in E24"
        again = 0.8 * (1 + f["parts"]["R1"] / f["parts"]["R2"])
        pairs.append((f"with {f['parts']}", f["gives"][0]["gives"], 1e-5, again, 1e-5, 1e-5))
    best = min(abs(0.8 * (1 + p * 10 ** d / q) - 3.3) for p in e24 for q in e24 for d in (-1, 0, 1))
    pairs.append(("the best one", bought[0]["gives"][0]["gives"], 1e-5, 3.3 + best, 1e-5, 1e-5))
    spread = next(f for f in every if f["fact"] == "spread")  # the rest is about the circuit with the best of them
    pairs.append(("its highest", spread["to"], 1e-5, 0.8 * (1 + r["R1"] * 1.01 / r["R2"] / 0.99), 1e-5, 1e-5))
    odd = ".param k=2\nV1 a 0 5\nR1 a b {1k*k}\nD1 b 0 dd\n.model dd D(IS=1e-14)\n.meas op amps param='(v(a)-v(b))/1k'\n.end\n"
    _, every, _, _, t2 = solve(program, odd, "want amps 4.35m\nby k\nwatch V(b)\nvary celsius 27 to 27.001\nvariants 10\n")
    k = next(f for f in every if f["fact"] == "found")["parts"]["k"]
    vb = 5 - 4.35  # what the wish asks of V(b), and the amps that the diode then has are those of R1
    pairs.append(("k", k, 1e-5 * k, 4.35 / 1e3 / (1e-14 * math.expm1(vb / (K * 300.15 / Q0)) + 1e-12 * vb), 1e-6 * k, 1e-5))
    spread = next(f for f in every if f["fact"] == "spread" and f["of"] == "V(b)")
    if abs(spread["average"] / vb - 1) > 1e-4: return False, None, None, ms, "the variants forget what was found"
    return verdict(pairs, ms + t + t2)


def as_makers_write(program):
    """Makers' models come in the words of five programs. Each of these has one of their habits, and a value that its equation gives here"""
    wrong, pairs, ms = [], [], 0
    hot = lambda t, eg=1.11, xti=3: math.exp(((t + 273.15) / 300.15 - 1) * eg * Q0 / (K * (t + 273.15))) * ((t + 273.15) / 300.15) ** xti
    diode = lambda t: root(lambda v: (5 - v) / 1e3 - 1e-14 * hot(t) * math.expm1(v * Q0 / (K * (t + 273.15))) - 1e-12 * v, 0, 1)
    vt, cox = K * 300.15 / Q0, 3.9 * 8.854214871e-12 / 7e-8
    def collector(nk=0.5, ikf=math.inf, rb=0.0):  # 5 V over 1k at the collector, 5 V over 100k at the base, beta 100; it never saturates
        def base(v):
            i = 1e-15 * math.expm1(v / vt)
            return i / 100 + 1e-12 * v + 1e-12 * (v - 5), i / ((1 + (1 + 4 * i / ikf) ** nk) / 2)
        v = root(lambda v: (5 - v) / (1e6 + rb) - base(v)[0], 0, 1)
        return 5 - 1e3 * base(v)[1]
    def drain(beta, over):  # 30 V over 10 ohms, fully on
        return root(lambda v: beta * (over - v / 2) * v - (30 - v) / 10, 0, over)
    bjt, mos = "V1 v 0 5\nRc v c 1k\nRb v b 1meg\n", "Vg g 0 {}\nVd v 0 30\nRl v c 10\nM1 c g 0 0 mm W=1.2 L=0.25u\n"
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        file = pathlib.Path(folder) / "maker.lib"
        file.write_bytes(b"Models of a maker\nThis file may be used by everybody who buys a part.\n\n.model dd D(IS=1e-14 mfg=Some Maker type=fast)\r\n\x1a")
        for habit, text, known in (
                ("braces in braces", ".param p={2*{3+1}}\nV1 a 0 10\nR1 a c {p*1k}\nR2 c 0 1k", 10 / 9),
                ("a parameter without =", ".param p 4\nV1 a 0 10\nR1 a c {p*1k}\nR2 c 0 1k", 2),
                ("a table in braces", "V1 a 0 0.3\nG2 0 c TABLE {V(a)*0.0004} (0,0) (10,10)\nR2 c 0 1", 0.00012),
                ("text and an old end of file", f'.include "{file}"\nV1 a 0 5\nR1 a c 1k\nD1 c 0 dd', diode(27)),
                ("a model with its own temperature", "V1 a 0 5\nR1 a c 1k\nD1 c 0 dd\n.model dd D(IS=1e-14 T_ABS=85)", diode(85)),
                ("a model that is warmer than the rest", "V1 a 0 5\nR1 a c 1k\nD1 c 0 dd\n.model dd D(IS=1e-14 T_REL_GLOBAL=30)", diode(57)),
                ("a substrate in brackets", bjt + "Q1 c b 0 [0] qq\n.model qq NPN(IS=1e-15 BF=100 CJS=5p)", collector()),
                ("a base that narrows", bjt + "Q1 c b 0 qq\n.model qq NPN(IS=1e-15 BF=100 RB=6 IRB=0.1)", collector(rb=6)),
                ("a knee of its own", bjt + "Q1 c b 0 qq\n.model qq NPN(IS=1e-15 BF=100 IKF=0.2m NK=0.8)", collector(0.8, 0.2e-3)),
                ("a gate given by its oxide", mos.format(5) + ".model mm NMOS(VTO=1 TOX=7e-8)", drain(0.06 * cox * 1.2 / 0.25e-6, 4)),
                ("a gate given twice", mos.format(5) + ".model mm NMOS(VTO=1 TOX=7e-8 KP=1e-6)", drain(1e-6 * 1.2 / 0.25e-6, 4))):
            facts, _, said, code, took = solve(program, text + "\n.meas op it param='v(c)'\n.op\n.end\n", ok=None)
            ms += took
            if code == 0 and ("meas", "it") in facts: pairs.append((habit, facts["meas", "it"]["is"], facts["meas", "it"]["off"], known, 1e-6 * abs(known), 1e-4))
            else: wrong.append(f"{habit}: {(said.strip().splitlines() or [code])[-1]}"[:160])
        facts, _, _, _, took = solve(program, "V1 in 0 1\nX1 in s\n.subckt s a\nR1 a n 1k\nC1 n 0 1n\n.ic V(n)=0.5\n.ends\n.tran 10n 1u\n.meas tran it find v(x1.n) at=100n\n.end\n")
        pairs.append(("where a part inside begins", facts["meas", "it"]["is"], facts["meas", "it"]["off"], 1 - 0.5 * math.exp(-0.1), 0, 1e-4))
    good, worst, limit, ms, said = verdict(pairs, ms)
    return good and not wrong, worst, limit, ms, "; ".join(wrong) or said


def others_write(program):
    """What netlists of other programs have in them and a first reader forgets: each with a value by hand or by the formula of the part"""
    wrong, pairs, ms = [], [], 0
    divided = "V1 a 0 6\nR1 a c {}\nR2 c 0 1k\n"
    ramp = "V1 a 0 PWL(0 0 10u {})\n"
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        file = pathlib.Path(folder) / "ramp.txt"
        file.write_text("0 0\n2m 4\n")
        for habit, text, what, known in (
                ("a function in braces", ".func third(x) {x/3}\n" + divided.format("{third(6k)}"), "op v(c)", 2),
                ("a function as a parameter", ".param twice(x)={2*x}\n" + divided.format("{twice(1k)}"), "op v(c)", 2),
                ("a function without braces", ".param r=max(1k,2k)\n" + divided.format("{r}"), "op v(c)", 2),
                ("a choice without braces", ".param r=0 ? 5k : 2k\n" + divided.format("{r}"), "op v(c)", 2),
                ("a comparison without braces", ".param r=3 > 2\n" + divided.format("{2k*r}"), "op v(c)", 2),
                ("a choice without blanks", ".param no=2k yes=5k\nV1 a 0 6\nR1 a c 2k\nR2 c 0 1k\nB1 d 0 V=V(c)<1?yes:no\nR3 d 0 1", "op v(d)", 2000),
                ("the other way round of sinh and tanh", "V1 a 0 0.5\nR1 a 0 1\nB1 c 0 V=asinh(V(a))+10*atanh(V(a))\nR2 c 0 1", "op v(c)", math.asinh(0.5) + 10 * math.atanh(0.5)),
                ("a model without =", "V1 v 0 5\nRc v c 1k\nRb v b 1meg\nQ1 c b 0 qq\n.model qq NPN(IS 1e-15 BF 50 PTF 30)", "op v(c)", 5 - 50 * (5 - root(lambda v: (5 - v) / 1e6 - 1e-15 * math.expm1(v * Q0 / K / 300.15) / 50, 0, 1)) / 1e3),
                ("three sources side by side", "I1 0 c 1m M=3\nR1 c 0 1k", "op v(c)", 3),
                ("a word for distortion", divided.format("2k").replace("6\n", "6 DISTOF1 1 DISTOF2 1 0\n"), "op v(c)", 2),
                ("so many pulses", "V1 c 0 PULSE(1 3 0 1u 1u 1m 2m 2)\nR1 c 0 1", "tran v(c) 2.5m", 3),
                ("and none after those", "V1 c 0 PULSE(1 3 0 1u 1u 1m 2m 2)\nR1 c 0 1", "tran v(c) 4.5m", 1),
                ("points from a file", f'V1 c 0 PWL file="{file}"\nR1 c 0 1', "tran v(c) 0.5m", 1),
                ("points that come later", "V1 c 0 PWL(0 0 2m 4) TD=1m\nR1 c 0 1", "tran v(c) 1.5m", 1),
                ("points that come again", "V1 c 0 PWL(0 0 1m 1 2m 0) R=0\nR1 c 0 1", "tran v(c) 4.25m", 0.25),
                ("other ohms for small signals", "V1 a 0 1 AC 1\nR1 a c 5k\nR2 c 0 5k AC=15k", "ac vm(c) 1k", 0.75),
                ("and its own at rest", "V1 a 0 1 AC 1\nR1 a c 5k\nR2 c 0 5k AC=15k", "op v(c)", 0.5),
                ("ten resistors by a sum", "V1 a 0 6\nR1 a c 1\nR2 c 0 R={2+V(a)/2} M=10", "op v(c)", 2),
                ("a warm resistor by a sum", "V1 a 0 6\nR1 a c 2.2k\nR2 c 0 R={1k+0*V(a)} TC1=1m\n.temp 127", "op v(c)", 2),
                ("a resistor by its size", "V1 a 0 6\nR1 a c sheet L=201u W=2u\nR2 c 0 1k\n.model sheet R(RSH=10 NARROW=1u)", "op v(c)", 2),
                ("a capacitor by its size", "V1 a 0 PWL(0 0 1p 1)\nR1 a c 1k\nC1 c 0 plate L=100u W=100u\n.model plate C(CJ=1e-3 CJSW=1e-8)", "tran v(c) 14.0005n", 1 - math.exp(-1)),
                ("atto", "V1 a 0 PWL(0 0 1p 1)\nR1 a c 1g\nC1 c 0 1a", "tran v(c) 1.0005n", 1 - math.exp(-1)),
                ("atto in a model", "I1 0 c 1m\nD1 c 0 dd\n.model dd D(IS=1a)", "op v(c)", K * 300.15 / Q0 * math.log1p(1e15)),
                ("the edge of a diode", ramp.format(-10) + "D1 a 0 dd PJ=3\n.model dd D(CJO=2p VJ=1 M=0.5 CJSW=4p VJSW=0.6 MJSW=0.3)", "tran i(v1)*1e6 5u", 2 * 6 ** -0.5 + 12 * (1 + 5 / 0.6) ** -0.3),
                ("the edge of a drain", ramp.format(10) + "M1 a 0 0 0 mm L=1u W=1u AD=1n PD=1m\n.model mm NMOS(VTO=1 CJ=2m PB=0.8 MJ=0.5 CJSW=3n MJSW=0.3)", "tran -i(v1)*1e6 5u", 2 * 7.25 ** -0.5 + 3 * 7.25 ** -0.3),
                ("whole numbers below zero", "B1 c 0 V=int(-1.5)*10+int(2.5)\nR1 c 0 1", "op v(c)", -8),
                ("ohms from everywhere to ground", ".options rshunt=1k\nV1 a 0 6\nR1 a c 2k", "op v(c)", 2),
                ("a pin that nobody uses", "V1 a 0 6\nX1 a c spare three\nR2 c 0 1k\n.subckt three p q r\nR1 p q 2k\n.ends", "op v(c)", 2)):
            sort, of, *at = what.split()
            when = float(at[0].rstrip("num")) * {"n": 1e-9, "u": 1e-6, "m": 1e-3}[at[0][-1]] if sort == "tran" else 0
            runs = {"op": ".op", "ac": ".ac lin 1 1k 1k", "tran": f".tran {when / 100} {1.5 * when}"}[sort]
            wants = f"param='{of}'" if sort == "op" else f"find {{{of}}} at={at[0]}" if "*" in of else f"find {of} at={at[0]}"
            facts, _, said, code, took = solve(program, f"{text}\n{runs}\n.meas {sort} it {wants}\n.end\n", ok=None)
            ms += took
            if code == 0 and ("meas", "it") in facts: pairs.append((habit, facts["meas", "it"]["is"], facts["meas", "it"]["off"], known, 2e-6 * abs(known), 3e-4))
            else: wrong.append(f"{habit}: {(said.strip().splitlines() or [code])[-1]}"[:160])
            if "nobody" in habit and "spare has nothing on it" not in said: wrong.append("it doesn't say that a pin is free")
    good, worst, limit, ms, said = verdict(pairs, ms)
    return good and not wrong, worst, limit, ms, "; ".join(wrong) or said


def nothing_stored(program):
    """Circuits without a capacitor have no speed that could tell how far a step may go: a rectifier, a sum with a corner, a short bell, what comes out of a line. And how a run begins: where the sources are at 0 s, and with what
    somebody says is off"""
    vt = K * 300.15 / Q0
    amps = lambda v: root(lambda i: i * 1e3 + vt * math.log1p(i / 1e-14) - v, 0, v / 1e3) if v > 0 else 0
    out = [1e3 * amps(5 * math.sin(math.pi * (k + 0.5) / 4000)) for k in range(4000)]
    low = root(lambda v: (5 - v) / 1e4 - 1e-3 * (4 - v / 2) * v, 0, 4)
    pairs, ms = [], 0
    for text, values in (
            ("V1 a 0 SIN(0 5 1k)\nD1 a b dd\nR1 b 0 1k\n.model dd D(IS=1e-14)\n.tran 1u 4m\n.meas tran average avg v(b)\n.meas tran rms rms v(b)\n.meas tran early find v(b) at=20u\n",
             {"average": sum(out) / 8000, "rms": math.sqrt(sum(v * v for v in out) / 8000), "early": 1e3 * amps(5 * math.sin(0.04 * math.pi))}),
            ("V1 a 0 PWL(0 0 1 1)\nR1 a 0 1k\nE1 b 0 TABLE {V(a)} = (0,0) (0.3,0) (0.302,2) (1,1)\nR2 b 0 1k\n.tran 10u 1\n.meas tran before find v(b) at=0.2999\n.meas tran behind find v(b) at=0.3005\n.meas tran top max v(b)\n", {"before": 0, "behind": 0.5, "top": 2}),
            ("B1 a 0 V=exp(-((time-31.37m)/10u)**2)\nR1 a 0 1k\n.tran 1u 50m 0 10u\n.meas tran bell max v(a)\n.meas tran under integ v(a)\n", {"bell": 1, "under": 1e-5 * math.sqrt(math.pi)}),
            ("B1 a 0 V=pwl(time,0,0.1,410u,0.1,411u,2,413u,2,414u,0.1)\nR1 a 0 1k\nB2 b 0 V=if(time>7m && time<7.0001m,5,0)\nR2 b 0 1k\nB3 c 0 V=table(time,0,0,3m,0,3.00001m,5,3.00002m,0)\nR3 c 0 1k\n.tran 10u 10m\n.meas tran pulse integ v(a)\n.meas tran short integ v(b)\n.meas tran needle integ v(c)\n", {"pulse": 0.1 * 10e-3 + 1.9 * 3e-6, "short": 5e-7, "needle": 5e-8}),
            ("V1 s 0 PULSE(0 5 0 0.1n 0.1n 5n 25n)\nR1 s a 50\nT1 a 0 b 0 Z0=50 TD=10n\nR2 b 0 50\n.tran 10p 20n\n.meas tran quiet find v(b) at=9.99n\n.meas tran rises find v(b) at=10.05n\n.meas tran up find v(b) at=10.2n\n.meas tran under min v(b)\n", {"quiet": 0, "rises": 1.25, "up": 2.5, "under": 0}),
            ("V1 a 0 5\nR1 a b 1e-15\nR2 b 0 1k\n.tran 1u 10u\n.meas tran amps find i(r1) at=5u\n", {"amps": 5e-3}),
            ("V1 a 0 DC 5 PULSE(1 2 1m 1u 1u 1m 4m)\nR1 a b 1k\nC1 b 0 1u\n.tran 10u 3m\n.meas tran first find v(b) at=0\n.meas tran later find v(b) at=0.5m\n.meas op given param='v(b)'\n.op\n", {"first": 1, "later": 1, "given": 5}),
            ("V1 v 0 5\nR1 v a 10k\nR2 v b 10k\nM1 a b 0 0 mm OFF\nM2 b a 0 0 mm\n.model mm NMOS(VTO=1 KP=1m)\n.op\n.meas op one param='v(a)'\n.meas op other param='v(b)'\n", {"one": 5, "other": low})):
        facts, _, _, _, took = solve(program, text + ".end\n")
        ms += took
        for name, known in values.items(): pairs.append((name, facts["meas", name]["is"], facts["meas", name]["off"], known, 2e-6 * abs(known), 1e-3))
    return verdict(pairs, ms)


def switched(program):
    """What switches: what a switch loses in the state that repeats, by formula; what a part can take for ever is held against the average; a supply that still comes up isn't a state that repeats; an edge that nobody gave is short; a
    run that ends where an edge begins. And the charge in a diode against a switch without any: two values on which two other programs and a solver of its own agree to five digits. The amps at the very moment when a
    switch closes; and a flyback converter with nothing but a diode on its second winding, whose volts jump when its amps have run out. And a step-up with a diode of 2 pF beside 1000 uF: what the large one holds to its last digit would be amps in a step as short as the small
    one asks for. Their values are from a solver of its own. Both that one and a relay coil can be worked out as exactly as somebody asks for"""
    wrong, pairs, ms = [], [], 0
    net = "V1 in 0 {}\nVg g 0 PULSE(0 5 0 10n 10n 5u 10u)\nS1 in x g 0 sw\nR1 x 0 10\n.model sw SW(RON=0.1 ROFF=1g VT=2.5)\n.end\n"
    lost = 0.1 * (12 / 10.1) ** 2 * 0.501
    facts, every, _, _, t = solve(program, net.format(12), "repeats after 20u\nlosses\nwatch I(R1)\npart S1 watts 0.1\nlimit I(R1) below 1 for 10s\n")
    ms += t
    limit = sorted((f for f in every if f["fact"] == "limit"), key=lambda f: f["highest"])
    pairs += [("watts of the switch", facts["loses", "S1"]["watts"], facts["loses", "S1"]["off watts"], lost, 1e-6 * lost, 1e-3), ("for ever", limit[0]["highest"], limit[0]["off"], lost, 1e-6 * lost, 1e-3), ("ten seconds", limit[1]["highest"], limit[1]["off"], 12 / 10.1 * 0.501, 0, 1e-3)]
    if any(f["verdict"] != "kept" for f in limit): wrong.append("the average of what repeats isn't what counts")
    _, _, said, code, _ = solve(program, net.format("EXP(0 12 0 1m 1 1)"), "repeats after 200u\nwatch I(R1)\n", ok=None)
    if code != 1 or "V1 doesn't do the same" not in said: wrong.append("a supply that still comes up")
    _, _, said, code, _ = solve(program, "V1 in 0 5\nR1 in a 1k\nS1 a 0 a 0 sw\n.model sw SW(VT=1 VH=0 RON=1 ROFF=1meg)\n.end\n", "time 1m\nwatch V(a)\n", ok=None)
    if code != 1 or "without end" not in said: wrong.append("a switch that turns itself on and off")
    facts, _, _, _, t = solve(program, "V1 a 0 PULSE(1 6 0 0 0 5m 10m)\nR1 a 0 1k\n.end\n", "time 100m\nwatch V(a)\n")
    ms += t
    pairs.append(("a pulse without edges", facts["again", "V(a)"]["average"], facts["again", "V(a)"]["off average"], 3.5, 1e-3, 1e-3))
    facts, _, _, _, t = solve(program, "V1 a 0 PULSE(0 5 0 2n 2n 5u 10u)\nC1 a b 1n\nR1 b 0 10\n.end\n", "time 70.00000001u\nwatch I(C1)\n")
    ms += t
    pairs.append(("the end of a run", facts["time", "I(C1)"]["ends"], facts["time", "I(C1)"]["off ends"], 0, 1e-9, 1e-6))
    boost = "VIN in 0 24\nL1 in sw 6.94u\nS1 sw 0 g 0 sw\nD1 sw out dd\nC1 out e 2.68u\nResr e 0 4.14m\nRL out 0 16\nVG g 0 PULSE(0 5 0 10n 10n 200n 1u)\n.model sw SW(RON=0.0572 ROFF=1meg VT=2.5 VH=0.5)\n.model dd D(IS=529p N=1.678 RS=611m CJO=1.23p VJ=0.7 M=0.4 TT=7.87n)\n.end\n"
    low = "VIN in 0 5\nL1 in sw 22.9u\nS1 sw 0 g 0 sw\nD1 sw out dd\nC1 out e 551u\nResr e 0 3.23m\nRL out 0 3.6\nVG g 0 PULSE(0 5 0 10n 10n 11.79u 20u)\n.model sw SW(RON=0.00525 ROFF=1meg VT=2.5 VH=0)\n.model dd D(IS=1.24u N=1.002 RS=14.1m CJO=225p VJ=0.4 M=0.45)\n.end\n"
    # Something that only happens for a moment: a comparator at the top of a sine, and a peak detector with a gain of 10,000 that needs a microsecond to fill up again
    facts, _, _, _, t = solve(program, "V1 a 0 SIN(0 1 10k)\nB1 b 0 V=if(V(a)>0.999,5,0)\nR1 b 0 1k\n.end\n", "time 2m\nwatch V(b)\n")
    ms += t
    pairs.append(("the top of a sine", facts["again", "V(b)"]["average"], facts["again", "V(b)"]["off average"], 5 * (0.5 - math.asin(0.999) / math.pi), 0, 1e-2))
    facts, _, _, _, t = solve(program, "V1 in 0 SIN(0 3 10k)\nB1 x 0 V=limit(10000*(V(in)-V(out)),-12,12)\nR1 x y 100\nD1 y out dd\nC1 out 0 58.5n\nR2 out 0 910k\n.model dd D(IS=3.15n N=1.552 RS=0.483 CJO=2.11p VJ=0.7 M=0.4 TT=39.9n)\n.end\n", "time 0.7m\nwatch V(out)\n")
    ms += t
    pairs.append(("a peak detector", facts["again", "V(out)"]["ripple"], facts["again", "V(out)"]["off ripple"], 5.82272e-3, 1e-8, 1e-2))
    for text, q, what, known in ((boost, "time 12u\nwatch I(L1)\n", ("I(L1)", "highest"), 5.08204), (low, "time 50u\nwatch V(out)\n", ("V(out)", "lowest"), 3.90863)):
        facts, _, _, _, t = solve(program, text, q)
        ms += t
        pairs.append((f"{what[1]} {what[0]}", facts["time", what[0]][what[1]], facts["time", what[0]]["off " + what[1]], known, 1e-4, 1e-3))
    facts, _, _, _, t = solve(program, "V1 in 0 10\nR1 in a 10k\nC1 a 0 1u\nS1 a b r 0 sw\nR2 b 0 1\nVr r 0 PWL(0 0 1m 3)\n.model sw SW(RON=0.01 ROFF=100MEG VT=1 VH=0)\n.end\n", "time 1m\nwatch I(R2)\n")
    ms += t
    pairs.append(("when a switch closes", facts["time", "I(R2)"]["highest"], facts["time", "I(R2)"]["off highest"], 10 * 100000001 / 100010001 / 1.01, 0, 1e-3))
    flyback = """M1 sw g 0 fet
RL out 0 3.6
VG g0 0 PULSE(0 10 0 20n 20n 2.48u 10u)
CSN sn 0 1.24n
RG g0 g 1.2
K1 L1 L2 0.99
D1 s out dd
VIN in 0 24
L1 in sw 52.2u
RSN sw sn 36
C1 out e 138u
RESR e 0 995u
L2 0 s 208.8u
.model fet VDMOS(VTO=1.47 KP=26.2 RD=10.2m RS=8.32m RG=1.91 CGS=1.48n CGDMAX=376p CGDMIN=27.5p A=0.63 CJO=214p IS=4.22p RB=4.22m RDS=10meg)
.model dd D(IS=30.9f)
.end
"""
    facts, _, _, _, t = solve(program, flyback, "time 70u\nwatch V(out)\nwatch I(L1)\nwatch V(sw)\nwatch W(D1)\n")
    ms += t
    for of, what, known in (("V(out)", "ends", 0.7617143611), ("I(L1)", "lowest", -1.672186357), ("V(sw)", "highest", 239.8489048), ("W(D1)", "highest", 3.693699264)):
        pairs.append((f"flyback, {what} {of}", facts["time", of][what], facts["time", of]["off " + what], known, 1e-7 * abs(known), 1e-3))
    down = "VIN in 0 48\nS1 in sw g 0 sw\nVG g 0 PULSE(0 5 0 10n 10n 1.23u 2u)\nD1 0 sw dd\nL1 sw out 30.2u\nC1 out e 4.27u\nRESR e 0 27.7m\nRL out 0 22\n.model sw SW(RON=14.3m ROFF=10meg VT=2.5 VH=0)\n.model dd D(IS=8.45u N=1.09 RS=46.1m CJO=382p VJ=0.4 M=0.45)\n.end\n"
    facts, _, _, _, t = solve(program, down, "repeats after 14u\nwatch W(S1)\nwatch W(D1)\n")
    ms += t
    for of, known in (("W(S1)", 9172.12), ("W(D1)", 29497.7)): pairs.append((f"into a diode, {of}", facts["time", of]["highest"], facts["time", of]["off highest"], known, 2e-6 * known, 1e-3))
    across = "VIN in 0 48\nL1 in sw 1.06m\nL2 0 s 265u\nK1 L1 L2 0.995\nS1 sw 0 g 0 sw\nVG g 0 PULSE(0 5 0 10n 10n 25.99u 50u)\nRSN sw sn 160\nCSN sn 0 500p\nD1 s out dd\nC1 out e 160u\nRESR e 0 14.2m\nRL out 0 30\n.model sw VSWITCH(RON=70.1m ROFF=1meg VON=3 VOFF=2)\n.model dd D(IS=840f)\n.end\n"
    facts, _, _, _, t = solve(program, across, "repeats after 1.25m\nwatch V(out)\nwatch I(L1)\nwatch V(sw)\n")
    ms += t
    for fact, of, what, known in (("again", "V(out)", "average", 25.01434192), ("again", "I(L1)", "average", 0.4551128423), ("time", "V(sw)", "highest", 245.0387)):
        pairs.append((f"two coils, {what} {of}", facts[fact, of][what], facts[fact, of]["off " + what], known, 1e-5 * known, 1e-3))
    low = "CSN sn 0 887p\nRL out 0 24\nVG g 0 PULSE(0 5 0 10n 10n 8.39u 20u)\nL2 0 s 2.9375u\nK1 L1 L2 0.98\nRESR e 0 5.5m\nVIN in 0 5\nRSN sw sn 110\nL1 in sw 47u\nC1 out e 81.8u\nD1 s out dd\nS1 sw 0 g 0 sw\n.model sw SW(RON=17.5m ROFF=1meg VT=2.5 VH=0.5)\n.model dd D(IS=437p)\n.end\n"
    facts, _, _, _, t = solve(program, low, "repeats after 500u\nwatch V(sw)\n")  # a coil has no volts on average
    ms += t
    pairs.append(("two coils, V(sw) on average", facts["again", "V(sw)"]["average"], facts["again", "V(sw)"]["off average"], 5, 0, 1e-3))
    # A rectifier whose diode begins to conduct between two points of a step: its supply never gets amps back
    facts, _, _, _, t = solve(program, "R1 p a 1.2\nD1 a out dd\nC1 out 0 735u\nRL out 0 200\nV1 p 0 SIN(0 325 60)\n.model dd D(IS=52.5f)\n.meas tran most max V(out) from=38m to=146m\n.meas tran then find V(out) at=130m\n.end\n", "time 0.2\nwatch V(out)\nwatch I(V1)\nwatch W(D1)\n")
    ms += t
    if facts["time", "I(V1)"]["highest"] > 5e-3 or facts["time", "W(D1)"]["lowest"] < -5e-3: wrong.append("a diode that begins to conduct: amps that flow back")
    large = """VIN in 0 12
L1 in sw 97n
S1 sw 0 g 0 sw
VG g 0 PULSE(0 5 0 5n 5n 170n 500n)
D1 sw out dd
C1 out e 1000u
RESR e 0 10.5m
RL out 0 5.1
.model sw VSWITCH(RON=18.3m ROFF=1meg VON=3 VOFF=2)
.model dd D(IS=599p N=1.937 RS=44.5m CJO=1.83p VJ=0.7 M=0.4 TT=4.52n)
.end
"""
    facts, _, _, _, t = solve(program, large, "time 2u\nwatch V(out)\nwatch I(L1)\n", "--certain", "0.001")
    ms += t
    for what, known, unsure in (("highest", 11.48110581, 1e-7), ("lowest", 9.125837, 2e-5)): pairs.append((f"large and small, {what}", facts["time", "V(out)"][what], facts["time", "V(out)"]["off " + what], known, unsure, 1e-3))
    if max(facts["time", "V(out)"]["off highest"], facts["time", "V(out)"]["off lowest"]) > 2e-4: wrong.append("a large capacitor: it gets no more exact than its last digit")
    relay = "L1 vcc d 29.3m\nVCC vcc 0 24\nV1 g 0 PULSE(0 5 0 100n 100n 5m 10m)\nS1 d 0 g 0 sw\nD1 d vcc dd\n.model sw SW(RON=0.1 ROFF=10meg VT=2.5 VH=0.5)\n.model dd D(IS=18.7n N=1.736 RS=75.3m CJO=23.4p TT=1.22u)\n.end\n"
    facts, _, _, _, t = solve(program, relay, "time 12m\nwatch V(d)\n", "--certain", "0.01")
    ms += t
    if facts["time", "V(d)"]["off highest"] > 1e-3: wrong.append("a relay coil: what comes after an edge isn't like what came before")
    good, worst, limit, ms, said = verdict(pairs, ms)
    return good and not wrong, worst, limit, ms, "; ".join(wrong) or said


def sharp_things(program):
    """A resonance that is narrower than any sweep looks: its top and where that is, and no swing that grows beside it. And a line with a capacitor at its end, by the formula of a ramp into a resistor and a capacitor: what comes
    out of a line is as smooth as what went in"""
    L, C, C0 = 0.01, 1 / (0.01 * (2 * math.pi * 8e6) ** 2), 5e-12
    def out(f):
        w = 2 * math.pi * f
        return abs(50 / (50 + 1 / (1 / (20 + 1j * (w * L - 1 / (w * C))) + 1j * w * C0)))
    low, high = 8e6 * (1 - 3e-4), 8e6 * (1 + 3e-4)
    for _ in range(200):
        a, b = low + 0.382 * (high - low), low + 0.618 * (high - low)
        low, high = (a, high) if out(b) > out(a) else (low, b)
    facts, _, said, _, ms = solve(program, f"V1 a 0 AC 1\nRm a b 20\nLm b c {L}\nCm c out {C:.15g}\nC0 a out {C0}\nR1 out 0 50\n.ac dec 20 1meg 100meg\n.meas ac top max vm(out)\n.end\n", "stable\nwatch V(out)\n")
    pairs = [("top", facts["meas", "top"]["is"], facts["meas", "top"]["off"], out(low), 0, 1e-5), ("top, watched", facts["peak", "V(out)"]["size"], facts["peak", "V(out)"]["off size"], out(low), 0, 1e-5), ("where", facts["peak", "V(out)"]["at"], 20, low, 0, 1e-5),
             ("dies out in", facts["stable", ""]["seconds"], 1e-6, 2 * L / 70, 0, 1e-2)]
    wrong = ["a swing that grows"] if "grows" in said else []
    z, load, farads, top, rise = 120, 390, 10e-12, 3.3, 3e-9
    tau, part = farads * z * load / (z + load), load / (z + load)
    def end(t):
        if t <= 0: return 0
        ramp = lambda t: (t - tau * (1 - math.exp(-t / tau))) / rise if t > 0 else 0
        return top * part * (ramp(t) - ramp(t - rise))
    went_in = lambda t: top / 2 * min(max(t / rise, 0), 1)
    at = {"inside": 21.5e-9, "behind": 23.4e-9, "later": 26e-9}
    meas = "".join(f".meas tran {n} find V(b) at={t}\n.meas tran {n}2 find V(a) at={t + 10e-9}\n" for n, t in at.items())
    facts, _, _, _, t = solve(program, f"V1 in 0 PULSE(0 {top} 10n {rise} 3n 100n 1u)\nR1 in a {z}\nT1 a 0 b 0 Z0={z} TD=10n\nR2 b 0 {load}\nC1 b 0 10p\n.tran 10p 60n\n{meas}.end\n", "", "--certain", "0.01")
    for n, when in at.items():
        pairs += [(f"{n}, at the end of the line", facts["meas", n]["is"], facts["meas", n]["off"], end(when - 20e-9), 0, 1e-4), (f"{n}, back at its beginning", facts["meas", n + "2"]["is"], facts["meas", n + "2"]["off"], went_in(when) + end(when - 20e-9) - went_in(when - 20e-9), 0, 1e-4)]
    good, worst, limit, ms, said = verdict(pairs, ms + t)
    return good and not wrong, worst, limit, ms, "; ".join(wrong) or said


def asked_twice(program):
    """The same thing asked in two ways has one answer: amps under two names, rest and the beginning of a run, a source that moves and is varied. A regulator's ground is where the circuit has joined it, whatever that pin is called.
    A latch in the middle, where nothing stays, is named. A MOSFET that goes out softly is still fully on. And what watts at rest can be off"""
    wrong, pairs, ms = [], [], 0
    mos = "Vd v 0 12\nRd v d 2\nVg g 0 10\nM1 d g 0 mm\n.model mm VDMOS(VTO=1.5 KP=5 KSUBTHRES=0.03)\n.end\n"
    on = root(lambda v: 5 * (8.5 - v / 2) * v - (12 - v) / 2, 0, 8.5)
    facts, every, _, _, t = solve(program, mos, "rest\nwatch V(d)\nwatch Id(M1)\npart M1 amps 3\n", ok=None)
    ms += t
    limit = next(f for f in every if f["fact"] == "limit")
    pairs += [("fully on", facts["rest", "V(d)"]["volts"], facts["rest", "V(d)"]["off"], on, 1e-9, 1e-5), ("amps, watched", facts["rest", "Id(M1)"]["amps"], facts["rest", "Id(M1)"]["off"], (12 - on) / 2, 1e-9, 1e-5), ("amps, as a limit", limit["amps"] if "amps" in limit else limit["is"], limit["off"], (12 - on) / 2, 1e-9, 1e-4)]
    _, every, _, _, t = solve(program, "V1 a 0 PULSE(0 5 0 1m 1m 1 2)\nR1 a b 1k\nR2 b 0 1k\n.end\n", "time 10m\nlimit V(b) below 2.8\nvary V1 4.5 to 5.5\n", ok=None)
    ms += t
    far = [f for f in every if f["fact"] == "worst"]
    for name, key, known in (("varied, lowest", "lowest", 2.25), ("varied, highest", "highest", 2.75)): pairs.append((name, next((f[key] for f in far if key in f), None), 1e-3, known, 0, 1e-3))
    facts, _, _, _, t = solve(program, "X1 out g reg\nR1 g 0 100\nR2 out 0 1k\n.subckt reg out gnd\nV1 out gnd 3.3\n.ends\n.end\n", "rest\nwatch V(out)\n")
    pairs.append(("a pin called gnd", facts["rest", "V(out)"]["volts"], facts["rest", "V(out)"]["off"], 3, 0, 1e-6))
    latch = "V1 v 0 5\nR1 v a 10k\nR2 v b 10k\nM1 a b 0 0 mm\nM2 b a 0 0 mm\n.model mm NMOS(VTO=1 KP=1m)\n.end\n"
    facts, every, said, _, t = solve(program, latch, "rest\ntime 1u\nstable\nwatch V(a)\n", ok=None)
    middle = root(lambda v: (5 - v) / 1e4 - 0.5e-3 * (v - 1) ** 2, 1, 5)
    pairs += [("a latch at rest", facts["rest", "V(a)"]["volts"], facts["rest", "V(a)"]["off"], middle, 1e-8, 1e-5), ("where its run begins", facts["time", "V(a)"]["lowest"], facts["time", "V(a)"]["off lowest"], middle, 1e-8, 1e-3)]
    if "nothing stays" not in said or not any(f["fact"] == "grows" for f in every): wrong.append("a latch in the middle")
    facts, _, _, _, t = solve(program, "V1 a 0 12\nR1 a 0 100\n.end\n", "rest\nlimit W(R1) below 2\n", "--threads", "1")
    pairs.append(("watts at rest", facts["limit", "W(R1)"]["watts"], min(facts["limit", "W(R1)"]["off"], 1e-3), 1.44, 0, 1e-4))
    good, worst, limit, ms, said = verdict(pairs, ms)
    return good and not wrong, worst, limit, ms, "; ".join(wrong) or said


def tips_over(program):
    """Conditions in sums. A switch that charges a capacitor while it is below 6 V, and nothing else to hold it: the only solution is on that edge. A clock whose two conditions send each other round: it has no point of rest at all,
    and may never be balanced on its edge. And an op-amp out of limiters with a gain of a million"""
    facts, _, _, _, ms = solve(program, "Vin in 0 12\nS1 in top on 0 sw\n.model sw VSWITCH(RON=10 ROFF=1e9 VON=1 VOFF=0)\nE1 on 0 VALUE={IF(V(top)>6,0,5)}\nResr top c 2\nC1 c 0 1u\nI1 top 0 1m\n.tran 1u 100u uic\n"
        ".meas tran late find v(top) at=90u\n.meas tran there when v(top)=5.99 rise=1\n.meas tran amps avg i(vin) from=50u to=90u\n.end\n")
    get = lambda name: (facts["meas", name]["is"], facts["meas", name]["off"])
    there = -12e-6 * math.log(1 - (5.99 - 11.99 / 6) * 1.2 / 11.99)  # 10 and 2 ohms in a row, less what 1 mA takes off
    pairs = [("on its edge", *get("late"), 6, 0, 1e-4), ("when it gets there", *get("there"), there, 0, 1e-4), ("amps on its edge", *get("amps"), -1e-3, 0, 1e-3)]
    facts, _, said, _, took = solve(program, "E1 o 0 VALUE={IF(V(c)>V(th),0,5)}\nE2 t 0 VALUE={IF(V(o)>2.5,3.3,1.7)}\nRt t th 100\nCt th 0 1p\nR1 o c 10k\nC1 c 0 1n\n.tran 1u 400u\n"
        ".meas tran ten trig v(c) val=2.5 rise=10 targ v(c) val=2.5 rise=20\n.end\n")
    ten = 1e-4 * (math.log(3.3 / 1.7) * 2)
    pairs.append(("ten beats of a clock", *get("ten"), ten, 1e-4 * ten, 1e-3))  # (its limit comes 0.1 ns late)
    if "no point of rest" not in said: return False, None, None, ms, "it doesn't say that the clock has no point of rest"
    amp = "V1 in 0 3\nVcc vcc 0 15\nVee vee 0 -15\n.subckt amp p n vcc vee out\nG1 0 a VALUE={LIMIT(1e-3*V(p,n),-1e-5,1e-5)}\nRa a 0 1g\nCa a 0 10p\nE1 b 0 VALUE={LIMIT(V(a),V(vee)+1,V(vcc)-1)}\nRo b out 50\n" \
        "G2 0 a VALUE={IF(V(a)>V(vcc)-1,V(vcc)-1-V(a),0)+IF(V(a)<V(vee)+1,V(vee)+1-V(a),0)}\n.ends\nX1 in o1 vcc vee o1 amp\nR1 o1 0 2k\nX2 in 0 vcc vee o2 amp\nR2 o2 0 2k\n.meas op one param='v(o1)'\n.meas op two param='v(o2)'\n.op\n.end\n"
    facts, _, _, _, more = solve(program, amp)
    pairs += [("a follower", *get("one"), 3, 0, 1e-5), ("an output at its end", *get("two"), 14 * 2000 / 2050, 0, 1e-5)]
    return verdict(pairs, ms + took + more)


def under_the_gate(program):
    """What a gate has against the bulk of a MOSFET that is off: the oxide in a row with the layer that it pushes empty, which gets deeper with the volts. Makers build the falling feedback of a power MOSFET with it"""
    cox, nsub, vt, area = 3.9 * 8.854214871e-12 / 7e-8, 2.8e16, K * 300.15 / Q0, 1.2 * 0.4e-6
    gamma, phi = math.sqrt(2 * 11.7 * 8.854214871e-12 * Q0 * nsub * 1e6) / cox, 2 * vt * math.log(nsub / 1.45e10)
    pairs, ms = [], 0
    for volts in (0.5, 5, 25):  # the bulk against gate, source and drain: it is an n-channel, so that is a diode in reverse
        facts, _, _, _, took = solve(program, f"Vb 0 b DC {volts} AC 1\nM1 0 0 0 b mm W=1.2 L=0.4u\n.model mm NMOS(LEVEL=1 TOX=7e-8 NSUB={nsub:g} VTO=1 IS=0 GAMMA={gamma:.12g} PHI={phi:.12g})\nVg g 0 0\nRg g 0 1k\n.ac lin 1 1meg 1.000001meg\n.meas ac it find i(vb) at=1meg\n.end\n")
        past = volts - (1.0 - gamma * math.sqrt(phi) - phi)
        pairs.append((f"{volts} V", facts["meas", "it"]["is"], facts["meas", "it"]["off"], 2 * math.pi * 1e6 * cox * area * gamma / 2 / math.sqrt(gamma ** 2 / 4 + past), 0, 1e-4))
        ms += took
    return verdict(pairs, ms)


def last_digits(program):
    """0.4 uA at 400 V behind a resistor of next to nothing: the amps are the difference of two numbers that have their first nine to twelve digits in common. Each answer is there, and says how little is left of it"""
    pairs, ms = [], 0
    for ohms in ("1m", "10u", "1u"):
        facts, _, _, _, took = solve(program, f"V1 a 0 400\nR1 a b {ohms}\nR2 b 0 1g\nD1 0 b dd\n.model dd D(IS=1n)\n.meas op it param='-i(v1)'\n.op\n.end\n")
        f = facts["meas", "it"]
        pairs.append((f"behind {ohms}", f["is"], f["off"], 400 / 1e9 + 1e-9 + 400e-12, 0, {"1m": 1e-3, "10u": 0.1, "1u": 1}[ohms]))
        if f["off"] < {"1m": 1e-11, "10u": 1e-9, "1u": 1e-8}[ohms]: return False, None, None, ms, f"behind {ohms} it says that it is off by at most {f['off']}, and rounding alone does more"
        ms += took
    return verdict(pairs, ms)


def what_first(program):
    """What to change first. A divider with a limit on its volts and one on the amps it takes, and a filter for which one value isn't enough: each advice is a circuit whose answer is known by formula"""
    wrong, pairs, ms = [], [], 0
    def advice(netlist, question, which, code=3):
        nonlocal ms
        _, every, _, _, took = solve(program, netlist, question, "--why", which, ok=(code,))
        ms += took
        return [([(p["part"], p["to"]) for p in f["parts"]], f["gives"], f.get("verdict"), f.get("breaks", "")) for f in every if f["fact"] == "change"]
    net = "V1 in 0 12\nR1 in out 10k\nR2 out 0 10k\nC1 out 0 1u\n.end\n"
    said = advice(net, "limit V(out) above 6.5\nlimit I(V1) above -0.65m\n", "worst")
    if [x[0] for x in said] != [[("R2", 12e3)], [("R1", 8.2e3)]]: wrong.append(f"the divider: {said}")
    else:
        pairs += [("R2 larger", said[0][1], 1e-5, 12 * 12 / 22, 0, 1e-5), ("R1 smaller", said[1][1], 1e-5, 12 * 10 / 18.2, 0, 1e-5)]
        if said[0][2:] != ("kept", "") or said[1][2:] != ("kept", "I(V1)"): wrong.append("what each change keeps and breaks")
    said = advice(net, "limit V(out) above 6.545454545\n", "worst")  # where 12k brings it exactly
    if not any(x[0] == [("R2", 12e3)] and x[2] == "can't tell" for x in said): wrong.append(f"a verdict within its own error: {said}")
    size = lambda r, c: 1 / math.hypot(1, 2e3 * math.pi * r * c)
    net = "V1 in 0 0 AC 1\nR1 in out 1k\nC1 out 0 100n\nL1 out end 1u\nR2 end 0 1g\n.ac dec 10 100 10k\n.meas ac left find vm(out) at=1k\n.end\n"
    said = advice(net, "limit left below 0.77\n", "left")
    if not said or sorted(said[0][0]) != [("C1", 1.2e-7), ("R1", 1.2e3)]: wrong.append(f"the filter: {said[:2]}")
    else:
        pairs += [("both together", said[0][1], 1e-5, size(1.2e3, 1.2e-7), 1e-6, 1e-5), ("one of them", said[1][1], 1e-5, size(1.2e3, 1e-7), 1e-6, 1e-5)]
        if said[0][2] != "kept" or said[1][2] != "broken" or any(p[0] in ("L1", "R2") for x in said for p in x[0]): wrong.append("the filter: a part that does nothing, or a wrong verdict")
    _, _, text, code, _ = solve(program, net, "", "--why", "lift", ok=None)
    if code != 1 or "left" not in text: wrong.append("a name that nobody asked for")
    good, worst, limit, ms, said = verdict(pairs, ms) if pairs else (False, None, None, ms, "")
    return good and not wrong, worst, limit, ms, "; ".join(wrong) or said


def drawn(program):
    """The page with curves. Each column of a capacitor that charges holds what the formula has there, a spike of 10 ns in a run of 1 ms isn't lost, and size and angle of two filters in a row go on past 90 degrees"""
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        net, ask, page = (pathlib.Path(folder) / n for n in ("net.cir", "ask.txt", "page.html"))
        def curves(circuit, question):
            net.write_text("* made by the exam\n" + circuit); ask.write_text(question)
            run(program, net, ask, "--picture", page, ok=(0, 3))
            text = page.read_text()
            if re.search(r"https?://(?!www\.w3\.org/2000/svg)", text): raise RuntimeError("the page asks for something from the web")
            return json.loads(text.split('<script type="application/json" id="answer">')[1].split("</script>")[0])
        began = time.perf_counter()
        a = curves("V1 in 0 5\nR1 in out 1k\nC1 out 0 100n IC=0\nV2 s 0 PULSE(0 3 500u 1n 1n 10n)\nR2 s 0 1k\n.tran 1u 1m uic\n.end\n", "watch V(out)\nwatch V(s)\nlimit V(out) below 4\n")
        b = curves("V1 in 0 0 AC 1\nR1 in a 1k\nC1 a 0 100n\nE1 b 0 a 0 1\nR2 b out 1k\nC2 out 0 100n\n.ac dec 20 10 1meg\n.end\n", "watch V(out)\n")
        ms = 1e3 * (time.perf_counter() - began)
    time_ = {c["of"]: c["views"][0] for c in a["curves"]["time"]}
    v, n = time_["V(out)"], len(time_["V(out)"]["low"])
    volts = lambda t: 5 * -math.expm1(-t / 1e-4)
    worst = max(max(abs(v["low"][k] - volts(k * 1e-3 / n)), abs(v["high"][k] - volts((k + 1) * 1e-3 / n))) / 5 for k in range(n))
    spike = max(time_["V(s)"]["high"])
    h = b["curves"]["hertz"][0]
    for f, db, degrees in zip(h["at"], h["db"], h["degrees"]):
        angle = math.atan(2 * math.pi * f * 1e-4)
        worst = max(worst, abs(db - 40 * math.log10(math.cos(angle))) / 40, abs(degrees + 2 * math.degrees(angle)) / 180)
    if abs(spike - 3) > 1e-3: return False, None, None, ms, f"the spike of 3 V is {spike} V high"
    if not any(f["fact"] == "limit" and f["verdict"] == "broken" for f in a["facts"]): return False, None, None, ms, "the verdict isn't in the page"
    return worst < 2e-4, worst, 2e-4, ms, f"{2 * n + 2 * len(h['at'])} points"


def says_itself(program):
    """Text and JSON hold the same, --check solves nothing and has the question in words, and it ends with what it should"""
    wrong = []
    net = "V1 in 0 12\nR1 in out 1k\nR2 out 0 1k\nC1 out 0 1u\n.end\n"
    facts, every, said, code, _ = solve(program, net, "limit V(out) 5.9 to 6.1\nwatch I(R1)\n")
    if code != 0 or facts["limit", "V(out)"]["verdict"] != "kept": wrong.append("a limit that is kept")
    if abs(facts["rest", "I(R1)"]["amps"] - 6e-3) > 1e-8: wrong.append("I(R1)")
    for f in every:
        if f["fact"] in ("rest", "limit") and not any(line.startswith(f["fact"]) and str(f.get("of", f.get("from"))) in line for line in said.splitlines()): wrong.append(f"{f['fact']} isn't in the text")
    _, _, _, code, _ = solve(program, net, "limit V(out) above 6.5\n", ok=None)
    if code != 3: wrong.append(f"a broken limit ends with {code}")
    for value, ends, verdict_ in (("5.9", 0, "accepted"), ("6.1", 3, "broken")):  # looked at and found good: as long as it gets no worse than that
        facts, _, said, code, _ = solve(program, net, f"limit V(out) above 6.5\naccept V(out) volts {value} because it is a test\n", ok=None)
        if code != ends or facts["limit", "V(out)"]["verdict"] != verdict_ or (ends == 0) != ("it is a test" in said): wrong.append(f"accepted as {value} V: {facts['limit', 'V(out)']['verdict']}, ends with {code}")
    checked, _, said, code, ms = solve(program, net, "time 1m from nothing\nwatch V(out)\n", "--check")
    if code != 0 or "12 V" not in said or any(k[0] in ("rest", "time") for k in checked): wrong.append("--check")
    _, _, said, code, _ = solve(program, net, "wach V(out)\n", ok=None)
    if code != 1 or "watch" not in said: wrong.append("a word of the question that isn't there")
    _, _, said, code, _ = solve(program, net, "watch V(oui)\n", ok=None)
    if code != 1 or "out" not in said: wrong.append("a node that isn't there")
    p = run(program, FILES / "01_divider.cir", "--certan", "1", ok=None)
    if p.returncode != 2 or "--certain" not in p.stderr: wrong.append("an option that isn't there")
    return not wrong, None, None, ms, "; ".join(wrong) or "limits, JSON, --check, and what it ends with"


# ---- the makers' own models: their files aren't ours, so each is fetched from its maker, and used only if it is byte for byte the one we know
def model_file(bench):
    """The name that the netlist includes it as, and what is in it"""
    address, inside, sha, used = MODELS[bench]
    path = STORE / "models" / address.rsplit("/", 1)[1]
    if not path.exists(): download(address, path, 600)  # with --offline the case is left out here
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != sha: raise RuntimeError(f"{path} isn't the file we know")
    return used, data if inside == "-" else zipfile.ZipFile(io.BytesIO(data)).read(inside)


def with_model(program, bench, netlist, question="", *options):
    """A netlist of ours beside the maker's file that it includes, solved"""
    used, data = model_file(bench)
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        folder = pathlib.Path(folder)
        (folder / used).write_bytes(data)
        (folder / "bench.cir").write_text(netlist)
        try: return solve(program, folder / "bench.cir", question, *options)
        except RuntimeError as e: raise RuntimeError(f"{bench}: {e}") from None


def makers(*kinds):
    """All benches whose name begins with one of these: every known value within 1%, and no further off than it says. And an old op-amp asked for more digits than any run through it can give: the best that there is, not nothing"""
    benches = [b for b in MODELS if b.split("_")[0] in kinds]
    def judge(program):
        for bench in benches: model_file(bench)  # all of them are here before the first is solved
        pairs, ms = [], 0
        for bench in benches:
            facts, _, _, _, took = with_model(program, bench, (FILES / "models" / f"{bench}.cir").read_text())
            ms += took
            for name, (value, unsure) in MODELS_KNOWN.get(bench, {}).items():
                f = facts.get(("meas", name), {})
                pairs.append((f"{bench} {name}", f.get("is"), f.get("off"), value, unsure, 0.01))
        if "op" in kinds: ms += with_model(program, "op_lm741", (FILES / "models" / "op_lm741.cir").read_text(), "", "--certain", "0.005")[4]
        good, worst, limit, ms, said = verdict(pairs, ms)
        return good, worst, limit, ms, f"{len(benches)} models, {len(pairs)} values" + ("" if good else f"; {said}")
    return judge


FOLLOWERS = {  # as the maker's datasheet has it: what it is called, volts of each supply, its load, its unity gain bandwidth, and the degrees that are left
    "op_tlv9002": ("TLV9002", 2.5, "10k", "10p", 1e6, 78), "op_opa340": ("OPAx340", 2.5, "10k", "10p", 5.5e6, None), "op_lm358": ("LMX58_LM2904", 15, "2k", "30p", 0.7e6, None),
    "op_tl072": ("TL072", 15, "10k", "100p", 3e6, None), "op_opa2134": ("OPAx134", 15, "2k", "10p", 8e6, None)}


def margins(program):
    """Each amplifier as a follower, its loop opened: it has a gain of 1 at its bandwidth, within 10%, and the TLV9002 has its degrees left there, within 5"""
    for bench in FOLLOWERS: model_file(bench)
    pairs, ms = [], 0
    for bench, (name, volts, ohms, farads, hertz, degrees) in FOLLOWERS.items():
        netlist = f'* {name} as a follower\n.include "{MODELS[bench][3]}"\nVp vp 0 {volts}\nVn vn 0 {-volts}\nVin in 0 0\nX1 in fb vp vn o {name}\nVl o fb 0\nRl o 0 {ohms}\nCl o 0 {farads}\n.end\n'
        _, every, _, _, took = with_model(program, bench, netlist, "loop Vl 10 to 100meg\n")
        ms += took
        loop = next((f for f in every if f["fact"] == "loop" and "degrees left" in f), {})
        pairs.append((f"{name} hertz", loop.get("hertz"), loop.get("off hertz"), hertz, 0.1 * hertz, 0.1))  # what the datasheet is unsure of is the limit
        if degrees: pairs.append((f"{name} degrees", loop.get("degrees left"), loop.get("off degrees"), degrees, 5, 5 / degrees))
    return verdict(pairs, ms)


MODEL_CASES = {"makers' diodes and Zeners": makers("d", "z", "tvs", "led"), "makers' MOSFETs, JFETs and an IGBT": makers("m", "j", "igbt"), "makers' transistors and optocouplers": makers("q", "opto", "drvopto"),
               "makers' op-amps and comparators": makers("op", "cmp"), "makers' regulators, references and drivers": makers("reg", "ref", "drv"), "the margins of makers' op-amps": margins}


CASES = {NAMES[file]: netlist_of_known(file) for file in KNOWN} | {
    "ten mistakes in netlists": mistakes, "words that it doesn't know, circuits": refused, "a ringing after a hundred swings": ringing, "junctions by their equations": junctions, "what turns into heat": heat, "what a junction holds": stored, "a switch that swings by itself": swings_itself, "more certain when asked": more_certain,
    "a filter that rings": over_hertz, "what repeats, and what hasn't settled": again_and_again, "noise of parts": hisses, "is it stable, and by how much": holds_still, "a thousand variants": thousand, "which values give what I want": turned_round, "what to change first in a circuit": what_first, "what a part can take": can_take, "converters as they switch": as_it_switches, "models as their makers write them": as_makers_write, "netlists as other programs write them": others_write, "where nothing is stored, and how a run begins": nothing_stored, "what switches, and what it loses": switched, "what is sharp, and what a line brings": sharp_things, "the same thing asked twice": asked_twice, "conditions that tip over": tips_over, "what is left in the last digits": last_digits, "a gate against the bulk below it": under_the_gate, "parts from their datasheets": from_datasheets, "a board and measured parts in a circuit": from_files, "the curves of a circuit": drawn, "its own words, circuits": says_itself}
FAULTS = [
    ("says that it is never off", (("std::abs(o.v - p.v) + o.unsure + least +", "0 *"),), ["a slow bus"]),
    ("trusts the curve where it has a kink", (("std::abs(o.v - p.v) + o.unsure + least +", "1e-4 * std::abs(o.v - p.v) +"),), ["a surge and its diode"]),
    ("steps over the edges of a source", (("            const double end = corner > r.to - 1e-9 * span - 1e-12 * r.to ? r.to : corner;", "            const double end = r.to;"),), ["the curves of a circuit"]),
    ("leaves the points inside a step as they come", (("xs[size_t(s)][size_t(i)] += m[size_t(i)];", ";"),), ["a ringing after a hundred swings"]),
    ("asks how large a charge is, not what it has gained", (("                since = &x; gone", "                since = nullptr; gone"), ("            since = &x; gone.assign(size_t(n), 0.);\n            look(x, t, 1, 0, false); q0 = qv;", "            since = nullptr; gone.assign(size_t(n), 0.);\n            look(x, t, 1, 0, false); q0 = qv;")), ["what switches, and what it loses"]),
    ("takes the end of its first step after an edge for the edge itself", (("twice && more_ < 8", "twice && more_ < 0"),), ["what switches, and what it loses"]),
    ("takes a curve through six points for a diode's knee", (("bool near_enough = true;\n        if (triangles(4 / h)) {", "bool near_enough = true;\n        if (false) {"),), ["what switches, and what it loses"]),
    ("creeps up on the corner of a sum", (("if (good) if (const double c = corner_in(xs, t, h);", "if (false) if (const double c = corner_in(xs, t, h);"), ("const double c = corner_in(xs, t, h); if (c < 0.999", "const double c = 1; if (c < 0.999")), ["what a part can take"]),
    ("goes on after an edge as if there was none", (("            if (flipped || jump || passed) {", "            if (false) {"),), ["what switches, and what it loses"]),
    ("flips a switch too late", (("            if (const double f = first_flip(xs, at, t, h); f < 1) {", "            if (const double f = first_flip(xs, at, t, h); f < 0) {"),), ["a switch that swings by itself"]),
    ("doesn't see volts that jump", (("            const bool jump = off > 1 &&", "            const bool jump = false &&"),), ["what switches, and what it loses"]),
    ("forgets that a junction holds charge", (("    if (c == 0) return S(0);", "    return S(0);"),), ["what a junction holds"]),
    ("forgets that amps through a diode take time to stop", (("held_by(j, s) + j.tt * i", "held_by(j, s)"),), ["what a junction holds"]),
    ("forgets that a diode breaks down", (("    if (j.bv > 0) i = i - ", "    if (false) i = i - "),), ["a surge and its diode"]),
    ("forgets Early", (("(vaf > 0 ? bc / vaf : S(0))", "S(0)"),), ["junctions by their equations"]),
    ("keeps every model at 27 degrees", (("const double own = p.has.count(\"temp\") ? has(\"temp\", celsius) : m &&", "const double own = true ? 27 : m &&"),), ["junctions by their equations"]),
    ("reads past braces in a sum", (("if (c == '{') c = '('; else if (c == '}') c = ')';", "if (c == '{' || c == '}') c = ' ';"),), ["models as their makers write them"]),
    ("gives every gate the same oxide", ((" : cox > 0 ? uo * 1e-4 * cox : 2e-5)", " : 2e-5)"),), ["models as their makers write them"]),
    ("bends every knee alike", (("(nk == 0.5 ? sqrt(square)", "(true ? sqrt(square)"),), ["models as their makers write them"]),
    ("leaves a model as warm as the rest", (("m && m->says(\"t_abs\") ? m->of(\"t_abs\", 27) : celsius + (m ? m->of(\"t_rel_global\", 0) + m->of(\"t_rel_local\", 0) : 0);", "celsius;"),), ["models as their makers write them"]),
    ("asks for more digits than there are", (("const bool rounding = !held && r > 5 && only_rounding(x, 0, d);", "const bool rounding = false;"),), ["what is left in the last digits"]),
    ("keeps quiet about what rounding does", (("m.at_rest(x, w.lost_in_rounding(x));", "m.at_rest(x);"),), ["what is left in the last digits"]),
    ("advises what makes it worse", (("g.limited ? g.room(v) - g.room(now[g.value]) :", "g.limited ? g.room(now[g.value]) - g.room(v) :"),), ["what to change first in a circuit"]),
    ("doesn't see what an advice breaks", (("for (const Goal& o : all) if (o.value != g.value &&", "for (const Goal& o : all) if (false &&"),), ["what to change first in a circuit"]),
    ("never tries two changes together", (("if (g.limited && !g.kept(now[g.value]) && !best.empty()", "if (false && !best.empty()"),), ["what to change first in a circuit"]),
    ("draws only where a column begins", (("low[size_t(k)] = std::min(low[size_t(k)], v); high[size_t(k)] = std::max(high[size_t(k)], v);", "if (high[size_t(k)] < low[size_t(k)]) low[size_t(k)] = high[size_t(k)] = v;"),), ["the curves of a circuit"]),
    ("lets an angle jump from one end to the other", (("degrees[i] -= 360 * std::round((degrees[i] - degrees[i - 1]) / 360);", "degrees[i] = std::abs(degrees[i]);"),), ["the curves of a circuit"]),
    ("solves with what was prepared for another step", (("for (Ready& r : ready) if (r.w == w) {", "for (Ready& r : ready) if (r.w > 0) {"),), ["a ringing after a hundred swings"]),
    ("finds no place on an edge", (("static constexpr double kSteep = 1e-7;", "static constexpr double kSteep = 1;"),), ["conditions that tip over"]),
    ("balances a clock on its edge", (("if (++chain > 50) {", "if (++chain > 0) {"), ("if (r_ == 3 && !held_on && !on_edge) { hold(x, t, true); chain = 0; }", "if (r_ == 3 && !on_edge) to_edge(x, t);")), ["what switches, and what it loses"]),
    ("asks for a point of rest where there is none", (("if (!comes_on(x)) throw;", "throw;"),), ["conditions that tip over"]),
    ("sees too late that a condition tipped over", (("first = std::min(first, when + (at[s] - when) * before[k] / (before[k] - now[k]));", ";"),), ["conditions that tip over"]),
    ("gives a gate the same capacitance at any volts", (("gamma > 0 ? gamma * past / (gamma / 2 + sqrt(gamma * gamma / 4 + past)) : S(0)", "past"),), ["a gate against the bulk below it"]),
    ("takes a p-channel for an n-channel", (("const double s = m.kind == \"nmos\" ? 1 : -1, t = own", "const double s = 1, t = own"),), ["a battery the wrong way round"]),
    ("forgets that two coils feel each other", (("c(amps_at.at(a->name), amps_at.at(b->name), -m); c(amps_at.at(b->name), amps_at.at(a->name), -m);", "(void)m;"),), ["a flyback converter"]),
    ("lets a line answer at once", (("const double when = t - l.delay;", "const double when = t - 0.5 * l.delay;"),), ["a line that reflects"]),
    ("lets small signals come out without their phase", (("a[k] = C(gv[k], omega * cv[k]);", "a[k] = C(gv[k] + omega * cv[k], 0);"),), ["two filters"]),
    ("looks for a peak only where it solved", (("for (int i = 0; i < 45 && r - l > 1e-9; i++) { const double c", "for (int i = 0; i < 0; i++) { const double c"),), ["a filter that rings"]),
    ("forgets that amps through a junction hiss", (("out[2] = 2 * kCharge * std::abs(amps[2] - amps[1]);", "out[2] = 0;"),), ["noise of parts"]),
    ("lets every resistor hiss at twice its temperature", (("4 * parts::kBoltzmann * kelvin / w.ohms * way(w.a, w.b)", "8 * parts::kBoltzmann * kelvin / w.ohms * way(w.a, w.b)"),), ["noise of parts"]),
    ("looks at no more frequencies where it rings", (("if (wrong > certain * rough * h / (b - a) && deep < 30)", "if (false && deep < 30)"),), ["noise of parts"]),
    ("turns the determinant the wrong way round", ((", grow = (std::round(many) - turned / 1.57079632679489661923) / 2;", ", grow = (std::round(many) + turned / 1.57079632679489661923) / 2;"),), ["is it stable, and by how much"]),
    ("leaves the half turns of a sharp mode out", (("if ((std::abs(by) > 0.5 || (deep < 3 && grew > 3)) && deep < 45", "if ((std::abs(by) > 0.5 || (deep < 3 && grew > 3)) && deep < 2"),), ["is it stable, and by how much"]),
    ("sees a loop only from one side", (("{ return -1. / (1. - 1. / (2. * (i1 * v2 - v1 * i2) + v1 + i2)); }", "{ return -v1 / (v1 - 1.); }"),), ["is it stable, and by how much"]),
    ("forgets what a crystal loses by itself", (("return 1. / (1. / z - 1. / ohms);", "return z;"),), ["is it stable, and by how much"]),
    ("lets parts that differ alike differ by themselves", (("if (!v.together || made.empty())", "if (true)"),), ["a thousand variants"]),
    ("takes half of every tolerance", (("usual[k] * (1 + part * u)", "usual[k] * (1 + 0.5 * part * u)"),), ["a thousand variants"]),
    ("is surer of a share than it can be", (("< 0.025; }),", "< 0.25; }),"), ("> 0.025; })};", "> 0.25; })};")), ["a thousand variants"]),
    ("tries no corners", (("    run(corner, got);", ""),), ["a thousand variants"]),
    ("forgets the temperature in a variant", (("if (w == \"celsius\" || base.net.params.count(w)) again[w] = v;", "if (w == \"celsius\") continue; if (base.net.params.count(w)) again[w] = v;"),), ["a thousand variants"]),
    ("sells values that no shop has", (("double x = std::round(100 * std::pow(10., double(i) / n)) / 100;", "double x = std::pow(10., double(i) / n);"), ("for (int i = 0; i < 24; i += 24 / n) v.push_back(e24[size_t(i)]);", "for (int i = 0; i < n; i++) v.push_back(std::pow(10., double(i) / n));")), ["which values give what I want"]),
    ("takes the nearest value of each part by itself", (("starts.clear();", "return;"),), ["which values give what I want"]),
    ("forgets what it found once something varies", (("        changed.always = found;\n", ""),), ["which values give what I want"]),
    ("lets a chip be as warm as its watts of that moment", (("gone = -std::expm1(-q);", "gone = 1;"),), ["what a part can take"]),
    ("takes a peak for rms amps", (("l.rms ? \"rms\" : ", ""),), ["what a part can take"]),
    ("looks at a diode from the wrong side", (("add(volts(1, 0), *t.volts, \"volts\");", "add(volts(0, 1), *t.volts, \"volts\");"),), ["what a part can take"]),
    ("forgets how warm it is round a part", (("double t = c.around;", "double t = 25;"),), ["what a part can take"]),
    ("waits for what repeats instead of finding it", (("for (int r_ = 0; r_ < 12; r_++, rounds++) {", "for (int r_ = 0; r_ < 0; r_++, rounds++) {"), ("return miss < 1e-4;", "return true;")), ["converters as they switch"]),
    ("takes a push of one amp for one of a volt", (("const auto a = both_of(node, amps);", "const auto a = v;"),), ["converters as they switch"]),
    ("forgets that a sine isn't done after one period", (("const C far = std::polar(1., omega * period);", "const C far = 1;"),), ["converters as they switch"]),
    ("puts all resistance of a MOSFET at its drain", (("source = (v - vto - over) / i;", "source = 0;"),), ["parts from their datasheets"]),
    ("forgets what a threshold's own amps ask for", (("vto = vth - std::sqrt(2 * ith / kp);", "vto = vth;"),), ["parts from their datasheets"]),
    ("gives an optocoupler one ratio", (("for (const auto& [r, i] : ratio) t += ", "for (const auto& [r, i] : Points{ratio[0]}) t += "),), ["parts from their datasheets"]),
    ("fits the curves with poles that stay where they began", (("for (int round = 0; round < 12; round++) {\n            brings(pole", "for (int round = 0; round < 0; round++) {\n            brings(pole"),), ["a board and measured parts in a circuit"]),
    ("mixes up what goes in and what comes out of two ports", (("(i == 1 ? 2 : i == 2 ? 1 : i) : i] = v;", "i : i] = v;"), ("a_of(x1, j, 1);", "a_of(x1, j, -1);")), ["a board and measured parts in a circuit"]),
    ("forgets half of each pair of poles", (("g(row, x1, -2 * r.real()); g(row, x2, 2 * r.imag());", "g(row, x1, -r.real()); g(row, x2, r.imag());"),), ["a board and measured parts in a circuit"]),
    ("calls everything settled", (("again = moved <= 7.5e-4 * size + avg.off && ripples <= 0.02 * size + pp.off;", "again = true;"),), ["what repeats, and what hasn't settled"]),
    ("counts what goes into charges as heat", (("all += way * amps[f] * (", "all += way * (amps[f] + 0.01) * ("),), ["what turns into heat"]),
    ("counts only the shortest peak of the watts", (("o.what == \"most\" || o.what == \"least\") return t.longest(from, to, o.lasts,", "o.what == \"most\" || o.what == \"least\") return t.longest(from, to, 1e-3 * o.lasts,"),), ["what turns into heat"]),
    ("passes over what it doesn't know in a model", (("std::find(may.begin(), may.end(), n) == may.end() && n != \"t_abs\"", "false && n != \"t_abs\""),), ["ten mistakes in netlists", "words that it doesn't know, circuits"]),
    ("doesn't look for nodes that hang loose", (("        if (loose.empty()) return;", "        return;"),), ["ten mistakes in netlists"]),
    ("says nothing odd", (("facts.add(\"means\").s(\"   Odd: \", \"odd\", o).must().say();", ";"),), ["ten mistakes in netlists"]),
    ("forgets what somebody accepted", (("    Limits limits(facts, solver.q.accepted);", "    Limits limits(facts);"),), ["its own words, circuits"]),
    ("gives a limit that nobody can vouch for as kept", (("room >= off ? \"kept\"", "true ? \"kept\""),), ["what turns into heat"]),
    ("takes the curve between two points for granted", (("std::vector<int> mind = r.mind;", "std::vector<int> mind;"),), ["where nothing is stored, and how a run begins"]),
    ("begins a run with the DC value of its sources", (("(moving || begins_to_move ? s.wave.at(t)", "(moving ? s.wave.at(t)"),), ["where nothing is stored, and how a run begins"]),
    ("doesn't listen to what is said to be off", (("if (!off_ones.empty()) {", "if (false) {"),), ["where nothing is stored, and how a run begins"]),
    ("doesn't know the corners of a sum of time", (("for (const Part& p : net.parts) p.sum.moments(corners);", ""),), ["where nothing is stored, and how a run begins"]),
    ("looks at a sum of time as seldom as at anything", (("if (looks_every > 0) most", "if (false) most"),), ["where nothing is stored, and how a run begins"]),
    ("loses the amps through next to nothing", (("p.sum.node.empty() && std::abs(p.value) < 1e-6; }", "false; }"),), ["where nothing is stored, and how a run begins"]),
    ("forgets the edge of a diode", (("return j.csw > 0 ? q +", "return false ? q +"),), ["netlists as other programs write them"]),
    ("forgets the edge of a drain", (("d->cbd_side = m.of(\"cjsw\", 0) *", "d->cbd_side = 0 *"),), ["netlists as other programs write them"]),
    ("takes 1a for 1", (("if (ends_in_a(text)) more *= 1e-18;", ""),), ["netlists as other programs write them"]),
    ("takes 1a of a model for 1", (("if (!in_amps.count(n)) m.has[n] *= 1e-18;", "if (!in_amps.count(n)) ;"),), ["netlists as other programs write them"]),
    ("forgets what stands behind a sum", (("                    if (more != 1) {", "                    if (false) {"),), ["netlists as other programs write them"]),
    ("forgets that what is etched is narrower than drawn", (("const double narrow = q.of(\"narrow\", 0)", "const double narrow = 0"),), ["netlists as other programs write them"]),
    ("forgets the edge of a plate", ((" + 2 * q.of(\"cjsw\", 0) * (along + wide)", ""),), ["netlists as other programs write them"]),
    ("gives small signals the ohms at rest", (("if (p.ac > 0) swings_as", "if (false) swings_as"),), ["netlists as other programs write them"]),
    ("goes on with pulses after the last one", (("if (t < a[2] || (many > 0 && t >= a[2] + many * a[6])) return a[0];", "if (t < a[2]) return a[0];"),), ["netlists as other programs write them"]),
    ("plays its points only once", (("if (again >= 0 && t > end) t =", "if (false) t ="),), ["netlists as other programs write them"]),
    ("plays its points too early", (("                t -= later;\n", ""),), ["netlists as other programs write them"]),
    ("lets a part lie idle because its amps have two names", (("if (const auto f = wired.find(pin); f != wired.end()) {", "if (const auto f = wired.find(pin); false) {"),), ["the same thing asked twice"]),
    ("lets a MOSFET that goes out softly never be fully on", (("over = over.v > 0 ? over + sub * log(1 + exp(-over / sub)) : sub * log(1 + exp(over / sub));", "over = sub * log(1 + exp(over / sub));"),), ["the same thing asked twice"]),
    ("takes a pin called gnd for ground", (("if (n == \"0\") return -1;\n        if (const auto p = s.pins", "if (n == \"0\" || n == \"gnd\") return -1;\n        if (const auto p = s.pins"),), ["the same thing asked twice"]),
    ("multiplies a source that moves by the volts it is to have", (("const double times = (v == 0 ? 1e-30 : v) / p.wave.top();", "const double times = v;"),), ["the same thing asked twice"]),
    ("doesn't see that nothing stays in the middle of a latch", (("rest * held < 0;", "false;"),), ["the same thing asked twice"]),
    ("pushes a state with what no part of it lets through", (("        v = one_later(v);\n", ""),), ["is it stable, and by how much"]),
    ("says nothing of a state that repeats only until something touches it", (("std::abs(turns[0]) <= kGrows", "std::abs(turns[0]) <= 1e9 * kGrows"),), ["what repeats, and what hasn't settled"]),
    ("looks back an even number of periods to see whether it repeats", (('"avg", of, stop - 4 * period, stop - 3 * period', '"avg", of, stop - 3 * period, stop - 2 * period'), ('"pp", of, stop - 4 * period, stop - 3 * period', '"pp", of, stop - 3 * period, stop - 2 * period')), ["what repeats, and what hasn't settled"]),
    ("gives no answer when its most exact run finds no way through", (("catch (...) { return b; }", "catch (const Whole::Endless&) { return b; }"),), ["makers' op-amps and comparators"]),
    ("looks at a switch as it was before the run", (("w.v[size_t(i)] = p.of->heat(", "w.v[size_t(i)] = whole.heat("),), ["what switches, and what it loses"]),
    ("holds what a part can take for ever against each moment", (("if (l.ever) return period > 0 ? period :", "if (l.ever) return 0; if (l.ever) return period > 0 ? period :"), ("(l.rms || l.ever || (q.repeats", "(l.rms || (q.repeats"),), ["what switches, and what it loses"]),
    ("takes a supply that still comes up for settled", (("most = 1e-5 * std::abs(p.wave.top());", "most = 1e5 * std::abs(p.wave.top());"),), ["what switches, and what it loses"]),
    ("goes on with a switch that turns itself on and off", (("if (!any_condition()) throw", "if (false) throw"),), ["what switches, and what it loses"]),
    ("gives an edge that nobody gave a thousandth of a second", (("const double edge = room > 0 ? std::min(usual, room / (step > 0 ? 1000 : 10000)) : usual;", "const double edge = 1e-3;"),), ["what switches, and what it loses"]),
    ("ends a run in an edge that begins there", (("corner > r.to - 1e-9 * span - 1e-12 * r.to ? r.to : corner;", "corner;"),), ["what switches, and what it loses"]),
    ("takes what rounding does for amps", (("if (off > 1) { rounded(xs[5], w, rough); judge(&rough); }", ""), ("good = near_enough(2);", "good = false;"), ("if (!good && left > 0.5 * least_left)", "if (false)"),), ["what switches, and what it loses"]),
    ("reads a peak from a curve that nobody looked after", (("off = std::max(off, bends / kBends);", ""),), ["where nothing is stored, and how a run begins"]),
    ("sweeps past a resonance", (("const std::vector<double> more = sharp(w, x, h->from, h->to);", "const std::vector<double> more;"),), ["what is sharp, and what a line brings"]),
    ("lets a line bring straight pieces", (("if (f->points == 2) return v[0] + (v[1] - v[0]) * u;", "return v[0] + (v[1] - v[0]) * u;"),), ["what is sharp, and what a line brings"]),
    ("rounds down below zero", (("case Int: return std::trunc(A());", "case Int: return std::floor(A());"),), ["netlists as other programs write them"]),
    ("doesn't look between the points of a step", (("if (!jump && h > 0.02 * most) if (const double f = between(", "if (false) if (const double f = between("),), ["what switches, and what it loses"]),
    ("is sure of a verdict within its own error", (("return std::abs(room(v)) <= off ? \"can't tell\" :", "return false ? \"\" :"),), ["what to change first in a circuit"]),
]


def judge(program, name):
    try: return (CASES | MODEL_CASES)[name](program)
    except (LookupError, StopIteration, ValueError, TypeError) as e: raise RuntimeError(f"the answer lacks something that the case reads: {e!r}") from e

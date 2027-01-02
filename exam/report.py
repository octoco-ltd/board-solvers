#!/usr/bin/env python3
"""The exam for people: every case of one run as a page, and the same in short for the README.

  exam/report.py 53231500608         reads that run of the check on GitHub, writes docs/test-report.md and the numbers in README.md
  exam/report.py --summary FILE ...  prints the tables that exam/run wrote into these files, as GitHub shows them beside a run

No number here is typed by hand, and a case that fails is shown as one.
"""
import concurrent.futures, importlib.machinery, importlib.util, json, pathlib, re, statistics, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPOSITORY = "octoco-ltd/board-solvers"
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "exam"))

# What the cases are compared with, by the names of their lists in exam/run. A case of a list that isn't here ends up under "Other".
KINDS = {
    "`dc`, direct current": [
        ("Strips, rings, bends, vias, slits and pads", "Formulas", ["COPPER"]),
        ("Current in tracks, vias and zones", "Formulas", ["CURRENTS"]),
        ("Small KiCad boards, each with one unusual feature", "Formulas, or a clear error message", ["BOARDS"]),
        ("90 generated boards that an earlier version got wrong", "A reviewer's finite-element solver", ["FOOLED"]),
        ("Three small boards", "A 0.03 mm mesh", ["OURS"]),
        ("All nets of open-hardware boards with 4 to 12 layers", "Copper loss equals input power; KiCad's list of unconnected pins. Two are rejected because KiCad 5 saved them", ["COMPLEX"]),
        ("All tracks, vias and zones of six of those boards", "The same solver at five times the precision", ["BARS"]),
        ("Copper area of each layer", "KiCad's polygons", ["AREAS"]),
        ("Supply to load and back, through several nets and parts", "Circuit laws; five times the precision", ["CIRCUITS", "FOLLOWED"]),
        ("Predicted effect of a layout change", "The same change made in the board file", ["WHY", "PROMISES", "CHANGES"]),
        ("3D views", "Formulas; the voltages in the text output", ["PICTURE", "SLIT", "PICTURES", "ROUND", "BROWSER"]),
    ],
    "`ac`, alternating current": [
        ("Tracks, planes, vias, coils and rings", "Formulas; filament models of the cross-section; measured coils", ["ALTERNATING"]),
        ("Complete questions: loops, decoupling, PDN, wireless charging", "Formulas; finer meshes; the board with a part removed", ["ASKED"]),
        ("Edge effects and coupling between mesh cells", "Filament models; numerical integration", ["EDGE", "SLANTED", "COUPLING", "KNOWN"]),
        ("Return current under a clock track", "An older solver of ours that uses a different method", ["GANDER"]),
        ("3D views", "Formulas", ["ALTERNATING_PICTURE", "ALTERNATING_WAY", "BROWSER_AC"]),
    ],
    "`circuit`, circuits": [
        ("Circuits", "Formulas; two methods with decreasing time steps", ["circuits.CASES"]),
        ("IBM power grid, transient", "Published voltages", ["OVER_TIME"]),
    ],
    "`net`, resistor networks": [
        ("IBM power grids with up to 953,000 nodes", "Published voltages", ["IBM_GRIDS"]),
        ("Sets of linear equations", "Residuals; singular sets must be rejected", ["EQUATIONS"]),
        ("Small networks", "Calculated by hand, or a clear error message", ["SMALL"]),
    ],
    "`show`, images": [
        ("PNG images of the 3D views", "Formulas, by the colour of a place on the scale beside it; the output of the solver", ["STILLS"]),
    ],
    "Command-line behaviour": [
        ("Limits, error messages, restated questions, comparing two results", "Expected output", ["AGENTS", "AGENTS_AC", "COMPARE", "USE", "LAYOUT"]),
    ],
}


def exam():
    loader = importlib.machinery.SourceFileLoader("exam_run", str(ROOT / "exam/run"))
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader("exam_run", loader))
    loader.exec_module(module)
    return module


def rows(text, names):
    """The lines of exam/run's table. A name can be longer than its column: the longest known one that fits is meant."""
    for line in text.splitlines():
        if not re.match(r"(ok |NO ) \d  ", line): continue
        name = max((n for n in names if line[7:].startswith(n + " ")), key=len, default=None)
        if name is None: sys.exit(f"exam/run has no case like this: {line}")
        rest = line[7 + max(44, len(name)) + 1:]
        error, limit, ms, remark = rest[:8].strip(), rest[9:15].strip(), rest[16:26].strip(), rest[28:].strip()
        yield name, {"right": line.startswith("ok"), "error": float(error) if error else None, "limit": float(limit) if limit else None,
                     "ms": float(ms.removesuffix(" ms").replace(",", "")) if ms else None, "remark": re.sub(r"/home/\S*/build/", "", remark)}


def share(x, volts=False):
    """0.0042 as 0.42%. IBM's grids are judged in volts"""
    if x == 0: return "0"
    if volts: return f"{1e6 * x:.0f} microvolts"
    return f"{100 * x:.2g}%" if x >= 1e-5 else f"{x:.0e}".replace("e-0", "e-")


def seconds(ms):
    return "" if ms is None else f"{ms / 1e3:.1f} s" if ms >= 950 else f"{ms:.0f} ms"


def grouped(found, module):
    """title, and of each kind: what, against what, its cases"""
    left = dict(found)
    def members(name):
        if name == "IBM_GRIDS": return [n for n in found if re.fullmatch(r"ibm\d", n)]
        value = module
        for word in name.split("."): value = getattr(value, word, [])
        return [value] if isinstance(value, str) else list(value)
    for title, kinds in KINDS.items():
        here = []
        for what, against, lists in kinds:
            cases = {n: left.pop(n) for l in lists for n in members(l) if n in left}
            if cases: here.append((what, against, cases))
        if here: yield title, here
    if left: yield "Other", [("Not grouped yet", "", left)]


def furthest(cases):
    """The case that used most of its limit"""
    return max((c for c in cases.values() if c["error"] is not None and c["limit"]), key=lambda c: c["error"] / c["limit"], default=None)


KNOWN = {  # the reference results of each part, in one line
    "`dc`, direct current": "Formulas, an independent finite-element solver, KiCad's polygons, boards with up to 12 layers",
    "`ac`, alternating current": "Formulas, filament models of the cross-section, measured coils",
    "`circuit`, circuits": "Formulas, two methods with decreasing time steps, an IBM power grid",
    "`net`, resistor networks": "IBM power grids with up to 953,000 nodes, networks calculated by hand",
    "Command-line behaviour": "Expected output: limits, error messages, restated questions",
    "`show`, images": "Formulas, by the colours in the image",
}


def short(groups):
    """One line for each part"""
    out = ["| | Compared with | Passed | Median error | 90% of errors below |", "|---|---|---|---|---|"]
    for title, kinds in groups:
        every = [c for _, _, cases in kinds for c in cases.values()]
        volts = [k for k in kinds if k[0].startswith("IBM")] if title.startswith("`net`") else []
        errors = sorted(c["error"] for _, _, cases in volts or kinds for c in cases.values() if c["error"] is not None and c["limit"])
        numbers = f"{share(statistics.median(errors), volts)} | {share(errors[-(-9 * len(errors) // 10) - 1], volts)}" if len(errors) > 2 else "|"
        out.append(f"| **{title}** | {KNOWN.get(title, '')} | {sum(c['right'] for c in every)} of {len(every)} | {numbers} |")
    return out


def overview(groups):
    out = ["| Tests | Compared with | Passed | Median error | Worst error / limit |", "|---|---|---|---|---|"]
    for title, kinds in groups:
        out.append(f"| **{title}** | | **{sum(c['right'] for _, _, cases in kinds for c in cases.values())} of {sum(len(cases) for _, _, cases in kinds)}** | | |")
        for what, against, cases in kinds:
            worst, errors = furthest(cases), [c["error"] for c in cases.values() if c["error"] is not None and c["limit"]]
            volts = what.startswith("IBM")
            out.append(f"| {what} | {against} | {sum(c['right'] for c in cases.values())} of {len(cases)} | " + (f"{share(statistics.median(errors), volts) if len(errors) > 2 else ''} | {share(worst['error'], volts)} / {share(worst['limit'], volts)}" if worst else "| ") + " |")
    return out


def every(groups, level="##"):
    out = []
    for title, kinds in groups:
        out += ["", f"{level} {title}"]
        for what, against, cases in kinds:
            out += ["", f"{level}# {what}", "", *([f"Compared with: {against[0].lower() + against[1:] if not against.startswith(('KiCad', 'IBM')) else against}.", ""] if against else []), "| Test | | Error | Limit | Time |", "|---|---|---|---|---|"]
            for name, c in cases.items():
                cells = [name, "pass" if c["right"] else "**FAIL**", *("" if c[k] is None else share(c[k], what.startswith("IBM")) for k in ("error", "limit")), seconds(c["ms"])]
                out.append("| " + " | ".join(x.replace("|", "\\|").replace("<", "&lt;") for x in cells) + " |")
    return out


BOARDS = {  # what to call them, layers
    "fan-controller": ("[Fan controller](examples/fan-controller), ten operating states", 2), "bitaxe": ("[Bitaxe](https://github.com/skot/bitaxe), Bitcoin miner", 4),
    "ulx3s": ("[ULX3S](https://github.com/emard/ulx3s), FPGA board", 4), "jetson-nano": ("[Jetson Nano carrier](https://github.com/antmicro/jetson-nano-baseboard)", 8),
    "openesc": ("[OpenESC](https://github.com/OpenDrone-hw/OpenESC-30x30), four motor drivers", 6), "butterstick": ("[ButterStick](https://github.com/butterstick-fpga/butterstick-hardware), FPGA board", 8),
    "jetson-agx-thor": ("[Jetson AGX Thor carrier](https://github.com/KiCad/kicad-source-mirror/tree/master/demos/jetson-agx-thor-baseboard)", 10), "zynq-som": ("[Zynq SoM](https://github.com/pinguz97/Zynq-SoM), computer module", 8), "thunderscope": ("[ThunderScope](https://github.com/EEVengers/ThunderScope), oscilloscope", 6),
    "vme-wren": ("[VME-WREN](https://github.com/KiCad/kicad-source-mirror/tree/master/demos/vme-wren), timing card", 12)}


def fast(found):
    out = ["| Board | Layers | Nets | Mesh cells | Time |", "|---|---|---|---|---|"]
    for name, (title, layers) in sorted(BOARDS.items(), key=lambda b: found.get(b[0], {}).get("ms") or 0):
        if not (c := found.get(name)) or not c["right"]: continue
        size = re.match(r"([\d,]+) nets, ([\d,]+) cells", c["remark"])
        out.append(f"| {title} | {layers} | {size[1] if size else ''} | {size[2] if size else ''} | {seconds(c['ms'])} |")
    return out


def between(path, mark, lines):
    text = path.read_text()
    new, n = re.subn(rf"(<!-- {mark}[^\n]*-->\n).*?(<!-- /{mark} -->)", lambda m: m[1] + "\n".join(lines) + "\n" + m[2], text, flags=re.S)
    if n != 1: sys.exit(f"{path.name} has no place for {mark}")
    path.write_text(new)


def gh(*words):
    return subprocess.run(["gh", *words], check=True, capture_output=True, text=True).stdout


def main():
    if len(sys.argv) < 2 or sys.argv[1] in ("-h", "--help"): sys.exit(__doc__)
    module = exam()
    names = {n for v in [vars(module), vars(getattr(module, "circuits", sys))] for l in v.values() if isinstance(l, (list, dict, tuple, set)) for n in l if isinstance(n, str)} | {f"ibm{i}" for i in range(1, 9)} | {getattr(module, "OVER_TIME", "")}
    if sys.argv[1] == "--summary":
        found = {n: c for f in sys.argv[2:] for n, c in rows(pathlib.Path(f).read_text(), names)}
        if not found: sys.exit(print("**No test finished.**"))
        groups = list(grouped(found, module))
        wrong = [n for n, c in found.items() if not c["right"]]
        print("\n".join([f"**{len(found) - len(wrong)} of {len(found)} tests passed**" + (". Failed: " + ", ".join(wrong) if wrong else ""), "", *overview(groups), "", "<details><summary>All tests</summary>", *every(groups, "###"), "", "</details>"]))
        return
    run = json.loads(gh("run", "view", sys.argv[1], "--repo", REPOSITORY, "--json", "jobs,headSha,createdAt,url"))
    found, others, noticed = {}, {}, [0, 0]
    jobs = [(kind, job["databaseId"]) for job in run["jobs"] if (kind := re.match(r"(?:all tests|whole exam)|(?:injected|planted) faults|(?:tests|exam), (.*), \d/\d", job["name"]))]
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        logs = list(pool.map(lambda job: gh("api", f"repos/{REPOSITORY}/actions/jobs/{job[1]}/logs"), jobs))
    for (kind, _), log in zip(jobs, logs):
        text = re.sub(r"(?m)^\ufeff?\S+Z ", "", log)
        if kind[0] in ("all tests", "whole exam"): found |= dict(rows(text, names))
        elif kind[0] in ("injected faults", "planted faults"):
            for a, b in re.findall(r"(?m)^(\d+) of (\d+) noticed", text): noticed = [noticed[0] + int(a), noticed[1] + int(b)]
        else:
            for a, b in re.findall(r"(?m)^(\d+) of (\d+) right", text): others[kind[1]] = [x + int(y) for x, y in zip(others.get(kind[1], [0, 0]), (a, b))]
    groups, right = list(grouped(found, module)), sum(c["right"] for c in found.values())
    ftlc, second = f"{right} of {len(found)}", "; ".join(f"{c.replace('c++ on macos-15', 'Apple Clang on macOS 15').replace('clang++-', 'Clang ').replace('g++-', 'GCC ').replace('ubuntu-', 'Ubuntu ')}: {a} of {b}" for c, (a, b) in sorted(others.items()))
    source = f"[CI run]({run['url']}) of {run['createdAt'][:10]}, commit [`{run['headSha'][:7]}`](https://github.com/{REPOSITORY}/commit/{run['headSha']})"
    (ROOT / "docs/test-report.md").write_text("\n".join([
        "# Test report", "", "<!-- Generated by exam/report.py. Don't edit by hand. -->", "",
        f"{source}, on standard GitHub runners (4 cores, 16 GB). Run times vary by tens of percent between runs.", "",
        f"- FTLC: **{ftlc} tests passed**", f"- Other compilers, tests without downloads: {second}", f"- Injected faults: **{noticed[0]} of {noticed[1]} caught**", "",
        "Errors are relative to the largest value in the test, except for the IBM power grids, which are in microvolts. A test without an error checks text, such as an error message. Limits are never widened to make a test pass.", "",
        "To run one test: `exam/run \"part of its name\"`.", "", *overview(groups), *every(groups), ""]))
    between(ROOT / "README.md", "tested", [f"**{ftlc} tests passed, {noticed[0]} of {noticed[1]} injected faults caught** ({source}).", "", *short(groups), "", "Each test counts once, with its largest error. For `net`, only the IBM power grids are included in the errors."])
    between(ROOT / "README.md", "speed", fast(found))
    print(f"{ftlc} right; {second}; {noticed[0]} of {noticed[1]} planted faults noticed")
    sys.exit(right != len(found))


if __name__ == "__main__":
    main()

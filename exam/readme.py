#!/usr/bin/env python3
"""Runs the examples in README.md and compares what they print with what the README shows. Numbers may differ by 1%.

exam/readme.py           builds the solvers with tools/ftlc, or with CXX if that is set
"""
import os, pathlib, re, shlex, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
NUMBER = re.compile(r"(?<![\w.])[-+]?\d+(?:\.\d+)?(?:e[-+]?\d+)?(?![\w.]*[A-Za-z_])")


def same(shown, printed):
    """The same words, and every number within 1%."""
    if NUMBER.sub("#", shown).split() != NUMBER.sub("#", printed).split():
        return False
    return all(abs(float(a) - float(b)) <= 0.01 * abs(float(a)) for a, b in zip(NUMBER.findall(shown), NUMBER.findall(printed)))


def lines(text):
    """Without comments and spacing."""
    return [" ".join(line.split("#")[0].split()) for line in text.splitlines() if line.split("#")[0].strip()]


def main():
    blocks = re.findall(r"^```(\w*)\n(.*?)^```", (ROOT / "README.md").read_text(), re.M | re.S)
    (ROOT / "build").mkdir(exist_ok=True)
    output, questions, wrong, checked = "", [], [], 0
    for kind, text in blocks:
        for command in lines(text) if kind == "sh" else []:
            words = shlex.split(command)
            if words[0] == "tools/ftlc" and os.environ.get("CXX"):
                words[0:1] = [os.environ["CXX"], "-std=c++23", "-pthread", "-ffp-contract=off"]
            if words[0] not in ("tools/ftlc", os.environ.get("CXX"), "build/dc", "build/ac", "build/circuit", "build/show"):
                continue
            done = subprocess.run(words, cwd=ROOT, capture_output=True, text=True)
            if done.returncode:
                wrong.append(f"{command}\n    ended with {done.returncode}: {done.stderr.strip()[:300]}")
            output += done.stdout
            questions += [lines((ROOT / w).read_text()) for w in words[1:] if w.startswith("examples/") and w.endswith(".txt")]
    for kind, text in blocks:
        if kind == "sh":
            continue
        if text.startswith("pin "):  # a question file: as it is in the folder
            checked += 1
            if lines(text) not in questions:
                wrong.append("the question file in the README differs from the one that the command reads")
            continue
        for shown in text.splitlines():
            checked += 1
            if not any(same(shown, printed) for printed in output.splitlines()):
                wrong.append(f"not in the output: {shown}")
    print("\n".join(wrong) if wrong else f"{checked} of {checked} examples in the README are right")
    return bool(wrong) or not checked


sys.exit(main())

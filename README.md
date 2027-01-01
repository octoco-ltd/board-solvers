# Board solvers

Ask what a circuit board will do before it is made. You give a KiCad board and a few lines that say what draws current. You get the
voltage at every pin, the current in every track and via, **what to change first**, and how far off each of those numbers can be.

Built by [Octoco](https://octoco.ltd), who build software, hardware and IoT products.

Made for AI agents and people who design boards: C++ without libraries, no network, and an answer in 0.2 to 2 seconds for most boards, up to 14 for the largest we know. Alternating current takes 1 to 10 seconds for one frequency on most boards, and up to 45 on the largest ones.

| Solver | Answers | State |
|---|---|---|
| `dc`: direct current in copper | Voltage at every pin, current in every track, via and area, what gets lost, what to change first | works |
| `ac`: alternating current in copper | What a loop takes to drive (ohms and henries over frequency), what each capacitor carries and which helps most, where the return current flows, capacitance between nets, printed coils and wireless charging, the copper as a network for SPICE | works; not reviewed yet |
| Circuits | Start-up, ripple, stability | planned |
| Fields | Impedance, differential pairs, crosstalk, antennas | planned |
| Heat | How warm every part gets | planned |

## Try it

We build with [FTLC](https://github.com/rysana-os/ftlc), a C++ compiler that makes a solver in about a second: 20 to 40 times faster than Clang or GCC on the same machine. So your agent can change the
solver, build it and ask again without waiting. On Linux or macOS:

```sh
git clone https://github.com/octoco-ltd/board-solvers && cd board-solvers && mkdir -p build
tools/ftlc-latest.sh                     # installs the newest FTLC, only from its official project
tools/ftlc -O3 -o build/dc src/dc.cpp
build/dc examples/fan-controller/fan-controller.kicad_pcb examples/fan-controller/question.txt --why J3.1 --against J3.2
```

No FTLC for your machine, or would you rather use your own compiler? Any that knows C++23 will do (GCC 14, Clang 18, Xcode 16 and later): `c++ -std=c++23 -O3 -pthread -o build/dc src/dc.cpp`.
The answers are the same, you only wait longer for the build.

The question says what sits between the pins. This one is a 24 V fan controller with 3 A for the fan and 3 A at 5 V:

```
pin     conducts  not
J1.1    J1.2    volts   24              # the supply: plus first
F1.1    F1.2    ohms    0.005           # the fuse
D1.2    D1.1    drop    0.4             # a diode
J3.1    J3.2    amps    3               # the fan
```

And this is part of the answer: what takes the voltage on the way to the fan and back, and what helps most.

```
why   J3.1 against J3.2  state conducts  volts 23.42699  off by at most 0.00013  the copper takes 0.0830145
lost  54.1%  volts 0.04491  net /BUS
lost  20.6%  volts 0.01706  net /FAN-
lost  10.4%  volts 0.008656  net /RAW
takes 14.1%  volts 0.01171  net /BUS  track 107 74 to 108 63.8  F.Cu  2 wide  10.61 long  amps 5.16 to 5.963
takes 11.7%  volts 0.009668  net /BUS  track 97 94 to 107 85  F.Cu  2 wide  16.07 long  amps 2.946
change leaves 0.043945  off by at most 0.0002  47.1% less, volts 23.46605: twice the copper, F.Cu
...
```

The same board for alternating current: how large is the loop in which its regulator switches? That decides how hard the voltage rings.

```sh
tools/ftlc -O3 -o build/ac src/ac.cpp
build/ac examples/fan-controller/fan-controller.kicad_pcb examples/fan-controller/loop.txt
```

```
seen  U1.1 to U1.2  state switching  hertz 2.154e+07  ohms 0.09201  off by at most 0.0065  henries 7.1992e-09  off by at most 3.6e-10  size 0.9789  degrees 84.6
part  C4.1 to C4.2  state switching  hertz 2.154e+07  amps 0.6577  degrees 179.1  volts 0.3969
```

**Your own board:** [docs/your-own-board.md](docs/your-own-board.md) says how to write the question and read the answer. [Other tools](docs/other-tools.md) for the same.

`--picture page.html` writes a page with the current on every layer, for any browser. `--answer a.json` writes everything as
JSON. `--help` says the rest, in pieces: `--help question` what a question can hold, `--help answer` what each line means.

**Made for agents:**

- `--check` looks before it solves, in a fraction of a second: what it read, what it takes for granted, every pin that is missing, and between how many seconds the answer will take.
- It repeats your question in its own words ("takes 3 A out of /BUS and gives it back into /FAN-"), and says what looks odd, such as 500 A into one pin. A run that works and solves another problem is a common mistake.
- It gives no number that nobody can vouch for. Where the file has copper that it can't use, or the board is too large for the frequency, the answer is "can't tell", and why. `--anyway` gives the number all the same.
- A wrong pin, net, state or option is refused with the ones that there are.
- Each answer names its source: fingerprints of the solver, the board and the question, and whether that solver passed the exam. One that you changed says so until it has.
- The answer fits on a screen, what matters most first. The rest is in the JSON, or comes with `--all`.
- `limit U3.5 U3.8 volts 3.2` in the question makes it judge: how much room is left, and the program ends with 3 when it isn't kept, or too near to tell. `accept ... because ...` keeps a place quiet that you looked
  at and found good, until it gets worse.
- `compare before.json after.json` says what got better and what got worse from one version of a board to the next, by the names of pins, parts and nets.
- Nothing ever writes over a board, not through a link and not over one whose name is in capitals. A file that is there already is written over only if it is empty or one of these programs wrote it.

## Can I trust it?

Every answer says how far off it can be. `exam/run` checks that against problems with a known answer: formulas, published power grids with up to
950,000 unknowns, and nine open-hardware boards of up to 12 layers. It also breaks the solver on purpose, in more than a hundred ways, to see
whether the exam notices.

- [docs/results.md](docs/results.md): how accurate and how fast, with the numbers
- [docs/limits.md](docs/limits.md): **what it gets wrong or can't do.** Read this before you rely on an answer
- [docs/what-we-tried.md](docs/what-we-tried.md): what worked, what didn't, and why it is built this way

An answer is as good as what goes in. The thickness of the copper and what the parts draw are often guesses. It doesn't replace a measurement.

## Change it

These solvers are meant to be changed. Is your board unusual? Change the solver, or let your agent do it, and run the exam: it tells
you at once when something that worked is broken. What the exam can't see is in [docs/limits.md](docs/limits.md). [CONTRIBUTING.md](CONTRIBUTING.md) has the rules, [GOAL.md](GOAL.md) what
comes next and when a solver counts as finished, and [SOLVERS.md](SOLVERS.md) every use case we want to cover.

Every version also goes through the exam with GCC, Clang and Apple's compiler, so that the answers don't hang on one compiler.

## Licence

Copyright 2026 Octoco. [Apache 2.0](LICENSE), also for the made-up boards, the questions and the known answers. Our own boards in `boards/` and `examples/` have a `LICENSE.txt` in each
zip or folder: the design is free to use, the KiCad symbols, footprints and 3D models in it are CC BY-SA 4.0 with KiCad's exception for designs. The exam fetches other people's boards
from their makers; they aren't in this repository.

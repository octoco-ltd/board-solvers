# Goal: ask what a board will do, and know in a blink

An agent that designs a board should be able to check it the way a compiler checks code: change something, ask, get an answer in milliseconds,
change it again. Today that takes seconds to minutes, so it is done once, at the end, if at all.

## Where we are

**Solver 1 of 5, direct current: it does everything on its list.** Left before it counts as finished: the rest of a fourth round of testing by a reviewer, and one of our
public skills that uses it. How accurate and how fast it is: [docs/results.md](docs/results.md). What it can't do: [docs/limits.md](docs/limits.md).

- [x] Reading boards, cells, equations, currents in every track and via, how sure each answer is, a memory of what didn't change
- [x] From the supply through all copper and parts to the load and back; what to change first; warm copper; a picture; JSON
- [x] Three reviews by somebody who tried to break it. Every fault they found is a case in the exam now
- [ ] A fourth review: made-up shapes, real boards, currents and circuits once more, after repairing the first faults it found
- [ ] A public skill that uses it

**Solver 2, alternating current: begun.** It gives the return current under a track and a wire over a sheet within 2%. Its code will be added to this repository once it can say how
sure it is.

## The idea

**A solid base, and solvers the agent extends itself.** One program for everything would be slow and never finished. One
program per question would be wrong too often. So:

1. **A small base that is always right**: reading a board, cutting copper into cells, solving large sets of equations.
2. **One solver per kind of physics on top**, each short enough for an agent to read in one go.
3. **For a strange board, the agent changes the solver.** FTLC builds it in 0.1 s. The changed solver has to pass the same
   exam before its answer counts. That is the safety net that makes this possible.

**What would be new:**

- **"What should I change?", not only "is it good?"** For one extra solve, the maths gives the effect of every track, via
  and part on the answer at once. The agent gets a ranked list ("widening this neck takes 40% off the drop") instead of
  a red cross.
- **Thousands of variants instead of one.** When only a few things change, the hard part of the calculation can be kept. Then a
  search over widths, vias, capacitors and tolerances takes seconds.
- **Judged by the real part.** [SheetsData](https://sheetsdata.com) knows each chip's limits. "The rail drops to 3.21 V" becomes "too low for U3, which
  needs 3.3 V minus 2%, page 7".
- **An answer that knows its own error.** Every result is solved on two cell sizes, and the currents or heat must add up. If
  they don't, it says so instead of guessing.

**What it can't do.** An answer is as good as what goes in: copper thickness, laminate, a chip's inner circuit and the air around
the board are often guesses. For radiated emissions it can say which of two boards is better and where the trouble comes
from. It doesn't replace the test house.

## The order

Each one uses what the one before it built.

| # | Solver | It answers | New in the base |
|---|---|---|---|
| 1 | **Direct current in copper** | Voltage at every pin, current in every track and via, what gets lost, what is too narrow | Reading boards, cells, sparse equations, "what should I change?" |
| 2 | **Alternating current in copper** | Way back of a current, loop inductance, supply impedance, where a capacitor helps | Magnetic coupling |
| 3 | **Fields**, in two steps: fast tracks, then radio and emissions | Impedance, length, crosstalk, differential pairs; antennas, matching, what radiates | A solver for the cross-section; the full field in time |
| 4 | **Heat** | How warm every part gets | Nearly the same equations as 1, with its losses as input |
| 5 | **Circuits** (what ngspice does) | Start-up, ripple, filters, stability, worst case over tolerances | Parts that aren't linear, time steps; the copper of 1 as part of the circuit |

## When a solver is done

Then we go on to the next one. Only speed may still lack: that goes into [docs/results.md](docs/results.md) and is worked on alongside.

**For each of them:**

1. It can model every use case in its table in [SOLVERS.md](SOLVERS.md), each with a case in the exam, and every case passes, levels 1 to 4 of [the exam](#the-exam) below.
2. Its answers can be trusted, by the rule below.
3. It says what to change first, with the effect of each change.
4. One of our [public skills](https://github.com/octoco-ltd/hardware-agent-skills) uses it.
5. It is fast enough to use while designing: the numbers below.

| Solver | Known answers it has to give | Fast enough to go on | Wanted later |
|---|---|---|---|
| 1. Direct current | Those in the exam now, within 0.5% | Our boards within 1 s each, the complex ones within 10 s, 0.1 s after one track changed | 0.2 s, 1 s and 0.01 s |
| 2. Alternating current | How the way back spreads under a wire; loop inductance of a track over a plane; resistance of a wire and a strip as the frequency rises; a supply with its capacitors: within 2%. Our board Gander as an earlier solver of ours worked it out ([boards/](boards/README.md)). The same boards in another program | One frequency: our boards within 1 s, the complex ones within 10 s | 0.2 s and 1 s |
| 3. Fields: fast tracks | A track between two planes (exact), over one plane, and pairs of them: within 1% | 0.1 s for a cross-section | 0.01 s |
| 3. Fields: radio | Resonances of a closed metal box (exact) within 0.5%; a dipole and a patch antenna; the same boards in openEMS; **and at least one board that somebody measured** | A small antenna within 10 s | 1 s |
| 4. Heat | A disc, a fin, rods in parallel and a pulse into a thick block: within 1% of the rise in temperature. Test boards from datasheets and published measurements of tracks: within 15% of the rise. **And at least one board that somebody measured** | Our boards within 1 s, the complex ones within 10 s, once they are warm; a warm-up within ten times that | 0.2 s and 1 s |
| 5. Circuits | The same circuit in ngspice and in Xyce's own tests, with the same models: within 0.1% when it has settled, within 1% at every moment of a start-up or a jump in load. IBM's grids over time, as exactly as the published answers are given | Faster than ngspice on the same circuit; the start-up of a converter within 1 s; 1,000 variants of a small circuit within 10 s | 0.1 s and 1 s |

The numbers for 2 to 5 were set before their first line was written. They may get stricter. Easier only with the reason, here.

**When we stop looking for faults** (a rule we added when every review found new ones). A reviewer who didn't write the solver tries
to break it with at least 1,000 new shapes, in small and in large nets, and with every net of the real boards. It is good enough when

- on the real boards no answer is further off than it says,
- of the made-up shapes at most 1 in 100 is, and none by more than 1%.

What is left after that goes into [docs/limits.md](docs/limits.md), and we go on. Every fault that was found becomes a case in the exam.

## The exam

Every solver has one, from simple to very hard. It gives three numbers: **how many answers are right, how long it took,
and how often it said "I can't" instead of being wrong**. A wrong answer without a warning is the worst result there is.

1. **Formulas.** A strip, a ring, a wire over a plate: the exact answer is known.
2. **Other solvers.** The same case in ngspice, Xyce or openEMS.
3. **Published answers.** Problems with a known solution, up to millions of points (below).
4. **Real boards.** Ours, then open-hardware boards from GitHub, from two layers to very dense. No known answer, so: it
   must finish, add up, and agree on two cell sizes.
5. **Measured boards.** The only level that proves physics and not only maths. The scarcest.

Keep a fifth of the cases aside, and look at those only before a release. Otherwise we tune to the exam.

| Known answers | For | State |
|---|---|---|
| [IBM power grids](https://web.ece.ucsb.edu/~lip/PGBenchmarks/ibmpgbench.html): networks with their solutions | 1, 5 | In the exam: grids 1 to 4 and 6. Grid 5 is kept aside |
| [Xyce's own tests](https://github.com/Xyce/Xyce_Regression) | 5 | That repository has 201 folders of expected results. Not opened yet |
| ngspice | 5 | To run beside ours. Not installed yet |
| [openEMS](https://github.com/thliebig/openEMS) | 2, 3 | To run beside ours. Not installed yet |
| [scikit-rf](https://github.com/scikit-rf/scikit-rf) and [IEEE 370](https://opensource.ieee.org/elec-char/ieee-370) | 3 | To check for measured boards that come with their layout |
| [A master's thesis from Chalmers](https://odr.chalmers.se/bitstreams/feaba1a8-7ebe-425c-ac44-2707e5485e9a/download), 2026: boards built and measured, voltage drop and temperature | 1, 4 | Found, not read. See whether it gives the layouts |
| Thermal resistance in datasheets, measured on standard test boards | 4 | Which boards they used has to be checked for each part |
| Our own boards, with what our earlier solvers gave | 1, 2, 3, 4 | In [boards/](boards/README.md) |
| Complex open boards: Jetson AGX Thor and VME WREN from KiCad's demos, Thunderscope, ButterStick, Zynq and Olimex modules, bitaxe, an ESC | 1, 2, 3, 4 | 14 in [exam/boards.tsv](exam/boards.tsv), 4 to 12 layers; three kept aside. KiCad's checker gives the known answer for what is joined |

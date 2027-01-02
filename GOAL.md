# Goal: ask what a board will do, and know in a blink

An agent that designs a board should be able to check it the way a compiler checks code: change something, ask, get an answer in milliseconds,
change it again. Today that takes seconds to minutes, so it is done once, at the end, if at all.

**All five solvers working well comes first, then putting them in people's hands, then the last bit of speed.** The solvers are the means. The end is that anybody
can ask what their own board will do, and see it.

## Where we are

**Solver 1 of 5, direct current: finished.** How accurate and how fast it is: [docs/results.md](docs/results.md). What it can't do: [docs/limits.md](docs/limits.md).

- [x] Reading boards, cells, equations, currents in every track and via, how sure each answer is, a memory of what didn't change
- [x] From the supply through all copper and parts to the load and back; what to change first; warm copper; a picture; JSON
- [x] Three reviews by somebody who tried to break it. Every fault they found is a case in the exam now
- [x] A fourth and last review: made-up shapes, real boards, currents and circuits once more. By the rule below it passes
- [x] A public skill that uses it: [the copper of a board](https://github.com/octoco-ltd/hardware-agent-skills/blob/master/skills/pcb-routing/COPPER.md), tested with and without

**Solver 2, alternating current: all fifteen use cases work,** each against a known answer, and it says how sure it is ([SOLVERS.md](SOLVERS.md#2-alternating-current-in-copper)). A first reviewer tried to break it, and everything they found is repaired.

- [x] Loops of tracks, vias, planes and parts: ohms and henries over frequency, volts between places, what one loop induces in another, copper that nobody drives
- [x] Cells of the right size by itself, how far off each answer can be, a question file
- [x] Coils from their measures, ferrite behind a coil, wireless charging; coils that somebody measured
- [x] Which capacitor helps most, capacitance between nets, the board as a network of R, L and C, which turns and widths give the coil I want, a picture
- [x] Is the supply good enough when the load jumps; what "Made for agents first" asks for, in direct current too
- [x] A first review by somebody who tried to break it: 31 faults, each of them a case in the exam now. And one round on speed: the largest board within a minute
- [x] The five later lines of "Made for agents first", in direct current too: no number that nobody can vouch for, the question in the program's own words, refusals that name what there is, which source answered, "can't tell" near a limit
- [x] A second review, by somebody who counts: one in thirty of its made-up shapes had ohms further off than they said, nearly all above 5 MHz. The causes are repaired ([what we tried](docs/what-we-tried.md#alternating-current)), each with a case in the exam
- [x] The same count once more on the repaired version, with shapes that nobody has seen: none of 99 loops on real boards was further off than it said, 2 of 1,448 made-up shapes were
- [ ] A skill that uses it

## The idea

**A solid base, and solvers the agent extends itself.** One program for everything would be slow and never finished. One
program per question would be wrong too often. So:

1. **A small base that is always right**: reading a board, cutting copper into cells, solving large sets of equations.
2. **One solver per kind of physics on top**, each short enough for an agent to read in one go.
3. **For a strange board, the agent changes the solver.** FTLC builds it in 0.1 s. The changed solver has to pass the same
   exam before its answer counts. That is the safety net that makes this possible.

**What should make it worth using.** Board tools are written in weeks now, many of them by agents. Since the autumn of 2026 there are free ones for voltage drop, supply impedance, heat and fields, some with
tools for agents, limits and estimates of their error. So a feature is no advantage for long. These take longer to copy, and we show them instead of claiming them:

- **You can rely on it, and anybody can check that.** Every result says how far off it can be, the currents or heat must add up, and a public exam with known answers checks that what it says is true. Solvers broken on
  purpose test the exam itself. Agents that use it are compared with agents that use something else, on the same tasks ([After the five](#after-the-five-in-peoples-hands), line 2).
- **"What should I change?", not only "is it good?"** For one extra solve, the maths gives the effect of every track, via
  and part on the answer at once. The agent gets a ranked list ("widening this neck takes 40% off the drop"), each change solved again, instead of a red cross.
- **Thousands of variants instead of one.** When only a few things change, the hard part of the calculation can be kept. Then a
  search over widths, vias, capacitors and tolerances takes seconds. That is where speed counts: in a conversation nobody notices 0.2 s against 3 s.
- **Judged by the real part.** [SheetsData](https://sheetsdata.com) knows each chip's limits. "The rail drops to 3.21 V" becomes "too low for U3, which
  needs 3.3 V minus 2%, page 7".

**Made for agents first.** People get the picture, agents do the asking, hundreds of times a day. So every program:

- **looks before it solves.** `--check` takes under a second: what it read, what it takes for granted, what is missing, and about how long the real run will take. A slow surprise costs an agent more than a wrong comma;
- **is short first.** The answer to one question fits on a screen. The rest is in the JSON, or comes when asked for. The help comes in pieces too;
- **judges, if you give it a limit.** Not only "3.21 V" but "0.02 V too low", with an exit code of its own, so that a script can stop on it;
- **gives no number that it can't vouch for.** A number with its error is fine, a wide one too. But where it can't say how far off it is, or the question doesn't fit the board,
  the answer is "can't tell" and what is missing. So is the verdict when the limit lies within the error. In [one study](https://arxiv.org/abs/2611.20595) agents that got a warning beside a wrong value still answered wrong in 70% of the cases, and in under 2% when
  the value was held back. Who wants the number all the same asks for it with a word of its own;
- **repeats the question in its own words**: what feeds what, which part draws nothing, what it took for granted. A run that works and solves another problem is a common mistake:
  [41 to 60% of the runnable inputs](https://arxiv.org/abs/2605.09360) that language models wrote for one finite-element program did;
- **refuses out loud, and names what is allowed.** Through the exit code and not in a remark, with the pins, nets or words that it does know;
- **says what answered.** The board, the question and the program each leave a fingerprint in the answer. A solver that somebody changed says so in every answer, until it has passed the exam;
- **compares two versions of a board**: what got better, what got worse, by pin and by part;
- **remembers what you accepted, and why.** A place that somebody looked at and found good stays quiet until it changes;
- **never touches your board.** A proposal goes into a copy.

**What it can't do.** An answer is as good as what goes in: copper thickness, laminate, a chip's inner circuit and the air around
the board are often guesses. For an EMC test it can say how much room there is, give or take how much, and where the trouble
comes from. It doesn't replace the test house.

## The order

Each one uses what the one before it built.

| # | Solver | It answers | New in the base |
|---|---|---|---|
| 1 | **Direct current in copper** | Voltage at every pin, current in every track and via, what gets lost, what is too narrow | Reading boards, cells, sparse equations, "what should I change?" |
| 2 | **Alternating current in copper** | Way back of a current, loop inductance, coils and wireless charging, supply impedance, where a capacitor helps | Magnetic coupling |
| 3 | **Circuits** (what ngspice does) | Start-up, ripple, filters, stability, worst case over tolerances | Parts that aren't linear, time steps; the copper of 1 as part of the circuit |
| 4 | **Fields**, in two steps: fast tracks, then radio and emissions | Impedance, length, crosstalk, differential pairs; antennas, matching, what radiates | A solver for the cross-section; the full field |
| 5 | **Heat** | How warm every part gets | Nearly the same equations as 1, with its losses as input |

## When a solver is done

Then we go on to the next one, straight away. Five solvers that work are worth more than one that is perfect.

**For each of them:**

1. It can model every use case in its table in [SOLVERS.md](SOLVERS.md), each with a case in the exam, and every case passes, levels 1 to 4 of [the exam](#the-exam) below.
2. Its answers can be trusted, by the rule below.
3. It says what to change first, with the effect of each change.
4. One of our [public skills](https://github.com/octoco-ltd/hardware-agent-skills) uses it. Agents do the same tasks without it, with it, and with the nearest free tool that runs without a window. One round of that.
5. Its answer comes as text, as JSON and as a picture, and it does what "Made for agents first" says. (The parts for that are made with solver 2, and direct current gets them then. It stays finished meanwhile.) What it has in common with another solver is a shared part, by the rules in [SOLVERS.md](SOLVERS.md#what-they-share). Then what we build on top has to be made only once.
6. It isn't too slow to use: the column "Fast enough to go on".

| Solver | Known answers it has to give | Fast enough to go on | Wanted later, when all five work |
|---|---|---|---|
| 1. Direct current | Those in the exam now, within 0.5% | Our boards within 5 s each, the largest within a minute. **Reached** | 1 s, 10 s, and 0.1 s after one track changed; then 0.2 s, 1 s and 0.01 s |
| 2. Alternating current | How the way back spreads under a wire; loop inductance of a track over a plane; resistance of a wire and a strip as the frequency rises; a supply with its capacitors: within 2%. Our board Gander as an earlier solver of ours worked it out ([boards/](boards/README.md)). The same boards in another program | One frequency: our boards within 5 s, the largest within a minute | 1 s and 10 s; then 0.2 s and 1 s |
| 3. Circuits | The same circuit in ngspice and in Xyce's own tests, with the same models: within 0.1% when it has settled, within 1% at every moment of a start-up or a jump in load. IBM's grids over time, as exactly as the published answers are given | The start-up of a converter within 10 s; 1,000 variants of a small circuit within a minute | Faster than ngspice on the same circuit; 1 s and 10 s; then 0.1 s and 1 s |
| 4. Fields: fast tracks | A track between two planes (exact), over one plane, and pairs of them: within 1% | 1 s for a cross-section | 0.1 s, then 0.01 s |
| 4. Fields: radio | Resonances of a closed metal box (exact) within 0.5%; a dipole and a patch antenna; the same boards in openEMS; **and at least one board that somebody measured** | A small antenna within 5 minutes | 10 s, then 1 s |
| 5. Heat | A disc, a fin, rods in parallel and a pulse into a thick block: within 1% of the rise in temperature. Test boards from datasheets and published measurements of tracks: within 15% of the rise. **And at least one board that somebody measured** | Our boards within 5 s, the largest within a minute, once they are warm; a warm-up within ten times that | 1 s and 10 s; then 0.2 s and 1 s |

Times are for a machine with 4 cores. The known answers for 2 to 5 were set before their first line was written, and they may get stricter. Easier only with the reason, here.
The times were made easier once, on 31 December 2026: we were working for a tenth of a second on one board while four solvers had yet to be written.

**When we work on speed.** Fast is why these solvers exist, but the big steps come from the method: fewer cells, fewer rounds, keeping what didn't change. So:

- when a solver is too slow to go on, by the table, or
- when one change should make a whole answer at least twice as fast. One round for each solver, not more.

Everything else goes on a list in [docs/results.md](docs/results.md), for when people use all five and we see what they wait for. A better time is never a reason to
stay with a solver, and it doesn't count as progress. Use cases that work and wrong answers that were repaired do.

**When we stop looking for faults** (a rule we added when every review found new ones). A reviewer who didn't write the solver tries
to break it with at least 1,000 new shapes, in small and in large nets, and with every net of the real boards. It is good enough when

- on the real boards no answer is further off than it says,
- of the made-up shapes at most 1 in 100 is, and none by more than 1%.

A solver gets two of these reviews: one to find faults, and one to count after the repairs. If more is left after the second, we repair what can happen on an ordinary board: a wrong
answer without a warning there always comes first. The rest goes into [docs/limits.md](docs/limits.md), with how often and how far, and we go on. Every fault that was found becomes a case in the exam.

**When something can't be had.** Two things could keep us at one solver forever, so they have an end too:

- **A known answer that nobody published.** Measured boards that come with their layout are scarce. We search for one round. If there is none, we compare with another program, and
  both the answer and the limits say "not yet compared with a measurement". The search stays open.
- **A use case that doesn't work after three rounds.** The solver refuses that question and says why, it goes into the limits, and we go on. At most one for each solver, and never the
  first two in its table: those are why it exists.

## After the five: in people's hands

This is what it is all for. It starts when the fifth solver is done, and it has its own finish line:

| # | What | It works when |
|---|---|---|
| 1 | **One program for all five.** One file with the question, one kind of answer | Every use case can be asked through it, with the same answer as from the solver itself. Of [100 questions that engineers really asked](SOLVERS.md#what-people-need-and-which-solver-takes-it) it answers at least 80 right, and none wrong without a warning |
| 2 | **Tools for agents (MCP)**, on your own computer: check this board, what should I change, what if I change this, what got worse since the last version, show me. Each gives exactly what the program gives, works only in the folder you name, and a long one shows how far it is and can be stopped | An agent that has never seen this repository finds planted faults on a board with them, and more of them than without or with any other free tool. The test is public and can be repeated: a wrong answer without a warning counts heaviest, sound boards and questions that can't be answered are among the tasks, and somebody who didn't write the solver makes them. About five broad tools, not one for each solver |
| 3 | **One picture of the board** where you switch between voltage, current, the way back, fields and heat, and click on what is worst. Signals over time beside it | It opens in any browser and on a phone, and every number in it is the solver's |
| 4 | **Will it pass the EMC test?** All five together: noise in the cable, what radiates, discharges ([SOLVERS.md](SOLVERS.md#6-all-of-them-together-will-it-pass-the-emc-test)) | Its use cases have a case in the exam. On boards that somebody measured, the measured curve lies within what it says, and of two layouts it picks the better one |
| 5 | **Any project, without homework.** From a bare KiCad file it proposes the supplies and what each part draws, from the circuit and the datasheets ([SheetsData](https://sheetsdata.com)), says what is a guess, and lets you correct it | At least 10 open boards that we never used: for how many it gives a useful answer without help, and how many minutes from nothing to that answer |
| 6 | **Easy to begin.** One line to install, one example that works | Somebody who doesn't know it has an answer for their own board within 10 minutes |

Then speed again, where people turn out to wait. And a try with a free router: one solve says what extra copper is worth at every place, so a router can use that as a price. We found no board router yet that counts the real
voltage drop or the loop of a current. And after that the next field: [designing a radio](SOLVERS.md#7-later-designing-a-radio), from the front end to how far it reaches.

## The exam

Every solver has one, from simple to very hard. It gives three numbers: **how many answers are right, how long it took,
and how often it said "I can't" instead of being wrong**. A wrong answer without a warning is the worst result there is.

1. **Formulas.** A strip, a ring, a wire over a plate: the exact answer is known.
2. **Other solvers.** The same case in ngspice, Xyce, openEMS, KiPI or circuitRF: how far apart, and how long each takes. None of them is right by definition: where it matters, two that share nothing have to agree.
3. **Published answers.** Problems with a known solution, up to millions of points (below).
4. **Real boards.** Ours, then open-hardware boards from GitHub, from two layers to very dense. No known answer, so: it
   must finish, add up, and agree on two cell sizes.
5. **Measured boards.** The only level that proves physics and not only maths. The scarcest.

Keep a fifth of the cases aside, and look at those only before a release. Otherwise we tune to the exam.

| Known answers | For | State |
|---|---|---|
| [IBM power grids](https://web.ece.ucsb.edu/~lip/PGBenchmarks/ibmpgbench.html): networks with their solutions | 1, 3 | In the exam: grids 1 to 4 and 6. Grid 5 is kept aside |
| [Xyce's own tests](https://github.com/Xyce/Xyce_Regression) | 3 | That repository has 201 folders of expected results. Not opened yet |
| ngspice | 3 | To run beside ours. Not installed yet |
| [openEMS](https://github.com/thliebig/openEMS) | 2, 4 | To run beside ours. Not installed yet |
| [KiPI](https://github.com/drewsum/KiPI), which reads KiCad boards | 1, 2, 5 | To run beside ours on the same boards: voltage drop, supply impedance, heat. Not installed yet |
| [Palace](https://github.com/awslabs/palace) | 4 | The second opinion next to openEMS. Not installed yet |
| [circuitRF](https://github.com/potatobeanradio/circuitRF) (MIT), which reads KiCad boards and runs without a window | 2, 4, 5 | To run beside ours on the same boards: supply impedance, impedance of tracks, heat. Not installed yet. Its test data names published formulas and examples: we go to those, not to its numbers |
| [scikit-rf](https://github.com/scikit-rf/scikit-rf) and [IEEE 370](https://opensource.ieee.org/elec-char/ieee-370) | 4 | To check for measured boards that come with their layout |
| [A master's thesis from Chalmers](https://odr.chalmers.se/bitstreams/feaba1a8-7ebe-425c-ac44-2707e5485e9a/download), 2026: boards built and measured, voltage drop and temperature | 1, 5 | Found, not read. See whether it gives the layouts |
| Thermal resistance in datasheets, measured on standard test boards | 5 | Which boards they used has to be checked for each part |
| Our own boards, with what our earlier solvers gave | 1, 2, 4, 5 | In [boards/](boards/README.md) |
| Complex open boards: Jetson AGX Thor and VME WREN from KiCad's demos, Thunderscope, ButterStick, Zynq and Olimex modules, bitaxe, an ESC | 1, 2, 4, 5 | 14 in [exam/boards.tsv](exam/boards.tsv), 4 to 12 layers; three kept aside. KiCad's checker gives the known answer for what is joined |

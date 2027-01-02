# Goal and roadmap

An agent that designs a board should be able to check it the way a compiler checks code: change the layout, run the solver, get the result in milliseconds, and change it again. Today a simulation takes seconds to minutes, so it is run once, at the end, if at all.

**The priorities, in this order: get all five solvers working well, put them in people's hands, then work on the last bit of speed.** In the end, anybody should be able to ask what their own board will do, and see it.

## The order

Each solver uses what the one before it built.

| # | Solver | What it calculates | New in the shared base |
|---|---|---|---|
| 1 | **Direct current in copper** | Voltage at every pin, current in every track and via, copper loss, tracks that are too narrow | Reading boards, the mesh, sparse equations, "what should I change?" |
| 2 | **Alternating current in copper** | Return paths, loop inductance, coils and wireless charging, PDN impedance, where a capacitor helps | Magnetic coupling |
| 3 | **Circuits** (what ngspice does) | Start-up, ripple, filters, stability, worst case over tolerances | Non-linear parts, time steps; the copper of solver 1 as part of the circuit |
| 4 | **Fields**, in two steps: high-speed tracks, then radio and emissions | Impedance, length, crosstalk, differential pairs; antennas, matching, radiated emissions | A solver for the cross-section; the full field |
| 5 | **Heat** | Temperature of every component | Nearly the same equations as solver 1, with its losses as input |

After the fifth solver comes [the layer that people use](#after-the-five-in-peoples-hands), and radio design after that.

## Where we are

All the reviewers mentioned here were independent AI agents that hadn't written the solver.

**Solver 1 of 5, direct current: finished.** See [accuracy and speed](docs/results.md) and [known limits](docs/limits.md).

- [x] Reading boards, mesh, equations, current in every track and via, an error bound for every result, a cache for what didn't change
- [x] From the supply through all copper and components to the load and back; what to change first; copper temperature; an HTML view; JSON
- [x] Three reviews that tried to break it. Every fault they found is now a test
- [x] A fourth and last review: generated shapes, real boards, currents and circuits once more. It passes by the rule in [When we stop looking for faults](#when-a-solver-is-done)
- [x] A public agent skill that uses it: [the copper of a board](https://github.com/octoco-ltd/hardware-agent-skills/blob/master/skills/pcb-routing/COPPER.md), tested with and without

**Solver 2, alternating current: all fifteen use cases work.** Each is tested against a reference result, and every result has an error bound ([SOLVERS.md](SOLVERS.md#2-alternating-current-in-copper)). The faults from the first review are all repaired.

- [x] Loops of tracks, vias, planes and components: resistance and inductance over frequency, voltage between two points, voltage induced in another loop, currents in copper that isn't driven
- [x] Automatic mesh size, an error bound for every result, a question file
- [x] Coils from their dimensions, ferrite behind a coil, wireless charging; comparison with measured coils
- [x] Which capacitor helps most, capacitance between nets, the board as an equivalent RLC network, which turns and widths give a wanted coil, an HTML view
- [x] PDN impedance against a target, for a load step; what "Made for agents first" asks for, in direct current too
- [x] A first review that tried to break it: 31 faults, each of them now a test. Also one round on speed: the largest board within a minute
- [x] The five later lines of "Made for agents first", in direct current too: no number that it can't vouch for, the question restated in the program's own words, refusals that name what is allowed, which source gave the answer, "can't tell" near a limit
- [x] A second review, to count. For one in thirty of its generated shapes the resistance was outside its error bound, nearly all of them above 5 MHz. The causes are repaired ([what we tried](docs/what-we-tried.md#alternating-current)), each with a test
- [x] The same count once more on the repaired version, with new shapes: none of 99 loops on real boards was outside its error bound, and 2 of 1,448 generated shapes were
- [x] A public agent skill that uses it: [loops and supplies](https://github.com/octoco-ltd/hardware-agent-skills/blob/master/skills/pcb-routing/LOOPS.md), tested without it, with it and with the nearest free tools

**Solver 3, circuits: every use case in the table works, and one of two reviews is done.** See [SOLVERS.md](SOLVERS.md#3-circuits) and [known limits](docs/limits.md#circuit-spice-netlists).

- [x] Netlists as ngspice, LTspice and PSpice write them. Unknown keywords are rejected by name
- [x] Operating point, transient, AC and noise analysis, `.meas`, each with an error bound
- [x] Stability from the circuit equations, loop gain with its margins, and the start-up margin of a crystal
- [x] Periodic steady state of switching converters, with stability, loop gain and losses
- [x] Component ratings and junction temperature; yield over tolerances; standard values for a target; what to change first
- [x] Manufacturers' models: 54 of the 57 we tried work, and 53 are in the test suite. MOSFETs with BSIM3 models are rejected
- [x] Models from datasheet values; S-parameter files; the board as a subcircuit; IBM's first power grid over time
- [x] An HTML view of the waveforms; JSON; `compare`
- [x] A first review with 1,880 generated circuits. 1.6% of their 24,000 values were outside the error bound, and some ordinary circuits were wrong without a warning. All 29 findings are repaired and tested, or listed in the known limits
- [ ] A second review, to count
- [ ] A public agent skill that uses it, tested with and without

## After the five: in people's hands

This is the goal behind all five solvers. It starts when the fifth solver is done, and it has its own definition of done:

| # | What | It works when |
|---|---|---|
| 1 | **One program for all five.** One question file, one kind of answer | Every use case can be asked through it, with the same answer as from the solver itself. Of [100 questions that engineers really asked](SOLVERS.md#what-people-need-and-which-solver-takes-it) it answers at least 80 right, and none wrong without a warning |
| 2 | **Tools for agents (MCP)**, on your own computer: check this board, what should I change, what if I change this, what got worse since the last version, show me. Each gives exactly what the program gives and works only in the folder you name. A long run shows its progress and can be stopped | An agent that has never seen this repository finds deliberate faults on a board with these tools, and more of them than without tools or with any other free tool. The test is public and can be repeated. A wrong answer without a warning counts heaviest. Boards without faults and questions that can't be answered are among the tasks, and somebody who didn't write the solver makes them. About five broad tools, not one for each solver |
| 3 | **One view of the board** where you switch between voltage, current, return paths, fields and heat, and click on the worst places. Signals over time beside it | It opens in any browser and on a phone, and every number in it is the solver's |
| 4 | **Will it pass the EMC test?** All five together: conducted noise, radiated emissions, discharges ([SOLVERS.md](SOLVERS.md#6-all-of-them-together-will-it-pass-the-emc-test)) | Its use cases have tests in `exam/`. On boards that somebody measured, the measured curve lies within the range it gives, and of two layouts it picks the better one |
| 5 | **Any project, without preparation.** From a bare KiCad file it proposes the supplies and the current of each part, from the circuit and the datasheets ([SheetsData](https://sheetsdata.com)), says what is a guess, and lets you correct it | Tried on at least 10 open boards that we never used. We record for how many it gives a useful answer without help, and how many minutes it takes from nothing to that answer |
| 6 | **Easy to start.** One line to install, one example that works | Somebody who doesn't know it has an answer for their own board within 10 minutes |

After these six we work on speed again, where people turn out to wait. We also want to try a free autorouter. One solve gives the value of extra copper at every point of the board, and a router can use that as a cost. So far we have found no board router that takes the real voltage drop or the current loop into account.

The next field is then [designing a radio](SOLVERS.md#7-later-designing-a-radio), from the front end to its range.

## The idea

**A solid base, and solvers that the agent extends itself.** One program for everything would be slow and never finished. One program for each question would be wrong too often. So there are three levels:

1. A small base that is always right: reading a board, meshing the copper, solving large sets of equations.
2. One solver for each kind of physics on top, each short enough for an agent to read in one go.
3. For an unusual board, the agent changes the solver. FTLC builds it in under a second: 0.10 s for `net`, 0.35 s for `dc` and 0.56 s for `ac` (FTLC 0.6.2 with `-O3`, Apple M3 Pro). The changed solver has to pass the same test suite before its answer counts. That is the safety net for this approach.

**What should make these solvers worth using.** Board tools are now written in weeks, many of them by agents. Since the autumn of 2026 there are free ones for voltage drop, PDN impedance, heat and fields, and some have tools for agents, limits and error estimates. A new feature is therefore not an advantage for long. Four things take longer to copy, and we show them instead of claiming them:

- You can rely on the results, and anybody can check that. Every result has an error bound, the currents or heat must add up, and a public test suite with reference results checks that what the solvers say is true. Injected faults test the suite itself. Agents that use the solvers are compared with agents that use something else, on the same tasks ([After the five](#after-the-five-in-peoples-hands), line 2).
- It answers "what should I change?" as well as "is it good?". For one extra solve, the maths gives the effect of every track, via and component on the answer at once. The agent gets a ranked list ("widening this neck takes 40% off the drop"), with each change solved again.
- It can run thousands of variants. When only a few things change, the hard part of the calculation can be kept, and a search over widths, vias, capacitors and tolerances takes seconds. Speed counts there. In a conversation with an agent, nobody notices the difference between 0.2 s and 3 s.
- It judges against the limits of the real part, which [SheetsData](https://sheetsdata.com) knows for each chip. "The rail drops to 3.21 V" becomes "too low for U3, which needs 3.3 V minus 2%, page 7".

**Made for agents first.** People look at the HTML view, but agents ask the questions, hundreds of times a day. So every program has to:

- look before it solves. `--check` takes under a second. It shows what the program read, what it assumes, what is missing, and about how long the real run will take. An unexpectedly long run costs an agent more than a typo in the input.
- start short. The answer to one question fits on a screen. The rest is in the JSON, or comes when asked for. The help comes in sections too.
- judge, if you give it a limit. It prints "0.02 V too low" as well as "3.21 V", with an exit code of its own, so that a script can stop on it.
- give no number that it can't vouch for. A number with its error bound is fine, and the bound may be wide. Where the program can't give a bound, or the question doesn't fit the board, the answer is "can't tell" and what is missing. The verdict on a limit is also "can't tell" when the limit lies within the error bound. In [one study](https://arxiv.org/abs/2611.20595), agents that got a warning beside a wrong value still answered wrong in 70% of the cases, and in under 2% when the value was held back. Anybody who wants the number all the same asks for it with a separate option (`--anyway`).
- restate the question in its own words: what feeds what, which part draws nothing, what it assumed. A run that works but solves another problem is a common mistake. It happened with [41 to 60% of the runnable inputs](https://arxiv.org/abs/2605.09360) that language models wrote for one finite-element program.
- refuse clearly, and name what is allowed. It does so through the exit code and not in a remark, and lists the pins, nets or words that it does know.
- say what produced the answer. The board, the question and the program each leave a fingerprint in it. A solver that somebody changed says so in every answer, until it has passed the test suite.
- compare two versions of a board: what got better and what got worse, by pin and by part.
- remember what you accepted, and why. A place that somebody looked at and found good stays quiet until it gets worse.
- leave your board file untouched. A proposal goes into a copy.

**What it can't do.** An answer is only as good as its inputs. Copper thickness, laminate, a chip's internal circuit and the air around the board are often guesses. For an EMC test it can give the margin with its uncertainty, and where the trouble comes from. It doesn't replace the test house.

## When a solver is done

When a solver is done, we go on to the next one straight away. Five solvers that work are worth more than one that is perfect.

**A solver is done when all six points hold:**

1. It can model every use case in its table in [SOLVERS.md](SOLVERS.md), each with a test in `exam/`, and every test passes, on levels 1 to 4 of [the test suite](#the-exam) below.
2. Its answers can be trusted, by the rule in "When we stop looking for faults" below.
3. It says what to change first, with the effect of each change.
4. One of our [public skills](https://github.com/octoco-ltd/hardware-agent-skills) uses it. Agents do the same tasks without it, with it, and with the nearest free tool that runs without a window. One round of that.
5. Its answer comes as text, as JSON and as an HTML view, and it does what "Made for agents first" says. (The parts for that are made with solver 2, and direct current gets them then. Direct current stays finished in the meantime.) What it has in common with another solver is a shared part, by the rules in [SOLVERS.md](SOLVERS.md#what-they-share), so that what we build on top has to be made only once.
6. It is fast enough to use: the column "Fast enough to go on".

| Solver | Reference results it has to match | Fast enough to go on | Wanted later, when all five work |
|---|---|---|---|
| 1. Direct current | Those in the test suite now, within 0.5% | Small boards within 5 s each, the largest within a minute. **Reached** | 1 s, 10 s, and 0.1 s after one track changed; then 0.2 s, 1 s and 0.01 s |
| 2. Alternating current | The spread of the return current under a wire; loop inductance of a track over a plane; resistance of a wire and a strip as the frequency rises; a supply with its capacitors: within 2%. The return current on the Gander board, as an earlier solver calculated it ([boards/](boards/README.md)). The same boards in another program | One frequency: small boards within 5 s, the largest within a minute | 1 s and 10 s; then 0.2 s and 1 s |
| 3. Circuits | The same circuit in ngspice and in Xyce's own tests, with the same models: within 0.1% once it has settled, within 1% at every moment of a start-up or a load step. IBM's grids over time, as exactly as the published answers are given | The start-up of a converter within 10 s; 1,000 variants of a small circuit within a minute | Faster than ngspice on the same circuit; 1 s and 10 s; then 0.1 s and 1 s |
| 4. Fields: high-speed tracks | A track between two planes (exact), over one plane, and pairs of them: within 1% | 1 s for a cross-section | 0.1 s, then 0.01 s |
| 4. Fields: radio | Resonances of a closed metal box (exact) within 0.5%; a dipole and a patch antenna; the same boards in openEMS; **and at least one board that somebody measured** | A small antenna within 5 minutes | 10 s, then 1 s |
| 5. Heat | A disc, a fin, parallel rods and a pulse into a thick block: within 1% of the temperature rise. Test boards from datasheets and published measurements of tracks: within 15% of the rise. **And at least one board that somebody measured** | Steady state: small boards within 5 s, the largest within a minute. A warm-up within ten times that | 1 s and 10 s; then 0.2 s and 1 s |

"Small boards" are the four in [boards/](boards/README.md), with 2 and 4 layers. Times are for a machine with 4 cores.

The reference results for solvers 2 to 5 were set before the first line of each was written. They may get stricter. They may only be relaxed with the reason written here. The times were relaxed once, on 31 December 2026, because we were working on a tenth of a second for one board while four solvers had yet to be written.

**When we work on speed.** Speed is why these solvers exist, but the big steps come from the method: fewer mesh cells, fewer iterations, keeping what didn't change. So we work on it only:

- when a solver is too slow to go on, by the table, or
- when one change should make a whole answer at least twice as fast. One round for each solver, not more.

Everything else goes on a list in [docs/results.md](docs/results.md), for when people use all five and we see what they wait for. A better time is never a reason to stay with a solver, and it doesn't count as progress. Use cases that work and wrong answers that were repaired do count.

**When we stop looking for faults.** We added this rule because every review found new ones. A reviewer who didn't write the solver tries to break it with at least 1,000 new shapes, in small and in large nets, and with every net of the real boards. The solver is good enough when

- on the real boards no answer is outside its error bound,
- of the generated shapes at most 1 in 100 is, and none by more than 1%.

A solver gets two of these reviews: one to find faults, and one to count after the repairs. If more than that is left after the second, we repair what can happen on an ordinary board. A wrong answer without a warning there always comes first. The rest goes into [docs/limits.md](docs/limits.md), with how often and how far, and we go on. Every fault that was found becomes a test.

**When something can't be had.** Two things could keep us at one solver forever, so they have an end too:

- Nobody has published a reference result. Measured boards that come with their layout are scarce. We search for one round. If there is none, we compare with another program, and both the answer and the limits say "not yet compared with a measurement". The search stays open.
- A use case doesn't work after three rounds. The solver then refuses that question and says why, it goes into the limits, and we go on. At most one for each solver, and never the first two in its table, because those are why the solver exists.

## The exam

The exam is the test suite in `exam/`. Every solver has its own tests, from simple to very hard. They give three numbers: **how many answers are right, how long it took, and how often the solver said "I can't" instead of being wrong**. A wrong answer without a warning is the worst result there is.

1. **Formulas.** A strip, a ring, a wire over a plate: the exact answer is known.
2. **Other solvers.** The same case in ngspice, Xyce, openEMS, KiPI or circuitRF: how far apart, and how long each takes. None of them is right by definition. Where it matters, two that share nothing have to agree.
3. **Published answers.** Problems with a known solution, up to millions of points (below).
4. **Real boards.** The ones in `boards/`, then open-hardware boards from GitHub, from two layers to very dense. They have no reference result, so the solver must finish, the results must add up, and two mesh sizes must agree.
5. **Measured boards.** Only this level tests the physics as well as the maths. These boards are also the hardest to find.

Hold out a fifth of the tests, and look at those only before a release. Otherwise we tune to the test suite.

| Reference results | For solver | State |
|---|---|---|
| [IBM power grids](https://web.ece.ucsb.edu/~lip/PGBenchmarks/ibmpgbench.html): networks with their solutions | 1, 3 | In the test suite: grids 1 to 4 and 6. Grid 5 is held out |
| [Xyce's own tests](https://github.com/Xyce/Xyce_Regression) | 3 | That repository has 201 folders of expected results. Not opened yet |
| ngspice | 3 | To run beside ours. Not installed yet |
| [openEMS](https://github.com/thliebig/openEMS) | 2, 4 | To run beside ours. Not installed yet |
| [KiPI](https://github.com/drewsum/KiPI), which reads KiCad boards | 1, 2, 5 | To run beside ours on the same boards: voltage drop, PDN impedance, heat. Not installed yet |
| [Palace](https://github.com/awslabs/palace) | 4 | The second opinion next to openEMS. Not installed yet |
| [circuitRF](https://github.com/potatobeanradio/circuitRF) (MIT), which reads KiCad boards and runs without a window | 2, 4, 5 | To run beside ours on the same boards: PDN impedance, track impedance, heat. Not installed yet. Its test data names published formulas and examples. We use those, not its numbers |
| [scikit-rf](https://github.com/scikit-rf/scikit-rf) and [IEEE 370](https://opensource.ieee.org/elec-char/ieee-370) | 4 | To check for measured boards that come with their layout |
| [A master's thesis from Chalmers](https://odr.chalmers.se/bitstreams/feaba1a8-7ebe-425c-ac44-2707e5485e9a/download), 2026: boards built and measured, voltage drop and temperature | 1, 5 | Found, not read. Check whether it gives the layouts |
| Thermal resistance in datasheets, measured on standard test boards | 5 | Which boards they used has to be checked for each part |
| The small boards, with results from our earlier solvers | 1, 2, 4, 5 | In [boards/](boards/README.md) |
| Complex open boards: Jetson AGX Thor and VME WREN from KiCad's demos, Thunderscope, ButterStick, Zynq and Olimex modules, bitaxe, an ESC | 1, 2, 4, 5 | 14 in [exam/boards.tsv](exam/boards.tsv), 4 to 12 layers; three held out. KiCad's design rule checker gives the reference for connectivity |

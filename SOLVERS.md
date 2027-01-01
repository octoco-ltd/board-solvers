# What each solver has to be able to model, and what they share

**The aim is most of what anybody needs a solver for when they develop a circuit board or an embedded product.** The tables below are how we test that, not where it ends.

## What people need, and which solver takes it

| Area | Typical questions | Solver | Not in a table yet |
|---|---|---|---|
| Power on the board | Is this track wide enough? Does the chip still get its voltage? Which capacitors? | 1, 2 | |
| Converters and batteries | Does it start, is it stable, how much ripple, what gets lost in the switch? How long does the battery last? | 3, with 1, 2 and 5 | A coil round a core: saturation and losses. Hours of battery life in one run |
| Signals | Which width gives 90 ohm? Does this line ring? Is there time enough? | 4, with 3 | Eye diagrams with the makers' own models of a pin (IBIS) |
| Analog and sensors | Noise, filters, settling, worst case over tolerances. A touch pad, a coil or a bridge as a sensor | 3, with 2 | The field of a magnet |
| Radio and wireless power | Antenna, matching, a hand or a case close by, charging coils, NFC | 4, 2, 3 | How far it reaches, and designing the radio itself: [later](#7-later-designing-a-radio) |
| Heat | How warm, how much current, does it need a heat sink, a case with or without air | 5, with 1 | |
| EMC and rough handling | Emissions, discharges, surges, a radio next to it | All five | |
| High voltage | Where is the electric field strongest? | 2 (what gives capacitance gives this too) | All of it |

**Not here:** strength, vibration and drop, sound, flowing water or air in detail, what the firmware does, and drawing boards. Other tools are made for those.

**How we know that it is most of it.** We collect 100 questions that engineers really asked, from public forums, makers' application notes and our own boards: in our own words, with a link, spread over the areas as they come.
Whoever builds the solvers doesn't choose them, and a third is kept aside. Questions that fall under "not here" are counted apart, so that we see what we leave out. After each solver we count: answered right,
refused with a reason, wrong. **The aim is 80 of 100 right and none wrong without a warning.** What is
missing most often is built next, within the order of the solvers, before anything that only seemed a good idea. It never holds up a solver that does what is in its table. The last column above is a guess until we have counted.

**First count, 31 December 2026,** with direct current only: 1 of the 67 open questions right, none wrong, the rest can't be asked yet. About 50 of them are about circuits: which resistor, does this converter work, will this
transistor switch. So circuits come right after alternating current. These questions lean towards beginners, because several makers' sites couldn't be read; fast signals, radio and EMC are too few among them.

[GOAL.md](GOAL.md) has the order and the finish line. This is the list behind it. **A solver is done when every line of its table
says yes**, each with a case in the exam, and GOAL.md's six points hold. Where the lines come from: what our
[public skills](https://github.com/octoco-ltd/hardware-agent-skills) ask an agent to check, and what our own boards needed.

A new use case is a new line: send one with the form *Something it can't do yet*. Several came from looking at what others can do, such as [circuitRF](https://github.com/potatobeanradio/circuitRF), an open program
for designing radio circuits and boards by hand and with agents. We took ideas from it, no code.

## 1. Direct current in copper

| Use case | How we know it is right | Now |
|---|---|---|
| Voltage at every pin, for many loads at once | Formulas; our boards in very fine cells | yes |
| What gets lost in the copper | The same | yes |
| Pins that no copper joins | KiCad's own checker, 11 boards | yes |
| What a sense pin really sees at a shunt | A strip with four contacts, by formula | yes |
| Current through every via, and in the narrowest place of every track | Kirchhoff in trees and forks, vias in a circle, a loop, a neck, the area round a pad; six boards, against a run five times as precise | yes |
| From source to load and back: supply, fuse or shunt in between, ground | 40 random circuits of strips known by formula, with diodes; four real boards, against a run five times as precise | yes |
| How evenly the pins of a connector share a current | Two known paths in parallel; the pins of three real boards | yes |
| Warm copper, and other thicknesses of copper and plating | The formula for copper's resistance at a temperature | yes, one temperature for the whole board in each state; warmer in one place than another comes with solver 5, heat |
| How a part holds on to the copper: the metal on its pads, the leg in its hole | Tracks and discs with parts on them, and legs of any metal, by formula | yes |
| Nets joined on purpose (net ties) | A track over a tie, by formula | yes |
| What to change first | Change it in the file, solve again, and get what was promised; in small nets every other change is tried too, also where the voltage passes zero; a second via keeps clear of other holes. In one net and through a whole circuit | yes |
| The same after one change | Word for word the same as from nothing | yes |
| A picture of voltage and current | Read back from the page: by formula, and at the pins of four boards | yes |

## 2. Alternating current in copper

For boards much smaller than the wavelength: up to about 100 MHz for most. Above that it says so and points to 4.

| Use case | How we know it is right | Now |
|---|---|---|
| Where the return current flows under a track, and its detour round a gap in the plane | A wire over a sheet, by formula; the answers an earlier solver of ours gave for our board Gander ([boards/](boards/README.md)) | yes |
| Inductance of a loop: a converter's switching loop, a gate drive, a capacitor and its chip | A track over a plane, a rectangle of wire, a pair of vias, by formula | yes |
| Resistance that rises with frequency | A round wire (exact), a strip, two strips side by side (published) | yes |
| What a chip's supply pin sees over frequency, with its capacitors, their own losses and what they lose under voltage | Known networks; the spreading of current between two planes, by formula | yes; you give the farads that are left under voltage |
| Which capacitor or via helps most, and which can go | Leave it out, solve again | yes |
| What one loop induces in another: a converter in a sensor or a microphone line | Two loops, by formula | yes |
| Voltage between two places of the ground | The same loop, measured at two points | yes |
| Capacitance between any two nets, a touch pad among them | Plates, a track over a plane and between two, by formula | yes; one laminate, no solder mask |
| A coil, drawn on a board or only given by its measures (turns, width, gap, layers, round or square): inductance, losses over frequency, how good it is (Q) | Published formulas for round and square spirals; measured coils | yes; two measured coils within 1% in henries, 6% in ohms |
| Two coils: how much one feels of the other, further apart and shifted | Two rings, by formula (exact); a pair that somebody measured | yes |
| A coil with a sheet of ferrite or metal behind it, such as a battery | A ring over a thick block of ferrite and over a perfect conductor, by its mirror image (exact) | yes; the sheet goes on for ever to the sides, and loses nothing |
| Wireless charging: which capacitors make both coils resonate, and how much of the power can come across | The best possible link, by formula, with the losses that each coil makes in the other; the same coils with those capacitors and that load; worked examples in the makers' datasheets | yes, but not yet against a maker's example |
| The other way round: which turns and widths give this inductance in this space | Put the answer in again | yes |
| The board as a small network of R, L and C, for the circuit solver | The network gives the same answer as the board | yes, as a SPICE subcircuit |
| Is the supply good enough when the load jumps: how many ohms are allowed, how much room is left at each frequency, which two parts make each peak, and does a converter's frequency or a multiple of it fall on one | The allowed ohms are the allowed dip over the jump; the peak of two capacitors side by side, by formula | yes |

## 3. Circuits

How we build it, and what to try first: [docs/next-solvers.md](docs/next-solvers.md#circuits).

| Use case | How we know it is right |
|---|---|
| Steady state, filters, noise | ngspice, Xyce's own tests |
| Start-up, inrush, ripple, a load that jumps, a short | The same; IBM's grids over time |
| Is a converter stable, and by how much | Known loops; the maker's example |
| Diodes, transistors and amplifiers with the makers' own models | ngspice with the same model |
| Worst case over all tolerances, supplies and temperatures: thousands of variants. How many of a hundred boards will work, how sure that number is, which tolerance decides it, and the worst one to look at again | Every corner of a small circuit; a divider, by formula; parts that vary together |
| The other way round: which resistor, capacitor, coil or whole filter gives what I want, from the values that one can buy, with their losses and tolerances | Put the answer in again; the maker's worked example; published tables of filters |
| Does any part get more than it can take: volts, amps, watts and for how long, also at start-up and in a short | Charging a capacitor through a resistor, by formula; the safe area in a MOSFET's datasheet |
| Does the crystal start, and with how much to spare | The amplifier's negative resistance, by formula; makers' worked examples |
| A part without a model, from the numbers in its datasheet: LED, optocoupler, MOSFET, regulator | The curves in that same datasheet |
| The board as part of the circuit: R, L, C from 1 and 2; S-parameters from a file, and from 4 once that is there | The parts one by one |

## 4. Fields

How we build it, and what to try first: [docs/next-solvers.md](docs/next-solvers.md#fields).

**First fast tracks: the cross-section.**

| Use case | How we know it is right |
|---|---|
| Impedance of a track: outside, inside, with ground beside it, under solder mask | Between two planes: exact. The rest: published formulas |
| Differential pairs: both impedances | Between two planes: exact |
| The other way round: which width and gap give 90 ohm on this stackup | Put the answer in again |
| Delay and losses over frequency, rough copper included | Formulas; measured lines |
| Every fast track of a board in one go: where it leaves its target, where the plane under it stops or changes, and which width repairs it | Boards with planted faults; the same places one by one |
| Delay from pin to pin, and the difference within a pair or a bus | Lengths that are known |
| Crosstalk between neighbours | Coupled lines, by formula |
| A whole connection as S-parameters | Measured boards that come with their layout (IEEE 370, scikit-rf) |

**Then radio and emissions: the full field.** On the surface of the copper or in time: [measuring decides](docs/next-solvers.md#fields).

| Use case | How we know it is right |
|---|---|
| Antenna on a board: match, bandwidth, efficiency, direction, with this ground and this case round it | Dipole and patch; openEMS; one measured antenna |
| Which parts match it | The matched antenna, solved again |
| Vias, connectors and gaps in a plane, for fast signals | openEMS; measured boards |
| Resonances of planes and of a metal case | A closed box: exact |
| What radiates, and which of two layouts radiates less | A small loop and a short wire, by formula |
| A shield with slots | openEMS |
| A cable that leaves the board | A wire over a metal floor, by formula; openEMS |
| Any body, with a board or without one: metal, plastic, ferrite, water, skin, of any shape, from its measures or an STL file, with any source | A ball of metal and a ball of plastic in a wave: exact (Mie) |

## 5. Heat

How we build it, and what to try first: [docs/next-solvers.md](docs/next-solvers.md#heat).

| Use case | How we know it is right |
|---|---|
| Temperature of every part, from its losses, the copper and the air | A disc and a fin, by formula; test boards in datasheets |
| How much current a track or a via can carry | Published measurements of tracks (IPC-2152) |
| Inside a chip, from its datasheet's figures | The maker's own test board |
| Vias under a hot part | Parallel rods, by formula |
| Pulses and start-up | A thick block, by formula; pulse curves in datasheets |
| A sensor that gets warm from its neighbours; a slot between them | Fern, our plant monitor ([boards/](boards/README.md)), and boards like it, measured |
| In a case, with or without a fan | One measured case |
| Warm copper loses more, so it gets warmer: together with 1 | A track, by formula |
| The board as a small network of heat, for the circuit solver: how much each part warms the others, how fast, and whether one runs away | The network gives the same answer as the board; two sources on a slab, and the point where it runs away, by formula |

## 6. All of them together: will it pass the EMC test?

No new physics: the circuit makes the noise (3), the copper and its loops carry it (1, 2), and cables and planes send it out or pick it up (4). It comes after the five, because it needs them all.

| Use case | How we know it is right |
|---|---|
| Noise that goes back into the supply cable or the mains, 150 kHz to 30 MHz, through the network that the standard puts there | That network's own impedance and the spectrum of a switching edge, by formula; makers' demo boards with a measured curve |
| What the board, its loops and its cables radiate, 30 MHz to 1 GHz and up, at 3 and 10 m | A small loop, a short wire and a cable over a floor, by formula; boards measured by their makers, such as [one converter in two layouts](https://www.analog.com/en/resources/technical-articles/reducing-radiated-emi-for-the-cispr32compliant-nanopower-buck-converter-with-the-max38643.html) (found, not read yet) |
| What the test receiver would show: peak, quasi-peak and average | Trains of pulses, for which the standard gives the reading |
| Against the limit (CISPR 32, [FCC part 15](https://www.ecfr.gov/current/title-47/chapter-I/subchapter-A/part-15), and others as a table that anybody can add): how much room is left, and how sure that is | The room that was measured on the boards above |
| A discharge from a finger, bursts and surges: what arrives at each pin, against what the chip can take | The standard's own pulse into a network, by formula |
| A radio field from outside: what it induces in tracks and cables | A loop and a wire in a plane wave, by formula |
| What to change first: a filter, a capacitor, a loop, a cable, a shield | Change it, solve again |

**What it says, and what it doesn't.** Not "passes", but for example "14 dB of room, give or take 8: likely to pass", "too close to call" or "likely to fail, because of this loop at 78 MHz". The give or take comes from boards that were
measured, and it stays wide until we have enough of them. A test house decides. This is for getting there once instead of three times.

## 7. Later: designing a radio

This comes when the five and what people use them through are done. It isn't part of that finish line. It gets known answers, limits and an order of its own then; this is the list to start from.

| Use case | How we could know it is right |
|---|---|
| A whole front end from the makers' files: amplifier, filter, switch, antenna. Gain, match, and whether it can start to oscillate | scikit-rf; the stability of a two-port, by formula |
| Noise from the antenna to the receiver, and the weakest signal it still hears | A chain of stages, by formula |
| Strong signals: when an amplifier runs out, its harmonics, and what two tones make of each other | A curve of three terms, by formula; ngspice, run for a long time |
| Power amplifiers: which load gives the most power, and which the most efficiency | Ideal classes, by formula; makers' measurements |
| Oscillators and their noise | Published circuits |
| Filters, couplers and dividers drawn in copper, and matching for several bands | Published designs with their measurements |
| Several antennas together, and where they point | The pattern of a row of them, by formula |
| How far it reaches: over ground, through walls, in a building | The examples that ITU publishes with its models |
| How much of the field a body beside it takes up (SAR) | The published values for a dipole beside a flat phantom |
| Modulated signals: how many errors arrive | Noise alone, by formula |

**What has to stay open for it now,** and costs nothing extra: a part's model says only which amps and which charge go with which volts, so that steps in time, small signals and, later, a steady state worked out in
harmonics all use the same one. S-parameters go in and out as files (Touchstone). The shared equations can become complex. And fields takes any shape.

## A question that is in none of the tables

Two of the five aren't tied to boards: **fields** takes any shape of any material with any source, and **circuits** takes any network. What those can't do in reasonable time, an agent builds from the parts below.

**Nobody covers:** a promise that a product passes at the test house, distances for safety (a rule of geometry, KiCad checks it), and
anything mechanical.

## What they share

| Part | What it does | For | State |
|---|---|---|---|
| Where copper comes from | A KiCad file, or a shape from its measures (a coil, a strip), becomes the same copper, pads, vias and layers | all | `src/parts/board.hpp` for KiCad, `src/parts/shapes.hpp` for coils, areas and tracks from their measures. Lacks: the laminate's electric values, values of parts |
| Cells | Cuts any copper into cells that are small only where they must be, holes and layers joined | 1, 2, 5, and capacitance | `src/parts/cells.hpp`: it only knows how well copper and solder conduct |
| Which thing it is | Is there copper at a point, to which track, via, pad or area does it belong, and which tracks are one route | 1, 2, 5 | `src/parts/things.hpp`, knows no physics |
| Equations | Millions of unknowns, and how certain the answer is | all but the full field | `src/parts/sparse.hpp`, for real numbers. 2 does with those: its real and its imaginary part go through the same factors together. 3 and 4 may need complex ones |
| Threads | One crew for the whole program: long jobs side by side, and who is free helps the longest one first | all | `Team` in `src/parts/threads.hpp` |
| Until it is sure | Solves, sees where it is unsure, cuts finer there, says how far off it can be | 1, 2, 5 | Works, but inside `src/dc/copper.hpp` |
| Memory | Only what changed is worked out again | all | `src/parts/remember.hpp`, knows no physics |
| What to change first | Which track, via or part the answer hangs on | 1, 2, 3, 5 | `src/dc/why.hpp`, for direct current |
| The question | One file: which pins, currents, parts, frequencies, temperatures | all | `src/parts/question.hpp`: currents, supplies, ohms, diodes and loads, how warm the copper is, plating, legs, the metal on pads |
| Circuit | What sits between the nets decides the currents, together with the copper | 1, 2, 3, 5 | `src/dc/circuit.hpp`, for direct current: each net is worked out once for 1 A into each of its pins, and the circuit adds those up |
| Limits | What is allowed at a pin, part or track, from the question or a datasheet: how much room is left, and an exit code of its own when there is none | all | `src/parts/limits.hpp`: volts, ohms, amps and degrees are all just a number against a limit. Also what somebody accepted, and why |
| Two answers side by side | What got better or worse from one version of a board to the next. It pairs pins and parts by name, never by what lies near, and says what it couldn't pair | all | `src/compare.cpp`, from the JSON of any solver |
| The question in the program's words | What each line of the question came to, and what looks odd in it; and whether anybody can vouch for an answer on this board | all | `src/parts/words.hpp` |
| What answered | Fingerprints of the source, the board and the question, and whether that source passed the exam | all | `src/parts/answered.hpp` and `tools/ftlc` |
| A quick look | What was read, what is taken for granted, what is missing, how long it will take, before anything is solved | all | `src/parts/look.hpp` |
| How every program behaves | Help in pieces, an answer that fits on a screen, never a word written over a board | all | `src/parts/tool.hpp`, `src/parts/facts.hpp` |
| Materials | Copper, plating, laminate, over temperature and frequency | all | A few constants |
| Everything feels everything | Each cell feels every other by one over the distance, without adding up all pairs. The same sum gives magnetic coupling **and** capacitance | 2, 4 | `src/parts/coupling.hpp`, knows no physics: squares of any size on flat sheets, within 0.06%; 370,000 of them in about 0.2 s |
| Steps in time | | 3, 4, 5 | To be made |
| Answer | Every line that a solver says, as text and as JSON, written once | all | `src/parts/facts.hpp`, knows no physics |
| Picture | Values at points on every layer, and the page round them | all | `src/parts/drawing.hpp` and `src/parts/page.hpp`, knows no physics; `src/dc/picture.hpp` and `src/ac/picture.hpp` fill it in |
| The exam | Known answers, time, and whether a broken solver is noticed | all | `exam/run` |

**How the code is laid out**

```
src/dc.cpp  src/ac.cpp  ...    the programs, about a page each: read the question, call the solver, print the answer
src/dc/  src/ac/  ...          what only that solver needs: its physics
src/parts/                     what they share: knows no physics
```

It goes one way only: a program uses a solver, a solver uses parts, a part uses other parts. A solver uses another one only by asking it a question, as heat asks direct current what gets lost.
The exam checks this from the `#include` lines, so it stays true.

**Rules for the shared parts**

1. A shared part knows no physics: the cells don't know what a volt is. What is special to one solver stays in that solver.
2. It has cases of its own in the exam. When it changes, the exam of **every** solver that uses it runs.
3. It becomes a part when the second solver needs it, not before. A guess at what the next one wants is usually wrong.
4. No solver may get more than a tenth slower because a part became shared.
5. **Where the copper comes from has nothing to do with what is asked about it.** A coil from its measures and a board from KiCad become the same thing. So every solver works on both, and a new file format
   is one new reader.
6. **Every solver is one function**: a question in, facts out. The program round it only reads and prints. Then a command line, a tool for agents and a page can all ask the same solver.
7. A file can be read in one go. More than about a thousand lines is usually two parts in one.
8. Two things that only look alike stay two. If sharing makes one of them slower or harder to follow, don't, and say why here.

**What is still in one piece:** "until it is sure" of direct current sits in `src/dc/copper.hpp`. 2 has its own in `src/ac/sure.hpp`, because the two look for other things: one for heat that is missed, the
other for how much the current changes from cell to cell. "What to change first" (`src/dc/why.hpp`) becomes a part when 2 needs it, and what happens at an edge (`src/ac/edge.hpp`) when 4 does.

**How we know that it works.** The parts are good when somebody can build with them what we never thought of. So after solver 2, and once more after 5, an agent that has never seen this repository gets a question
that is in none of the tables but has a known answer (say, a current sensor that is a coil printed on a board), and builds a solver for it from the parts. We write down whether it was right, how many
lines were new, how long it took, and what got in the way. That last list is the next thing to repair. The way there is described in `docs/your-own-solver.md`, with one example of less than a
hundred lines.

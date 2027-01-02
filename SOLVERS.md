# Use cases and code structure

The solvers should cover most of what anybody needs a solver for when developing a circuit board or an embedded product. The tables below are how we test that, and the aim goes beyond them. The code that the solvers share is described [further down](#what-they-share).

## What people need, and which solver takes it

| Area | Typical questions | Solver | Not in a table yet |
|---|---|---|---|
| Power on the board | Is this track wide enough? Does the chip still get its voltage? Which capacitors does it need? | 1, 2 | |
| Converters and batteries | Does it start, is it stable, how much ripple, what are the switching losses? How long does the battery last? | 3, with 1, 2 and 5 | Inductors with a core: saturation and core loss. Hours of battery life in one run |
| Signals | Which width gives 90 ohm? Does this line ring? Is there enough timing margin? | 4, with 3 | Eye diagrams with the manufacturers' own pin models (IBIS) |
| Analog and sensors | Noise, filters, settling, worst case over tolerances. A touch pad, a coil or a bridge as a sensor | 3, with 2 | The field of a magnet |
| Radio and wireless power | Antenna, matching, a hand or an enclosure close by, charging coils, NFC | 4, 2, 3 | Range, and the design of the radio itself: [later](#7-later-designing-a-radio) |
| Heat | How hot does it get, how much current can it carry, does it need a heatsink, an enclosure with or without airflow | 5, with 1 | |
| EMC and robustness | Emissions, ESD, surges, a radio transmitter next to it | All five | |
| High voltage | Where is the electric field strongest? | 2 (the capacitance calculation gives this too) | All of it |

**Out of scope:** mechanical strength, vibration and drop, sound, detailed flow of water or air, what the firmware does, and board layout itself. Other tools are made for those.

**How we measure the coverage.** We collect 100 questions that engineers really asked, from public forums, manufacturers' application notes and our own projects. We write them in our own words, with a link, and leave the mix of areas as we find it. Whoever builds the solvers doesn't choose the questions, and a third is held out. Questions that are out of scope are counted separately, so that we see what we leave out.

After each solver we count the questions that were answered right, refused with a reason, and answered wrong. **The aim is 80 of 100 right and none wrong without a warning.** What is missing most often is built next, within the order of the solvers, before anything that only seemed a good idea. This never holds up a solver that does what is in its table. The last column above is a guess until we have counted.

**First count, 31 December 2026,** with direct current only. Of the 67 questions that aren't held out, 1 was answered right and none wrong. The rest can't be asked yet. About 50 of them are about circuits: which resistor, does this converter work, will this transistor switch. So circuits come right after alternating current. These questions lean towards beginners, because several manufacturers' sites couldn't be read. High-speed signals, radio and EMC are under-represented.

[GOAL.md](GOAL.md) has the order of the solvers and the definition of done. **A solver is done when every row of its table says yes**, each with a test in `exam/`, and the six points in GOAL.md hold. The rows come from what our [public skills](https://github.com/octoco-ltd/hardware-agent-skills) ask an agent to check, and from what our own projects needed.

To add a use case, open an issue with the *Feature request* form. It becomes a new row here. Several rows came from looking at what other tools can do, such as [circuitRF](https://github.com/potatobeanradio/circuitRF), an open program for designing radio circuits and boards by hand and with agents. We took ideas from it, no code.

## 1. Direct current in copper

| Use case | Reference | Now |
|---|---|---|
| Voltage at every pin, for many loads at once | Formulas; three small boards with a very fine mesh | yes |
| Copper loss | The same | yes |
| Pins that no copper connects | KiCad's design rule checker, 11 boards | yes |
| Voltage that a sense pin really sees at a shunt | Formula for a strip with four contacts | yes |
| Current through every via, and at the narrowest place of every track | Kirchhoff's law in trees and forks; vias in a circle, a loop, a neck, the zone round a pad; six boards, against a run at five times the precision | yes |
| From source to load and back: supply, fuse or shunt in between, ground | 40 random circuits of strips with known formulas, with diodes; four real boards, against a run at five times the precision | yes |
| How evenly the pins of a connector share a current | Two known paths in parallel; the pins of three real boards | yes |
| Copper temperature, and other thicknesses of copper and plating | The formula for copper's resistance at a temperature | yes, one temperature for the whole board in each state. Local differences come with solver 5, heat |
| How a component connects to the copper: the metal on its pads, the lead in its hole | Formulas for tracks and discs with components on them, and for leads of any metal | yes |
| Nets joined on purpose (net ties) | Formula for a track over a tie | yes |
| What to change first | The change is made in the board file and solved again, and has to give the predicted result. In small nets every other change is tried too, also where the voltage passes zero. A second via keeps clear of other holes. In one net and through a whole circuit | yes |
| The same after one change, with the cache | Word for word the same as a run from scratch | yes |
| A 3D view of voltage and current, and images of it | Values and directions read back from the page: formulas, and the pins of four boards. Colours read back from an image, against the scale in it: formulas | yes |

## 2. Alternating current in copper

This solver is for boards much smaller than the wavelength, which means up to about 100 MHz for most boards. Above that it says so and points to solver 4.

| Use case | Reference | Now |
|---|---|---|
| Where the return current flows under a track, and its detour round a gap in the plane | Formula for a wire over a sheet; our earlier solver's results for the Gander board ([boards/](boards/README.md)) | yes |
| Loop inductance: a converter's switching loop, a gate drive, a capacitor and its chip | Formulas for a track over a plane, a rectangle of wire, a pair of vias | yes |
| Resistance that rises with frequency | A round wire (exact), a strip, two strips side by side (published) | yes |
| PDN impedance at a chip's supply pin over frequency, with its capacitors, their ESR, and the capacitance they lose under DC bias | Known networks; formula for the spreading of current between two planes | yes; you give the capacitance that is left under bias |
| Which capacitor or via helps most, and which can be left out | The same board without it, solved again | yes |
| Voltage that one loop induces in another, such as a converter in a sensor or a microphone line | Formula for two loops | yes |
| Voltage between two points of the ground | The same loop, measured at two points | yes |
| Capacitance between any two nets, including a touch pad | Formulas for plates, and for a track over a plane and between two | yes; one laminate, no solder mask |
| A coil, drawn on a board or only given by its dimensions (turns, width, gap, layers, round or square): inductance, losses over frequency, Q | Published formulas for round and square spirals; measured coils | yes; two measured coils within 1% in inductance, 6% in resistance |
| Coupling between two coils, also further apart and shifted | Formula for two rings (exact); a measured pair | yes |
| A coil with a sheet of ferrite or metal behind it, such as a battery | A ring over a thick block of ferrite and over a perfect conductor, by its mirror image (exact) | yes; the sheet is infinitely wide and lossless |
| Wireless charging: which capacitors make both coils resonate, and how much of the power can be transferred | Formula for the best possible link, with the losses that each coil causes in the other; the same coils with those capacitors and that load; worked examples in manufacturers' datasheets | yes, but not yet against a manufacturer's example |
| The reverse: which turns and widths give a certain inductance in the space available | The result fed back in | yes |
| The board as an equivalent RLC network, for the circuit solver | The network gives the same answer as the board | yes, as a SPICE subcircuit |
| PDN impedance against a target, for a load step: the allowed impedance, the margin at each frequency, which two components make each peak, and whether a converter's frequency or a multiple of it falls on one | The target is the allowed dip divided by the load step; formula for the peak of two capacitors side by side | yes |

## 3. Circuits

Design notes, and what to try first: [docs/next-solvers.md](docs/next-solvers.md#circuits).

| Use case | Reference |
|---|---|
| Steady state, filters, noise | ngspice, Xyce's own tests |
| Start-up, inrush, ripple, a load step, a short | The same; IBM's grids over time |
| Is a converter stable, and with what margin | Known loops; the manufacturer's example |
| Diodes, transistors and amplifiers with the manufacturers' own models | ngspice with the same model |
| Worst case over all tolerances, supplies and temperatures: thousands of variants. The yield (how many of a hundred boards will work) and how certain it is, which tolerance decides it, and the worst variant to look at again | Every corner of a small circuit; formula for a divider; parts that vary together |
| The reverse: which resistor, capacitor, inductor or whole filter gives the result you want, from values you can buy, with their losses and tolerances | The result fed back in; the manufacturer's worked example; published filter tables |
| Does any part exceed its ratings: voltage, current, power and for how long, also at start-up and in a short | Formula for charging a capacitor through a resistor; the safe operating area in a MOSFET's datasheet |
| Does the crystal start, and with what margin | Formula for the amplifier's negative resistance; manufacturers' worked examples |
| A part without a model, from the numbers in its datasheet: LED, optocoupler, MOSFET, regulator | The curves in that same datasheet |
| The board as part of the circuit: R, L, C from solvers 1 and 2; S-parameters from a file, and from solver 4 once that is there | The parts one by one |

## 4. Fields

Planned. Design notes, and what to try first: [docs/next-solvers.md](docs/next-solvers.md#fields).

**First high-speed tracks: the cross-section.**

| Use case | Reference |
|---|---|
| Impedance of a track: outer layer, inner layer, with ground beside it, under solder mask | Between two planes: exact. The rest: published formulas |
| Differential pairs: both impedances (differential and common mode) | Between two planes: exact |
| The reverse: which width and gap give 90 ohm on this stackup | The result fed back in |
| Delay and losses over frequency, rough copper included | Formulas; measured lines |
| Every high-speed track of a board in one run: where it misses its target, where the plane under it stops or changes, and which width repairs it | Boards with deliberate faults; the same places one by one |
| Delay from pin to pin, and the skew within a pair or a bus | Tracks of known length |
| Crosstalk between neighbours | Formula for coupled lines |
| A whole connection as S-parameters | Measured boards that come with their layout (IEEE 370, scikit-rf) |

**Then radio and emissions: the full field.** The method is either a mesh on the surface of the copper (method of moments) or a time-domain simulation of the whole volume. [Measurements decide](docs/next-solvers.md#fields).

| Use case | Reference |
|---|---|
| Antenna on a board: match, bandwidth, efficiency, radiation pattern, with this ground and this enclosure round it | Dipole and patch; openEMS; one measured antenna |
| Which components match it | The matched antenna, solved again |
| Vias, connectors and gaps in a plane, for high-speed signals | openEMS; measured boards |
| Resonances of planes and of a metal enclosure | A closed box: exact |
| What radiates, and which of two layouts radiates less | Formulas for a small loop and a short wire |
| A shield with slots | openEMS |
| A cable that leaves the board | Formula for a wire over a metal floor; openEMS |
| Any body, with a board or without one: metal, plastic, ferrite, water, skin, of any shape, from its dimensions or an STL file, with any source | A metal sphere and a plastic sphere in a wave: exact (Mie) |

## 5. Heat

Planned. Design notes, and what to try first: [docs/next-solvers.md](docs/next-solvers.md#heat).

| Use case | Reference |
|---|---|
| Temperature of every component, from its losses, the copper and the air | Formulas for a disc and a fin; test boards in datasheets |
| How much current a track or a via can carry | Published measurements of tracks (IPC-2152) |
| Temperature inside a chip, from the figures in its datasheet | The manufacturer's own test board |
| Vias under a hot component | Formula for parallel rods |
| Pulses and start-up | Formula for a thick block; pulse curves in datasheets |
| A sensor that gets warm from its neighbours; a slot between them | Measurements on the plant monitor Fern ([boards/](boards/README.md)) and boards like it |
| In an enclosure, with or without a fan | One measured enclosure |
| Copper loss that rises as the copper heats up: together with solver 1 | Formula for a track |
| The board as an equivalent thermal network, for the circuit solver: how much each component warms the others, how fast, and whether one goes into thermal runaway | The network gives the same answer as the board; formulas for two sources on a slab and for the point where it runs away |

## 6. All of them together: will it pass the EMC test?

This needs no new physics. The circuit makes the noise (solver 3), the copper and its loops carry it (1, 2), and cables and planes radiate it or pick it up (4). It comes after the five solvers, because it needs them all.

| Use case | Reference |
|---|---|
| Conducted emissions: noise that goes back into the supply cable or the mains, 150 kHz to 30 MHz, through the line network that the standard prescribes (LISN) | That network's own impedance and the spectrum of a switching edge, by formula; manufacturers' demo boards with a measured curve |
| Radiated emissions of the board, its loops and its cables, 30 MHz to 1 GHz and up, at 3 and 10 m | Formulas for a small loop, a short wire and a cable over a floor; boards measured by their manufacturers, such as [one converter in two layouts](https://www.analog.com/en/resources/technical-articles/reducing-radiated-emi-for-the-cispr32compliant-nanopower-buck-converter-with-the-max38643.html) (found, not read yet) |
| What the test receiver would show: peak, quasi-peak and average | Pulse trains for which the standard gives the reading |
| Comparison with the limit (CISPR 32, [FCC part 15](https://www.ecfr.gov/current/title-47/chapter-I/subchapter-A/part-15), and others as a table that anybody can add): the margin, and how certain it is | The margin that was measured on the boards above |
| ESD from a finger, bursts and surges: what arrives at each pin, against what the chip can take | The standard's own pulse into a network, by formula |
| A radio field from outside: what it induces in tracks and cables | Formulas for a loop and a wire in a plane wave |
| What to change first: a filter, a capacitor, a loop, a cable, a shield | The change made and solved again |

**How it reports the result.** It never says "passes". It says, for example, "14 dB of room, give or take 8: likely to pass", "too close to call" or "likely to fail, because of this loop at 78 MHz". The give or take comes from boards that were measured, and it stays wide until we have enough of them. A test house decides. The aim is that you go there once instead of three times.

## 7. Later: designing a radio

This comes when the five solvers and the tools through which people use them are done. It isn't part of their definition of done. It will get its own reference results, limits and order then. This is the list to start from.

| Use case | Possible reference |
|---|---|
| A whole front end from the manufacturers' files: amplifier, filter, switch, antenna. Gain, match, and whether it can start to oscillate | scikit-rf; formula for the stability of a two-port |
| Noise from the antenna to the receiver, and the weakest signal it can still receive | Formula for a chain of stages |
| Strong signals: when an amplifier saturates, its harmonics, and the intermodulation of two tones | Formula for a polynomial of three terms; ngspice, run for a long time |
| Power amplifiers: which load gives the most power, and which the best efficiency | Formulas for ideal classes; manufacturers' measurements |
| Oscillators and their noise | Published circuits |
| Filters, couplers and dividers drawn in copper, and matching for several bands | Published designs with their measurements |
| Several antennas together, and where they point | Formula for the pattern of a linear array |
| Range: over ground, through walls, in a building | The examples that ITU publishes with its models |
| How much of the field a body beside it absorbs (SAR) | The published values for a dipole beside a flat phantom |
| Modulated signals: the error rate at the receiver | Formula for noise alone |

**What we keep open for it now,** at no extra cost. A component model says only which current and which charge go with which voltage. Time steps, small signals and, later, a steady state calculated in harmonics can then all use the same model. S-parameters go in and out as files (Touchstone). The shared equation solver can be extended to complex numbers. And the fields solver takes any shape.

## A question that is in none of the tables

Two of the five solvers aren't tied to boards: **fields** takes any shape of any material with any source, and **circuits** takes any network. What those can't do in reasonable time, an agent builds from the parts below.

**None of the solvers covers** a promise that a product passes at the test house, safety distances (a geometric rule, which KiCad checks), or anything mechanical.

## What they share

The numbers in the column "For" are the solvers above.

| Part | What it does | For | State |
|---|---|---|---|
| Copper import | A KiCad file, or a shape from its dimensions (a coil, a strip), becomes the same copper, pads, vias and layers | all | `src/parts/board.hpp` for KiCad, `src/parts/shapes.hpp` for coils, copper zones and tracks from their dimensions. Missing: the laminate's electrical properties, component values |
| Mesh | Cuts any copper into mesh cells that are small only where they must be, with holes and layers joined | 1, 2, 5, and capacitance | `src/parts/cells.hpp`: it only knows how well copper and solder conduct |
| Object lookup | Is there copper at a point, to which track, via, pad or zone does it belong, and which tracks are one route | 1, 2, 5 | `src/parts/things.hpp`, contains no physics |
| Equation solver | Millions of unknowns, and how certain the answer is | all but the full field | `src/parts/sparse.hpp`, for real numbers. Solver 2 manages with those: its real and its imaginary part go through the same factors together. Solvers 3 and 4 may need complex ones |
| Threads | One thread pool for the whole program. Long jobs run side by side, and a free thread helps the longest one first | all | `Team` in `src/parts/threads.hpp` |
| Mesh refinement | Solves, finds where the result is uncertain, refines the mesh there, and gives the error bound | 1, 2, 5 | Works, but inside `src/dc/copper.hpp` |
| Cache | Only what changed is calculated again | all | `src/parts/remember.hpp`, contains no physics |
| What to change first | Which track, via or component the answer depends on | 1, 2, 3, 5 | `src/dc/why.hpp`, for direct current |
| Question file | One file: which pins, currents, components, frequencies, temperatures | all | `src/parts/question.hpp`: currents, supplies, resistances, diodes and loads, copper temperature, plating, leads, the metal on pads |
| Circuit | The components between the nets determine the currents, together with the copper | 1, 2, 3, 5 | `src/dc/circuit.hpp`, for direct current: each net is solved once for 1 A into each of its pins, and the circuit adds those up |
| Limits | What is allowed at a pin, component or track, from the question or a datasheet: the margin, and an exit code of its own when there is none | all | `src/parts/limits.hpp`: volts, ohms, amps and degrees are all just a number against a limit. Also what somebody accepted, and why |
| Comparing two answers | What got better or worse from one version of a board to the next. It pairs pins and components by name, never by position, and says what it couldn't pair | all | `src/compare.cpp`, from the JSON of any solver |
| The question in the program's words | How the program understood each line of the question, and what looks odd in it; and whether it can vouch for an answer on this board | all | `src/parts/words.hpp` |
| Source of an answer | Fingerprints of the source code, the board and the question, and whether that source passed the test suite | all | `src/parts/answered.hpp` and `tools/ftlc` |
| Quick check (`--check`) | What was read, what is assumed, what is missing and how long it will take, before anything is solved | all | `src/parts/look.hpp` |
| Command-line behaviour | Help in sections, an answer that fits on a screen, and never writing over a board | all | `src/parts/tool.hpp`, `src/parts/facts.hpp` |
| Materials | Copper, plating, laminate, over temperature and frequency | all | A few constants |
| Coupling between all cells | Each mesh cell acts on every other by one over the distance, without adding up all pairs. The same sum gives magnetic coupling **and** capacitance | 2, 4 | `src/parts/coupling.hpp`, contains no physics: squares of any size on flat sheets, within 0.06%; 370,000 of them in about 0.2 s |
| Time steps | | 3, 4, 5 | To be made |
| Output | Every line that a solver prints, as text and as JSON, written once | all | `src/parts/facts.hpp`, contains no physics |
| Data for the 3D view | Values and directions at points on every layer, current through vias and components | all | `src/parts/drawing.hpp`, contains no physics; `src/dc/picture.hpp` and `src/ac/picture.hpp` fill it in. `covered.hpp` and `around.hpp` add the exact copper edges, the board outline and the components. `packed.hpp` compresses it |
| Headline and list in the 3D view | Broken limits, best changes and worst places, from the facts of the answer | all | `src/parts/looks.hpp`. A new solver adds its facts here, and the page and the images both show them |
| 3D view in the browser | The page with its controls, and the scene | all | `src/parts/page.hpp` and `src/parts/stage.hpp` (WebGL 2), with `colours.hpp` and `font.hpp` |
| PNG images | The same scene, rendered without a browser | all | `src/show.cpp` and `src/show/`, from the page of any solver. When you change the look of one renderer, change the other too. Each is tested against formulas, not against the other |
| Test suite | Reference results, run time, and whether injected faults are noticed | all | `exam/run`, and `exam/browser.py` for the tests in Chrome |

**How the code is laid out**

```
src/dc.cpp  src/ac.cpp  ...    the programs, about a page each: read the question, call the solver, print the answer
src/dc/  src/ac/  ...          what only that solver needs: its physics
src/show/                      what only the images need: the renderer
src/parts/                     what they share: knows no physics
```

Dependencies go one way only: a program uses a solver, a solver uses parts, and a part uses other parts. A solver uses another one only by asking it a question, as heat asks direct current for the copper loss. The test suite checks this from the `#include` lines.

**Rules for the shared parts**

1. A shared part contains no physics. The mesh, for example, doesn't know what a volt is. What is special to one solver stays in that solver.
2. It has its own tests in `exam/`. When it changes, the tests of **every** solver that uses it run.
3. Code becomes a shared part when the second solver needs it, not before. A guess at what the next one wants is usually wrong.
4. No solver may get more than a tenth slower because a part became shared.
5. Where the copper comes from is independent of what is asked about it. A coil from its dimensions and a board from KiCad become the same thing. So every solver works on both, and a new file format is one new reader.
6. Every solver is one function: a question in, facts out. The program round it only reads and prints. A command line, a tool for agents and a page can then all ask the same solver.
7. Every file can be read in one go. More than about a thousand lines is usually two parts in one.
8. Two things that only look alike stay separate. If sharing makes one of them slower or harder to follow, don't share, and say why here.

**Not shared yet.** The mesh refinement of direct current is in `src/dc/copper.hpp`. Alternating current has its own in `src/ac/sure.hpp`, because the two look for different things: one for copper loss that the mesh misses, the other for how much the current changes from cell to cell. "What to change first" (`src/dc/why.hpp`) becomes a shared part when solver 2 needs it, and the correction at the edge of copper (`src/ac/edge.hpp`) when solver 4 does.

**How we test the shared parts.** They are good when somebody can build something with them that we never thought of. So after solver 2, and once more after solver 5, an agent that has never seen this repository gets a question that is in none of the tables but has a known answer, such as a current sensor made from a coil printed on a board. It builds a solver for that from the parts. We write down whether the answer was right, how many lines were new, how long it took, and what got in the way. What got in the way is repaired next. We plan a guide for this, `docs/your-own-solver.md`, with one example of less than a hundred lines. It isn't written yet.

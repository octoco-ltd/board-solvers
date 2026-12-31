# What each solver has to be able to model, and what they share

[GOAL.md](GOAL.md) has the order and the finish line. This is the list behind it. **A solver is done when every line of its table
says yes**, each with a case in the exam, and GOAL.md's six points hold. Where the lines come from: what our
[public skills](https://github.com/octoco-ltd/hardware-agent-skills) ask an agent to check, and what our own boards needed.

A new use case is a new line: send one with the form *Something it can't do yet*.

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
| Warm copper, and other thicknesses of copper and plating | The formula for copper's resistance at a temperature | yes, one temperature for the whole board in each state; warmer in one place than another comes with solver 4, heat |
| How a part holds on to the copper: the metal on its pads, the leg in its hole | Tracks and discs with parts on them, and legs of any metal, by formula | yes |
| Nets joined on purpose (net ties) | A track over a tie, by formula | yes |
| What to change first | Change it in the file, solve again, and get what was promised; in small nets every other change is tried too, also where the voltage passes zero; a second via keeps clear of other holes. In one net and through a whole circuit | yes |
| The same after one change | Word for word the same as from nothing | yes |
| A picture of voltage and current | Read back from the page: by formula, and at the pins of four boards | yes |

## 2. Alternating current in copper

For boards much smaller than the wavelength: up to about 100 MHz for most. Above that it says so and points to 3.

| Use case | How we know it is right |
|---|---|
| Where the return current flows under a track, and its detour round a gap in the plane | A wire over a sheet, by formula; the answers an earlier solver of ours gave for our board Gander ([boards/](boards/README.md)) |
| Inductance of a loop: a converter's switching loop, a gate drive, a capacitor and its chip | A track over a plane, a rectangle of wire, a pair of vias, by formula |
| Resistance that rises with frequency | A round wire (exact), a strip, two strips side by side (published) |
| What a chip's supply pin sees over frequency, with its capacitors, their own losses and what they lose under voltage | Known networks; the spreading of current between two planes, by formula |
| Which capacitor or via helps most, and which can go | Leave it out, solve again |
| What one loop induces in another: a converter in a sensor or a microphone line | Two loops, by formula |
| Voltage between two places of the ground | The same loop, measured at two points |
| Capacitance between any two nets, a touch pad among them | Plates, a track over a plane |
| Printed coils: inductance, losses, coupling of two | Published formulas and measured coils |
| The board as a small network of R, L and C, for the circuit solver | The network gives the same answer as the board |

## 3. Fields

**First fast tracks: the cross-section.**

| Use case | How we know it is right |
|---|---|
| Impedance of a track: outside, inside, with ground beside it, under solder mask | Between two planes: exact. The rest: published formulas |
| Differential pairs: both impedances | Between two planes: exact |
| The other way round: which width and gap give 90 ohm on this stackup | Put the answer in again |
| Delay and losses over frequency, rough copper included | Formulas; measured lines |
| Delay from pin to pin, and the difference within a pair or a bus | Lengths that are known |
| Crosstalk between neighbours | Coupled lines, by formula |
| A whole connection as S-parameters | Measured boards that come with their layout (IEEE 370, scikit-rf) |

**Then radio and emissions: the full field in time.**

| Use case | How we know it is right |
|---|---|
| Antenna on a board: match, bandwidth, efficiency, direction, with this ground and this case round it | Dipole and patch; openEMS; one measured antenna |
| Which parts match it | The matched antenna, solved again |
| Vias, connectors and gaps in a plane, for fast signals | openEMS; measured boards |
| Resonances of planes and of a metal case | A closed box: exact |
| What radiates, and which of two layouts radiates less | A small loop and a short wire, by formula |
| A shield with slots | openEMS |

## 4. Heat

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

## 5. Circuits

| Use case | How we know it is right |
|---|---|
| Steady state, filters, noise | ngspice, Xyce's own tests |
| Start-up, inrush, ripple, a load that jumps, a short | The same; IBM's grids over time |
| Is a converter stable, and by how much | Known loops; the maker's example |
| Diodes, transistors and amplifiers with the makers' own models | ngspice with the same model |
| Worst case over all tolerances: thousands of variants | Every corner of a small circuit |
| The board as part of the circuit: R, L, C from 1 and 2, S-parameters from 3 | The parts one by one |

**Nobody covers:** whether a product passes at the test house, distances for safety (a rule of geometry, KiCad checks it), and
anything mechanical.

## What they share

| Part | What it does | For | State |
|---|---|---|---|
| Board reader | KiCad file to copper, pads, vias, layers | all | `src/board.hpp`. Lacks: the laminate's electric values, values of parts |
| Cells | Cuts any copper into cells that are small only where they must be, holes and layers joined | 1, 2, 4, and capacitance | Works, but **inside** `src/copper.hpp`, mixed with direct current |
| Which thing it is | Is there copper at a point, to which track, via, pad or area does it belong, and which tracks are one route | 1, 2, 4 | `src/things.hpp`, knows no physics |
| Equations | Millions of unknowns, and how certain the answer is | all but the full field | `src/sparse.hpp`, for real numbers. 2 and 3 need complex ones |
| Threads | One crew for the whole program: long jobs side by side, and who is free helps the longest one first | all | `Team`, inside `src/sparse.hpp` |
| Until it is sure | Solves, sees where it is unsure, cuts finer there, says how far off it can be | 1, 2, 4 | Works, but inside `src/copper.hpp` |
| Memory | Only what changed is worked out again | all | `src/remember.hpp`, knows no physics |
| What to change first | Which track, via or part the answer hangs on | 1, 2, 4, 5 | `src/why.hpp`, for direct current |
| The question | One file: which pins, currents, parts, frequencies, temperatures | all | `src/question.hpp`: currents, supplies, ohms, diodes and loads, how warm the copper is, plating, legs, the metal on pads |
| Circuit | What sits between the nets decides the currents, together with the copper | 1, 2, 4, 5 | `src/circuit.hpp`, for direct current: each net is worked out once for 1 A into each of its pins, and the circuit adds those up |
| Materials | Copper, plating, laminate, over temperature and frequency | all | A few constants |
| Magnetic coupling | Every cell feels every other, without adding up all pairs | 2, 3 | To be made for 2 |
| Steps in time | | 3, 4, 5 | To be made |
| Answer | Every line that a solver says, as text and as JSON, written once | all | `src/facts.hpp`, knows no physics |
| Picture | Values at points on every layer, and the page round them | all | `src/picture.hpp` and `src/page.hpp`, for direct current |
| The exam | Known answers, time, and whether a broken solver is noticed | all | `exam/run` |

**Rules for the shared parts**

1. A shared part knows no physics: the cells don't know what a volt is. What is special to one solver stays in that solver.
2. It has cases of its own in the exam. When it changes, the exam of **every** solver that uses it runs.
3. It becomes a part when the second solver needs it, not before. A guess at what the next one wants is usually wrong.
4. No solver may get more than a tenth slower because a part became shared.

So **the first step of 2 is to take `src/copper.hpp` apart** into cells, "until it is sure" and direct current, with every answer
of the exam the same as before. Threads move out of `src/sparse.hpp`, and the equations learn complex numbers.

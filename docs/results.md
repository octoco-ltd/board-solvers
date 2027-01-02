# Accuracy and speed

Background to the [test report](test-report.md), which lists every test of the last CI run with its error, limit and time. The speed figures on this page were measured on 31 December 2026 and 1 January 2027 on a rented Linux machine with 4 cores (Intel Xeon, 2.1 GHz). Errors in voltage are relative to the largest voltage in the net.

## `dc`: direct current in copper

| Compared with | Largest error | Limit |
|---|---|---|
| Formulas for strips, rings, bends, vias, slits and pads with a component on them: 49 tests, many of them with several shapes or directions | 0.4% | 0.5% |
| A reviewer's finite-element solver, on 90 generated boards, most of which an earlier version got wrong | 0.25% | 0.5% |
| A 0.03 mm mesh, on three boards with 2 and 4 layers | 0.14%, 0.16% and 0.29% | 0.5% |
| KiCad's polygons: copper area of each layer, on eleven boards | 0.12% | 0.2% |
| The same layout change made in the board file and solved again | 0.4% of the voltage drop in the copper | 0.5% |

### Do the error bounds hold?

An independent reviewer, an AI agent that hadn't worked on the solver, checked this with its own program. It ran before the last small fixes, and it isn't part of the test suite.

- **Real boards:** 4,312 nets on twelve boards, with two states each. No voltage was outside its error bound. The largest error was 0.374%. Of 14,781 current densities in zones, 7 were outside ([known limits](limits.md)).
- **Generated shapes:** 7 of 3,027 (0.23%) were outside their bound, by at most 0.1 percentage points. The largest error was 0.543%. Another 139 shapes touch in exactly one point or are thinner than 0.02 mm, and are counted separately in [known limits](limits.md).
- **Suggested layout changes:** 266 were made in the board files and solved again. All matched the prediction within its bound, and the largest error was 0.07%.

### Speed

| Board | Time |
|---|---|
| Fan controller, 2 layers, ten states at once | 0.2 s |
| Small 2-layer board | 0.5 s |
| 4-layer board with many small openings in its planes | 1.1 s |
| The same 4-layer board after one track changed, with `--memory` | 0.05 s for half of the nets, 0.15 s for the slowest |
| Bitcoin miner, motor controller, Jetson Nano carrier: all nets | 0.7 to 4 s |
| The largest open-hardware boards we tested: 6 to 12 layers, up to 1,307 nets | 12 to 23 s |

The target for now is 5 s for small boards and a minute for the largest ones, on 4 cores. Later we want 1 s and 10 s. Four cores of this machine are at best 3.4 times as fast as one, and the 4-layer board already gets 2.7 times, so the next gains have to come from doing less work:

- The last round splits nearly every mesh cell to establish the error bound, and takes more than half of the time. A bound that doesn't need the finer mesh would save it.
- Most of the copper is meshed again in the same way between two rounds.
- Mesh cells with hanging nodes still go through a long list when the equations are assembled.

## `ac`: alternating current in copper

"Filament model" means the cross-section divided into thin filaments that all couple to each other. Where a test has a large limit, the second column also gives the bound that the program reports.

| What | Compared with | Largest error | Limit |
|---|---|---|---|
| Track over a plane, along the grid and slanted, 1 kHz to 100 MHz | Filament model | 1.4% | 2% |
| Two parallel tracks, currents in the same and in opposite directions, 100 kHz to 100 MHz | Filament model | 1.5% | 2% |
| Crosstalk between two tracks over the same plane, from strong to weak (1% of the driving voltage), 100 kHz to 100 MHz | Filament model | 1.8%, bound 3 to 6% | 3% |
| Current spreading from one pad to another between two planes, 100 kHz to 100 MHz | Formula | 0.9% | 1% |
| Track along the edge of its plane, 100 kHz to 100 MHz | Filament model | 3% | 5% |
| A ring above a closed ring of another net; a plane made of many small zones; a plane far from the pins | Formula for the ring; the same plane as one zone; the same loop opened at its other end | 0.7% | 2% |
| Rectangular loop | Formula | 0.4% | 2% |
| Two vias between planes | Formula | 1.5% | 2% |
| Resistance of two vias between planes at 100 MHz | Formula | 3.2%, bound 3 to 5% | 5% |
| Resistance added by a plane that the vias pass through | Formula | 5.3% | 8% |
| Resistance of thick and ordinary tracks at any position on the grid, 15 and 20 MHz | Filament model | 0.6% | 5% |
| Inductance of the same tracks at 100 kHz | Filament model | 0.5% | 3% |
| Copper in series with an inductor or capacitor whose voltage is much larger than the copper's | The same copper with a short in that place | 1.6%, inside the bound | 5% |
| A via in a mesh cell much larger than the via, at five positions in the cell | Finer mesh | 1.1%, inside the bound | 3% |
| The ends of two slots under a track | Finer mesh | 2.3%, inside the bound | 4% |
| Inductance of a track as thick as it is wide | Formula | 7 to 18% too low, bound up to 45% | 20% |
| Resistance close to a resonance, where a small error in an inductance is magnified | Finer mesh | 6.7%, inside the bound | 10% |
| Coupling between two rings at a distance and with an offset | Formula | 1.3% | 2% |
| A ring over a floating copper sheet, 10 kHz to 10 MHz | Formula | 0.2% | 2% |
| Voltage between two points of one track | Formula | 0.1% | 2% |
| Capacitance of two plates 0.1 to 1 mm apart | A calculation with small rectangles | 0.5% | 1% |
| Capacitance of a track over a plane, and between two planes | Formula | 1% | 2% |
| Equivalent RLC network of a board with three capacitors, 300 kHz to 30 MHz, and at DC when it was made for 10 or 100 MHz and up | `ac` on the same board | 0.3% | 1% |
| Predicted effect of removing a capacitor or adding a second one | Solving again with that change | 0.4% of the impedance | 0.5% |
| Predicted effect of removing a via | Solving again without it | 0.7% of the impedance | 2% |
| Return current under a wire over a large sheet | Formula | 0.4% of the current | 2% |
| Round, square and rectangular coils on 1 to 4 layers | Rings and bars that all couple to each other | 0.2% | 2% |
| A ring with ferrite behind it: a block, thin sheets, one sheet on each side | Formula | 0.8% | 2% |
| Measured coils: [Texas Instruments](https://www.ti.com/lit/ug/snou136/snou136.pdf), 35 turns on each of two layers; and [a pair with 8 and 3 turns](https://doi.org/10.1186/s12938-016-0297-4), 0.3 to 10 mm apart | Published measurements | inductance 0.9%, resistance 6% too low (Texas Instruments), mutual inductance 3.3% | 10% |
| Best efficiency of a wireless charging link | The same two coils with the capacitors and load added as components; a load 20% lower or 25% higher gets less power | 0.12% | 0.2% |
| PDN impedance against a load step: height and frequency of the peak between two capacitors, and the range where the impedance is too high | Formula | 1.3% | 2% |
| Skin effect in a component lead (round wire) | Exact formula | the same | |
| Extra loss at the edge of the copper, up to 64 skin depths thick | Filament model | 5% of the extra loss | 5% |
| Return current within 2 mm of a clock track | An older solver of ours that uses a different method | 0.9% of the current | 2% |

### Do the error bounds hold?

None of the 268 resistances and inductances that the test suite checks on generated loops, pairs of tracks, tracks over and between planes, and planes with spreading current is outside its bound. The bounds are mostly 2 to 7%, and the errors 0.1 to 1%.

Two independent reviewers, both AI agents, then tried to break the solver:

1. The first found 31 faults. Five of them gave a wrong number with a small error bound. Each fault now has a test.
2. The second counted. Of 1,333 generated shapes, 46 had a resistance outside its bound, nearly all above 5 MHz. All inductances, capacitances, currents and voltages were inside theirs. After we fixed the causes it counted again, with new shapes and loops:

| New problems | Compared with | Outside the error bound |
|---|---|---|
| 99 loops on 13 real boards | Finer mesh | none |
| 1,093 generated shapes | Finer mesh | 2, by 1.3% and 3.1% of the value |
| 355 generated shapes | The reviewer's own solver, which shares no code with ours | none |

The two misses were a plane in which two slots leave a 1 mm bridge under a track, and a track as thick as it is wide. Both have since been fixed or get a wider error bound, and both have a test. On the largest boards only some of the loops were counted, and the mesh they were compared with was coarser than elsewhere.

### Speed

| Question | Time |
|---|---|
| Switching loop of a 2-layer fan controller, one frequency | 1.2 s |
| The same loop, ten frequencies up to 100 MHz | 15 s |
| Supply loop on a Jetson Nano carrier (8 layers), one frequency | 45 s |
| The same loop, four frequencies up to 100 MHz | 139 s |
| Supply loop on the largest board we tested (10 layers, 14,000 vias, a mesh of 107,000 cells), one frequency | 56 s |
| Impedance limit over a frequency range, on a computer module with 81 copper zones | 210 s |
| Coil given by its dimensions | about 1 s |

## `net`: resistor networks and equations

| Compared with | Error | Time |
|---|---|---|
| [IBM power grids](https://web.ece.ucsb.edu/~lip/PGBenchmarks/ibmpgbench.html) 1 to 4 and 6, up to 953,000 unknowns | within 7 microvolts, about the precision of the published voltages | 2.5 s for the largest |
| 3,000 random sets of equations, cubes, chains, disconnected parts, and sets without a solution | solved, or rejected with the reason | |

## Injected faults (mutation tests)

`exam/run --broken` injects faults into the solvers, such as counting the current inside a pad, or leaving out the copper to a second via. The test written for each fault has to catch it. The [test report](test-report.md) has the current count.

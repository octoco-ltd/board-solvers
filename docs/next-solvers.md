# Plans for the next solvers

These are the design decisions for circuits, fields and heat, made before the code so that we don't repeat mistakes that others already made. Most of them come from the design notes of [circuitRF](https://github.com/potatobeanradio/circuitRF), whose authors write down what failed as carefully as what worked. We took ideas and measurements from it, no code.

Results given for circuitRF were measured by its authors, on their computers. They are a reason to try something, not results of ours. In January 2027 we also looked at many other programs and papers, and what comes from those has a link. Where an item says *try first*, one round of measurements decides, and the outcome goes into [what we tried](what-we-tried.md).

## Circuits

**First find out how good ngspice is.** Before the core is written, we run twenty circuits from real boards through ngspice with a strict check round it: loose pins, words it doesn't know, its log, its exit code, and the same run with ten times tighter tolerances. That shows how often it is right, where it fails silently, and how long it takes.

ngspice is fast: [a million steps of a rectifier with four diodes in 2.4 s](https://codeberg.org/arpadbuermen/VACASK/src/branch/main/benchmark/README.md). So we can't win on a single run. Our solver has to be at least three times as fast over many variants, or clearly safer to rely on, with the copper of the board in it. If a first working core is neither, we stop and decide again.

**Speed: don't do the same work twice**

1. Order the unknowns once for each circuit. The sparsity pattern stays the same over all iterations, time steps, frequencies and variants. Only the numbers change. Zeros are never stored, from the operating point on. Old pivots can turn bad when a switch goes from 1 mΩ to 100 MΩ, so each is [checked while it is used again](https://arxiv.org/abs/2411.14082).
2. Reduce the linear part once. Copper, resistors and everything else that is linear is reduced to the few nodes that have a transistor or a changing value. *Try first:* on a converter with a board under it, how much of each step is left. A transistor's internal nodes stay with the transistor, because they would be left floating if they were reduced along with the rest. In circuitRF that mistake made every bipolar transistor fail in time steps.
3. Solve several variants at a time. They share the pattern, so 4 or 8 of them fit side by side in the processor's SIMD registers (2 on Apple's), and every core takes one such batch. *Try first:* 1,000 variants of a small circuit, one by one against batches.

**One model for each component**

4. A model says which current, charge and flux go with which voltages and currents, and gives their derivatives. It doesn't know which analysis is asking. The operating point, small signals, time steps and later harmonics all use the same one.
5. Every kind of component goes through every kind of analysis in the test suite. In circuitRF the fault with the bipolar transistors went unnoticed for seven rounds of work, because no test had one.
6. A model is taken as it is or refused by name. Nothing in it is skipped silently, and a floating pin is named. [16 of 150 circuits](https://arxiv.org/abs/2609.26830) written by a language model ran in ngspice without a warning, although a check of their wiring had refused them. We keep a list of at least 50 models from manufacturers and count how many load, and how many give what ngspice gives.

**The operating point**

7. A small residual isn't enough. The last voltage step has to be small too. In circuitRF a rectifier "arrived" at 13.033 V, while the right answer was 13.176 V.
8. When it doesn't converge, it goes back to the last good point, never on from the failed one. Then it tries a shorter step in the same direction, then supplies that rise from zero (source stepping), then a conductance to ground that fades (gmin stepping), and then letting the circuit settle in time. The answer says which one it took. We count that over all circuits, and drop what never helps.
9. Voltages and currents are each measured on their own scale, or the largest number hides all others.

**Time steps**

10. Steps end exactly on every edge of a switch or a source, and the first two after it are short and damped. Elsewhere the solver uses the trapezoidal rule. A rule that damps everything is only for those who ask for it. In circuitRF, a ringing that should have stayed lost 10% in 20 cycles.
11. The error is judged against the largest value that this signal has had. In circuitRF that needed four times fewer steps. The very first step is checked like all others.
12. Copper comes in as resistors and inductors that can't generate power (a passive network), as [alternating current](../SOLVERS.md#2-alternating-current-in-copper) makes them. A file with S-parameters is fitted and made passive too, and refused when that takes a large change.

**Error bounds**

13. The solver repeats the run with limits ten times tighter, and compares the power that goes in with what comes out. The difference is the error bound.
14. For tolerances, the values of a variant depend only on the seed, its number and the component, never on the threads. The yield comes with its confidence interval, and the run stops when that is narrow enough. The ten worst variants are kept and can be run again.
15. ngspice isn't the only reference. [Its power MOSFET](https://github.com/imr/ngspice/blob/master/src/spicelib/devices/vdmos/vdmosload.c) adds up its charge from the average capacitance in each step, so the charge can depend on the steps. Switching losses need a second opinion: the charge by formula, VACASK or Xyce. *Try first:* one switching cycle in ngspice at three tolerances.
16. We compare with ngspice at the same moments, because beside a sharp edge its points lie elsewhere. A program that we compare with can give up and still end without an error code, so its log is read as well.

**More answers for the same work** (*try first,* each of them)

17. The periodic steady state, solved directly instead of waiting until a converter has settled. It pays for slow converters and not for all: [3.1 s against 4.6 and 174 s for stepping, but 0.66 s against 0.27 s for a plain buck](https://par.nsf.gov/servlets/purl/10132884). Whether a converter is stable can start from that same state.
18. One run backward in time gives the sensitivity to every component (the adjoint method): [24.6 s instead of 7,392](https://par.nsf.gov/servlets/purl/10334340). That is "what to change first" for circuits.
19. The last iteration of one step is the first of the next, so its models needn't be evaluated again. In VACASK that took [a quarter less time](https://codeberg.org/arpadbuermen/VACASK/src/branch/main/benchmark/README.md) on a large circuit.
20. Ripple, overshoot, settling time and losses come as numbers with a name. Agents read those badly off a curve.

## Fields

**On the surface of the copper, or in the time domain? One round of measurements decides, before anything is built.** In the time domain the whole volume gets mesh cells as small as the finest copper, and tens of thousands of steps. On the surface (the method of moments) only the copper gets mesh cells, and [alternating current](../SOLVERS.md#2-alternating-current-in-copper) has most of it already: the mesh, ports, and the coupling between all cells. Charge, delay and cables have to be added.

The argument against the surface method is the number of iterations close to a resonance: [5,401 for 233,000 unknowns](https://github.com/0xSufi/fieldforge/blob/master/docs/shielded_mom.md) in another program. *Try first:* two planes of 100 × 150 mm with charge and delay, and count the iterations at 0.1, 1, 3 and 6 GHz. Up to 150 is fine. Above that we spend one round on a better first guess, and if that doesn't help, we use the time domain.

1. Metal has two faces and two sides. In circuitRF a flat sheet without thickness gave only 63 to 75% of the real losses.
2. One method for the current in the metal, from low to high frequency. Two methods with a blend between them are least accurate exactly where most boards are, at a copper thickness of a few skin depths. Ours is already there for alternating current.
3. A cross-section alone gets less accurate as boards get thicker and signals faster. In circuitRF, on 1.6 mm at 10 GHz, the wave is 6% slower than the cross-section says. We measure where this starts, and say so.
4. A laminate's losses and the delay it causes belong together. With losses put in on their own, the response comes before the signal (it isn't causal).
5. A port has the size of its pad. At a single point the inductance under it grows for ever as mesh cells get smaller.
6. Solve a few frequencies, and get all the others from those. The equations depend on frequency in a known way, so a handful of solves gives a small network that holds at every frequency, its peaks included. The residual in the full equations gives the error bound. Trying more and more frequencies between two points can miss a narrow peak altogether. *Try first,* on alternating current, which has the network already.
7. To find out which capacitor matters, we really leave it out, on that small network. Derivatives mislead close to a peak, in circuitRF by more than 3 dB.
8. Slow parts of the calculation are made once and used at all frequencies. The coupling between cells splits into a part without delay, made once, and a smooth rest on a coarse grid: [whole sweeps 2.9 to 16 times faster](https://arxiv.org/abs/2009.02281).
9. The sides of copper carry charge too. With them, the median error over 17 boards went [from 0.065 to 0.037](https://github.com/lowprocess/kicad2ems/blob/main/docs/mom.md) in another program. First test: the capacitance of two narrow tracks side by side.
10. openEMS isn't the only reference. [A film resistor of 25 Ω came out as 5.3 − 11.1j Ω](https://github.com/thliebig/openEMS/issues/288) without a warning, and [round wires resonated several percent low](https://github.com/thliebig/openEMS/issues/258) at any mesh size. A test counts when two programs that share nothing agree, or a formula does.
11. A board that was read wrongly gives an answer that looks right. KiCad gives the shape of a pad for any layer you ask for, and [one program drew every pad on all layers](https://github.com/0xSufi/fieldforge/blob/master/docs/quality-plan.md). So the test suite injects a pad on the wrong layer, a missing return path and a shorted coil, and `--check` has to name each.
12. What drives a cable is a ratio of two capacitances, and alternating current gives both already. [A paper](https://cecas.clemson.edu/cvel/pdf/EMCT05-899.pdf) works out an example: 0.43 and 5.14 pF, 84 mV for each volt. This gives a first estimate for the EMC test long before the full field is there.

## Heat

**The inputs are less certain than the calculation.** [A free tool for KiCad](https://github.com/samerps/KiTherm/blob/main/case_studies/natural_check/README.md) compared itself with 22 measured boards in still air: 11% off on average, 21% at worst. So each temperature comes with two figures: the error bound of the calculation, and how far it moves when the air, the laminate, a surface or a component's own data differ from what we assumed. Our target stays 15%.

1. Mesh cells with a curved temperature inside (higher-order elements). In circuitRF they gave 15 to 40 times less error than linear cells, at the same number of unknowns, for a small source on a layered block. *Try first,* before anything else is built on it.
2. Multigrid instead of elimination, for a single question about something thick. In circuitRF a million unknowns took 18 s on one core, with 14 to 20 iterations at any size. Our solver eliminates in dense blocks on all cores, and the one they compared with didn't, so we have to measure where the two cross. If it pays, the largest boards in direct current gain too, most of all in memory.
3. Pulses aren't added up from harmonics, because that takes a million of them for 0.06%. We use time steps, or the known solution for a thick block.
4. Thermal runaway is a valid answer. The solver says it in so many words: "It has no steady temperature, it runs away".
5. Hot copper needs the measured resistance table, not a straight line. In circuitRF the straight line let a copper wire carry 10% too much current before it melts.
6. An upper bound on the error without a second mesh, from a heat flow that adds up in every cell. In [a paper](https://arxiv.org/abs/2507.06740) it came to 1.2 to 1.5 times the real error. *Try first:* strips of copper on laminate. If it works, direct current gets it as well.
7. Each surface has its own convection and its own emissivity, the sides of components too. Laminate conducts better along the board than through it. Parallel rods are only right for vias when each face has one temperature.

## For every program

1. Accepting something silently is a fault, even if the answer is right. A word that the program doesn't know is refused, with the words it does know. In circuitRF an agent left out one connection, was told "ok" three times, and reported a working component as broken.
2. The output of one program is valid input for the next. A change that `--why` proposes can be given back word for word to try it, and a place can go straight into the HTML view.
3. An exit code of zero means that there is an answer to use, not only that the program finished.
4. A few broad tools for agents instead of many narrow ones. Each description takes up room in every conversation, used or not. Long texts are something an agent can fetch.
5. Reference results come from something that shares nothing with the solver, and two such sources have to agree before we believe them.

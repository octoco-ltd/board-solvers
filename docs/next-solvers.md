# How we build the next solvers

What we do from the first line in circuits, fields and heat, so that we don't find out the hard way what others already did. Most of it comes from reading the design notes of
[circuitRF](https://github.com/potatobeanradio/circuitRF), whose makers write down what failed as carefully as what worked. Ideas and measurements, no code. Numbers marked *theirs* were measured there, on their
computers: a reason to try something, not a result of ours. In January 2027 we looked at many other programs and papers; what comes from there has a link. Where a line says *try first*, one round of measuring decides, and the outcome goes into [what we tried](what-we-tried.md).

## Circuits

**Know first what we have to beat.** Before the core is written: twenty circuits from real boards through ngspice with a strict check round it (loose pins, words it doesn't know, its log, its exit code, and the same run ten times
tighter). That says how often it is right, where it stays silent, and how long it takes. It is fast: [a million steps of a rectifier with four diodes in 2.4 s](https://codeberg.org/arpadbuermen/VACASK/src/branch/main/benchmark/README.md).
So a single run isn't where ours wins. It has to be at least three times as fast over many variants, or clearly safer to rely on, with the copper of the board in it. If a first working core is neither, we stop and decide again.

**Make it fast by not doing the same work twice**

1. **Put the unknowns in order once for each circuit.** The pattern stays the same over all rounds, steps in time, frequencies and variants. Only the numbers change. Zeros are never stored, from the operating point on.
   Old pivots can turn bad when a switch goes from 1 mΩ to 100 MΩ, so each is [checked while it is used again](https://arxiv.org/abs/2411.14082).
2. **Boil down what doesn't change.** Copper, resistors and everything else that is linear is reduced once to the few nodes where a transistor or a changing value sits. *Try first:* on a converter with a board under it,
   how much of each step is left. A node that holds nothing but a transistor's own inside stays with the transistor: reduced along with the rest it hangs on nothing. *Theirs:* that made every bipolar transistor fail in time
   steps.
3. **Work out several variants at a time.** They share the pattern, so 4 or 8 of them fit side by side in the processor's wide registers (2 on Apple's), and every core takes such a bundle. *Try first:* 1,000 variants of a small
   circuit, one by one against in bundles.

**One model for each part**

4. A model says which amps, which charge and which flux go with which volts and amps, and their slopes. It doesn't know who asks. The operating point, small signals, steps in time and later harmonics all use the same one.
5. **Every kind of part goes through every kind of run in the exam.** *Theirs:* nobody saw that fault with the bipolar transistors for seven rounds of work, because no case had one.
6. **A model is taken as it is or refused by name.** Nothing in it is skipped in silence, and a pin that hangs loose is named:
   [16 of 150 circuits](https://arxiv.org/abs/2609.26830) written by a language model ran in ngspice without a warning though a check of their wiring had refused them. We keep a list of at least 50 models from makers and count: how many load, and how many give what ngspice gives.

**The operating point**

7. **What is left over being small isn't enough.** The last step in volts has to be small too. *Theirs:* a rectifier "arrived" at 13.033 V, the right answer was 13.176 V.
8. When it doesn't arrive: back to the last good point, never on from the failed one. Then a shorter step in the same direction, then supplies that rise from zero, then a conductance to ground that fades, then letting it settle in time. The answer says which one it took. We count that over all
   circuits, and drop what never helps.
9. Volts and amps are measured each on its own scale, or the largest number hides all others.

**Steps in time**

10. Steps end exactly on every edge of a switch or a source, and the first two after it are short and damped. Elsewhere the trapezoidal rule. The rule that damps everything is only for who asks for it: *theirs,* it took 10% off a
    ringing in 20 rounds that should have stayed.
11. An error counts against the largest value that this signal has had. *Theirs:* four times fewer steps. The very first step is checked like all others.
12. Copper comes in as resistors and coils that can't give off power, as [alternating current](../SOLVERS.md#2-alternating-current-in-copper) makes them. A file with S-parameters is fitted, made so that it can't give off power either, and
    refused when that takes a large change.

**How sure**

13. The same run with limits ten times tighter, and the power that goes in against what comes out. The difference is what the answer says it can be off.
14. Tolerances: which values a variant gets depends only on the seed, its number and the part, never on the threads. The share that works comes with its interval, the run stops when that is narrow enough, and the ten worst are kept and
    can be run again.
15. **ngspice isn't the only judge.** [Its power MOSFET](https://github.com/imr/ngspice/blob/master/src/spicelib/devices/vdmos/vdmosload.c) adds up its charge from the average capacitance in each step, so the charge can depend on the steps.
    What a switch loses needs a second opinion: the charge by formula, VACASK or Xyce. *Try first:* one switching cycle in ngspice at three tolerances.
16. Against ngspice at the same moments: beside a sharp edge its points lie elsewhere. A program that we compare with can give up and still end without an error code, so its log is read as well.

**More answers for the same work** (*try first,* each of them)

17. **The state that repeats, worked out directly** instead of waiting until a converter has settled. It pays for slow ones and not for all: [3.1 s against 4.6 and 174 s for stepping, but 0.66 s against 0.27 s for a plain
    buck](https://par.nsf.gov/servlets/purl/10132884). Whether a converter is stable can start from that same state.
18. **One run backward in time gives the slope to every part:** [24.6 s instead of 7,392](https://par.nsf.gov/servlets/purl/10334340). That is "what to change first" for circuits.
19. The last round of one step is the first of the next, so its models needn't be asked again. [A quarter less time](https://codeberg.org/arpadbuermen/VACASK/src/branch/main/benchmark/README.md) on a large circuit in VACASK.
20. Ripple, overshoot, time to settle and losses come as numbers with a name. An agent reads those off a curve badly.

## Fields

**On the surface of the copper, or in time? One round of measuring decides, before anything is built.** In time the whole volume gets cells as small as the finest copper, and tens of thousands of steps. On the surface only the copper gets cells,
and [alternating current](../SOLVERS.md#2-alternating-current-in-copper) has most of it: cells, ports, and how everything feels everything. Charge, delay and cables come on top. What speaks against it is the number of rounds close to a resonance:
[5,401 for 233,000 unknowns](https://github.com/0xSufi/fieldforge/blob/master/docs/shielded_mom.md) in another program. *Try first:* two planes of 100 × 150 mm with charge and delay, rounds at 0.1, 1, 3 and 6 GHz. Up to 150 is fine. Above that one
round for a better first guess, and if that doesn't help, in time.

1. **Metal has two faces and two sides.** *Theirs:* a flat sheet without thickness gave only 63 to 75% of the real losses.
2. **One method for the current in the metal, from slow to fast.** Two methods with a blend between them are least right exactly where most boards are: a copper thickness of a few skin depths. Ours is already there for
   alternating current.
3. A cross-section alone gets worse as boards get thicker and faster. *Theirs:* on 1.6 mm at 10 GHz the wave is 6% slower than it says. We measure from where on, and say so.
4. What a laminate loses and how much it slows a wave belong together. Losses put in by themselves give an answer before the question.
5. **A port has the size of its pad.** At a single point the coil under it grows for ever as cells get smaller.
6. **A few frequencies, then all of them.** The equations depend on frequency in a known way, so a handful of solves gives a small network that holds at every frequency, its peaks included, and what is left over in the full equations says
   how far off it is. Trying more and more frequencies between two points can miss a narrow peak altogether. *Try first,* on alternating current: the network is there already.
7. Which capacitor matters is worked out by really leaving it out, on that small network. Slopes mislead close to a peak: *theirs,* by more than 3 dB.
8. Slow parts are made once and used at all frequencies, not once for each. How cells feel each other splits into a part without delay, made once, and a smooth rest on a coarse grid: [whole sweeps 2.9 to 16 times
   faster](https://arxiv.org/abs/2009.02281).
9. **The sides of copper carry charge too.** With them the median error over 17 boards went [from 0.065 to 0.037](https://github.com/lowprocess/kicad2ems/blob/main/docs/mom.md) in another program. First case: the capacitance of two narrow tracks side by side.
10. **openEMS isn't the only judge.** [A film resistor of 25 Ω came out as 5.3 − 11.1j Ω](https://github.com/thliebig/openEMS/issues/288) without a warning, and [round wires resonated several percent low](https://github.com/thliebig/openEMS/issues/258) at any
    cell size. A case counts when two programs that share nothing agree, or a formula does.
11. **A board that was read wrongly gives an answer that looks right.** KiCad gives the shape of a pad for any layer you ask for, and [one program drew every pad on all layers](https://github.com/0xSufi/fieldforge/blob/master/docs/quality-plan.md). So the exam
    plants a pad on the wrong layer, a way back that is missing and a coil that is shorted, and the quick look has to name each.
12. **What drives a cable is a ratio of two capacitances,** and alternating current gives both already. [A paper](https://cecas.clemson.edu/cvel/pdf/EMCT05-899.pdf) works one out: 0.43 and 5.14 pF, 84 mV for each volt. A first estimate for the
    EMC test, long before the full field is there.

## Heat

**The inputs are the weak spot, not the maths.** [A free tool for KiCad](https://github.com/samerps/KiTherm/blob/main/case_studies/natural_check/README.md) compared itself with 22 measured boards in still air: 11% off on average, 21% at worst. So each temperature
says two things: how far off the calculation can be, and how far it moves when the air, the laminate, a surface or a part's own figures are not what we took. Our 15% stays the target.

1. **Cells with a curved temperature inside.** *Theirs:* at the same number of unknowns 15 to 40 times less error than cells with a straight one, for a small source on a layered block. *Try first,* before anything else is built on it.
2. **Coarser and coarser grids instead of elimination,** for a single question about something thick. *Theirs:* a million unknowns in 18 s on one core, with 14 to 20 rounds at any size. Ours eliminates in dense blocks on all cores, and the one they
   compared with didn't, so where the two cross has to be measured. If it pays, the largest boards in direct current gain too, most of all in memory.
3. Pulses aren't added up from harmonics: that takes a million of them for 0.06%. In steps, or by what is known of a thick block.
4. "It has no steady temperature, it runs away" is an answer, and it is said in so many words.
5. Hot copper needs the measured table and not the straight line. *Theirs:* the straight line lets a copper wire carry 10% too much before it melts.
6. **An upper bound on the error without a second set of cells,** from a flow of heat that adds up in every cell. In [a paper](https://arxiv.org/abs/2507.06740) it came to 1.2 to 1.5 times the real error. *Try first:* strips of copper on laminate. If it
   works, direct current gets it as well.
7. Each surface has its own air and its own shine, the sides of parts too. Laminate conducts better along the board than through it. Rods in parallel are only right for vias when each face has one temperature.

## For every program

1. **Accepting something in silence is a fault, even if the answer is right.** A word it doesn't know is refused, with the words it does know. *Theirs:* an agent left out one connection, was told "ok" three times, and reported a
   working part as broken.
2. **What one program says, the next one takes.** A change that `--why` proposes can be given back word for word to try it, a place can go straight into the picture.
3. An exit code of zero means that there is an answer to use, not that the program came to its end.
4. A few broad tools for agents instead of many narrow ones: each description costs an agent room in every conversation, used or not. Long texts are something it can fetch.
5. Known answers come from something that shares nothing with the solver, and two such ways have to agree before we believe them.

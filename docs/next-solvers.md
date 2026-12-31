# How we build the next solvers

What we do from the first line in circuits, fields and heat, so that we don't find out the hard way what others already did. Most of it comes from reading the design notes of
[circuitRF](https://github.com/potatobeanradio/circuitRF), whose makers write down what failed as carefully as what worked. Ideas and measurements, no code. Numbers marked *theirs* were measured there, on their
computers: a reason to try something, not a result of ours. Where a line says *try first*, one round of measuring decides, and the outcome goes into [what we tried](what-we-tried.md).

## Circuits

**Make it fast by not doing the same work twice**

1. **Put the unknowns in order once for each circuit.** The pattern stays the same over all rounds, steps in time, frequencies and variants. Only the numbers change. Zeros are never stored, from the operating point on.
2. **Boil down what doesn't change.** Copper, resistors and everything else that is linear is reduced once to the few nodes where a transistor or a changing value sits. *Try first:* on a converter with a board under it,
   how much of each step is left. A node that holds nothing but a transistor's own inside stays with the transistor: reduced along with the rest it hangs on nothing. *Theirs:* that made every bipolar transistor fail in time
   steps.
3. **Work out several variants at a time.** They share the pattern, so 4 or 8 of them fit side by side in the processor's wide registers, and every core takes such a bundle. *Try first:* 1,000 variants of a small
   circuit, one by one against in bundles.

**One model for each part**

4. A model says which amps, which charge and which flux go with which volts and amps, and their slopes. It doesn't know who asks. The operating point, small signals, steps in time and later harmonics all use the same one.
5. **Every kind of part goes through every kind of run in the exam.** *Theirs:* nobody saw that fault with the bipolar transistors for seven rounds of work, because no case had one.
6. **A model is taken as it is or refused by name.** Nothing in it is skipped in silence. We keep a list of at least 50 models from makers and count: how many load, and how many give what ngspice gives.

**The operating point**

7. **What is left over being small isn't enough.** The last step in volts has to be small too. *Theirs:* a rectifier "arrived" at 13.033 V, the right answer was 13.176 V.
8. When it doesn't arrive: a shorter step in the same direction first, then supplies that rise from zero, then a conductance to ground that fades, then letting it settle in time. The answer says which one it took. We count that over all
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
15. Against ngspice at the same moments: beside a sharp edge its points lie elsewhere. A program that we compare with can give up and still end without an error code, so its log is read as well.

## Fields

1. **Metal has two faces and two sides.** *Theirs:* a flat sheet without thickness gave only 63 to 75% of the real losses.
2. **One method for the current in the metal, from slow to fast.** Two methods with a blend between them are least right exactly where most boards are: a copper thickness of a few skin depths. Ours is already there for
   alternating current.
3. A cross-section alone gets worse as boards get thicker and faster. *Theirs:* on 1.6 mm at 10 GHz the wave is 6% slower than it says. We measure from where on, and say so.
4. What a laminate loses and how much it slows a wave belong together. Losses put in by themselves give an answer before the question.
5. **A port has the size of its pad.** At a single point the coil under it grows for ever as cells get smaller.
6. **A few frequencies, then all of them.** The equations depend on frequency in a known way, so a handful of solves gives a small network that holds at every frequency, its peaks included, and what is left over in the full equations says
   how far off it is. Trying more and more frequencies between two points can miss a narrow peak altogether. *Try first,* on alternating current: the network is there already.
7. Which capacitor matters is worked out by really leaving it out, on that small network. Slopes mislead close to a peak: *theirs,* by more than 3 dB.
8. Slow parts are made once and used at all frequencies, not once for each.

## Heat

1. **Cells with a curved temperature inside.** *Theirs:* at the same number of unknowns 15 to 40 times less error than cells with a straight one, for a small source on a layered block. *Try first,* before anything else is built on it.
2. **Coarser and coarser grids instead of elimination,** for a single question about something thick. *Theirs:* a million unknowns in 18 s on one core, with 14 to 20 rounds at any size. Ours eliminates in dense blocks on all cores, and the one they
   compared with didn't, so where the two cross has to be measured. If it pays, the largest boards in direct current gain too, most of all in memory.
3. Pulses aren't added up from harmonics: that takes a million of them for 0.06%. In steps, or by what is known of a thick block.
4. "It has no steady temperature, it runs away" is an answer, and it is said in so many words.
5. Hot copper needs the measured table and not the straight line. *Theirs:* the straight line lets a copper wire carry 10% too much before it melts.

## For every program

1. **Accepting something in silence is a fault, even if the answer is right.** A word it doesn't know is refused, with the words it does know. *Theirs:* an agent left out one connection, was told "ok" three times, and reported a
   working part as broken.
2. **What one program says, the next one takes.** A change that `--why` proposes can be given back word for word to try it, a place can go straight into the picture.
3. An exit code of zero means that there is an answer to use, not that the program came to its end.
4. A few broad tools for agents instead of many narrow ones: each description costs an agent room in every conversation, used or not. Long texts are something it can fetch.
5. Known answers come from something that shares nothing with the solver, and two such ways have to agree before we believe them.

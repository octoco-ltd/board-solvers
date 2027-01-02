# How accurate, and how fast

Every number here comes from `exam/run`, so you can check it, except where it says that a reviewer counted. Times are from a rented machine with 4 cores (Intel Xeon, 2.1 GHz), 31 December 2026.
"Off" is always against the largest voltage in the net.

## Direct current in copper

| Known answer | How far off | Allowed |
|---|---|---|
| Strips, rings, bends, vias, slits, pads with a part on them: more than a hundred cases by formula, in every direction | within 0.4% | 0.5% |
| 90 made-up boards, most of which fooled an earlier version, against a reviewer's own finite elements | within 0.25% | 0.5% |
| Three of our boards against cells of 0.03 mm | fan controller 0.16%, CO2 light 0.14%, Fern 0.29% | 0.5% |
| The copper on each layer of eleven boards, against KiCad's own polygons | within 0.12% of its area | 0.2% |
| What each proposed change promises, against that change made in the board file and solved again | within 0.4% of what the copper takes | 0.5% |

**Is what it says about itself true?** Counted by a reviewer, not by the exam, and before the last small repairs. A reviewer who didn't write the solver worked out 4,312 nets of twelve
real boards, two states each, with a program of their own: none was further off than the answer said, the worst was 0.374% off. Of 3,027 made-up shapes 7 (0.23%) were further off than
it said, by at most 0.1 of a point; the worst was 0.543% off, none over 1%. 139 more touch in exactly one point or are thinner than 0.02 mm and are counted apart. Of 266 proposed
changes, made in the board files and solved again, all kept what they promised (worst 0.07%). What is left: [limits.md](limits.md).

| Speed | Time |
|---|---|
| Fan controller: 2 layers, ten states at once | 0.2 s |
| Fern: 2 layers | 0.5 s |
| CO2 light: 4 layers, planes with many small openings | 1.1 s |
| The same board after one track changed | 0.05 s for half of the nets, 0.15 s for the slowest |
| A Bitcoin miner, a motor controller, a Jetson Nano carrier: every net of the board | 0.7 to 4 s |
| The largest open boards we know: 6 to 12 layers, up to 1,307 nets | 12 to 23 s |

That is fast enough to go on to the next solver (5 s for our boards and a minute for the largest, on 4 cores). Wanted later: 1 s and 10 s.

**Ideas for later, when all five solvers work.** Four cores of that machine do at best 3.4 times what one does, and the CO2 light is at 2.7 times. So what is left there is less work, not better sharing:

- The last round halves nearly every cell, to prove how sure the answer is. It takes more than half of all time. A bound that needs no finer cells would save it.
- Between two rounds most of the copper is cut the same way again.
- Cells whose corners hang between others still go through a long list when the equations are put together.

## Alternating current in copper

| Known answer | How far off | Allowed |
|---|---|---|
| A track over a plane, along the grid and slanted, 1 kHz to 100 MHz, against its cross-section in tiny filaments | within 1.4% | 2% |
| Two tracks side by side, currents with and against each other, 100 kHz to 100 MHz, the same way | within 1.5% | 2% |
| What a track picks up from another over the same plane, from strong to weak (1% of what drives the other), 100 kHz to 100 MHz, against the cross-section | within 1.8%, and it says 3 to 6% | 3% |
| Current that spreads from one pad to another between two planes, 100 kHz to 100 MHz, by formula | within 0.9% | 1% |
| A track over the rim of its plane, 100 kHz to 100 MHz, against the cross-section | within 3% | 5% |
| A ring of track right above a closed one of another net, by formula; a plane made of many small areas; a plane far from the pins | within 0.7% | 2% |
| A rectangle of track; two vias between planes, by formula | within 0.4%; within 1.5% | 2% |
| The ohms of two vias between planes at 100 MHz, by formula; what a plane adds that they go through | within 3.2%, and it says 3 to 5%; within 5.3% | 5%; 8% |
| Thick and ordinary tracks wherever they lie on the grid: ohms at 15 and 20 MHz, henries at 100 kHz, against the cross-section | within 0.6%; within 0.5% | 5%; 3% |
| The same copper with a short at its end, and with a coil or a capacitor that has far more volts than the copper | within 1.6%, and it says so | 5% |
| A via in a cell much larger than itself, at five places in the cell, against small cells | within 1.1%, and it says so | 3% |
| The ends of two slots under a track, against small cells | within 2.3%, and it says so | 4% |
| A track as thick as it is wide, its henries by formula | 7 to 18% too few, and it says up to 45% | 20% |
| Ohms beside a resonance, where a small error in a coil comes out large | within 6.6%, and it says so | 10% |
| What one ring induces in another, further away and shifted, by formula | within 1.3% | 2% |
| A ring over a copper sheet that nobody drives, 10 kHz to 10 MHz, by formula | within 0.2% | 2% |
| Volts between two places of one track, by formula | within 0.1% | 2% |
| Capacitance: two plates, 0.1 to 1 mm apart, against a calculation in tiny rectangles; a track over a plane and between two, by formula | within 0.5%; within 1% | 1%; 2% |
| A board as a network of resistors, coils and capacitors: with three capacitors on it, against the board itself, 300 kHz to 30 MHz; and at rest, when it was made from 10 or 100 MHz upwards | within 0.3% | 1% |
| Which capacitor or via helps most: what it promises, against solving again without that one or with two | within 0.1% of the ohms | 0.5% |
| A wire over a large sheet: how close to it the current comes back, by formula | within 0.4% of the current | 2% |
| Coils from their measures, round, square and rectangular, on 1 to 4 layers, against rings and bars that all feel each other | within 0.2% | 2% |
| A ring with ferrite behind it: a block, thin sheets, one on each side, by formula | within 0.8% | 2% |
| **Coils on boards that somebody built and measured:** [one of Texas Instruments](https://www.ti.com/lit/ug/snou136/snou136.pdf) with 35 turns on each of two layers; [two of 8 and 3 turns](https://doi.org/10.1186/s12938-016-0297-4) facing each other at 0.3 to 10 mm | henries within 0.9%, ohms 6% too low, what one induces in the other within 3.3% | 10% |
| Wireless charging: the best link that it promises, against the same two coils with its capacitors and its load put in as parts | within 0.02%, and any other load gets less | 0.2% |
| Is a supply good enough when its load jumps: the peak between two capacitors, where it lies and how high it is, and between which frequencies it is too much, by formula | within 1.3% | 2% |
| The leg of a part as the frequency rises: a round wire, exact | the same | |
| What the edge of copper adds, up to 64 skin depths in its thickness, against filaments | within 5% of that addition | 5% |
| The clock wire of our board Gander: how much of its current comes back within 2 mm, against an earlier solver of ours that works in another way | within 0.9% of the current | 2% |

**Is what it says about itself true?** On made-up loops (bends, vias, slots in the plane, two planes, any angle), pairs of tracks, tracks over and between
large areas, and current that spreads between planes, none of the 268 numbers in the exam is further off than it says, ohms and henries each on their own. It mostly says 2 to 7%, and is 0.1 to 1% off. A first reviewer, who tried to break it, found 31 faults, among them five wrong numbers that looked sure. Each of them is a case in the exam now. A second one counted: of 1,333 made-up shapes 46 had ohms further off than they said, nearly all above 5 MHz; henries, farads, amps and volts held everywhere. The causes are repaired. Then
they counted once more, on shapes and loops that nobody had seen: **of 99 loops on 13 real boards none was further off than it said; of 1,093 made-up shapes against finer cells 2 were, by 1.3 and 3.1% of the number; of 355 against their own sums, which share
nothing with ours, none.** Those two were a plane with two slots that leave a bridge of 1 mm under a track, and a track as thick as it is wide. Both are repaired or said in the answer since, each with a case in the exam. Of the largest boards only some loops were
counted, against cells that were less fine than elsewhere.

**How fast**, on 4 cores of a rented Linux machine: the switching loop of our fan controller 1.2 s for one frequency and 15 s for ten up to 100 MHz; the slower of two supply loops on the largest board we know (ten layers, 107,000 pieces of copper,
14,000 vias) 56 s, 43 before the field of vias was in. One on a Jetson Nano takes 45 s for one frequency and 139 s for four, up to 100 MHz. A limit over a range on a large board takes minutes: 210 s on a computer module with 81 zones of copper. A coil by its measures takes about a second.

## Networks and equations

| Known answer | How far off | Time |
|---|---|---|
| [IBM's power grids](https://web.ece.ucsb.edu/~lip/PGBenchmarks/ibmpgbench.html) 1 to 4 and 6, up to 953,000 unknowns | within 7 microvolts, which is about how exact the published answers are | 2.5 s for the largest |
| 3,000 random sets of equations, cubes, chains, loose pieces, and sets that have no answer | right, or refused with the reason | |

## Is the exam any good?

`exam/run --broken` breaks the solver on purpose in more than a hundred ways, such as "counts what flows inside a pad" or "forgets the copper to a second via". Each has to be noticed by the case that is meant
for it.

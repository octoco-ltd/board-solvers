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

## Networks and equations

| Known answer | How far off | Time |
|---|---|---|
| [IBM's power grids](https://web.ece.ucsb.edu/~lip/PGBenchmarks/ibmpgbench.html) 1 to 4 and 6, up to 953,000 unknowns | within 7 microvolts, which is about how exact the published answers are | 2.5 s for the largest |
| 3,000 random sets of equations, cubes, chains, loose pieces, and sets that have no answer | right, or refused with the reason | |

## Is the exam any good?

`exam/run --broken` breaks the solver on purpose in more than sixty ways, such as "counts what flows inside a pad" or "forgets the copper to a second via". Each has to be noticed by the case that is meant
for it.

# How accurate, and how fast

Every number here comes from `exam/run`, so you can check it, except where it says that a reviewer counted. Times are from a MacBook Pro (M3 Pro, 11 cores) that others were using as well, 31 December 2026.
"Off" is always against the largest voltage in the net.

## Direct current in copper

| Known answer | How far off | Allowed |
|---|---|---|
| Strips, rings, bends, vias, slits, pads with a part on them: more than a hundred cases by formula, in every direction | within 0.4% | 0.5% |
| 90 made-up boards, most of which fooled an earlier version, against a reviewer's own finite elements | within 0.25% | 0.5% |
| Three of our boards against cells of 0.03 mm | fan controller 0.16%, CO2 light 0.14%, Fern 0.29% | 0.5% |
| The copper on each layer of eleven boards, against KiCad's own polygons | within 0.12% of its area | 0.2% |
| What each proposed change promises, against that change made in the board file and solved again | within 0.4% of what the copper takes | 0.5% |

**Is what it says about itself true?** Counted by a reviewer, not by the exam, and on the version before this one: on twelve real boards a reviewer worked out 2,943 nets with a program of their own. None was further off than our answer said; the worst was 0.4%
off. Of 2,463 made-up shapes 11 were further off than it said. The version since then repairs most of those, and the count is being done again. What is left: [limits.md](limits.md).

| Speed | Time |
|---|---|
| Fan controller: 2 layers, ten states at once | 0.2 s |
| Fern: 2 layers | 0.4 s |
| CO2 light: 4 layers, planes with many small openings | 1.1 s |
| The same board after one track changed | 0.06 s for half of the nets, 0.23 s for the slowest |
| A Bitcoin miner, a motor controller, a Jetson Nano carrier: every net of the board | 0.5 to 2.2 s |
| The largest open boards we know: 6 to 12 layers, up to 1,307 nets | 10 to 14 s |

The goal is 1 s for our boards and 10 s for the largest. The CO2 light and the largest one don't meet it at the moment: the last repairs made the answers more certain and cost about a tenth of the speed.

## Networks and equations

| Known answer | How far off | Time |
|---|---|---|
| [IBM's power grids](https://web.ece.ucsb.edu/~lip/PGBenchmarks/ibmpgbench.html) 1 to 4 and 6, up to 953,000 unknowns | within 7 microvolts, which is about how exact the published answers are | 2.5 s for the largest |
| 3,000 random sets of equations, cubes, chains, loose pieces, and sets that have no answer | right, or refused with the reason | |

## Is the exam any good?

`exam/run --broken` breaks the solver on purpose in more than sixty ways, such as "counts what flows inside a pad" or "forgets the copper to a second via". Each has to be noticed by the case that is meant
for it.

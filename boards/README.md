# Boards with known answers

Our own boards as KiCad files, and the answers our earlier solvers gave. A new solver has to match them, or show why the old answer was wrong.

| File | Holds |
|---|---|
| `*-kicad.zip` | the board, with its `LICENSE.txt` |
| `current.json` | current in, volts lost and heat for ten settings of the board |
| `flow.bin` | the current everywhere on the board, gzipped ([how to read it](return-paths/README.md#the-flow-file)) |
| `fan-controller/switching.json`, `heat.json` | the switching loop, and the temperatures |
| `gander/return.json` | the way back of the clock's current at 41 frequencies |
| `co2-light/lights.json` | what the firmware gives each light |
| `return-paths/` | eight made-up boards: where a track's current comes back through the ground, from 1 kHz to 10 MHz ([how to read them](return-paths/README.md)) |
| `antennas/` | 40 antennas, two of them Gander's: what each sends, and what its radio sees ([how to read them](antennas/README.md)) |
| `loads/` | the questions the exam asks about boards, and answers in very small cells (`*.fine`) |
| `odd/` | one made-up board with every oddity of the file format we know |
| `fooled.zip` | 90 made-up boards that once fooled a solver, with voltages from a reviewer's own finite elements |

**Licence.** The designs of our boards are free to use, change, make and sell. The KiCad symbols, footprints and 3D models in them are by their authors, some of them changed:
CC BY-SA 4.0 with KiCad's exception for designs. All else in this folder is Apache 2.0, like the code. More boards of ours are at [sheetsdata.com](https://sheetsdata.com).

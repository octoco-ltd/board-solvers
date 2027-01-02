# Test boards

KiCad boards with reference results from older solvers. A new solver has to match them, or show why the old result was wrong.

| File | Contents |
|---|---|
| `*-kicad.zip` | The board, with its `LICENSE.txt` |
| `current.json` | Input current, voltage drop and heat for ten operating states |
| `flow.bin` | Current everywhere on the board (gzip) |
| `fan-controller/switching.json`, `heat.json` | The switching loop, and the temperatures |
| `gander/return.json` | Return current of the clock track at 41 frequencies |
| `co2-light/lights.json` | Current that the firmware sets for each LED |
| `loads/` | Question files for the boards in the test suite, and results from a very fine mesh (`*.fine`) |
| `odd/` | A board drawn for the tests, with every unusual feature of the file format that we know of |
| `fooled.zip` | 90 generated boards that an earlier version got wrong, with voltages from the finite-element solver of a reviewer (an AI agent) |

**Licence.** The board designs in this folder are free to use, change, make and sell. The KiCad symbols, footprints and 3D models in them belong to their authors, and some were modified: CC BY-SA 4.0 with KiCad's exception for designs. Everything else in this folder is Apache 2.0, like the code.

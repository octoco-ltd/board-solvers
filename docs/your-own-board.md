# A question for your own board

You need the board as a `.kicad_pcb` file from KiCad 6 or later, with its zones filled (in KiCad: `B`, then save), and a text file that says what draws current.
The solver doesn't guess that from the schematic.

## 1. The first line names the states

```
pin     idle    busy
```

One name is enough. Take more when the board does different things: a value then has one number for each state, or one number for all.

## 2. Say what sits between the pins

A pin is the part's name and the pad's, `U3.5`. The first pin is the plus side.

```
J1.1    J1.2    volts   12              # what feeds the board
F1.1    F1.2    ohms    0.02            # a fuse, a shunt, a coil, a switch that is closed
D1.2    D1.1    drop    0.4             # a diode, in the direction the current goes
U1.2    U1.1    amps    0.05    0.9     # what the 3.3 V converter takes from 12 V
L1.2    U1.1    volts   3.3             # and what it makes of that
U3.5    U3.8    amps    0.1     2.0     # a load: in at the first, out at the second
```

- **A converter** is two lines: a load on its input and a supply on its output. What it takes is the watts at its output, divided by its efficiency and the volts at its input. That is the average;
  for a switching state by itself see [the fan controller](../examples/fan-controller/question.txt).
- **A chip with many supply pins**: join them with `+`, as in `U3.5+U3.9`, and it works out how they share the current. `U3.5*` is one pin that is drawn as several pads.
- **Leave ground alone.** It is on the board: the current finds its own way back through it.
- **Not sure what a part takes?** Use the most its datasheet allows. Too much current only makes the answer too careful.

## 3. Ask

```sh
build/dc my-board.kicad_pcb question.txt                                  # everything: volts at each pin, the most loaded tracks and vias
build/dc my-board.kicad_pcb question.txt --why U3.5 --against U3.8        # what takes the volts on the way to U3 and back, and what helps most
build/dc my-board.kicad_pcb question.txt --picture page.html              # look at it in a browser
```

When you change the board and ask again, add `--memory build/my-board.memory`: only what changed is worked out again.

## 4. Read the answer

| Line | Look at |
|---|---|
| `part` | `volts`: what a load really gets. Compare it with the least that its datasheet allows |
| `track`, `via`, `area` | `A/mm2`: the most loaded copper comes first. How much is too much depends on how warm it may get; that solver isn't here yet |
| `lost`, `takes` | Which net, and which track or via, the volts go to |
| `change` | What would be left after one change, the best one first |
| `off by at most` | How far off the number before it can be, for the copper as drawn. Wrong currents in your file aren't in it |
| `note` | What was left out, or joined, and why |

It stops with `can't:` and the reason when there is no sound answer. The usual ones: the zones aren't filled, a pin has another name on the board, a track doesn't quite arrive.

Warm copper, thicker plating and pads without parts are extra lines in the same file: the top of [question.hpp](../src/parts/question.hpp) has them all, the top of
[dc.cpp](../src/dc.cpp) every option.

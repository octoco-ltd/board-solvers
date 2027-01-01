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
build/dc my-board.kicad_pcb question.txt --check                          # what it read, what it takes for granted, what is missing, how long it will take
build/dc my-board.kicad_pcb question.txt                                  # everything: volts at each pin, the most loaded tracks and vias
build/dc my-board.kicad_pcb question.txt --why U3.5 --against U3.8        # what takes the volts on the way to U3 and back, and what helps most
build/dc my-board.kicad_pcb question.txt --picture page.html              # look at it in a browser
```

When you change the board and ask again, add `--memory build/my-board.memory`: only what changed is worked out again. To see what your change did, keep both answers and put them side by side:

```sh
tools/ftlc -O3 -o build/compare src/compare.cpp
build/compare before.json after.json                                      # both from --answer. It ends with 3 when something got worse
```

**What is allowed** goes into the same file, and the answer then says how much room is left:

```
limit   U3.5 U3.8   volts 3.2                                             # at least so many between the two
limit   copper      A/mm2 35                                              # at most so much in any track, via, leg or area
accept  area F.Cu /3V3  A/mm2 41 at 12.5 40.25 because it is 1 mm long, beside the pad  # looked at and found good: quiet until it gets worse, there
```

A program that isn't within its limits, or too near to one to tell, ends with 3, so a script can stop there.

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

Warm copper, thicker plating and pads without parts are extra lines in the same file: `build/dc --help question` has them all, `build/dc --help` every option.

## 5. Alternating current

The same file with a line for the frequencies, and `build/ac` instead of `build/dc`. Say in which loop the current goes round: what drives it, and every part it passes.

```
pin     on
hertz   1e5 to 1e8                                          # three for each decade, or a list: hertz 1e5 1e6
U3.5    U3.8    amps    1                                   # the chip draws alternating current from its supply
C7.1    C7.2    farads  1e-7   ohms 0.01   henries 5e-10    # a capacitor, with its own losses and its own coil
L1.1    L1.2    henries 4.7e-6 ohms 0.03                    # a coil
U5.1    U5.3    amps    0                                   # what does this pair of pins pick up?
```

| Line | Look at |
|---|---|
| `seen` | What the copper and the parts put in the way of that current: `ohms`, and `henries` (or `farads` while a capacitor wins). With 1 A the `size` is also the volts |
| `part` | How much of the current each capacitor takes, and how far it runs ahead (`degrees`) |
| `meter` | The volts between two places where nothing flows: what a track picks up from another, or what two grounds differ by. Something has to join the two, such as the chip at the far end of that track (a line with `ohms`) |
| `back` | How close to the wire the current comes back in the planes. Far away: something is in its way, such as a slot |

- **Farads as they are under voltage:** a small ceramic capacitor loses half of them or more. Its datasheet has the curve.
- **A switching converter** is asked with the switch as the drive and the diode as a few milliohms, as in [the example](../examples/fan-controller/loop.txt).

More questions to the same file:

- **Is the supply good enough when the load jumps?** Say how far it may dip, and for which jump: `limit U3.5 U3.8 dip 0.05 jump 2`. It looks at thousands of frequencies between your lowest and highest: where the ohms are more than
  that allows, every peak, and whose coil swings there with whose farads. With `switching 4e5` it also says whether a converter's frequency, or a multiple of it, falls on a peak. Let the highest frequency be as
  fast as the jump (0.35 over the seconds it takes), and leave half as much room again if the load jumps in a steady beat.
- `--change`: which capacitor or via helps most, and which can go. Near a resonance one capacitor less can be better, and it says that too.
- `--network board.sub`: the copper between all pins of the question as a subcircuit of resistors, coils and capacitors, for ngspice, LTspice or any other program that reads SPICE. It holds from direct current up to the highest frequency in the question.
- `build/ac board.kicad_pcb --farads /SCK GND`: the capacitance between nets. That one needs no question file.

And `--picture page.html` shows in a browser where the current flows on every layer, in each state at each frequency, with the answer under it. It is as fine as the cells that gave the answer: away from the
pins and narrow places a point can have the mean of a few millimetres.

## 6. A coil without a board

Instead of a KiCad file both solvers take a file with shapes by their measures: coils, areas, tracks, vias and pads ([shapes.hpp](../src/parts/shapes.hpp) has every line). Two charging coils, 5 mm apart:

```
stack   0.07 0.2 0.07  5  0.07 0.2 0.07                                   # copper, laminate, copper, air, copper ...
coil    TX  round  turns 10  outer 43  wide 1.2  gap 0.2  layers 1 2
coil    RX  round  turns 7   outer 40  wide 1.5  gap 0.2  layers 3 4  at 3 0
```

And the question: each coil alone in a state of its own, and ferrite behind both.

```
pin     tx      rx
hertz   1.28e5
TX.1    TX.2    amps    1       0
RX.1    RX.2    amps    0       1
ferrite below 0.2  thick 0.5  mu 200
ferrite above 0.2  thick 1    mu 200
```

`seen` gives the ohms and henries of each, `pair` the coupling, the capacitors that make both resonate, and how much of the power can come across at best.

And the other way round: put a question mark where you want to know something, and say how many henries you need. It lists the coils that fit into that space, the one with the least losses first.

```sh
# coil L1 round turns ? outer 40 wide ? gap 0.2 layers 1 2 inner 15
build/ac coil.txt question.txt --want 1e-5
```

# Simulating your own board

You need two files:

- the board as a `.kicad_pcb` from KiCad 6 or later, with its zones filled (press `B` in KiCad, then save);
- a question file: a small netlist of what is connected between the pins. The solvers don't read this from the schematic.

The copper thickness comes from the board's stackup in KiCad (Board Setup, Physical Stackup). Without a stackup, every layer counts as 35 µm, and the output says so.

## 1. Write the question file

The first line names the operating states:

```
pin     idle    busy
```

Use more than one state if the load currents change or a switch opens. Each value is then either one number for all states, or one number per state.

Every other line describes what is connected between two pins. A pin is the component's reference and the pad number, such as `U3.5`. The first pin is the positive side.

```
J1.1    J1.2    volts   12              # the board's supply
F1.1    F1.2    ohms    0.02            # a fuse, shunt, inductor or closed switch
D1.2    D1.1    drop    0.4             # a diode, in the direction of the current
U1.2    U1.1    amps    0.05    0.9     # input current of the 3.3 V converter
L1.2    U1.1    volts   3.3             # output of the same converter
U3.5    U3.8    amps    0.1     2.0     # a load: current enters at the first pin and leaves at the second
```

- A converter takes two lines: a load on the input and a supply on the output. The input current is the output power divided by the efficiency and the input voltage. This gives the average. To simulate a single switching state, see [the fan controller](../examples/fan-controller/question.txt).
- If a chip has several supply pins, join them with `+`, as in `U3.5+U3.9`, and the solver calculates how they share the current. `U3.5*` is one pin that is drawn as several pads.
- Ground needs no line of its own. The solver finds the return path in the copper.
- If you don't know a load current, use the maximum from the datasheet. The calculated drop is then on the high side.

`build/dc --help question` lists every line you can use, including copper temperature, plating thickness and pads without components.

## 2. Run `dc`

```sh
build/dc my-board.kicad_pcb question.txt --check                          # check the inputs: missing pins, assumptions, estimated run time
build/dc my-board.kicad_pcb question.txt                                  # voltage at each pin, most heavily loaded tracks and vias
build/dc my-board.kicad_pcb question.txt --why U3.5 --against U3.8        # where the voltage drops on the way to U3 and back, and what would help
build/dc my-board.kicad_pcb question.txt --picture page.html              # interactive 3D view for the browser
```

`--memory build/my-board.memory` keeps a cache, so that the next run only recalculates the nets that changed.

To compare two versions of a board, save both results with `--answer` and run:

```sh
tools/ftlc -O3 -o build/compare src/compare.cpp
build/compare before.json after.json                                      # exit code 3 if something got worse
```

### View the result

Open the page from `--picture` in a browser. Drag to turn the board, scroll to zoom, and click on copper to read the values there. The list on the left has the broken limits, the best changes and the worst places. Click one to go to it, or step through them with the arrow keys. `1`, `2` and `3` switch between exploded, stacked and top view, and `V` switches between current density and voltage drop. "Copy for your agent" copies the selected place as text, so that you can paste it into a chat.

To get a PNG image instead, for example for a report:

```sh
tools/ftlc -O3 -o build/show src/show.cpp
build/show page.html --check                                              # what the page contains, with numbered places
build/show page.html board.png                                            # the whole board
build/show page.html place.png --look 2                                   # number 2 of the list, close up
build/show page.html pin.png --at U3.5                                    # a pin, a component or x,y,layer
build/show page.html layer.png --top --layer F.Cu --volts                 # one layer from above, with a scale in mm
```

### Set limits

Limits go into the question file. The output then shows the remaining margin:

```
limit   U3.5 U3.8   volts 3.2                                             # minimum voltage between two pins
limit   copper      A/mm2 35                                              # maximum current density in any track, via, lead or zone
accept  area F.Cu /3V3  A/mm2 41 at 12.5 40.25 because it is 1 mm long, beside the pad  # reviewed and accepted, until it gets worse
```

If a limit is broken, or the result is too close to tell, the exit code is 3. You can use that in a script or in CI.

## 3. Read the output

| Line | Meaning |
|---|---|
| `part` | `volts` is the voltage that the load gets. Compare it with the minimum in its datasheet |
| `track`, `via`, `area` | `A/mm2` is the current density, highest first. What is acceptable depends on the temperature rise, which these solvers don't calculate yet |
| `lost`, `takes` | Voltage drop by net, and by track or via |
| `change` | The voltage drop that would remain after one layout change, best first |
| `off by at most` | Error bound of the value before it, for the copper as drawn. It doesn't cover wrong currents in the question file |
| `note` | Anything that was left out or joined, and why |

If there is no reliable result, the program prints `can't:` and the reason. The usual causes are unfilled zones, a pin with a different name on the board, and a track that stops just short of its pad.

`build/dc --help` lists all options.

## 4. Run `ac`

`ac` uses the same file with a `hertz` line. Describe the loop: what drives the current, and every component it passes through.

```
pin     on
hertz   1e5 to 1e8                                          # three frequencies per decade, or a list: hertz 1e5 1e6
U3.5    U3.8    amps    1                                   # the chip draws alternating current from its supply
C7.1    C7.2    farads  1e-7   ohms 0.01   henries 5e-10    # a capacitor with its ESR and ESL
L1.1    L1.2    henries 4.7e-6 ohms 0.03                    # an inductor
U5.1    U5.3    amps    0                                   # a meter: the voltage induced between these pins
```

| Line | Meaning |
|---|---|
| `seen` | Impedance of the loop, copper and components together: `ohms`, and `henries` (or `farads` where a capacitor dominates). `size` is the magnitude of the impedance in ohms, and `degrees` its phase |
| `part` | Current in each capacitor, and its phase (`degrees`) |
| `meter` | Voltage between two points without a load: crosstalk on a track, or the difference between two grounds. The track needs a termination, such as the chip at its far end (a line with `ohms`) |
| `back` | How closely the return current in the planes follows the track. A large distance means that something is in its way, such as a slot |

- Enter the capacitance at the working voltage. Small ceramic capacitors can lose half of it or more under DC bias. The datasheet has the curve.
- A `volts` line is an ideal source, with no impedance at any frequency. For a PDN check, give the regulator's output impedance as `ohms` and `henries` instead.
- For a switching converter, drive the loop at the switch and model the conducting diode as a small resistance, as in [the example](../examples/fan-controller/loop.txt).

### More that `ac` can do

- **PDN impedance.** `limit U3.5 U3.8 dip 0.05 jump 2` checks the supply of U3 for a 2 A load step with at most 50 mV of dip. The solver evaluates thousands of frequencies within your range. It reports where the impedance is too high, and which inductance and capacitance cause each peak. Add `switching 4e5` to check whether the converter's frequency or one of its harmonics falls on a peak. Set the highest frequency to 0.35 divided by the rise time of the step. Repeated steps can dip up to 1.5 times as far as a single one, so use a smaller `dip` if your load does that.
- **Decoupling.** `--change` ranks the capacitors and vias by how much a second one would help, and shows which ones can be removed. Close to a resonance, fewer capacitors can be better.
- **SPICE export.** `--network board.sub` writes the copper between all pins of the question as an RLC subcircuit for ngspice, LTspice and other SPICE programs. It is valid from DC to the highest frequency in the question, and contains only the copper. Add the components in your simulation.
- **Capacitance between nets.** `build/ac board.kicad_pcb --farads /SCK GND` needs no question file.
- **3D view and images.** `--picture page.html` shows the current on every layer, for each state and frequency. The light on the current lines oscillates with the phase of the current. `build/show page.html image.png --hertz 1e8` renders an image at 100 MHz. The view has the resolution of the mesh, so away from pins and narrow places it can average over a few millimetres.

## 5. Coils without a board

Instead of a KiCad file, both solvers accept a file with the dimensions of coils, zones, tracks, vias and pads. [shapes.hpp](../src/parts/shapes.hpp) documents every line. Two charging coils, 5 mm apart:

```
stack   0.07 0.2 0.07  5  0.07 0.2 0.07                                   # copper, laminate, copper, air, copper ...
coil    TX  round  turns 10  outer 43  wide 1.2  gap 0.2  layers 1 2
coil    RX  round  turns 7   outer 40  wide 1.5  gap 0.2  layers 3 4  at 3 0
```

The question file drives each coil in its own state, and adds ferrite behind both:

```
pin     tx      rx
hertz   1.28e5
TX.1    TX.2    amps    1       0
RX.1    RX.2    amps    0       1
ferrite below 0.2  thick 0.5  mu 200
ferrite above 0.2  thick 1    mu 200
```

`seen` gives the resistance and inductance of each coil. `pair` gives the coupling, the capacitors that bring both coils into resonance, and the maximum efficiency of the link.

`ac` can also search for a coil. Put a question mark at the dimensions you want to find, and give the inductance you need. It lists the coils that fit, lowest losses first:

```sh
# coil L1 round turns ? outer 40 wide ? gap 0.2 layers 1 2 inner 15
build/ac coil.txt question.txt --want 1e-5
```

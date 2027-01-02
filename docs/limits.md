# Known limits

Where the solvers are less accurate than their error bound says, and what they can't model. Most of this comes from independent reviewers (AI agents) who tried to break them with thousands of generated shapes and every net of twelve real boards. On the real boards every voltage from `dc` was inside its error bound.

## `dc`: direct current in copper

The solver measures the copper in each mesh cell along at least 16 scan lines. Very narrow gaps can fall between two of them.

### Shapes that can exceed the error bound

| Shape | How far off |
|---|---|
| Two tracks that separate at an angle of less than about 3 degrees. The gap at that point is narrower than anyone can etch | up to 2%, with a bound of 0.5% |
| A slit of 20 micrometres or less, where it leaves the copper between two scan lines and large mesh cells lie next to small ones. It can be bridged at one spot | 6 of 300 generated cases with a random mix of cell sizes (test `cut or whole`, whose limit of 1 in 20 was set after this result). Of 240 single slits of 2 and 5 micrometres, 8 exceeded the bound, the worst 0.9% off |
| Slits of a micrometre in a large net | 10 of 793 exceed the bound: nine by at most 0.8%, and one that is nearly horizontal by 1.8% |
| Slits of a micrometre within a degree of horizontal | 9 of 800 were rejected as "not joined", although there is copper around the end. With slits of 0.026 mm and wider it was 2 of 144,000 |
| Pads of 0.06 to 0.2 mm across in a disc of about a millimetre, in a large net | 14 of 300 exceed the bound. The worst of all 300 is 0.24% off (with 8 scan lines in a cell: 34, the worst 0.51%) |
| Copper that touches in exactly one point, such as 0.6 mm vias 0.6 mm apart, or an annular ring that just touches the next track. It counts as joined, or partly joined, without a warning. Moving the copper by 0.1 micrometre changes the correct result from joined to separate | 17 of 139 generated shapes, including ones thinner than 0.02 mm. None on the twelve real boards |
| A drill that just touches the edge of the copper | a micrometre decides the result |

### Values that can exceed the error bound

- **Current density in a zone right next to a pad** is often 10 to 30% too high, with a bound of 4 to 15%. On twelve real boards, 7 of 14,781 zones exceeded the bound: one because of a fault that has been fixed, five that were 6 to 9% off, and one that was 46% off.
- **Via current** where a zone reaches only part of the bare via barrel: up to 0.8% of the net's current, with a bound of 0.2 to 0.4%, in 4 of 114 generated nets. None on the twelve real boards.
- **Questions with loads and supplies between pins (circuits):** one of 1,414 values exceeded its bound, a voltage between two pins of one net that was 0.38% off with a bound of 0.28%.
- **With `--certain 2`**, which allows 2% instead of the default 0.5%: of 128 pads that copper nearly joins, one current share exceeded its bound (0.10 A of 20 A, with a bound of 0.07 A). With 1 or finer, none did.

### Not checked

The solver doesn't look for copper narrower than 0.01 mm, or for a narrow neck that two shapes form together.

### Memory

All nets of a 12-layer board with 1,307 nets and two states take about 5 GB.

## `ac`: alternating current in copper

### Where it applies

- **Only for boards much smaller than the wavelength.** All current flows in the copper, and nothing radiates. If the pins you ask about are more than a tenth of a wavelength apart (about 15 cm at 100 MHz), the result is "can't tell". `--anyway` calculates what the copper alone does.
- Floating copper and copper of other nets carries induced currents where there is a loop: zones, rings of track, groups of small zones that touch, two layers joined by vias at both ends. Left out are tracks that only branch, anything further from the driven copper than 5 mm plus a fifth of its size, and holes and rings smaller than 1 to 25 mm² (depending on the size of the loop).
- Diodes and transistors are fixed resistances, with the value that you give for that moment.
- Current enters a component evenly over its pad, or at the end of its lead. Include the component's own metal, and the loop from the pads up into it, as `henries`.
- Displacement current between nets isn't included in the resistance and inductance. `--farads` calculates the capacitance separately, and `--network` combines both for circuit simulation. All laminate is treated as one material, and solder mask is ignored, so an outside track under mask has slightly more capacitance than reported.
- If a current can only flow through two or more components of over a megohm each, the program stops with an error. One such component is fine.
- It can't calculate the voltage between two pieces of copper that nothing connects, because capacitance sets that voltage. A meter there is rejected. Terminate the track with what is at its far end, as `ohms`.

### Resistance at high frequency

Resistance is the least certain result. The current flows in a layer of copper a few micrometres thick, and the model for current crowding at an edge was fitted to straight strips.

- Allow 2 to 6% at 100 MHz. Copper roughness adds another 10 to 50% at that frequency, and isn't modelled.
- A track less than 1.5 times as wide as it is thick, such as 0.15 mm in 0.14 mm copper, also carries current in its side walls, which the model of two flat faces can't represent. Above a few skin depths its resistance is 5 to 8% too low, and up to 20% for a slanted track. The error bound gets much wider there, without a separate warning. A finer mesh doesn't help.
- At less than 1.3 times as wide as thick, such as 0.1 mm in 0.1 mm copper, the inductance below a few skin depths is also 10 to 20% too low. The error bound includes this.
- Where a gap between two edges has fewer than ten mesh cells, the resistance is less certain. The error bound includes this, and the mesh is refined where the current is large.

### Large boards

- The mesh stops at about 100,000 cells, and the error bound includes what that leaves open. On a computer module with ten layers and 14,000 vias, that was 3 to 6% in the resistance and 3 to 7% in the inductance of the supply loops we tried. `--certain 0.5` allows more cells, which halves the error and doubles the time.
- The run time is only known once it is solving. The estimate from `--check` was right for every question so far, but the range is wide, often 0.1 to 100 s.

### `--network`, `--change` and PDN limits

- `--network` solves both ends of the frequency range and interpolates between them. Voltages are within 0.5%, but the resistance alone can be 5% off in between.
- `--network` divides the capacitance between two nets over their pins. Only the pins in the question become nodes of the network.
- `--change` needs exactly one line with `amps`. For a second via it only counts the reduction in the first via's own resistance and inductance, so a real second via helps more: 2.7% where the prediction was 1.1%. Removing a via is predicted within 1%.
- `limit ... dip 0.05 jump 2` compares the magnitude of the impedance at every frequency with the allowed dip divided by the current step. In 400 generated supplies, each simulated over time, a single step never dipped further than that. Repeated steps at the worst moments went up to 1.5 times as far.
- For that limit, the highest frequency in the question has to match the step: about 0.35 divided by its rise time, so 350 MHz for a nanosecond. Add the chip's own capacitance as a line.

### Coils and ferrite

- A ferrite sheet is infinitely wide and lossless, with a relative permeability of at most 10,000. Higher values hardly change the result. A real sheet has to extend well beyond the coil, and adds losses of its own.
- The self-capacitance of a coil isn't modelled. Near its resonance the measured inductance rises, by 5% at a fifth of that frequency.

## `circuit`: SPICE netlists

The error bound covers the numerical solution of the netlist. It doesn't cover a model that leaves something out, such as the inductance of a track or the reverse recovery of a diode.

### Error bounds

- An independent reviewer solved 1,880 generated circuits with its own program. 1.6% of 24,000 values were outside their bound. The causes are repaired, and on the same circuits it is now 0.1% of 26,000 values, the worst by 1.6% of its value. A second review, with new circuits, is still to come.
- The program solves everything twice, the second time with a tenth of the tolerance. The bound is the difference between the two, plus the interpolation error between time steps. It is at least ten times the error allowed in one step, which is 0.01% of the largest value with the default `--certain`. At the operating point it also includes rounding: 1 microampere for a microohm at 400 V.
- At the moment an ideal switch closes onto a capacitor or a diode with stored charge, the calculated peak power is real for the netlist, and lasts for picoseconds. A MOSFET switches more slowly and has a lower peak.
- A diode without junction capacitance behind an inductor jumps from one voltage to another. The values are correct before and after the jump, and not defined within it.
- A source given as a function of `time`, such as `V=5*exp(-((time-4m)/2u)**2)`, is sampled at the maximum step of `.tran`, or 1,000 times per run. Shorter events can be missed. The points of a `table` or `pwl` of time, and the thresholds in `if(time>...)`, are always found, as are all edges of PULSE and PWL sources.

### Operating point and steady state

- A circuit can have more than one operating point, as a latch has. The program returns one of them. It says so if that point is unstable, but doesn't know whether there are others.
- A circuit without an operating point, such as a regulator with its own clock, starts with its supplies switched on at 0 s and every capacitor empty. The output says so.
- A run stores every waveform that it measures, up to 2 GB. That is enough for about 20 million time steps of one waveform. Longer runs stop with an error.
- `repeats` needs one clock for the whole circuit. It rejects converters with hysteretic control, transmission lines, and circuits with more than 400 capacitors and inductors. Loop gain is available up to half of the switching frequency.
- Self-heating doesn't change the electrical behaviour. Set the temperature of the whole circuit instead.

### Models

- Of 57 models from five manufacturers, 54 work. Of 21 more that the reviewer picked, mostly newer parts, 15 work. Four of its seven power MOSFETs use BSIM3, which is rejected. Use `--make` with the datasheet values for those. The model of the TPS54331 doesn't converge.
- Rejected by name: BSIM and MOSFET levels other than 1, 3 and VDMOS; LAPLACE sources; capacitors and inductors given by an expression; `m=` on a subcircuit; `.dc`, `.step` and `.four`; encrypted models.
- `^` is a power, as in ngspice. In LTspice and PSpice it is an exclusive or. The output points it out.
- A MOSFET with an oxide thickness and a doping (TOX, NSUB) gets a gate-to-bulk capacitance that falls with voltage. SPICE programs that keep it at its maximum give a different gate charge. For three power MOSFETs the feedback capacitance is 46, 72 and 534 pF, where the datasheets give 60, 65 and 550 pF.
- PTF, the excess phase of a bipolar transistor, is ignored.

## Reading KiCad boards

The copper area of each layer was compared with KiCad's own polygons, on 11 boards and a test board with every unusual feature we know of (`boards/odd`). It matches within 0.2%, and mostly within 0.03% (`exam/areas.tsv`).

- **Rejected, with the reason:** back-drilled vias and pads, dashed lines and hatched fills in copper, Bezier curves, files from KiCad 5.
- **Left out, with a note:** text and other graphics on copper layers. They don't belong to a net.
- Net ties and closed solder bridges join their nets into one, with a note. KiCad's design rule checker keeps them apart.
- Through-hole pads that a file from before KiCad 10 lists on the outer layers only: KiCad 10 gives them copper on every layer, and these solvers don't.

## Inputs you have to check

Copper thickness, laminate, the real current of each component, and the surroundings of the board. The error bound assumes that they are right.

# What it gets wrong, or can't do

Found by reviewers who tried to break it, with thousands of made-up shapes and every net of twelve real boards. On the real boards no voltage was
further off than the answer said. What is left:

## Direct current in copper

- Two tracks that part at less than about 3 degrees: up to 2% off where it says 0.5%. What lies between them there is narrower than anybody can etch.
- A slit of 20 micrometres or less can be joined at one spot where it leaves the copper between two scan lines and large cells lie next to small ones: in 6 of 300 made-up cases, with
  cells mixed at random (`cut or whole` in the exam, whose limit of 1 in 20 was set after seeing that). Of 240 single slits of 2 and 5 micrometres 8 were further off than they said, the worst 0.9%.
- The current for each mm in a filled area right next to a pad: 1 of 6,704 on seven real boards was 14% off where it said 5%. Since then a cell under the edge of a pad counts only for
  the part beside it: 0 of 7,716 on six boards are further off than they say.
- Pads of 0.06 to 0.2 mm across in a disc of about a millimetre, in a large net: 14 of 300 are further off than they say, the worst of all 300 0.24% off. (With 8 scan lines in a cell 34, the worst 0.51%.)
- Slits of a micrometre in a large net: 10 of 793 are further off than they say: nine by at most 0.8%, one that lies nearly level 1.8%. One that lies within a degree of level can be refused as "not joined" though copper goes round its end (9 of 800).
  Wider slits, of 0.026 mm and more, aren't (2 of 144,000).
- Copper under 0.01 mm wide isn't looked for, nor a neck that two shapes form together. Where a drill just touches the edge of the copper, a micrometre decides the answer.
- With `--certain 2` (rougher than usual: 2% allowed): of 128 pads that copper nearly joins, one share is further off than it says (0.10 A of 20, says 0.07). At 1 and finer none is.

## Alternating current in copper

- **Only for boards much smaller than the wavelength.** Every current goes round in the copper, none through the air. It says so when the pins you ask about lie more than a tenth of a wavelength apart (at 100 MHz about 15 cm).
- The ohms at high frequency are the least certain: they come from a layer of copper a few micrometres thin, and how the current crowds at an edge was learnt from straight strips. Allow 2 to 6% at 100 MHz. Rough copper adds 10 to 50% there, and
  that isn't in it.
- Between two edges with fewer than ten cells in the gap the ohms at high frequency are less sure. The answer says so, and asks for smaller cells where the current is large.
- On a large board, such as a computer module with ten layers and 14,000 vias, it stops at about 100,000 cells and says what that leaves open: 6% in the ohms and 8% in the henries of a loop of 18 mm there. `--certain 0.5` allows more cells, and takes minutes.
- `--network` solves both ends of the range and puts the frequencies between together from those: within 0.5% of the volts, but the ohms alone can be 5% off there.
- `--network` shares the capacitance between two nets out over their pins, and its pins are those in the question. `--change` takes one line with amps; of a second via it only counts what the first one's own ohms and henries lose, so a real one brings more: 2.7% where it said 1.1%. Taking a via away is within 1%.
- The current of a part enters evenly over its pad, and at the end of its leg. The metal of the part itself, and the loop from its pads up into it, are what you give with `henries`.
- What flows from net to net through the laminate isn't in the ohms and henries. `--farads` gives the capacitance on its own, and `--network` puts both together for a circuit. All laminate counts as one, and solder mask is left out: a track on the outside
  under mask has a little more than it says.
- A diode or a transistor is what you say it is at that moment: so many ohms.
- A sheet of ferrite goes on for ever to the sides and loses nothing. A real one has to reach well beyond the coil, and adds ohms of its own.
- A coil's own capacitance isn't in it. Near its resonance the measured henries rise: 5% at a fifth of that frequency.

## What isn't read from a board

Checked against KiCad's own polygons: on 11 boards and one with every oddity we know (`boards/odd`), the copper
of each layer is the same within 0.2%, mostly within 0.03% (`exam/areas.tsv`).

- It refuses, with the reason: back-drilled vias and pads, dashed lines and hatched fills in copper, Bezier curves, KiCad 5.
- It says so and leaves out: texts and other things drawn on copper layers. They are on no net.
- Net ties and closed solder bridges join their nets into one here, and it says so. KiCad's checker keeps them apart.
- Through-hole pads that a file from before KiCad 10 lists on the outer layers only: KiCad 10 gives them copper on every layer, we don't.

## What no solver here can know

Copper thickness, laminate, what a part really draws, and the air round the board. An answer is as good as what goes in.

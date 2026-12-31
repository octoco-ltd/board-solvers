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

## What isn't read from a board

Checked against KiCad's own polygons: on 11 boards and one with every oddity we know (`boards/odd`), the copper
of each layer is the same within 0.2%, mostly within 0.03% (`exam/areas.tsv`).

- It refuses, with the reason: back-drilled vias and pads, dashed lines and hatched fills in copper, Bezier curves, KiCad 5.
- It says so and leaves out: texts and other things drawn on copper layers. They are on no net.
- Net ties and closed solder bridges join their nets into one here, and it says so. KiCad's checker keeps them apart.
- Through-hole pads that a file from before KiCad 10 lists on the outer layers only: KiCad 10 gives them copper on every layer, we don't.

## What no solver here can know

Copper thickness, laminate, what a part really draws, and the air round the board. An answer is as good as what goes in.

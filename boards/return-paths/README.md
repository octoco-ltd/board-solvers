# Return paths: eight boards with known answers

Where the current of a track comes back through the ground copper, from 1 kHz to 10 MHz, on eight boards made up so that one
thing at a time changes. The answers come from `returns.cpp`, an earlier solver of ours that is not in this repository. A
solver of alternating current has to match them, or show why they are wrong.

## The boards

Each is 60 x 30 mm, with four layers as on a JLCPCB board of 1.6 mm with the stack JLC04161H-7628. On all but `shared`, a
track 0.35 mm wide and 48 mm long on the top layer, 8 mm from the upper edge, carries 1 A from the driver on the left to the
receiver on the right, and goes down into the ground at the receiver and up out of it at the driver. The ground is on the
second layer, 0.2355 mm under the track from the middle of one copper to the middle of the other, 15.2 µm thick, and stops
0.5 mm before the board's edge.

| Board | What changes |
|---|---|
| `solid` | Nothing: the ground lies under the whole track |
| `slot` | A slot 2 mm wide in the ground, from the upper edge to 10 mm past the track, under its middle |
| `split` | The ground cut in two under the middle of the track, joined by a bridge 1 mm wide centred 4 mm above the track, and one 6 mm wide from 12 to 18 mm below it |
| `shared` | A load's current, 1 A, comes in along a track 1 mm wide 5 mm from the upper edge and goes back through the ground. A sensitive track 0.2 mm wide that carries nothing runs from a sensor at the lower right to an ADC at the lower left, each joined to the ground where it stands |
| `layer-change` | A second ground on the third layer, the middles of the two grounds' copper 1.0802 mm apart (1.065 mm of core between them), joined only by a via beside the driver and one beside the receiver. The track goes through a via to the bottom layer 14 mm from the driver, runs 20 mm there, and comes back up |
| `layer-change-stitched` | The same, with a ground via 1 mm beside each of the track's vias |
| `slot-bridge` | Two grounds as in `layer-change`, the track on the top layer all the way, over the slot of `slot` in the upper ground |
| `slot-bridge-stitched` | The same, with four ground vias, two either side of the slot, 0.5 mm from it and 1 mm either side of the track |

| File | Holds |
|---|---|
| `<board>.txt` | The board, in the words of the solver that answered it (below) |
| `<board>.json` | Its answers at 41 frequencies |
| `<board>.flow.bin` | The return current in every cell at 21 of those frequencies, gzipped |

## A board's words

One thing on each line, `#` starts a comment. Places are mm from the board's upper left corner, with y running down.

```
board W H                         its size
cell H                            the side of a cell
sheet NAME DEPTH UM               a layer of ground: the depth of its copper's middle under that of the top layer, mm,
                                  and how thick its copper is, µm. One sheet or two, from the top down
copper NAME X0 Y0 X1 Y1           copper on that layer; later lines win
cut NAME X0 Y0 X1 Y1              no copper there
via X Y                           a via of the ground: it joins every sheet with copper there
track AMPS WIDTH DEPTH NAME X Y X Y ...
                                  the track that carries AMPS from its first point to its last, mm wide, at DEPTH like a
                                  sheet, its pieces along x or y. Under its last point the current goes down into the
                                  ground NAME; under its first point it comes up out of it again
then DEPTH X Y X Y ...            the track of the line before goes through a via at its last point to DEPTH, and on along
                                  these points
sense WIDTH DEPTH NAME X Y X Y ...
                                  a sensitive track that carries nothing: a source at its first point, joined to the ground
                                  NAME there, and an input at its last, measuring against the ground there
part X0 Y0 X1 Y1                  the outline of a part, only drawn
label X Y SIDE WORDS...           words on the picture; SIDE 1: they end at the point, -1: they begin there
```

The copper, the vias and the tracks lie on the grid of cells, so the copper is exactly what the lines say. Every via is
drilled 0.3 mm and has 20 µm of copper in its wall. The track's current goes down into the ground and comes up out of it
through such a via, and enters the ground evenly through the cells whose middle is within 0.3 mm of it; so does the current
of a via between two grounds. Where a track's via passes through a ground, the ground's cells whose middle is within 0.5 mm
of it have no copper. Copper conducts 5.8e7 S/m, as at 20 °C, and is 35 µm thick on the outer layers.

## The answers

`<board>.json` holds one value for each frequency of `hertz`: 41 from 1 kHz to 10 MHz, ten to a decade, each rounded to
two digits. The values are rounded to four significant digits, and all are for 1 A along the track.

| Key | What it is |
|---|---|
| `near` | The share of the return within 2 mm of the track's middle, on both sides and in both grounds: the mean over all cuts across the track, leaving out 2 mm at each end of each straight piece. It counts only the part of the return in step with the track's current (below) |
| `henry` | The loop's inductance, H, from the voltage the track's source needs |
| `area` | mm²: a flat loop of this area with the same current has the same magnetic moment. That says how strongly the loop sends and picks up |
| `error` | Only on `shared`: the size of the voltage at the sensitive track's input, V, besides that of its source |
| `changes` | Only where the track changes layers between two grounds: mm from the nearest of the track's vias to where the return changes layers, the mean over the ground vias, each counted by the current through it |
| `between` | Only with two grounds: of the track's current, what the capacitance between the grounds would carry. The solver leaves it out, so it has to stay small |
| `stored` | 2: every second frequency has a field in the flow file, from the first on |

Only `near` and the flow file are the part in step with the track's current: what flows at the moment the track's current
is at its peak. `henry`, `area`, `error`, `changes` and `between` count both parts.

## The flow file

`<board>.flow.bin` is gzipped, in the layout of every `flow.bin` in `boards/`:

1. Four bytes, a little-endian length, then that many bytes of JSON: the head. Its `grids` lists the grids that follow, in
   order. A grid has `nx` x `ny` cells of `h` mm from its upper left corner at `x`, `y`, on `layers` layers. Its `per` has a
   row for each of its fields, how a page weighs it, so the grid has as many fields as `per` has rows.
2. A field is first the currents through the right face of every cell, then what enters every cell from outside its layer:
   from a pin, a via or the other layer. Each of the two is `nx * ny * layers` whole numbers, the cells row by row from the
   upper left, one layer after the other: first the low bytes of all of them, then their high bytes. Two bytes `z` stand
   for `z / 2` if `z` is even, and for `-(z + 1) / 2` if it is odd.
3. The currents through the right faces are stored less a guess. Going through the cells in order, add to each the sum of
   the current through the right face of the cell on its left and that of the cell above it, both as already restored,
   halved and rounded toward zero. A cell at the left edge has 0 on its left, and one in the top row of its layer 0 above it.
4. The current through each lower face follows from the rest: what flows in from above, from the left and from outside the
   layer, less what flows out to the right.
5. If the grid says `onward`, each field holds only what changed since the one before it: add that one.
6. Times the grid's `unit` it is amperes. Less than `faint` units through a cell is only rounding (4 if the grid doesn't say).

Everything else in the head (`art`, `ways`, `labels`, `lamps`, `most`, `blend`, `size`) is what a page draws, or how, and so is
a grid's `back`: a page draws such a grid green, as the way back.

Here each file has one grid of cells of 0.5 mm, with one empty cell all round the board: 122 x 62 cells from -0.5, -0.5,
on one layer or on two (`twoGrounds`, the lower ground second). Its 21 fields are for `hertz[0]`, `hertz[2]` and so on to
`hertz[40]`, and `unit` is 0.0005: half a milliampere for 1 A along the track. A field is the solver's current in cells of
0.25 mm, added up over the faces of the cells of 0.5 mm and rounded so that every cell still passes on exactly what it
receives. In these files every cut across the track between its ends adds up to exactly 2,000 units, 1 A, against the
track's direction. `per`, `most` and `blend` only make a page draw the fields as 3 A, blended between neighbouring
frequencies.

## How the solver worked

1. It cut the ground into square cells of 0.25 mm. Neighbouring cells are joined by the resistance of the copper between
   them, 1.13 mΩ for each square of copper 15.2 µm thick. A via joins the cells within 0.3 mm of it on each layer it meets,
   through the resistance of its wall: 1.06 mΩ from one ground to the other.
2. The current between two neighbouring cells flows in a square patch as large as a cell. How strongly two pieces of
   copper are coupled is their partial inductance: Hoer and Love's exact formula between every patch and every piece of
   track, and between patches up to 12 cells apart; further apart, the first two terms of its expansion, within 2.2e-6
   of it at 12 cells. The sum over all pairs is a convolution, done by the fast Fourier transform for each pair of layers.
   A via stands upright, across all flat copper, so it is coupled only with the other vias and the track's own.
3. At each frequency it found the currents with which every cell passes on what it receives and the voltages round every
   loop add up to nothing: GMRES, restarted every 40 rounds and helped by a simpler board on which every patch feels only
   its own field, taken 1.6 times, solved directly. It stopped when what was left over was 1e-8 of the right-hand side,
   both as the root of the sum of their squares.

## How sure

**Against formulas.** The solver's own checks, on the same code as the boards:

| Check | The solver | Compared with |
|---|---|---|
| A track 100 mm long over a plain sheet: share within 2 mm at 20 kHz, 100 kHz, 1 MHz, 10 MHz | 12.75%, 46.92%, 92.12%, 92.55% | 12.66%, 46.94%, 92.04%, 92.52%, by the Fourier transform of an endless track over an endless sheet |
| The same: area of the loop | 23.550000 mm² at all four | Its length times its height: on a sheet the same on both sides of the track, how the return spreads can't change it |
| The same at 10 MHz: resistance and inductance of the loop | 212.813419 mΩ, 36.907089 nH | The heat in all its copper, 212.813425 mΩ, and the energy of its field, 36.907089 nH |
| A steady 1 A along a strip of ground 4 mm wide: what a sensitive track joined to it at two points 40 mm apart reads | -11.343013 mV | The same to 9 digits by formula |
| A track over a sheet 20 mm wide at 1 GHz: inductance per mm, with cells of 0.5, 0.25 and 0.125 mm | 0.37483, 0.36826, 0.36784 nH/mm | 0.36773 nH/mm for a strip with an even current over a perfect sheet, by its mirror image |
| A current down one via and up another, s apart, between two round grounds: the loop's area for s 2, 4, 8 mm | 2.160400, 4.320800, 8.641600 mm² | s times the distance between the grounds |
| The same, steady: how the resistance of one ground rises from s 2 to 4 to 8 mm | +0.254086, +0.264295 mΩ | +0.253733, +0.264136 mΩ, by formula with the mirror images of the vias: 0.14% and 0.06% apart |
| The same at 1 GHz: how the loop's inductance rises | +0.303113, +0.314877 nH | +0.303643, +0.316092 nH, by the same images: 0.17% and 0.38% apart |
| A track over two grounds that vias join every 2 mm along both edges: share in the upper ground at 10 kHz, 100 kHz, 1 MHz, 100 MHz | 50.20%, 55.83%, 95.84%, 99.30% | 50.06%, 55.71%, 95.81%, 99.28% for a line without ends, solved across it |

**With smaller cells.** With cells of 0.125 mm instead of 0.25 mm, at nine frequencies (a steady current, 1, 10, 30, 100
and 300 kHz, 1, 3 and 10 MHz), on the boards with one ground: the share moves by at most 0.07 point, the error on `shared`
by 0.13%, the inductance by 0.3% and the area by 1.4%, most on `split` at 10 MHz, where the current crowds through the
narrow bridge, four cells wide. On the boards with two grounds: the share by at most 0.08 point, the inductance by 0.32%,
the area by 0.52%, `between` by 2.4% and the place where the return changes layers by 0.05 mm.

**What it leaves out.**

- The current is a clean sine. A real edge also has faster parts, which stay even closer to the track.
- The current is even through the thickness of the copper. That holds to about 10 MHz, where the skin depth is 21 µm, more
  than the ground's 15.2 µm. The track itself is a strip with an even current.
- Capacitance, so the current is the same all along the track: at 10 MHz the track is far shorter than a wave. Between two
  grounds it is about 65 pF; `between` says what it would carry.
- Every other current on a real board.

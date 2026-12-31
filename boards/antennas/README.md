# Antennas: 40 cases with known answers

What an antenna on a circuit board sends, and what its radio sees at its end. There are 38 cases at 51 frequencies from 2
to 3 GHz, and the two chip antennas of our board Gander at 112 frequencies: 61 from 0.78 to 0.96 GHz and 51 from 2 to
3 GHz. The answers come from `antenna.cpp`, an earlier solver of ours that is not in this repository. It follows the field
in time, brick by brick (K. S. Yee's method). A solver of radio fields has to match them, or show why they are wrong.

## The cases

| Cases | What they are |
|---|---|
| `board-10` to `board-90` | TI's inverted-F antenna, as in its note SWRU120D, at the edge of a ground 28 mm wide and 10, 15, 20, 25, 30, 35, 40, 50, 60, 75 or 90 mm deep |
| `under-0` to `under-7` | The same antenna at the edge of a ground of 46 x 50 mm, whose copper on the lower face goes on 0 to 7 mm under the antenna |
| `plate-1` to `plate-30` | The same antenna and ground, with a flat metal plate as large as the board 1, 2, 3, 5, 7, 10, 15, 20 or 30 mm behind it |
| `upright-3` to `upright-120` | A wire 28.8 mm long upright on a square metal plate 3, 10, 20, 30, 45, 60, 90 or 120 mm wide, the radio at its foot |
| `wire` | A wire 57.5 mm long in free space, the radio in its middle |
| `chip` | Johanson's chip antenna 2450AT18A0100001E on its maker's evaluation board of 46 x 20 mm, without the board's matching parts |
| `gander-2440`, `gander-868` | Our board Gander, the one in [`../gander/`](../gander/), with both its chip antennas: the 2.4 GHz one sends, or the 868 MHz one |

The laminate under TI's antenna is 1.112 mm thick here, though TI measured it on 1 mm ([How sure](#how-sure)); that of
the chip's evaluation board and of Gander is 1.6 mm, all with a permittivity of 4.5 and a loss factor of 0.02.

| File | Holds |
|---|---|
| `<case>.txt` | The case, in the words of the solver that answered it (below). Gander's two have none: see [Gander](#gander) |
| `<case>.json` | Its numbers |
| `<case>.bin` | Its pictures of the field, the current in its copper and its gain in every direction, gzipped |

## A case's words

One thing on each line; `#` starts a comment. Places are in mm, with y up, and the upper face of the board is at z 0.

```
band LOW HIGH AT                  GHz: 51 frequencies from LOW to HIGH, and the frequency of the pictures and of
                                  the power. 2 3 2.44 if not said
board THICK ER LOSS               the laminate: mm, permittivity and loss factor. 1.6 4.5 0.02 if not said
outline X0 Y0 X1 Y1               the laminate; several lines add up
ground X0 Y0 X1 Y1                copper on both faces, joined all along its edge by vias
top X0 Y0 X1 Y1                   copper on the upper face; bottom: on the lower one
shape top|bottom X Y X Y ...      the same with corners of its own
via X Y                           joins the two faces
feed X Y up|down|left|right WIDE  the radio at X Y, into the copper that way, which is WIDE mm wide there: the copper
                                  is opened by one brick across its width, and a radio of 50 ohm drives the gap
probe X Y                         or the radio in a pin from the lower face to the upper one; without a board, in the
                                  first brick of an upright wire that starts at z 0
coil X Y up|down|left|right NH OHM
                                  a coil across a gap of one brick in the copper at X Y, along that way, with a
                                  resistance in series
metal X0 Y0 X1 Y1 Z               a flat sheet of copper at height Z
box X0 Y0 X1 Y1 Z0 Z1 ER LOSS     a block of plastic from Z0 to Z1: permittivity and loss factor
wire X Y Z X Y Z                  a copper wire along one axis
chip 2450|868 X Y up|right EDGE   one of the two chip antennas (below): its middle, the way it points from its feed,
                                  and the edge of the ground, where its feed starts
brick H                           the size of the bricks at the antenna, mm. 0.5 if not said
room D                            the air round everything, mm. 28 if not said
picture WIDE STEP                 the width of the pictures and their step, mm. 320 2.5 if not said
plane x|y|z AT                    a plane to picture the field in. z 1 if not said
```

A case has exactly one `feed`, `probe` or `chip`.

## The answers

`<case>.json`:

| Key | What it is |
|---|---|
| `case` | The case's name |
| `ghz`, `re`, `im` | The impedance the radio sees at its port, ohm, at each frequency |
| `at` | GHz: the frequency of the pictures and of the power below. The laminate's and the copper's losses are set for it |
| `in` | At `at`, of 1 W that a radio of 50 ohm could give without matching parts: what goes into the antenna |
| `out` | What of that leaves as radio waves, through the box round everything ([step 2](#how-the-solver-worked)) |
| `board_heat`, `copper_heat`, `coil_heat` | What of it heats the laminate, the copper, and the coils inside the chips |
| `far` | What leaves, summed over the far field in every direction: a check of `out` |
| `gain` | dBi, the strongest direction, for 1 W into the antenna |
| `cuts` | dBi every 5 degrees in three circles, for 1 W into the antenna: about x from +y towards +z, about y from +z towards +x, about z from +x towards +y |
| `sphere` | 30 and 60: the size of the gain grid in the field file |
| `planes` | The pictures in the field file. `normal` 0, 1 or 2: a plane across x, y or z, at `at` mm. Its two axes, u and v, are y and z across x, x and z across y, x and y across z. A picture is `wide` x `high` places `step` mm apart: the place in column i and row j lies at u = `u0` + (i + 0.5) `step`, v = `v1` - (j + 0.5) `step`. `electric`: below |
| `copper` | The grid of the current in the copper, in the same way: x = `x0` + (i + 0.5) `step`, y = `y1` - (j + 0.5) `step` |
| `lines` | Only where there are wires: for each wire, its ends `from` and `to`, mm, and in `amps` its current, A, positive when it flows from `from` towards `to`, brick by brick from `from`: the real and the imaginary part in turn, for 1 W available ([phase](#the-phase)). The bricks along a wire are `brick` long at its ends and at the radio, and longer between; where their borders lie isn't stored |
| `thick` | mm of laminate; 0 without a board |
| `art` | What a page draws: a letter for its kind, x, y, its length along x and along y, z and its height. `b` laminate, `c` copper on the upper face or on both, `u` copper on the lower face, `m` a metal sheet, `k` a block, a chip's too. Only `m` has a z, and only `k` a z and a height: the rest have 0 there |
| `seam`, `left` | How the run went: see [How sure](#how-sure) |
| `bricks`, `steps`, `seconds` | How large the run was: bricks, time steps, and seconds on the machine that ran it |
| `other_re`, `other_im`, `their_re`, `their_im` | Only on Gander: see [Gander](#gander) |

## The field file

`<case>.bin` is gzipped. In it, one after the other:

1. For each picture of `planes`: the real part, then the imaginary part, of the field that crosses the plane, its part
   along the plane's normal: `wide` x `high` bytes each, row by row from the upper one.
2. If the case has `copper`: the current in it, as the real parts of its x and y components, then their imaginary parts:
   `wide` x `high` bytes each, row by row from the upper one.
3. The gain in every direction: 30 rows of 60 bytes. Row i looks (i + 0.5) x 6 degrees down from +z, and column j
   j x 6 degrees from +x towards +y. A value b is b / 4 - 40 dBi, for 1 W into the antenna; -40 means -40 or less.

Each byte is stored less the one on its left: add it to the one before it, modulo 256, starting each row from 0. Read
the sums in parts 1 and 2 as bytes with a sign, from -127 to 127, and in part 3 as bytes without one, from 0 to 255.

The values of one place, two in a picture and four in the copper, give the field as `full * |b| * b / 127^2`, where `|b|`
is the root of the sum of their squares. So each holds the root of the field, and weak fields keep their shape. `full` is
2 A/m in a picture and 60 A/m in the copper; anything stronger is cut to it. The fields are for 1 W available from the
radio without matching parts. With parts that match it more gets in: scale them by the root of what then gets in,
over `in`.

A picture shows the magnetic field or, where `electric`, the electric field over the impedance of free space: whichever
crosses the plane the more strongly near the edges of the space the solver worked in, where it is the wave and not the
field held near the antenna. Here it is the electric one only with the metal plate 2 to 7 mm behind the board. The
current in the copper is the step of the magnetic field from just above the board to just below it, so it is that of
both faces together. The current in a metal plate is not stored.

## The phase

The complex values, in the pictures, in the copper and in `lines`, are amplitudes (peak values, not RMS): those of a
radio of 20 V behind 50 ohm, which can give 1 W. Their phase is the pulse's, not the radio's. Each is the answer to the
pulse, divided by the pulse's size at `at` but not by its phase φ: to refer it to the radio's voltage, multiply it by
cos φ - j sin φ. φ is -162.98° on the 38 cases with the band 2 3 2.44, 106.59° on `gander-2440` and -172.33° on
`gander-868`. It is -360° x `at` x t0 - 90°, where t0 = 11.34 / (π (F1 - F0)) is when the pulse is strongest and F0 to
F1 its band: 1.125 to 3.875 GHz in the 38 cases, 0.45 to 3 GHz on Gander. On `wire` and the eight `upright` cases, the
current where the wire meets the radio, so turned, is 20 V / (Z + 50 ohm) within 1.1° and 2.6%; within 0.6% on all
but `upright-3`.

## Gander

Gander is 120 x 68 x 1.6 mm. Places here are those of its Gerber files, from which its copper was read: KiCad's x, and
68 less KiCad's y. Its four layers are two sheets here, the upper two as one and the lower two as the other, and a place
counts as copper if there is copper within 0.4 mm of it along x and y. A band 0.3 mm wide along the board's edge is copper
on both sheets. Every plated hole of its drill file joins the two sheets, and so do vias all along the edges of the copper
they share. Two corners are kept free of copper, for the chips: x below 6.5 with y above 61.5, and x above 110 with y above
57. The 2.4 GHz chip lies at 1.7, 65.4, pointing up from the ground's edge at y 61.5; the 868 MHz chip at 115, 66,
pointing right from x 110.

Each case was solved twice, once with each chip sending and the other's port ending in 50 ohm, both times with the
losses set for the case's own `at`, 2.44 or 0.868 GHz. `ghz`, `re` and `im` are for the chip of the case's name.
`other_re` and `other_im` are what reaches the other chip's port of a wave sent from this one, as a ratio of the two
waves. `their_re` and `their_im` are the other chip's own echo when it sends, as a ratio of the wave that comes back to
the one sent, against 50 ohm. Far from `at` all of these are less sure, as the losses are those at `at`. The pictures are
of a plane 1 mm above the board, 400 mm wide, and the copper is a grid of 120 x 68 places of 1 mm.

In the earlier solver's runs, what one chip sends to the other came out the same both ways at the case's `at`: -38.14 dB
both ways at 2.44 GHz, and -41.92 and -41.90 dB, 0.2% apart, at 0.867 GHz, the frequency nearest 0.868. Each file holds
one way only, so the files can't show this.

## How the solver worked

1. It cut the space into bricks: as large as `brick` where the case pins them, at the radio, at the edges of copper and
   at the ends of a wire, but twice that where copper ends at the board's own edge; 0.35 mm larger for every millimetre
   away from there; and at most an eighteenth of the wave at the top of the band, 5.6 mm here. Round everything there is
   `room` of air, and round that 10 bricks that swallow the waves that leave (CPML). On Gander the bricks are 0.4 mm at
   the board's faces, at most 1.5 mm across it, and grow to 7 mm in 60 mm of air; in the chips they are 0.4 or 0.5 mm.
   Each brick has the electric field on its edges and the magnetic field on its faces.
2. It sent one short pulse into the antenna, through 50 ohm, and followed the field step by step until the ports were
   quiet, down to 1e-4 of their loudest, or for at most 60 ns (on Gander 2e-5 and 150 ns). A Fourier sum over every step
   gives the voltage and the current at the ports at every frequency. One over every few steps, nine to a period at 1.3
   times the pulse's top frequency, gives the rest at `at`: the field across the pictures, at the board, along the wires
   and on the box, the surface three bricks inside those that swallow the waves, from which it works out the waves far
   away.
3. Copper is thinner than any brick: it is a sheet whose resistance is half that of the skin of one face, as both its
   faces carry current, of copper of 5.8e7 S/m. A sheet of brick edges acts as if it reached about a third of a brick
   further, so a free edge of copper lies 0.35 of its brick inside where the case puts it, and copper about one brick wide
   is one line, which acts as a strip 0.92 of a brick wide. A coil or a resistance is one brick. A wire is one line of
   brick edges, which acts as a round wire with a radius of 0.23 of a brick (Noda and Yokoyama): 0.138 mm in these cases.
4. What is inside the chip antennas isn't published. Here each is a block of ceramic of its size (permittivity 7.5, no
   loss). Copper covers its two end faces from the board up to a strip 0.8 mm above the board (0.4 mm in the 868 MHz
   chip), half as wide as the block, that runs from each end towards the middle and stops half a brick short of it. A
   coil and a resistance in series join the two halves across that gap of one brick: 4.05 nH and 6 ohm in
   2450AT18A0100001E, 31.7 nH and 13 ohm in 0868AT43A0020001E. A radio of 50 ohm drives the gap of one brick between the
   ground's edge and the feed, a strip of copper one brick wide on the board that runs to the inner end of the nearer
   pad. `art` holds the pads, the feed (from the ground's edge, the gap included), the block and the fold of the 868 MHz
   chip.

## How sure

**Against formulas, and against NEC2**, which solves for the current in wires and has no bricks: a method that works
in another way. NEC2 (nec2c 1.3.1) had wires of the same length and thickness, the half-wave one in 81 pieces.

| | The solver | Compared with |
|---|---|---|
| A wire of 61.18 mm, 0.23 mm thick: in tune at | 2.308 GHz, with 72.7 ohm | 2.326 GHz, with 72.0 ohm (NEC2) |
| The same at 2.45 GHz | 90.4 + 56.3j ohm | 86.1 + 49.0j ohm (NEC2); an endlessly thin wire has 73 + 42.5j |
| Its directivity | 2.21 dBi | 2.18 dBi (NEC2) |
| A wire a tenth of a wave long: resistance and directivity | 1.735 ohm, 1.79 dBi | 1.97 ohm and 1.76 dBi, by the formulas for a short wire; 1.7 to 2.1 ohm by NEC2, with pieces of 0.3 to 1.1 mm |
| A quarter of a wave upright on an endless metal floor: in tune at | 2.307 GHz, with 36.3 ohm | Half the wire above, as the floor's image makes it: 2.308 GHz, with 72.7 / 2 ohm |
| A square loop of 15 mm at 500 MHz: radiation resistance | 0.0138 ohm | 0.0122 ohm, by the formula for a small loop |
| Its inductance and directivity | 51.0 nH, 1.74 dBi | 49.2 nH by the formula for a thin square loop, and 1.76 dBi |

A patch of 37.3 x 28.8 mm on 1.6 mm of laminate with a permittivity of 4.4 is in tune at 2.451 GHz by Hammerstad's
formulas, which are good to a few percent. The solver finds 2.362, 2.370 and 2.366 GHz with bricks of 0.8, 0.5 and
0.4 mm: 3.5% lower, and finer bricks don't change it. No patch is among these cases.

**Against TI's measurement.** TI printed its inverted-F antenna on a board and measured it (SWRU120D). The solver had
the antenna's shape from TI's table, and a ground of 46.4 x 89.0 mm, the size of the ground copper in TI's design
files, without its parts, tracks and holes, on 1.112 mm of laminate like the cases:

| | Bricks of 0.6 mm | Bricks of 0.4 mm | Measured by TI |
|---|---|---|---|
| Best match | -29.2 dB at 2.40 GHz | -37.6 dB at 2.40 GHz | -24 dB at 2.42 GHz |
| Better than -10 dB | 2.25 to 2.64 GHz | 2.25 to 2.63 GHz | about 2.26 to 2.62 GHz |
| Gain, strongest direction | 2.9 dBi | 2.9 dBi | 3.3 dBi |

The depth of the best match is the least sure number here: near a perfect match a small change moves it a lot. TI's
note says it measured the antenna on 1 mm of FR-4. These cases have 1.112 mm, which the earlier solver's code credits
to the same note. On 1 mm the same solver finds the best match at 2.42 GHz, where TI measured it (-40.3 and -33.8 dB
with bricks of 0.6 and 0.4 mm), better than -10 dB from 2.27 to 2.68 and 2.67 GHz, and the same 2.9 dBi.

**The chips are fitted, not predicted.** For each chip the solver put its block on Johanson's evaluation board with the
matching parts of the datasheet (coils with a quality factor of 40, capacitors of 200), and tried coils and resistances
in the block until it was in tune where Johanson measured it. The echo, against the markers printed on Johanson's
measured curves:

| Echo | The solver | Johanson's datasheet |
|---|---|---|
| 2450AT18A0100001E, 4.05 nH and 6 ohm, at 2.37, 2.45 and 2.59 GHz | -9.2, -11.5 and -8.0 dB | -10.6, -16.0 and -10.6 dB |
| 0868AT43A0020001E, 31.7 nH and 13 ohm, at 858, 868 and 878 MHz | -14.6, -23.5 and -15.8 dB | -14.5, -23.1 and -14.3 dB |

The resistance sets what heats the chip, and with it how deep the match is: with 14 ohm and 4.40 nH the 2.4 GHz chip's
echo at 2.45 GHz would be -14.0 dB. The earlier solver kept 6 ohm, with which 77% of what gets into that chip in `chip`
leaves. Its notes give 74% as measured, but the datasheet we read, of 18 July 2014, gives no efficiency to check that
against. Of what gets into the 868 MHz chip in `gander-868`, 14% leaves and 73% heats the chip, and its strongest
direction has -5.9 dBi. Johanson's datasheet gives 26% radiated and a peak gain of -2.5 dBi on its evaluation board:
the model fits the chip's echo but turns more of its power into heat, so `out`, `far` and `gain` of `gander-868` are
likely too low. Each block was fitted at its own frequency: what each chip does at the other's frequency, on Gander,
is an estimate.

**In these files**, checked again from the files alone:

- What goes in is what leaves and what heats, to 0.0025 of the 1 W available (the most on `wire`).
- `far` is `out` within 1%: from 0.990 of it on `upright-3` to 1.002.
- The gain of the field file, summed over all directions, gives `far` over `in` within 0.9%.
- At `at`, `in` is one less the square of the echo, worked out from `re` and `im` against 50 ohm, within 0.00025 (on
  `plate-1`): about what the rounding of `re` and `im` to 0.01 ohm and of `in` to four places allows. On `gander-868`,
  whose 0.868 GHz lies between two of its frequencies, the nearest gives 0.0065 less.
- A picture is the solver's own field up to the bricks that swallow the waves, and beyond them the field worked out from
  the box ([step 2](#how-the-solver-worked)). In the 3 mm before those bricks the two agree within 1% (`seam`, the root
  of the mean square of their difference over that of the field), but differ by 1.7 to 2.1% with the plate 2 to 7 mm
  behind the board.
- Every run stopped quiet: `left`, the loudest the ports still were in its last stretch against their loudest, is at
  most 1e-4.

## What it leaves out

- A case round the board, a battery, a cable, a hand, and every part on the board but the antenna.
- On Gander: its four layers are two sheets, its tracks are copper like the rest, and its parts aren't there.
- The metal plates are flat sheets of copper with no thickness.
- The losses of the laminate and the copper are those at `at`, at every frequency of the case.

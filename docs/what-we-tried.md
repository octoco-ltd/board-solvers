# Design notes

What we tried while building the solvers: what worked, what was dropped and why, with the measurements. Check here before you try something again. Most of these problems were found by the test suite or by a reviewer, not by inspection. The reviewers were independent AI agents with test shapes and reference solvers of their own.

Faults described in the past tense have been fixed, or the error bound covers them. Terms on this page:

- **Round**: one pass of meshing, solving and estimating the error. Both solvers start with a coarse mesh and refine it until the error bound is small enough.
- **Node**: the corner of a mesh cell (`corner` in the code).
- **Tile**: a square of 4 × 4 initial mesh cells. All cells along copper edges in one tile have the same size.
- **Error bound**: what the programs print as "off by at most".
- **Test boards**: Fern (2 layers), the CO2 light (4 layers, planes with many small openings) and the fan controller (2 layers) are in [boards/](../boards). The others are open-hardware boards that the test suite downloads.

## Meshing the copper

The mesher measures copper along horizontal scan lines through each mesh cell.

### Copper near a hole that isn't connected to it

To find the copper that a hole connects to, the mesher looked a fifth of a cell outside the edge of the hole. In large nets, with 0.6 mm cells, that reached copper beyond a gap. A via drilled inside a wider one conducted as if it was still there, and a via that ran past a plane of its own net without touching it counted as connected. Of 60 generated holes, 55 were 13 to 39% wrong or wrongly connected, without a warning. Four reviews had missed it, and none of 4,215 nets on nine real boards is affected.

The fix is to look at the scan line that crosses the hole, because copper that touches the hole begins exactly at its edge. Three cases needed extra care:

- No scan line crosses a horizontal slot near its long sides.
- Near the top of a hole, the scan line leaves it many cells further on.
- A hole that just reaches the edge of its track leaves slivers that lead nowhere. A third of the current was attached to those.

Each was found by an existing test, or by comparing every net of nine boards before and after the change.

### Slits

To see whether a slit continues between two scan lines, the mesher follows its edges from one line to the next. At a tight bend an edge had that slope for only 0.3 micrometres, and a whole track of the Jetson AGX Thor came apart. The copper on the next line therefore has to lie across the slit as well. The tests check both directions: cut copper has to come out cut, and whole copper whole.

A U-turn tighter than a mesh cell was up to 5.8% off, and asking for more precision didn't help. A node is one point for all copper that is joined there. Where a slit ends inside a cell, the copper on both sides of it is joined one cell too early. The current jumps across, the cells beyond carry none, and the error estimator sees nothing there. So the solver looks for exactly that: current that leaves one piece of copper at a node and goes straight into another beside it. The size of this current shows how much is missed. Assuming slower convergence there as well cost 19% more cells and wasn't needed.

The error estimate at the end of a slit was too low. The part of a slit inside the cell where it ends has no effect on the solution, and splitting that cell doesn't always show it. Measurements showed that three times as much is right, which costs 2 to 11% more cells. In the smallest cells it has to stay as it was. Nothing can reduce it there, and with the higher estimate two tests could no longer reach 0.5%.

### Nearly horizontal tracks

A track that ends one nanometre higher than it begins was up to 8.6% off. Only exactly horizontal edges had a scan line of their own, so the width of this track was rounded to whole lines over its full length. The estimated error was 0.0000%, and splitting the cells once didn't show it. Boards from other layout programs have many of these tracks. Edges that are nearly horizontal are followed in small steps.

### Narrow tracks

- A slanted track narrower than the space between two scan lines falls apart. So the initial cell size follows the narrowest track. Tracks under 0.04 mm don't count: those are outlines of filled shapes, and following them made every cell tiny. Necks in copper zones are searched for one by one.
- Thin tracks that meet inside an initial cell of 0.6 mm: 59 of 954 were wrong, and the estimator can't warn about a junction that it doesn't see. Where copper narrower than half a cell turns or branches, the cells start at twice the width of that copper. Starting even smaller gained nothing and cost up to three times the cells.
- A track folded back at under 20 degrees closes in a wedge finer than the smallest cell, which was 5 µm. The result was right, but its error bound stayed at 0.7%. Cells one size smaller (2 µm) fixed that. No board needs it, so it costs nothing.

### Scan lines per cell

There are 16 scan lines in a cell. With 8, copper of only a few cells was measured too roughly.

| Scan lines | Tiny pads outside their error bound, of 300 | Extra time |
|---|---|---|
| 8 | 34 | |
| 16 | 14 | up to 12% |
| 32 | none | 10 to 35% |

Starting with small cells at small pads was tried as well. With 16 lines it adds nothing, so it was dropped.

### Holes and slits smaller than a mesh cell

Holes, slits and bends inside one cell didn't show in the error estimate. A plane with openings closer together than a cell was 25% off with an error bound of 0.2%. All cells there miss the same, so their voltage gradients agree.

Each cell stores how much copper edge it has and which way that faces. Current that runs straight at an edge shows how much is missed. At first this doubled the number of cells, through false alarms at plated holes and cut ends, where current does go through. It still costs 1 to 31% more cells on the real boards.

### Straight tracks by formula

From two half-widths away from anything that touches a track, the current is uniform and its resistance follows exactly from length over width. The solver replaces such stretches with a resistor. This covers 84% of the squares in the signal nets of the VME-WREN, but saves only a tenth of its cells: most of those nets are about 20 squares long, and pads and bends dominate. A long net gets 2 to 3 times cheaper, and a single straight track 4 times.

The tests found four faults in this on the way:

- a cut end that crosses into finer cells (65% off)
- a cut end on the border of a tile
- a tip of copper that touches nothing
- weights stretched beyond a cell

Nets of a few dozen cells also need a second refinement, because a single small change can be a coincidence.

### Not solved: contact at a tangent

Some copper touches the rest over less than a sixteenth of a cell, at a tangent, such as a track that just reaches a pad. Whether it counts as joined depends on how the board is rotated.

## Error bound and refinement in `dc`

### Where the error is

A few tiles hold most of the error. On Fern, 10 of 1,653 tiles hold 75% of it, and on the CO2 light 5 of 3,549 hold 70%. They are at necks and pins, not at the many vias. A formula for what coarse cells miss around a small hole gave only 2 to 12% of the correction needed, so it was removed.

Refinement aims for the same error in every cell. With the same number of cells, the result is 3 times closer than when it aimed for the same error in every tile.

### The estimator finds the place, and a refinement gives the size

The error estimator compares the voltage gradient in each cell with that of its neighbours. It finds the right tiles nearly as well as hindsight. Its size is right for a whole board, and 2 to 5 times too small at a sharp corner. So the error bound comes from an actual refinement.

The estimator also has blind spots, and refining only where it points doesn't show them. So there are some extra rules:

- In nets under 1,500 cells, every cell is split to get the error bound, and we only assume that this halves the error.
- If the calculated copper loss falls after a refinement, the change proves nothing. With the same copper it can only rise, so the edges were cut differently and that hides the rest. The solver then does another round.
- It also does another round when a change is no smaller than the one before. Six boards showed us this case and the falling loss.

Two other indicators didn't help: the copper loss in a tile, and the depth of a gap that ends inside a cell (30 to 170% more cells, and the error bound was no better).

Adding the loss from current crowding around a via to the equations was wrong. The result then converges from both sides, and a refinement no longer shows how far off it is.

### Small cells next to a large one

Small cells against a large one have no node in common with it, so nothing compared the gradients on both sides. A whole bend could hide in one large cell at the end of a turn (0.3% off with an error bound of 0.17%). So the current through such a side is compared as seen from both sides. This costs 2 to 4% more cells on the largest boards, and 29% on the ULX3S, where the ground net takes one round more. A first version only looked for current that goes in and straight out again. Its result depended on where the board lay on the grid.

### Pins that carry little current

An error bound on the total copper loss says nothing about a pin that carries little. Pins behind a neck were 1.2% off while the loss of the net was right within 0.3%. So the solver sends four random currents through all pins. They show which cells matter to any pin, and the error bound covers the voltage of each pin. When only a few pins are outside the target, one more solve with the existing factorisation shows which cells decide those, and only they are split.

### All current through one small via

This was 12% wrong with an error bound of 0.3%. The current crowds into a spot far smaller than a cell, and the gradient in the cells around it stays smooth. The battery pad of the Jetson Thor is connected through one such via of 0.1 mm. The missing loss has a formula, known from oil wells: I² ln(0.2 cell / r) / (2π σ t). With this in the estimate, those cells get finer. We only found this because tiles of another size gave another result. Compare two settings to find what the estimator can't see.

### When to stop

- A few tiles needed more than three splits in one round. The search for a threshold then fell to zero and refined all 10,686 other tiles along with them. A tile that is as fine as it can get in this round no longer counts.
- Where copper touches over a micrometre, no smaller cell can reduce the estimated error. It belongs in the error bound but must not trigger another round: that filled 3 GB.
- The limit is now that same 3 GB, estimated from the equations before they are assembled. The first limit, 30 million cells, allowed 6 GB. A net that doesn't fit at 0.5% is solved less precisely, and the output says so (a plane with 12,000 openings: 0.8%).
- Seven rounds are too few when each one finds one more bend. A net of 3,000 cells used them up on a slit and stopped at 0.52%. Below 50,000 cells in all rounds together the solver may take twelve, which costs milliseconds.

## Current in tracks, vias and pads

### Track current

The mean current density over the cells of a track was up to 6% wrong, because no cell knows how wide the track really is. But the equations conserve current at every node. So the solver takes a weight that rises from 0 before the track to 1 after it, and adds up the node currents of the cells in which it rises. That is exact to 9 digits, whatever the mesh looks like. Where a formula replaces a track, all its current is in that formula.

This only goes wrong when the weight also rises in other copper. That happened where a track leaves another at a sharp angle (`#RESET` on the Jetson Nano, 3% off). To avoid it, the solver removes the track's own cells and looks at what is still connected. That lies wholly before the track or wholly after it.

A node may only have a value between 0 and 1 if every cell on it is added up. Otherwise the current of the missing cell is lost: 0.2% on a track of 0.09 mm. The first fix moved every node under a pad to the side of the pad, including those that the copper around them had already settled, and a track on the OpenESC carried 0 A instead of 0.0455. Only the nodes with a cell that isn't counted have to be moved. Two harder tests found both faults: tracks between components behind a long lead, and all six real boards.

An oval pad has the shape of a track, but current enters all along it. Two pads of the ULX3S were treated as tracks and were 1% off.

A round whose cells are as large as the track says nothing about the error of the next round. It gave an exact current an error bound of 78%.

### Via current

For vias in parallel the error bound has to include two things: how far off the voltages of the net can be, and how much the current still changed in the last round. With only the larger of the two, 3 of 8,525 vias were outside their bound. For tracks the larger one is enough.

Smaller cells around every via with a large current made Fern four times slower, mostly for nothing. Only cells larger than the hole itself mattered.

### Current that enters through the metal on a pad

The metal of a component on its pad lets the current in within 0.1 mm of the edge. Modelling this broke two results that had been exact.

The current in a track is read at nodes where no current may enter, and a cell at the edge of a pad reaches into the track. Tracks shorter than a cell were 0.8% off. The current entering at each node is known, so it can be counted before or after the track. That is exact again, to 8 digits.

The current sharing between the pads of one transistor was 1.2% off, and 0.17% once the estimate included what the solder misses within a cell.

### Pads that share a current

When copper nearly joins two pads, a few micro-ohms decide how they share the current. The change in the last refinement is too optimistic there. Two very fine runs of the OpenESC differed by 0.2 A of 20 A, and each gave an error bound of 0.04 A. The bound therefore includes the uncertainty in the bit of copper that each pad has for itself. It uses the larger of the last two changes, because one of them can be small by chance.

Of five pads that share a current, one moved by 0.03 A in the last round and gave that as its error. It was 0.15 A off, and the other four had moved by up to 0.18. So we added a rule that none of these pads gets a smaller error bound than the average of all of them. After a better rule, 660 random circuits and the OpenESC came out the same without it, so it was removed.

### How a component connects to the copper: 78 or 85 mV

An agent without our solver wrote its own for the fan controller and came out 8% lower. With the same assumptions both agree: three of five nets to the last digit, and all of them together within 0.5%. The difference was in how a component connects to the copper:

- The metal of a component on its pad is at one voltage, so the current leaves near the edge and not evenly. We had left that out, which gave 2.4% too much on this board.
- For a lead in a hole we used solder and brass, with 26% of the conductivity of copper. The other solver used a perfect conductor. That accounts for 5.6%.

That is why the first line of every result (`given`) states what was assumed, and the question file can change it (`copper legs 50`, `pads even`).

## Ranking layout changes

A current of 1 A between the two pins, multiplied by the board's own current, gives the share of the voltage drop in each track, via and zone. The share isn't yet the saving. Twice the width saves half of it where all current must pass, and nearly all of it where there is another path. So the solver makes each promising change and solves the net again, until even the full share of the next candidate can't beat the best change found. In 20 nets that was 68 of the 316 possible changes, and none of the others was better.

A pad with rounded corners is stored as lines, and an arc as many short ones. The first version suggested making the edge of a pad twice as wide, and half of an arc because a thin track ended on it. We found both by making each suggested change in the board file, as a user would.

## Alternating current

### Method

Voltages belong to the nodes, and the unknowns are the currents in the cells. Every cell couples magnetically to every other one, so the equations are solved iteratively (GMRES). In each iteration the currents are made to balance at every node with the equations of `dc`, in real numbers, where a cell is weighted by the magnitude of its impedance. This takes 10 to 50 iterations at any frequency and with cells of any size, and no complex system has to be factorised.

Each layer is two sheets, one for each face of the copper. One sheet in the middle of the copper makes the inductance 1 to 16% too high at 100 MHz. At first the two faces were only separate from 1.2 skin depths on. Between planes the current moves to the inner faces much earlier, and the resistance of two planes was 7% too low from 2 to 5 MHz. Two sheets do no harm from half a skin depth on, so that is where the solver switches.

We missed that for a while because resistance and inductance were judged together. At high frequency the resistance is a few percent of the whole, so "within 1%" said nothing about it. Judge them separately.

### What the two reviews found

The first reviewer found 31 faults. Five of them gave a wrong number that looked certain. Among the 31:

- Copper of other nets was left out unless it was a zone. A ring of track under another one takes away more than half of its inductance. Floating copper counts for the same reason.
- The equations counted as solved when the residual was small compared with the whole. That says nothing about a resistance that is a thousandth of the whole: one was 37% off. A solution counts once its resistance stops changing.
- Copper of 64 skin depths and more had no edge corrections.
- The voltage of a track that ends in a high resistance came out at 2.9 times the right value. Each iteration balanced the current at every node to one part in a thousand million, and through a component of a megohm even that is a large voltage. Those currents are balanced twice.

The second reviewer counted results outside their error bound. One in thirty of the generated shapes had a resistance outside its bound, nearly all above 5 MHz. There were eight causes, and none of them was the one we guessed first. They are marked "second review" below.

### Skin effect at copper edges

At an edge, current also flows in the side wall, and it crowds more than a mesh cell can show. That is the same at every edge, so each cell there gets a correction, calibrated on a single strip ([src/ac/edge.hpp](../src/ac/edge.hpp)). Without it the resistance is up to 25% off with 8 cells across a track. With it 4 cells are enough, and the result hardly depends on the cell size any more.

- Cells smaller than a third of the copper thickness are outside the calibrated range. They gave results three times too large, or none. No cell gets that small, and none needs to.
- Two cells across a track can't show that the current crowds at its edges, because both halves carry the same. 2 to 12% of the resistance was missing, and as the two cells agree with each other, nothing warned about it. Three cells do show it. (Second review)
- Two rows of the correction table were wrong, those for cells just half full of copper. The calibration uses a strip whose two last cells are half full, and rounding put one of them below half and the other above, where another rule applies. Smaller cells made thick tracks 40% worse, and no test used cells of that size. (Second review)
- At the end of a slot the correction is too small, because it was calibrated with the current along the edge. Where two thin slots leave a bridge of 1 mm in a plane, the current turns around their ends and crowds there far more. At 54 MHz 7% of the resistance was missing with an error bound of 5.5%, and nothing asked for small cells. Current that goes straight at an edge, or away from it, reveals such a place, because along a track there is none. It adds to the estimated error, and other shapes hardly change.

### Skin effect at slanted edges

A slanted edge needs a correction of its own. Up to 10 MHz it hardly matters. At 100 MHz slanted tracks came out 5 to 11% too high, and 25% with coarse cells. The correction is calibrated for four slopes, and at 45 degrees also by where the edge cuts the cell. That gives results within 2%, and 0.8% off on average on strips that weren't used for the calibration. We also tried another cell size for slanted tracks, which helped wide ones and harmed narrow ones.

One test of this passed by luck. Two tracks at 45 degrees with 0.3 mm between them were within 1.8% in resistance at 100 MHz. Shifted by a fraction of a cell, the same version was 4 to 7% too low. The test tries four positions, and each has to pass. For a while one of them stayed 6.5% off, and looking at the mean of the four hid that. There were three causes:

- The corrections had been calibrated for edges cut exactly as asked, and the solver sees them a sixteenth of a cell higher. The calibration uses strips at many angles and positions, and pairs that face each other, all as the solver sees them.
- Each cell worked out the direction of an edge for itself, from a few scan lines. It also has to ask its neighbours.
- A sliver of copper, 0.4% of its cell, only joined the cell beside it if its own bit of edge was long enough. Otherwise it had a current of its own. This one caused the 6.5%.

### Narrow and thick tracks

In a narrow track one edge affects the other. The edge correction was calibrated on strips eight thicknesses wide. As long as the current is even through the copper, two flat faces don't have the same field at a distance as the solid copper between them, and in a narrow track that difference reaches the other edge. The extra term is the same for every cell size and goes with the logarithm of the width. Without it a track twice as wide as it is thick had 4 to 7% too little inductance below 1 MHz, and one three times as wide 1 to 2%. (Second review)

In a track as thick as it is wide, the effect of one edge on the other needs three or four cells across, and no cell is smaller than about a third of the thickness. That term is therefore faded out, and 10 to 20% of the inductance was missing without a warning. Finer meshes were further off than the first one, and agreed with each other. The size of the faded part is known, so the error bound includes it.

### Vias and planes

#### Coupling between a via and the planes beside it

The magnetic field of a via lies along the copper of the planes, and keeps the current in the planes on the face where it comes in. Vias coupled to vias and planes to planes, but this coupling was missing. The planes around a via had half of their resistance at 100 MHz, and two vias between two planes came out 13 to 23% too low with an error bound of 3%. The tests had a formula for the inductance of two vias, which matched within 1.5%, and none for the resistance. The coupling costs next to nothing: from a distance, a box of copper sees a via at sixteen points. (Second review)

#### A via through a plane

The field of the via drives a current out on one face of the plane, around the rim of the hole and back on the other face. No net current passes there, so nothing showed that the initial cells were too large. The resistance was 8% too high with four planes. The current that turns around the rim also goes through the thickness of the copper. That short vertical current has a field of its own. Leaving it out cost 3%, and more with smaller cells. (Second review)

#### The rim of a via hole

Current at the rim of a via hole goes down the barrel, or around through it. The rim got the correction for a free edge, which is up to 16% too much. The path around through the barrel also had resistance and no inductance, so at 70 MHz it carried ten times the current that it can. The first inductance we gave it was the same for every piece of the rim. Smaller cells then made the total smaller again, and a neck between two vias gained 8% resistance with each refinement. A shorter piece of the rim now gets more inductance, in step with its resistance. (Second review)

#### A via in a cell much larger than the via

The current crowds around the via, and the four nodes of such a cell can't show that. To them it seems to enter on a circle of a quarter to two thirds of the cell. Nothing warned about it, because a cell with a via in its middle has no current of its own. Where the voltage of the copper mattered the cells were small anyway, so it only showed where a capacitor had nearly all of the voltage. Two planes at 100 kHz had up to 6% too little resistance, and a supply loop on a public board 2.5% too little, with an error bound of 2.2%.

The ring of copper from the barrel to that circle has a resistor of its own, by the formula for a ring. That is within 1.2% in cells of 1 mm, at every position in a cell. We first added it to the elements that connect the barrel to the copper. There it also impeded the current that only runs around a hole through its barrel, and a loop at 10 MHz got 1.6% too much inductance. It belongs between the two, where only the entering current passes.

### Metal on a pad at high frequency

At direct current the metal on a pad is at one voltage. Applied at 100 MHz, that made it a perfect conductor without a field of its own. All current went in along the outermost 0.006 mm of the pad, and the cells kept getting smaller. In `ac` the current enters evenly over the pad.

### Current that varies inside a mesh cell

On a real board the inductance rose by 1% with each round. We first looked for copper that smears its field across a gap. Two parallel strips showed that to be right within 0.5%, so we put the rest down to many small errors. There was only one. Around a via or a pad, where the current spreads out, 3,000 cells gave 5 to 11% too little inductance and 50,000 still 2%, and the error bound was smaller than that.

Within a cell both the current and the voltage that drives it vary, and the product of their means leaves out what those variations have in common. That term belongs in the equations. When it was added to the result afterwards, a coil and its capacitor resonated at one frequency and were measured at another.

The voltages at the four nodes of a cell can also ask for a current that bends within the cell (`bend` in the code). At first this mode only saw its own magnetic field, which is weak, so it grew far too large and took energy away. It took two fixes:

1. We gave it the field of all other cells as well. That made the inductance right, but not the resistance. Where large cells meet small ones, the small errors of all those others still excited it, a hundred times more than the current really bends. Two planes 1.5 mm apart came out 7% too high at 100 MHz. We had cleared those mesh transitions earlier, looking at inductance only.
2. We made the mode stiff, without coupling to other cells. That gives 1.2% on coarse cells, with fewer rules and less to add up.

### Refinement and error bound

#### Cells at an edge

The current rises steeply towards an edge however small the cells are. So its change from cell to cell can't be the measure for the error in the resistance: it asked for 300,000 cells for one track. What counts is whether the cell is smaller than the distance to the next copper, because that is how the edge correction was calibrated.

#### Large cells in a plane under a track

The return current in a plane flows in a strip as wide as the track. Cells of 4 mm can't show that, and as they all carried about the same, nothing told the solver to refine. The result was 10.1 nH "within 2%", where 6.7 is right. A drill hole somewhere in the plane was enough to cause it. Each large cell therefore looks at the smaller ones above and below it on the other layers. The estimate follows the real error closely: 4.0 nH where it was 4.6, and 2.2 where it was 2.3. It also made the solver five times faster, because the cells only get small there.

#### Missed refinement requests

Where the result is uncertain the solver asks for smaller cells, in squares of 0.25 mm. The mesher looked those up every 0.5 mm, so some were missed. The next round then looked the same as the one before, and that counted as converged.

#### Capacitors with far more voltage than the copper

Cells were refined where the current changes most from one to the next, relative to all the voltage in the loop. At 330 kHz a capacitor of 39 nF has a thousand times the voltage of the copper, so nothing ever counted. Two thin planes between a chip and that capacitor stayed on the initial cells, and the resistance was 6.7% too low with an error bound of 3%. A change in current from cell to cell adds resistance too, so it is compared with the resistance as well. (Second review)

We had first given every component less weight. That fixed one loop, changed nothing on 71 other boards and cost a round on each. We had blamed the inductor in that loop, and the cause was the rim of a via again. The ring resistor for a via in a large cell came later, for the same loop (see [Vias and planes](#vias-and-planes)). With that in place the comparison with the resistance hardly matters any more: on 13 shapes it changed one.

#### Close to a resonance

An inductance that is 1% off gives a resistance that is 7% off there, because currents flow that are out of phase with the source. The uncertainty of the inductance only counted for the inductance. How much of it comes out as resistance follows from the currents that are already there: voltage times current in each cell, once as they are and once with the current conjugated.

#### One request that splits a whole tile

All edges in one tile have cells of one size, and on a large board a tile is 8 mm wide. So the first request for a smaller cell splits them all. On a straight track, seven more cells to split became 44,000 cells. A tile is left alone when its requests are worth less than a thousandth of the estimated error. We first used a hundredth, and a tenth of what other cells gain for their cost. Both held back steps that pay off on real boards, and the Jetson Nano took twice as long.

### Iterative solver

#### Weights

The weights that balance the currents only affect the speed of convergence, but that can decide whether there is a result. We used the full impedance of a cell, including its effect on itself. A small cell beside a large one also carries the currents of its large neighbours, which makes it much stiffer than it looks. Two changes helped: that stiffness went into the weights, and each step starts with what the one before already knew. The loop on the largest board went from 112 to 39 s, and two questions on real boards that had no result after 300 iterations have one.

#### Tried and dropped

| Tried | Result |
|---|---|
| A better first guess (preconditioner) that includes the larger scales and the layers across | 56 iterations, where 35 are enough |
| Sharing search directions between several currents through the same copper | A third fewer iterations, but keeping them orthogonal costs as much |
| Solving small stacks of cells exactly in each iteration | Fewer iterations, each so much more expensive that nothing was gained |
| Starting with cells of 4 or 8 mm | No result in 300 iterations |

#### Reference node

All voltages of a net were measured from its first node. That failed on two public boards:

- On one, that node belongs to a sliver of copper, 1% of a square. It was hardly connected to the rest, and at 100 MHz there was no reliable result.
- On the other, the currents balanced to a hundred-thousandth instead of a billionth. A capacitor of 4.7 ohms was the only return path there, and the imbalance in its current made more voltage than milliohms of copper have. The last and most precise step fell apart after 91 iterations, and its result was used all the same: 0.004 A through a component that carries all of the 1 A, and four times the resistance.

Three changes fixed it, and each would have been enough. Voltages are measured from a node with copper all around it, which makes the equations four hundred times better conditioned. The currents from each step are balanced once more where a component has more than 0.1 ohm. And a step that moves the result ten times more than the one before it is thrown away. Before that we tried to balance each iteration twice as precisely, which cost a fifth of the speed. None of the generated shapes had shown these faults.

### Copper of other nets

When copper of other nets was added to the model, it got cells as small as those of the tracks in the question: 146,000 to begin with on the largest board. So the solver looks at it twice, first in squares of 0.2 mm, and where that says it may matter in squares of 0.05 mm. Its cells may be 1.4 times as large as on a driven track of the same width. That leaves 42,000 cells, with the same results.

### Frequencies between the solved ones

Most frequencies don't have to be solved. The currents at one lie between those at its neighbours. The solver combines the solved currents so that no voltage is left around any loop made of them. The voltage left around other loops shows how far off that is, and is itself the best thing to add to the combination. The first error estimate for this took each cell on its own and gave 13% where the resistance was right to 0.03%. With the field of the residual included it is right within a factor of two.

### RLC network at direct current

A network made from 10 MHz upwards had 31% too much resistance at direct current, and gave 0.01% as its error. It is therefore also solved at 1 Hz.

### Capacitance between close plates

The edge correction for charge was calibrated with nothing near it. In two plates closer together than a cell is wide, the charge crowds at the edge only as far as they are apart. So the correction has to shrink, by the square of the distance over the cell size. Without that, two plates of 5 mm, 0.1 mm apart, were 10% off at first and took 31,000 cells to come within half a percent. With it they start 0.2% off and take 1,100.

In very small cells at a corner the correction took off more than there was, and the equations had no solution.

The reference value was also wrong, by 0.3%. The formula includes the capacitance from each plate to far away, and its distance is the one between the faces.

### Best efficiency of a wireless charging link

The usual formula takes the coupling and the Q of each coil. But each coil also causes losses in the copper of the other, and with both currents flowing those add up or cancel. For two coils of 40 mm, 5 mm apart, that extra term is 0.4 ohm, next to their own 1.1 and 0.8 ohm. With it included the best efficiency is 84.8% instead of 83.3%, and it takes other capacitors: 92 nF where the coil's own inductance asks for 66 nF. A test that puts those capacitors and that load on the same coils found it. The two never agreed better than 0.3%, however small the cells.

### A return path that `--check` didn't see

To find a current without a return path before anything is solved, `--check` cuts the copper into cells of 16 mm. The run itself then got the same check, so that both say the same. But a track of 0.1 mm at an angle slips through cells that large, and a third of such tracks were rejected. No test had one: all test tracks were 0.12 mm or wider, or lay along the grid. So the large cells can only confirm a return path. Where they find none, the solver's initial mesh decides.

## Speed

### `dc`: threads, mesh and lookups

- Nets too large for one thread got all threads, one net after the other, and for a third of the time only one thread had work. With all threads in one pool, a free thread helps the longest net first, and starts the next one when nobody has anything to share. Together with the changes below, the CO2 light went from 2.8 to 1.1 s on 4 cores, and the VME-WREN from 33 to 22 s.
- Nine of ten cells in a plane are solid copper, and each went through 16 scan lines. A run of them is recognised at once: full on every line, and every line joined to the next. Count those two separately. A cell with a line in two pieces is joined twice there, and once that made up for the line that wasn't full.
- Looking up what lies at a point went past every edge of a plane in that strip of the board. Instead, each square of half a millimetre knows its own edges, and what its middle lies in. The middle must not lie on a round number: boards are drawn on those, and an edge right through it is on neither side.
- Merging uniform cells took 13% of the time in small nets, because it filled the whole bounding box of the net, which is mostly empty. That box is split first.

### Coarser meshes at the start

| Tried | Result |
|---|---|
| Initial cells of 0.15 to 0.3 mm instead of 0.1 mm | 10 to 34% more cells on the VME-WREN |
| Initial cells twice as large | Each round is cheaper, but it takes one round more. Holes smaller than a cell are missed: the VME-WREN was 0.75% off with an error bound of 0.35% |
| Initial cells 1.5 times as large | Sound, but only for the largest nets |
| Tiles of 2 cells instead of 4 | 15% fewer cells, but no time gained overall |
| Tiles of 1 cell | Tests fail where very fine cells meet the largest ones |

We also took back a coarser target for the first rounds. They aim at 0.75%, and the last round then gives 0.25% where 0.5% is allowed. Aiming at 1% saved 3 to 17% of the cells, and of 511 shapes and 1,539 nets still none was outside its error bound. But in the test suite the current sharing between the pads of one transistor, at 20 A, went from 0.1% to 0.6% of all current off, and errors of 0.24% became 0.4%. A tenth of the time wasn't worth that.

### Cache of unchanged nets

`--memory` is a cache file, used instead of a program that keeps running ([src/parts/remember.hpp](../src/parts/remember.hpp)). The key covers everything that the result of a net depends on, and the program itself. Without the program in the key, an agent that changes the solver would get the results of the old one. The test suite tries thirteen kinds of change, and the output has to be the same as without the cache, to the last digit.

### `ac` on the largest board

The time went from five minutes to 46 seconds, with the same results. Profiling showed five causes, and none of them was the method:

1. The two faces of the copper were each added up separately. Together they share the lookup of every number, and the sum takes a sixth of the time.
2. One large cell of a plane kept its box from being divided, so thousands of small cells on the other layers were added up one by one. The cell is divided there, but only inside that sum.
3. Every via coupled to every other one through a table of 210 million numbers. Distant vias are grouped, as cells are.
4. The search directions were made orthogonal one after the other, with a pass through all of their memory each time. Doing them all at once, block by block, avoids that.
5. The last and most precise solve started again instead of continuing.

An iteration went from 510 to 100 ms.

The coupling between 14,000 vias and the planes came later. Each box of copper evaluated every distant via, on each of ten layers. That was a third of the time: 62 s where it had been 43. It now takes less than half of that, with one tree for all layers, and three heights instead of ten where a box is about as wide as the board is thick or wider. With the sums at the nodes on all cores as well, the loop takes 54 s.

- Treating stacked vias as one, with a number for each height, was tried and dropped. It needs half of the square roots and is no faster, because it reads more than it saves.
- A large square of a plane must not be put in a small box only because a small track runs above it. A via close to it would then count as distant.

### Compiler and arithmetic

With FTLC, the way a loop is written decides its speed. The same sums ran at 19 or at 47 Gflop/s on one core of an Apple M3. A sweep over long columns with `__builtin_fma` becomes fused vector operations. A small square block kept in registers spilled two registers at every step.

An earlier comparison of dense arithmetic on the same chip, for the `tile` that was then in `src/parts/sparse.hpp`:

| Source and compiler | Billion operations a second, one core |
|---|---|
| GCC's `vector_size` types, FTLC 0.5.7 | 18.6 |
| The same source, FTLC 0.5.6 | 3.3 |
| The same source, Apple's compiler | 41 to 50 |
| Plain loops, FTLC | 11 |
| `__builtin_fma`, FTLC | 6 to 11 |

FTLC has no NEON intrinsics and no inline assembly. Measure again with every version.

These didn't help:

- Wider registers. FTLC already builds for those, and Clang gains a tenth.
- Keeping freed memory for the next array. FTLC does that itself, and its arrays don't use our own `operator new`.
- Letting each unknown fetch its neighbours instead of sorting a list of all.

## Equations

### Order of elimination

The unknowns are ordered by their position on the board (nested dissection). The board is halved again and again along the line that crosses the fewest unknowns, with minimum degree in regions of 12,000. That takes half the arithmetic of minimum degree alone, and the halves can run in parallel. Smaller regions were worse.

### Rounding

- A sheet of copper connected to 5 V through 10 MΩ came out 7% off, without a warning and with every pivot positive. Checking that the currents add up couldn't show it: the large resistance was lost in the rounding of the small ones. So the solver estimates how far rounding can grow (`doubt`) and stops with an error when it grows too far. `net` also puts the result back into the resistors one by one and corrects it. On IBM grid 3 that took our own error from 3.1 µV to nothing.
- In any total, a small wrong part hides beside a large sound one. It happened in the estimate of the rounding error, and in errors relative to the largest current. Judge each unknown and each point by itself.
- The metal of a component is connected to all copper under its pad, and those shares have to add up to 1. Under a pad of 5 cm they missed it by 1e-12. Solder conducts 1e8 times as well as the copper there, so that was enough to lose 5 parts in a million of the power, and our own check rejected a right result. The limit of that check stayed. The sum keeps track of what each addition loses (Kahan summation).

### Reference node and separate pieces of copper

If a net is held at 0 V at a node with next to no copper, the whole net depends on that sliver, and the check on rounding stops the solver. The reference is the node with the largest share of the pin.

Separate pieces of copper gave wrong voltages when the equation solver ordered by position. Such a piece can be numbered in the middle of another branch, and was then eliminated twice. No test had both. A test by formula with the program's own initial cell size was missing as well.

### Published voltages of the IBM grids

4,152 of the 30,636 voltages of grid 1 differ from ours by more than their own rounding. A third solver (SciPy, nothing merged) agrees with ours within 5 nV. So the published files are good to about 6 µV, and the limit in the tests is 10 µV.

### A program generated for each circuit

We compared a generated program, with every step written out and no loops, with an ordinary one that has its steps worked out beforehand. Both were built with FTLC and solved a grid of resistors:

| Points | Generated program | Ordinary program |
|---|---|---|
| 36 | 0.66 µs | 0.92 µs |
| 100 | 2.3 µs | 3.5 µs |
| 400 | 33 µs | 22 µs |
| 1,024 | 166 µs | 87 µs |

Generated code only helps in small pieces, such as the model of one transistor. Don't generate it for whole boards.

The ordinary program solves 1,024 points in 87 µs with new values each time, which is about 11,000 variants a second on one core. Work out the steps once, and then only change the values.

## Circuits

### Interpolation between time steps

The step size is controlled by the error of the charges and fluxes. A circuit without capacitance has none, so nothing limited the steps. The average of a rectifier without junction capacitance was 0.01% off, with a bound of 0.0004%. Both solutions used the same steps and made the same error.

Each step has six points, and peaks and averages come from the polynomial through them. For a smooth waveform each divided difference is smaller than the one of the next lower order, and the error is about the last difference times that ratio. If the differences don't decrease, there is a corner or a jump between the points, and the error is up to several times the largest of them. The fifth difference alone isn't enough: it is zero for a corner at about 0.79 of the step. This estimate now limits the step for every waveform that is measured, and is part of the error bound.

### Events between two points

A peak detector that conducts for 1 µs at the top of a sine was missed by some of the solutions. The junction voltage is smooth even if the current isn't. So the solver interpolates it, finds its maximum between the points, and evaluates the device there.

### Corners inside a step

When a diode starts to conduct between two points, the current is zero before that moment and rises in a straight line after it. The polynomial through the six points overshoots: a supply showed 0.06 A flowing backwards, with a bound of 0.016 A. The points themselves give no sign of it, because their divided differences fall as they do for a smooth curve. The solver now inserts a point of the polynomial halfway between two points into all circuit equations, and checks how far one Newton step moves it.

The corner of a function such as `min(2, V(a))` has an exact time. The step now ends there, where the solver used to approach it with ever shorter steps.

### Steps that are too short

After a switch closed next to a 550 µF capacitor, the steps went down to 1e-28 s. The last digit of the charge, divided by such a step, looks like a large current, and the step control reacted with even shorter steps. Estimating that rounding error and allowing for it wasn't enough: of 160 generated converters, nine still stopped without an answer.

Each step now solves for the change of every voltage and current since the step began, and the charge of a linear capacitor or inductor is calculated from that change alone. The rounding error no longer grows when the step gets shorter. All 160 converters have an answer, including four that no earlier version could solve.

### Voltages that jump

The switch node of a converter without any capacitance jumps when the inductor current reaches zero. A shorter step doesn't help there, so the solver has to recognize the jump and step across it. Its first rule compared the error of the present step with that of the first rejected one. That error depends on where in the step the jump falls, by a factor of ten, so the rule missed some jumps and the run stopped. The solver now compares with the last rejected step that was at least ten times longer. At a jump the error stays the same, at a steep edge it falls.

### The value right after an edge

After an edge the solver takes one very short step to find the new slopes, and reports the end of that step as the value right after the edge. When a switch connected a 1 µF capacitor to 1 ohm, the peak was 9.888 A with a bound of 0.001 A, and 9.900 A is right. Both solutions used the same short step, so their difference didn't show it. The step is now shortened until the requested signals hardly change within it, but not below 1e-18 s. With 1e-22 s the matrix covered 30 orders of magnitude and the solution was useless.

### Periodic steady state

- The first version gave no answer for 49 of 80 generated converters. Each period started with a tolerance based on the current at that moment, which is picoamperes in a switch that is off. The maximum of each current from the settling run is now used.
- Newton's method on the state after one period (shooting) fails in discontinuous conduction. The inductor rings with the diode capacitance until the next period, and the phase of that ringing depends strongly on the output voltage. Anderson acceleration, with plain periods in between, converges for all of them.
- The small charges on a switch node follow the large ones within one period. The remaining error is therefore judged one period later.
- The method also finds periodic states that aren't stable. One converter was reported with 27.20 V, but it oscillates at half of its switching frequency and its output is 27.98 V. The solver now calculates the stability of each periodic state, reports an unstable one, and gives no verdict on its limits. A transient compares the last period with the third one before it. With the fourth one before it, this oscillation was invisible.
- While the solver searches, a trial state can contain an inductor current that a diode blocks. The first step turns it into a voltage pulse of millions of volts for less than a femtosecond. Newton's method then can't reach the usual absolute tolerance, and now stops when a correction is below 1e-12 of the value itself.
- Stability was first calculated by disturbing each charge and flux in turn. Some of these disturbances are impossible in the circuit, such as a current against a diode, and a stable converter was reported as unstable. The disturbances are now taken from the circuit's own response after one period (Arnoldi's method). That also takes fewer simulated periods.

### Transmission lines

The far end of a line received straight lines between the time steps of the near end. With a capacitor at the end, the peak was 0.6% too low at every tolerance. The line now passes on the interpolating polynomial.

### Settings for other programs

`.options cshunt` adds a small capacitor to every node to help other programs converge. Applied literally, it made op-amp models oscillate at femtosecond periods, and the run never finished. It is now ignored with a note.

### What a review found that the tests didn't

All 45 tests passed when the first reviewer started. The worst finding was a limit reported as kept at twice the allowed current. `I(M1)` and `Id(M1)` in one question each inserted an ammeter in the same pin, and the second one disconnected the first. Most findings came from combinations like this, and not from a single feature.

## The test suite

### Injected faults

A solver that returned only "not a number" passed 19 of 20 tests, because a comparison with it is never true. That is why `exam/run --broken` breaks the solver on purpose, and every test with a result has to catch it.

Run every injected fault after each large fix, not only the new ones. Each fault was caught when it was written. After three rounds of fixes two weren't caught any more, because another rule covered the same shapes. One test needed a harder shape: openings of 0.15 mm, far apart, where the broken solver is 11% off with an error bound of 0.4%. The other rule turned out not to change any result: 458 slits were equally right with and without it. But without it the ULX3S takes 24% more cells and twice the time.

### Writing a test

- Measure the cost in cells and not in seconds. Time depends on the machine and on who else uses it. Every board in the suite has a limit on its number of cells, just above what it takes now, and that limit only goes down.
- A new test has to fail on the old code. Ours for the 10 MΩ rounding error didn't. With a grid of 0.49 mΩ resistors the old solver happened to stop with an error. With 0.43 mΩ it gave 3.6 µV where 2.5 V was right.
- The test for "power in equals copper loss" first compared a number with itself, and agreed to 15 digits. It now adds up the loss from the voltages in every bit of copper, and that agrees within 3 parts in 10 million.
- One reference result was wrong. A round hole drawn with 48 corners on the circle leaves a sliver of copper where the real one just touches the edge, which makes 4% difference to the result. Corners outside the circle settled it, with two resolutions that agree within 0.01%.
- Build with a second compiler before every merge, not once a week (`exam/run --second`). Our `quoted` clashed with the one in the standard library under Apple's compiler, but not under FTLC, so the published build command failed.

### The earlier copper solver

The solver that `dc` replaced was up to 3.6% off on real boards, always with too much loss, because a slanted track became a staircase. With cells half the size, its copper loss for Fern went from 2.7% above that of `dc` to 1.1%.

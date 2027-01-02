# What we already tried

What worked, what didn't, and why. Look here before you try something again: most of it was found by the exam or by a reviewer, not by looking.

## Where the copper is: slits, necks and thin tracks

- **Copper near a hole isn't copper that touches it.** To see whether a hole has copper round it we looked a fifth of a cell outside of its edge. In large nets, with cells of 0.6 mm, that reached copper beyond a gap:
  a via drilled inside a wider one conducted as if it was still there, and a via passed a plane of its own net and counted as joined to it. 55 of 60 made-up holes were 13 to 39% wrong or joined, without a warning.
  Four reviews had missed it, and none of 4,215 nets on nine real boards has it. Now a line that crosses the hole says it: copper that touches begins exactly at the edge. Three things went wrong on the way. A level
  slot is crossed by no line near its long sides. Near the top of a hole its line leaves it many cells further on. And where a hole just reaches the edge of its track, slivers are left that lead nowhere: a
  third of the current hung on those. Each was found by a case that was there already, or by comparing every net of nine boards before and after.
- **An edge only goes on as it leans for as long as it is there.** To see whether a slit runs between two scan lines we follow its edges from the one to the other. At a tight bend an edge
  leaned like that for 0.3 micrometres, and a whole track of the Jetson AGX Thor came apart. So what lies on the next line has to lie across the slit as well. The exam now asks both: is what is
  cut cut, and what is whole whole?
- **A track that ends one nanometre higher than it begins** was up to 8.6% off. Copper is measured along level lines, and only edges that
  are exactly level had a line of their own; the width of this one was rounded to whole lines, over its full length. The
  estimate said 0.0000%, and halving the cells once didn't show it. Boards from other drawing programs have many of these. Now edges
  that are nearly level are followed in small steps.
- **A U-turn tighter than a cell was up to 5.8% off, and more certainty didn't help.** The corner of a cell is one point for all copper that is
  joined there. So where a slit ends in a cell, the two pieces before it are joined a cell too early, the current jumps across, and the
  cells beyond carry none: nothing to see there. Now the solver looks for just that: current that leaves one piece at a point and
  goes straight into another beside it. That current says how much is missed.
  Counting on a slower gain there as well cost 19% more cells and wasn't needed.
- **Copper is seen on lines through a cell**, so a slanting track narrower than the space between two lines falls apart. The first cell now follows
  the narrowest track. Not anything under 0.04 mm: those are outlines of filled shapes, and following them made every cell tiny. Necks in filled areas are looked for one by one.
- **16 lines instead of 8**: copper of only a few cells was measured too roughly. Of 300 tiny pads 14 are outside what it says, was 34; 32 lines leave none, but take 10 to 35% more time (16: up to 12%).
  A rule that starts with small cells at small pads was tried as well: with 16 lines it adds nothing, so it isn't there.
- **What the end of a slit costs was counted too lightly.** The bit of a slit inside the cell where it ends isn't felt, and halving that cell doesn't always show it. Three times as much, by measurement, cost 2 to 11% more
  cells. In the smallest cells it has to stay as it was: there it can't get less, and two cases could no longer promise 0.5%.
- **Holes, slits and bends inside one cell were invisible** (25% off at a bar of 0.2%: a plane with openings closer together than a cell). All cells there miss
  the same, so their slopes agree. Now each cell knows how much edge of copper it has and which way that faces; current that runs straight at an
  edge says how much is missed. It doubled the cells at first, by false alarms at plated holes and cut ends, where current does go through. Cost now: 1 to 31% more
  cells on the real boards.
- **An estimate can't warn of a joint it doesn't see.** Thin tracks that meet inside a first cell of 0.6 mm: 59 of 954 wrong. Where copper narrower than half a
  cell turns or branches, the cells now start at twice its width. Starting smaller still gained nothing and cost up to three times the cells.
- **A track folded back at under 20 degrees** closes in a wedge finer than the smallest cell of 5 um: right, but only sure to 0.7%. One size smaller (2 um)
  settled that. No board needs it, so it costs nothing.
- **Straight stretches of track by formula.** Two track halves away from anything that touches it, the current goes straight on, and length over width is
  exact. It covers 84% of the squares in the VME WREN's signal nets, yet saves only a tenth of its cells: most nets there are about 20
  squares long, and pads and bends decide. A long net gets 2 to 3 times cheaper, a single straight track 4 times. Four things went wrong
  on the way, all found by the exam, not by looking: a cut end that crosses into finer cells (65% off), one that lies on the border
  of a tile, a tip of copper that touches nothing, and weights stretched beyond a cell. And nets of a few dozen cells need a second
  halving: one small change can be chance.
- **Not solved:** copper that touches the rest over less than a sixteenth of a cell, at a tangent (a track that just reaches a pad): joined
  or not depends on how the board is turned.

## How sure an answer is

- **The error sits in a few places.** On Fern 10 of 1,653 tiles hold 75% of it, on the CO2 light 5 of 3,549 hold 70%: necks and pins,
  not the many vias. A formula for what coarse cells miss round a small hole gave only 2 to 12% of what was needed, so it went out.
- **The estimate knows where, not how much.** The slope in each cell against that of its neighbours finds the right tiles nearly as
  well as hindsight. Its size is right on a whole board and 2 to 5 times too small at a sharp corner. So the bar comes from a real halving.
- **Halving only where the estimate points can't show what the estimate doesn't see.** Nets under 1,500 cells now have every cell halved
  for the bar. Two sorts of doubt that didn't help: the heat in a tile, and the depth of a gap that ends inside a cell (30 to 170%
  more cells, the bar no better). Then six boards told
  what was left. **A heat that falls when cells are halved shows nothing**: with the same copper it can only rise, so the edges were cut
  differently and that hides the rest. Nor does a change that is no smaller than the one before. Both now ask for another round. And in a
  net under 1,500 cells the error is only taken to halve. Putting what crowding round a via costs back into the equations was wrong:
  the answer then closes in from both sides, and a halving no longer shows how far off it is.
- **Small cells against a large one have no corner in common with it**, so nobody compared the slopes on both sides, and a whole bend could hide
  in one large cell at the end of a turn (0.3% off at a bar of 0.17%). Now what flows through such a side is compared as seen from both
  sides. Cost: 2 to 4% more cells on the largest boards, 29% on the ULX3S (its ground net takes one round more). A first try, that only looked
  for current going in and straight out again, depended on where the board lay.
- **A small wrong piece hides beside a large sound one**, in every total: in the estimate of the certainty, and in "against the
  largest current". Judge each unknown and each point by itself.
- **A bar on the heat says nothing about a pin that carries little.** Pins behind a neck were 1.2% off while the heat of the net was right
  within 0.3%. Now four random currents through all pins show which cells matter to any pin, and the bar covers each pin's voltage. When only
  a few pins are in doubt, one more solve with the equations at hand tells which cells decide those, and only they are halved.
- **All current through one small via: 12% wrong with a bar of 0.3%.** It crowds into a spot far smaller than a cell (the battery pad of the
  Jetson Thor hangs on one via of 0.1 mm), and the slope in the cells round it stays smooth. What is lost there has a formula, known from oil
  wells: I² ln(0.2 cell / r) / (2π σ t). It is in the estimate now, so those cells get finer. It turned up only because
  tiles of another size gave another answer: comparing two settings finds what the estimate can't see.
- **Even out the error per cell, not per tile.** With the same number of cells the answer is 3 times closer.
- **A target that can't be met in one round made everything finer.** A few tiles needed more than three halvings, so the search for a threshold
  fell to zero and took all 10,686 others along. A tile that is as fine as it gets this round no longer counts.
- **Doubt that no smaller cell can take away** (copper that touches over a micrometre) belongs in the bar, but must not ask for another
  round: that filled 3 GB. The ceiling is now 3 GB itself, by what the equations will take before they are made: the first ceiling, 30 million cells, let it
  take 6. What doesn't fit at 0.5% is worked out less precisely, and says so (a plane with 12,000 openings: 0.8%).
- **An answer can be wrong while every pivot is positive.** A sheet of copper that hangs on 5 V through 10 MΩ came out 7%
  off, without a warning, and "do the currents add up?" couldn't see it: the large resistance was lost in the rounding of
  the small ones. Now the solver says how far rounding can grow (`doubt`), refuses when that is hopeless, and `net` puts the
  answer back into the resistors one by one and corrects it. On IBM grid 3 that took our own error from 3.1 µV to nothing.

## The current in a track, a via or a pad

- **The current in a track: don't average, count.** The mean of the flow over the cells of a track was up to 6% wrong, because no cell knows how wide the
  track really is. But the equations keep the current at every corner of a cell. So take any figure that rises from 0 before the track to 1
  after it, and add up what the cells it rises in pull: exact to 9 digits, whatever the cells look like. It only goes wrong if the line runs through other
  copper too. Where a track leaves another at a sharp angle it did (#RESET on the Jetson Nano, 3% off), until the line was made to go round: whatever is still joined
  after the track's own cells are taken away is wholly before it or wholly after. Where a formula takes the place of a track, all its current is in that formula.
- **An oval pad has the shape of a track** and isn't one: the current enters all along it. Two pads of the ULX3S were called tracks and were 1% off.
- **A round with cells as large as the track says nothing** about how sure the next round is. It made a figure that was exact claim to be 78% unsure.
- **Vias side by side need both doubts**, how far the net's volts can be off and how much the current still moved. With only the larger one 3 of 8,525 vias were
  further off than they said. For tracks the larger one is enough.
- **Smaller cells round every via that carries much** made Fern four times slower, and most of it was for nothing: only cells larger than the hole itself mattered.
- **Metal on a pad lets its current in within 0.1 mm of the edge**, and that broke two things that were exact before. The current in a track is read at the corners of cells,
  where nothing may enter: a cell at the edge of a pad reaches into the track, and tracks shorter than a cell were 0.8% off. What enters at each corner is known, so it is now counted
  before or after the track: exact again, to 8 digits. And how pads of one transistor share a current was 1.2% off, until what the solder misses within a cell counted in the estimate: 0.17%.
- **A corner may lie halfway only if every cell on it is added up.** Otherwise the cell that isn't added is lost: 0.2% on a track of 0.09 mm. The first repair moved every corner
  under a pad to the side of the pad, also those that the copper around them had already settled, and a track on the OpenESC carried 0 A instead of 0.0455. Now only
  the corners with a cell that isn't counted are moved. Two harder tests found both: tracks between parts behind a long lead, and all six real boards.
- **How two pads share a current that copper nearly joins** hangs on a few micro-ohms between them. "How much did it still move when the cells got
  smaller" is too kind there: two very fine runs of OpenESC were 0.2 A of 20 apart, and each said 0.04. What counts as well is how unsure the bit of
  copper is that each pad has for itself. And whichever of the last two moves says more: one of them can be small by chance.
- **Judge pads that share a current together.** One of five moved by 0.03 A in the last round and said so; it was 0.15 A off, and the other four had moved by up to 0.18. Now none
  is surer than all of them are on average.

## What to change first

- **What to change first: guess with the part, then really do it.** 1 A sent between the two pins, times the board's own current, says how much of the voltage each
  track, via and area takes. That isn't yet what a change gives: twice as wide saves half of the part where all current must pass, and nearly all of it
  where there is another way. So each promising change is made and solved, until even all of the next part can't beat the best one found: 68 of the 316 changes
  there were in 20 nets, and none of the others was better.
- **A pad with round corners is drawn as lines**, and an arc as many short ones. The first version proposed to make the edge of a pad twice as wide, and half
  of an arc because a thin track ended on it. Both came out by making each change in the board's file, as whoever follows the advice would.

## Alternating current

- **Known voltages at the corners, unknown currents in the cells.** Every cell feels every other one, so the equations are solved by trying and improving. Each try is made to add up at every corner by the equations of direct current, with real
  numbers, in which a cell counts for the size of its volts per ampere. That takes 10 to 50 rounds at any frequency and with cells of any size, and no complex equations.
- **Each layer is two sheets, one for each face**, from 1.2 skin depths on. One sheet in the middle of the copper makes the inductance 1 to 16% too high at 100 MHz.
- **What a flat sheet can't show at an edge is learnt.** Current also flows in the side wall and crowds together more than a cell can show. It is the same at every edge, so one number for each cell there, from a strip alone. Without it the ohms are up
  to 25% off with 8 cells across a track. With it 4 cells do, and the answer hardly depends on the size of the cells any more.
- **A slanted edge needs a number of its own.** Up to 10 MHz it hardly matters, but at 100 MHz slanted tracks came out 5 to 11% too high, with coarse cells 25%. Taking another size of cell for them helped wide tracks and harmed narrow
  ones. Learnt for four slants, and at 45 degrees also by where the edge cuts the cell: within 2%, on strips it had not seen 0.8% on average.
- **Cells smaller than a third of the copper's thickness** are outside of what was learnt. They gave answers three times too large, or none. No cell gets that small now, and none needs to.
- **The metal on a pad must not be a perfect conductor.** At direct current it is at one voltage. Taken over to 100 MHz it had no field of its own: all current went in along the outermost 0.006 mm of the pad, and the cells got smaller for ever.
- **A doubt that never gets less.** The current rises steeply towards an edge however small the cells are, so "how much it changes" can't be the doubt about the ohms: it asked for 300,000 cells for one track. What counts is whether the cell is smaller
  than the distance to the next copper, because that is how the edge was learnt.
- **An inductance that crept up.** On a real board it rose by 1% with each round of smaller cells. First we looked for copper that smears its field across a gap; two strips side by side showed that to be right within 0.5%, and we took the
  rest for many small errors. It was one: round a via or a pad, where the current spreads out, 3,000 cells gave 5 to 11% too little and 50,000 still 2%, and the answer said less than that. Within a cell both the current and the volts that drive it
  change, but the product of their means doesn't show what those changes have together. That belongs in the equations, not on top of the answer: with it added afterwards, a coil and its capacitor resonated in one place and were measured in another.
- **The bend of a cell: repaired twice, the second time by taking something away.** The four corners of a cell can have volts that ask for a current that bends within it. That bend first felt only its own field, which is weak, so it grew far too large and
  took energy away. We gave it the field of all others as well, and the henries were right. The ohms weren't: where large cells meet small ones the small errors of all those others still moved it, a hundred times more than the current really bends, and
  two planes 1.5 mm apart came out 7% too high at 100 MHz. We had called those seams innocent, looking at henries only. Now the bend is simply stiff and feels nobody: 1.2% on coarse cells, fewer rules, and less to add up.
- **Ohms and henries judged together hide the ohms.** At high frequency they are a few percent of the whole, so "within 1%" said nothing about them. Judged on their own, two planes were 7% too low from 2 to 5 MHz: the two faces of the copper counted
  apart only from 1.2 skin depths on, and between planes the current moves to the inner faces much earlier. From half a skin depth on it does no harm.
- **The best link between two coils: the usual formula leaves something out.** It takes the coupling and the Q of each coil. But each coil also makes losses in the copper of the other, and with both currents flowing those add up or cancel. For two
  coils of 40 mm, 5 mm apart, 0.4 ohm beside their own 1.1 and 0.8. With that counted, the best is 84.8% instead of 83.3%, and it takes other capacitors: 92 nF where the coil's own henries ask for 66. A case that puts those capacitors and that load
  on the same coils found it: the two never agreed better than 0.3%, however small the cells.
- **A cell too large to know that it is too large.** Under a track the current of a plane comes back in a strip as wide as the track. Cells of 4 mm can't show that, and as they all carried about the same, nothing told the solver to doubt: 10.1 nH and
  "within 2%", where 6.7 is right. A drill somewhere in the plane was enough to get there. Now each large cell looks at what the smaller ones on the other layers do above and below it, and that doubt follows the real error closely: 4.0 nH where it was
  4.6, 2.2 where it was 2.3. It also made the answer five times faster, because the cells get small there and nowhere else.
- **A better first guess: tried, and dropped.** One that knows the larger scales and the layers across needed 56 rounds where 35 do. Tries shared between several currents through the same copper save a third of the rounds, and cost as much in
  keeping them at right angles.
- **A test that passed by luck.** Two tracks at 45 degrees with 0.3 mm between them were within 1.8% in ohms at 100 MHz. Moved by a fraction of a cell, the same version was 4 to 7% too low. The exam tries four places now, and each has to pass. For
  a while one of them stayed 6.5% off, and looking at the mean of the four hid that. Three things were behind it. The numbers for slanted edges had been learnt for edges cut exactly as asked, and the solver sees them a sixteenth of a cell higher:
  now it learns from strips at many angles and places, and from pairs that face each other, all as it sees them. Each cell worked out for itself which way an edge runs, from a few scan lines: now it asks its neighbours. And a crumb of copper, 0.4% of its
  cell, joined the cell beside it only if its own bit of edge was long enough, and else had a current of its own. That last one was the 6.5%.
- **From five minutes to 46 seconds on the largest board, with the same answers.** Looking where the time went showed five things, none of them the method. Copper has two faces, and each was added up on its own: together they share the way to every
  number, and the sum takes a sixth of the time. One large cell of a plane kept its box from being cut, so thousands of small cells on the other layers were added up one by one: now it is cut there, only inside of that sum. Every via felt every
  other one through a table of 210 million numbers: from afar they go in groups now, as cells do. The tries were kept at right angles one after the other, each time through the whole memory: now all at once, piece by piece. And the last, most exact
  solve began again instead of going on. A round went from 510 to 100 ms.
- **Most frequencies needn't be solved.** The currents at one lie between those at its neighbours. Mixing the solved ones so that no volts are left round any loop made of them gives the ones between. What is left round other loops says how far off
  that is, and is itself the best thing to add to the mixture. The first measure for it took each cell on its own and called 13% where the ohms were right to 0.03%; with the field that those leftovers make it is right within a factor of two.
- **Wishes that nobody read.** Where the answer is unsure the solver asks for smaller cells, in squares of 0.25 mm. The mesh looked those up every 0.5 mm. So some were missed, the next round looked the same as the one before, and that counted as
  certainty.
- **What the first reviewer found: 31 faults, and five of them gave a wrong number that looked sure.** Copper of other nets was left out unless it was an area: a ring of track under another one takes more than half of its henries away. Copper on no net
  counts for the same reason. The equations were called solved when little was left over compared with the whole, which says nothing about ohms that are a thousandth of the whole: 37% off. Now a solution counts once its ohms stand still. Copper of 64 skin
  depths and more had no numbers for its edges. And a track that ends in a high resistance came out at 2.9 times its volts: each try added up at every corner to one part in a thousand million, and through a part of a megohm even that is a lot. Those are
  made to add up twice now.
- **Weights that are only a means can still cost everything.** In each try a cell counts for the size of its volts per ampere. We took the whole of it, with what a cell does to itself. A small cell beside a large one carries the currents of its large
  neighbours as well, and that makes it much stiffer than it looks. With that in the weights, and each step beginning with what the one before already knew, the loop on the largest board that took 112 s takes 39, and two questions on real boards that had
  no answer after 300 rounds have one.
- **For the same problem, tried and dropped:** solving small stacks of cells exactly inside each try (fewer rounds, each so much dearer that nothing was left of it); beginning with cells of 4 or 8 mm (no answer in 300 rounds).
- **Copper that only answers needs no fine cells.** When copper of other nets began to count, it got cells as small as those of the tracks that were asked about: 146,000 to begin with on the largest board. It is looked at twice now, first in squares of
  0.2 mm and where that says it may matter in squares of 0.05, and gets cells half as fine again as its width: 42,000, and the same answers.
- **Capacitance with other copper near.** What the edge of a plate adds was learnt with nothing near it. Two plates closer together than a cell is wide crowd their charge at the edge only as far as they are apart, so that number has to get less, by the square
  of the distance over the cell. Without that, two plates of 5 mm, 0.1 apart, were 10% off at first and took 31,000 cells to come within half a percent; with it they begin 0.2% off and take 1,100. In very small cells at a corner the same number took
  off more than there was, and the equations had no answer. And our own known answer was wrong by 0.3%: the formula counts what goes from each plate to far away as well, and the distance it wants is between the faces.
- **A network that is right "at rest" has to be asked at rest.** Made from 10 MHz upwards it had 31% too many ohms for direct current, and said 0.01%. Now it is solved at 1 Hz as well.
- **A quick look may not refuse by itself.** To find a current without a way back before anything is solved, `--check` cuts the copper into cells of 16 mm. Then the run got the same look, so that the two say the same. But a track of 0.1 mm at an angle slips
  through cells that large, so a third of such tracks were refused. No case had one: all of ours were 0.12 mm or wider, or lay along the grid. Now the large cells may only find a way; where they find none, the cells decide that the solver begins with.
- **What the second reviewer found, who counted: one in thirty of its made-up shapes had ohms further off than they said, nearly all above 5 MHz.** Eight causes, and none of them was the one we guessed first.
  - *A via pushes the current in the planes beside it.* Its field lies along the copper, and keeps the current on the face where it comes in. Vias felt each other, and planes felt planes, but that was missing: the planes round a via had half of
    their ohms at 100 MHz, and two vias between two planes came out 13 to 23% too low where it said 3%. We had a formula for the henries of two vias in the exam, right within 1.5%, and none for the ohms. It costs next to nothing: from afar a box of copper
    feels a via at sixteen points.
  - *Where a via goes through a plane* its field drives a current out on one face, round the rim of the hole and back on the other. That is no current past the place, so nothing told that the first cells were too large for it: 8% too many ohms with four
    planes. And what turns round the rim goes through the thickness of the copper, which is a short current of its own with a field of its own: left out, it cost 3%, and more with smaller cells.
  - *Two cells across a track can't show that current crowds at its edges,* for both halves carry the same. 2 to 12% of the ohms were missing, and as the two agree with each other nothing told. Three cells do show it.
  - *The rim of a hole is no edge where its wall goes on.* Current at the rim of a via's hole goes down the wall, or round through it. It got what a free edge adds, which is up to 16% too much. And the way round through the wall had ohms and
    no coil, so at 70 MHz it carried ten times what it can. Our first coil for it was the same for every piece of the rim, so smaller cells made it smaller again, and a neck between two vias gained 8% ohms with each finer look.
  - *Two wrong rows in the table of what an edge adds.* They were for cells just half full of copper. The program that learns them takes a strip whose two last cells are half full, and rounding put one of them below half and the other above, where another
    rule holds. Smaller cells made thick tracks 40% worse, and the exam tried no cell of that size.
  - *In a narrow track one edge feels the other.* What an edge adds was learnt from strips eight thicknesses wide. As long as the current is even through the copper, the two flat faces that we make of it aren't the same from a distance as the copper between
    them, and that reaches across a narrow track. By the same law for every cell: it goes with the logarithm of the width. Without it a track of twice its thickness had 4 to 7% too few henries below 1 MHz, and one of three times 1 to 2%.
  - *A capacitor hides the copper behind its volts.* Cells get smaller where the current changes most from one to the next, counted against all the volts of the loop. At 330 kHz a capacitor of 39 nF has a thousand times those of the copper, so nothing ever
    counted, and two thin planes between a chip and that capacitor stood on the first cells: ohms 6.7% too low where it said 3%. That change costs ohms too, and now it counts against those as well. (We first let every part count for less. That repaired
    one loop, changed nothing on 71 other boards, and cost a round each: we had taken the coil in that loop for the cause, and it was the rim of a via again.)

## Speed

- **Large nets waited for one another.** Each net that was too large for one thread got all of them, one net after the other, and a third of the time only one thread had something to do. Now there is one crew: who is
  free helps the longest net first, and begins the next one when nobody has anything to share. With what follows below, the CO2 light went from 2.8 to 1.1 s on 4 cores, and the VME WREN from 33 to 22 s.
- **Most cells are plain copper**, nine of ten in a plane, and each went through 16 scan lines with all that goes with them. A run of them is known at once: full on every line, and every line joined to the next. Count
  the two apart: a cell with a line in two pieces is joined twice there, and once that made up for the line that wasn't full.
- **"What lies at this point?" walked past every edge of a plane** in that strip of the board. Now each square of half a millimetre knows its own edges, and what its middle lies in. The middle must not be a round
  number: boards are drawn in those, and an edge right through it is on neither side.
- **Coarser first rounds: tried, and taken back.** They aim at 0.75%, and the last round then gives 0.25 where 0.5 is allowed. Aiming at 1% saved 3 to 17% of the cells, and of 511 shapes and 1,539 nets still none
  was further off than it says. But the exam showed what that hid: how the pads of one transistor share its 20 A went from 0.1% to 0.6% of all current off, and answers of 0.24% became 0.4. Not worth a tenth of the time.
- **Seven rounds are too few when each finds one more bend.** A net of 3,000 cells spent them on a slit and stopped at 0.52%. Below 50,000 cells in all rounds it may now take twelve: they cost milliseconds.
- **Didn't help:** wider registers (FTLC already builds for those; Clang gains a tenth), keeping freed memory for the next array (FTLC does that itself, and its arrays don't ask our own `operator new`), and letting
  each unknown fetch its neighbours instead of sorting a list of all.
- **A memory instead of a program that keeps running** ([src/parts/remember.hpp](../src/parts/remember.hpp)): the fingerprint of all that a net's answer depends on, and of the program
  itself. Without the second, an agent that changes the solver would get the old solver's answers. Thirteen kinds of change in the exam:
  the text has to be the same as without the memory, to the last digit.
- **Merging calm cells took 13% of the time in small nets**, because it filled the net's whole bounding box, mostly empty. It splits that now.
- **Starting with coarser cells doesn't help**, 0.15 to 0.3 mm instead of 0.1: 10 to 34% more cells on the VME WREN.
- **A coarser first round didn't pay.** Cells twice as large at first: each round cheaper, but one round more.
- **Cells twice as large at the start** hide holes smaller than a cell: the WREN 0.75% off at a bar of 0.35%. 1.5 times, and only for the largest nets, is sound.
- **Tiles of 2 cells instead of 4** need 15% fewer cells but gain no time overall; tiles of 1 fail the exam where very fine cells
  meet the largest ones.
- **Order the unknowns by the map of the board.** Halved again and again along the line that crosses the fewest, with minimum degree in regions of
  12,000: half the arithmetic of minimum degree alone, and the halves can be done at the same time. Smaller regions were worse.
- **How a loop is written decides its speed under FTLC.** The same sums ran at 19 or at 47 Gflop/s on one core. A sweep over long columns with
  `__builtin_fma` is turned into fused vector operations; a small square block kept in registers spilled two of them at every step.
- **FTLC and dense arithmetic on this chip:** GCC's `vector_size` types reach 18.6 billion operations a second on one core,
  plain loops 11, `__builtin_fma` 6 to 11; there are no NEON intrinsics and no inline assembly. Apple's compiler gets 41 to 50 from the same
  source. FTLC 0.5.6 got 3.3 from it and 0.5.7 gets 18.6, so measure again with every version (the `tile` in `src/parts/sparse.hpp`).
- **Turning a circuit into its own program** (every step written out, no loops). On a grid of resistors, against an ordinary
  program that has its steps worked out beforehand, both built with FTLC: 0.66 against 0.92 µs at 36 points, 2.3 against
  3.5 at 100, but 33 against 22 at 400 and 166 against 87 at 1,024. So it helps only in small pieces, such as the model
  of one transistor. Don't write out whole boards.
- **The ordinary program solves 1,024 points in 87 µs**, new values each time: about 11,000 variants a second on one
  core. Working out the steps once and then only changing the values is the way to go.
  - *All volts of a net were counted from its first corner.* On one public board that corner belongs to a sliver of copper, 1% of a square: it hardly held the rest, and at 100 MHz there was no certain answer. On another the currents added up to a
    hundred-thousandth instead of a billionth. There a capacitor of 4.7 ohms was the only way back, and what was open in its current made more volts than milliohms of copper have: the last and most exact step fell apart after 91 tries, and its answer was
    taken all the same. It said 0.004 A through a part that carries all of the 1 A, and four times the ohms. Now volts are counted from a corner with copper all round it, and the equations are four hundred times better founded. What a step finds is made to
    add up once more where a part has more than 0.1 ohm, and a step that moves the answer ten times more than the one before it is thrown away. Each of the three would have been enough; no made-up shape of ours had shown it. (We first balanced each try
    twice as exactly: that cost a fifth of the speed.)
  - *A via in a cell much larger than itself.* Its current crowds round it, and the four corners of such a cell can't show that: they take it as if it came in on a circle of a quarter to two thirds of the cell. Nothing told that either, for a cell with a via
    in its middle has no current of its own. Small cells stood there wherever the copper's volts counted, so it only showed where a capacitor had nearly all of them: two planes at 100 kHz had up to 6% too few ohms, and a supply loop on a public board 2.5% where
    it said 2.2. Now the ring of copper from the wall to that circle is a resistor of its own, by the formula for a ring: within 1.2% in cells of 1 mm, at every place in a cell. (First we put it into the pieces that tie the wall to the copper. There it also held
    back what only runs round a hole through its wall, and a loop at 10 MHz got 1.6% too much coil. It belongs between the two, where only what comes in passes. The rule above, that what changes from cell to cell counts against the ohms too, had
    been our answer to the same loop. It hardly matters any more: on 13 shapes it changed one.)
  - *Beside a resonance a coil that is 1% off gives ohms that are 7% off,* because currents swing there that are out of step with what drives them. What was unsure in the coil only counted for the coil. By how much it comes out as ohms follows from the
    currents that are there anyway: volts times amps of each cell, once as they are and once with the amps turned round.
  - *Current that turns round the end of a slot.* What an edge adds was learnt with the current along it. Where two thin slots leave a bridge of 1 mm in a plane, the current turns round their ends and crowds there far more: 7% of the ohms were missing at
    54 MHz where it said 5.5, and nothing asked for small cells. What goes straight at an edge, or away from it, tells: along a track there is none of it. Now that counts as a doubt, and other shapes hardly change.
  - *A track as thick as it is wide.* What its one edge does to the other needs three or four cells across, and no cell is smaller than a quarter of the thickness. So that part was faded out, 10 to 20% of the henries were missing, and nothing said so; the
    finer look was further off than the first one, and agreed with itself. What is faded out is known, and counts as a doubt now.
  - *Seven cells more to split made 44,000 on a straight track.* All edges in one tile, 8 mm wide on a large board, have cells of one size, so the first wish for a smaller one splits them all. A tile whose wishes are worth less than a thousandth of the doubt is
    left alone now. We first asked for a hundredth, and for a tenth of what other cells bring for their price: both held back steps that pay off on real boards, and the Jetson Nano took twice as long.
- **What the field of 14,000 vias costs.** Each box of copper asked every via far from it, on each of ten layers: a third of the time, 62 s where it had been 43. With one tree for all layers, and three heights instead of ten where a box is about as wide as
  the board is thick or wider, that is less than half of it, and with the sums at the corners on all cores the loop takes 54. Tried and dropped: taking the vias that stand on each other as one, with a number for each height (half of the roots, and no
  faster: it reads more than it saves). And a large square of a plane must not sit in a small box only because a small track runs above it: a via that it feels closely then counts as far away.

## Equations and circuits

- **Whose digits are right on the IBM grids?** 4,152 of the 30,636 voltages of grid 1 differ from ours by more than their own rounding. A
  third solver (SciPy, nothing merged) agrees with ours within 5 nV. So the published files are good to about 6 µV, and the
  limit in the exam is 10 µV.
- **Loose pieces with a map gave wrong voltages** in the equation solver: such a piece can be numbered in the middle of another branch, and was then
  eliminated twice. No case had both. A formula case with the program's own first cell was missing as well.
- **Where a net is held at 0 V matters.** Held at a corner with next to no copper, the whole net hangs on a hair and the certainty check
  refuses. Now it is the corner that counts most in the pin.
- **Two solvers, 78 and 85 mV.** An agent without our solver wrote its own for the fan controller and came out 8% lower. With the same assumptions both agree: three of
  five nets to the last digit, all of them together within 0.5%. What differed was how a part holds on to the copper. *Its metal on the pad* is at one voltage, so the
  current leaves near the edge and not evenly: we had left that out, 2.4% too much on this board. *Its leg in a hole*: solder and brass, 26% of what copper conducts, against a
  perfect conductor: 5.6%. So the first line of every answer (`given`) now says what was assumed, and the question can say otherwise (`copper legs 50`, `pads even`).
- **Rounding in a sum of thousands can be a leak.** The metal of a part hangs on all copper under its pad, and those shares have to add up to 1. Under a pad of 5 cm they missed it by 1e-12. Solder conducts
  1e8 times as well as the copper there, so that was enough to lose 5 parts in a million of the power, and our own check refused a right answer. The limit of that check stayed; the sum is now added up with what each addition loses.

## The exam itself

- **A case can go blind when the solver gets better.** Each planted fault was noticed when it was written. After three rounds of repairs two weren't any more: another rule guarded the same shapes. For one the
  case needed a harder shape: openings of 0.15 mm, far apart, where the broken solver is 11% off and says 0.4%. The other rule turned out not to change any answer at all: 458 slits, with and without it,
  were equally right. But without it the ULX3S takes 24% more cells and twice the time. So run every planted fault after each large repair, not only the new ones.
- **Count cells, not seconds.** Seconds hang on the machine and on who else uses it. Every board in the exam has a ceiling on the cells it may take, just above what it takes now, and it only goes down.
- **A new exam case has to fail on the old code.** Ours for this didn't: with cells of 0.49 mΩ the old solver happened to refuse, with
  0.43 mΩ it said 3.6 µV where 2.5 V was right.
- **An exam can pass a broken solver.** A solver that returned only "not a number" passed 19 of 20 cases, because comparing
  with it is never true. `exam/run --broken` now breaks the solver on purpose, and every case with an answer has to notice.
- **A check can compare a number with itself.** Ours for "power in equals heat" did at first, and gave 15 digits. Now the heat is added
  up from the voltages in every bit of copper; it agrees within 3 parts in 10 million.
- **A known answer can be wrong too.** A round hole drawn with 48 corners on the circle leaves a sliver of copper where the real one just touches the edge: 4% on the answer. Corners outside the circle,
  at two finenesses that agree within 0.01%, settled it.
- **A rule that nothing notices is no rule.** "Of pads that share one current none is surer than all of them on average" was needed once; after a better rule 660 random circuits and
  OpenESC came out the same without it. So it is gone.
- **The old copper solver was up to 3.6% off on real boards**, always with too much loss: a slanted track became a staircase. With cells
  half the size its heat for Fern went from 2.7% above ours to 1.1%.
- **A name of our own can clash with one of the language.** `quoted` did, with Apple's compiler and not with FTLC, so the command on our page didn't build. `exam/run --second` before
  every merge, not once a week.

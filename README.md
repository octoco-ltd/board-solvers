# Board solvers

[![CI](https://github.com/octoco-ltd/board-solvers/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/octoco-ltd/board-solvers/actions/workflows/ci.yml)
[![Latest release](https://img.shields.io/github/v/release/octoco-ltd/board-solvers)](https://github.com/octoco-ltd/board-solvers/releases)
[![Licence: Apache 2.0](https://img.shields.io/badge/licence-Apache_2.0-blue)](LICENSE)
![C++23, no dependencies](https://img.shields.io/badge/C%2B%2B23-no_dependencies-blue)
![Linux and macOS](https://img.shields.io/badge/Linux_%7C_macOS-blue)

Electrical simulation for KiCad boards, from the command line. Point it at a `.kicad_pcb` file and a short text file with the loads, and it calculates voltage drop, current density, loop inductance and PDN impedance. It also ranks the layout changes that would help most, and gives an error bound with every result.

The solvers are C++23 programs without dependencies, made to be run by engineers and AI agents after every layout change. `dc` solves most boards in a few seconds. `ac` takes from a second to about a minute per frequency, and minutes for a PDN sweep on a large board.

![Exploded 3D view of a fan controller with its two copper layers. The copper is coloured by current density, lines show the direction of the current, and a list beside it ranks three layout changes and the worst places](docs/pictures/fan-controller.png)

<table><tr>
<td><img alt="Close-up of the supply track in the same view, coloured by voltage drop. A marker shows that doubling its width reduces the drop by 9.26%" src="docs/pictures/track.png"></td>
<td><img alt="The same board at 21.5 MHz, coloured by current density. The current concentrates between the regulator, its diode and its input capacitor" src="docs/pictures/loop.png"></td>
</tr><tr>
<td><code>dc</code>: the track to widen first</td>
<td><code>ac</code>: current in the switching loop at 21.5 MHz</td>
</tr></table>

| Solver | What it calculates | Status |
|---|---|---|
| `dc` | Voltage drop (IR drop), current in every track, via and zone, copper losses, the changes that reduce the drop most | Ready |
| `ac` | Loop resistance and inductance over frequency, PDN impedance, current in each decoupling capacitor, return paths, capacitance between nets, printed and wireless charging coils, SPICE export | Ready |
| Circuits | Start-up, ripple, stability, tolerances | In progress |
| Fields | Track impedance, differential pairs, crosstalk, antennas | Planned |
| Heat | Temperature of components and copper | Planned |

`dc` uses adaptive finite elements on the exact copper outlines. `ac` adds the magnetic coupling between all mesh cells, without radiation or propagation delay. It is therefore limited to boards much smaller than the wavelength.

## Quick start

```sh
git clone https://github.com/octoco-ltd/board-solvers
cd board-solvers && mkdir -p build
tools/ftlc-latest.sh                      # installs the FTLC compiler in ~/.local/share/ftlc
tools/ftlc -O3 -o build/dc src/dc.cpp     # takes about half a second
build/dc examples/fan-controller/fan-controller.kicad_pcb examples/fan-controller/question.txt --why J3.1 --against J3.2
```

[FTLC](https://github.com/rysana-os/ftlc) is a fast C++ compiler for Linux, with experimental support for macOS. GCC 14, Clang 18 and Xcode 16 (or later) work too, and take about 20 seconds:

```sh
c++ -std=c++23 -O3 -pthread -ffp-contract=off -o build/dc src/dc.cpp
```

Windows isn't supported yet. WSL may work, but we haven't tested it.

The question file is a small netlist of the supplies, loads, fuses, diodes and switches between the pins. This is the one for the fan controller, with 3 A for the fan, 3 A at 5 V, and two states of the switching regulator:

```
pin     conducts  not
J1.1    J1.2    volts   24
F1.1    F1.2    ohms    0.005
D1.2    D1.1    drop    0.4
J3.1    J3.2    amps    3
Q1.3    Q1.2    ohms    0.02
U1.1    U1.2    ohms    0.05    open
D2.2    D2.1    drop    0.4
L1.1    L1.2    ohms    0.03
J2.1    J2.2    amps    3
```

`--why` breaks the voltage drop at the fan connector down by net and by track, then tests the changes that could reduce it. Shortened output:

```
why   J3.1 against J3.2  state conducts  volts 23.42699  off by at most 0.00013  the copper takes 0.0830145
lost  54.1%  volts 0.04491  net /BUS
lost  20.6%  volts 0.01706  net /FAN-
takes 14.1%  volts 0.01171  net /BUS  track 107 74 to 108 63.8  F.Cu  2 wide  10.61 long  amps 5.16 to 5.963
takes 11.7%  volts 0.009668  net /BUS  track 97 94 to 107 85  F.Cu  2 wide  16.07 long  amps 2.946
change leaves 0.043945  off by at most 0.0002  47.1% less, volts 23.46605: twice the copper, F.Cu
change leaves 0.0753235  off by at most 0.00024  9.26% less, volts 23.43468: net /BUS  twice as wide, track 107 74 to 108 63.8  F.Cu  2 wide  10.61 long  amps 5.16 to 5.963
```

The fan gets 23.43 V, and the copper accounts for 83 mV of the drop. Going from 1 oz to 2 oz copper on the top layer would save 39 mV. Doubling the width of the worst track would save 8 mV.

`ac` reads the same kind of file with a frequency range. This run gives the inductance of the regulator's switching loop, 7.4 nH at 21.5 MHz. That includes the ESL of the input capacitors. Without it, the copper alone has about 4.1 nH.

```sh
tools/ftlc -O3 -o build/ac src/ac.cpp
build/ac examples/fan-controller/fan-controller.kicad_pcb examples/fan-controller/loop.txt
```

```
seen  U1.1 to U1.2  state switching  hertz 2.154e+07  ohms 0.08685  off by at most 0.0017  henries 7.417e-09  off by at most 9.6e-11  size 1.008  degrees 85.1
```

Add `--answer a.json` for the full result as JSON. [Simulating your own board](docs/your-own-board.md) explains the question file and the output.

### View the result

`--picture page.html` writes an interactive 3D view to a single file that works offline in any current browser, including on a phone. It shows the layers apart from each other, the direction of the current, the worst places and the best changes. Click one to go to it.

`show` renders PNG images from that page without a browser, for a chat, a report or a pull request. It also prints what the image shows, so an agent can use it without looking at it. The images above were made like this:

```sh
build/dc examples/fan-controller/fan-controller.kicad_pcb examples/fan-controller/question.txt --why J3.1 --against J3.2 --picture build/page.html
tools/ftlc -O3 -o build/show src/show.cpp
build/show build/page.html build/board.png                # the whole board
build/show build/page.html build/track.png --look 2       # a close-up of number 2 in the list
```

## Test results

The test suite compares the solvers with formulas, published benchmarks, measured coils and finer meshes. It runs on every pull request with FTLC, GCC, Clang and Apple Clang. The last three skip the 40 tests that need downloads. A separate run injects faults into the solvers to check that the tests catch them.

<!-- tested: exam/report.py writes this -->
**338 of 338 tests passed, 242 of 242 injected faults caught** ([CI run](https://github.com/octoco-ltd/board-solvers/actions/runs/53278210391) of 2027-01-02, commit [`a2f96d1`](https://github.com/octoco-ltd/board-solvers/commit/a2f96d14560ab9793f827cb9064a751cd97df807)).

| | Compared with | Passed | Median error | 90% of errors below |
|---|---|---|---|---|
| **`dc`, direct current** | Formulas, an independent finite-element solver, KiCad's polygons, boards with up to 12 layers | 192 of 192 | 0.024% | 0.25% |
| **`ac`, alternating current** | Formulas, filament models of the cross-section, measured coils | 67 of 67 | 0.91% | 5.1% |
| **`net`, resistor networks** | IBM power grids with up to 953,000 nodes, networks calculated by hand | 56 of 56 | 5 microvolts | 7 microvolts |
| **`show`, images** | Formulas, by the colours in the image | 4 of 4 | | |
| **Command-line behaviour** | Expected output: limits, error messages, restated questions | 19 of 19 | | |

Each test counts once, with its largest error. For `net`, only the IBM power grids are included in the errors.
<!-- /tested -->

See the [test report](docs/test-report.md) for every test with its error, limit and run time, and [accuracy and speed](docs/results.md) for the background. To run the suite yourself, use `exam/run --offline`, or `exam/run "one via"` for a single test. It needs Python 3.11.

Independent AI agents also checked the error bounds of `dc` and `ac` on new problems. These results were outside their bound:

| | Real boards | Generated shapes |
|---|---|---|
| `dc`, voltage | 0 of 4,312 nets on 12 boards | 7 of 3,027, by at most 0.1 percentage points |
| `dc`, current density in zones | 7 of 14,781 zones on 12 boards | |
| `ac`, resistance and inductance | 0 of 99 loops on 13 boards | 2 of 1,448, by 1.3% and 3.1% |

For `dc`, the reviewer compared with its own solver. For `ac`, it did that for 355 of the shapes, and compared the other shapes and the loops with a finer mesh. The `dc` count leaves out 139 shapes that touch in a single point or are thinner than 0.02 mm, of which 17 were outside their bound. Both `ac` misses have since been fixed or are covered by a wider error bound. No board has been measured against these solvers in a lab yet. The reference measurements are of published coils.

Read [known limits](docs/limits.md) before you rely on a result. It lists the shapes for which the error bound can be too small. The error bound covers the calculation, and doesn't cover wrong inputs such as the copper thickness or the load currents.

## Speed

Time for `dc` to solve every net of a board with 1 A through it, without reading the file, on a standard GitHub runner (4 cores, 16 GB). The fan controller is a complete run with its real loads. These runners differ: the same version was up to 30% faster in another run.

<!-- speed: exam/report.py writes this -->
| Board | Layers | Nets | Mesh cells | Time |
|---|---|---|---|---|
| [Fan controller](examples/fan-controller), ten operating states | 2 |  |  | 284 ms |
| [Bitaxe](https://github.com/skot/bitaxe), Bitcoin miner | 4 | 61 | 555,084 | 763 ms |
| [ULX3S](https://github.com/emard/ulx3s), FPGA board | 4 | 287 | 2,754,552 | 2.8 s |
| [OpenESC](https://github.com/OpenDrone-hw/OpenESC-30x30), four motor drivers | 6 | 152 | 1,785,190 | 2.9 s |
| [Jetson Nano carrier](https://github.com/antmicro/jetson-nano-baseboard) | 8 | 340 | 2,983,460 | 3.2 s |
| [Zynq SoM](https://github.com/pinguz97/Zynq-SoM), computer module | 8 | 393 | 3,476,872 | 3.7 s |
| [ButterStick](https://github.com/butterstick-fpga/butterstick-hardware), FPGA board | 8 | 317 | 3,465,651 | 5.3 s |
| [ThunderScope](https://github.com/EEVengers/ThunderScope), oscilloscope | 6 | 475 | 7,088,335 | 13.3 s |
| [Jetson AGX Thor carrier](https://github.com/KiCad/kicad-source-mirror/tree/master/demos/jetson-agx-thor-baseboard) | 10 | 883 | 10,742,624 | 18.6 s |
| [VME-WREN](https://github.com/KiCad/kicad-source-mirror/tree/master/demos/vme-wren), timing card | 12 | 1,307 | 13,828,072 | 25.7 s |
<!-- /speed -->

With `--memory`, a second run only recalculates the nets that changed. After one track changed on a 4-layer board, that took 0.05 s for half of the nets and 0.15 s for the slowest.

`ac` takes longer, and the time depends on how much copper is close to the loop. For one frequency: 1.2 s for the switching loop of the fan controller, 45 s for a supply loop on the Jetson Nano carrier, and 56 s on a 10-layer board with 14,000 vias. These times and the ones for `--memory` are from a 4-core 2.1 GHz Xeon.

The solvers are meant to be modified, so build time matters as well. With `-O3` on an Apple M3 Pro:

| Compiler | `dc` | `ac` |
|---|---|---|
| FTLC 0.6.2 | 0.35 s | 0.56 s |
| Apple Clang 21 | 17 s | 19 s |

The resulting programs run at about the same speed.

## Using it with AI agents

- `--check` reads the inputs in a fraction of a second. It lists missing pins and assumptions, and estimates the run time.
- The output restates the question ("takes 3 A out of /BUS and gives it back into /FAN-"), so an agent can spot a wrong connection.
- If a result can't be trusted, the program says "can't tell" and gives the reason.
- `show` renders images without a browser and describes them in text.
- Limits in the question file, such as `limit U3.5 U3.8 volts 3.2`, set the exit code. `compare` shows what improved or got worse between two versions of a board.
- The solvers never write to the board file.

More in [using the solvers from an agent](docs/for-agents.md). Our [hardware design skills](https://github.com/octoco-ltd/hardware-agent-skills) for agents already use both solvers. In [a test with 24 questions](https://github.com/octoco-ltd/hardware-agent-skills/blob/master/evals/README.md) about third-party boards, an agent answered 24 correctly in 43 minutes with the skill, and 23 in 128 minutes without it. That was one run of each, on a machine shared with other work, so treat the times as rough.

## Documentation

- [Simulating your own board](docs/your-own-board.md): the question file, the options and the output
- [Known limits](docs/limits.md)
- [Accuracy and speed](docs/results.md), and the [test report](docs/test-report.md)
- [Using the solvers from an agent](docs/for-agents.md)
- [Use cases and code structure](SOLVERS.md)
- [Roadmap](GOAL.md) and [changelog](CHANGELOG.md)
- [Design notes](docs/what-we-tried.md): what worked, what didn't, and why
- [Other tools](docs/other-tools.md) for voltage drop analysis

## Contributing

The most useful contribution is a board or formula that a solver gets wrong. Please [open an issue](https://github.com/octoco-ltd/board-solvers/issues/new/choose) with the smallest file that shows it. For code changes, see [CONTRIBUTING.md](CONTRIBUTING.md). Agents that change the code should also read [AGENTS.md](AGENTS.md).

## Licence

[Apache 2.0](LICENSE). Copyright 2026 Octoco.

The boards in `boards/` and `examples/` have their own `LICENSE.txt`. Their designs are free to use. The KiCad symbols, footprints and 3D models in them are CC BY-SA 4.0 with KiCad's exception for designs. The test suite downloads third-party boards from their publishers, and they aren't included here.

The letters in the 3D view and the images are derived from Saira by The Saira Project Authors, under the [SIL Open Font License 1.1](src/parts/font-licence.txt).

Developed by [Octoco](https://octoco.ltd), a software, hardware and IoT company.

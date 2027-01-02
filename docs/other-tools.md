# Other tools for voltage drop

Based on the publishers' own pages on 31 December 2026. We haven't run these tools against ours, so this page doesn't say which is more accurate or faster.

| Tool | Input | Features | Licence | Command line |
|---|---|---|---|---|
| **Board solvers** (`dc`) | A KiCad board (6 or later) and a text file | Tracks, planes, vias, several nets through components, return path through ground, suggested layout changes, error bounds. PDN impedance with `ac` | Apache 2.0 | Yes: text, JSON, 3D view for the browser, PNG images |
| [padne](https://github.com/atx/padne) | A KiCad project, with the loads in the schematic | Copper layers, vias, sources, resistors, regulators | GPL 3 | Yes, and a viewer |
| [KiPI](https://github.com/drewsum/KiPI) | KiCad, ODB++ and HyperLynx files | Voltage drop, heat, PDN impedance, converter noise. Has a [comparison with HyperLynx](https://drewsum.github.io/KiPI/hyperlynx-comparison.html) | GPL 3 | None found |
| [Ki-PIDA](https://github.com/kbralten/KiPIDA) | The board that is open in KiCad 9 or later | Voltage drop over several rails with their regulators, heat | AGPL 3 | None found |
| [kicad-irdrop](https://github.com/firedanceio/kicad-irdrop) | A KiCad board | One net per rail, vias against a rating | Apache 2.0 | Yes: text, JSON, maps |
| KiCad 10 | | No voltage drop analysis found. The [calculator](https://docs.kicad.org/10.0/en/pcb_calculator/pcb_calculator.html) covers a single track | GPL 3 | |
| [Altium Power Analyzer](https://www.altium.com/documentation/altium-designer/analyzing-pcb/pi-analysis/power-analyzer-keysight), [Cadence PowerDC](https://resources.pcb.cadence.com/datasheets/sigrity-powerdc), [Ansys SIwave](https://ansyshelp.ansys.com/public/Views/Secured/Electronics/v261/en/Subsystems/SIwave/Content/ComputingDCSimulations.htm), [Siemens HyperLynx](https://www.siemens.com/en-us/products/pcb/hyperlynx/power-integrity/hyperlynx-dc-drop/) | Boards from their own or other design tools | Planes and vias of whole boards. Some also cover heat and PDN impedance | Commercial | Some support scripts |

How they present the result, from the same kind of sources on 2 January 2027:

| Tool | View | Output to share |
|---|---|---|
| **Board solvers** | 3D in the browser: animated current, exploded layers, worst places and best changes marked on the board, error bounds | One HTML file, PNG images from the command line |
| [Altium Power Analyzer](https://www.altium.com/documentation/altium-designer/analyzing-pcb/pi-analysis/power-analyzer-keysight) | 2D and 3D heat maps for each layer, arrows for the direction, probes, a list of violations | HTML report |
| [HyperLynx DC Drop](https://www.siemens.com/en-us/products/pcb/hyperlynx/power-integrity/hyperlynx-dc-drop/) | 2D and 3D heat maps | HTML report with links that open a problem in the viewer |
| [KiPI](https://github.com/drewsum/KiPI) | 3D with arrows, probes, and a table of vias by current | One HTML file with a 3D view for each rail |

Altium can also show the difference between two probes, which our view can't do yet.

Use another tool if:

- your board isn't from KiCad;
- you need the temperature of the copper, which these solvers don't calculate yet;
- you prefer to set up the loads and view the results in a graphical interface;
- you only need the resistance of one straight track. Any calculator does that.

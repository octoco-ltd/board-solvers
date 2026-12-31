# Other tools for voltage drop

What the makers' own pages said on 31 December 2026. **We haven't run any of these against ours**, so this says nothing about which is more accurate or faster.

| Tool | Reads | What it covers | Licence | Without a window |
|---|---|---|---|---|
| **This one**, `dc` | A KiCad board (6 or later) and a text file | Tracks, planes, vias, several nets through parts, the way back through ground; what to change first; how far off each number can be | Apache 2.0 | Yes: text, JSON, a picture for the browser |
| [padne](https://github.com/atx/padne) | A KiCad project; the loads stand in the schematic | Copper layers, vias, sources, resistors and regulators | GPL 3 | Yes, and a viewer |
| [KiPI](https://github.com/drewsum/KiPI) | KiCad, ODB++, HyperLynx files | Voltage drop, heat, supply impedance over frequency, noise from converters. Has a [comparison with HyperLynx](https://drewsum.github.io/KiPI/hyperlynx-comparison.html) | GPL 3 | Not that we found |
| [Ki-PIDA](https://github.com/kbralten/KiPIDA) | The board that is open in KiCad 9 or later | Voltage drop over several rails with their regulators, heat | AGPL 3 | Not that we found |
| [kicad-irdrop](https://github.com/firedanceio/kicad-irdrop) | A KiCad board | One net for each rail, vias against a rating | Apache 2.0 | Yes: text, JSON, maps |
| KiCad itself | | No voltage drop that we found in version 10. Its [calculator](https://docs.kicad.org/10.0/en/pcb_calculator/pcb_calculator.html) works out one track | GPL 3 | |
| [Altium Power Analyzer](https://www.altium.com/documentation/altium-designer/analyzing-pcb/pi-analysis/power-analyzer-keysight), [Cadence PowerDC](https://resources.pcb.cadence.com/datasheets/sigrity-powerdc), [Ansys SIwave](https://ansyshelp.ansys.com/public/Views/Secured/Electronics/v261/en/Subsystems/SIwave/Content/ComputingDCSimulations.htm), [Siemens HyperLynx](https://www.siemens.com/en-us/products/pcb/hyperlynx/power-integrity/hyperlynx-dc-drop/) | Boards from their own or other design tools | Planes and vias of whole boards; some also heat and supply impedance | Commercial | Some have scripts |

**Take another one when**

- your board isn't from KiCad,
- you need the supply's impedance over frequency, or how warm the copper gets: ours does neither yet,
- you would rather set up the loads and look at the answer in a window,
- you want the resistance of one straight track: any calculator does that.

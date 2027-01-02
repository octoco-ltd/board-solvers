# Changelog

## Unreleased

- **`--picture` of `dc` and `ac` is a 3D view.** It replaces the flat HTML view. One HTML file with the layers apart from each other, the current moving through copper, vias and components, and a list of broken limits, best changes and worst places that leads to each of them.
- **`show`, PNG images of that view** without a browser, for chats, reports and pull requests. It describes each image in text.

## 0.1.0 - 2 January 2027

The first version. Question files, output and options may still change before 1.0.

- **`dc`, direct current in copper.** Voltage at every pin. Current in every track, via, lead and zone. Supplies, fuses, diodes and loads between pins, across several nets and back through ground. Voltage drop by net and track, and the layout changes that reduce it most. Copper temperature and plating thickness as inputs. HTML view, JSON output, and a cache for nets that didn't change.
- **`ac`, alternating current in copper.** Resistance and inductance of any loop over frequency, current in each capacitor, return current, and coupling between loops. PDN impedance limits. Ranking of capacitors and vias. Capacitance between nets. Coils from their dimensions, ferrite, wireless charging, and a search for a coil with a given inductance. SPICE export, HTML view and JSON output.
- **`net`, resistor networks** from a SPICE file.
- **`compare`** for the results of two versions of a board.
- **For agents and scripts:** `--check`, output that fits on one screen, `--help` by topic, limits with an exit code, and accepted exceptions with a reason. Questions are restated in words. Unreliable results are reported as "can't tell" unless you pass `--anyway`. Each result names the version of the solver and whether that version passed the test suite.
- **Test suite** with reference results for all of them, and injected faults to test the suite itself. [docs/test-report.md](docs/test-report.md) lists every test with its error, limit and run time. `exam/report.py` generates it from a CI run.

# Changelog

## Unreleased

- **Direct current in copper** (`dc`): voltage at every pin; current in every track, via, leg and area; supplies, fuses, diodes and loads between the pins, through several nets
  and back; what takes the voltage and what to change first; warm copper and plating; a picture; JSON; a memory of the nets that didn't change.
- **Alternating current in copper** (`ac`): ohms and henries of any loop over frequency, what each capacitor carries, where the return current flows, what one loop induces in another; which capacitor or via helps most;
  capacitance between nets; coils from their measures, ferrite behind them, wireless charging, which coil gives so many henries; the copper as a network for SPICE; a picture; JSON.
- **Made for agents**, in both: `--check`, answers that fit on a screen, `--help` in pieces, limits with an exit code, what was accepted and why, and `compare` for two versions of a board. The question repeated in the
  program's own words; "can't tell" instead of a number that nobody can vouch for, until `--anyway`; refusals that name what there is; and in each answer which source gave it, and whether that source passed the exam.
- **Networks of resistors** (`net`), read from a SPICE file.
- The exam: known answers for all of them, and solvers broken on purpose to test the exam itself.

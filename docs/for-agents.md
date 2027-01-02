# Using the solvers from an agent

The programs are designed for AI agents that run them without supervision. The output states its assumptions and gives an error bound for each value. Each behaviour listed below has a test.

## A typical run

1. Write a question file. `build/dc --help question` has the syntax.
2. Run with `--check`. This takes a fraction of a second. It shows what was read and assumed, lists every missing pin, and estimates the run time.
3. Compare the restated question with what you meant. The program describes each line in words ("takes 3 A out of /BUS and gives it back into /FAN-") and points out unusual values, such as 500 A into one pin.
4. Run without `--check`. The most important results come first and fit on one screen. Use `--all` for everything, or `--answer a.json` for JSON.
5. Pass the error bound on with the result. `--help answer` explains each output line.
6. To show somebody the result, add `--picture page.html` and send them the page, or render an image from it with `build/show page.html image.png`. `--check` lists the numbered places in the page, and `--look 2` renders one of them close up. Neither needs a browser.

## Behaviour to rely on

- If the board has copper that the solver can't use, or is too large for the frequency, you get "can't tell" and the reason instead of a value. `--anyway` prints the value regardless.
- An unknown pin, net, state or option is rejected, and the message lists the valid ones.
- With `limit U3.5 U3.8 volts 3.2` in the question file, the output shows the margin. The exit code is 3 if the limit is broken or the result is too close to tell. `accept ... because ...` silences a place that you have reviewed, until it gets worse.
- `compare before.json after.json` lists what improved and what got worse, by pin, component and net.
- Each result contains fingerprints of the solver, the board and the question, and says whether that version of the solver passed the test suite. A modified solver says so until it has passed. This works for programs built with `tools/ftlc`. Other builds report the status as unknown.
- `show` prints what an image shows: the state, the scale, the headline, and each numbered place with its position. An image has no result that isn't in the page.
- The programs never write to a KiCad board, not even through a symbolic link or if the extension is in capitals. They only overwrite an existing file if it is empty or was written by one of these programs.

If you want to change a solver, read [AGENTS.md](../AGENTS.md).

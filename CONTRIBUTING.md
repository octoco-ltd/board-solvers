# Contributing

The most useful contribution is a problem with a known answer that a solver gets wrong: a formula, a published result, or a board that somebody measured. Open an issue with the *Wrong result* form, or add a test.

## Build and test

```sh
tools/ftlc-latest.sh            # installs the FTLC compiler
tools/ftlc -O3 -o build/dc src/dc.cpp
exam/run --offline              # all tests without downloads
exam/run                        # everything. The first run downloads about 300 MB of boards and power grids
exam/run "one via"              # only the tests with this in their name
exam/run --broken               # injects faults into the solvers, which the tests have to catch. Run it after changing a test
exam/run --second               # with a second compiler, your own. Run it before every pull request
exam/run --share 1/3            # a third of the tests, to divide them over several machines
```

The test suite needs Python 3.11. Three tests open the 3D view in Chrome or Chromium, and are left out if you have neither (`CHROME=/path/to/it` if it isn't found). Nothing else is needed. Without FTLC it uses your own compiler (`CXX`, or `c++`). The results are the same, but building takes longer. On Linux, the download of the IBM power grids can fail because their server leaves out an intermediate certificate. [ci.yml](.github/workflows/ci.yml) shows how to add it with `CURL_CA_BUNDLE`. Or use `--offline`, which skips everything that needs a download.

### Generated files

- `exam/passed.txt` holds the fingerprint of each solver that passed the whole suite. A full run without failures writes it, and so does `exam/run --passed` after a green CI run. A solver built with `tools/ftlc` uses it to report whether it has been modified since. Commit it together with your change.
- [docs/test-report.md](docs/test-report.md) and the result tables in [README.md](README.md) come from `exam/report.py RUN`, where `RUN` is the number of a green CI run. Run it when tests, accuracy or speed changed. Don't edit those numbers by hand.
- `exam/readme.py` runs the examples in the README and compares the output. CI does this for every pull request.

## Rules

1. Write the test first, with its reference result, and see it fail. Then change the solver.
2. Never widen a limit to make a test pass. If the reference is wrong, show why.
3. Every result needs an error bound. If a solver can't handle something, it has to stop and say so. A wrong result without a warning is the most serious kind of bug.
4. Solvers are written in C++ without other libraries. Use `std::thread` for parallel work.
5. Shared code contains no physics. [SOLVERS.md](SOLVERS.md#what-they-share) describes the existing components and the code layout. Look there before you write a new one.
6. Report what your change does to the run time of the boards in the test suite.
7. Don't copy code from other solvers. Comparing results with them is welcome.

## Pull requests

- One change per pull request, squashed into one commit. The description becomes the commit message, so explain what was wrong, how you know, and what the fix costs.
- Write the title from the user's point of view: "A thin neck no longer counts as cut", rather than "Fix `thin_copper`".
- Add a line to [CHANGELOG.md](CHANGELOG.md) if users will notice the change.

You can use AI agents. [AGENTS.md](AGENTS.md) has the instructions for them. You are responsible for what they submit.

## Writing documentation

Write for a hardware engineer who doesn't know this project. Use the standard terms: voltage drop, loop inductance, PDN impedance, ESR, return path, copper zone, mesh, error bound. Put the result or the instruction first, keep to one or two facts per sentence, and give the number with its conditions. Leave out general lessons and slogans.

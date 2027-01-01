# Contributing

The most useful thing you can send is **a problem with a known answer that a solver gets wrong**: a formula, a published result, a board that somebody
measured. Use the *Wrong answer* form, or add it to the exam.

## Build and test

```sh
tools/ftlc-latest.sh                    # installs FTLC, the compiler we work with: a solver in about a second
tools/ftlc -O3 -o build/dc src/dc.cpp
exam/run --offline              # without downloads
exam/run                        # everything. The first time it fetches about 300 MB of boards and grids
exam/run "one via"              # only the cases with this in their name
exam/run --broken               # breaks the solver on purpose: does the exam notice? After every change to the exam
exam/run --second               # with a second compiler, your own: before every pull request
exam/run --share 1/3            # a third of it: for several machines at once, as GitHub does for every pull request
```

A whole run in which every case is right writes `exam/passed.txt`: the fingerprint of each program's source. So does `exam/run --passed`, for after a green `all` on GitHub. From then on a program built from that source with `tools/ftlc` says in its answers that it passed, and one that
you changed says that it didn't. Commit that file together with the change.

`exam/run` needs Python 3.11 and nothing else. Without FTLC it takes your own compiler (`CXX`, or `c++`), and only building takes longer.

## Rules

1. **Write the case with the known answer first**, and see it fail. Then change the solver.
2. **Never widen a limit to make a case pass.** Is the known answer wrong? Then show why.
3. **An answer says how sure it is.** A solver that can't do something says so and stops. A wrong answer without a warning is the worst there is.
4. **What calculates is C++**, without other libraries. Use `std::thread`.
5. **A shared part knows no physics.** [SOLVERS.md](SOLVERS.md#what-they-share) lists the parts that exist and how the code is laid out: look there before you write one.
6. **Speed is a result too.** Say what your change costs or saves on the boards in the exam.
7. **Don't copy code from other solvers.** Comparing answers with them is welcome.

## Commits and pull requests

One change for each pull request. The title says what is different for somebody who uses the solver: "A thin neck no longer counts as cut", not
"Fix `thin_copper`". Pull requests are squashed into one commit, so its description becomes the history: what was wrong, how you know, what
it costs. A new version of a solver gets a line in [CHANGELOG.md](CHANGELOG.md).

Working with an AI agent is welcome: [AGENTS.md](AGENTS.md) is written for it. You answer for what it sends.

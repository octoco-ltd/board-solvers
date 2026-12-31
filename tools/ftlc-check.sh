#!/bin/bash
# Does this FTLC still build our solvers, and do they still give the right answer? A few seconds.
# FTLC_BIN names the compiler to try; without it, the installed one. The volts are what GCC's and Apple's compilers give as well.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
cd "$here"
mkdir -p build/check
for source in src/dc src/net exam/copper exam/equations; do
    tools/ftlc -O3 -o "build/check/$(basename "$source")" "$source.cpp" 2> build/check/log || { cat build/check/log >&2; echo "does not compile: $source.cpp" >&2; exit 1; }
done
board=examples/fan-controller
tools/box build/check/dc $board/fan-controller.kicad_pcb $board/question.txt > build/check/answer 2> build/check/log || { tail -5 build/check/log >&2; echo "the solver stopped" >&2; exit 1; }
# What the fan gets, while the regulator conducts and while it doesn't
awk '/^part  J3.1 to J3.2/ { for (i = 1; i < NF; i++) if ($i == "volts") v[++n] = $(i + 1) }
     END { exit !(n == 2 && v[1] > 23.4265 && v[1] < 23.4275 && v[2] > 23.4616 && v[2] < 23.4626) }' build/check/answer || { grep "J3.1 to" build/check/answer >&2; echo "the volts at the fan changed" >&2; exit 1; }

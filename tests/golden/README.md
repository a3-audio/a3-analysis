<!--
SPDX-FileCopyrightText: 2026 Raphael Eismann
SPDX-License-Identifier: GPL-3.0-or-later
-->
# Golden fixtures for the event rules

`passages.json` is what StemDeck's Python (`a3-stemdeck/tools/passages.py`) says about a set of
synthetic `Bars`: the hand cases of its `test_passages.py`, edge cases (one bar, three bars, levels
exactly on the thresholds, a percentile index on an exact .5) and 40 seeded random tracks. Per case:
the input bars, the references, the bar totals, `audible`/`sounds`/`highs_only` per bar, every
`find_*` result, `find_passages`, `find_all_passages`, `find_gaps`, and with beat levels
`sounds_on_beat` and `audible_during`. Beside the cases: the constants of `passages.py` and the
numeric helpers on their own (`sum()`, `power_sum_db`, `round()`, `percentile`, `median`, `//` and
`%` for ints and floats).

`bars.json` (`generate_bars.py`) is `stem_analysis.bars_from_windows` on whole-dB windows: the inputs
of `test_stem_analysis.py`'s ToBars, edges (no bars, a pre-roll, a negative first beat, uneven stem
lengths) and 40 seeded random sets of windows with random tempo and first beat. Per case the beat of
every window and the resulting Bars (level, bright, flux, beat level). Four empty slots are not in it:
the Python raises IndexError there.

The C++ tests (`tests/EventRulesGolden.cpp`, `tests/EventRulesBars.cpp`) only **read** these files. No Python runs at test time. Every double is written as `float.hex()` and read with
`std::strtod`, so the C++ gets the Python's exact bits; computed doubles are compared bit for bit.

## Regenerate

Only when the Python (`passages.py`, `stem_analysis.py`, `prepare_events.py`) changes on purpose (a retune), and then together with the C++:

```sh
cd tests/golden
python3 -I generate_passages.py --tools-dir <a3-stemdeck>/tools \
    --commit "$(git -C <a3-stemdeck> rev-parse HEAD)"
python3 -I generate_bars.py --tools-dir <a3-stemdeck>/tools \
    --commit "$(git -C <a3-stemdeck> rev-parse HEAD)"
```

Python 3.12 or newer (its `sum()` is the compensated one the C++ copies; the fixtures were made with
3.14). Standard library only. The generator imports `passages` from `--tools-dir` without writing
`__pycache__` there. It is deterministic: two runs give the same bytes (seeded `random.Random`, no
time stamps), so a diff of a fixture shows exactly what a change in the Python did.

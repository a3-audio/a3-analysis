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

`rules.json` and `rules_fuzz.json` (`generate_rules.py`) are `prepare_events.py`'s rules. `rules.json`:
the constants, the lap tables (cruise, energetic and slow lap for 30-240 BPM in quarter steps,
`lap_plan` for 0-40 bars in quarters), the Bars and the passages of every rule test in
`test_prepare_events.py` (some at five tempos), and `prepare_set` on 50 of them (seed names with
UTF-8 and `|`, hand events, the 512 cap at 505, 511, 512 and 513 hand events, no grid).
`rules_fuzz.json`: 50 seeded random tracks with random tempo, length, passages and gaps. Per case
`RULES_V1/V2/V3`, `events_from_passages`/`events_from_roles` on the given passages (and gaps),
`sound_stretches` per stem, and 24 random events through `sounds_through`,
`sounds_through_bridged` and `fit_to_sound` by both rules. Also `_mean_level` over 12 random windows a case, and in
`rules.json` `_alternate_per_stem` on 60 random shot lists. Tracks are stored once (`tracks`) and
named by index, because several cases share one.

`levels/` (`generate_levels.py`) is `stem_analysis.py`'s cache file and decoding, for `StemLevelsFile.h`
and `StemLevels.h`. `levels/files/`: cache files as `write_analysis` writes them (`*.a3analysis.json`),
the bytes the C++ must write for the same windows (`*.cpp.json`: the Python's document plus
`"source": "a3-analysis"`), and damaged or foreign variants; `levels.json` holds `read_analysis`'s verdict on
each, `prepare_events.cache_key` of described files (names, sizes, sub-second times), and the constants.
`levels/audio/`: two synthetic sets of 24-bit WAVs (44.1 kHz, four stems; 48 kHz, one stereo stem) with
`stem_analysis.analyse`'s cache file beside them (key `golden`) and the raw dB ffmpeg printed per window,
so the C++ decoding is held to the whole dB and to a tolerance in dB. These need the ffmpeg command line to
regenerate (the fixtures were made with ffmpeg 9.0.2); ffmpeg's resampler and filters, not the Python, make
those numbers.

`prepare.json` (`generate_prepare.py`) is `prepare_events.py` on its own files, for `stemevents::loadStrict`
and `PrepareEvents.h`. `read_events`: 49 events files (as text) and `read_events`' verdict on each (ok,
damaged, newer, and how many events). `library`: 34 whole runs of the tool (`prepare_events.main`, no
ffmpeg) on one set of small WAVs in a scratch library: the set's length and grid, the stored analysis
(whole-dB windows, run-length coded), the events file before, the options (`--rules`, `--replace`,
`--dry-run`); and after the run the tool's line, the events file's status and events, and whether the
analysis file is there. Hand events, a stale prepared event, a bad speed, a newer file, no grid, a track
short of one phrase, the 512 cap with 511 hand events, and six random contents through v1, v2 and v3.

The C++ tests (`tests/EventRulesGolden.cpp`, `tests/EventRulesBars.cpp`, `tests/EventRulesRulesGolden.cpp`)
only **read** these files. No Python runs at test time. Every double is written as `float.hex()` and read with
`std::strtod`, so the C++ gets the Python's exact bits; computed doubles are compared bit for bit.

## Regenerate

Only when the Python (`passages.py`, `stem_analysis.py`, `prepare_events.py`) changes on purpose (a retune), and then together with the C++:

```sh
cd tests/golden
python3 -I generate_passages.py --tools-dir <a3-stemdeck>/tools \
    --commit "$(git -C <a3-stemdeck> rev-parse HEAD)"
python3 -I generate_bars.py --tools-dir <a3-stemdeck>/tools \
    --commit "$(git -C <a3-stemdeck> rev-parse HEAD)"
python3 -I generate_rules.py --tools-dir <a3-stemdeck>/tools \
    --commit "$(git -C <a3-stemdeck> rev-parse HEAD)"
python3 -I generate_levels.py --tools-dir <a3-stemdeck>/tools \
    --commit "$(git -C <a3-stemdeck> rev-parse HEAD)"
python3 -I generate_prepare.py --tools-dir <a3-stemdeck>/tools \
    --commit "$(git -C <a3-stemdeck> rev-parse HEAD)"
```

Python 3.12 or newer (its `sum()` is the compensated one the C++ copies; the fixtures were made with
3.14). Standard library only. The generator imports `passages` from `--tools-dir` without writing
`__pycache__` there. It is deterministic: two runs give the same bytes (seeded `random.Random`, no
time stamps), so a diff of a fixture shows exactly what a change in the Python did.

# SPDX-FileCopyrightText: 2026 Raphael Eismann
# SPDX-License-Identifier: GPL-3.0-or-later
"""Golden fixtures for eventrules::barsFromWindows: StemDeck's
stem_analysis.bars_from_windows run on whole-dB windows, written to bars.json.

    python3 generate_bars.py --tools-dir <a3-stemdeck>/tools [--commit <sha>] [--out bars.json]

Python 3 standard library only. Deterministic. Windows are whole dB (ints), as
stem_analysis stores them; bpm and first beat are float.hex(), as is every
double of the result, so the C++ compares bit for bit."""

import argparse
import json
import random
import sys
from pathlib import Path

GENERATOR_VERSION = 1


def hexes(values):
    return [float(v).hex() for v in values]


def empty():
    return ([], [])


class Generator:
    def __init__(self, sa):
        self.sa = sa

    def hand_cases(self):
        """The inputs of test_stem_analysis.py's ToBars, then edges."""
        cases = []
        lead = [-90] * 5
        drums = lead + [-20] * 20 + [-90] * 20
        cases.append(("tobars_average_by_power", [(drums, drums), empty(), empty(), empty()], 120.0, 0.5, 2))
        cases.append(("tobars_half_a_bar", [([-20] * 10 + [-90] * 10, [-90] * 20), empty(), empty(), empty()],
                      120.0, 0.0, 1))
        cases.append(("tobars_flux", [([-20] * 40, [-30] * 20 + [-30, -50] * 10), empty(), empty(), empty()],
                      120.0, 0.0, 2))
        cases.append(("tobars_after_the_audio", [([-20] * 20, [-40] * 20), empty(), empty(), empty()], 120.0, 0.0, 3))
        beats = lead + [-20] * 5 + [-90] * 5 + [-20] * 10
        cases.append(("tobars_per_beat", [(beats, beats), empty(), empty(), empty()], 120.0, 0.5, 2))
        # Edges (no windows at all is not here: the Python raises IndexError on it): no bars, a pre-roll (negative beats), a first beat before the audio, uneven
        # stem lengths, a tempo whose window centres land exactly on beat lines.
        cases.append(("edge_no_bars", [([-20] * 30, [-30] * 30)] * 4, 120.0, 0.0, 0))
        cases.append(("edge_pre_roll", [([-10] * 50, [-30, -20] * 25)] * 4, 97.3, 1.37, 3))
        cases.append(("edge_first_beat_negative", [([-12, -18, -24] * 20, [-40, -33] * 30)] * 4, 128.0, -0.8, 6))
        cases.append(("edge_uneven_stems", [([-6] * 40, [-26] * 40), ([-9] * 25, [-29] * 25), ([-60] * 3, [-80] * 3),
                                            empty()], 140.0, 0.25, 4))
        cases.append(("edge_centres_on_beat_lines", [([v for v in range(-90, -30)], [v for v in range(-60, 0)])] * 4,
                      300.0, 0.05, 2))
        cases.append(("edge_all_silent", [([-90] * 40, [-90] * 40)] * 4, 120.0, 0.0, 2))
        return cases

    def fuzz_cases(self, count):
        """Markov whole-dB windows, random tempo and first beat, uneven lengths and empty slots."""
        rng = random.Random(1403)
        cases = []
        for index in range(count):
            length = rng.randint(1, 400)
            stems = []
            for stem in range(4):
                if rng.random() < 0.1:
                    stems.append(empty())
                    continue
                own = length if stem == 0 else max(0, length - rng.choice((0, 0, 0, rng.randint(0, 60))))
                state = rng.randint(-90, 0)
                level, bright = [], []
                for _ in range(own):
                    if rng.random() < 0.15:
                        state = rng.choice((-90, rng.randint(-60, 0)))
                    value = max(-90, min(0, state + rng.randint(-3, 3)))
                    level.append(value)
                    bright.append(max(-90, value - rng.choice((3, 10, 25, 40)) + rng.randint(-6, 6)))
                stems.append((level, bright))
            bpm = rng.uniform(60.0, 180.0) if index % 3 else float(rng.randint(60, 180))
            first_beat = rng.uniform(-1.0, 3.0)
            seconds = length * 0.1
            bar_count = max(0, int(((seconds - first_beat) * bpm / 60.0) // 4) + rng.randint(-2, 2))
            cases.append(("fuzz_%03d" % index, stems, bpm, first_beat, bar_count))
        return cases

    def describe(self, name, windows, bpm, first_beat, bar_count):
        sa = self.sa
        bars = sa.bars_from_windows(windows, bpm, first_beat, bar_count)
        length = max((len(level) for level, _ in windows), default=0)
        return {
            "name": name,
            "windows": {"level": [list(level) for level, _ in windows], "bright": [list(bright) for _, bright in windows]},
            "bpm": float(bpm).hex(), "first_beat": float(first_beat).hex(), "bar_count": bar_count,
            "beat_of": [sa._beat_of_window(i, bpm, first_beat) for i in range(length)],
            "bars": {"level": [hexes(stem) for stem in bars.level], "bright": [hexes(stem) for stem in bars.bright],
                     "flux": hexes(bars.flux), "beat_level": [hexes(stem) for stem in bars.beat_level]},
        }

    def constants(self):
        sa = self.sa
        return {"WINDOW_SECONDS": sa.WINDOW_SECONDS.hex(), "FLUX_FLOOR_DB": sa.FLUX_FLOOR_DB.hex(),
                "BEATS_PER_BAR": sa.BEATS_PER_BAR}


def write(path, header, constants, cases):
    lines = ["{"]
    for key, value in header.items():
        lines.append(" %s: %s," % (json.dumps(key), json.dumps(value)))
    lines.append(' "constants": %s,' % json.dumps(constants, separators=(",", ":")))
    lines.append(' "cases": [')
    for i, case in enumerate(cases):
        lines.append("  %s%s" % (json.dumps(case, separators=(",", ":")), "," if i + 1 < len(cases) else ""))
    lines.append(" ]")
    lines.append("}")
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--tools-dir", required=True, type=Path, help="a3-stemdeck/tools, where stem_analysis.py is")
    parser.add_argument("--commit", default="", help="a3-stemdeck commit the tools are from (recorded, not checked)")
    parser.add_argument("--out", type=Path, default=Path(__file__).resolve().parent / "bars.json")
    args = parser.parse_args()

    sys.dont_write_bytecode = True       # the tools directory is someone else's checkout
    sys.path.insert(0, str(args.tools_dir.resolve()))
    import stem_analysis as sa

    generator = Generator(sa)
    cases = generator.hand_cases() + generator.fuzz_cases(40)
    header = {"generator": "generate_bars.py", "generator_version": GENERATOR_VERSION,
              "python": "%d.%d.%d" % sys.version_info[:3], "a3stemdeck_commit": args.commit}
    write(args.out, header, generator.constants(), [generator.describe(*case) for case in cases])
    print("%s: %d cases" % (args.out, len(cases)))


if __name__ == "__main__":
    main()

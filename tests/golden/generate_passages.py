# SPDX-FileCopyrightText: 2026 Raphael Eismann
# SPDX-License-Identifier: GPL-3.0-or-later
"""Golden fixtures for eventrules (src/EventRules): StemDeck's passages.py run
on synthetic Bars, written to passages.json for the C++ tests to compare with.

    python3 generate_passages.py --tools-dir <a3-stemdeck>/tools [--commit <sha>] [--out passages.json]

Python 3 standard library only. Deterministic: the same passages.py gives the
same bytes. Every double is written as float.hex(), so the C++ side reads the
exact bits (std::strtod parses hex floats) whatever its JSON parser does with
decimals."""

import argparse
import json
import random
import sys
from pathlib import Path

GENERATOR_VERSION = 1

FULL = -15.0
QUIET = -40.0
SILENT = -90.0


def hexes(values):
    return [float(v).hex() for v in values]


def stretch(*parts):
    result = []
    for value, count in parts:
        result.extend([value] * count)
    return result


class Generator:
    def __init__(self, ps):
        self.ps = ps

    # --- building Bars as test_passages.py does ---------------------------------------------

    def bars_from(self, levels, bright=None, flux=None):
        count = len(levels[0])
        if bright is None:
            bright = [[value - 20.0 for value in stem] for stem in levels]
        if flux is None:
            flux = [1.0] * count
        return self.ps.Bars(levels, bright, flux)

    def bars_with_beats(self, floor_beats, mover_beats=None):
        ps = self.ps
        count = len(floor_beats)
        movers = mover_beats or [[FULL] * count] * 3
        beat_level = [list(floor_beats)] + [list(m) for m in movers]

        def per_bar(beats):
            return [ps.to_db(sum(ps.power(v) for v in beats[b:b + 4]) / 4) for b in range(0, count, 4)]
        bars = self.bars_from([per_bar(stem) for stem in beat_level])
        bars.beat_level = beat_level
        return bars

    # --- the cases ---------------------------------------------------------------------------

    def hand_cases(self):
        """The Bars of every test in test_passages.py (phrase_offset's take no Bars)."""
        b = self.bars_from
        cases = []

        def add(name, bars):
            cases.append((name, bars))

        drums = stretch((FULL, 8), (SILENT, 8), (FULL, 8))
        add("solo_vocal_over_a_break", b([drums, drums, drums, stretch((FULL, 24))]))
        d3 = stretch((FULL, 8), (SILENT, 3), (FULL, 8))
        add("solo_three_bars", b([d3, d3, d3, stretch((FULL, 19))]))
        add("solo_of_the_tops", b([drums, stretch((FULL, 24)), drums, drums]))
        silent16 = stretch((SILENT, 16))
        add("solo_none_while_the_floor_plays", b([stretch((FULL, 16)), silent16, silent16, stretch((FULL + 10, 16))]))
        add("solo_two_upper_stems", b([drums, drums, stretch((FULL, 24)), stretch((FULL, 24))]))

        low = stretch((FULL, 8), (QUIET, 4), (FULL, 8))
        add("break_far_down_four_bars", b([low, low, stretch((FULL, 20)), stretch((FULL, 20))]))
        add("break_floor_out_tops_on", b([drums] + [stretch((FULL, 24))] * 3))
        add("break_movers_drop", b([stretch((FULL, 24))] + [drums] * 3))
        add("break_short_dip", b([d3, d3, stretch((FULL, 19)), stretch((FULL, 19))]))

        add("return_after_a_break", b([drums, drums, stretch((FULL, 24)), stretch((FULL, 24))]))
        add("return_none_without_a_break", b([stretch((FULL, 24))] * 4))
        to_end = stretch((FULL, 8), (SILENT, 8))
        add("return_none_at_the_end", b([to_end, to_end, stretch((FULL, 16)), stretch((FULL, 16))]))

        def rising(steps, step_db=2.0, bright_step_db=2.0):
            dr = stretch((FULL, 4), (SILENT, 4 + steps), (FULL, 4))
            other = stretch((FULL - 12, 8)) + [FULL - 12 + step_db * (i + 1) for i in range(steps)] + stretch((FULL, 4))
            vocal = stretch((FULL - 12, 8 + steps + 4))
            levels = [dr, dr, other, vocal]
            bright = [[value - 20.0 for value in stem] for stem in levels]
            bright[2] = (stretch((FULL - 32, 8)) + [FULL - 32 + bright_step_db * (i + 1) for i in range(steps)]
                         + stretch((FULL - 20, 4)))
            return b(levels, bright)
        add("build_six_bars_rising", rising(6))
        add("build_three_bars_rising", rising(3, 4.0, 4.0))
        add("build_louder_not_brighter", rising(6, bright_step_db=0.0))
        low12 = stretch((FULL, 4), (SILENT, 12), (FULL, 4))
        riser = stretch((SILENT, 8)) + [-38.0 + 4.0 * i for i in range(8)] + stretch((FULL, 4))
        add("build_riser_under_a_vocal", b([low12, low12, riser, stretch((FULL, 20))],
                                           [[v - 20.0 for v in low12], [v - 20.0 for v in low12],
                                            [v - 3.0 for v in riser], stretch((-60.0, 20))]))
        add("build_none_steady", b([stretch((FULL, 32))] * 4))

        for name, at, value in (("fill_spike_last_bar", 15, 3.0), ("fill_spike_inside", 12, 3.0),
                                ("fill_small_rise", 15, 1.2)):
            flux = [1.0] * 24
            flux[at] = value
            add(name, b([stretch((FULL, 24))] * 4, flux=flux))

        hats, hats_bright, kick, kick_bright = -30.0, -32.0, FULL, -35.0

        def highs_track(floor_bars):
            level = stretch((kick, 8)) + [hats if c == "h" else kick for c in floor_bars] + stretch((kick, 8))
            bright = (stretch((kick_bright, 8)) + [hats_bright if c == "h" else kick_bright for c in floor_bars]
                      + stretch((kick_bright, 8)))
            movers = stretch((FULL, len(level)))
            return b([level, movers, movers, movers], [bright] + [[v - 20 for v in movers]] * 3)
        for script in ("hhhh", "hhh", "hhhhkhhh", "kkkkkkkk"):
            add("highs_" + script, highs_track(script))
        floor = stretch((kick, 8), (hats, 8), (kick, 8))
        bright = stretch((kick_bright, 8), (hats_bright, 8), (kick_bright, 8))
        silent = stretch((SILENT, 16), (FULL, 8))
        add("highs_floor_hats_no_solo", b([floor, silent, silent, silent], [bright] + [[v - 20 for v in silent]] * 3))

        def hats_bars(floor, tops):
            return b([floor, tops, [-22.0] * len(floor), [SILENT] * len(floor)])
        add("hats_eight_bars_or_more", hats_bars(stretch((SILENT, 15), (FULL, 17)), stretch((-31.0, 2), (-50.0, 2)) * 8))
        add("hats_seven_bars", hats_bars(stretch((FULL, 8), (SILENT, 7), (FULL, 17)), stretch((-31.0, 32))))
        add("hats_floor_playing", hats_bars(stretch((FULL, 32)), stretch((-31.0, 32))))
        no_tops = stretch((FULL, 8), (SILENT, 16), (FULL, 8))
        add("hats_without_the_tops", hats_bars(no_tops, no_tops))
        add("hats_not_in_v2", b([stretch((SILENT, 15), (FULL, 17)), stretch((-31.0, 32)), stretch((FULL, 32)),
                                 stretch((SILENT, 32))]))

        add("nothing_steady_full_mix", b([stretch((FULL, 64))] * 4))
        add("nothing_silent_track", b([stretch((SILENT, 32))] * 4))
        add("nothing_empty_track", self.ps.Bars([[], [], [], []], [[], [], [], []], []))

        add("groove_between_breaks", b([stretch((FULL, 16), (SILENT, 8), (FULL, 16))] + [stretch((FULL, 40))] * 3))
        one_out = stretch((FULL, 15), (SILENT, 1), (FULL, 16))
        add("groove_dropout_of_a_bar", b([one_out] + [stretch((FULL, 32))] * 3))
        short = stretch((SILENT, 8), (FULL, self.ps.MIN_GROOVE_BARS - 1), (SILENT, 8))
        add("groove_too_short", b([short] + [stretch((FULL, len(short)))] * 3))

        for name, floor in (("dropout_three_bars", stretch((FULL, 13), (SILENT, 3), (FULL, 16))),
                            ("dropout_four_bars_a_break", stretch((FULL, 12), (SILENT, 4), (FULL, 16))),
                            ("dropout_quiet_start", stretch((SILENT, 2), (FULL, 30)))):
            add(name, b([floor] + [stretch((FULL, len(floor)))] * 3))

        def entry(vocal):
            full = stretch((FULL, len(vocal)))
            return b([full, full, full, vocal])
        add("entry_while_it_sings", entry(stretch((SILENT, 8), (FULL, 12), (SILENT, 4), (FULL, 16))))
        add("entry_single_bar", entry(stretch((SILENT, 8), (FULL, 1), (SILENT, 23))))
        add("entry_one_bar_gap", entry(stretch((SILENT, 8), (FULL, 8), (SILENT, 1), (FULL, 15))))
        add("entry_from_the_start", entry(stretch((FULL, 32))))
        late = stretch((SILENT, 8), (FULL, 24))
        add("entry_every_mover", b([late, late, late, late]))

        def quiet_beats(quiet, beats=128):
            return [SILENT if x in quiet else FULL for x in range(beats)]
        bw = self.bars_with_beats
        for length in (1, 2, 3, 4, 5):
            add("gap_%d_beats" % length, bw(quiet_beats(range(41, 41 + length))))
        add("gap_none_at_the_usual_level", bw([FULL] * 128))
        add("gap_dip_not_far_enough", bw([FULL - self.ps.GAP_BELOW_REFERENCE_DB + 2 if x == 41 else FULL
                                          for x in range(128)]))
        add("gap_softer_beat_13_db", bw([FULL - 13.0 if x == 41 else FULL for x in range(128)]))
        add("gap_quiet_start_and_end", bw(quiet_beats({0, 1, 126, 127})))
        add("gap_pattern_every_four_bars", bw(quiet_beats({x for x in range(6, 128, 16)} | {75, 76})))
        deeper = [FULL] * 32 + [FULL - 13.5] * 32 + [FULL] * 64
        deeper[41] = SILENT
        add("gap_inside_a_break", bw(deeper))
        add("gap_no_beat_levels", b([stretch((FULL, 32))] * 4))
        add("gap_who_sounds", bw(quiet_beats(range(41, 43)),
                                 [[FULL] * 128, [SILENT if 40 <= x < 44 else FULL for x in range(128)], [-50.0] * 128]))

        add("sounds_audible", b([[SILENT], [FULL], [-50.0], [-40.0]]))
        add("sounds_quiet_hats", b([[SILENT], [-50.0], [-22.0], [-50.0]]))
        add("sounds_masked_hats", b([[-5.0], [-50.0], [FULL], [FULL]]))
        add("sounds_per_beat", bw([SILENT] * 8, [[FULL] * 4 + [SILENT] * 4, [-22.0] * 8, [-50.0] * 8]))
        add("audible_floor_and_masked", b([[-5.0], [FULL], [-50.0], [-36.0]]))
        return cases

    def edge_cases(self):
        b = self.bars_from
        cases = [
            ("edge_one_bar", b([[FULL], [FULL], [FULL], [FULL]])),
            ("edge_three_bars", b([stretch((FULL, 3))] * 4)),
            ("edge_all_stems_equal", b([stretch((-20.0, 16))] * 4)),
            ("edge_at_the_thresholds", b([[-45.0, -45.0, -75.0, -44.0], [-15.0, -45.0, -45.0, -14.0],
                                          [-45.0, -15.0, -15.0, -74.0], [-90.0, -55.0, -55.0, -56.0]])),
        ]
        # Seven floor levels: round(0.75 * 6) = round(4.5) is 4 to even, 5 up; the two differ.
        floor7 = [-30.0, -10.0, -20.0, -60.0, -15.0, -12.0, -40.0]
        cases.append(("edge_percentile_half_index", b([floor7] + [stretch((FULL, 7))] * 3)))
        # Two movers rising alike: the build's stem is the lower slot (the Python's key (rise, -s)).
        drums = stretch((FULL, 4), (SILENT, 10), (FULL, 4))
        riser = stretch((-40.0, 4)) + [-40.0 + 4.0 * i for i in range(10)] + stretch((FULL, 4))
        cases.append(("edge_build_two_stems_alike", b([drums, stretch((-30.0, 18)), riser, riser])))
        # No onsets at all: a bar of flux 0 is never a fill, though 0 >= 1.5 * 0.
        cases.append(("edge_flux_all_zero", b([stretch((FULL, 16))] * 4, flux=[0.0] * 16)))
        bars = b([stretch((FULL, 4))] * 4)
        bars.beat_level = [[FULL] * 16 for _ in range(4)]
        cases.append(("edge_beats_no_gap", bars))
        bars = b([[FULL]] * 4)
        bars.beat_level = [[FULL, SILENT, FULL, FULL] for _ in range(4)]
        cases.append(("edge_one_bar_with_beats", bars))
        return cases

    def fuzz_cases(self, count):
        """Markov levels around the thresholds, in 0.01 dB steps; half with beat levels."""
        rng = random.Random(1401)
        states = (FULL, QUIET, SILENT, -50.0, -8.0, -45.0, -27.0)
        cases = []
        for index in range(count):
            bars_count = rng.randint(8, 48)
            level = []
            for stem in range(4):
                state = rng.choice(states)
                values = []
                for _ in range(bars_count):
                    if rng.random() < 0.2:
                        state = rng.choice(states)
                    if state in (SILENT, -45.0) or rng.random() < 0.2:
                        values.append(state)
                    else:
                        values.append(state + rng.randint(-300, 300) / 100)
                level.append(values)
            if rng.random() < 0.5:
                # a build: the floor out, stem 2 rising bar by bar
                start = rng.randint(0, max(0, bars_count - 10))
                length = min(rng.randint(4, 10), bars_count - start)
                step = rng.randint(100, 400) / 100
                for i in range(length):
                    level[0][start + i] = SILENT
                    level[2][start + i] = -40.0 + step * i
            bright = []
            for stem in range(4):
                offset = rng.choice((1.0, 3.0, 8.0, 20.0, 35.0))
                bright.append([v - offset - rng.randint(0, 200) / 100 for v in level[stem]])
            flux = [1.0 + rng.randint(-50, 50) / 100 for _ in range(bars_count)]
            for bar in range(7, bars_count, 8):
                if rng.random() < 0.5:
                    flux[bar] = rng.choice((1.5, 2.25, 3.0, 0.0))
            bars = self.ps.Bars(level, bright, flux)
            if index % 2 == 0:
                beats = []
                for stem in range(4):
                    beats.append([level[stem][x // 4] + rng.randint(-100, 100) / 100 for x in range(bars_count * 4)])
                for _ in range(rng.randint(1, 6)):
                    at = rng.randint(0, bars_count * 4 - 1)
                    for x in range(at, min(at + rng.randint(1, 5), bars_count * 4)):
                        beats[0][x] = rng.choice((SILENT, beats[0][x] - 16.0, beats[0][x] - 14.0))
                bars.beat_level = beats
            cases.append(("fuzz_%03d" % index, bars))
        return cases

    # --- what passages.py says about a case --------------------------------------------------

    def passage(self, p):
        return [p.kind, p.start, p.end, p.stem]

    def passages(self, found):
        return [self.passage(p) for p in found]

    def flags(self, test, bars, length):
        return ["".join("1" if test(bars, stem, x) else "0" for x in range(length)) for stem in range(4)]

    def windows(self, bars, gaps):
        beats = len(bars.beat_level[0])
        half = beats // 2
        spans = [(g.start, g.end) for g in gaps] + [(0, min(4, beats)), (half, half + 3), (beats - 1, beats + 2),
                                                    (half, half), (0, beats)]
        return [[start, end, "".join("1" if self.ps.audible_during(bars, s, start, end) else "0" for s in range(4))]
                for start, end in spans]

    def describe(self, name, bars):
        ps = self.ps
        case = {"name": name, "bars": {
            "level": [hexes(stem) for stem in bars.level],
            "bright": [hexes(stem) for stem in bars.bright],
            "flux": hexes(bars.flux),
            "beat_level": None if bars.beat_level is None else [hexes(stem) for stem in bars.beat_level]}}
        case["passages"] = self.passages(ps.find_passages(bars))
        case["all_passages"] = self.passages(ps.find_all_passages(bars))
        gaps = ps.find_gaps(bars)
        case["gaps"] = [[g.start, g.end] for g in gaps]
        if bars.count == 0:
            return case
        reference = ps.references(bars)
        breaks = ps.find_breaks(bars, reference)
        returns = ps.find_returns(bars, reference, breaks)
        builds = ps.find_builds(bars, {p.start for p in returns})
        grooves = ps.find_grooves(bars, reference, breaks)
        case.update({
            "references": hexes(reference),
            "total_level": hexes(bars.total_level(x) for x in range(bars.count)),
            "total_bright": hexes(bars.total_bright(x) for x in range(bars.count)),
            "audible": self.flags(ps.audible, bars, bars.count),
            "sounds": self.flags(ps.sounds, bars, bars.count),
            "highs_only": "".join("1" if ps.highs_only(bars, x) else "0" for x in range(bars.count)),
            "breaks": self.passages(breaks),
            "solos": self.passages(ps.find_solos(bars, reference)),
            "highs": self.passages(ps.find_highs(bars, reference)),
            "hats": self.passages(ps.find_hats(bars, reference)),
            "returns": self.passages(returns),
            "builds": self.passages(builds),
            "stem_rise": [hexes(ps.stem_rise(bars, p, s) for s in range(4)) for p in builds],
            "fills": self.passages(ps.find_fills(bars)),
            "grooves": self.passages(grooves),
            "dropouts": self.passages(ps.find_dropouts(bars, reference, grooves)),
            "entries": self.passages(ps.find_entries(bars)),
        })
        if bars.beat_level:
            case["sounds_on_beat"] = self.flags(ps.sounds_on_beat, bars, len(bars.beat_level[0]))
            case["audible_during"] = self.windows(bars, gaps)
        return case

    # --- the numeric helpers, on their own ----------------------------------------------------

    def numeric(self):
        ps = self.ps
        rng = random.Random(1402)
        sums = [[1.0, 1e100, 1.0, -1e100], [0.1] * 10, [1e308, 1e308], [float("inf"), 1.0], [], [-0.0], [2.0, -0.0]]
        while len(sums) < 24:
            values = [ps.power(rng.randint(-9000, 0) / 100) for _ in range(rng.randint(2, 16))]
            naive = 0.0
            for v in values:
                naive += v
            if naive != sum(values) or len(sums) >= 20:
                sums.append(values)
        level_sums = [[FULL] * 4, [SILENT] * 4, [-90.0, -90.0, -90.0, -89.0], []]
        while len(level_sums) < 24:
            level_sums.append([rng.randint(-9000, 0) / 100 for _ in range(rng.randint(1, 8))])
        rounds = [0.5, 1.5, 2.5, 3.5, -0.5, -1.5, -2.5, 0.49999999999999994, 2.5000000000000004, 4.4999999999999,
                  -3.7, 3.0, 0.0, -0.0, 1e15 + 0.5, 4503599627370495.5]
        percentiles = []
        for n in range(1, 13):
            values = [rng.randint(-9000, 0) / 100 for _ in range(n)]
            for fraction in (0.0, 0.1, 0.25, 0.5, 0.75, 0.9, 1.0):
                percentiles.append([hexes(values), fraction.hex(), ps.percentile(values, fraction).hex()])
        medians = []
        for n in range(1, 13):
            values = [rng.randint(-50, 50) / 10 for _ in range(n)]
            medians.append([hexes(values), ps.median(values).hex()])
        int_pairs = [(a, d) for a in (-17, -16, -9, -8, -1, 0, 1, 7, 8, 9, 16, 17) for d in (-8, -3, -1, 1, 3, 4, 8)]
        float_pairs = [(a, d) for a in (-7.5, -4.0, -0.25, -0.0, 0.0, 0.25, 4.0, 7.5, 1e-300) for d in (-4.0, -0.5, 0.5, 4.0)]
        return {
            "sum": [[hexes(v), float(sum(v)).hex()] for v in sums],
            "power_sum_db": [[hexes(v), ps.power_sum_db(v).hex()] for v in level_sums],
            "round": [[x.hex(), round(x)] for x in rounds],
            "percentile": percentiles,
            "median": medians,
            "floor_int": [[a, d, a // d, a % d] for a, d in int_pairs],
            "floor_float": [[a.hex(), d.hex(), (a // d).hex(), (a % d).hex()] for a, d in float_pairs],
        }

    def constants(self):
        ps = self.ps
        names = ("SILENCE_DB", "AUDIBLE_FLOOR_DB", "MASKED_BELOW_DB", "REFERENCE_PERCENTILE", "QUIET_BELOW_REFERENCE_DB",
                 "SOLO_SHARE", "HIGHS_ONLY_SHARE", "MIN_PASSAGE_BARS", "BUILD_RISE_DB", "BUILD_BRIGHT_RISE_DB",
                 "BUILD_DIP_DB", "BUILD_STEM_RISE_DB", "BUILD_MAX_BARS", "FILL_PHRASE_BARS", "FILL_SPIKE_RATIO",
                 "FILL_LOOKBACK_BARS", "MIN_GROOVE_BARS", "ENTRY_REST_BARS", "ENTRY_CONFIRM_BARS",
                 "GAP_BELOW_REFERENCE_DB", "GAP_MAX_BEATS", "GAP_PATTERN_BARS", "HATS_PRESENT_DB", "HATS_MIN_BARS",
                 "FLOOR", "TOPS", "BEATS_PER_BAR", "ORDER")
        result = {}
        for name in names:
            value = getattr(ps, name)
            if isinstance(value, float):
                value = value.hex()
            elif isinstance(value, tuple):
                value = list(value)
            result[name] = value
        return result


def write(path, header, constants, numeric, cases):
    lines = ["{"]
    for key, value in header.items():
        lines.append(" %s: %s," % (json.dumps(key), json.dumps(value)))
    lines.append(' "constants": %s,' % json.dumps(constants, separators=(",", ":")))
    lines.append(' "numeric": {')
    items = list(numeric.items())
    for i, (key, value) in enumerate(items):
        lines.append("  %s: %s%s" % (json.dumps(key), json.dumps(value, separators=(",", ":")),
                                     "," if i + 1 < len(items) else ""))
    lines.append(" },")
    lines.append(' "cases": [')
    for i, case in enumerate(cases):
        lines.append("  %s%s" % (json.dumps(case, separators=(",", ":")), "," if i + 1 < len(cases) else ""))
    lines.append(" ]")
    lines.append("}")
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--tools-dir", required=True, type=Path, help="a3-stemdeck/tools, where passages.py is")
    parser.add_argument("--commit", default="", help="a3-stemdeck commit the tools are from (recorded, not checked)")
    parser.add_argument("--out", type=Path, default=Path(__file__).resolve().parent / "passages.json")
    args = parser.parse_args()

    sys.dont_write_bytecode = True       # the tools directory is someone else's checkout
    sys.path.insert(0, str(args.tools_dir.resolve()))
    import passages as ps

    generator = Generator(ps)
    cases = generator.hand_cases() + generator.edge_cases() + generator.fuzz_cases(40)
    header = {"generator": "generate_passages.py", "generator_version": GENERATOR_VERSION,
              "python": "%d.%d.%d" % sys.version_info[:3], "a3stemdeck_commit": args.commit}
    write(args.out, header, generator.constants(), generator.numeric(),
          [generator.describe(name, bars) for name, bars in cases])
    print("%s: %d cases" % (args.out, len(cases)))


if __name__ == "__main__":
    main()

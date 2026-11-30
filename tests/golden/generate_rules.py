# SPDX-FileCopyrightText: 2026 Raphael Eismann
# SPDX-License-Identifier: GPL-3.0-or-later
"""Golden fixtures for the event rules (src/EventRules/Rules): StemDeck's
prepare_events.py (RULES_V1/V2/V3, their decisions, the sound rules and
prepare_set) run on synthetic Bars, written to rules.json (the tests' cases, the
tables, prepare_set) and rules_fuzz.json (seeded random tracks).

    python3 generate_rules.py --tools-dir <a3-stemdeck>/tools [--commit <sha>] [--out rules.json]

Python 3 standard library only. Deterministic: the same Python gives the same
bytes. Every double (levels, beats, bars, bpm, lengths) is float.hex(); seeds
are the Python's decimal strings."""

import argparse
import json
import random
import sys
from pathlib import Path

GENERATOR_VERSION = 2

FULL, QUIET, SILENT = -15.0, -28.0, -90.0
TRACK_BARS = 48
V3_BARS = 64
BPMS = (120.0, 60.0, 98.0, 138.0, 174.0)


def hexes(values):
    return [float(v).hex() for v in values]


def per_bar(*parts):
    result = []
    for value, count in parts:
        result.extend([value] * count)
    return result


def full(count=V3_BARS, value=FULL):
    return per_bar((value, count))


def steady(value=FULL, count=TRACK_BARS):
    return per_bar((value, count))


class Generator:
    def __init__(self, ps, pe):
        self.ps = ps
        self.pe = pe

    # --- Bars as test_prepare_events.py builds them ---------------------------------------------

    def make_bars(self, drums, bass, other, vocal, flux=None):
        levels = [list(drums), list(bass), list(other), list(vocal)]
        bright = [[value - 20.0 for value in stem] for stem in levels]
        return self.ps.Bars(levels, bright, flux or [1.0] * len(drums))

    def with_beats(self, bars, silent_beats=None):
        bars.beat_level = [[value for value in stem for _ in range(4)] for stem in bars.level]
        for stem, beats in (silent_beats or {}).items():
            for beat in beats:
                bars.beat_level[stem][beat] = SILENT
        return bars

    def music_for(self, *parts):
        return self.make_bars(full(), full(), per_bar(*parts), full())

    def floor_hats(self, start, end, hats=True):
        bars = self.make_bars(full(), full(value=FULL - 6), full(value=FULL - 6), full(value=FULL - 6))
        inside_bright = -32.0 if hats else -55.0
        bars.level[0] = [-30.0 if start <= b < end else FULL for b in range(V3_BARS)]
        bars.bright[0] = [inside_bright if start <= b < end else FULL - 20 for b in range(V3_BARS)]
        return bars

    def highs_bars(self, floor_bars="hhhh"):
        pattern = "k" * 8 + floor_bars + "k" * (TRACK_BARS - 8 - len(floor_bars))
        bars = self.make_bars(steady(), steady(FULL - 6), steady(FULL - 6), steady(FULL - 6))
        bars.level[0] = [-30.0 if c == "h" else FULL for c in pattern]
        bars.bright[0] = [-32.0 if c == "h" else FULL - 20 for c in pattern]
        return bars

    # --- the scenarios: Bars, length, tempo, and the passages/gaps a test hands the decision ----

    def hand_scenarios(self):
        P = self.ps.Passage
        mb, wb = self.make_bars, self.with_beats
        out = []

        def add(name, bars, length, bpm=120.0, found=None, gaps=None):
            out.append({"name": name, "bars": bars, "length": length, "bpm": bpm, "found": found, "gaps": gaps})

        v2 = TRACK_BARS * 4.0
        full_mix48 = mb(steady(), steady(), steady(), steady())
        add("v2_vocal_solo", full_mix48, v2, found=[P("solo", 8, 16, 3)])
        add("v2_long_solo", full_mix48, v2, found=[P("solo", 8, 24, 2)])
        add("v2_floor_solo", full_mix48, v2, found=[P("solo", 8, 16, 0)])
        add("v2_tops_solo", full_mix48, v2, found=[P("solo", 8, 16, 1)])
        add("v2_break_strongest", mb(steady(), steady(FULL - 6), steady(FULL), steady(FULL - 6)), v2,
            found=[P("break", 8, 24, None)])
        add("v2_break_tops", mb(steady(), steady(FULL), steady(FULL - 6), steady(FULL - 6)), v2,
            found=[P("break", 8, 24, None)])
        add("v2_break_silent_movers", mb(steady(), steady(SILENT), steady(SILENT), steady(SILENT)), v2,
            found=[P("break", 8, 24, None)])
        other = per_bar((QUIET, 8)) + [QUIET + 2.0 * i for i in range(1, 7)] + per_bar((FULL, 34))
        add("v2_build_rises", mb(steady(), steady(), other, steady(QUIET)), v2, found=[P("build", 8, 14, 2)])
        other = per_bar((QUIET, 8)) + [QUIET + 2.0 * i for i in range(1, 9)] + per_bar((FULL, 32))
        add("v2_build_in_a_solo", mb(steady(), steady(), other, steady(QUIET)), v2,
            found=[P("solo", 9, 24, 2), P("build", 9, 16, 2)])
        drums = per_bar((QUIET, 8)) + [QUIET + 3.0 * i for i in range(1, 9)] + per_bar((FULL, 32))
        add("v2_build_of_the_drums", mb(drums, steady(), steady(QUIET), steady(QUIET)), v2,
            found=[P("build", 8, 16, 0)])
        fill_bars = mb(steady(), steady(FULL - 9), steady(FULL - 6), steady(FULL))
        add("v2_fill_loudest", fill_bars, v2, found=[P("fill", 15, 16, None)])
        add("v2_fill_tops", mb(steady(), steady(FULL), steady(FULL - 6), steady(FULL - 9)), v2,
            found=[P("fill", 15, 16, None)])
        add("v2_fill_next_loudest", fill_bars, v2, found=[P("solo", 12, 20, 3), P("fill", 15, 16, None)])
        add("v2_return", full_mix48, v2, found=[P("break", 8, 24, None), P("return", 14, 15, 0)])
        add("v2_directions", full_mix48, v2, found=[P("solo", 8, 16, 3), P("solo", 24, 32, 2), P("solo", 36, 44, 3)])
        add("v2_one_orbit", full_mix48, v2, found=[P("break", 8, 24, None), P("solo", 10, 18, 3)])
        other = per_bar((QUIET, 16)) + [QUIET + 2.0 * i for i in range(1, 9)] + per_bar((FULL, 24))
        add("v2_build_after_break", mb(steady(), steady(FULL), other, steady(QUIET)), v2,
            found=[P("break", 8, 24, None), P("build", 16, 24, 2)])
        add("v2_outside", full_mix48, v2, found=[P("solo", 44, 52, 3), P("fill", 47, 48, None)])
        add("v2_valid", full_mix48, v2, found=[P("solo", 8, 24, 3), P("fill", 31, 32, None), P("build", 34, 40, 2)])
        for script in ("hhhh", "kkkk", "hhkh", "hhhhhh", "hhh"):
            add("highs_" + script, self.highs_bars(script), v2, found=[P("highs", 8, 12, 0)])
        bars = self.highs_bars("hhhhhhhh")
        bars.level[0][15] = -10.0
        add("highs_fill_and_floor_build", bars, v2, found=[P("fill", 15, 16, None), P("build", 9, 16, 0)])
        add("v2_sound_rule", mb(steady(), steady(), steady(), per_bar((FULL, 11), (SILENT, 37))), v2,
            found=[P("solo", 8, 16, 3)])

        drop = per_bar((FULL, 8), (SILENT, 8), (FULL, 8), (SILENT, 16), (FULL, 8))
        rising = per_bar((QUIET, 24)) + [QUIET + 2.0 * i for i in range(1, 9)] + per_bar((FULL, 16))
        fills = [1.0] * TRACK_BARS
        for bar in (7, 23, 31, 47):
            fills[bar] = 4.0
        for name, bars in (("steady", mb(steady(), steady(), steady(), steady())),
                           ("vocal_over_breaks", mb(drop, drop, drop, steady())),
                           ("both_over_breaks", mb(drop, drop, steady(), steady(FULL - 3))),
                           ("silent_upper", mb(drop, drop, steady(SILENT), steady(SILENT))),
                           ("build", mb(drop, drop, rising, steady(QUIET))),
                           ("fills", mb(steady(), steady(), steady(), steady(FULL - 3), flux=fills)),
                           ("everything", mb(drop, drop, rising, steady(), flux=fills))):
            for bpm in BPMS:
                add("content_%s_%g" % (name, bpm), bars, v2, bpm)

        v3 = V3_BARS * 4.0
        groove = P("groove", 0, V3_BARS, None)
        full_mix = mb(full(), full(), full(), full())
        add("v3_groove", full_mix, v3, found=[groove])
        add("v3_music_without_groove", mb(full(), full(), per_bar((SILENT, 16), (FULL, 16), (SILENT, 32)), full()), v3,
            found=[])
        add("v3_music_leads_return", mb(full(), full(), per_bar((FULL, 16), (SILENT, 24), (FULL, 24)), full()), v3,
            found=[groove])
        add("v3_odd_return", full_mix, v3, found=[groove, P("return", 17, 18, 0)])
        for tops, vocals in ((FULL, FULL), (SILENT, FULL)):
            add("v3_no_cross_%g" % tops, mb(full(), full(value=tops), full(), full(value=vocals)), v3, found=[groove])
        music = per_bar((FULL, 10), (SILENT, 2), (FULL, 52))
        add("v3_bridged", mb(full(), full(), music, full()), v3, found=[groove])
        add("v3_break_short_rest", mb(per_bar((FULL, 8), (SILENT, 16), (FULL, 40)), full(value=FULL - 6),
                                      per_bar((FULL, 12), (SILENT, 2), (FULL, 50)), full(value=FULL - 6)), v3,
            found=[P("break", 8, 24, None)])
        add("v3_dropout", full_mix, v3, found=[groove, P("dropout", 21, 22, None)])
        add("v3_pings_few", full_mix, v3,
            found=[groove] + [P("dropout", bar, bar + 1, None) for bar in (5, 13, 21, 29, 37, 45, 53)])
        for name, parts in (("lap", ((SILENT, 16), (FULL, 32), (SILENT, 16))),
                            ("rest2", ((SILENT, 16), (FULL, 12), (SILENT, 2), (FULL, 18), (SILENT, 16))),
                            ("rest3", ((SILENT, 16), (FULL, 12), (SILENT, 3), (FULL, 17), (SILENT, 16))),
                            ("short", ((SILENT, 16), (FULL, 3), (SILENT, 45))),
                            ("entry", ((SILENT, 16), (FULL, 48))),
                            ("first_beat", ((SILENT, 1), (FULL, 63)))):
            vocal = per_bar(*parts)
            bars = mb(full(), full(), full(), vocal)
            add("v3_vocals_" + name, bars, v3, found=[groove] + self.ps.find_entries(bars))
        add("v3_no_lead_onto_return", mb(per_bar((FULL, 8), (SILENT, 7), (FULL, 49)), full(), full(),
                                         per_bar((SILENT, 16), (FULL, 48))), v3,
            found=[P("break", 8, 15, None), P("return", 15, 16, 0), P("groove", 15, 64, None)])
        floor = per_bar((FULL, 8), (SILENT, 8), (FULL, 48))
        returned = [P("break", 8, 16, None), P("return", 16, 17, 0), P("groove", 16, 64, None)]
        add("v3_carry_across_return", mb(floor, full(), full(value=FULL - 6), full(value=SILENT)), v3, found=returned)
        add("v3_carry_after_break", mb(floor, full(value=FULL - 3), full(), full(value=SILENT)), v3, found=returned)
        add("v3_vocal_in_break", mb(per_bar((FULL, 8), (SILENT, 16), (FULL, 40)), full(), full(),
                                    per_bar((SILENT, 12), (FULL - 6, 52))), v3,
            found=[P("break", 8, 24, None), P("entry", 12, 64, 3)])
        add("v3_vocal_shot", mb(full(), full(), full(), per_bar((SILENT, 16), (FULL, 2), (SILENT, 46))), v3,
            found=[groove, P("entry", 16, 18, 3)])
        add("v3_turn_without_vocal", mb(full(), full(), full(), full(value=SILENT)), v3,
            found=[groove, P("dropout", 13, 14, None)])
        add("v3_shot_near_ping", mb(full(), full(), full(), per_bar((SILENT, 16), (FULL, 2), (SILENT, 3), (FULL, 2),
                                                                    (SILENT, 41))), v3,
            found=[groove, P("entry", 16, 18, 3), P("entry", 21, 23, 3)])
        add("v3_vocal_at_dropout", mb(full(), full(), full(), per_bar((SILENT, 20), (FULL, 44))), v3,
            found=[groove, P("dropout", 20, 22, None), P("entry", 20, 64, 3)])
        add("v3_break_together", mb(per_bar((FULL, 8), (SILENT, 16), (FULL, 40)), full(value=FULL - 3), full(),
                                    full(value=FULL - 6)), v3, found=[P("break", 8, 24, None)])
        bars = mb(per_bar((FULL, 8), (-30.0, 16), (FULL, 40)), full(), full(), full())
        bars.bright[0] = [-32.0 if 8 <= b < 24 else FULL - 20 for b in range(V3_BARS)]
        add("v3_three_orbits", bars, v3, found=[P("break", 8, 24, None), P("highs", 8, 24, 0), P("entry", 8, 24, 3)])
        add("v3_not_four_orbits", bars, v3, found=[P("break", 8, 24, None), P("highs", 8, 24, 0),
                                                   P("entry", 8, 24, 3), P("solo", 8, 24, 1)])
        add("v3_nothing_on_return", mb(floor, full(), full(), per_bar((SILENT, 16), (FULL, 48))), v3,
            found=returned + [P("dropout", 15, 16, None), P("entry", 16, 64, 3)])
        other = per_bar((QUIET, 8)) + [QUIET + 2.0 * i for i in range(1, 7)] + per_bar((FULL, 50))
        add("v3_build", mb(full(), full(), other, full(value=QUIET)), v3, found=[P("build", 8, 14, 2)])
        # Phrases counted from the grid's one when a passage starts off it (floor modulo of a negative).
        add("v3_groove_from_bar_32", full_mix, v3, found=[P("groove", 32, 64, None)])
        add("v3_groove_from_bar_13", full_mix, v3, found=[P("groove", 13, 64, None)])
        add("v3_entry_off_the_phrase", mb(full(), full(), full(), per_bar((SILENT, 13), (FULL, 51))), v3,
            found=[P("entry", 13, 64, 3)])
        add("v3_density", mb(full(), full(), full(), per_bar((SILENT, 4), (FULL, 60))), v3,
            found=[groove, P("entry", 4, 64, 3)] + [P("dropout", bar, bar + 1, None) for bar in range(3, 64, 4)])

        gap_bars = wb(mb(full(), full(), full(), full()))
        for name, gaps in (("short", [(41, 43)]), ("three", [(41, 44)]), ("four", [(41, 45)]),
                           ("groups", [(41, 43), (49, 51), (61, 63)]), ("fill", [(b, b + 1) for b in range(161, 192, 2)]),
                           ("floor", [(41, 43), (101, 105)]), ("phrase_end", [(61, 63)]), ("none", [])):
            add("gap_" + name, gap_bars, v3, found=[groove], gaps=gaps)
        shot = wb(mb(full(), full(), full(), per_bar((SILENT, 9), (FULL, 3), (SILENT, V3_BARS - 12))))
        add("gap_vocal_shot", shot, v3, found=[groove], gaps=[(41, 43)])
        add("gap_silent_stems", wb(mb(full(), full(), full(), full()), {1: range(40, 44), 3: range(40, 44)}), v3,
            found=[groove], gaps=[(41, 43)])

        for name, start, end, hats in (("long", 8, 20, True), ("last_lap", 8, 23, True), ("full_band", 8, 23, False),
                                       ("short", 8, 15, True)):
            add("hats_floor_" + name, self.floor_hats(start, end, hats), v3, found=[P("highs", start, end, 0)])
        floor = per_bar((SILENT, 15), (FULL, V3_BARS - 15))
        bars = mb(floor, full(value=-31.0), full(value=-22.0), full(value=-38.0))
        add("hats_tops", bars, v3, 138.0, found=self.ps.find_all_passages(bars))
        bars = mb(floor, full(value=-31.0), full(value=-22.0), full(value=-24.0))
        add("hats_tops_one_other", bars, v3, 138.0, found=self.ps.find_all_passages(bars))
        tops = per_bar((-31.0, 11), (SILENT, V3_BARS - 11))
        add("hats_tops_follow_the_stem", mb(floor, tops, full(value=-22.0), full(value=-38.0)), v3, 138.0,
            found=[P("hats", 0, 15, 1)])

        for name, bars in (("tail", self.music_for((FULL, 11), (SILENT, 53))),
                           ("rest2", self.music_for((FULL, 12), (SILENT, 2), (FULL, 50))),
                           ("rest2_late", self.music_for((FULL, 15), (SILENT, 2), (FULL, 47))),
                           ("rest3", self.music_for((FULL, 12), (SILENT, 3), (FULL, 49))),
                           ("end_silent", self.music_for((FULL, 62), (SILENT, 2))),
                           ("lead", self.music_for((SILENT, 16), (FULL, 48))),
                           ("beats_lead", wb(self.music_for((FULL, 64)), {2: range(0, 61)})),
                           ("beats_rest9", wb(self.music_for((FULL, 64)), {2: range(80, 89)})),
                           ("beats_rest8", wb(self.music_for((FULL, 64)), {2: range(80, 88)})),
                           ("fading", self.music_for((FULL, 63), (SILENT, 1)))):
            add("sound_" + name, bars, v3)
        return out

    def fuzz_scenarios(self, count):
        """Markov levels around the rules' thresholds, random tempo, length and passages."""
        P, ps = self.ps.Passage, self.ps
        rng = random.Random(1404)
        states = (FULL, QUIET, SILENT, -50.0, -8.0, -45.0, -31.0, -22.0, -38.0, -55.0)
        kinds = ("break", "solo", "highs", "hats", "build", "fill", "return", "groove", "dropout", "entry")
        out = []
        for index in range(count):
            bars_count = rng.randint(8, 64)
            level = []
            for stem in range(4):
                state = rng.choice(states)
                values = []
                for _ in range(bars_count):
                    if rng.random() < 0.15:
                        state = rng.choice(states)
                    values.append(state if rng.random() < 0.5 else state + rng.randint(-300, 300) / 100)
                level.append(values)
            bright = []
            for stem in range(4):
                offset = rng.choice((1.0, 3.0, 8.0, 20.0, 35.0))
                bright.append([v - offset - rng.randint(0, 200) / 100 for v in level[stem]])
            flux = [1.0 + rng.randint(-50, 50) / 100 for _ in range(bars_count)]
            for bar in range(7, bars_count, 8):
                if rng.random() < 0.5:
                    flux[bar] = rng.choice((1.5, 2.25, 3.0, 4.0))
            bars = ps.Bars(level, bright, flux)
            gaps = None
            if index % 2 == 0:
                beats = []
                for stem in range(4):
                    beats.append([level[stem][x // 4] + rng.randint(-100, 100) / 100 for x in range(bars_count * 4)])
                for _ in range(rng.randint(1, 8)):
                    at = rng.randint(0, bars_count * 4 - 1)
                    for x in range(at, min(at + rng.randint(1, 5), bars_count * 4)):
                        beats[rng.choice((0, 0, 1, 3))][x] = rng.choice((SILENT, beats[0][x] - 16.0))
                bars.beat_level = beats
                gaps = []
                for _ in range(rng.randint(0, 6)):
                    start = rng.randint(0, bars_count * 4 - 5)
                    gaps.append((start, start + rng.randint(1, 4)))
                gaps.sort()
            bpm = rng.choice((60.0, 84.0, 98.0, 110.0, 120.0, 128.0, 138.0, 140.0, 170.0, 174.0,
                              round(rng.uniform(60.0, 180.0), 3)))
            length = bars_count * 4.0 - rng.choice((0.0, 0.0, 0.0, 0.5, 1.0, 3.0, 7.25, -8.0))
            found = []
            for _ in range(rng.randint(0, 8)):
                kind = rng.choice(kinds)
                start = rng.randint(1, bars_count - 1)
                end = min(bars_count, start + rng.randint(1, 20))
                stem = {"solo": rng.randint(0, 3), "build": rng.randint(0, 3), "highs": 0, "hats": 1,
                        "entry": rng.randint(1, 3), "return": 0}.get(kind)
                found.append(P(kind, start, end, stem))
            out.append({"name": "fuzz_%03d" % index, "bars": bars, "length": length, "bpm": bpm, "found": found,
                        "gaps": gaps})
        return out

    # --- what the Python says about a scenario -------------------------------------------------

    def event(self, e, seed=False):
        result = [e["stem"], float(e["beat"]).hex(), e["shape"], float(e["bars"]).hex(), e["reversed"]]
        if seed:
            result.append(e["seed"])
        return result

    def events(self, events, seed=False):
        return [self.event(e, seed) for e in events]

    def probes(self, bars, rng):
        """Random events through both sound rules and fit_to_sound."""
        pe = self.pe
        result = []
        for _ in range(24):
            shape = rng.choice(("orbit", "ping", "rise", "scat"))
            length = rng.choice((0.5, 1, 2, 4, 8)) if shape != "orbit" else rng.choice((2, 4, 8))
            beat = rng.randint(-2, bars.count * 4 + 2) + rng.choice((0.0, 0.0, 0.5))
            e = pe._event(rng.randint(0, 3), beat, shape, length, False)
            strict = pe.fit_to_sound(e, bars)
            bridged = pe.fit_to_sound(e, bars, pe.sounds_through_bridged)
            result.append([e["stem"], float(e["beat"]).hex(), shape, float(length).hex(),
                           pe.sounds_through(bars, e), pe.sounds_through_bridged(bars, e),
                           None if strict is None else float(strict["bars"]).hex(),
                           None if bridged is None else float(bridged["bars"]).hex()])
        return result

    def bars_of(self, bars):
        return {"level": [hexes(stem) for stem in bars.level],
                "bright": [hexes(stem) for stem in bars.bright],
                "flux": hexes(bars.flux),
                "beat_level": None if bars.beat_level is None else [hexes(stem) for stem in bars.beat_level]}

    def describe(self, scenario, track, rng):
        """`track`: the index of the scenario's Bars in the file's "tracks" (several scenarios share one)."""
        ps, pe = self.ps, self.pe
        bars, length, bpm = scenario["bars"], scenario["length"], scenario["bpm"]
        case = {"name": scenario["name"], "track": track, "length": float(length).hex(), "bpm": float(bpm).hex()}
        case["rules_v1"] = self.events(pe.RULES_V1(length, bars, bpm))
        case["rules_v2"] = self.events(pe.RULES_V2(length, bars, bpm))
        case["rules_v3"] = self.events(pe.RULES_V3(length, bars, bpm))
        if scenario["found"] is not None:
            found, gaps = scenario["found"], [ps.Gap(*g) for g in scenario["gaps"] or ()]
            case["found"] = [[p.kind, p.start, p.end, p.stem] for p in found]
            case["given_gaps"] = [[g.start, g.end] for g in gaps]
            case["from_passages"] = self.events(pe.events_from_passages(found, bars, length, bpm))
            case["from_roles"] = self.events(pe.events_from_roles(found, bars, length, bpm, gaps))
        case["stretches"] = [[list(s) for s in pe.sound_stretches(bars, stem)] for stem in range(4)]
        case["probes"] = self.probes(bars, rng)
        case["mean_levels"] = self.mean_levels(bars, rng)
        return case

    def mean_levels(self, bars, rng):
        """_mean_level (a compensated sum of powers) over random bar windows, some past either end."""
        result = []
        for _ in range(12):
            start = rng.randint(-2, bars.count)
            end = rng.randint(start - 1, bars.count + 2)
            stem = rng.randint(0, 3)
            result.append([stem, start, end, self.pe._mean_level(bars, stem, start, end).hex()])
        return result

    def alternations(self, count):
        """_alternate_per_stem on random shot lists whose laps start at, near or off where the last ended."""
        pe = self.pe
        rng = random.Random(1407)
        result = []
        for _ in range(count):
            events, ends = [], {}
            for _ in range(rng.randint(2, 10)):
                stem = rng.randint(0, 3)
                beat = ends.get(stem, rng.randint(0, 8)) + rng.choice((-1.0, -0.5, 0.0, 0.5, 1.0, 1.5, 2.0, 8.0))
                bars = rng.choice((0.5, 1, 2, 4, 8))
                shape = rng.choice(("orbit", "orbit", "orbit", "scat", "ping"))
                event = pe._event(stem, max(0.0, beat), shape, bars, rng.random() < 0.5)
                ends[stem] = event["beat"] + 4 * bars
                events.append(event)
            before = self.events(events)
            pe._alternate_per_stem(events)
            result.append([before, [e["reversed"] for e in events]])
        return result

    # --- prepare_set: seeds, the hand events' slots, the cap -----------------------------------

    def prepared(self, scenarios):
        pe = self.pe
        rng = random.Random(1405)
        names = ("Song", "A Song", "B Song", "Café – Ünïcode", "pipe|in name", "track - 1 - drums")
        result = []
        picked = [s for s in scenarios if s["name"].endswith("_120") or s["name"] in ("v3_groove", "gap_short")]
        picked += [s for s in scenarios if s["name"].startswith("fuzz_")][:30]
        for number, scenario in enumerate(picked):
            hand = []
            if number % 3 == 1:
                for _ in range(rng.randint(1, 12)):
                    hand.append({"stem": rng.randint(0, 3),
                                 "beat": float(rng.randint(0, int(scenario["length"])) + rng.choice((0.0, 0.5, 1.0)))})
            result.append((scenario, names[number % len(names)], hand, scenario["bpm"], scenario["name"]))
        # The cap: hand events on the floor (the rules leave it alone) leave 512 - n slots.
        long_set = scenarios[0]
        for count in (505, 511, 512, 513):
            hand = [{"stem": 0, "beat": float(2 * i)} for i in range(count)]
            result.append((dict(long_set, length=4096.0), "Cap", hand, 120.0, "cap_%d" % count))
        result.append((long_set, "Song", [], 0.0, "no_grid"))
        result.append((long_set, "Song", [], -120.0, "negative_grid"))
        cases = []
        for scenario, name, hand, bpm, label in result:
            grid = pe.Grid(bpm, 0.0)
            first = Path("/library") / (name + ".wav")
            case = {"name": label, "seed_name": name, "bpm": float(bpm).hex(),
                    "length": float(scenario["length"]).hex(), "scenario": scenario["name"],
                    "hand": [[h["stem"], float(h["beat"]).hex()] for h in hand]}
            for rules, key in ((pe.RULES_V1, "v1"), (pe.RULES_V2, "v2"), (pe.RULES_V3, "v3")):
                events = pe.prepare_set(first, grid, scenario["length"], rules, [dict(h) for h in hand],
                                        scenario["bars"])
                case[key] = self.events(events, seed=True)
            cases.append(case)
        seeds = [[name, index, pe._seed(name, index)] for name in names for index in (0, 1, 2, 511, 4095)]
        return cases, seeds

    # --- tables --------------------------------------------------------------------------------

    def tables(self):
        pe = self.pe
        bpms = [30 + 0.25 * i for i in range(841)] + [84.85, 84.852813742385706, 169.70562748477141, 127.2792206135786]
        return {
            "laps": [[float(b).hex(), pe.cruise_lap(b), pe.energetic_lap(b), pe.slow_lap(b),
                      float(pe.lap_seconds(4, b)).hex()] for b in bpms],
            "lap_plan": [[float(n).hex(), lap, pe.lap_plan(n, lap)]
                         for n in [0.25 * i for i in range(161)] for lap in (2, 4, 8)],
        }

    def constants(self):
        pe = self.pe
        names = ("MAX_EVENTS", "MIN_GAP_BEATS", "PHRASE_BARS", "ORBIT_BARS", "PING_BARS", "FLOOR_STEM", "MOVING_STEMS",
                 "PING_BEAT_IN_BAR", "ORBIT_LAPS", "LAP_SECONDS_TARGET", "SLOW_LAP_SECONDS", "RISE_MAX_BARS",
                 "SOUND_TOLERANCE_BARS", "SOUND_TOLERANCE_SHARE", "END_GUARD_BARS", "SHORTEST_BARS", "PRIORITY",
                 "SOUND_BRIDGE_BARS", "ENTRY_LEAD_BEATS", "TOPS", "MUSIC", "VOCALS", "ROLE_PHRASE_BARS", "ACCENT_BARS",
                 "TOPS_TURN_EVERY_PHRASES", "VOCAL_ENTRY_BARS", "CARRIED", "CARRY_MIN_BARS", "OWNING_KINDS",
                 "VOCAL_SCAT_EVERY_PHRASES", "BREAK_SCAT_BARS", "BREAK_SCAT_EVERY_BARS", "BREAK_SCAT_STEMS",
                 "PING_SPACING_BARS", "PHRASE_OFFSET_BARS", "MAX_ORBITS_AT_ONCE", "DENSITY_WINDOW_SECONDS",
                 "DENSITY_MAX_PER_WINDOW", "CHAIN_TOLERANCE_BEATS", "ACCENT_STEMS", "PING_STEMS", "GAP_ACCENT_LENGTHS",
                 "GAP_OVERRUN_BEATS", "GAP_VOCAL_DELAY_BEATS", "GAP_VOCAL_BARS", "GAP_GROUP_EVERY_BARS",
                 "ROLE_PRIORITY", "GAP_KINDS", "BAR_LENGTHS", "BEATS_PER_BAR", "STEMS")

        def plain(value):
            if isinstance(value, float):
                return value.hex()
            if isinstance(value, (tuple, list)):
                return [plain(v) for v in value]
            if isinstance(value, dict):
                return [[str(k), plain(v)] for k, v in value.items()]
            return value
        return {name: plain(getattr(pe, name)) for name in names}


def write(path, header, sections):
    """One case per line, so a diff shows which case changed."""
    lines = ["{"]
    for key, value in header.items():
        lines.append(" %s: %s," % (json.dumps(key), json.dumps(value)))
    items = list(sections.items())
    for i, (key, value) in enumerate(items):
        last = i + 1 == len(items)
        if isinstance(value, list):
            lines.append(" %s: [" % json.dumps(key))
            for j, entry in enumerate(value):
                lines.append("  %s%s" % (json.dumps(entry, separators=(",", ":"), ensure_ascii=False),
                                         "," if j + 1 < len(value) else ""))
            lines.append(" ]%s" % ("" if last else ","))
        else:
            lines.append(" %s: %s%s" % (json.dumps(key), json.dumps(value, separators=(",", ":"), ensure_ascii=False),
                                        "" if last else ","))
    lines.append("}")
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--tools-dir", required=True, type=Path, help="a3-stemdeck/tools, where prepare_events.py is")
    parser.add_argument("--commit", default="", help="a3-stemdeck commit the tools are from (recorded, not checked)")
    parser.add_argument("--out", type=Path, default=Path(__file__).resolve().parent / "rules.json")
    args = parser.parse_args()

    sys.dont_write_bytecode = True       # the tools directory is someone else's checkout
    sys.path.insert(0, str(args.tools_dir.resolve()))
    import passages as ps
    import prepare_events as pe

    generator = Generator(ps, pe)
    hand, fuzz = generator.hand_scenarios(), generator.fuzz_scenarios(50)
    rng = random.Random(1406)
    header = {"generator": "generate_rules.py", "generator_version": GENERATOR_VERSION,
              "python": "%d.%d.%d" % sys.version_info[:3], "a3stemdeck_commit": args.commit}
    # Two files, each under 3 MB: the hand cases with the tables and prepare_set, and the random ones.
    for out, scenarios in ((args.out, hand), (args.out.with_name(args.out.stem + "_fuzz.json"), fuzz)):
        tracks, index = [], {}
        cases = []
        for scenario in scenarios:
            key = id(scenario["bars"])
            if key not in index:
                index[key] = len(tracks)
                tracks.append(generator.bars_of(scenario["bars"]))
            cases.append(generator.describe(scenario, index[key], rng))
        sections = {"tracks": tracks, "cases": cases}
        if scenarios is hand:
            prepared, seeds = generator.prepared(hand + fuzz)
            sections = dict({"constants": generator.constants(), "tables": generator.tables(), "seeds": seeds,
                             "alternations": generator.alternations(60), "prepared": prepared}, **sections)
        write(out, header, sections)
        print("%s: %d tracks, %d cases" % (out, len(tracks), len(cases)))


if __name__ == "__main__":
    main()

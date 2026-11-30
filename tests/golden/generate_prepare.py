# SPDX-FileCopyrightText: 2026 Raphael Eismann
# SPDX-License-Identifier: GPL-3.0-or-later
"""Golden fixtures for prepareevents (PrepareEvents.h) and stemevents::loadStrict:
StemDeck's prepare_events.py on its own files, written to prepare.json.

    python3 -I generate_prepare.py --tools-dir <a3-stemdeck>/tools [--commit <sha>]

prepare.json holds
  read_events   events files (as text) and read_events' verdict on each: what
                loadStrict must say
  library       whole runs of the tool (prepare_events.main) on one set in a
                scratch library: the set's length and grid, its stored analysis
                (the whole-dB windows, run-length coded), the events file before
                (text or none), the options, and after the run the tool's line, the
                events file (its events, or none) and whether the analysis file is
                there. No ffmpeg is needed or allowed: every content run reads the
                analysis stored here.

Python 3 standard library only. Deterministic: seeded random, no time stamps."""

import argparse
import contextlib
import io
import json
import random
import sys
import tempfile
from pathlib import Path

GENERATOR_VERSION = 1
NO_FFMPEG = "/nonexistent/ffmpeg"
SMALL_RATE = 100
STEM_NAMES = ("drums", "bass", "other", "vocals")


def wav_file(seconds, rate=SMALL_RATE):
    """test_prepare_events.wav_file: a mono 8-bit PCM file of silence."""
    import struct
    data_size = int(seconds * rate)
    fmt = struct.pack("<HHIIHH", 1, 1, rate, rate, 1, 8)
    header = (b"RIFF" + struct.pack("<I", 36 + data_size) + b"WAVE"
              + b"fmt " + struct.pack("<I", 16) + fmt + b"data" + struct.pack("<I", data_size))
    return header + bytes([128]) * data_size


def run_length(values):
    runs = []
    for value in values:
        if runs and runs[-1][0] == value:
            runs[-1][1] += 1
        else:
            runs.append([value, 1])
    return runs


def event(stem, beat, shape, bars, origin, seed="9", reversed_=False, active=True, **extra):
    e = {"stem": stem, "beat": beat, "shape": shape, "bars": bars, "reversed": reversed_,
         "seed": seed, "active": active, "origin": origin}
    e.update(extra)
    return e


def read_events_cases():
    good = event(2, 16.0, "scat", 1, "hand")
    cases = {
        "empty list": {"version": 1, "events": []},
        "one hand event": {"version": 1, "events": [good]},
        "a quarter bar": {"version": 1, "events": [dict(good, bars=0.25)]},
        "every speed": {"version": 1, "events": [dict(good, stem=s, speed=v)
                                                 for s, v in enumerate((0.25, 0.5, 2, 4))]
                        + [dict(good, beat=32.0, speed=1.0)]},
        "unknown fields kept": {"version": 1, "events": [dict(good, colour="red")], "future": 1},
        "beat as an int": {"version": 1, "events": [dict(good, beat=16)]},
        "beat negative": {"version": 1, "events": [dict(good, beat=-3.5)]},
        "seed of twenty digits": {"version": 1, "events": [dict(good, seed="18446744073709551615")]},
        "seed of 2^64": {"version": 1, "events": [dict(good, seed="18446744073709551616")]},
        "seed empty": {"version": 1, "events": [dict(good, seed="")]},
        "seed as a number": {"version": 1, "events": [dict(good, seed=9)]},
        "seed with a sign": {"version": 1, "events": [dict(good, seed="-9")]},
        "stem 4": {"version": 1, "events": [dict(good, stem=4)]},
        "stem -1": {"version": 1, "events": [dict(good, stem=-1)]},
        "stem 2.0": {"version": 1, "events": [dict(good, stem=2.0)]},
        "stem true": {"version": 1, "events": [dict(good, stem=True)]},
        "stem as text": {"version": 1, "events": [dict(good, stem="2")]},
        "beat as text": {"version": 1, "events": [dict(good, beat="16")]},
        "beat true": {"version": 1, "events": [dict(good, beat=True)]},
        "shape unknown": {"version": 1, "events": [dict(good, shape="spin")]},
        "shape as a number": {"version": 1, "events": [dict(good, shape=1)]},
        "origin unknown": {"version": 1, "events": [dict(good, origin="dj")]},
        "bars 3": {"version": 1, "events": [dict(good, bars=3)]},
        "bars 0": {"version": 1, "events": [dict(good, bars=0)]},
        "bars 16": {"version": 1, "events": [dict(good, bars=16)]},
        "bars as text": {"version": 1, "events": [dict(good, bars="1")]},
        "reversed as 0": {"version": 1, "events": [dict(good, reversed=0)]},
        "active as text": {"version": 1, "events": [dict(good, active="true")]},
        "speed 3": {"version": 1, "events": [dict(good, speed=3)]},
        "speed 0": {"version": 1, "events": [dict(good, speed=0)]},
        "speed -1": {"version": 1, "events": [dict(good, speed=-1)]},
        "speed as text": {"version": 1, "events": [dict(good, speed="x2")]},
        "speed true": {"version": 1, "events": [dict(good, speed=True)]},
        "speed null": {"version": 1, "events": [dict(good, speed=None)]},
        "speed 8": {"version": 1, "events": [dict(good, speed=8)]},
        "a field missing": {"version": 1, "events": [{k: v for k, v in good.items() if k != "active"}]},
        "an event that is a list": {"version": 1, "events": [[1, 2]]},
        "one bad among good": {"version": 1, "events": [good, dict(good, stem=1, shape="spin")]},
        "version 2": {"version": 2, "events": [], "future": True},
        "version 0": {"version": 0, "events": []},
        "version 1.0": {"version": 1.0, "events": []},
        "version true": {"version": True, "events": []},
        "version as text": {"version": "1", "events": []},
        "no version": {"events": []},
        "no events": {"version": 1},
        "events not a list": {"version": 1, "events": {}},
        "root a list": [],
    }
    texts = {name: json.dumps(document) for name, document in cases.items()}
    texts["not json"] = "{not json"
    texts["empty text"] = ""
    return texts


class Library:
    BPM = 120.0
    FIRST_BEAT = 0.5

    def __init__(self, pe, sa, root):
        self.pe, self.sa = pe, sa
        self.library = root / "stems"
        self.folder = self.library / "Artist" / "Album"
        self.folder.mkdir(parents=True)
        self.cache = root / "analysis.xml"

    def events_file(self):
        return self.folder / "Song - 1 - drums.a3events.json"

    def analysis_file(self):
        return self.folder / "Song - 1 - drums.a3analysis.json"

    def run(self, case):
        files = []
        for slot, stem in enumerate(STEM_NAMES):
            path = self.folder / f"Song - {slot + 1} - {stem}.wav"
            path.write_bytes(wav_file(case["seconds"]))
            files.append(path)
        key = self.pe.cache_key(files)
        bpm, first_beat = case["bpm"], case["first_beat"]
        grid = f' bpm="{bpm!r}" firstBeat="{first_beat!r}"' if bpm is not None else ""
        self.cache.write_text(f'<?xml version="1.0" encoding="UTF-8"?>\n<ANALYSIS>'
                              f'<SET key="{key if bpm is not None else "other"}" name="Song"{grid} version="2"/>'
                              f'</ANALYSIS>\n')
        if case["windows"] is not None:
            self.sa.write_analysis(self.analysis_file(), key, case["windows"])
        if case["before"] is not None:
            self.events_file().write_text(case["before"], encoding="utf-8")
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = self.pe.main([str(self.library), "--cache", str(self.cache), "--ffmpeg", NO_FFMPEG,
                                 "--rules", case["rules"], *case["args"]])
        after = self.events_file().read_text(encoding="utf-8") if self.events_file().exists() else None
        status, events = self.pe.read_events(self.events_file()) if after is not None else ("missing", [])
        return {"code": code, "lines": out.getvalue().splitlines(), "file": status,
                "unchanged": after == case["before"], "events": events,
                "analysis_file": self.analysis_file().exists()}


def windows_of(seconds, bpm, first_beat, level_of_beat):
    """TheToolOnContent.store_analysis by beat: `level_of_beat(stem, beat)` in 0.1 s windows; the
    bright band 20 dB under."""
    windows = []
    for stem in range(4):
        level = []
        for index in range(int(seconds / 0.1)):
            beat = ((index + 0.5) * 0.1 - first_beat) * bpm / 60.0
            level.append(int(level_of_beat(stem, int(beat // 1))) if beat >= 0 else -90)
        windows.append((level, [value - 20 for value in level]))
    return windows


def markov_content(rng, beats):
    """Per stem a run of states over bars, with beat dips in the floor: breaks, solos, gaps."""
    states = (-15, -15, -15, -28, -90, -50)
    per_stem = []
    for stem in range(4):
        bars, state = [], rng.choice(states)
        for _ in range(beats // 4 + 2):
            if rng.random() < 0.12:
                state = rng.choice(states)
            bars.append(state + rng.randint(-2, 2) if state > -90 else -90)
        per_stem.append(bars)
    dips = {rng.randrange(beats) for _ in range(6)}
    return lambda stem, beat: (-90 if stem == 0 and beat in dips else per_stem[stem][max(0, beat) // 4])


def library_cases():
    vocal_alone = lambda stem, beat: -15 if stem == 3 or not 32 <= beat < 64 else -90   # noqa: E731
    vocal_enters = lambda stem, beat: -15 if stem != 3 or beat >= 64 else -90           # noqa: E731
    gap_and_hats = lambda stem, beat: (-90 if beat < 48 or beat in (101, 102) else -15) if stem == 0 else -15  # noqa: E731
    flat = lambda stem, beat: -15                                                        # noqa: E731
    hand = event(1, 64.0, "scat", 2, "hand", seed="42", reversed_=True)
    hand_slow = event(2, 16.0, "ping", 0.25, "hand", seed="9", speed=0.5)
    on_floor = event(0, 64.0, "scat", 2, "hand", seed="43", reversed_=True)
    stale = event(3, 3.0, "ping", 1, "prepared", seed="7")
    file_of = lambda *events: json.dumps({"version": 1, "events": list(events)})        # noqa: E731

    rng = random.Random(20261130)
    cases = []

    def case(name, rules, content=None, seconds=400.0, bpm=120.0, first_beat=0.5, before=None, args=()):
        windows = windows_of(seconds, bpm or 120.0, first_beat, content) if content else None
        cases.append({"name": name, "rules": rules, "seconds": seconds, "bpm": bpm, "first_beat": first_beat,
                      "windows": windows, "before": before, "args": list(args)})

    case("v1 fresh", "v1")
    case("v1 short of one phrase", "v1", seconds=20.0)
    case("v2 the vocal alone", "v2", vocal_alone)
    case("v2 nothing to find", "v2", flat)
    case("v3 the vocal enters over the groove", "v3", vocal_enters)
    case("v3 a drum gap and hats alone", "v3", gap_and_hats)
    case("v3 hand events kept on replace", "v3", vocal_enters, before=file_of(hand, stale, on_floor, hand_slow),
         args=["--replace"])
    case("v1 hand events kept on replace", "v1", before=file_of(hand, stale, on_floor), args=["--replace"])
    case("v3 a file with events is kept", "v3", vocal_enters, before=file_of(stale))
    case("v2 a replace that leaves nothing", "v2", flat, before=file_of(stale), args=["--replace"])
    case("v3 a bad speed is damaged", "v3", vocal_enters, before=file_of(dict(hand, speed=3)), args=["--replace"])
    case("v3 a newer file", "v3", vocal_enters, before=json.dumps({"version": 2, "events": []}), args=["--replace"])
    case("v3 no grid", "v3", vocal_enters, bpm=None)
    case("v3 dry run", "v3", vocal_enters, args=["--dry-run"])
    case("v3 dry run replacing", "v3", vocal_enters, before=file_of(stale), args=["--dry-run", "--replace"])
    case("v1 the cap with 511 hand events", "v1",
         before=file_of(*[event(0, float(beat), "ping", 1, "hand", seed=str(beat)) for beat in range(511)]),
         args=["--replace"])
    for index in range(6):
        bpm = round(rng.uniform(70.0, 175.0), 2)
        first_beat = round(rng.uniform(-0.4, 2.0), 3)
        seconds = round(rng.uniform(60.0, 260.0), 1)
        beats = int((seconds - first_beat) * bpm / 60.0)
        for rules in ("v1", "v2", "v3"):
            before = None
            if index % 2:
                before = file_of(event(1, float(rng.randrange(beats)), "orbit", 2, "hand", seed="5"),
                                 event(3, float(rng.randrange(beats)), "scat", 0.5, "hand", seed="6", speed=2),
                                 stale)
            case(f"random {index} {rules}", rules, markov_content(random.Random(index), beats), seconds, bpm,
                 first_beat, before, ["--replace"] if before else [])
    return cases


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--tools-dir", required=True, type=Path)
    parser.add_argument("--commit", default="unknown")
    parser.add_argument("--out", default=Path(__file__).resolve().parent / "prepare.json", type=Path)
    args = parser.parse_args()

    sys.dont_write_bytecode = True
    sys.path.insert(0, str(args.tools_dir))
    import prepare_events as pe  # noqa: E402
    import stem_analysis as sa  # noqa: E402

    verdicts = []
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "x.a3events.json"
        for name, text in read_events_cases().items():
            path.write_text(text, encoding="utf-8")
            status, events = pe.read_events(path)
            verdicts.append({"name": name, "text": text, "status": status, "count": len(events)})

    runs = []
    for case in library_cases():
        with tempfile.TemporaryDirectory() as tmp:
            result = Library(pe, sa, Path(tmp)).run(case)
        windows = case.pop("windows")
        case["windows"] = None if windows is None else [[run_length(level), run_length(bright)]
                                                        for level, bright in windows]
        case["seconds"] = float(case["seconds"]).hex()
        case["bpm"] = None if case["bpm"] is None else float(case["bpm"]).hex()
        case["first_beat"] = float(case["first_beat"]).hex()
        runs.append({"case": case, "result": result})

    document = {
        "generator_version": GENERATOR_VERSION,
        "python": sys.version.split()[0],
        "a3stemdeck_commit": args.commit,
        "read_events": verdicts,
        "library": runs,
    }
    args.out.write_text(json.dumps(document, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Raphael Eismann
# SPDX-License-Identifier: GPL-3.0-or-later
"""Golden fixtures for stemlevels (StemLevels.h, StemLevelsFile.h): StemDeck's
stem_analysis.py and prepare_events.cache_key on synthetic input, written to
levels/.

    python3 generate_levels.py --tools-dir <a3-stemdeck>/tools [--commit <sha>] [--ffmpeg ffmpeg]

Writes:
  levels/levels.json      constants, cache keys of described files, the verdict of
                          read_analysis on every file in levels/files, and per
                          synthetic stem the raw astats text ffmpeg printed
  levels/files/*.json     cache files as write_analysis writes them (*.a3analysis.json),
                          what the C++ must write for the same windows (*.cpp.json:
                          the same document plus "source": "a3-analysis"), and damaged
                          or foreign ones
  levels/audio/*.wav      synthetic 24-bit stems (seeded noise, tones, a click), and
                          <set>.a3analysis.json: stem_analysis.analyse on them, key "golden"

Python 3 standard library plus the ffmpeg command line (the one stem_analysis
calls). Deterministic for one ffmpeg build: seeded random, no time stamps."""

import argparse
import json
import math
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

GENERATOR_VERSION = 1
CPP_SOURCE = "a3-analysis"


def write_wav(path, rate, channels, frames):
    """frames: a list of per-channel float tuples in [-1, 1), written as 24-bit PCM."""
    scale = 2 ** 23 - 1
    data = bytearray()
    for frame in frames:
        for value in frame:
            data += struct.pack("<i", int(round(max(-1.0, min(1.0, value)) * scale)))[:3]
    with wave.open(str(path), "wb") as out:
        out.setnchannels(channels)
        out.setsampwidth(3)
        out.setframerate(rate)
        out.writeframes(bytes(data))


def sine(frequency, rate, n, amplitude):
    return amplitude * math.sin(2 * math.pi * frequency * n / rate)


class Generator:
    def __init__(self, sa, pe, ffmpeg, out):
        self.sa, self.pe, self.ffmpeg, self.out = sa, pe, ffmpeg, out

    # --- the cache file -------------------------------------------------------

    def cpp_text(self, key, windows):
        """What the C++ writes: the Python's document with the source appended."""
        root = {"version": self.sa.ANALYSIS_VERSION, "key": key, "window": self.sa.WINDOW_SECONDS,
                "stems": [{"level": level, "bright": bright} for level, bright in windows],
                "source": CPP_SOURCE}
        return json.dumps(root, separators=(",", ":")) + "\n"

    def files(self):
        folder = self.out / "files"
        folder.mkdir(parents=True, exist_ok=True)
        rng = random.Random(1431)
        written = []

        def stored(name, key, windows):
            path = folder / f"{name}.a3analysis.json"
            self.sa.write_analysis(path, key, windows)
            (folder / f"{name}.cpp.json").write_text(self.cpp_text(key, windows), encoding="utf-8")
            written.append({"file": path.name, "key": key, "cpp": f"{name}.cpp.json",
                            "reads": self.sa.read_analysis(path, key) is not None,
                            "windows": [{"level": l, "bright": b} for l, b in windows]})

        stored("python-test", "k1", [([-20, -21], [-40, -41]), ([-30, -30], [-60, -61]), ([], []),
                                     ([-10, -90], [-30, -90])])
        stored("all-empty", "0", [([], [])] * 4)
        uneven = []
        for length in (37, 0, 12, 41):
            uneven.append(([rng.choice((-90, rng.randint(-89, 3))) for _ in range(length)],
                           [rng.choice((-90, rng.randint(-89, -1))) for _ in range(length)]))
        stored("uneven", "7f3a9c01e2d4b5a6", uneven)
        stored("wide-ints", "ffffffffffffffff", [([-2147483648, 2147483647, 0], [123456789, -1, -90]),
                                                ([], []), ([], []), ([5], [-5])])

        base = json.loads((folder / "python-test.a3analysis.json").read_text(encoding="utf-8"))

        def variant(name, root=None, text=None):
            path = folder / f"{name}.a3analysis.json"
            path.write_text(text if text is not None else json.dumps(root), encoding="utf-8")
            written.append({"file": path.name, "key": "k1", "cpp": None,
                            "reads": self.sa.read_analysis(path, "k1") is not None})

        def changed(**fields):
            root = json.loads(json.dumps(base))
            root.update(fields)
            return root

        # The Python test's cases, then edges of its reader that the C++ must judge alike.
        variant("version-0", changed(version=0))
        variant("version-2", changed(version=2))
        variant("version-string", changed(version="1"))
        variant("version-bool", changed(version=True))
        variant("version-float", changed(version=1.0))
        variant("not-json", text="{not json")
        variant("a-list", text="[]")
        variant("only-version", text='{"version": 1}')
        variant("level-string", changed(stems=[{"level": [1, "x"], "bright": [1, 2]}] * 4))
        variant("lengths-differ", changed(stems=[{"level": [1, 2], "bright": [1]}] * 4))
        variant("three-stems", changed(stems=[{"level": [], "bright": []}] * 3))
        variant("five-stems", changed(stems=[{"level": [], "bright": []}] * 5))
        variant("level-bool", changed(stems=[{"level": [True], "bright": [1]}] * 4))
        variant("level-float", changed(stems=[{"level": [1.0], "bright": [1]}] * 4))
        variant("stem-not-object", changed(stems=[[1], [2], [3], [4]]))
        variant("level-missing", changed(stems=[{"bright": []}] * 4))
        variant("window-0.05", changed(window=0.05))
        variant("window-string", changed(window="0.1"))
        variant("window-missing", text=json.dumps({k: v for k, v in base.items() if k != "window"}))
        variant("window-long-spelling", text=json.dumps(base).replace('"window": 0.1', '"window": 0.10000000000000001'))
        variant("other-key", changed(key="k2"))
        variant("key-number", changed(key=1))
        variant("unknown-field", changed(source="somewhere", extra=[1, 2]))
        variant("empty", text="")
        return written

    # --- the key --------------------------------------------------------------

    def keys(self):
        """prepare_events.cache_key of files with set names, sizes and times."""
        cases = [
            [("A - 1 - low.flac", 10, 1_700_000_000_123_456_789), ("A - 2 - tops.flac", 0, 1_700_000_001_000_000_000),
             ("A - 3 - music.flac", 3, 1_600_000_000_999_999_999), ("A - 4 - vocals.flac", 77, 5_000_000_000)],
            [("Solo.wav", 1, 1_234_567_890_500_000_000), None, None, None],
            [("Ünïcödé – Ton 1.flac", 4, 1_750_000_000_000_000_001), None, ("Ünïcödé – Ton 3.flac", 2, 999_999_999),
             None],
            [("Song.stem.mp4", 5, 1_700_000_000_000_000_000)] * 4,
            [None, None, None, None],
        ]
        result = []
        with tempfile.TemporaryDirectory() as tmp:
            for case in cases:
                paths = []
                for described in case:
                    if described is None:
                        paths.append(None)
                        continue
                    name, size, mtime_ns = described
                    path = Path(tmp) / name
                    path.write_bytes(b"\0" * size)
                    os.utime(path, ns=(mtime_ns, mtime_ns))
                    paths.append(path)
                key = self.pe.cache_key(paths)
                result.append({"files": [None if d is None else {"name": d[0], "size": d[1], "mtime_ns": d[2]}
                                         for d in case], "key": key})
                for path in paths:
                    if path is not None and path.exists():
                        path.unlink()
        return result

    # --- decoding ---------------------------------------------------------------

    def audio(self):
        folder = self.out / "audio"
        folder.mkdir(parents=True, exist_ok=True)
        rng = random.Random(1432)
        sets = []

        def gauss():
            return rng.gauss(0.0, 1.0)

        # 44.1 kHz, 0.85 s: eight whole windows and a half one.
        rate, count = 44100, int(0.85 * 44100)
        floor = []
        for n in range(count):
            t = n / rate
            kick = 0.7 * math.exp(-(t % 0.25) / 0.04) * math.sin(2 * math.pi * 55 * (t % 0.25))
            hum = sine(60, rate, n, 0.2)
            floor.append((kick + hum + 0.01 * gauss(), kick + 0.5 * hum + 0.01 * gauss()))
        write_wav(folder / "set44 - 1 - floor.wav", rate, 2, floor)
        tops = []
        for n in range(count):
            t = n / rate
            burst = math.exp(-(t % 0.125) / 0.015)
            tops.append((0.3 * burst * gauss(),))
        write_wav(folder / "set44 - 2 - tops.wav", rate, 1, tops)
        tones = []
        for n in range(count):
            fade = min(1.0, n / (0.5 * rate))
            tones.append((sine(5000, rate, n, 0.25 * fade) + sine(7700, rate, n, 0.1),))
        write_wav(folder / "set44 - 3 - tones.wav", rate, 1, tones)
        click = []
        for n in range(count):
            t = n / rate
            value = sine(1000, rate, n, 0.3) if t < 0.3 else 0.0
            if n == int(0.45 * rate):
                value = 0.9
            if t >= 0.6:
                value = sine(9500, rate, n, 0.5) + 0.001 * gauss()
            click.append((value,))
        write_wav(folder / "set44 - 4 - click.wav", rate, 1, click)
        sets.append(("set44", ["set44 - 1 - floor.wav", "set44 - 2 - tops.wav", "set44 - 3 - tones.wav",
                               "set44 - 4 - click.wav"]))

        # 48 kHz, 0.65 s, one stereo stem: in phase, then out of phase, then the left alone.
        rate, count = 48000, int(0.65 * 48000)
        phase = []
        for n in range(count):
            t = n / rate
            noise = 0.2 * gauss()
            tone = sine(440, rate, n, 0.4) + sine(6000, rate, n, 0.1)
            if t < 0.2:
                phase.append((tone + noise, tone + noise))
            elif t < 0.4:
                phase.append((tone, -tone))
            else:
                phase.append((tone + noise, 0.0))
        write_wav(folder / "set48 - 1 - phase.wav", rate, 2, phase)
        sets.append(("set48", ["set48 - 1 - phase.wav", None, None, None]))

        result = []
        for name, files in sets:
            paths = [None if f is None else folder / f for f in files]
            cache = folder / f"{name}.a3analysis.json"
            if cache.exists():
                cache.unlink()
            windows, decoded = self.sa.analyse(paths, cache, "golden", self.ffmpeg, write=True)
            assert decoded
            raw = []
            for slot, path in enumerate(paths):
                raw.append(None if path is None else self.raw_astats(path, slot))
            result.append({"set": name, "files": files, "cache": cache.name, "raw": raw})
        return result

    def raw_astats(self, path, slot):
        """The values ffmpeg printed, before stem_analysis rounds them: the C++ can then be held
        to a tolerance in dB, not only to the whole dB."""
        output = subprocess.run(self.sa.decode_command(self.ffmpeg, path, slot), capture_output=True, text=True,
                                check=True).stdout
        level, bright = [], []
        for line in output.splitlines():
            if line.startswith(self.sa.LEVEL_KEY):
                level.append(line[len(self.sa.LEVEL_KEY):])
            elif line.startswith(self.sa.BRIGHT_KEY):
                bright.append(line[len(self.sa.BRIGHT_KEY):])
        return {"level": level, "bright": bright}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--tools-dir", required=True, type=Path)
    parser.add_argument("--commit", default="unknown")
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--out", default=Path(__file__).resolve().parent / "levels", type=Path)
    args = parser.parse_args()

    sys.dont_write_bytecode = True
    sys.path.insert(0, str(args.tools_dir))
    import prepare_events as pe  # noqa: E402
    import stem_analysis as sa  # noqa: E402

    ffmpeg = shutil.which(args.ffmpeg)
    version = subprocess.run([ffmpeg, "-version"], capture_output=True, text=True, check=True).stdout.splitlines()[0]
    args.out.mkdir(parents=True, exist_ok=True)
    generator = Generator(sa, pe, ffmpeg, args.out)
    document = {
        "generator_version": GENERATOR_VERSION,
        "python": sys.version.split()[0],
        "a3stemdeck_commit": args.commit,
        "ffmpeg": version,
        "constants": {"ANALYSIS_VERSION": sa.ANALYSIS_VERSION, "ANALYSIS_SUFFIX": sa.ANALYSIS_SUFFIX,
                      "WINDOW_SECONDS": float(sa.WINDOW_SECONDS).hex(), "DECODE_RATE": sa.DECODE_RATE,
                      "HIGH_BAND_HZ": sa.HIGH_BAND_HZ, "FLUX_FLOOR_DB": float(sa.FLUX_FLOOR_DB).hex(),
                      "STEMS": sa.STEMS},
        "files": generator.files(),
        "keys": generator.keys(),
        "audio": generator.audio(),
    }
    (args.out / "levels.json").write_text(json.dumps(document, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

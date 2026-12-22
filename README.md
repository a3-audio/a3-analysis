# A³ Analysis

The analysis code that StemDeck (`a3-stemdeck`) and the A³ Tunes preparation app both link: finding
and decoding a stem set, tempo, bar phase and sections, the waveform columns, and the events file
with its editable model. Everything that plays (decks, mixer, engine glue, UI, `BeatScheduler`,
Pro DJ Link, waveform drawing) stays in StemDeck.

Imported on 2026-11-28 from a3-stemdeck `865896c` (history stays in a3-stemdeck). The file names are
StemDeck's and sit flat in `src/`, so `#include "Sections.h"`, `"StemSet.h"` and the rest compile
unchanged.

## Install from the A³ apt archive

This repository ships no package of its own; its code is compiled into `stemdeck` and `a3tunes`. Install those from the signed A³ apt archive: see [installing A³](https://a3-audio.github.io/a3-doc/configuration/install.html).

## What is in it

| Part | Files |
|---|---|
| Stem set reading | `StemSet`, `StemReader`, `StemNames`, `A3mkvInfo`, `A3mkvStemReader`, `A3tAdapter`, `LibraryPath`, `FileLock`, `PlaylistM3u` (extended M3U8 read and write) |
| Tempo, bar, sections | `TempoAnalysis`, `BarPhase`, `SectionAnalysis`, `Sections`, `CachedGrid`, `GridEdit`, `AnalysisSteps.h`, `LibraryGrids`, `GridAction.h` |
| Waveform | `WaveformColumns.h`, `WaveformScale.h` (the numbers; drawing stays in StemDeck) |
| Event rules | `EventRules/` (pure C++): rules v1 to v4 (`Rules.h`, the roll finder `Rolls.h`), their numbers in `RuleConstants.h`, and the height waves of A³ Tunes' rules v5 (`Heights.h`) |

### Rules v5's height waves

A³ Tunes' rules v5 lays shots on the events of the server's analysis (build-up, roll, drop, breakdown); the
height each of them carries comes from `EventRules/Heights.h`, written as the editor's ELEVATION tile writes
it (base, depth, invert, rate), with every number in `RuleConstants.h` under "v5 heights":

| Event | Shot | Height |
|---|---|---|
| drop | the tops' CROSS | SWELL, 60° above its start, one wave per 4-bar phrase; a shorter shot one wave, shallower in proportion |
| roll | the tops' ORBIT | LIFT, 30° above its start, half a wave: up to the roll's end, home on the landing's downbeat |
| build-up | RISE on the music | 80° above its start (RISE's own climb reaches 60°) |
| breakdown | RISE on bass and drums | from 15° down to the horizon and back; music and vocals stay |

Between events nothing moves, and no height goes below the horizon. `heightRateFor` is the one place where a
count of waves becomes a shot's `rate`: a note value, one wave per value, or SHOT (unset) when the wave is the
whole shot. Rules v1 to v4 are unchanged.
| Events | `StemEventsFile`, `StemEvents`, `TrackEvents`, `PositionEvents.h`, `MotionLite`, `EventScheduler` (the spatial laws, `Buses.h` and `PadState.h` they use are a3-library's `src/a3-spatial`) |
| Event editing | `EventDocument` (the events of one track while they are edited: format checks, undo/redo with groups), `PathRecorder` (a REC gesture into a Pos or Width set's path). Imported on 2026-11-29 from A³ Tunes `e74ffe5` (history stays in a3-tunes). Plain C++ over `a3t::Event`: errors are `std::string`; saving stays with the consumer, since it needs the a3t writer, which `a3-analysis` does not link |
| Editor widgets (`src/ui/`, target `a3-analysis-ui`) | `EventPanel` (the selected event's editor with the REC row; JUCE components over `EventDocument`, colours from a3-library's `EditorStyle`, sizes from its own height, texts set smaller rather than cut, rows when narrow such as the deck's 480x300, captioned tiles when wide as in A³ Tunes (the stem named, not keyed; a host tile via `setHostTile`), a tooltip on every control), `StemDirections` (`directionsAt`: each stem's `StemDirection` at a beat, for a3-library's `SphereView`). Moved from A³ Tunes on 2026-11-29 (plan 11, Stage 5) |
| To the audio thread | `EventPublisher` (rebuilds the shots, position and width tables after every document change and hands them to the app's sinks; a REC gesture publishes when the app's timer calls `drain()` and once at its end), `EventBank.h` (`TripleBuffer`, `TripleBank`, `TripleTable`: lock-free and allocation-free hand-over to one audio thread; moved here from StemDeck on 2026-11-29) |

## Targets

| Target | What | Links |
|---|---|---|
| `a3-analysis` | all of `src/` (static) | the JUCE target, `a3t-read`, the spatial laws, FFmpeg (libavformat, libavcodec, libavutil) |
| `a3-analysis-ui` | `src/ui/` (static), only with `A3_ANALYSIS_GUI` (default: on standalone, off in a consumer) | `a3-analysis`; the JUCE target must carry juce_gui_basics |
| `a3-analysis-juce` | standalone only: juce_core, juce_audio_basics, juce_audio_formats, juce_dsp, and juce_gui_basics with `A3_ANALYSIS_GUI` | — |
| `a3-analysis-laws` | a3-library's `Laws`, `PurestGain` and `SpatialLaw`, only when no `a3-spatial-law` target exists | nothing (plain C++) |

Submodules (initialise them one by one, never `--recursive`):

- `third_party/a3-mkv-format`: the `.a3mkv` reader (`a3t-read`) and, for the test fixtures, the writer (`a3t`).
- `third_party/a3-library`: only for its plain-C++ spatial laws (`src/a3-spatial`: `SpatialLaw`, `Buses.h`, `PadState.h`) and the gain laws under them. Its own IEM submodule is not needed.
- `third_party/libkeyfinder` ([mixxxdj/libkeyfinder](https://github.com/mixxxdj/libkeyfinder), GPL-3.0-or-later, pinned at its 2.2.8 commit; the tags stop at v2.2.6): the musical key (`KeyDetector`). Built as a static library, so no program needs a libkeyfinder at run time; FFTW (`libfftw3-dev`) is linked statically too when Debian ships `libfftw3.a`. `A3_ANALYSIS_KEYFINDER` is `AUTO` (on when the submodule or an installed libkeyfinder is there), `ON` (absence is an error) or `OFF`.

### JUCE and the shared libraries: the consumer's

A consumer creates its JUCE module library first (with at least juce_core, juce_audio_basics,
juce_audio_formats and juce_dsp) and names it. If it already added a3-library (target
`a3-spatial-law`) or a3-mkv-format (target `a3t-read`), add those **before** this directory: the
analysis then links the consumer's targets instead of building its own, so the program carries one
copy of each.

```cmake
set(A3_ANALYSIS_ONLY ON)                         # no tests
set(A3_ANALYSIS_JUCE_TARGET stemdeck-juce)       # the program's JUCE library target
add_subdirectory(third_party/a3-analysis a3-analysis EXCLUDE_FROM_ALL)
target_link_libraries(my-app PRIVATE a3-analysis)
```

The editor's widgets are built only when the consumer asks for them, with a JUCE target that also
carries juce_gui_basics: `set(A3_ANALYSIS_GUI ON)` before `add_subdirectory`, then link
`a3-analysis-ui`. A consumer without a GUI leaves it off and stays GUI-free.

A consumer that brings its own a3-mkv-format must carry it at `4528150` or newer. Older pins such as
`ecdacf7` still have `TrackLayout::isFiveTrack` and a fixed-size `WriteRequest::stems`, and the
analysis (`A3mkvInfo.cpp`) does not compile against them. For the same reason `tests/A3mkvFixture.h`
resizes the `stems` vector before it fills it.

The sources include JUCE module headers (`<juce_core/juce_core.h>`, `<juce_audio_formats/...>`,
`<juce_dsp/...>`), not an app's `JuceHeader.h`, and spell out `juce::`. `a3-analysis` compiles with
`-ffp-contract=off`, so the tempo and section numbers are the same on x86-64 and aarch64.

## Build and test

Needs JUCE 9 at `~/local/juce` (or `CMAKE_PREFIX_PATH`), FFmpeg's development libraries
(libavformat, libavcodec, libavutil, libswresample for the writer), `libfftw3-dev` (for libkeyfinder), GoogleTest and the submodules:

```sh
git submodule update --init third_party/a3-mkv-format third_party/a3-library third_party/libkeyfinder   # not --recursive
JOBS=2 ./test.sh                                                                # build in build/, run ctest
```

The tests are StemDeck's tests of these files. The editor widgets' tests (`a3-analysis-ui-tests`,
from A³ Tunes) need an X display; `test.sh` sets `DISPLAY` to `:2` (the build host's Xvfb) when none
is set. Every runner sets `A3_CACHE_DIR` to a folder of its own run before the first test
(`third_party/a3-mkv-format/a3t/tests/TestCacheDir.cpp`), so no test touches `~/.cache/a3`.

## Nothing beside a set

The music library holds the sets and nothing else. A loose set's levels (`StemLevelsFile.h`) lie in the cache folder
of a3-mkv-format (`a3t/Cache.h`: `$A3_CACHE_DIR`, else `$XDG_CACHE_HOME/a3`, else `~/.cache/a3`), under
`levels/<SHA-256 of the first stem's canonical path>.json`; an `.a3mkv` keeps them inside. A caller that locks a set
with `FileLock` takes `a3t::lockPathFor(set)`, never a file beside the set.

## Licence

REUSE-compliant: see `.reuse/dep5` and `LICENSES/`. Code GPL-3.0-or-later, this README CC0-1.0.

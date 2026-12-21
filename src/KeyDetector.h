// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// The musical key of a track, from its mixed audio (no stems): a small interface with the libKeyFinder
// implementation behind it. Plain C++ (no JUCE): samples in, a key or nothing out.
//
// What comes out is a key or NOTHING, never a guess: libKeyFinder names a key for any sound that is not
// digital silence, so silence, audio too short to hold a key and a level that is no music at all are ruled out
// here, before it is asked, and its own "silence" answer is no key. (It gives no confidence either, and no way to
// say "atonal": a noise-like or ambiguous track still gets its best key, which the DJ's library shows and can
// clear. A measured confidence would need its chromagram; not built.)
//
// libKeyFinder (GPL-3.0, github.com/mixxxdj/libkeyfinder) is optional at build time: the CMake option
// A3_ANALYSIS_KEYFINDER (AUTO: ON when the submodule third_party/libkeyfinder, built statically, or an installed
// libkeyfinder is there). Without it
// makeLibKeyFinderDetector() returns null and the callers skip the step.
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace keydetect
{
struct Key
{
    std::string camelot; // "8A": the wheel position, A minor, B major
    std::string musical; // "Am", "Bb", "F#m": as the hand entry of a key reads it
};

// libKeyFinder's key_t: A major = 0, A minor = 1, B flat major = 2, ... G flat minor = 21, A flat major = 22,
// A flat minor = 23, silence = 24.
constexpr int keyCount = 24;
constexpr int silenceIndex = 24;

// The key of libKeyFinder's enum value; none for silence or anything outside 0..23.
std::optional<Key> keyOfIndex(int index);

// Audio shorter than this holds no key worth naming.
constexpr double minSeconds = 10.0;
// Below this RMS (about -80 dBFS) the audio is silence for this purpose.
constexpr double silentRms = 1e-4;

class KeyDetector
{
public:
    virtual ~KeyDetector() = default;
    // `mono` at `sampleRate`; the key, or none. Called only on audio detectKey let through.
    virtual std::optional<Key> detect(const std::vector<float>& mono, double sampleRate) = 0;
};

// The key of `mono` by `detector`: none for no or too little audio, for silence, and for a detector that finds none.
std::optional<Key> detectKey(KeyDetector& detector, const std::vector<float>& mono, double sampleRate);

// libKeyFinder as a detector; null when the library is not built in.
std::unique_ptr<KeyDetector> makeLibKeyFinderDetector();
} // namespace keydetect

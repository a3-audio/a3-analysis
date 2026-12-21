// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "KeyDetector.h"

#include <array>
#include <cmath>

namespace keydetect
{
namespace
{
// In libKeyFinder's key_t order. Flats for the flat keys of the wheel, F#, C#m, F#m for the sharp ones, as DJ
// software writes them.
const std::array<Key, keyCount> table{{
    {"11B", "A"},   {"8A", "Am"},   {"6B", "Bb"},   {"3A", "Bbm"},  {"1B", "B"},    {"10A", "Bm"},
    {"8B", "C"},    {"5A", "Cm"},   {"3B", "Db"},   {"12A", "C#m"}, {"10B", "D"},   {"7A", "Dm"},
    {"5B", "Eb"},   {"2A", "Ebm"},  {"12B", "E"},   {"9A", "Em"},   {"7B", "F"},    {"4A", "Fm"},
    {"2B", "F#"},   {"11A", "F#m"}, {"9B", "G"},    {"6A", "Gm"},   {"4B", "Ab"},   {"1A", "Abm"}}};

double rmsOf(const std::vector<float>& samples)
{
    double sum = 0.0;
    for (const auto s : samples)
        sum += (double)s * (double)s;
    return std::sqrt(sum / (double)samples.size());
}
} // namespace

std::optional<Key> keyOfIndex(int index)
{
    if (index < 0 || index >= keyCount)
        return std::nullopt;
    return table[(size_t)index];
}

std::optional<Key> detectKey(KeyDetector& detector, const std::vector<float>& mono, double sampleRate)
{
    if (mono.empty() || sampleRate <= 0.0 || (double)mono.size() < minSeconds * sampleRate)
        return std::nullopt;
    if (rmsOf(mono) < silentRms)
        return std::nullopt;
    return detector.detect(mono, sampleRate);
}
} // namespace keydetect

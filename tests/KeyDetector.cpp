// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "KeyDetector.h"

#include <gtest/gtest.h>

#include <cmath>
#include <set>

namespace
{
constexpr double rate = 22050.0;
constexpr double pi = 3.14159265358979323846;

struct FakeDetector : keydetect::KeyDetector
{
    std::optional<keydetect::Key> answer;
    int calls = 0;
    size_t samplesSeen = 0;
    double rateSeen = 0;

    std::optional<keydetect::Key> detect(const std::vector<float>& mono, double sampleRate) override
    {
        ++calls;
        samplesSeen = mono.size();
        rateSeen = sampleRate;
        return answer;
    }
};

std::vector<float> tone(double seconds, double amplitude)
{
    std::vector<float> samples((size_t)(seconds * rate));
    for (size_t i = 0; i < samples.size(); ++i)
        samples[i] = (float)(amplitude * std::sin(2.0 * pi * 220.0 * (double)i / rate));
    return samples;
}

// A chord with three overtones per voice, held for `seconds`, added into `out` from `from`.
void addChord(std::vector<float>& out, double from, double seconds, std::initializer_list<double> hertz)
{
    const auto start = (size_t)(from * rate), end = std::min(out.size(), (size_t)((from + seconds) * rate));
    for (size_t i = start; i < end; ++i)
        for (const auto f : hertz)
            for (int h = 1; h <= 3; ++h)
                out[i] += (float)(0.04 / h * std::sin(2.0 * pi * f * h * (double)i / rate));
}

std::vector<float> progression(std::initializer_list<std::initializer_list<double>> chords, double each, int rounds)
{
    std::vector<float> out((size_t)(each * (double)chords.size() * rounds * rate), 0.0f);
    double at = 0;
    for (int r = 0; r < rounds; ++r)
        for (const auto& chord : chords)
        {
            addChord(out, at, each, chord);
            at += each;
        }
    return out;
}
} // namespace

TEST(KeyOfIndex, TheTwentyFourKeysInLibKeyFindersOrderAsCamelotAndMusical)
{
    // libKeyFinder's key_t: A major = 0, A minor = 1, B flat major = 2 ... A flat minor = 23, silence = 24.
    const char* expected[24][2] = {
        {"11B", "A"},   {"8A", "Am"},   {"6B", "Bb"},   {"3A", "Bbm"},  {"1B", "B"},    {"10A", "Bm"},
        {"8B", "C"},    {"5A", "Cm"},   {"3B", "Db"},   {"12A", "C#m"}, {"10B", "D"},   {"7A", "Dm"},
        {"5B", "Eb"},   {"2A", "Ebm"},  {"12B", "E"},   {"9A", "Em"},   {"7B", "F"},    {"4A", "Fm"},
        {"2B", "F#"},   {"11A", "F#m"}, {"9B", "G"},    {"6A", "Gm"},   {"4B", "Ab"},   {"1A", "Abm"}};
    for (int index = 0; index < 24; ++index)
    {
        const auto key = keydetect::keyOfIndex(index);
        ASSERT_TRUE(key.has_value()) << index;
        EXPECT_EQ(key->camelot, expected[index][0]) << index;
        EXPECT_EQ(key->musical, expected[index][1]) << index;
    }
}

TEST(KeyOfIndex, EveryCamelotCodeComesOutExactlyOnce)
{
    std::set<std::string> seen;
    for (int index = 0; index < 24; ++index)
        seen.insert(keydetect::keyOfIndex(index)->camelot);
    EXPECT_EQ(seen.size(), 24u);
}

TEST(KeyOfIndex, SilenceAndOutOfRangeAreNoKey)
{
    EXPECT_FALSE(keydetect::keyOfIndex(keydetect::silenceIndex).has_value());
    EXPECT_FALSE(keydetect::keyOfIndex(-1).has_value());
    EXPECT_FALSE(keydetect::keyOfIndex(25).has_value());
}

TEST(DetectKey, PassesTheKeyOfTheDetectorOn)
{
    FakeDetector fake;
    fake.answer = keydetect::keyOfIndex(1);
    const auto key = keydetect::detectKey(fake, tone(30.0, 0.5), rate);
    ASSERT_TRUE(key.has_value());
    EXPECT_EQ(key->camelot, "8A");
    EXPECT_EQ(fake.calls, 1);
    EXPECT_EQ(fake.rateSeen, rate);
    EXPECT_EQ(fake.samplesSeen, (size_t)(30.0 * rate));
}

TEST(DetectKey, ADetectorThatFindsNothingIsNoKey)
{
    FakeDetector fake;
    EXPECT_FALSE(keydetect::detectKey(fake, tone(30.0, 0.5), rate).has_value());
}

TEST(DetectKey, TooShortAudioIsNoKeyAndTheDetectorIsNotAsked)
{
    FakeDetector fake;
    fake.answer = keydetect::keyOfIndex(1);
    EXPECT_FALSE(keydetect::detectKey(fake, tone(keydetect::minSeconds - 1.0, 0.5), rate).has_value());
    EXPECT_EQ(fake.calls, 0);
}

TEST(DetectKey, SilenceIsNoKeyAndTheDetectorIsNotAsked)
{
    FakeDetector fake;
    fake.answer = keydetect::keyOfIndex(1);
    EXPECT_FALSE(keydetect::detectKey(fake, std::vector<float>((size_t)(30.0 * rate), 0.0f), rate).has_value());
    EXPECT_FALSE(keydetect::detectKey(fake, tone(30.0, 1e-5), rate).has_value()); // about -100 dBFS
    EXPECT_EQ(fake.calls, 0);
}

TEST(DetectKey, NoAudioOrNoRateIsNoKey)
{
    FakeDetector fake;
    fake.answer = keydetect::keyOfIndex(1);
    EXPECT_FALSE(keydetect::detectKey(fake, {}, rate).has_value());
    EXPECT_FALSE(keydetect::detectKey(fake, tone(30.0, 0.5), 0.0).has_value());
    EXPECT_EQ(fake.calls, 0);
}

// The real detector, only where libKeyFinder is built in (A3_ANALYSIS_KEYFINDER); elsewhere these skip.
TEST(LibKeyFinder, FindsAMinorInAnAMinorProgression)
{
    const auto detector = keydetect::makeLibKeyFinderDetector();
    if (!detector)
        GTEST_SKIP() << "libKeyFinder is not built in (A3_ANALYSIS_KEYFINDER=OFF, or no submodule and no installed library)";
    const auto audio = progression({{220.0, 261.63, 329.63}, {146.83, 220.0, 293.66}, {220.0, 261.63, 329.63},
                                    {164.81, 207.65, 246.94}},
                                   2.0, 4);
    const auto key = keydetect::detectKey(*detector, audio, rate);
    ASSERT_TRUE(key.has_value());
    EXPECT_EQ(key->camelot, "8A");
    EXPECT_EQ(key->musical, "Am");
}

TEST(LibKeyFinder, FindsCMajorInACMajorProgression)
{
    const auto detector = keydetect::makeLibKeyFinderDetector();
    if (!detector)
        GTEST_SKIP() << "libKeyFinder is not built in (A3_ANALYSIS_KEYFINDER=OFF, or no submodule and no installed library)";
    const auto audio = progression({{130.81, 164.81, 196.0}, {174.61, 220.0, 261.63}, {196.0, 246.94, 293.66},
                                    {130.81, 164.81, 196.0}},
                                   2.0, 4);
    const auto key = keydetect::detectKey(*detector, audio, rate);
    ASSERT_TRUE(key.has_value());
    EXPECT_EQ(key->camelot, "8B");
    EXPECT_EQ(key->musical, "C");
}

TEST(LibKeyFinder, SilenceIsNoKeyThroughTheRealDetectorToo)
{
    const auto detector = keydetect::makeLibKeyFinderDetector();
    if (!detector)
        GTEST_SKIP() << "libKeyFinder is not built in (A3_ANALYSIS_KEYFINDER=OFF, or no submodule and no installed library)";
    EXPECT_FALSE(detector->detect(std::vector<float>((size_t)(30.0 * rate), 0.0f), rate).has_value());
}

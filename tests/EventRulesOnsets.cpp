// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Rules v4 reads how many attacks a stem has in each beat. They come from the section analysis' features (a frame a beat,
// each stem's attacks in it) and are attached to the Bars the rules already read; the levels file is not touched.
#include <gtest/gtest.h>

#include "EventRules/BarsOnsets.h"

using namespace eventrules;

namespace
{
constexpr double bpm = 120.0;        // a beat is half a second
constexpr double firstBeat = 1.0;

Bars barsOf (int bars)
{
	Bars b;
	b.flux.assign ((size_t) bars, 0.0);
	return b;
}

// Frames of one beat each, `perBeat[i]` attacks of stem 1 in frame i; the grid's first beat is at firstBeat.
sections::Features featuresOf (const std::vector<float>& perBeat, double startSeconds = firstBeat)
{
	sections::Features f;
	f.startSeconds = startSeconds;
	f.hopSeconds = 60.0 / bpm;
	for (const float n : perBeat)
	{
		sections::Frame frame;
		frame.onsets[1] = n;
		f.frames.push_back (frame);
	}
	return f;
}
}

TEST (BarsOnsets, ABarsWithoutOnsetsSaysSo)
{
	EXPECT_FALSE (barsOf (2).hasOnsets());
}

TEST (BarsOnsets, EachBeatHoldsTheAttacksOfItsFrame)
{
	auto bars = barsOf (2);
	attachOnsets (bars, featuresOf ({ 1, 2, 4, 8, 0, 0, 0, 16 }), bpm, firstBeat);
	ASSERT_TRUE (bars.hasOnsets());
	ASSERT_EQ (bars.onsetsPerBeat[1].size(), 8u) << "four beats a bar";
	EXPECT_EQ (bars.onsetsPerBeat[1], (std::vector<double> { 1, 2, 4, 8, 0, 0, 0, 16 }));
	EXPECT_EQ (bars.onsetsPerBeat[0], (std::vector<double> (8, 0.0))) << "the other stems are there and silent";
}

TEST (BarsOnsets, FramesBeforeTheGridAndAfterTheBarsAreLeftOut)
{
	auto bars = barsOf (1);
	// The first frame starts one beat before the grid's first beat, so it belongs to beat -1.
	attachOnsets (bars, featuresOf ({ 9, 1, 2, 3, 4, 5 }, firstBeat - 0.5), bpm, firstBeat);
	EXPECT_EQ (bars.onsetsPerBeat[1], (std::vector<double> { 1, 2, 3, 4 }));
}

TEST (BarsOnsets, AFrameLongerThanABeatAddsToTheBeatsItsMiddleFallsIn)
{
	auto bars = barsOf (1);
	sections::Features f;
	f.startSeconds = firstBeat;
	f.hopSeconds = 1.0;   // two beats a frame at 120 BPM
	sections::Frame a, b;
	a.onsets[2] = 6;
	b.onsets[2] = 4;
	f.frames = { a, b };
	attachOnsets (bars, f, bpm, firstBeat);
	// Each frame's middle is a beat in (0.5 s in): beat 1 and beat 3. Counts are not spread, they land where the middle is.
	EXPECT_EQ (bars.onsetsPerBeat[2], (std::vector<double> { 0, 6, 0, 4 }));
}

TEST (BarsOnsets, NoFeaturesLeaveTheBarsAsTheyAre)
{
	auto bars = barsOf (2);
	attachOnsets (bars, {}, bpm, firstBeat);
	EXPECT_FALSE (bars.hasOnsets());
	attachOnsets (bars, featuresOf ({ 1, 2 }), 0.0, firstBeat);
	EXPECT_FALSE (bars.hasOnsets()) << "no tempo, no beats";
}

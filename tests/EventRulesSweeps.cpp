// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Rules v5, round 3 (2026-12-21, the maintainer's second listening): sustained, spherical audio on the music stem is
// panned in one piece over its whole audible length -- slow ORBITs with their height waving, chained so that each starts
// where the last ended -- and hops (CROSS, SCAT) are left to where its attacks make it rhythmic.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "EventRules/Constants.h"
#include "EventRules/RuleConstants.h"
#include "EventRules/Sweeps.h"
#include "MotionLite.h"

using namespace eventrules;

namespace
{
	constexpr double silent = -90.0;

	Bars musicBars (const std::vector<double>& levels, const std::vector<double>& onsets)
	{
		Bars bars;
		const auto beats = levels.size();
		const auto barCount = (beats + beatsPerBar - 1) / beatsPerBar;
		for (int s = 0; s < Bars::stems; ++s)
		{
			bars.level[(size_t) s].assign (barCount, -20.0);
			bars.bright[(size_t) s].assign (barCount, -40.0);
			bars.beatLevel[(size_t) s].assign (beats, silent);
			bars.onsetsPerBeat[(size_t) s].assign (beats, 0.0);
		}
		bars.flux.assign (barCount, 1.0);
		bars.beatLevel[musicStem] = levels;
		bars.onsetsPerBeat[musicStem] = onsets;
		return bars;
	}

	// Art Of Trance, bars 1-16 of the music stem as the analysis measured them: a pad with no attack, quieter on
	// beats 5-7 (-36 to -38 dB against its own -21): round 2 cut it there into a 1-bar CROSS and nothing.
	const std::vector<double> artOfTranceIntro {
		-28.6, -30.3, -31.7, -33.9, -35.1, -36.4, -37.7, -32.9, -33.0, -33.7, -31.7, -33.0, -33.7, -34.9, -32.5, -32.9,
		-31.7, -30.9, -30.5, -28.5, -26.9, -28.7, -29.2, -27.4, -30.7, -30.5, -29.7, -25.0, -21.6, -26.2, -25.9, -23.2,
		-23.4, -21.9, -21.5, -20.3, -22.9, -21.2, -20.9, -21.4, -21.5, -20.4, -19.8, -20.9, -20.7, -20.6, -21.5, -20.7,
		-20.1, -20.4, -19.5, -19.2, -19.7, -19.0, -18.9, -18.9, -18.7, -17.9, -18.5, -17.9, -20.4, -26.7, -30.8, -31.4 };

	// Aloka, bars 33-44 of the music stem: spherical pads with a single bar of 8ths now and then (bars 36 and 38).
	const std::vector<double> alokaLevels {
		-21.5, -20.4, -25.5, -35.6, -35.3, -34.8, -34.8, -20.3, -17.6, -19.1, -20.3, -22.9, -28.9, -28.9, -21.7, -19.8,
		-18.3, -21.1, -22.8, -37.8, -30.9, -21.2, -18.7, -18.8, -16.9, -18.1, -19.3, -22.9, -22.9, -17.7, -17.6, -16.5,
		-15.5, -16.5, -18.6, -24.4, -26.4, -28.7, -30.2, -23.7, -19.6, -18.1, -20.6, -21.8, -30.9, -33.7, -25.4, -20.3 };
	const std::vector<double> alokaOnsets {
		0, 0, 0, 0, 1, 2, 2, 1, 1, 2, 0, 1, 0, 2, 4, 2, 0, 0, 2, 0, 3, 4, 3, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 2, 0, 1, 0, 2, 4, 3 };

	std::uint64_t seedOfBeat (int stem, double beat) { return 1000003ull * (std::uint64_t) (beat + 1.0) + (std::uint64_t) stem; }

	double apart (double a, double b) { return std::abs (std::remainder (a - b, 360.0)); }

	// Where the player has the sweep's shot `t` beats in, from its position.
	spatial::Pose played (const Sweep& sweep, double t)
	{
		const auto shot = sweepShot (sweep);
		motionlite::ElevationMod elev;
		elev.depth = shot.height.depth;
		elev.rate = shot.height.rate;
		const spatial::Pose home { (float) sweep.azimuth, (float) sweep.elevation, 60.0f };
		return motionlite::shapePose (motionlite::Shape::orbit, home, t, shot.bars * beatsPerBar, shot.seed, shot.reversed, shot.speed, elev);
	}
}

TEST (Sweeps, ASustainedPadIsOnePassageFromItsFirstToItsLastAudibleBeat)
{
	auto levels = std::vector<double> (8, silent);
	levels.insert (levels.end(), artOfTranceIntro.begin(), artOfTranceIntro.end());
	levels.insert (levels.end(), 8, silent);
	const auto bars = musicBars (levels, std::vector<double> (levels.size(), 0.0));
	const auto spans = sustainedSpans (bars);
	ASSERT_EQ (spans.size(), 1u) << "its quiet beats 5-7 do not cut the pad";
	EXPECT_EQ (spans[0].first, 8);
	EXPECT_EQ (spans[0].second, 8 + (int) artOfTranceIntro.size());
}

TEST (Sweeps, ASingleBarOfEighthsDoesNotSplitASphericalPassage)
{
	const auto bars = musicBars (alokaLevels, alokaOnsets);
	const auto spans = sustainedSpans (bars);
	ASSERT_EQ (spans.size(), 1u);
	EXPECT_EQ (spans[0].first, 0);
	EXPECT_EQ (spans[0].second, (int) alokaLevels.size());
}

TEST (Sweeps, RhythmicBarsAreLeftToTheHops)
{
	std::vector<double> levels (64, -20.0), onsets (64, 0.5);
	for (int beat = 24; beat < 40; ++beat)
		onsets[(size_t) beat] = 4.0;   // bars 7-10 play 16ths
	const auto spans = sustainedSpans (musicBars (levels, onsets));
	ASSERT_EQ (spans.size(), 2u);
	EXPECT_EQ (spans[0], std::make_pair (0, 24));
	EXPECT_EQ (spans[1], std::make_pair (40, 64));
}

TEST (Sweeps, APauseOfABarEndsAPassageAndAShortOneIsNone)
{
	std::vector<double> levels (64, -20.0), onsets (64, 0.0);
	for (int beat = 20; beat < 20 + sweepPauseBeats; ++beat)
		levels[(size_t) beat] = silent;
	for (int beat = 50; beat < 64; ++beat)
		levels[(size_t) beat] = silent;
	levels[60] = -20.0;   // a lone beat: shorter than a passage
	const auto spans = sustainedSpans (musicBars (levels, onsets));
	ASSERT_EQ (spans.size(), 2u);
	EXPECT_EQ (spans[0], std::make_pair (0, 20));
	EXPECT_EQ (spans[1], std::make_pair (20 + sweepPauseBeats, 50));
}

TEST (Sweeps, WithoutAttacksMeasuredNothingIsKnownToBeSustained)
{
	auto bars = musicBars (std::vector<double> (32, -20.0), std::vector<double> (32, 0.0));
	for (auto& stem : bars.onsetsPerBeat)
		stem.clear();
	EXPECT_TRUE (sustainedSpans (bars).empty());
}

// One movement: the pieces tile the passage, each starts where the one before it ended (azimuth and height), at the
// same slow lap; the height waves inside every piece of a bar or more, not the same way twice in a row.
TEST (Sweeps, AChainIsOneSlowMovementWithoutAJump)
{
	const std::vector<std::pair<int, int>> spans { { 8, 8 + 93 }, { 120, 150 } };
	const auto chain = sweepsOver (spans, musicStem, 138.0, seedOfBeat);
	ASSERT_GE (chain.size(), 4u);
	double covered = 0.0;
	int sameWay = 1;
	for (size_t i = 0; i < chain.size(); ++i)
	{
		const auto& piece = chain[i];
		EXPECT_EQ (piece.stem, musicStem);
		EXPECT_LE (piece.bars, sweepMaxBars);
		EXPECT_GE (a3t::lengthInBeats (piece.lap), (double) slowLap (138.0) * beatsPerBar) << "slow";
		EXPECT_GE (piece.elevation, 0.0);
		EXPECT_LE (piece.elevation, sweepBaseMaxDegrees);
		covered += piece.bars * beatsPerBar;
		const auto end = played (piece, piece.bars * beatsPerBar - 1e-6);
		EXPECT_NEAR (end.elevation, piece.elevation, 0.5) << i << ": the wave ends where it started";
		if (piece.bars >= 2.0)
			EXPECT_GE (*sweepShot (piece).height.depth, (float) sweepDepthMinDegrees) << i;
		if (i == 0)
			continue;
		const auto& before = chain[i - 1];
		const auto beforeEnd = played (before, before.bars * beatsPerBar - 1e-6);
		EXPECT_LT (apart (beforeEnd.azimuth, piece.azimuth), 0.5) << i << ": starts where the last one ended";
		const bool chained = before.beat + before.bars * beatsPerBar == piece.beat;
		if (chained)
			EXPECT_NEAR (beforeEnd.elevation, piece.elevation, 0.5) << i;
		sameWay = before.reversed == piece.reversed ? sameWay + 1 : 1;
		EXPECT_LE (sameWay, varietyMaxRepeats) << i;
	}
	EXPECT_EQ (covered, 93.0 + 30.0) << "every audible beat, nothing more";
	EXPECT_EQ (chain.front().beat, 8.0);
	EXPECT_EQ (chain.back().beat + chain.back().bars * beatsPerBar, 150.0);
	EXPECT_EQ (sweepsOver (spans, musicStem, 138.0, seedOfBeat), chain) << "the same seeds, the same chain";
}

TEST (Sweeps, ASweepIsAnOrbitAtItsLapWithItsWave)
{
	const Sweep sweep { musicStem, 32.0, 8.0, 40.0, 10.0, true, a3t::NoteValue::eightBars, 25.0, a3t::NoteValue::fourBars };
	const auto shot = sweepShot (sweep);
	EXPECT_EQ (shot.stem, musicStem);
	EXPECT_EQ (shot.beat, 32.0);
	EXPECT_EQ (shot.shape, Shape::orbit);
	EXPECT_EQ (shot.bars, 8.0);
	EXPECT_TRUE (shot.reversed);
	EXPECT_EQ (shot.speed, a3t::NoteValue::eightBars);
	EXPECT_EQ (shot.height.depth, std::optional<float> (25.0f));
	EXPECT_EQ (shot.height.rate, a3t::NoteValue::fourBars);
	EXPECT_FALSE (shot.height.base.has_value()) << "the base is the position's height";
}

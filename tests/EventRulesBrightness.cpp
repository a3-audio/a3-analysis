// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Plan v6, step 3 (2026-12-21): the height of the continuous moves follows the music's brightness -- the spectral
// centroid the separation server measures per beat and stem. A build-up whose brightness climbs lifts the height
// step by step, the drop brings it back. Without centroids nothing changes.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "EventRules/Brightness.h"
#include "EventRules/Constants.h"
#include "EventRules/Drops.h"
#include "EventRules/Places.h"
#include "EventRules/RuleConstants.h"
#include "EventRules/Sweeps.h"
#include "MotionLite.h"

using namespace eventrules;

namespace
{
	constexpr double loud = -15.0;

	Bars loudBars (int barCount)
	{
		Bars bars;
		const auto beats = (size_t) barCount * beatsPerBar;
		for (int s = 0; s < Bars::stems; ++s)
		{
			bars.level[(size_t) s].assign ((size_t) barCount, loud);
			bars.bright[(size_t) s].assign ((size_t) barCount, loud - 20.0);
			bars.beatLevel[(size_t) s].assign (beats, loud);
			bars.onsetsPerBeat[(size_t) s].assign (beats, 0.0);
		}
		bars.flux.assign ((size_t) barCount, 1.0);
		return bars;
	}

	// `hz` on every beat of `stem` from bar `fromBar` to bar `toBar`.
	void centroid (Bars& bars, int stem, int fromBar, int toBar, double hz)
	{
		auto& c = bars.centroidPerBeat[(size_t) stem];
		c.resize (bars.beatLevel[(size_t) stem].size(), 0.0);
		for (int beat = fromBar * beatsPerBar; beat < toBar * beatsPerBar; ++beat)
			c[(size_t) beat] = hz;
	}

	// A build-up: 500 Hz for 24 bars, then 8 bars climbing to 2 kHz, the drop at bar 32 back to 500 Hz until bar 48.
	Bars buildUpBars (int stem = musicStem)
	{
		auto bars = loudBars (48);
		centroid (bars, stem, 0, 48, 500.0);
		for (int beat = 24 * beatsPerBar; beat < 32 * beatsPerBar; ++beat)
			bars.centroidPerBeat[(size_t) stem][(size_t) beat] = 500.0 * std::pow (4.0, (beat - 24.0 * beatsPerBar) / (8.0 * beatsPerBar));
		return bars;
	}

	std::uint64_t seedOfBeat (int stem, double beat) { return 1000003ull * (std::uint64_t) (beat + 1.0) + (std::uint64_t) stem; }

	// Where the player has the sweep's ORBIT `t` beats in: the height the listener hears.
	double playedElevation (const Sweep& sweep, double t)
	{
		const auto shot = sweepShot (sweep);
		motionlite::ElevationMod elev;
		elev.base = shot.height.base;
		elev.depth = shot.height.depth;
		elev.rate = shot.height.rate;
		elev.invert = shot.height.invert;
		const spatial::Pose home { (float) sweep.azimuth, (float) sweep.elevation, 60.0f };
		return motionlite::shapePose (motionlite::Shape::orbit, home, t, shot.bars * beatsPerBar, shot.seed, shot.reversed, shot.speed, elev)
			.elevation;
	}
}

TEST (Brightness, WithoutCentroidsThereIsNoHeightCurve)
{
	const auto bars = loudBars (16);
	EXPECT_FALSE (bars.hasCentroids());
	EXPECT_TRUE (brightnessOf (bars, musicStem).empty());
	EXPECT_TRUE (sweepHeights (bars, musicStem, { 32 }).empty());
}

TEST (Brightness, ABrighterPassageSitsHigherThanADarkOne)
{
	auto bars = loudBars (32);
	centroid (bars, musicStem, 0, 16, 300.0);
	centroid (bars, musicStem, 16, 32, 2400.0);
	const auto heights = sweepHeights (bars, musicStem, {});
	ASSERT_EQ (heights.size(), 32u * beatsPerBar);
	EXPECT_NEAR (heights[4 * beatsPerBar], 0.0, 1.0);
	EXPECT_NEAR (heights[28 * beatsPerBar], brightSweepMaxDegrees, 1.0);
	for (const double h : heights)
		EXPECT_TRUE (h >= 0.0 && h <= brightSweepMaxDegrees) << h;
}

TEST (Brightness, TheCurveIsSmoothedOverMoreThanABarSoABarToBarFlickerBarelyMovesIt)
{
	auto bars = loudBars (48);
	for (int bar = 0; bar < 48; ++bar)
		centroid (bars, musicStem, bar, bar + 1, bar % 2 == 0 ? 400.0 : 1600.0);
	centroid (bars, musicStem, 40, 48, 3200.0);   // a real change, so the range is not the flicker's
	const auto heights = sweepHeights (bars, musicStem, {});
	const auto [low, high] = std::minmax_element (heights.begin() + 8 * beatsPerBar, heights.begin() + 32 * beatsPerBar);
	EXPECT_LT (*high - *low, 5.0) << "the flicker of alternate bars moves the height";
	for (size_t beat = 1; beat < heights.size(); ++beat)
		EXPECT_LT (std::abs (heights[beat] - heights[beat - 1]), brightSweepMaxDegrees / beatsPerBar) << "beat " << beat;
}

TEST (Brightness, ARisingBrightnessBeforeADropLiftsTheHeightStepByStepAndTheDropEndsIt)
{
	const auto bars = buildUpBars();
	const int drop = 32 * beatsPerBar;
	const auto plain = sweepHeights (bars, musicStem, {});
	const auto lifted = sweepHeights (bars, musicStem, { drop });
	for (int beat = 24 * beatsPerBar + 1; beat < drop; ++beat)
		EXPECT_GE (lifted[(size_t) beat], lifted[(size_t) beat - 1]) << "the lift falls back at beat " << beat;
	EXPECT_GE (lifted[(size_t) drop - 1] - plain[(size_t) drop - 1], buildUpLiftDegrees - 1.0);
	EXPECT_LE (lifted[(size_t) drop - 1], brightTopDegrees);
	for (int beat = drop; beat < 48 * beatsPerBar; ++beat)
		EXPECT_LT (lifted[(size_t) beat], 5.0) << "beat " << beat << ": the drop ends the lift (and the build-up's brightness)";
	for (int beat = 0; beat < 16 * beatsPerBar; ++beat)
		EXPECT_EQ (lifted[(size_t) beat], plain[(size_t) beat]) << "beat " << beat;
}

TEST (Brightness, ADropAfterSteadyBrightnessLiftsNothing)
{
	auto bars = loudBars (48);
	centroid (bars, musicStem, 0, 48, 800.0);
	centroid (bars, musicStem, 40, 48, 1600.0);
	EXPECT_EQ (sweepHeights (bars, musicStem, { 32 * beatsPerBar }), sweepHeights (bars, musicStem, {}));
}

TEST (Brightness, SweepPiecesFollowTheHeightsAndEachStartsWhereTheLastEnded)
{
	const auto bars = buildUpBars();
	const int drop = 32 * beatsPerBar;
	const auto heights = sweepHeights (bars, musicStem, { drop });
	const auto chain = sweepsOver ({ { 0, drop } }, musicStem, 127.0, seedOfBeat, heights);
	ASSERT_FALSE (chain.empty());
	EXPECT_NEAR (chain.front().elevation, heights[0], 0.1);
	EXPECT_NEAR (sweepEndElevation (chain.back()), heights[(size_t) drop - 1], 2.5);
	EXPECT_GT (sweepEndElevation (chain.back()), chain.front().elevation + buildUpLiftDegrees);
	for (size_t i = 0; i < chain.size(); ++i)
	{
		EXPECT_LE (chain[i].bars, brightPieceMaxBars);
		const double length = chain[i].bars * beatsPerBar;
		EXPECT_NEAR (playedElevation (chain[i], 0.0), chain[i].elevation, 0.01) << "piece " << i;
		EXPECT_NEAR (playedElevation (chain[i], length - 1e-6), sweepEndElevation (chain[i]), 0.05) << "piece " << i;
		if (i > 0)
			EXPECT_EQ (chain[i].elevation, sweepEndElevation (chain[i - 1])) << "a jump at the seam into piece " << i;
	}
}

TEST (Brightness, ASweepOverSteadyBrightnessHoldsItsHeightWithOnlyASmallWave)
{
	auto bars = loudBars (32);
	centroid (bars, musicStem, 0, 16, 300.0);
	centroid (bars, musicStem, 16, 32, 2400.0);
	const auto heights = sweepHeights (bars, musicStem, {});
	const auto chain = sweepsOver ({ { 0, 8 * beatsPerBar } }, musicStem, 127.0, seedOfBeat, heights);
	ASSERT_FALSE (chain.empty());
	for (const auto& piece : chain)
	{
		EXPECT_EQ (sweepEndElevation (piece), piece.elevation);
		EXPECT_LE (piece.depth, sweepDepthMaxDegrees * brightWaveShare + 1e-9);
	}
}

TEST (Brightness, AVoicePlaceTakesItsHeightFromTheBrightnessThere)
{
	auto bars = loudBars (32);
	centroid (bars, vocalsStem, 0, 16, 300.0);
	centroid (bars, vocalsStem, 16, 32, 2400.0);
	std::vector<Place> places { { vocalsStem, 8.0 * beatsPerBar, 2.0 }, { vocalsStem, 24.0 * beatsPerBar, 2.0 } };
	spreadPlaces (places, [] (const Place& p) { return seedOfBeat (p.stem, p.beat); }, &bars);
	EXPECT_LE (places[0].elevation, placeBrightJitterDegrees);
	EXPECT_GE (places[1].elevation, placeMaxElevationDegrees - placeBrightJitterDegrees);
	EXPECT_LE (places[1].elevation, placeMaxElevationDegrees);
}

TEST (Brightness, PlacesWithoutCentroidsAreSpreadAsBefore)
{
	const auto bars = loudBars (32);
	std::vector<Place> places { { vocalsStem, 8.0 * beatsPerBar, 2.0 }, { vocalsStem, 24.0 * beatsPerBar, 2.0 } };
	auto before = places;
	const auto seed = [] (const Place& p) { return seedOfBeat (p.stem, p.beat); };
	spreadPlaces (before, seed);
	spreadPlaces (places, seed, &bars);
	EXPECT_EQ (places, before);
}

TEST (Brightness, ADropsCrossEntersAtTheBrightnessOfTheDropNotAtTheBuildUpsHeight)
{
	const auto bars = buildUpBars();
	const auto entry = dropEntry (bars, 32, 0);
	ASSERT_EQ (entry.shape, Shape::ping);
	ASSERT_TRUE (entry.height.base.has_value());
	EXPECT_NEAR (*entry.height.base, sweepHeights (bars, musicStem, { 32 * beatsPerBar })[32 * beatsPerBar], 0.1);
	EXPECT_LT (*entry.height.base, 5.0) << "after the build-up the music is as dark as before it";
	EXPECT_FALSE (dropEntry (loudBars (48), 32, 0).height.base.has_value());
}

TEST (Brightness, NoSweepWaveCarriesTheHeightAboveTheTop)
{
	// A long build-up holds at the top for bars: the small wave on top of it must not climb past brightTopDegrees.
	auto bars = loudBars (64);
	centroid (bars, musicStem, 0, 64, 500.0);
	for (int beat = 32 * beatsPerBar; beat < 48 * beatsPerBar; ++beat)
		bars.centroidPerBeat[musicStem][(size_t) beat] = beat < 40 * beatsPerBar ? 500.0 * std::pow (4.0, (beat - 32.0 * beatsPerBar) / (8.0 * beatsPerBar)) : 2000.0;
	const int drop = 48 * beatsPerBar;
	const auto heights = sweepHeights (bars, musicStem, { drop });
	const auto chain = sweepsOver ({ { 0, drop } }, musicStem, 127.0, seedOfBeat, heights);
	double highest = 0.0;
	for (const auto& piece : chain)
		for (double t = 0.0; t < piece.bars * beatsPerBar; t += 0.25)
			highest = std::max (highest, playedElevation (piece, t));
	EXPECT_GE (highest, brightTopDegrees - 1.0);
	EXPECT_LE (highest, brightTopDegrees + 0.01);
}

TEST (Brightness, TheAverageDoesNotReachAcrossADrop)
{
	// After the drop the music is as dark as before the build-up from the drop's first beat on: the average stops at the
	// drop, so the sweep after it does not start from the build-up's brightness, nor does the build-up sag into the drop.
	const auto bars = buildUpBars();
	const int drop = 32 * beatsPerBar;
	const auto heights = sweepHeights (bars, musicStem, { drop });
	EXPECT_EQ (heights[(size_t) drop], heights[(size_t) drop + brightSmoothBeats]);
	EXPECT_LT (heights[(size_t) drop], 5.0);
	const auto plain = sweepHeights (bars, musicStem, {});
	EXPECT_GT (plain[(size_t) drop], heights[(size_t) drop] + 10.0) << "without the drop the average reaches back";
}

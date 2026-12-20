// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// What every rule set's shots are held to before they are written (2026-12-20): no shot lands where its stem is
// silent, and the tops (drums: hats, percussion, kick, snare) carry no surface or melody, so they never ORBIT or RISE.
#include <gtest/gtest.h>

#include "EventRules/Constants.h"
#include "EventRules/RuleConstants.h"
#include "EventRules/StemRoles.h"

namespace eventrules
{
	void PrintTo (const Shot& s, std::ostream* os);   // EventRulesRules.cpp
}

using namespace eventrules;

namespace
{
	constexpr double loud = -15.0, silent = -90.0;
	constexpr int barCount = 16;

	// Every stem loud in every bar and beat.
	Bars loudBars (bool withBeats = true)
	{
		Bars bars;
		for (int s = 0; s < Bars::stems; ++s)
		{
			bars.level[(size_t) s].assign (barCount, loud);
			bars.bright[(size_t) s].assign (barCount, loud - 20.0);
			if (withBeats)
				bars.beatLevel[(size_t) s].assign (barCount * beatsPerBar, loud);
		}
		bars.flux.assign (barCount, 1.0);
		return bars;
	}

	Shot shotOf (int stem, double beat, Shape shape, double bars)
	{
		Shot s { stem, beat, shape, bars, false };
		s.seed = 42;
		return s;
	}
}

TEST (StemRoles, TheTopsNeverOrbitTheirOrbitBecomesACrossOnTheSamePlace)
{
	auto orbit = shotOf (topsStem, 32.0, Shape::orbit, 8.0);
	orbit.speed = a3t::NoteValue::fourBars;
	const auto kept = keepToTheStems ({ orbit }, nullptr);
	ASSERT_EQ (kept.size(), 1u);
	EXPECT_EQ (kept[0].shape, Shape::ping);
	EXPECT_EQ (kept[0].stem, topsStem);
	EXPECT_EQ (kept[0].beat, 32.0);
	EXPECT_EQ (kept[0].bars, 8.0);
	EXPECT_EQ (kept[0].seed, 42u);
	EXPECT_FALSE (kept[0].speed.has_value()) << "a lap's note value is no hop's: the CROSS hops a beat";
}

TEST (StemRoles, TheTopsNeverRiseTheirRiseBecomesAScatOnTheSamePlace)
{
	const auto kept = keepToTheStems ({ shotOf (topsStem, 16.0, Shape::rise, 4.0) }, nullptr);
	ASSERT_EQ (kept.size(), 1u);
	EXPECT_EQ (kept[0].shape, Shape::scat);
	EXPECT_EQ (kept[0].beat, 16.0);
	EXPECT_EQ (kept[0].bars, 4.0);
}

TEST (StemRoles, TheTopsCrossAndScatAndTheOtherStemsShapesStay)
{
	std::vector<Shot> shots { shotOf (topsStem, 8.0, Shape::ping, 1.0), shotOf (topsStem, 16.0, Shape::scat, 1.0) };
	for (const int stem : { floorStem, musicStem, vocalsStem })
		for (const auto shape : { Shape::orbit, Shape::rise })
			shots.push_back (shotOf (stem, 24.0, shape, 4.0));
	EXPECT_EQ (keepToTheStems (shots, nullptr), shots);
}

TEST (StemRoles, NoShotLandsOnABeatItsStemIsSilentOn)
{
	auto bars = loudBars();
	bars.beatLevel[(size_t) musicStem][20] = silent;
	bars.beatLevel[(size_t) vocalsStem][21] = silent;
	const std::vector<Shot> shots { shotOf (musicStem, 20.0, Shape::orbit, 4.0), shotOf (vocalsStem, 20.0, Shape::scat, 1.0),
									shotOf (musicStem, 24.0, Shape::orbit, 4.0) };
	const auto kept = keepToTheStems (shots, &bars);
	ASSERT_EQ (kept.size(), 2u);
	EXPECT_EQ (kept[0], shots[1]) << "the vocals sound on beat 20; their silent beat 21 is not where the shot lands";
	EXPECT_EQ (kept[1], shots[2]);
}

TEST (StemRoles, ABeatJustBelowTheSilenceThresholdIsSilentOneAtItIsNot)
{
	auto bars = loudBars();
	bars.beatLevel[(size_t) musicStem][8] = stemSilentBelowDb - 0.01;
	bars.beatLevel[(size_t) musicStem][12] = stemSilentBelowDb;
	const auto kept = keepToTheStems ({ shotOf (musicStem, 8.0, Shape::scat, 1.0), shotOf (musicStem, 12.0, Shape::scat, 1.0) }, &bars);
	ASSERT_EQ (kept.size(), 1u);
	EXPECT_EQ (kept[0].beat, 12.0);
}

TEST (StemRoles, ACrossOnBeatThreeOfABarIsJudgedOnThatBeat)
{
	auto bars = loudBars();
	bars.beatLevel[(size_t) vocalsStem][16] = silent;   // the bar's one is silent, its beat 3 is not
	const auto kept = keepToTheStems ({ shotOf (vocalsStem, 18.0, Shape::ping, 1.0) }, &bars);
	EXPECT_EQ (kept.size(), 1u);
}

TEST (StemRoles, WithoutBeatLevelsTheBarDecides)
{
	auto bars = loudBars (false);
	bars.level[(size_t) musicStem][5] = silent;
	const auto kept = keepToTheStems ({ shotOf (musicStem, 22.0, Shape::scat, 1.0), shotOf (musicStem, 24.0, Shape::scat, 1.0) }, &bars);
	ASSERT_EQ (kept.size(), 1u);
	EXPECT_EQ (kept[0].beat, 24.0);
}

TEST (StemRoles, ASilentTopsOrbitIsDroppedNotTurned)
{
	auto bars = loudBars();
	bars.beatLevel[(size_t) topsStem][4] = silent;
	EXPECT_TRUE (keepToTheStems ({ shotOf (topsStem, 4.0, Shape::orbit, 4.0) }, &bars).empty());
}

TEST (StemRoles, AShotBeyondTheMeasuredBeatsIsNotJudged)
{
	const auto bars = loudBars();
	const std::vector<Shot> shots { shotOf (musicStem, barCount * beatsPerBar + 4.0, Shape::scat, 1.0) };
	EXPECT_EQ (keepToTheStems (shots, &bars), shots);
}

TEST (StemRoles, SilentOnAsksTheBeatThenTheBar)
{
	auto bars = loudBars();
	bars.beatLevel[(size_t) floorStem][3] = silent;
	EXPECT_TRUE (silentOn (bars, floorStem, 3.0));
	EXPECT_TRUE (silentOn (bars, floorStem, 3.9)) << "the beat a shot lands in";
	EXPECT_FALSE (silentOn (bars, floorStem, 4.0));
	EXPECT_FALSE (silentOn (bars, floorStem, -1.0)) << "before the grid nothing is measured";
}

// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "EventRules/Heights.h"
#include "EventRules/RuleConstants.h"
#include "MotionLite.h"

using namespace eventrules;

namespace
{
	// The lengths a shot can have (the editor's length tile). A height's rate is the RATE pot's: SHOT (unset, one wave
	// across the shot) or a note value.
	const std::vector<double> shotLengths { 0.25, 0.5, 1, 2, 4, 8 };
	using a3t::NoteValue;
	constexpr std::optional<NoteValue> acrossTheShot = std::nullopt;

	Height height (std::optional<float> base, std::optional<float> depth, std::optional<NoteValue> rate, bool invert)
	{
		Height h;
		h.base = base;
		h.depth = depth;
		h.rate = rate;
		h.invert = invert;
		return h;
	}

	motionlite::ElevationMod modOf (const Height& h)
	{
		motionlite::ElevationMod mod;
		mod.base = h.base;
		mod.depth = h.depth;
		mod.rate = h.rate;
		mod.invert = h.invert;
		return mod;
	}

	struct Builder
	{
		const char* name;
		Height (*make) (double);
		motionlite::Shape shape;
	};
	const std::array<Builder, 4> builders { Builder { "dropSwell", dropSwell, motionlite::Shape::ping },
											Builder { "rollLift", rollLift, motionlite::Shape::orbit },
											Builder { "buildUpRise", buildUpRise, motionlite::Shape::rise },
											Builder { "breakdownSink", breakdownSink, motionlite::Shape::rise } };
}

TEST (EventRulesHeights, TheRateIsOneWavePerItsBarsAndShotWhenTheWaveIsTheShot)
{
	EXPECT_EQ (acrossTheShot, heightRateFor (4, 1, 4));
	EXPECT_EQ (NoteValue::fourBars, heightRateFor (8, 1, 4));
	EXPECT_EQ (NoteValue::fourBars, heightRateFor (16, 1, 4));
	EXPECT_EQ (NoteValue::fourBars, heightRateFor (2, 0.5, 2));
	EXPECT_EQ (acrossTheShot, heightRateFor (1, 1, 1));
	EXPECT_EQ (NoteValue::half, heightRateFor (2, 4, 2));
}

TEST (EventRulesHeights, ADropSwellsOncePerPhrase)
{
	EXPECT_EQ (height (std::nullopt, 60.0f, acrossTheShot, false), dropSwell (4));
	EXPECT_EQ (height (std::nullopt, 60.0f, NoteValue::fourBars, false), dropSwell (8));
}

TEST (EventRulesHeights, AShotShorterThanAPhraseSwellsOnceAsSlowly)
{
	// One whole wave, so it ends at home, shallower in proportion: the height moves as fast as on a phrase.
	EXPECT_EQ (height (std::nullopt, 15.0f, acrossTheShot, false), dropSwell (1));
	EXPECT_EQ (height (std::nullopt, 30.0f, acrossTheShot, false), dropSwell (2));
	EXPECT_EQ (height (std::nullopt, 7.5f, acrossTheShot, false), dropSwell (0.5));
}

TEST (EventRulesHeights, ARollLiftsUpToItsEnd)
{
	// Half a wave across the roll: one wave every twice its bars.
	EXPECT_EQ (height (std::nullopt, 30.0f, NoteValue::twoBars, false), rollLift (1));
	EXPECT_EQ (height (std::nullopt, 30.0f, NoteValue::fourBars, false), rollLift (2));
	EXPECT_EQ (height (std::nullopt, 30.0f, NoteValue::eightBars, false), rollLift (4));
}

TEST (EventRulesHeights, ABuildUpClimbsHigherThanTheOwnRise)
{
	EXPECT_EQ (height (std::nullopt, 80.0f, acrossTheShot, false), buildUpRise (8));
	EXPECT_GT (buildUpRiseDegrees, 60.0);   // motionlite's riseTop: RISE's own climb
}

TEST (EventRulesHeights, ABreakdownSinksGentlyToTheHorizonAndNoLower)
{
	EXPECT_EQ (height (15.0f, 15.0f, acrossTheShot, true), breakdownSink (8));
}

TEST (EventRulesHeights, NoHeightIsBelowTheHorizonOrAboveTheZenith)
{
	for (const auto& builder : builders)
		for (const double bars : shotLengths)
		{
			const auto h = builder.make (bars);
			SCOPED_TRACE (std::string (builder.name) + " " + std::to_string (bars));
			ASSERT_TRUE (h.depth.has_value());
			EXPECT_GE (*h.depth, 0.0f);
			EXPECT_GE (h.base.value_or (0.0f), 0.0f);
			EXPECT_LE (h.base.value_or (0.0f) + *h.depth, heightMaxDegrees);
			// A sink names where it starts: from the horizon, an unset base would have nowhere to go.
			if (h.invert)
			{
				ASSERT_TRUE (h.base.has_value());
				EXPECT_GE (*h.base - *h.depth, 0.0f);
			}
		}
}

TEST (EventRulesHeights, ThePlayedHeightStaysBetweenHorizonAndZenithAndEndsWhereItStarted)
{
	for (const auto& builder : builders)
		for (const double bars : shotLengths)
			for (const float homeElevation : { 0.0f, 30.0f, 80.0f })
			{
				SCOPED_TRACE (std::string (builder.name) + " " + std::to_string (bars) + " home " + std::to_string (homeElevation));
				const spatial::Pose home { 0.0f, homeElevation, 60.0f };
				const auto mod = modOf (builder.make (bars));
				const double length = bars * 4.0;
				float lowest = 90.0f, highest = 0.0f;
				for (double t = 0.0; t < length; t += 1.0 / 16.0)
				{
					const auto pose = motionlite::shapePose (builder.shape, home, t, length, 42, false, std::nullopt, mod);
					lowest = std::min (lowest, pose.elevation);
					highest = std::max (highest, pose.elevation);
				}
				EXPECT_GE (lowest, 0.0f);
				EXPECT_LE (highest, 90.0f);
				// The waves that start at home end there: no jump when the shot ends.
				if (! mod.base && builder.shape != motionlite::Shape::rise && builder.make != rollLift)
					EXPECT_NEAR (motionlite::shapePose (builder.shape, home, length - 1e-6, length, 42, false, std::nullopt, mod).elevation,
								 homeElevation, 0.01f);
			}
}

TEST (EventRulesHeights, ABreakdownSinkTouchesTheHorizon)
{
	const auto mod = modOf (breakdownSink (8));
	const spatial::Pose home { 0.0f, 0.0f, 60.0f };
	// RISE sinks over all but its last four beats: at beat 28 of 32 it is at the bottom.
	EXPECT_NEAR (motionlite::shapePose (motionlite::Shape::rise, home, 28.0, 32.0, 1, false, std::nullopt, mod).elevation, 0.0f, 0.01f);
	EXPECT_NEAR (motionlite::shapePose (motionlite::Shape::rise, home, 0.0, 32.0, 1, false, std::nullopt, mod).elevation, 15.0f, 0.01f);
}

TEST (EventRulesHeights, EveryWaveIsAsLongAsTheRuleMeansExactly)
{
	// The note value is not rounded: each wave lasts what the rule says, on every length a shot of its kind has
	// (a roll is at most 4 bars, a3-tunes' longestRollBars; its wave twice that, the longest note value).
	struct Case
	{
		Height (*make) (double);
		double longestBars;
		double (*waveBars) (double);
	};
	const std::array<Case, 4> cases { Case { dropSwell, 8, [] (double bars) { return std::min (bars, heightPhraseBars); } },
									  Case { rollLift, 4, [] (double bars) { return 2.0 * bars; } },
									  Case { buildUpRise, 8, [] (double bars) { return bars; } },
									  Case { breakdownSink, 8, [] (double bars) { return bars; } } };
	for (const auto& c : cases)
		for (const double bars : shotLengths)
		{
			if (bars > c.longestBars)
				continue;
			const auto rate = c.make (bars).rate;
			const double waveBeats = rate ? a3t::lengthInBeats (*rate) : bars * 4.0;
			EXPECT_DOUBLE_EQ (c.waveBars (bars) * 4.0, waveBeats) << bars;
		}
}

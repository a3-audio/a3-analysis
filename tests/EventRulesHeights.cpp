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
	// The lengths a shot can have (the editor's length tile) and the RATE pot's steps.
	const std::vector<double> shotLengths { 0.25, 0.5, 1, 2, 4, 8 };
	const std::vector<double> rateSteps { 0.25, 0.5, 1, 2, 4 };

	Height height (std::optional<float> base, std::optional<float> depth, double rate, bool invert)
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

TEST (EventRulesHeights, TheRateIsTheCyclesAcrossTheShot)
{
	EXPECT_EQ (1.0, heightRateFor (4, 1, 4));
	EXPECT_EQ (2.0, heightRateFor (8, 1, 4));
	EXPECT_EQ (4.0, heightRateFor (16, 1, 4));
	EXPECT_EQ (0.5, heightRateFor (2, 0.5, 2));
	EXPECT_EQ (1.0, heightRateFor (1, 1, 1));
}

TEST (EventRulesHeights, ADropSwellsOncePerPhrase)
{
	EXPECT_EQ (height (std::nullopt, 60.0f, 1.0, false), dropSwell (4));
	EXPECT_EQ (height (std::nullopt, 60.0f, 2.0, false), dropSwell (8));
}

TEST (EventRulesHeights, AShotShorterThanAPhraseSwellsOnceAsSlowly)
{
	// One whole wave, so it ends at home, shallower in proportion: the height moves as fast as on a phrase.
	EXPECT_EQ (height (std::nullopt, 15.0f, 1.0, false), dropSwell (1));
	EXPECT_EQ (height (std::nullopt, 30.0f, 1.0, false), dropSwell (2));
	EXPECT_EQ (height (std::nullopt, 7.5f, 1.0, false), dropSwell (0.5));
}

TEST (EventRulesHeights, ARollLiftsUpToItsEnd)
{
	for (const double bars : { 1.0, 2.0, 4.0 })
		EXPECT_EQ (height (std::nullopt, 30.0f, 0.5, false), rollLift (bars)) << bars;
}

TEST (EventRulesHeights, ABuildUpClimbsHigherThanTheOwnRise)
{
	EXPECT_EQ (height (std::nullopt, 80.0f, 1.0, false), buildUpRise (8));
	EXPECT_GT (buildUpRiseDegrees, 60.0);   // motionlite's riseTop: RISE's own climb
}

TEST (EventRulesHeights, ABreakdownSinksGentlyToTheHorizonAndNoLower)
{
	EXPECT_EQ (height (15.0f, 15.0f, 1.0, true), breakdownSink (8));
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
			EXPECT_NE (std::find (rateSteps.begin(), rateSteps.end(), h.rate), rateSteps.end()) << h.rate;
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
					const auto pose = motionlite::shapePose (builder.shape, home, t, length, 42, false, 1.0, mod);
					lowest = std::min (lowest, pose.elevation);
					highest = std::max (highest, pose.elevation);
				}
				EXPECT_GE (lowest, 0.0f);
				EXPECT_LE (highest, 90.0f);
				// The waves that start at home end there: no jump when the shot ends.
				if (! mod.base && builder.shape != motionlite::Shape::rise && builder.make != rollLift)
					EXPECT_NEAR (motionlite::shapePose (builder.shape, home, length - 1e-6, length, 42, false, 1.0, mod).elevation,
								 homeElevation, 0.01f);
			}
}

TEST (EventRulesHeights, ABreakdownSinkTouchesTheHorizon)
{
	const auto mod = modOf (breakdownSink (8));
	const spatial::Pose home { 0.0f, 0.0f, 60.0f };
	// RISE sinks over all but its last four beats: at beat 28 of 32 it is at the bottom.
	EXPECT_NEAR (motionlite::shapePose (motionlite::Shape::rise, home, 28.0, 32.0, 1, false, 1.0, mod).elevation, 0.0f, 0.01f);
	EXPECT_NEAR (motionlite::shapePose (motionlite::Shape::rise, home, 0.0, 32.0, 1, false, 1.0, mod).elevation, 15.0f, 0.01f);
}

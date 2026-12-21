// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Rules v5's variety guard (2026-12-21): no stem moves the same way more than varietyMaxRepeats times in a row --
// "nothing is more boring than a track that keeps moving the same way" (mj-playbook section 7).
#include <gtest/gtest.h>

#include "EventRules/Constants.h"
#include "EventRules/RuleConstants.h"
#include "EventRules/Variety.h"

namespace eventrules
{
	void PrintTo (const Shot& s, std::ostream* os);   // EventRulesRules.cpp
}

using namespace eventrules;

namespace
{
	std::vector<Shot> inARow (int stem, Shape shape, int count, bool reversed = false)
	{
		std::vector<Shot> shots;
		for (int i = 0; i < count; ++i)
			shots.push_back ({ stem, 16.0 * i, shape, 1.0, reversed });
		return shots;
	}
}

TEST (Variety, TheLongestRunCountsShapeAndDirectionPerStem)
{
	auto shots = inARow (2, Shape::orbit, 3);
	shots.push_back ({ 2, 100.0, Shape::orbit, 1.0, true });
	shots.push_back ({ 3, 8.0, Shape::orbit, 1.0, false });   // another stem does not break nor join the run
	EXPECT_EQ (3, longestSameRun (shots, 2));
	EXPECT_EQ (1, longestSameRun (shots, 3));
	EXPECT_EQ (0, longestSameRun (shots, 0));
}

TEST (Variety, TheFourthOrbitTheSameWayTurnsTheOtherWay)
{
	const auto varied = varyRuns (inARow (2, Shape::orbit, 8));
	ASSERT_EQ (8u, varied.size());
	EXPECT_FALSE (varied[2].reversed);
	EXPECT_TRUE (varied[3].reversed);
	EXPECT_LE (longestSameRun (varied, 2), varietyMaxRepeats);
}

TEST (Variety, TheFourthCrossRunsBackwards)
{
	const auto varied = varyRuns (inARow (3, Shape::ping, 4));
	EXPECT_TRUE (varied[3].reversed);
	EXPECT_EQ (Shape::ping, varied[3].shape);
}

TEST (Variety, TheFourthScatBecomesACrossAtTheSameSpeed)
{
	// A SCAT has no direction: the other hit shape takes it, both allowed on every stem.
	auto shots = inARow (topsStem, Shape::scat, 4);
	for (auto& s : shots)
		s.speed = a3t::NoteValue::sixteenth;
	const auto varied = varyRuns (shots);
	EXPECT_EQ (Shape::ping, varied[3].shape);
	EXPECT_EQ (std::optional { a3t::NoteValue::sixteenth }, varied[3].speed);
	EXPECT_LE (longestSameRun (varied, topsStem), varietyMaxRepeats);
}

TEST (Variety, ARiseStaysItIsAnsweringABuildUp)
{
	const auto shots = inARow (2, Shape::rise, 4);
	EXPECT_EQ (shots, varyRuns (shots));
}

TEST (Variety, ShotsComeBackInTheirOrder)
{
	std::vector<Shot> shots { { 3, 40.0, Shape::orbit, 1.0, false }, { 2, 0.0, Shape::orbit, 1.0, false } };
	const auto varied = varyRuns (shots);
	EXPECT_EQ (shots, varied);
}

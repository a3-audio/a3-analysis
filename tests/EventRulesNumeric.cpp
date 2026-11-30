// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "EventRules/Bars.h"
#include "EventRules/Constants.h"
#include "EventRules/Numeric.h"

using namespace eventrules;

// Python's arithmetic by hand; tests/EventRulesGolden.cpp checks the same against the Python's output.

TEST (EventRulesNumeric, RoundGoesHalfToEven)
{
	EXPECT_EQ (0.0, roundHalfEven (0.5));
	EXPECT_EQ (2.0, roundHalfEven (1.5));
	EXPECT_EQ (2.0, roundHalfEven (2.5));
	EXPECT_EQ (4.0, roundHalfEven (4.5));
	EXPECT_EQ (-2.0, roundHalfEven (-2.5));
	EXPECT_EQ (-4.0, roundHalfEven (-3.7));
	EXPECT_EQ (0.0, roundHalfEven (0.49999999999999994));
	EXPECT_EQ (3.0, roundHalfEven (2.5000000000000004));
}

TEST (EventRulesNumeric, FloorDivisionRoundsDown)
{
	EXPECT_EQ (-1, floorDiv (-1LL, 4LL));
	EXPECT_EQ (-3, floorDiv (-9LL, 4LL));
	EXPECT_EQ (-3, floorDiv (9LL, -4LL));
	EXPECT_EQ (2, floorDiv (9LL, 4LL));
	EXPECT_EQ (2, floorDiv (-9LL, -4LL));
	EXPECT_EQ (-2.0, floorDiv (-7.5, 4.0));
}

TEST (EventRulesNumeric, TheRemainderTakesTheDivisorsSign)
{
	EXPECT_EQ (3, floorMod (-1LL, 4LL));
	EXPECT_EQ (7, floorMod (-9LL, 8LL));
	EXPECT_EQ (-3, floorMod (9LL, -4LL));
	EXPECT_EQ (0, floorMod (-8LL, 4LL));
	EXPECT_EQ (0.5, floorMod (-7.5, 4.0));
	EXPECT_TRUE (std::signbit (floorMod (0.0, -4.0)));   // Python: 0.0 % -4.0 == -0.0
}

TEST (EventRulesNumeric, TheSumIsCompensated)
{
	EXPECT_EQ (2.0, neumaierSum ({ 1.0, 1e100, 1.0, -1e100 }));   // a plain loop gives 0
	EXPECT_EQ (1.0, neumaierSum (std::vector<double> (10, 0.1)));    // a plain loop gives 0.9999999999999999
	EXPECT_EQ (0.0, neumaierSum (std::vector<double> {}));
	EXPECT_EQ (std::numeric_limits<double>::infinity(), neumaierSum ({ 1e308, 1e308 }));   // no NaN from the correction
}

TEST (EventRulesNumeric, APercentileTakesTheRoundedIndex)
{
	// round(0.75 * 6) = round(4.5) = 4, not 5
	EXPECT_EQ (5.0, percentile ({ 7.0, 1.0, 3.0, 2.0, 5.0, 6.0, 4.0 }, 0.75));
	EXPECT_EQ (3.0, median ({ 4.0, 1.0, 3.0, 2.0 }));            // round(1.5) = 2: the upper middle
	EXPECT_EQ (3.0, median ({ 6.0, 1.0, 3.0, 2.0, 5.0, 4.0 }));  // round(2.5) = 2: the lower middle
	EXPECT_EQ (9.0, percentile ({ 9.0 }, 0.75));
}

TEST (EventRulesNumeric, LevelsSumByPowerWithTheSilenceFloor)
{
	EXPECT_EQ (silenceDb, toDb (0.0));
	EXPECT_EQ (silenceDb, toDb (power (-95.0)));
	EXPECT_EQ (silenceDb, powerSumDb ({}));
	EXPECT_NEAR (-15.0 + 10.0 * std::log10 (4.0), powerSumDb ({ -15.0, -15.0, -15.0, -15.0 }), 1e-12);
	Bars bars;
	bars.level = { std::vector<double> { -15.0 }, { -90.0 }, { -90.0 }, { -15.0 } };
	bars.bright = { std::vector<double> { -35.0 }, { -90.0 }, { -90.0 }, { -90.0 } };
	bars.flux = { 1.0 };
	EXPECT_EQ (1, bars.count());
	EXPECT_FALSE (bars.hasBeats());
	EXPECT_EQ (powerSumDb ({ -15.0, -90.0, -90.0, -15.0 }), bars.totalLevel (0));
	EXPECT_EQ (powerSumDb ({ -35.0, -90.0, -90.0, -90.0 }), bars.totalBright (0));
}

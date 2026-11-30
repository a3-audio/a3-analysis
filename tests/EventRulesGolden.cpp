// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "EventRules/Constants.h"
#include "EventRules/Numeric.h"
#include "EventRulesGolden.h"

using namespace eventrules;

// StemDeck's passages.py against the C++, on the fixtures generate_passages.py wrote.

TEST (EventRulesGolden, TheFixtureIsThere)
{
	ASSERT_TRUE (golden::fixture().isObject()) << "tests/golden/passages.json missing or unreadable";
	EXPECT_GT (golden::fixture()["cases"].size(), 100);
}

TEST (EventRulesGolden, TheConstantsAreThePythons)
{
	const auto& c = golden::fixture()["constants"];
	const auto real = [&] (const char* name) { return golden::hex (c[name]); };
	const auto whole = [&] (const char* name) { return (int) c[name]; };
	EXPECT_EQ (real ("SILENCE_DB"), silenceDb);
	EXPECT_EQ (real ("AUDIBLE_FLOOR_DB"), audibleFloorDb);
	EXPECT_EQ (real ("MASKED_BELOW_DB"), maskedBelowDb);
	EXPECT_EQ (real ("REFERENCE_PERCENTILE"), referencePercentile);
	EXPECT_EQ (real ("QUIET_BELOW_REFERENCE_DB"), quietBelowReferenceDb);
	EXPECT_EQ (real ("SOLO_SHARE"), soloShare);
	EXPECT_EQ (real ("HIGHS_ONLY_SHARE"), highsOnlyShare);
	EXPECT_EQ (whole ("MIN_PASSAGE_BARS"), minPassageBars);
	EXPECT_EQ (real ("BUILD_RISE_DB"), buildRiseDb);
	EXPECT_EQ (real ("BUILD_BRIGHT_RISE_DB"), buildBrightRiseDb);
	EXPECT_EQ (real ("BUILD_DIP_DB"), buildDipDb);
	EXPECT_EQ (real ("BUILD_STEM_RISE_DB"), buildStemRiseDb);
	EXPECT_EQ (whole ("BUILD_MAX_BARS"), buildMaxBars);
	EXPECT_EQ (whole ("FILL_PHRASE_BARS"), fillPhraseBars);
	EXPECT_EQ (real ("FILL_SPIKE_RATIO"), fillSpikeRatio);
	EXPECT_EQ (whole ("FILL_LOOKBACK_BARS"), fillLookbackBars);
	EXPECT_EQ (whole ("MIN_GROOVE_BARS"), minGrooveBars);
	EXPECT_EQ (whole ("ENTRY_REST_BARS"), entryRestBars);
	EXPECT_EQ (whole ("ENTRY_CONFIRM_BARS"), entryConfirmBars);
	EXPECT_EQ (real ("GAP_BELOW_REFERENCE_DB"), gapBelowReferenceDb);
	EXPECT_EQ (whole ("GAP_MAX_BEATS"), gapMaxBeats);
	ASSERT_EQ (c["GAP_PATTERN_BARS"].size(), (int) gapPatternBars.size());
	for (int i = 0; i < (int) gapPatternBars.size(); ++i)
		EXPECT_EQ ((int) c["GAP_PATTERN_BARS"][i], gapPatternBars[(size_t) i]);
	EXPECT_EQ (real ("HATS_PRESENT_DB"), hatsPresentDb);
	EXPECT_EQ (whole ("HATS_MIN_BARS"), hatsMinBars);
	EXPECT_EQ (whole ("FLOOR"), floorStem);
	EXPECT_EQ (whole ("TOPS"), topsStem);
	EXPECT_EQ (whole ("BEATS_PER_BAR"), beatsPerBar);
}

TEST (EventRulesGolden, SumsAreThePythons)
{
	for (const auto& entry : *golden::fixture()["numeric"]["sum"].getArray())
	{
		const auto values = golden::hexes (entry[0]);
		EXPECT_EQ ("", golden::sameBits (golden::hex (entry[1]), neumaierSum (values))) << entry[0].size() << " values";
	}
}

TEST (EventRulesGolden, PowerSumsAreThePythons)
{
	for (const auto& entry : *golden::fixture()["numeric"]["power_sum_db"].getArray())
		EXPECT_EQ ("", golden::sameBits (golden::hex (entry[1]), powerSumDb (golden::hexes (entry[0]))));
}

TEST (EventRulesGolden, RoundingIsThePythons)
{
	for (const auto& entry : *golden::fixture()["numeric"]["round"].getArray())
		EXPECT_EQ ((double) (juce::int64) entry[1], roundHalfEven (golden::hex (entry[0]))) << entry[0].toString();
}

TEST (EventRulesGolden, PercentilesAreThePythons)
{
	for (const auto& entry : *golden::fixture()["numeric"]["percentile"].getArray())
		EXPECT_EQ ("", golden::sameBits (golden::hex (entry[2]), percentile (golden::hexes (entry[0]), golden::hex (entry[1]))))
			<< entry[0].size() << " values at " << entry[1].toString();
	for (const auto& entry : *golden::fixture()["numeric"]["median"].getArray())
		EXPECT_EQ ("", golden::sameBits (golden::hex (entry[1]), median (golden::hexes (entry[0]))));
}

TEST (EventRulesGolden, FloorDivisionIsThePythons)
{
	for (const auto& entry : *golden::fixture()["numeric"]["floor_int"].getArray())
	{
		const auto a = (long long) (juce::int64) entry[0], b = (long long) (juce::int64) entry[1];
		EXPECT_EQ ((long long) (juce::int64) entry[2], floorDiv (a, b)) << a << " // " << b;
		EXPECT_EQ ((long long) (juce::int64) entry[3], floorMod (a, b)) << a << " % " << b;
	}
	for (const auto& entry : *golden::fixture()["numeric"]["floor_float"].getArray())
	{
		const auto a = golden::hex (entry[0]), b = golden::hex (entry[1]);
		EXPECT_EQ ("", golden::sameBits (golden::hex (entry[2]), floorDiv (a, b))) << a << " // " << b;
		EXPECT_EQ ("", golden::sameBits (golden::hex (entry[3]), floorMod (a, b))) << a << " % " << b;
	}
}

TEST (EventRulesGolden, BarTotalsAreThePythons)
{
	for (const auto& c : *golden::fixture()["cases"].getArray())
	{
		if (c["total_level"].isVoid())
			continue;
		const auto bars = golden::barsOf (c["bars"]);
		const auto levels = golden::hexes (c["total_level"]), brights = golden::hexes (c["total_bright"]);
		for (int bar = 0; bar < bars.count(); ++bar)
		{
			EXPECT_EQ ("", golden::sameBits (levels[(size_t) bar], bars.totalLevel (bar))) << c["name"].toString() << " bar " << bar;
			EXPECT_EQ ("", golden::sameBits (brights[(size_t) bar], bars.totalBright (bar))) << c["name"].toString() << " bar " << bar;
		}
	}
}

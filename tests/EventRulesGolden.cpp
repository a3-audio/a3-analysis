// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <functional>
#include <set>
#include <string>

#include "EventRules/Constants.h"
#include "EventRules/Numeric.h"
#include "EventRules/Passages.h"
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

// --- passages, case by case ----------------------------------------------------------------------

namespace
{
	Kind kindNamed (const juce::String& name)
	{
		for (const auto kind : { Kind::brk, Kind::solo, Kind::highs, Kind::hats, Kind::build, Kind::fill, Kind::ret,
								 Kind::groove, Kind::dropout, Kind::entry })
			if (name == kindName (kind))
				return kind;
		ADD_FAILURE() << "unknown kind " << name;
		return Kind::brk;
	}

	std::string text (const std::vector<Passage>& passages)
	{
		std::string result;
		for (const auto& p : passages)
			result += std::string ("(") + kindName (p.kind) + " " + std::to_string (p.start) + " " + std::to_string (p.end)
					+ " " + std::to_string (p.stem) + ")";
		return result;
	}

	std::vector<Passage> passagesOf (const juce::var& list)
	{
		std::vector<Passage> result;
		for (const auto& p : *list.getArray())
			result.push_back ({ kindNamed (p[0].toString()), (int) p[1], (int) p[2], p[3].isVoid() ? noStem : (int) p[3] });
		return result;
	}

	std::string flags (const std::function<bool (int)>& test, int count)
	{
		std::string result;
		for (int i = 0; i < count; ++i)
			result += test (i) ? '1' : '0';
		return result;
	}

	// Every case of the fixture with its name, its Bars and what the Python found.
	template <class Check>
	void forEachCase (Check check)
	{
		for (const auto& c : *golden::fixture()["cases"].getArray())
		{
			SCOPED_TRACE (c["name"].toString().toStdString());
			check (c, golden::barsOf (c["bars"]));
		}
	}
}

TEST (EventRulesGolden, TheOrderIsThePythons)
{
	const auto& order = golden::fixture()["constants"]["ORDER"];
	ASSERT_EQ (10, order.size());
	for (int i = 0; i < order.size(); ++i)
		EXPECT_EQ (i, (int) kindNamed (order[i].toString()));
}

TEST (EventRulesGolden, PassagesAreThePythons)
{
	forEachCase ([] (const juce::var& c, const Bars& bars)
	{
		EXPECT_EQ (text (passagesOf (c["passages"])), text (findPassages (bars)));
		EXPECT_EQ (text (passagesOf (c["all_passages"])), text (findAllPassages (bars)));
	});
}

TEST (EventRulesGolden, GapsAreThePythons)
{
	forEachCase ([] (const juce::var& c, const Bars& bars)
	{
		std::vector<Gap> expected;
		for (const auto& g : *c["gaps"].getArray())
			expected.push_back ({ (int) g[0], (int) g[1] });
		const auto found = findGaps (bars);
		ASSERT_EQ (expected.size(), found.size());
		for (size_t i = 0; i < found.size(); ++i)
			EXPECT_TRUE (expected[i] == found[i]) << i << ": " << found[i].start << "-" << found[i].end;
	});
}

TEST (EventRulesGolden, ReferencesAreThePythons)
{
	forEachCase ([] (const juce::var& c, const Bars& bars)
	{
		if (c["references"].isVoid())
			return;
		const auto expected = golden::hexes (c["references"]);
		const auto found = references (bars);
		for (int s = 0; s < Bars::stems; ++s)
			EXPECT_EQ ("", golden::sameBits (expected[(size_t) s], found[(size_t) s])) << "stem " << s;
	});
}

TEST (EventRulesGolden, EachFinderIsThePythons)
{
	forEachCase ([] (const juce::var& c, const Bars& bars)
	{
		if (c["references"].isVoid())
			return;
		const auto reference = references (bars);
		const auto breaks = findBreaks (bars, reference);
		const auto returns = findReturns (bars, reference, breaks);
		std::set<int> returnBars;
		for (const auto& p : returns)
			returnBars.insert (p.start);
		const auto builds = findBuilds (bars, returnBars);
		const auto grooves = findGrooves (bars, reference, breaks);
		EXPECT_EQ (text (passagesOf (c["breaks"])), text (breaks));
		EXPECT_EQ (text (passagesOf (c["solos"])), text (findSolos (bars, reference)));
		EXPECT_EQ (text (passagesOf (c["highs"])), text (findHighs (bars, reference)));
		EXPECT_EQ (text (passagesOf (c["hats"])), text (findHats (bars, reference)));
		EXPECT_EQ (text (passagesOf (c["returns"])), text (returns));
		EXPECT_EQ (text (passagesOf (c["builds"])), text (builds));
		EXPECT_EQ (text (passagesOf (c["fills"])), text (findFills (bars)));
		EXPECT_EQ (text (passagesOf (c["grooves"])), text (grooves));
		EXPECT_EQ (text (passagesOf (c["dropouts"])), text (findDropouts (bars, reference, grooves)));
		EXPECT_EQ (text (passagesOf (c["entries"])), text (findEntries (bars)));
		ASSERT_EQ (c["stem_rise"].size(), (int) builds.size());
		for (size_t b = 0; b < builds.size(); ++b)
			for (int s = 0; s < Bars::stems; ++s)
				EXPECT_EQ ("", golden::sameBits (golden::hex (c["stem_rise"][(int) b][s]), stemRise (bars, builds[b], s)));
	});
}

TEST (EventRulesGolden, PerBarAnswersAreThePythons)
{
	forEachCase ([] (const juce::var& c, const Bars& bars)
	{
		if (c["references"].isVoid())
			return;
		for (int s = 0; s < Bars::stems; ++s)
		{
			EXPECT_EQ (c["audible"][s].toString().toStdString(), flags ([&] (int bar) { return audible (bars, s, bar); }, bars.count()));
			EXPECT_EQ (c["sounds"][s].toString().toStdString(), flags ([&] (int bar) { return sounds (bars, s, bar); }, bars.count()));
		}
		EXPECT_EQ (c["highs_only"].toString().toStdString(), flags ([&] (int bar) { return highsOnly (bars, bar); }, bars.count()));
	});
}

TEST (EventRulesGolden, PerBeatAnswersAreThePythons)
{
	int withBeats = 0;
	forEachCase ([&] (const juce::var& c, const Bars& bars)
	{
		if (c["sounds_on_beat"].isVoid())
			return;
		++withBeats;
		const auto beats = (int) bars.beatLevel[0].size();
		for (int s = 0; s < Bars::stems; ++s)
			EXPECT_EQ (c["sounds_on_beat"][s].toString().toStdString(), flags ([&] (int b) { return soundsOnBeat (bars, s, b); }, beats));
		for (const auto& w : *c["audible_during"].getArray())
			EXPECT_EQ (w[2].toString().toStdString(),
					   flags ([&] (int s) { return audibleDuring (bars, s, (int) w[0], (int) w[1]); }, Bars::stems))
				<< "beats " << (int) w[0] << "-" << (int) w[1];
	});
	EXPECT_GT (withBeats, 20);
}

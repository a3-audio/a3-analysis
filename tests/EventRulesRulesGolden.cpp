// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <cstdio>
#include <map>
#include <string>

#include "EventRules/Constants.h"
#include "EventRules/RuleConstants.h"
#include "EventRules/Rules.h"
#include "EventRulesGolden.h"

using namespace eventrules;

// StemDeck's prepare_events.py against the C++, on the fixtures generate_rules.py wrote
// (tests/golden/rules.json: the tests' tracks, the tables, prepare_set; rules_fuzz.json: random tracks).
// Shots compare exactly: stem, beat and bars to the bit, shape, direction, seed.

namespace
{
	const juce::var& rulesFixture()
	{
		static const juce::var parsed = golden::load ("rules.json");
		return parsed;
	}

	const juce::var& fuzzFixture()
	{
		static const juce::var parsed = golden::load ("rules_fuzz.json");
		return parsed;
	}

	Shape shapeNamed (const juce::String& name)
	{
		for (const auto shape : { Shape::orbit, Shape::ping, Shape::rise, Shape::scat })
			if (name == shapeName (shape))
				return shape;
		ADD_FAILURE() << "unknown shape " << name;
		return Shape::orbit;
	}

	std::vector<Shot> shotsOf (const juce::var& list)
	{
		std::vector<Shot> shots;
		for (const auto& e : *list.getArray())
		{
			Shot shot { (int) e[0], golden::hex (e[1]), shapeNamed (e[2].toString()), golden::hex (e[3]), (bool) e[4] };
			if (e.size() > 5)
				shot.seed = std::stoull (e[5].toString().toStdString());
			shots.push_back (shot);
		}
		return shots;
	}

	// One shot a line, the doubles in hex: a mismatch shows the first diverging shot and field.
	std::string text (const std::vector<Shot>& shots)
	{
		std::string result;
		for (const auto& s : shots)
		{
			char line[200];
			std::snprintf (line, sizeof line, "%d %a %s %a %s %llu\n", s.stem, s.beat, shapeName (s.shape), s.bars,
						   s.reversed ? "rev" : "fwd", (unsigned long long) s.seed);
			result += line;
		}
		return result;
	}

	struct RuleCase
	{
		const juce::var& c;
		Bars bars;
		double length, bpm;
	};

	// Every case of both files, with its track's Bars.
	template <class Check>
	void forEachRuleCase (Check check)
	{
		for (const auto* file : { &rulesFixture(), &fuzzFixture() })
		{
			const auto& tracks = (*file)["tracks"];
			for (const auto& c : *(*file)["cases"].getArray())
			{
				SCOPED_TRACE (c["name"].toString().toStdString());
				check (RuleCase { c, golden::barsOf (tracks[(int) c["track"]]), golden::hex (c["length"]), golden::hex (c["bpm"]) });
			}
		}
	}
}

TEST (EventRulesRulesGolden, TheFixturesAreThere)
{
	ASSERT_TRUE (rulesFixture().isObject()) << "tests/golden/rules.json missing or unreadable";
	ASSERT_TRUE (fuzzFixture().isObject()) << "tests/golden/rules_fuzz.json missing or unreadable";
	EXPECT_GT (rulesFixture()["cases"].size(), 100);
	EXPECT_EQ (50, fuzzFixture()["cases"].size());
}

TEST (EventRulesRulesGolden, TheConstantsAreThePythons)
{
	const auto& c = rulesFixture()["constants"];
	const auto real = [&] (const char* name) { return golden::hex (c[name]); };
	const auto whole = [&] (const char* name) { return (int) c[name]; };
	const auto list = [&] (const char* name, auto values)
	{
		ASSERT_EQ (c[name].size(), (int) values.size()) << name;
		for (int i = 0; i < (int) values.size(); ++i)
		{
			const auto& v = c[name][i];
			EXPECT_EQ (v.isString() ? golden::hex (v) : (double) v, (double) values[(size_t) i]) << name << " " << i;
		}
	};
	EXPECT_EQ (whole ("MAX_EVENTS"), maxEvents);
	EXPECT_EQ (real ("MIN_GAP_BEATS"), minGapBeats);
	EXPECT_EQ (whole ("STEMS"), stemCount);
	EXPECT_EQ (whole ("BEATS_PER_BAR"), beatsPerBar);
	EXPECT_EQ (whole ("PHRASE_BARS"), phraseBars);
	EXPECT_EQ (whole ("ORBIT_BARS"), orbitBars);
	EXPECT_EQ (whole ("PING_BARS"), pingBars);
	EXPECT_EQ (whole ("FLOOR_STEM"), floorStem);
	list ("MOVING_STEMS", movingStems);
	EXPECT_EQ (whole ("PING_BEAT_IN_BAR"), pingBeatInBar);
	list ("ORBIT_LAPS", orbitLaps);
	EXPECT_EQ (real ("LAP_SECONDS_TARGET"), lapSecondsTarget);
	EXPECT_EQ (real ("SLOW_LAP_SECONDS"), slowLapSeconds);
	EXPECT_EQ (whole ("RISE_MAX_BARS"), riseMaxBars);
	EXPECT_EQ (whole ("SOUND_TOLERANCE_BARS"), soundToleranceBars);
	EXPECT_EQ (real ("SOUND_TOLERANCE_SHARE"), soundToleranceShare);
	EXPECT_EQ (whole ("END_GUARD_BARS"), endGuardBars);
	list ("BAR_LENGTHS", barLengths);
	EXPECT_EQ (whole ("SOUND_BRIDGE_BARS"), soundBridgeBars);
	EXPECT_EQ (whole ("ENTRY_LEAD_BEATS"), entryLeadBeats);
	EXPECT_EQ (whole ("TOPS"), topsStem);
	EXPECT_EQ (whole ("MUSIC"), musicStem);
	EXPECT_EQ (whole ("VOCALS"), vocalsStem);
	EXPECT_EQ (whole ("ROLE_PHRASE_BARS"), rolePhraseBars);
	EXPECT_EQ (whole ("ACCENT_BARS"), accentBars);
	EXPECT_EQ (whole ("TOPS_TURN_EVERY_PHRASES"), topsTurnEveryPhrases);
	EXPECT_EQ (whole ("VOCAL_ENTRY_BARS"), vocalEntryBars);
	EXPECT_EQ (whole ("CARRY_MIN_BARS"), carryMinBars);
	EXPECT_EQ (whole ("VOCAL_SCAT_EVERY_PHRASES"), vocalScatEveryPhrases);
	EXPECT_EQ (whole ("BREAK_SCAT_BARS"), breakScatBars);
	EXPECT_EQ (whole ("BREAK_SCAT_EVERY_BARS"), breakScatEveryBars);
	list ("BREAK_SCAT_STEMS", breakScatStems);
	EXPECT_EQ (whole ("PING_SPACING_BARS"), pingSpacingBars);
	EXPECT_EQ (whole ("PHRASE_OFFSET_BARS"), phraseOffsetBars);
	EXPECT_EQ (whole ("MAX_ORBITS_AT_ONCE"), maxOrbitsAtOnce);
	EXPECT_EQ (real ("DENSITY_WINDOW_SECONDS"), densityWindowSeconds);
	EXPECT_EQ (whole ("DENSITY_MAX_PER_WINDOW"), densityMaxPerWindow);
	EXPECT_EQ (whole ("CHAIN_TOLERANCE_BEATS"), chainToleranceBeats);
	list ("ACCENT_STEMS", accentStems);
	list ("PING_STEMS", pingStems);
	list ("GAP_ACCENT_LENGTHS", gapAccentLengths);
	EXPECT_EQ (whole ("GAP_OVERRUN_BEATS"), gapOverrunBeats);
	EXPECT_EQ (whole ("GAP_VOCAL_DELAY_BEATS"), gapVocalDelayBeats);
	EXPECT_EQ (real ("GAP_VOCAL_BARS"), gapVocalBars);
	EXPECT_EQ (whole ("GAP_GROUP_EVERY_BARS"), gapGroupEveryBars);
}

TEST (EventRulesRulesGolden, RulesV1AreThePythons)
{
	int withShots = 0;
	forEachRuleCase ([&] (const RuleCase& rc)
	{
		const auto expected = shotsOf (rc.c["rules_v1"]);
		withShots += expected.empty() ? 0 : 1;
		EXPECT_EQ (text (expected), text (rulesV1 (rc.length)));
	});
	EXPECT_GT (withShots, 100);
}

TEST (EventRulesRulesGolden, TheLapTablesAreThePythons)
{
	const auto& tables = rulesFixture()["tables"];
	for (const auto& row : *tables["laps"].getArray())
	{
		const double bpm = golden::hex (row[0]);
		EXPECT_EQ ((int) row[1], cruiseLap (bpm)) << bpm;
		EXPECT_EQ ((int) row[2], energeticLap (bpm)) << bpm;
		EXPECT_EQ ((int) row[3], slowLap (bpm)) << bpm;
		EXPECT_EQ ("", golden::sameBits (golden::hex (row[4]), lapSeconds (4, bpm))) << bpm;
	}
	for (const auto& row : *tables["lap_plan"].getArray())
	{
		std::vector<int> expected;
		for (const auto& lap : *row[2].getArray())
			expected.push_back ((int) lap);
		EXPECT_EQ (expected, lapPlan (golden::hex (row[0]), (int) row[1])) << golden::hex (row[0]) << " bars, lap " << (int) row[1];
	}
}

TEST (EventRulesRulesGolden, TheStrictSoundRuleIsThePythons)
{
	forEachRuleCase ([] (const RuleCase& rc)
	{
		for (const auto& p : *rc.c["probes"].getArray())
		{
			const Shot shot { (int) p[0], golden::hex (p[1]), shapeNamed (p[2].toString()), golden::hex (p[3]) };
			const auto what = text ({ shot });
			EXPECT_EQ ((bool) p[4], soundsThrough (rc.bars, shot)) << what;
			const auto fitted = fitToSound (shot, rc.bars);
			EXPECT_EQ (p[6].isVoid(), ! fitted.has_value()) << what;
			if (fitted && ! p[6].isVoid())
				EXPECT_EQ ("", golden::sameBits (golden::hex (p[6]), fitted->bars)) << what;
		}
	});
}

TEST (EventRulesRulesGolden, RulesV2AreThePythons)
{
	int withShots = 0;
	forEachRuleCase ([&] (const RuleCase& rc)
	{
		const auto expected = shotsOf (rc.c["rules_v2"]);
		withShots += expected.empty() ? 0 : 1;
		EXPECT_EQ (text (expected), text (rulesV2 (rc.length, rc.bars, rc.bpm)));
	});
	EXPECT_GT (withShots, 60);
}

TEST (EventRulesRulesGolden, TheV2DecisionOnGivenPassagesIsThePythons)
{
	int withShots = 0;
	forEachRuleCase ([&] (const RuleCase& rc)
	{
		if (rc.c["found"].isVoid())
			return;
		const auto expected = shotsOf (rc.c["from_passages"]);
		withShots += expected.empty() ? 0 : 1;
		EXPECT_EQ (text (expected), text (eventsFromPassages (golden::passagesOf (rc.c["found"]), rc.bars, rc.length, rc.bpm)));
	});
	EXPECT_GT (withShots, 40);
}

TEST (EventRulesRulesGolden, TheBridgedSoundRuleIsThePythons)
{
	forEachRuleCase ([] (const RuleCase& rc)
	{
		for (const auto& p : *rc.c["probes"].getArray())
		{
			const Shot shot { (int) p[0], golden::hex (p[1]), shapeNamed (p[2].toString()), golden::hex (p[3]) };
			const auto what = text ({ shot });
			EXPECT_EQ ((bool) p[5], soundsThroughBridged (rc.bars, shot)) << what;
			const auto fitted = fitToSound (shot, rc.bars, SoundRule::bridged);
			EXPECT_EQ (p[7].isVoid(), ! fitted.has_value()) << what;
			if (fitted && ! p[7].isVoid())
				EXPECT_EQ ("", golden::sameBits (golden::hex (p[7]), fitted->bars)) << what;
		}
	});
}

TEST (EventRulesRulesGolden, TheSoundStretchesAreThePythons)
{
	forEachRuleCase ([] (const RuleCase& rc)
	{
		for (int stem = 0; stem < Bars::stems; ++stem)
		{
			std::vector<std::pair<int, int>> expected;
			for (const auto& s : *rc.c["stretches"][stem].getArray())
				expected.emplace_back ((int) s[0], (int) s[1]);
			EXPECT_EQ (expected, soundStretches (rc.bars, stem)) << "stem " << stem;
		}
	});
}

TEST (EventRulesRulesGolden, RulesV3AreThePythons)
{
	int withShots = 0;
	forEachRuleCase ([&] (const RuleCase& rc)
	{
		const auto expected = shotsOf (rc.c["rules_v3"]);
		withShots += expected.empty() ? 0 : 1;
		EXPECT_EQ (text (expected), text (rulesV3 (rc.length, rc.bars, rc.bpm)));
	});
	EXPECT_GT (withShots, 150);
}

TEST (EventRulesRulesGolden, TheV3DecisionOnGivenPassagesAndGapsIsThePythons)
{
	int withShots = 0, withGaps = 0;
	forEachRuleCase ([&] (const RuleCase& rc)
	{
		if (rc.c["found"].isVoid())
			return;
		std::vector<Gap> gaps;
		for (const auto& g : *rc.c["given_gaps"].getArray())
			gaps.push_back ({ (int) g[0], (int) g[1] });
		const auto expected = shotsOf (rc.c["from_roles"]);
		withShots += expected.empty() ? 0 : 1;
		withGaps += gaps.empty() ? 0 : 1;
		EXPECT_EQ (text (expected), text (eventsFromRoles (golden::passagesOf (rc.c["found"]), rc.bars, rc.length, rc.bpm, gaps)));
	});
	EXPECT_GT (withShots, 100);
	EXPECT_GT (withGaps, 25);
}

TEST (EventRulesRulesGolden, MeanLevelsAreThePythons)
{
	int windows = 0;
	forEachRuleCase ([&] (const RuleCase& rc)
	{
		for (const auto& m : *rc.c["mean_levels"].getArray())
		{
			++windows;
			EXPECT_EQ ("", golden::sameBits (golden::hex (m[3]), detail::meanLevel (rc.bars, (int) m[0], (int) m[1], (int) m[2])))
				<< "stem " << (int) m[0] << " bars " << (int) m[1] << "-" << (int) m[2];
		}
	});
	EXPECT_GT (windows, 2000);
}

TEST (EventRulesRulesGolden, DirectionsPerStemAreThePythons)
{
	const auto& cases = rulesFixture()["alternations"];
	ASSERT_GT (cases.size(), 50);
	for (const auto& c : *cases.getArray())
	{
		auto shots = shotsOf (c[0]);
		alternatePerStem (shots);
		std::vector<bool> expected, found;
		for (const auto& r : *c[1].getArray())
			expected.push_back ((bool) r);
		for (const auto& s : shots)
			found.push_back (s.reversed);
		EXPECT_EQ (expected, found) << text (shotsOf (c[0]));
	}
}

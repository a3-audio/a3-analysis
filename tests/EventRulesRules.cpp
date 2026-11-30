// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <map>
#include <set>
#include <tuple>
#include <utility>

#include "EventRules/Constants.h"
#include "EventRules/Passages.h"
#include "EventRules/RuleConstants.h"
#include "EventRules/Rules.h"

// a3-stemdeck/tools/tests/test_prepare_events.py, the rule tests: one for each, same class and test
// names in CamelCase. The file, tool and audio tests (TheFiles, TheToolOnContent*, EndToEnd*, the
// cache and format classes) belong to the preparation of a set (plan 14.4), and the two tests of the
// --explain text to the batch tool (14.6).

namespace eventrules
{
	void PrintTo (const Shot& s, std::ostream* os)
	{
		*os << "(" << s.stem << ", " << s.beat << ", " << shapeName (s.shape) << ", " << s.bars << ", "
			<< (s.reversed ? "rev" : "fwd") << ")";
	}
}

namespace
{
	using namespace eventrules;
	using Levels = std::vector<double>;

	constexpr double full = -15.0, quiet = -28.0, silent = -90.0;
	constexpr int trackBars = 48;
	constexpr int v3Bars = 64;

	Levels perBar (std::initializer_list<std::pair<double, int>> parts)
	{
		Levels result;
		for (const auto& [value, count] : parts)
			result.insert (result.end(), (size_t) count, value);
		return result;
	}

	Levels concat (Levels a, const Levels& b)
	{
		a.insert (a.end(), b.begin(), b.end());
		return a;
	}

	// value + step * i for i in [first, last)
	Levels ramp (double value, double step, int first, int last)
	{
		Levels result;
		for (int i = first; i < last; ++i)
			result.push_back (value + step * i);
		return result;
	}

	Levels steady (double value = full, int count = trackBars) { return perBar ({ { value, count } }); }
	Levels fullTrack (double value = full) { return perBar ({ { value, v3Bars } }); }

	Bars makeBars (const Levels& drums, const Levels& bass, const Levels& other, const Levels& vocal, Levels flux = {})
	{
		Bars bars;
		bars.level = { drums, bass, other, vocal };
		for (int s = 0; s < Bars::stems; ++s)
			for (const double v : bars.level[(size_t) s])
				bars.bright[(size_t) s].push_back (v - 20.0);
		bars.flux = flux.empty() ? Levels (drums.size(), 1.0) : flux;
		return bars;
	}

	// Per-beat levels from the per-bar ones; silentBeats: {stem: beats}.
	Bars withBeats (Bars bars, const std::map<int, std::vector<int>>& silentBeats = {})
	{
		for (int s = 0; s < Bars::stems; ++s)
		{
			bars.beatLevel[(size_t) s].clear();
			for (const double v : bars.level[(size_t) s])
				bars.beatLevel[(size_t) s].insert (bars.beatLevel[(size_t) s].end(), 4, v);
		}
		for (const auto& [stem, beats] : silentBeats)
			for (const int beat : beats)
				bars.beatLevel[(size_t) stem][(size_t) beat] = silent;
		return bars;
	}

	std::vector<int> range (int first, int last)
	{
		std::vector<int> result;
		for (int i = first; i < last; ++i)
			result.push_back (i);
		return result;
	}

	Passage P (Kind kind, int start, int end, int stem = noStem) { return Passage { kind, start, end, stem }; }

	Shot ev (int stem, double beat, Shape shape, double bars) { return Shot { stem, beat, shape, bars, false }; }

	std::pair<double, double> span (const Shot& s) { return { s.beat, s.beat + beatsPerBar * s.bars }; }

	bool overlap (const Shot& a, const Shot& b)
	{
		const auto [aStart, aEnd] = span (a);
		const auto [bStart, bEnd] = span (b);
		return aStart < bEnd && bStart < aEnd;
	}

	template <class Keep>
	std::vector<Shot> only (const std::vector<Shot>& shots, Keep keep)
	{
		std::vector<Shot> result;
		for (const auto& s : shots)
			if (keep (s))
				result.push_back (s);
		return result;
	}

	std::vector<Shot> ofStem (const std::vector<Shot>& shots, int stem)
	{
		return only (shots, [stem] (const Shot& s) { return s.stem == stem; });
	}

	std::vector<Shot> ofShape (const std::vector<Shot>& shots, Shape shape)
	{
		return only (shots, [shape] (const Shot& s) { return s.shape == shape; });
	}

	// The Python's summary(events, ...fields), for the field sets the tests use.
	using ShapeStemBeatBars = std::tuple<Shape, int, double, double>;
	std::vector<ShapeStemBeatBars> shapeStemBeatBars (const std::vector<Shot>& shots)
	{
		std::vector<ShapeStemBeatBars> result;
		for (const auto& s : shots)
			result.emplace_back (s.shape, s.stem, s.beat, s.bars);
		return result;
	}

	using BeatBars = std::pair<double, double>;
	std::vector<BeatBars> beatBars (const std::vector<Shot>& shots)
	{
		std::vector<BeatBars> result;
		for (const auto& s : shots)
			result.emplace_back (s.beat, s.bars);
		return result;
	}

	std::vector<double> beats (const std::vector<Shot>& shots)
	{
		std::vector<double> result;
		for (const auto& s : shots)
			result.push_back (s.beat);
		return result;
	}

	std::vector<bool> directions (const std::vector<Shot>& shots)
	{
		std::vector<bool> result;
		for (const auto& s : shots)
			result.push_back (s.reversed);
		return result;
	}

	std::vector<bool> alternating (int count)
	{
		std::vector<bool> result;
		for (int i = 0; i < count; ++i)
			result.push_back (i % 2 == 1);
		return result;
	}

	template <class T>
	bool contains (const std::vector<T>& list, const T& value)
	{
		return std::find (list.begin(), list.end(), value) != list.end();
	}

	// The app's loader would take it (test_prepare_events.check_event, for a prepared shot).
	bool validFileEvent (const Shot& s)
	{
		return std::isfinite (s.beat) && 0 <= s.stem && s.stem < 4
			&& std::find (barLengths.begin(), barLengths.end(), s.bars) != barLengths.end();
	}
}

// --- TheRulesV2 ----------------------------------------------------------------------------------

namespace
{
	constexpr double v2Length = trackBars * 4.0;
	constexpr double v2Bpm = 120.0;   // the cruise is 4 bars (8 s a lap), a build's lap 2 bars

	std::vector<Shot> planV2 (const std::vector<Passage>& found, const Bars& bars)
	{
		return eventsFromPassages (found, bars, v2Length, v2Bpm);
	}

	Bars fullMix48() { return makeBars (steady(), steady(), steady(), steady()); }

	using Lap = std::tuple<Shape, int, double, double, bool>;
	std::vector<Lap> laps (const std::vector<Shot>& shots)
	{
		std::vector<Lap> result;
		for (const auto& s : shots)
			result.emplace_back (s.shape, s.stem, s.beat, s.bars, s.reversed);
		return result;
	}
}

TEST (TheRulesV2, AVocalSoloOrbitsTheVocalLapAfterLapFromItsStart)
{
	const auto events = planV2 ({ P (Kind::solo, 8, 16, 3) }, fullMix48());
	EXPECT_EQ ((std::vector<Lap> { { Shape::orbit, 3, 32.0, 4, false }, { Shape::orbit, 3, 48.0, 4, true } }), laps (events));
}

TEST (TheRulesV2, ALongSoloIsConsecutiveLapsTurningEachTime)
{
	const auto events = planV2 ({ P (Kind::solo, 8, 24, 2) }, fullMix48());
	EXPECT_EQ ((std::vector<Lap> { { Shape::orbit, 2, 32.0, 4, false }, { Shape::orbit, 2, 48.0, 4, true },
								   { Shape::orbit, 2, 64.0, 4, false }, { Shape::orbit, 2, 80.0, 4, true } }),
			   laps (events));
}

TEST (TheRulesV2, ASoloOfTheFloorStemMovesNothing)
{
	EXPECT_TRUE (planV2 ({ P (Kind::solo, 8, 16, 0) }, fullMix48()).empty());
}

TEST (TheRulesV2, ASoloOfTheTopsOrbitsTheTops)
{
	const auto events = planV2 ({ P (Kind::solo, 8, 16, 1) }, fullMix48());
	EXPECT_EQ ((std::vector<ShapeStemBeatBars> { { Shape::orbit, 1, 32.0, 4 }, { Shape::orbit, 1, 48.0, 4 } }),
			   shapeStemBeatBars (events));
}

TEST (TheRulesV2, ABreakOrbitsTheStrongestMoverAtTheCruise)
{
	const auto bars = makeBars (steady(), steady (full - 6), steady (full), steady (full - 6));
	const auto events = planV2 ({ P (Kind::brk, 8, 24) }, bars);
	std::vector<ShapeStemBeatBars> expected;
	for (const double beat : { 32.0, 48.0, 64.0, 80.0 })
		expected.emplace_back (Shape::orbit, 2, beat, 4);
	EXPECT_EQ (expected, shapeStemBeatBars (events));
}

TEST (TheRulesV2, ABreakCanOrbitTheTops)
{
	const auto bars = makeBars (steady(), steady (full), steady (full - 6), steady (full - 6));
	const auto events = planV2 ({ P (Kind::brk, 8, 24) }, bars);
	ASSERT_FALSE (events.empty());
	EXPECT_EQ (events.size(), ofStem (events, 1).size());
	EXPECT_EQ (32.0, events[0].beat);
}

TEST (TheRulesV2, ABreakWhereTheMoversAreSilentMovesNothing)
{
	const auto bars = makeBars (steady(), steady (silent), steady (silent), steady (silent));
	EXPECT_TRUE (planV2 ({ P (Kind::brk, 8, 24) }, bars).empty());
}

TEST (TheRulesV2, ABuildRisesTheRisingUpperStemAndEndsWithIt)
{
	const auto other = concat (concat (perBar ({ { quiet, 8 } }), ramp (quiet, 2.0, 1, 7)), perBar ({ { full, 34 } }));
	const auto bars = makeBars (steady(), steady(), other, steady (quiet));
	const auto events = planV2 ({ P (Kind::build, 8, 14, 2) }, bars);
	EXPECT_EQ ((std::vector<ShapeStemBeatBars> { { Shape::rise, 2, 40.0, 4 } }), shapeStemBeatBars (ofShape (events, Shape::rise)));
}

TEST (TheRulesV2, ABuildInsideASoloOfTheSameStemStillRises)
{
	const auto other = concat (concat (perBar ({ { quiet, 8 } }), ramp (quiet, 2.0, 1, 9)), perBar ({ { full, 32 } }));
	const auto bars = makeBars (steady(), steady(), other, steady (quiet));
	const auto events = planV2 ({ P (Kind::solo, 9, 24, 2), P (Kind::build, 9, 16, 2) }, bars);
	EXPECT_TRUE (contains (shapeStemBeatBars (events), ShapeStemBeatBars { Shape::rise, 2, 48.0, 4 }));
}

TEST (TheRulesV2, ABuildOfTheDrumsAloneMovesNothing)
{
	const auto drums = concat (concat (perBar ({ { quiet, 8 } }), ramp (quiet, 3.0, 1, 9)), perBar ({ { full, 32 } }));
	const auto bars = makeBars (drums, steady(), steady (quiet), steady (quiet));
	EXPECT_TRUE (planV2 ({ P (Kind::build, 8, 16, 0) }, bars).empty());
}

TEST (TheRulesV2, AFillPingsTheLoudestMoverOnBeatThree)
{
	const auto bars = makeBars (steady(), steady (full - 9), steady (full - 6), steady (full));
	const auto events = planV2 ({ P (Kind::fill, 15, 16) }, bars);
	EXPECT_EQ ((std::vector<ShapeStemBeatBars> { { Shape::ping, 3, 62.0, 1 } }), shapeStemBeatBars (events));
}

TEST (TheRulesV2, AFillCanPingTheTops)
{
	const auto bars = makeBars (steady(), steady (full), steady (full - 6), steady (full - 9));
	const auto events = planV2 ({ P (Kind::fill, 15, 16) }, bars);
	EXPECT_EQ ((std::vector<ShapeStemBeatBars> { { Shape::ping, 1, 62.0, 1 } }), shapeStemBeatBars (events));
}

TEST (TheRulesV2, AFillPingsTheNextLoudestMoverWhenTheLoudestIsBusy)
{
	const auto bars = makeBars (steady(), steady (full - 9), steady (full - 6), steady (full));
	const auto events = planV2 ({ P (Kind::solo, 12, 20, 3), P (Kind::fill, 15, 16) }, bars);
	EXPECT_TRUE (contains (shapeStemBeatBars (events), ShapeStemBeatBars { Shape::ping, 2, 62.0, 1 }));
}

TEST (TheRulesV2, TheReturnPutsNothingOnTheOneAndTheLapsEndBeforeIt)
{
	const auto events = planV2 ({ P (Kind::brk, 8, 24), P (Kind::ret, 14, 15, 0) }, fullMix48());
	// 4, then x2 faster into the return
	EXPECT_EQ ((std::vector<ShapeStemBeatBars> { { Shape::orbit, 1, 32.0, 4 }, { Shape::orbit, 1, 48.0, 2 } }),
			   shapeStemBeatBars (events));
	EXPECT_FALSE (contains (beats (events), 56.0));
}

TEST (TheRulesV2, DirectionAlternatesLapByLap)
{
	const auto events = planV2 ({ P (Kind::solo, 8, 16, 3), P (Kind::solo, 24, 32, 2), P (Kind::solo, 36, 44, 3) }, fullMix48());
	EXPECT_EQ (alternating (6), directions (events));
}

TEST (TheRulesV2, OnlyOneOrbitRunsAtATime)
{
	const auto events = planV2 ({ P (Kind::brk, 8, 24), P (Kind::solo, 10, 18, 3) }, fullMix48());
	const auto orbits = ofShape (events, Shape::orbit);
	EXPECT_FALSE (only (orbits, [] (const Shot& s) { return s.stem == 3 && s.beat == 40.0; }).empty());   // the solo wins its place
	for (size_t i = 0; i < orbits.size(); ++i)
		for (size_t j = 0; j < i; ++j)
			EXPECT_FALSE (overlap (orbits[i], orbits[j])) << i << " " << j;
}

TEST (TheRulesV2, ABuildLapsTwiceAsFastAsTheBreakBeforeIt)
{
	const auto other = concat (concat (perBar ({ { quiet, 16 } }), ramp (quiet, 2.0, 1, 9)), perBar ({ { full, 24 } }));
	const auto bars = makeBars (steady(), steady (full), other, steady (quiet));
	const auto events = planV2 ({ P (Kind::brk, 8, 24), P (Kind::build, 16, 24, 2) }, bars);
	const auto orbits = ofShape (events, Shape::orbit);
	std::vector<std::tuple<int, double, double>> found;
	for (const auto& s : orbits)
		found.emplace_back (s.stem, s.beat, s.bars);
	EXPECT_EQ ((std::vector<std::tuple<int, double, double>> { { 1, 32.0, 4 }, { 1, 48.0, 4 }, { 1, 64.0, 2 }, { 1, 72.0, 2 },
															   { 1, 80.0, 2 }, { 1, 88.0, 2 } }),
			   found);
	EXPECT_EQ (alternating (6), directions (orbits));
}

TEST (TheRulesV2, NothingOutsideTheTrack)
{
	const auto events = planV2 ({ P (Kind::solo, 44, 52, 3), P (Kind::fill, 47, 48) }, fullMix48());
	for (const auto& e : events)
	{
		EXPECT_GE (e.beat, 0.0);
		EXPECT_LE (e.beat + 4 * e.bars, v2Length);
	}
}

TEST (TheRulesV2, EventsAreValidFileEventsOnceSeeded)
{
	const auto events = planV2 ({ P (Kind::solo, 8, 24, 3), P (Kind::fill, 31, 32), P (Kind::build, 34, 40, 2) }, fullMix48());
	for (const auto& e : events)
		EXPECT_TRUE (validFileEvent (e)) << ::testing::PrintToString (e);
}

// --- TheFloorStemHighsOnly -----------------------------------------------------------------------

namespace
{
	// Floor full, then floorBars from bar 8 ('h' hats, 'k' kick), then full.
	Bars highsBars (const std::string& floorBars = "hhhh")
	{
		const std::string pattern = std::string (8, 'k') + floorBars + std::string ((size_t) (trackBars - 8 - (int) floorBars.size()), 'k');
		auto bars = makeBars (steady(), steady (full - 6), steady (full - 6), steady (full - 6));
		bars.level[0].clear();
		bars.bright[0].clear();
		for (const char c : pattern)
		{
			bars.level[0].push_back (c == 'h' ? -30.0 : full);
			bars.bright[0].push_back (c == 'h' ? -32.0 : full - 20);
		}
		return bars;
	}
}

TEST (TheFloorStemHighsOnly, AHighsOnlyStretchOrbitsTheFloorStem)
{
	const auto events = planV2 ({ P (Kind::highs, 8, 12, 0) }, highsBars());
	EXPECT_EQ ((std::vector<ShapeStemBeatBars> { { Shape::orbit, 0, 32.0, 4 } }), shapeStemBeatBars (events));
}

TEST (TheFloorStemHighsOnly, AFullBandFloorStemNeverMoves)
{
	EXPECT_TRUE (planV2 ({ P (Kind::highs, 8, 12, 0) }, highsBars ("kkkk")).empty());
}

TEST (TheFloorStemHighsOnly, NeverOverAKickBar)
{
	EXPECT_TRUE (planV2 ({ P (Kind::highs, 8, 12, 0) }, highsBars ("hhkh")).empty());
}

TEST (TheFloorStemHighsOnly, FoundInTheContentEndToEnd)
{
	const auto events = rulesV2 (v2Length, highsBars ("hhhhhh"), 120.0);
	EXPECT_FALSE (only (events, [] (const Shot& s) { return s.shape == Shape::orbit && s.stem == 0 && s.beat == 32.0; }).empty());
}

TEST (TheFloorStemHighsOnly, ThreeBarsOfHighsMoveNothingOnTheFloor)
{
	EXPECT_TRUE (ofStem (rulesV2 (v2Length, highsBars ("hhh"), 120.0), 0).empty());
}

TEST (TheFloorStemHighsOnly, NeverAPingOrRiseOnTheFloorStem)
{
	auto bars = highsBars ("hhhhhhhh");
	bars.level[0][15] = -10.0;   // the floor the loudest stem in a fill bar
	const auto events = planV2 ({ P (Kind::fill, 15, 16), P (Kind::build, 9, 16, 0) }, bars);
	EXPECT_TRUE (only (events, [] (const Shot& s) { return s.stem == 0 && s.shape != Shape::orbit; }).empty());
}

// --- TheLaps -------------------------------------------------------------------------------------

TEST (TheLaps, TheCruiseLapFollowsTheTempo)
{
	const std::map<int, int> table { { 60, 2 }, { 80, 4 }, { 98, 4 }, { 120, 4 }, { 128, 4 }, { 140, 4 }, { 170, 8 }, { 174, 8 } };
	for (const auto& [bpm, lap] : table)
		EXPECT_EQ (lap, cruiseLap (bpm)) << bpm;
}

TEST (TheLaps, ABuildLapsTwiceAsFastNeverUnderTwoBars)
{
	EXPECT_EQ (2, energeticLap (120));
	EXPECT_EQ (4, energeticLap (170));
	EXPECT_EQ (2, energeticLap (60));
}

TEST (TheLaps, TheFloorHighsLapTakesTheSlowEnd)
{
	for (int bpm = 60; bpm < 181; bpm += 2)
		EXPECT_GE (slowLap (bpm), cruiseLap (bpm)) << bpm;
	EXPECT_EQ (8, slowLap (128));
}

TEST (TheLaps, APassageBecomesConsecutiveLapsHalvingIntoItsEnd)
{
	EXPECT_EQ ((std::vector<int> { 4, 4, 4, 4 }), lapPlan (16, 4));
	EXPECT_EQ ((std::vector<int> { 8, 4, 2 }), lapPlan (14, 8));
	EXPECT_EQ ((std::vector<int> { 4, 2 }), lapPlan (6, 4));
	EXPECT_EQ ((std::vector<int> { 2 }), lapPlan (3, 4));
	EXPECT_EQ ((std::vector<int> {}), lapPlan (1, 4));
}

TEST (TheLaps, LapsNeverOutlastThePassageAndChangeOnlyByTwo)
{
	for (int length = 0; length < 40; ++length)
		for (const int lap : { 2, 4, 8 })
		{
			const auto plan = lapPlan (length, lap);
			int sum = 0;
			for (size_t i = 0; i < plan.size(); ++i)
			{
				sum += plan[i];
				EXPECT_TRUE (plan[i] == 2 || plan[i] == 4 || plan[i] == 8) << length << " " << lap;
				if (i > 0)
					EXPECT_TRUE (plan[i - 1] == plan[i] || plan[i - 1] == 2 * plan[i]) << length << " " << lap;
			}
			EXPECT_LE (sum, length);
		}
}

// --- TheRulesV2OnContent, TheRulesV3OnContent ----------------------------------------------------

namespace
{
	struct Track
	{
		std::string name;
		Bars bars;
	};

	std::vector<Track> contentTracks()
	{
		const auto drop = perBar ({ { full, 8 }, { silent, 8 }, { full, 8 }, { silent, 16 }, { full, 8 } });
		const auto rising = concat (concat (perBar ({ { quiet, 24 } }), ramp (quiet, 2.0, 1, 9)), perBar ({ { full, 16 } }));
		Levels fills (trackBars, 1.0);
		for (const int bar : { 7, 23, 31, 47 })
			fills[(size_t) bar] = 4.0;
		return {
			{ "steady", makeBars (steady(), steady(), steady(), steady()) },
			{ "vocal over breaks", makeBars (drop, drop, drop, steady()) },
			{ "both over breaks", makeBars (drop, drop, steady(), steady (full - 3)) },
			{ "silent upper", makeBars (drop, drop, steady (silent), steady (silent)) },
			{ "build", makeBars (drop, drop, rising, steady (quiet)) },
			{ "fills", makeBars (steady(), steady(), steady(), steady (full - 3), fills) },
			{ "everything", makeBars (drop, drop, rising, steady(), fills) },
		};
	}

	using RuleSetFunction = std::vector<Shot> (*) (double, const Bars&, double);

	struct Outcome
	{
		std::string name;
		Bars bars;
		std::vector<Shot> events;
	};

	std::vector<Outcome> each (RuleSetFunction rules)
	{
		std::vector<Outcome> result;
		for (const auto& track : contentTracks())
			result.push_back ({ track.name, track.bars, rules (trackBars * 4.0, track.bars, 120.0) });
		return result;
	}

	void theFloorStemNeverMoves (RuleSetFunction rules)
	{
		for (const auto& o : each (rules))
			EXPECT_TRUE (ofStem (o.events, 0).empty()) << o.name;
	}

	void onlyAudibleStemsMove (RuleSetFunction rules)
	{
		for (const auto& o : each (rules))
			for (const auto& e : o.events)
			{
				const int start = (int) std::floor (e.beat / 4);
				const int end = std::min (o.bars.count(), start + std::max (1, (int) e.bars));
				int heard = 0;
				for (int b = start; b < end; ++b)
					heard += audible (o.bars, e.stem, b) ? 1 : 0;
				EXPECT_GE (2 * heard, end - start) << o.name << " " << ::testing::PrintToString (e);
			}
	}

	void twoBeatsAtLeastBetweenEventsOnAStem (RuleSetFunction rules)
	{
		for (const auto& o : each (rules))
			for (int stem = 0; stem < 4; ++stem)
			{
				auto stemBeats = beats (ofStem (o.events, stem));
				std::sort (stemBeats.begin(), stemBeats.end());
				for (size_t i = 1; i < stemBeats.size(); ++i)
					EXPECT_GE (stemBeats[i] - stemBeats[i - 1], 2.0) << o.name;
			}
	}

	void allInsideTheTrack (RuleSetFunction rules)
	{
		for (const auto& o : each (rules))
			for (const auto& e : o.events)
			{
				EXPECT_GE (e.beat, 0.0) << o.name;
				EXPECT_LE (e.beat + 4 * e.bars, trackBars * 4.0) << o.name;
			}
	}

	void everyOrbitIsALapOfTwoFourOrEightBars (RuleSetFunction rules)
	{
		for (const auto& o : each (rules))
			for (const auto& e : ofShape (o.events, Shape::orbit))
				EXPECT_TRUE (e.bars == 2 || e.bars == 4 || e.bars == 8) << o.name << " " << ::testing::PrintToString (e);
	}

	void theSameContentGivesTheSameEvents (RuleSetFunction rules)
	{
		const auto first = each (rules), second = each (rules);
		for (size_t i = 0; i < first.size(); ++i)
			EXPECT_EQ (first[i].events, second[i].events) << first[i].name;
	}

	// The DJ can play a quarter bar (since 2026-11-10); the rules keep to what they chose before.
	void theRulesNeverPlaceAQuarterBar (RuleSetFunction rules)
	{
		for (const auto& o : each (rules))
			for (const auto& e : o.events)
				EXPECT_GE (e.bars, 0.5) << o.name << " " << ::testing::PrintToString (e);
	}
}

TEST (TheRulesV2OnContent, TheFloorStemNeverMoves) { theFloorStemNeverMoves (rulesV2); }
TEST (TheRulesV2OnContent, OnlyAudibleStemsMove) { onlyAudibleStemsMove (rulesV2); }
TEST (TheRulesV2OnContent, TwoBeatsAtLeastBetweenEventsOnAStem) { twoBeatsAtLeastBetweenEventsOnAStem (rulesV2); }
TEST (TheRulesV2OnContent, AllInsideTheTrack) { allInsideTheTrack (rulesV2); }

TEST (TheRulesV2OnContent, ATrackWithoutPassagesGetsNoEvents)
{
	const auto bars = contentTracks()[0].bars;
	EXPECT_TRUE (findPassages (bars).empty());
	EXPECT_TRUE (rulesV2 (trackBars * 4.0, bars, 120.0).empty());
}

TEST (TheRulesV2OnContent, TheContentTracksDoGetEvents)
{
	for (const auto& o : each (rulesV2))
		if (o.name != "steady" && o.name != "silent upper")
			EXPECT_FALSE (o.events.empty()) << o.name;
}

TEST (TheRulesV2OnContent, EveryOrbitIsALapOfTwoFourOrEightBars) { everyOrbitIsALapOfTwoFourOrEightBars (rulesV2); }
TEST (TheRulesV2OnContent, TheSameContentGivesTheSameEvents) { theSameContentGivesTheSameEvents (rulesV2); }
TEST (TheRulesV2OnContent, TheRulesNeverPlaceAQuarterBar) { theRulesNeverPlaceAQuarterBar (rulesV2); }

// --- TheSoundRule --------------------------------------------------------------------------------

namespace
{
	// The music stem per bar, the rest full.
	Bars musicFor (std::initializer_list<std::pair<double, int>> parts)
	{
		return makeBars (fullTrack(), fullTrack(), perBar (parts), fullTrack());
	}

	std::vector<int> allBut (std::initializer_list<int> kept, int count = 256)
	{
		std::vector<int> result;
		for (int b = 0; b < count; ++b)
			if (std::find (kept.begin(), kept.end(), b) == kept.end())
				result.push_back (b);
		return result;
	}
}

TEST (TheSoundRule, AnOrbitOverThreeBarsOfSoundBecomesTwoBars)
{
	const auto bars = musicFor ({ { full, 11 }, { silent, 53 } });
	EXPECT_EQ (2, fitToSound (ev (2, 32, Shape::orbit, 8), bars)->bars);
}

TEST (TheSoundRule, AScatIsShortenedToTheLongestLengthThatFits)
{
	const auto bars = musicFor ({ { full, 11 }, { silent, 53 } });
	EXPECT_EQ (2, fitToSound (ev (2, 32, Shape::scat, 4), bars)->bars);
}

TEST (TheSoundRule, AnEventThatFitsIsLeftAsItIs)
{
	const auto event = ev (2, 32, Shape::orbit, 8);
	EXPECT_EQ (event, fitToSound (event, musicFor ({ { full, 64 } })));
}

TEST (TheSoundRule, ShorterThanTheShortestLengthIsDroppedNotMoved)
{
	const auto bars = withBeats (musicFor ({ { full, 64 } }), { { 2, allBut ({ 32 }) } });
	EXPECT_FALSE (fitToSound (ev (2, 32, Shape::scat, 1), bars));   // one beat of sound
}

TEST (TheSoundRule, HalfABarOfSoundKeepsAHalfBarAccent)
{
	const auto bars = withBeats (musicFor ({ { full, 64 } }), { { 2, allBut ({ 32, 33 }) } });
	EXPECT_EQ (0.5, fitToSound (ev (2, 32, Shape::scat, 1), bars)->bars);
}

TEST (TheSoundRule, AnOrbitNeverShrinksUnderALapOfTwoBars)
{
	EXPECT_FALSE (fitToSound (ev (2, 40, Shape::orbit, 4), musicFor ({ { full, 11 }, { silent, 53 } })));
}

TEST (TheSoundRule, AVocalTailCutsARiseShort)
{
	const auto bars = makeBars (fullTrack(), fullTrack(), fullTrack(), perBar ({ { full, 20 }, { silent, 44 } }));
	EXPECT_EQ (2, fitToSound (ev (3, 72, Shape::rise, 4), bars)->bars);
}

TEST (TheSoundRule, TheLastBarMustSound)
{
	const auto bars = musicFor ({ { full, 15 }, { silent, 1 }, { full, 48 } });
	EXPECT_EQ (4, fitToSound (ev (2, 32, Shape::orbit, 8), bars)->bars);
}

TEST (TheSoundRule, AFewSilentBeatsInsideALongOrbitAreTolerated)
{
	const auto bars = withBeats (musicFor ({ { full, 64 } }), { { 2, { 40, 41, 42 } } });
	const auto event = ev (2, 32, Shape::orbit, 8);
	EXPECT_EQ (event, fitToSound (event, bars));
}

TEST (TheSoundRule, NothingStartsLateUnlessTheStemSoundsToTheEnd)
{
	const auto fading = musicFor ({ { full, 63 }, { silent, 1 } });
	EXPECT_FALSE (fitToSound (ev (2, 62 * 4, Shape::scat, 0.5), fading));
	EXPECT_TRUE (fitToSound (ev (2, 62 * 4, Shape::scat, 0.5), musicFor ({ { full, 64 } })));
}

TEST (TheSoundRule, OverrunsAreCounted)
{
	const auto bars = musicFor ({ { full, 11 }, { silent, 53 } });
	EXPECT_EQ (1, overruns ({ ev (2, 32, Shape::orbit, 8), ev (2, 32, Shape::scat, 2) }, bars));
}

TEST (TheSoundRule, V2KeepsTheRuleToo)
{
	const auto bars = makeBars (steady(), steady(), steady(), perBar ({ { full, 11 }, { silent, 37 } }));
	const auto events = eventsFromPassages ({ P (Kind::solo, 8, 16, 3) }, bars, trackBars * 4.0, 120.0);
	EXPECT_EQ ((std::vector<BeatBars> { { 32.0, 2 } }), beatBars (events));
}

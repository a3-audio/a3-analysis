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
			<< (s.reversed ? "rev" : "fwd");
		if (s.speed)
			*os << ", " << a3t::noteValueText (*s.speed);
		if (s.height != Height {})
			*os << ", height " << s.height.base.value_or (-1.0f) << "/" << s.height.depth.value_or (-1.0f) << " "
				<< (s.height.rate ? a3t::noteValueText (*s.height.rate) : "once") << (s.height.invert ? " inverted" : "");
		*os << ")";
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

TEST (TheSoundRule, V3SLapsFollowTheStemNotThePassage)
{
	const auto floor = perBar ({ { silent, 15 }, { full, v3Bars - 15 } });
	const auto tops = perBar ({ { -31.0, 11 }, { silent, v3Bars - 11 } });
	const auto bars = makeBars (floor, tops, fullTrack (-22.0), fullTrack (-38.0));
	const auto events = eventsFromRoles ({ P (Kind::hats, 0, 15, 1) }, bars, v3Bars * 4.0, 138.0);
	const auto topsOrbits = ofShape (ofStem (events, 1), Shape::orbit);
	ASSERT_FALSE (topsOrbits.empty());
	double lastEnd = 0;
	for (const auto& e : topsOrbits)
		lastEnd = std::max (lastEnd, span (e).second);
	EXPECT_EQ (44.0, lastEnd);
	EXPECT_EQ (0, overruns (events, bars));
}

// --- TheRulesV3 ----------------------------------------------------------------------------------

namespace
{
	constexpr double v3Length = v3Bars * 4.0;
	constexpr double v3Bpm = 120.0;   // cruise 4 bars, slow lap 8 bars, a build's lap 2 bars

	std::vector<Shot> planV3 (const std::vector<Passage>& found, const Bars& bars)
	{
		return eventsFromRoles (found, bars, v3Length, v3Bpm);
	}

	Passage groove (int start = 0, int end = v3Bars) { return P (Kind::groove, start, end); }

	Bars fullMix() { return makeBars (fullTrack(), fullTrack(), fullTrack(), fullTrack()); }

	int orbitsAt (const std::vector<Shot>& events, double beat)
	{
		int count = 0;
		for (const auto& e : ofShape (events, Shape::orbit))
			count += (span (e).first <= beat && beat < span (e).second) ? 1 : 0;
		return count;
	}

	using StemShapeBeatBars = std::tuple<int, Shape, double, double>;
	std::vector<StemShapeBeatBars> stemShapeBeatBars (const std::vector<Shot>& shots)
	{
		std::vector<StemShapeBeatBars> result;
		for (const auto& s : shots)
			result.emplace_back (s.stem, s.shape, s.beat, s.bars);
		return result;
	}

	using ShapeBeatBarsDirection = std::tuple<Shape, double, double, bool>;

	// The vocals per bar from parts, the rest full; the entries found in it handed in with a groove.
	std::vector<ShapeBeatBarsDirection> vocals (std::initializer_list<std::pair<double, int>> parts)
	{
		const auto bars = makeBars (fullTrack(), fullTrack(), fullTrack(), perBar (parts));
		std::vector<Passage> found { groove() };
		for (const auto& p : findEntries (bars))
			found.push_back (p);
		std::vector<ShapeBeatBarsDirection> result;
		for (const auto& s : ofStem (planV3 (found, bars), 3))
			result.emplace_back (s.shape, s.beat, s.bars, s.reversed);
		return result;
	}

	std::vector<BeatBars> everyEightBarsFrom (double first, double last)
	{
		std::vector<BeatBars> result;
		for (double beat = first; beat < last; beat += 32)
			result.emplace_back (beat, 8);
		return result;
	}
}

// his edits added 147 music orbits (13 sets): the music moves in 89 % of its bars
TEST (TheRulesV3, MusicLapsSlowlyWhereverItSoundsFromItsFirstBar)
{
	const auto events = planV3 ({ groove() }, fullMix());
	EXPECT_EQ (everyEightBarsFrom (0, 256), beatBars (ofStem (events, 2)));
	EXPECT_EQ (ofStem (events, 2).size(), ofShape (ofStem (events, 2), Shape::orbit).size());
	EXPECT_FALSE (ofStem (events, 2).empty());
}

TEST (TheRulesV3, MusicLapsWithoutAGrooveToo)
{
	const auto music = perBar ({ { silent, 16 }, { full, 16 }, { silent, 32 } });
	const auto events = planV3 ({}, makeBars (fullTrack(), fullTrack(), music, fullTrack()));
	EXPECT_EQ ((std::vector<BeatBars> { { 60.0, 8 }, { 92.0, 8 } }), beatBars (ofStem (events, 2)));
}

TEST (TheRulesV3, MusicDoesNotOrbitWhereItIsNotHeardAndLeadsItsReturn)
{
	const auto music = perBar ({ { full, 16 }, { silent, 24 }, { full, 24 } });
	const auto events = planV3 ({ groove() }, makeBars (fullTrack(), fullTrack(), music, fullTrack()));
	EXPECT_EQ ((std::vector<double> { 0.0, 32.0, 156.0, 188.0, 220.0 }), beats (ofStem (events, 2)));
}

// his edits deleted 148 of 181 phrase-end scats (11 of 14 sets mostly)
TEST (TheRulesV3, TheTopsAccentTheTurnOfEveryFourthPhraseWithAOneBarScat)
{
	EXPECT_EQ (4, topsTurnEveryPhrases);
	const auto events = planV3 ({ groove() }, fullMix());
	EXPECT_EQ ((std::vector<BeatBars> { { 124.0, 1 }, { 252.0, 1 } }), beatBars (ofShape (ofStem (events, 1), Shape::scat)));
}

TEST (TheRulesV3, PhrasesCountFromTheGridSOneEvenAfterAnOddReturn)
{
	const auto events = planV3 ({ groove(), P (Kind::ret, 17, 18, 0) }, fullMix());
	EXPECT_EQ ((std::vector<double> { 124.0, 252.0 }), beats (ofShape (ofStem (events, 1), Shape::scat)));
}

// his edits deleted 94 of 102 mid-phrase CROSS (7 of 13 sets all of them)
TEST (TheRulesV3, NoCrossMidPhrase)
{
	for (const auto& [tops, vocal] : std::vector<std::pair<double, double>> { { full, full }, { silent, full } })
	{
		const auto events = planV3 ({ groove() }, makeBars (fullTrack(), fullTrack (tops), fullTrack(), fullTrack (vocal)));
		EXPECT_TRUE (ofShape (events, Shape::ping).empty()) << tops << " " << vocal;
	}
}

TEST (TheRulesV3, V3JudgesByTheBridgedSoundRule)
{
	const auto music = perBar ({ { full, 10 }, { silent, 2 }, { full, 52 } });
	const auto bars = makeBars (fullTrack(), fullTrack(), music, fullTrack());
	const auto events = planV3 ({ groove() }, bars);
	EXPECT_TRUE (contains (beatBars (ofStem (events, 2)), BeatBars { 32.0, 8 }));
	EXPECT_EQ (0, overruns (events, bars, SoundRule::bridged));
}

TEST (TheRulesV3, ABreakSLapsRunOnOverAShortRest)
{
	const auto floor = perBar ({ { full, 8 }, { silent, 16 }, { full, 40 } });
	const auto music = perBar ({ { full, 12 }, { silent, 2 }, { full, 50 } });
	const auto events = planV3 ({ P (Kind::brk, 8, 24) }, makeBars (floor, fullTrack (full - 6), music, fullTrack (full - 6)));
	const auto laps = only (events, [] (const Shot& s) { return s.stem == 2 && s.shape == Shape::orbit && 32 <= s.beat && s.beat < 96; });
	EXPECT_EQ ((std::vector<BeatBars> { { 32.0, 8 }, { 64.0, 8 } }), beatBars (laps));
}

TEST (TheRulesV3, ADropoutIsATopsAccentWhileTheVocalsLapOn)
{
	const auto events = planV3 ({ groove(), P (Kind::dropout, 21, 22) }, fullMix());
	EXPECT_TRUE (contains (stemShapeBeatBars (events), StemShapeBeatBars { 1, Shape::ping, 86.0, 1 }));
	EXPECT_FALSE (ofStem (events, 3).empty());
	EXPECT_EQ (ofStem (events, 3).size(), ofShape (ofStem (events, 3), Shape::orbit).size());
}

TEST (TheRulesV3, PingsAreFew)
{
	std::vector<Passage> found { groove() };
	for (const int bar : { 5, 13, 21, 29, 37, 45, 53 })
		found.push_back (P (Kind::dropout, bar, bar + 1));
	auto pings = beats (ofShape (planV3 (found, fullMix()), Shape::ping));
	std::sort (pings.begin(), pings.end());
	EXPECT_FALSE (pings.empty());
	for (size_t i = 1; i < pings.size(); ++i)
		EXPECT_GE (pings[i] - pings[i - 1], 4 * pingSpacingBars);
}

// his edits added 174 vocal orbits (13 sets); he starts an entry's move ahead of the sound
TEST (TheRulesV3, TheVocalsLapSlowlyThroughTheirStretchBackAndForthFromABarAhead)
{
	EXPECT_EQ ((std::vector<ShapeBeatBarsDirection> { { Shape::orbit, 60.0, 8, false }, { Shape::orbit, 92.0, 8, true },
													  { Shape::orbit, 124.0, 8, false }, { Shape::orbit, 156.0, 8, true } }),
			   vocals ({ { silent, 16 }, { full, 32 }, { silent, 16 } }));
}

TEST (TheRulesV3, AVocalRestOfTwoBarsDoesNotEndTheStretch)
{
	EXPECT_EQ ((std::vector<ShapeBeatBarsDirection> { { Shape::orbit, 60.0, 8, false }, { Shape::orbit, 92.0, 8, true },
													  { Shape::orbit, 124.0, 8, false }, { Shape::orbit, 156.0, 8, true } }),
			   vocals ({ { silent, 16 }, { full, 12 }, { silent, 2 }, { full, 18 }, { silent, 16 } }));
}

TEST (TheRulesV3, AVocalRestOfThreeBarsDoes)
{
	EXPECT_EQ ((std::vector<ShapeBeatBarsDirection> { { Shape::orbit, 60.0, 8, false }, { Shape::orbit, 92.0, 4, true },
													  { Shape::orbit, 120.0, 8, false }, { Shape::orbit, 152.0, 8, true } }),
			   vocals ({ { silent, 16 }, { full, 12 }, { silent, 3 }, { full, 17 }, { silent, 16 } }));
}

TEST (TheRulesV3, AVocalStretchUnderFourBarsGetsNoLap)
{
	for (const auto& v : vocals ({ { silent, 16 }, { full, 3 }, { silent, 45 } }))
		EXPECT_NE (Shape::orbit, std::get<0> (v));
}

TEST (TheRulesV3, TheVocalEntryRiseIsGone)
{
	for (const auto& v : vocals ({ { silent, 16 }, { full, 48 } }))
		EXPECT_NE (Shape::rise, std::get<0> (v));
}

TEST (TheRulesV3, TheLeadStartsOnTheTrackSFirstBeatAtTheEarliest)
{
	const auto v = vocals ({ { silent, 1 }, { full, 63 } });
	ASSERT_FALSE (v.empty());
	EXPECT_EQ ((ShapeBeatBarsDirection { Shape::orbit, 0.0, 8, false }), v[0]);
}

TEST (TheRulesV3, NoLeadOntoTheOneOfAReturn)
{
	const auto floor = perBar ({ { full, 8 }, { silent, 7 }, { full, 49 } });
	const auto vocal = perBar ({ { silent, 16 }, { full, 48 } });
	const std::vector<Passage> found { P (Kind::brk, 8, 15), P (Kind::ret, 15, 16, 0), groove (15, 64) };
	const auto events = planV3 (found, makeBars (floor, fullTrack(), fullTrack(), vocal));
	ASSERT_FALSE (ofStem (events, 3).empty());
	EXPECT_EQ ((BeatBars { 64.0, 8 }), beatBars (ofStem (events, 3))[0]);
}

namespace
{
	std::vector<Passage> returnedAt16() { return { P (Kind::brk, 8, 16), P (Kind::ret, 16, 17, 0), groove (16, 64) }; }
	Levels floorOutFor8() { return perBar ({ { full, 8 }, { silent, 8 }, { full, 48 } }); }

	std::vector<BeatBars> firstOf (std::vector<BeatBars> list, size_t count)
	{
		list.resize (std::min (count, list.size()));
		return list;
	}
}

TEST (TheRulesV3, ACarriedLapRunsAcrossTheOneOfAReturn)
{
	const auto bars = makeBars (floorOutFor8(), fullTrack(), fullTrack (full - 6), fullTrack (silent));   // the tops lap the break
	const auto music = beatBars (ofStem (planV3 (returnedAt16(), bars), 2));
	// halved, then across
	EXPECT_EQ ((std::vector<BeatBars> { { 0.0, 8 }, { 32.0, 4 }, { 48.0, 8 }, { 80.0, 8 } }), firstOf (music, 4));
}

TEST (TheRulesV3, ACarryAfterABreakSOwnLapsStartsABarAfterTheReturn)
{
	const auto bars = makeBars (floorOutFor8(), fullTrack (full - 3), fullTrack(), fullTrack (silent));   // the music laps the break
	const auto music = beatBars (ofStem (planV3 (returnedAt16(), bars), 2));
	EXPECT_EQ ((std::vector<BeatBars> { { 0.0, 8 }, { 32.0, 8 }, { 68.0, 8 } }), firstOf (music, 3));
}

TEST (TheRulesV3, AVocalComingInInABreakLapsSlowlyFromABarAhead)
{
	const auto floor = perBar ({ { full, 8 }, { silent, 16 }, { full, 40 } });
	const auto vocal = perBar ({ { silent, 12 }, { full - 6, 52 } });
	const auto events = planV3 ({ P (Kind::brk, 8, 24), P (Kind::entry, 12, 64, 3) }, makeBars (floor, fullTrack(), fullTrack(), vocal));
	EXPECT_TRUE (contains (stemShapeBeatBars (events), StemShapeBeatBars { 3, Shape::orbit, 44.0, 8 }));
}

TEST (TheRulesV3, AShortVocalShotPingsOnBeatThreeInsteadOfRising)
{
	const auto vocal = perBar ({ { silent, 16 }, { full, 2 }, { silent, 46 } });
	const auto events = planV3 ({ groove(), P (Kind::entry, 16, 18, 3) }, makeBars (fullTrack(), fullTrack(), fullTrack(), vocal));
	EXPECT_EQ ((std::vector<ShapeStemBeatBars> { { Shape::ping, 3, 66.0, 1 } }), shapeStemBeatBars (ofStem (events, 3)));
}

TEST (TheRulesV3, ATurnWithoutAVocalPingsTheTopsInPlaceOfTheirScat)
{
	const auto events = planV3 ({ groove(), P (Kind::dropout, 13, 14) }, makeBars (fullTrack(), fullTrack(), fullTrack(), fullTrack (silent)));
	EXPECT_FALSE (only (events, [] (const Shot& s) { return s.stem == 1 && s.shape == Shape::ping && s.beat == 54.0; }).empty());
	EXPECT_TRUE (only (events, [] (const Shot& s) { return s.stem == 1 && s.shape == Shape::scat && s.beat == 52.0; }).empty());
}

TEST (TheRulesV3, AShotTooCloseToAPingScats)
{
	const auto vocal = perBar ({ { silent, 16 }, { full, 2 }, { silent, 3 }, { full, 2 }, { silent, 41 } });
	const auto events = planV3 ({ groove(), P (Kind::entry, 16, 18, 3), P (Kind::entry, 21, 23, 3) },
								makeBars (fullTrack(), fullTrack(), fullTrack(), vocal));
	EXPECT_EQ ((std::vector<ShapeStemBeatBars> { { Shape::ping, 3, 66.0, 1 }, { Shape::scat, 3, 84.0, 1 } }),
			   shapeStemBeatBars (ofStem (events, 3)));
}

TEST (TheRulesV3, AVocalComingInWhereTheFloorDropsOutLapsToo)
{
	const auto vocal = perBar ({ { silent, 20 }, { full, 44 } });
	const auto events = planV3 ({ groove(), P (Kind::dropout, 20, 22), P (Kind::entry, 20, 64, 3) },
								makeBars (fullTrack(), fullTrack(), fullTrack(), vocal));
	EXPECT_TRUE (contains (stemShapeBeatBars (events), StemShapeBeatBars { 3, Shape::orbit, 76.0, 8 }));
}

namespace
{
	Bars breakOfThree()
	{
		return makeBars (perBar ({ { full, 8 }, { silent, 16 }, { full, 40 } }), fullTrack (full - 3), fullTrack(), fullTrack (full - 6));
	}
}

TEST (TheRulesV3, ABreakMovesTwoOrThreeStemsTogetherInDifferentShapes)
{
	const auto events = planV3 ({ P (Kind::brk, 8, 24) }, breakOfThree());
	const auto atStart = only (events, [] (const Shot& s) { return s.beat == 32.0; });
	EXPECT_GE (atStart.size(), 2u);
	std::vector<std::tuple<int, Shape, double>> found;
	for (const auto& s : atStart)
		found.emplace_back (s.stem, s.shape, s.bars);
	EXPECT_TRUE (contains (found, std::tuple<int, Shape, double> { 2, Shape::orbit, 8 }));   // the loudest, music: the slow lap
	EXPECT_TRUE (contains (found, std::tuple<int, Shape, double> { 3, Shape::orbit, 8 }));   // the vocals carried
}

// his edits deleted 55 of 74 break scats on the tops and the music
TEST (TheRulesV3, InABreakOnlyTheVocalsScatter)
{
	const auto bars = breakOfThree();
	const auto scats = ofShape (detail::breakWishes (0, P (Kind::brk, 8, 24), {}, bars, v3Bpm), Shape::scat);
	EXPECT_FALSE (scats.empty());
	EXPECT_EQ (scats.size(), ofStem (scats, 3).size());
	const auto events = planV3 ({ P (Kind::brk, 8, 24) }, bars);
	EXPECT_TRUE (only (events, [] (const Shot& s) { return s.shape == Shape::scat && s.stem != 3 && 32 <= s.beat && s.beat < 96; }).empty());
}

namespace
{
	Bars hatsInABreak()
	{
		auto bars = makeBars (perBar ({ { full, 8 }, { -30.0, 16 }, { full, 40 } }), fullTrack(), fullTrack(), fullTrack());
		for (int b = 0; b < v3Bars; ++b)
			bars.bright[0][(size_t) b] = (8 <= b && b < 24) ? -32.0 : full - 20;
		return bars;
	}
}

TEST (TheRulesV3, ThreeStemsMayOrbitAtOnce)
{
	const auto events = planV3 ({ P (Kind::brk, 8, 24), P (Kind::highs, 8, 24, 0), P (Kind::entry, 8, 24, 3) }, hatsInABreak());
	EXPECT_EQ (3, maxOrbitsAtOnce);
	int most = 0;
	for (int beat = 0; beat < (int) v3Length; ++beat)
		most = std::max (most, orbitsAt (events, beat));
	EXPECT_EQ (3, most);
}

TEST (TheRulesV3, NeverMoreThanThreeStemsOrbitAtOnce)
{
	const auto events = planV3 ({ P (Kind::brk, 8, 24), P (Kind::highs, 8, 24, 0), P (Kind::entry, 8, 24, 3), P (Kind::solo, 8, 24, 1) },
								hatsInABreak());
	EXPECT_FALSE (ofStem (events, 0).empty()) << "the floor's hats still orbit";
	for (int beat = 0; beat < (int) v3Length; ++beat)
		EXPECT_LE (orbitsAt (events, beat), maxOrbitsAtOnce) << beat;
}

TEST (TheRulesV3, NothingStartsOnTheOneOfAReturn)
{
	auto found = returnedAt16();
	found.push_back (P (Kind::dropout, 15, 16));
	found.push_back (P (Kind::entry, 16, 64, 3));
	const auto events = planV3 (found, makeBars (floorOutFor8(), fullTrack(), fullTrack(), perBar ({ { silent, 16 }, { full, 48 } })));
	EXPECT_FALSE (contains (beats (events), 64.0));
}

TEST (TheRulesV3, ABuildRisesTheRisingMoverAsInV2)
{
	const auto other = concat (concat (perBar ({ { quiet, 8 } }), ramp (quiet, 2.0, 1, 7)), perBar ({ { full, 50 } }));
	const auto events = planV3 ({ P (Kind::build, 8, 14, 2) }, makeBars (fullTrack(), fullTrack(), other, fullTrack (quiet)));
	EXPECT_TRUE (contains (shapeStemBeatBars (events), ShapeStemBeatBars { Shape::rise, 2, 40.0, 4 }));
}

namespace
{
	using StemDirection = std::pair<int, bool>;
	std::vector<StemDirection> stemDirections (const std::vector<Shot>& shots)
	{
		std::vector<StemDirection> result;
		for (const auto& s : shots)
			result.emplace_back (s.stem, s.reversed);
		return result;
	}
}

// his chains flip direction from lap to lap 145 times, keep it 80 times
TEST (TheRulesV3, LapsOnOneStemTurnTheOtherWayFromLapToLap)
{
	std::vector<Shot> events { ev (2, 0, Shape::orbit, 8), ev (2, 32, Shape::orbit, 8), ev (2, 64, Shape::orbit, 4),
							   ev (3, 16, Shape::orbit, 8), ev (3, 48, Shape::orbit, 8) };
	alternatePerStem (events);
	EXPECT_EQ ((std::vector<StemDirection> { { 2, false }, { 2, true }, { 2, false }, { 3, false }, { 3, true } }), stemDirections (events));
}

TEST (TheRulesV3, ALoneOrbitAndTheFirstAfterAPauseGoForward)
{
	std::vector<Shot> events { ev (2, 0, Shape::orbit, 4), ev (2, 16, Shape::orbit, 4), ev (2, 40, Shape::orbit, 4), ev (1, 4, Shape::orbit, 2) };
	alternatePerStem (events);
	EXPECT_EQ ((std::vector<bool> { false, true, false, false }), directions (events));
}

TEST (TheRulesV3, OtherShapesAreLeftAloneAndDoNotBreakAChain)
{
	std::vector<Shot> events { ev (2, 0, Shape::orbit, 4), ev (2, 16, Shape::scat, 1), ev (2, 16, Shape::orbit, 4) };
	events[1].reversed = false;
	alternatePerStem (events);
	EXPECT_EQ ((std::vector<bool> { false, false, true }), directions (events));
}

TEST (TheRulesV3, TheMusicSLapsUnderTheGrooveAlternate)
{
	const auto laps = ofShape (ofStem (planV3 ({ groove() }, fullMix()), 2), Shape::orbit);
	EXPECT_EQ (alternating ((int) laps.size()), directions (laps));
}

TEST (TheRulesV3, TheDensityStaysUnderTheCap)
{
	std::vector<Passage> found { groove(), P (Kind::entry, 4, 64, 3) };
	for (int bar = 3; bar < 64; bar += 4)
		found.push_back (P (Kind::dropout, bar, bar + 1));
	const auto events = planV3 (found, makeBars (fullTrack(), fullTrack(), fullTrack(), perBar ({ { silent, 4 }, { full, 60 } })));
	const double window = densityWindowSeconds * v3Bpm / 60.0;
	auto all = beats (events);
	std::sort (all.begin(), all.end());
	for (size_t i = 0; i < all.size(); ++i)
	{
		int inside = 0;
		for (size_t j = i; j < all.size(); ++j)
			inside += all[j] < all[i] + window ? 1 : 0;
		EXPECT_LE (inside, densityMaxPerWindow) << all[i];
	}
}

// --- TheDrumGapsV3 -------------------------------------------------------------------------------

namespace
{
	std::vector<Shot> planGaps (const std::vector<std::pair<int, int>>& gaps, std::optional<Bars> bars = {},
								std::optional<std::vector<Passage>> found = {})
	{
		std::vector<Gap> given;
		for (const auto& [start, end] : gaps)
			given.push_back ({ start, end });
		return eventsFromRoles (found ? *found : std::vector<Passage> { groove() },
								bars ? *bars : withBeats (makeBars (fullTrack(), fullTrack(), fullTrack(), fullTrack())),
								v3Length, v3Bpm, given);
	}

	std::vector<Shot> at (const std::vector<Shot>& events, int stem, double start, double end)
	{
		return only (events, [=] (const Shot& s) { return s.stem == stem && start <= s.beat && s.beat < end; });
	}

	bool scatOrPing (const Shot& s) { return s.shape == Shape::scat || s.shape == Shape::ping; }

	// The vocals only in bars 9-11: too short to be carried.
	Bars aVocalShot()
	{
		return withBeats (makeBars (fullTrack(), fullTrack(), fullTrack(), perBar ({ { silent, 9 }, { full, 3 }, { silent, v3Bars - 12 } })));
	}
}

TEST (TheDrumGapsV3, TheTopsAccentAShortGapFromItsFirstBeatHalfABar)
{
	const auto events = at (planGaps ({ { 41, 43 } }), 1, 41, 42);
	EXPECT_EQ ((std::vector<BeatBars> { { 41.0, 0.5 } }), beatBars (events));
	ASSERT_FALSE (events.empty());
	EXPECT_TRUE (scatOrPing (events[0]));
}

TEST (TheDrumGapsV3, AGapOfThreeOrFourBeatsGetsAOneBarAccent)
{
	for (const auto& gap : std::vector<std::pair<int, int>> { { 41, 44 }, { 41, 45 } })
		EXPECT_EQ ((std::vector<BeatBars> { { 41.0, 1 } }), beatBars (at (planGaps ({ gap }), 1, 41, 42))) << gap.second;
}

TEST (TheDrumGapsV3, TheVocalsAnswerOnTheGapSSecondBeat)
{
	const auto events = at (planGaps ({ { 41, 43 } }, aVocalShot()), 3, 41, 44);
	EXPECT_EQ ((std::vector<BeatBars> { { 42.0, 0.5 } }), beatBars (events));
	ASSERT_FALSE (events.empty());
	EXPECT_TRUE (scatOrPing (events[0]));
}

TEST (TheDrumGapsV3, CarriedVocalsLapOnAcrossAGap)
{
	const auto events = planGaps ({ { 41, 43 } });
	EXPECT_TRUE (only (at (events, 3, 40, 48), [] (const Shot& s) { return s.shape != Shape::orbit; }).empty());
	EXPECT_FALSE (only (events, [] (const Shot& s) { return s.stem == 3 && span (s).first < 42 && 42 < span (s).second; }).empty());
}

TEST (TheDrumGapsV3, NoEventOnAStemThatIsSilentInTheGap)
{
	const auto bars = withBeats (makeBars (fullTrack(), fullTrack(), fullTrack(), fullTrack()), { { 1, range (40, 44) }, { 3, range (40, 44) } });
	const auto events = planGaps ({ { 41, 43 } }, bars);
	EXPECT_TRUE (at (events, 1, 40, 44).empty());
	EXPECT_TRUE (at (events, 3, 40, 44).empty());
}

TEST (TheDrumGapsV3, TheMusicOrbitRunsOnAcrossAGap)
{
	const auto without = planGaps ({});
	const auto music = ofStem (planGaps ({ { 41, 43 } }), 2);
	EXPECT_EQ (ofStem (without, 2), music);
	EXPECT_FALSE (only (music, [] (const Shot& s) { return s.beat == 32.0 && s.shape == Shape::orbit && s.bars == 8; }).empty());   // the lap over beat 41
}

TEST (TheDrumGapsV3, OneGapGroupInFourBars)
{
	const auto events = planGaps ({ { 41, 43 }, { 49, 51 }, { 61, 63 } });
	EXPECT_FALSE (at (events, 1, 41, 42).empty());
	EXPECT_TRUE (at (events, 1, 49, 50).empty());
	EXPECT_TRUE (at (events, 3, 49, 51).empty());
	EXPECT_FALSE (at (events, 1, 61, 62).empty());
}

TEST (TheDrumGapsV3, ADrumFillOfGapsDoesNotMachineGun)
{
	std::vector<std::pair<int, int>> gaps;
	for (int beat = 161; beat < 192; beat += 2)
		gaps.emplace_back (beat, beat + 1);
	const auto events = planGaps (gaps);
	for (const int stem : { 1, 3 })
	{
		auto stemBeats = beats (ofStem (events, stem));
		std::sort (stemBeats.begin(), stemBeats.end());
		for (size_t i = 1; i < stemBeats.size(); ++i)
			EXPECT_GE (stemBeats[i] - stemBeats[i - 1], minGapBeats);
	}
	const auto accents = only (events, [] (const Shot& s) { return s.shape != Shape::orbit; });
	std::vector<int> groups;
	for (const auto& [start, end] : gaps)
		if (! at (accents, 1, start, end).empty() || ! at (accents, 3, start, start + 2).empty())
			groups.push_back (start);
	for (size_t i = 1; i < groups.size(); ++i)
		EXPECT_GE (groups[i] - groups[i - 1], 4 * gapGroupEveryBars);
}

TEST (TheDrumGapsV3, TheFloorNeverMovesInAGap)
{
	EXPECT_TRUE (ofStem (planGaps ({ { 41, 43 }, { 101, 105 } }), 0).empty());
}

TEST (TheDrumGapsV3, GapsGoBeforeThePhraseEndScats)
{
	const auto events = planGaps ({ { 61, 63 } });   // bar 16, where the tops' phrase scat sits
	EXPECT_FALSE (only (events, [] (const Shot& s) { return s.stem == 1 && s.beat == 61.0 && s.bars == 0.5; }).empty());
	EXPECT_TRUE (only (events, [] (const Shot& s) { return s.stem == 1 && s.beat == 60.0; }).empty());
}

// --- TheLongHatsV3 -------------------------------------------------------------------------------

namespace
{
	// The floor plays hats alone (or, hats false, full band) in [start, end).
	Bars floorHats (int start, int end, bool hats = true)
	{
		auto bars = makeBars (fullTrack(), fullTrack (full - 6), fullTrack (full - 6), fullTrack (full - 6));
		for (int b = 0; b < v3Bars; ++b)
		{
			const bool inside = start <= b && b < end;
			bars.level[0][(size_t) b] = inside ? -30.0 : full;
			bars.bright[0][(size_t) b] = inside ? (hats ? -32.0 : -55.0) : full - 20;
		}
		return bars;
	}

	std::vector<std::tuple<double, double, bool>> lapsOf (const std::vector<Shot>& events, int stem)
	{
		std::vector<std::tuple<double, double, bool>> result;
		for (const auto& s : ofShape (ofStem (events, stem), Shape::orbit))
			result.emplace_back (s.beat, s.bars, s.reversed);
		return result;
	}

	using LapWithDirection = std::tuple<double, double, bool>;
}

TEST (TheLongHatsV3, ALongFloorHighsPassageIsCoveredBySlowLapsBackAndForth)
{
	const auto events = eventsFromRoles ({ P (Kind::highs, 8, 20, 0) }, floorHats (8, 20), v3Length, 120.0);
	EXPECT_EQ ((std::vector<LapWithDirection> { { 32.0, 8, false }, { 64.0, 4, true } }), lapsOf (events, 0));
}

TEST (TheLongHatsV3, TheLastLapStopsWhereThePassageEnds)
{
	const auto events = eventsFromRoles ({ P (Kind::highs, 8, 23, 0) }, floorHats (8, 23), v3Length, 120.0);
	const auto laps = lapsOf (events, 0);
	EXPECT_EQ ((std::vector<LapWithDirection> { { 36.0, 8, false }, { 68.0, 4, true }, { 84.0, 2, false } }), laps);
	ASSERT_FALSE (laps.empty());
	EXPECT_EQ (23 * 4.0, std::get<0> (laps.back()) + 4 * std::get<1> (laps.back()));
}

TEST (TheLongHatsV3, AFullBandFloorNeverMovesEvenInALongHighsPassage)
{
	const auto events = eventsFromRoles ({ P (Kind::highs, 8, 23, 0) }, floorHats (8, 23, false), v3Length, 120.0);
	EXPECT_TRUE (ofStem (events, 0).empty());
}

TEST (TheLongHatsV3, AShortFloorHighsPassageStaysAsBefore)
{
	const auto events = eventsFromRoles ({ P (Kind::highs, 8, 15, 0) }, floorHats (8, 15), v3Length, 120.0);
	EXPECT_EQ ((std::vector<double> { 32.0, 48.0 }), beats (ofShape (ofStem (events, 0), Shape::orbit)));
}

TEST (TheLongHatsV3, HatsInTheTopsLapTheTopsBackAndForthTheFloorStays)
{
	const auto floor = perBar ({ { silent, 15 }, { full, v3Bars - 15 } });
	const auto bars = makeBars (floor, fullTrack (-31.0), fullTrack (-22.0), fullTrack (-38.0));
	const auto found = findAllPassages (bars);
	EXPECT_TRUE (contains (found, P (Kind::hats, 0, 15, 1)));
	const auto events = eventsFromRoles (found, bars, v3Length, 138.0);
	EXPECT_EQ ((std::vector<LapWithDirection> { { 4.0, 8, false }, { 36.0, 4, true }, { 52.0, 2, false } }), lapsOf (events, 1));
	EXPECT_TRUE (ofStem (events, 0).empty());
}

TEST (TheLongHatsV3, OneOtherOrbitAtMostBesideTheLaps)
{
	const auto floor = perBar ({ { silent, 15 }, { full, v3Bars - 15 } });
	const auto bars = makeBars (floor, fullTrack (-31.0), fullTrack (-22.0), fullTrack (-24.0));
	const auto events = eventsFromRoles (findAllPassages (bars), bars, v3Length, 138.0);
	for (int beat = 0; beat < 60; ++beat)
		EXPECT_LE (orbitsAt (events, beat), maxOrbitsAtOnce) << beat;
}

// --- TheBridgedSoundRule -------------------------------------------------------------------------

namespace
{
	std::optional<Shot> bridged (const Shot& s, const Bars& bars) { return fitToSound (s, bars, SoundRule::bridged); }
}

TEST (TheBridgedSoundRule, TheConstantsAreTheDecidedOnes)
{
	EXPECT_EQ (2, soundBridgeBars);
	EXPECT_EQ (4, entryLeadBeats);
}

TEST (TheBridgedSoundRule, ARestOfTwoBarsInsideAStretchDoesNotEndTheSound)
{
	const auto bars = musicFor ({ { full, 12 }, { silent, 2 }, { full, 50 } });
	const auto event = ev (2, 32, Shape::orbit, 8);
	EXPECT_NE (std::optional<Shot> (event), fitToSound (event, bars));   // the strict rule (v2) cuts it short
	EXPECT_EQ (event, bridged (event, bars));
}

TEST (TheBridgedSoundRule, TheEventMayEndInsideABridgedRest)
{
	const auto event = ev (2, 32, Shape::orbit, 8);
	EXPECT_EQ (event, bridged (event, musicFor ({ { full, 15 }, { silent, 2 }, { full, 47 } })));
}

TEST (TheBridgedSoundRule, ARestOfThreeBarsEndsTheSound)
{
	EXPECT_EQ (4, bridged (ev (2, 32, Shape::orbit, 8), musicFor ({ { full, 12 }, { silent, 3 }, { full, 49 } }))->bars);
}

TEST (TheBridgedSoundRule, TheStemGoneForGoodStillShortens)
{
	EXPECT_EQ (2, bridged (ev (2, 32, Shape::orbit, 8), musicFor ({ { full, 11 }, { silent, 53 } }))->bars);
}

TEST (TheBridgedSoundRule, SilenceAtTheTrackEndIsNotBridged)
{
	// bars 56-59, not into 62-63
	EXPECT_EQ (4, bridged (ev (2, 56 * 4, Shape::orbit, 8), musicFor ({ { full, 62 }, { silent, 2 } }))->bars);
}

TEST (TheBridgedSoundRule, TheLeadBeforeTheFirstSoundDoesNotCount)
{
	const auto event = ev (2, 15 * 4, Shape::orbit, 8);
	EXPECT_EQ (event, bridged (event, musicFor ({ { silent, 16 }, { full, 48 } })));
}

TEST (TheBridgedSoundRule, MoreThanTheLeadBeforeTheFirstSoundDoes)
{
	EXPECT_FALSE (bridged (ev (2, 14 * 4, Shape::orbit, 2), musicFor ({ { silent, 16 }, { full, 48 } })));
}

TEST (TheBridgedSoundRule, TheLeadOnTheBeatGrid)
{
	const auto bars = withBeats (musicFor ({ { full, 64 } }), { { 2, range (0, 61) } });
	const auto event = ev (2, 57, Shape::orbit, 8);   // the first sound on beat 61: a lead of 4 beats
	EXPECT_EQ (event, bridged (event, bars));
	EXPECT_FALSE (bridged (ev (2, 56, Shape::orbit, 2), bars));   // 5 beats ahead is too early
}

TEST (TheBridgedSoundRule, ABeatGridRestOfNineBeatsEndsTheSound)
{
	const auto bars = withBeats (musicFor ({ { full, 64 } }), { { 2, range (80, 89) } });
	EXPECT_EQ (4, bridged (ev (2, 64, Shape::orbit, 8), bars)->bars);
}

TEST (TheBridgedSoundRule, ABeatGridRestOfEightBeatsDoesNot)
{
	const auto bars = withBeats (musicFor ({ { full, 64 } }), { { 2, range (80, 88) } });
	const auto event = ev (2, 64, Shape::orbit, 8);
	EXPECT_EQ (event, bridged (event, bars));
}

TEST (TheBridgedSoundRule, NothingStartsLateUnlessTheStemSoundsToTheEnd)
{
	EXPECT_FALSE (bridged (ev (2, 62 * 4, Shape::scat, 0.5), musicFor ({ { full, 63 }, { silent, 1 } })));
	EXPECT_TRUE (bridged (ev (2, 62 * 4, Shape::scat, 0.5), musicFor ({ { full, 64 } })));
}

TEST (TheBridgedSoundRule, OverrunsCountByEitherRule)
{
	const auto bars = musicFor ({ { full, 12 }, { silent, 2 }, { full, 50 } });
	const std::vector<Shot> events { ev (2, 32, Shape::orbit, 8) };
	EXPECT_EQ (1, overruns (events, bars));
	EXPECT_EQ (0, overruns (events, bars, SoundRule::bridged));
}

// --- TheRulesV3OnContent: v2's hard rules hold for v3, over the same tracks -----------------------
// (test_the_rules_write_no_speed is not here: a Shot has no speed to write.)

TEST (TheRulesV3OnContent, TheFloorStemNeverMoves) { theFloorStemNeverMoves (rulesV3); }
TEST (TheRulesV3OnContent, OnlyAudibleStemsMove) { onlyAudibleStemsMove (rulesV3); }
TEST (TheRulesV3OnContent, TwoBeatsAtLeastBetweenEventsOnAStem) { twoBeatsAtLeastBetweenEventsOnAStem (rulesV3); }
TEST (TheRulesV3OnContent, AllInsideTheTrack) { allInsideTheTrack (rulesV3); }

// A steady full mix is a groove in v3: the music and the vocals lap, the tops accent.
TEST (TheRulesV3OnContent, ATrackWithoutPassagesGetsNoEvents)
{
	std::set<std::pair<int, Shape>> kinds;
	for (const auto& e : rulesV3 (trackBars * 4.0, contentTracks()[0].bars, 120.0))
		kinds.insert ({ e.stem, e.shape });
	EXPECT_EQ ((std::set<std::pair<int, Shape>> { { 1, Shape::scat }, { 2, Shape::orbit }, { 3, Shape::orbit } }), kinds);
}

TEST (TheRulesV3OnContent, TheContentTracksDoGetEvents)
{
	for (const auto& o : each (rulesV3))
		if (o.name != "silent upper")
			EXPECT_FALSE (o.events.empty()) << o.name;
}

TEST (TheRulesV3OnContent, EveryOrbitIsALapOfTwoFourOrEightBars) { everyOrbitIsALapOfTwoFourOrEightBars (rulesV3); }
TEST (TheRulesV3OnContent, TheSameContentGivesTheSameEvents) { theSameContentGivesTheSameEvents (rulesV3); }
TEST (TheRulesV3OnContent, TheRulesNeverPlaceAQuarterBar) { theRulesNeverPlaceAQuarterBar (rulesV3); }

TEST (TheRulesV3OnContent, NeverMoreThanThreeOrbitsAtOnce)
{
	for (const auto& o : each (rulesV3))
		for (int beat = 0; beat < trackBars * 4; ++beat)
			EXPECT_LE (orbitsAt (o.events, beat), 3) << o.name;
}

TEST (TheRulesV3OnContent, NoEventOutlastsItsSoundByTheBridgedRule)
{
	for (const auto& o : each (rulesV3))
		EXPECT_EQ (0, overruns (o.events, o.bars, SoundRule::bridged)) << o.name;
}

// --- TheRulesV4OnContent: v4 is v3 without attacks and keeps v2's hard rules (2026-12-15) ----------
// These tracks carry no attacks per beat, so v4 finds no roll (EventRulesRolls.cpp) and places what v3 places;
// the properties hold it to the same hard rules.

TEST (TheRulesV4OnContent, WithoutAttacksItIsExactlyRulesV3)
{
	for (const auto& track : contentTracks())
		EXPECT_EQ (rulesV3 (trackBars * 4.0, track.bars, 120.0), rulesV4 (trackBars * 4.0, track.bars, 120.0)) << track.name;
}

TEST (TheRulesV4OnContent, TheFloorStemNeverMoves) { theFloorStemNeverMoves (rulesV4); }
TEST (TheRulesV4OnContent, OnlyAudibleStemsMove) { onlyAudibleStemsMove (rulesV4); }
TEST (TheRulesV4OnContent, TwoBeatsAtLeastBetweenEventsOnAStem) { twoBeatsAtLeastBetweenEventsOnAStem (rulesV4); }
TEST (TheRulesV4OnContent, AllInsideTheTrack) { allInsideTheTrack (rulesV4); }
TEST (TheRulesV4OnContent, EveryOrbitIsALapOfTwoFourOrEightBars) { everyOrbitIsALapOfTwoFourOrEightBars (rulesV4); }
TEST (TheRulesV4OnContent, TheSameContentGivesTheSameEvents) { theSameContentGivesTheSameEvents (rulesV4); }
TEST (TheRulesV4OnContent, TheRulesNeverPlaceAQuarterBar) { theRulesNeverPlaceAQuarterBar (rulesV4); }

TEST (TheRulesV4OnContent, RuleSetV4NeedsTheAnalysisAndSelectsRulesV4)
{
	EXPECT_TRUE (needsAnalysis (RuleSet::v4));
	const auto tracks = contentTracks();   // a reference into the returned vector would outlive it
	const auto& track = tracks[0];
	EXPECT_EQ (rulesV4 (trackBars * 4.0, track.bars, 120.0), rulesFor (RuleSet::v4, trackBars * 4.0, &track.bars, 120.0));
	EXPECT_TRUE (rulesFor (RuleSet::v4, trackBars * 4.0, nullptr, 120.0).empty()) << "no bars, no events, as v2 and v3";
}

// --- Speeds as note values (2026-12-20): the rules' "N cycles in a shot" become note values in one place ---------

TEST (TheRulesNoteValues, CyclesInAShotAreTheNearestNoteValue)
{
	EXPECT_EQ (cyclesIn (8.0, 1.0), a3t::NoteValue::eightBars);
	EXPECT_EQ (cyclesIn (2.0, 2.0), a3t::NoteValue::oneBar);
	EXPECT_EQ (cyclesIn (1.0, 4.0), a3t::NoteValue::quarter);
	EXPECT_EQ (cyclesIn (0.5, 4.0), a3t::NoteValue::eighth);
	EXPECT_EQ (cyclesIn (0.25, 1.0), a3t::NoteValue::quarter);
}

// v1 to v3 set no speed: an orbit laps once in its bars, as lapSeconds chose them; CROSS and SCAT hop every beat. So
// their shots play exactly as they did when a speed was laps per shot.
TEST (TheRulesNoteValues, AnUnsetSpeedIsALapInTheOrbitsBarsAndAHopABeat)
{
	for (const double bars : { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0 })
	{
		const Shot orbit { 0, 0.0, Shape::orbit, bars };
		EXPECT_DOUBLE_EQ (a3t::lengthInBeats (speedOf (orbit)), bars * 4.0) << bars;
	}
	EXPECT_EQ (speedOf (Shot { 0, 0.0, Shape::ping, 8.0 }), a3t::NoteValue::quarter);
	EXPECT_EQ (speedOf (Shot { 0, 0.0, Shape::scat, 1.0 }), a3t::NoteValue::quarter);
	Shot set { 0, 0.0, Shape::orbit, 8.0 };
	set.speed = a3t::NoteValue::eighthTriplet;
	EXPECT_EQ (speedOf (set), a3t::NoteValue::eighthTriplet) << "a speed set is kept";
}

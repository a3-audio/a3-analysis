// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "A3tAdapter.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

using namespace a3tadapter;

namespace
{
	const double notANumber = std::numeric_limits<double>::quiet_NaN();
	const double infinity = std::numeric_limits<double>::infinity();

	a3t::Event shot (int stem, double beat)
	{
		a3t::Event e;
		e.type = a3t::EventType::shot;
		e.stem = stem;
		e.beat = beat;
		return e;
	}

	a3t::Event position (int stem, double beat, double azimuth, double elevation)
	{
		a3t::Event e;
		e.type = a3t::EventType::setpos;
		e.stem = stem;
		e.beat = beat;
		e.azimuth = azimuth;
		e.elevation = elevation;
		return e;
	}

	a3t::Event unknownEvent (int stem, double beat)
	{
		a3t::Event e;
		e.type = a3t::EventType::unknown;
		e.stem = stem;
		e.beat = beat;
		e.raw = juce::JSON::parse (R"({"type":"future","stem":1,"beat":8,"colour":"red"})");
		return e;
	}

	stemevents::EventList listOf (const std::vector<stemevents::Event>& events)
	{
		stemevents::EventList list;
		for (const auto& e : events)
			list.add (e);
		return list;
	}
}

TEST (A3tAdapter, ShotsMapEveryField)
{
	auto e = shot (2, 8.5);
	e.shape = a3t::Shape::scat;
	e.bars = 2.0;
	e.reversed = true;
	e.speed = a3t::NoteValue::eighthDotted;
	e.seed = 18446744073709551615ull;
	e.active = false;
	e.origin = a3t::Origin::prepared;

	const auto shots = shotsFrom ({ e });
	ASSERT_EQ (shots.size(), 1u);
	EXPECT_EQ (shots[0].stem, 2);
	EXPECT_DOUBLE_EQ (shots[0].beat, 8.5);
	EXPECT_EQ (shots[0].shape, motionlite::Shape::scat);
	EXPECT_DOUBLE_EQ (shots[0].lengthBars, 2.0);
	EXPECT_TRUE (shots[0].reversed);
	EXPECT_EQ (shots[0].speed, a3t::NoteValue::eighthDotted);
	EXPECT_EQ (shots[0].seed, 18446744073709551615ull);
	EXPECT_FALSE (shots[0].active);
	EXPECT_EQ (shots[0].origin, stemevents::Origin::prepared);
}

TEST (A3tAdapter, HeightModulationMapsBothWays)
{
	auto e = shot (1, 4.0);
	e.shape = a3t::Shape::rise;
	e.elevBase = 25.0;
	e.elevDepth = 40.0;
	e.elevRate = a3t::NoteValue::twoBars;
	e.elevInvert = true;
	const auto shots = shotsFrom ({ e });
	ASSERT_EQ (shots.size(), 1u);
	EXPECT_EQ (shots[0].elev.base, 25.0f);
	EXPECT_EQ (shots[0].elev.depth, 40.0f);
	EXPECT_EQ (shots[0].elev.rate, a3t::NoteValue::twoBars);
	EXPECT_TRUE (shots[0].elev.invert);
	const auto back = toA3tShot (shots[0]);
	EXPECT_EQ (back.elevBase, std::optional<double> (25.0));
	EXPECT_EQ (back.elevDepth, std::optional<double> (40.0));
	EXPECT_EQ (back.elevRate, a3t::NoteValue::twoBars);
	EXPECT_TRUE (back.elevInvert);

	const auto plain = shotsFrom ({ shot (1, 4.0) });
	EXPECT_FALSE (plain[0].elev.base.has_value());
	EXPECT_FALSE (plain[0].elev.depth.has_value());
	EXPECT_FALSE (toA3tShot (plain[0]).elevBase.has_value()) << "unset stays unset";
	EXPECT_FALSE (toA3tShot (plain[0]).elevRate.has_value()) << "an unset rate too";
}

TEST (A3tAdapter, AllFourShapesMapByName)
{
	const a3t::Shape from[] = { a3t::Shape::orbit, a3t::Shape::ping, a3t::Shape::rise, a3t::Shape::scat };
	const motionlite::Shape to[] = { motionlite::Shape::orbit, motionlite::Shape::ping, motionlite::Shape::rise, motionlite::Shape::scat };
	for (int i = 0; i < 4; ++i)
	{
		auto e = shot (0, 1.0);
		e.shape = from[i];
		EXPECT_EQ (shotsFrom ({ e }).at (0).shape, to[i]);
	}
}

TEST (A3tAdapter, ShotsSkipOtherTypesBadStemsAndNonFiniteBeats)
{
	const auto shots = shotsFrom ({ position (0, 1.0, 10, 5), unknownEvent (1, 2.0), shot (4, 3.0), shot (-1, 3.0),
									shot (0, notANumber), shot (0, infinity), shot (3, 4.0) });
	ASSERT_EQ (shots.size(), 1u);
	EXPECT_EQ (shots[0].stem, 3);
	EXPECT_DOUBLE_EQ (shots[0].beat, 4.0);
}

TEST (A3tAdapter, InvalidBarsFallBack)
{
	auto a = shot (0, 1.0);
	a.bars = -3.0;
	auto b = shot (1, 1.0);
	b.bars = notANumber;
	const auto shots = shotsFrom ({ a, b });
	ASSERT_EQ (shots.size(), 2u);
	EXPECT_DOUBLE_EQ (shots[0].lengthBars, 4.0);
	EXPECT_DOUBLE_EQ (shots[1].lengthBars, 4.0);
}

TEST (A3tAdapter, ShotsAreSortedByBeatThenStem)
{
	const auto shots = shotsFrom ({ shot (2, 8.0), shot (1, 4.0), shot (0, 8.0), shot (3, 0.0) });
	ASSERT_EQ (shots.size(), 4u);
	EXPECT_EQ (shots[0].stem, 3);
	EXPECT_EQ (shots[1].stem, 1);
	EXPECT_EQ (shots[2].stem, 0);
	EXPECT_EQ (shots[3].stem, 2);
}

TEST (A3tAdapter, ShotsAreCappedAtTheListLimit)
{
	std::vector<a3t::Event> events;
	for (int i = 0; i < stemevents::maxEvents + 10; ++i)
		events.push_back (shot (i % 4, (double) i));
	EXPECT_EQ ((int) shotsFrom (events).size(), stemevents::maxEvents);
}

TEST (A3tAdapter, PositionsMapAndSortByStemThenBeat)
{
	auto reset = position (1, 2.0, 0, 0);
	reset.type = a3t::EventType::resetpos;
	const auto positions = positionsFrom ({ position (2, 4.0, 30.0, 10.0), reset, position (1, 1.0, -45.5, 20.0), shot (0, 0.0) });
	ASSERT_EQ (positions.size(), 3u);
	EXPECT_EQ (positions[0].stem, 1);
	EXPECT_DOUBLE_EQ (positions[0].beat, 1.0);
	EXPECT_FALSE (positions[0].reset);
	EXPECT_FLOAT_EQ (positions[0].azimuth, -45.5f);
	EXPECT_FLOAT_EQ (positions[0].elevation, 20.0f);
	EXPECT_EQ (positions[1].stem, 1);
	EXPECT_TRUE (positions[1].reset);
	EXPECT_FLOAT_EQ (positions[1].azimuth, 0.0f);
	EXPECT_FLOAT_EQ (positions[1].elevation, 0.0f);
	EXPECT_EQ (positions[2].stem, 2);
}

TEST (A3tAdapter, HostileValuesAreDropped)
{
	auto resetWithJunk = position (3, 1.0, 1e300, 1e300);
	resetWithJunk.type = a3t::EventType::resetpos;
	const auto positions = positionsFrom ({ position (0, 1.0, 1e300, -1e300), position (0, notANumber, 1, 1), position (1, 1.0, 1, infinity),
											position (1, 2.0, notANumber, 1), position (2, infinity, 1, 1), resetWithJunk });
	ASSERT_EQ (positions.size(), 2u);
	EXPECT_EQ (positions[0].stem, 0);
	EXPECT_FLOAT_EQ (positions[0].azimuth, 180.0f);
	EXPECT_FLOAT_EQ (positions[0].elevation, -90.0f);
	EXPECT_EQ (positions[1].stem, 3);
	EXPECT_TRUE (positions[1].reset);
	EXPECT_FLOAT_EQ (positions[1].azimuth, 0.0f);
}

TEST (A3tAdapter, OutOfRangeStemIsDropped)
{
	const auto positions = positionsFrom ({ position (4, 1.0, 1, 1), position (-1, 1.0, 1, 1), position (3, 1.0, 1, 1) });
	ASSERT_EQ (positions.size(), 1u);
	EXPECT_EQ (positions[0].stem, 3);
}

TEST (A3tAdapter, InactivePositionIsSkipped)
{
	auto off = position (0, 1.0, 10, 10);
	off.active = false;
	const auto positions = positionsFrom ({ off, position (0, 2.0, 20, 20) });
	ASSERT_EQ (positions.size(), 1u);
	EXPECT_DOUBLE_EQ (positions[0].beat, 2.0);
}

TEST (A3tAdapter, LaterPositionOnTheSameSlotWins)
{
	auto reset = position (0, 4.0, 0, 0);
	reset.type = a3t::EventType::resetpos;
	auto positions = positionsFrom ({ position (0, 4.0, 10, 10), position (0, 4.0, 99, 50) });
	ASSERT_EQ (positions.size(), 1u);
	EXPECT_FLOAT_EQ (positions[0].azimuth, 99.0f);

	positions = positionsFrom ({ position (0, 4.0, 10, 10), reset });
	ASSERT_EQ (positions.size(), 1u);
	EXPECT_TRUE (positions[0].reset);
}

TEST (A3tAdapter, PositionsAreCappedAtTheListLimit)
{
	std::vector<a3t::Event> events;
	for (int i = 0; i < stemevents::maxEvents + 10; ++i)
		events.push_back (position (i % 4, (double) i, 1, 1));
	EXPECT_EQ ((int) positionsFrom (events).size(), stemevents::maxEvents);
}

TEST (A3tAdapter, ToA3tWritesShotsBack)
{
	stemevents::Event e;
	e.stem = 1;
	e.beat = 16.0;
	e.shape = motionlite::Shape::rise;
	e.lengthBars = 8.0;
	e.reversed = true;
	e.speed = a3t::NoteValue::thirtySecond;
	e.seed = 77;
	e.active = false;
	e.origin = stemevents::Origin::prepared;

	const auto out = toA3t (listOf ({ e }), {});
	ASSERT_EQ (out.size(), 1u);
	EXPECT_EQ (out[0].type, a3t::EventType::shot);
	EXPECT_EQ (out[0].stem, 1);
	EXPECT_DOUBLE_EQ (out[0].beat, 16.0);
	EXPECT_EQ (out[0].shape, a3t::Shape::rise);
	EXPECT_DOUBLE_EQ (out[0].bars, 8.0);
	EXPECT_TRUE (out[0].reversed);
	EXPECT_EQ (out[0].speed, a3t::NoteValue::thirtySecond);
	EXPECT_EQ (out[0].seed, 77u);
	EXPECT_FALSE (out[0].active);
	EXPECT_EQ (out[0].origin, a3t::Origin::prepared);
}

TEST (A3tAdapter, NonShotEventsSurviveTheRoundTrip)
{
	auto reset = position (2, 12.0, 0, 0);
	reset.type = a3t::EventType::resetpos;
	reset.origin = a3t::Origin::prepared;
	const std::vector<a3t::Event> original { shot (0, 4.0), position (1, 4.0, 33.0, 12.0), unknownEvent (1, 8.0), reset, shot (2, 8.0) };

	stemevents::EventList list;
	for (const auto& e : shotsFrom (original))
		list.add (e);
	const auto back = toA3t (list, original);

	ASSERT_EQ (back.size (), original.size());
	auto expected = original;
	a3t::sortEvents (expected);
	for (size_t i = 0; i < back.size(); ++i)
		EXPECT_TRUE (back[i] == expected[i]) << "event " << i;
	const auto unknownIt = std::find_if (back.begin(), back.end(), [] (const a3t::Event& e) { return e.type == a3t::EventType::unknown; });
	ASSERT_NE (unknownIt, back.end());
	EXPECT_EQ (juce::JSON::toString (unknownIt->raw, true), juce::JSON::toString (unknownEvent (1, 8.0).raw, true));
}

TEST (A3tAdapter, ToA3tDropsTheShotsTheListNoLongerHas)
{
	const std::vector<a3t::Event> original { shot (0, 4.0), shot (1, 5.0), position (0, 4.0, 1, 1) };
	const auto back = toA3t (listOf ({ shotsFrom (original)[0] }), original);
	ASSERT_EQ (back.size(), 2u);
	EXPECT_EQ (back[0].type, a3t::EventType::setpos);
	EXPECT_EQ (back[1].type, a3t::EventType::shot);
	EXPECT_EQ (back[1].stem, 0);
}

TEST (A3tAdapter, CapKeepsPositionsOverShots)
{
	std::vector<a3t::Event> others;
	for (int i = 0; i < a3t::maxEvents - 2; ++i)
		others.push_back (position (i % 4, (double) i, 1, 1));
	others.push_back (unknownEvent (0, 1000.0));

	stemevents::EventList list;
	for (int i = 0; i < 5; ++i)
	{
		stemevents::Event e;
		e.stem = i % 4;
		e.beat = 2000.0 + i;
		list.add (e);
	}
	const auto out = toA3t (list, others);
	EXPECT_EQ ((int) out.size(), a3t::maxEvents);
	int positions = 0, unknowns = 0, shots = 0;
	for (const auto& e : out)
	{
		positions += e.type == a3t::EventType::setpos;
		unknowns += e.type == a3t::EventType::unknown;
		shots += e.type == a3t::EventType::shot;
	}
	EXPECT_EQ (positions, a3t::maxEvents - 2);
	EXPECT_EQ (unknowns, 1);
	EXPECT_EQ (shots, 1);
	// the shots dropped are the last ones
	for (const auto& e : out)
		if (e.type == a3t::EventType::shot)
			EXPECT_DOUBLE_EQ (e.beat, 2000.0);
}

TEST (A3tAdapter, GridNeedsBpmAndFirstBeat)
{
	a3t::Analysis analysis;
	analysis.bpm = 128.0;
	EXPECT_FALSE (gridFrom (analysis).has_value());   // a bpm alone is no grid

	a3t::Grid grid;
	grid.bpm = 126.0;
	grid.firstBeat = 0.25;
	grid.gridVersion = 2;
	analysis.grid = grid;
	const auto entry = gridFrom (analysis);
	ASSERT_TRUE (entry.has_value());
	EXPECT_DOUBLE_EQ (entry->bpm, 126.0);
	EXPECT_DOUBLE_EQ (entry->firstBeat, 0.25);
	EXPECT_EQ (entry->version, 2);

	analysis.grid->bpm = 0.0;
	EXPECT_FALSE (gridFrom (analysis).has_value());
	analysis.grid->bpm = notANumber;
	EXPECT_FALSE (gridFrom (analysis).has_value());
	analysis.grid->bpm = 126.0;
	analysis.grid->firstBeat = infinity;
	EXPECT_FALSE (gridFrom (analysis).has_value());
}

// The analysis finds 70..180 bpm; a hand double or halve reaches 35..360. A file
// may carry what any tool measured, so the guard is wider: 20..400 bpm, and a
// first beat within a day of the start. Anything else is no grid, and the deck
// analyses the set as if the file had none.
TEST (A3tAdapter, GridPlausibleRangeGuard)
{
	a3t::Analysis analysis;
	analysis.grid = a3t::Grid {};
	auto bpm = [&] (double value) { analysis.grid->bpm = value; analysis.grid->firstBeat = 0.0; return gridFrom (analysis).has_value(); };
	EXPECT_FALSE (bpm (19.99));
	EXPECT_TRUE (bpm (20.0));
	EXPECT_TRUE (bpm (35.0));
	EXPECT_TRUE (bpm (360.0));
	EXPECT_TRUE (bpm (400.0));
	EXPECT_FALSE (bpm (400.01));
	EXPECT_FALSE (bpm (1.0e300));

	auto firstBeat = [&] (double value) { analysis.grid->bpm = 120.0; analysis.grid->firstBeat = value; return gridFrom (analysis).has_value(); };
	EXPECT_TRUE (firstBeat (-0.4));
	EXPECT_TRUE (firstBeat (86400.0));
	EXPECT_FALSE (firstBeat (86400.5));
	EXPECT_FALSE (firstBeat (-86400.5));
	EXPECT_FALSE (firstBeat (1.0e300));
}

TEST (A3tAdapter, CorrectedFlagTravels)
{
	a3t::Analysis analysis;
	analysis.grid = a3t::Grid {};
	analysis.grid->bpm = 100.0;
	analysis.grid->gridVersion = 1;
	analysis.grid->corrected = true;
	auto entry = gridFrom (analysis);
	ASSERT_TRUE (entry.has_value());
	EXPECT_TRUE (entry->corrected);
	EXPECT_EQ (entry->version, 1);

	analysis.grid->corrected = false;
	EXPECT_FALSE (gridFrom (analysis)->corrected);
}

TEST (A3tAdapter, MemoryCueIsTheEarliestFiniteNonNegativeOne)
{
	auto memory = [] (double t) { a3t::Cue c; c.kind = a3t::Cue::Kind::memory; c.time = t; return c; };
	const auto cue = memoryCueSeconds ({ memory (30.0), memory (notANumber), memory (-2.0), memory (12.5), memory (infinity) });
	ASSERT_TRUE (cue.has_value());
	EXPECT_DOUBLE_EQ (*cue, 12.5);
	EXPECT_EQ (memoryCueSeconds ({ memory (0.0), memory (4.0) }), 0.0);
	EXPECT_FALSE (memoryCueSeconds ({}).has_value());
	EXPECT_FALSE (memoryCueSeconds ({ memory (-1.0), memory (notANumber) }).has_value());
}

TEST (A3tAdapter, MemoryCueIgnoresHotAndLoadCues)
{
	a3t::Cue hot, load, memory;
	hot.kind = a3t::Cue::Kind::hot;
	hot.time = 1.0;
	load.kind = a3t::Cue::Kind::load;
	load.time = 2.0;
	memory.kind = a3t::Cue::Kind::memory;
	memory.time = 9.0;
	EXPECT_EQ (memoryCueSeconds ({ hot, load, memory }), 9.0);
	EXPECT_FALSE (memoryCueSeconds ({ hot, load }).has_value());
}

TEST (A3tAdapter, AnalysisWithGridReplacesTheValuesAndKeepsExtra)
{
	a3t::Analysis analysis;
	analysis.bpm = 120.0;
	a3t::Grid old;
	old.bpm = 120.0;
	old.firstBeat = 0.1;
	old.beatsPerBar = 3;
	old.extra = juce::JSON::parse (R"({"segments":[1,2]})");
	analysis.grid = old;

	const auto result = analysisWithGrid (analysis, { 127.5, 0.75, 2, true });
	ASSERT_TRUE (result.grid.has_value());
	EXPECT_DOUBLE_EQ (result.grid->bpm, 127.5);
	EXPECT_DOUBLE_EQ (result.grid->firstBeat, 0.75);
	EXPECT_EQ (result.grid->gridVersion, 2);
	EXPECT_TRUE (result.grid->corrected);
	EXPECT_EQ (result.grid->beatsPerBar, 3);
	EXPECT_EQ (juce::JSON::toString (result.grid->extra, true), juce::JSON::toString (old.extra, true));
	EXPECT_EQ (result.bpm, 120.0);
}

TEST (A3tAdapter, AnalysisWithGridMakesAGridWhereThereWasNone)
{
	const auto result = analysisWithGrid ({}, { 90.0, 1.5, 1, false });
	ASSERT_TRUE (result.grid.has_value());
	EXPECT_DOUBLE_EQ (result.grid->bpm, 90.0);
	EXPECT_EQ (result.grid->gridVersion, 1);
	EXPECT_FALSE (result.grid->corrected);
}

TEST (A3tAdapter, TheSlotRuleForShotsMatchesA3t)
{
	stemevents::EventList own;
	a3t::EventList theirs;
	stemevents::Event e;
	e.stem = 1;
	e.beat = 8.0;
	EXPECT_EQ (own.add (e) == stemevents::EventList::Add::added, theirs.add (shot (1, 8.0)) == a3t::EventList::Add::added);
	EXPECT_EQ (own.add (e) == stemevents::EventList::Add::occupied, theirs.add (shot (1, 8.0)) == a3t::EventList::Add::occupied);
	e.stem = 2;
	EXPECT_EQ (own.add (e) == stemevents::EventList::Add::added, theirs.add (shot (2, 8.0)) == a3t::EventList::Add::added);
	EXPECT_EQ (a3t::EventList::slotKind (shot (0, 0.0)), 1);
}

namespace
{
	a3t::Event positionWithPath (int stem, double beat, double azimuth, double elevation, std::vector<a3t::PathPoint> path)
	{
		auto e = position (stem, beat, azimuth, elevation);
		e.path = std::move (path);
		return e;
	}
}

namespace
{
	std::unique_ptr<PositionTable> positionTableFrom (const std::vector<a3t::Event>& events)
	{
		auto table = std::make_unique<PositionTable>();
		positionsFrom (events, *table);
		return table;
	}

	std::vector<a3t::PathPoint> straightPath (int count)
	{
		std::vector<a3t::PathPoint> path;
		for (int i = 1; i <= count; ++i)
			path.push_back ({ (double) i, (double) (i % 180), 0.0 });
		return path;
	}
}

TEST (A3tAdapter, PositionsKeepThePath)
{
	const auto table = positionTableFrom ({ position (2, 1.0, 5.0, 5.0),
											positionWithPath (1, 32.0, 0.0, 10.0, { { 4.0, 90.0, 10.0 }, { 8.0, 170.0, 40.0 } }) });
	ASSERT_EQ (table->count, 2);
	const auto& withPath = table->events[0];
	EXPECT_EQ (withPath.stem, 1) << "sorted by (stem, beat) as the vector form";
	ASSERT_EQ (withPath.pathCount, 2);
	const auto* points = table->pool.data() + withPath.pathStart;
	EXPECT_DOUBLE_EQ (points[0].beat, 4.0);
	EXPECT_FLOAT_EQ (points[0].azimuth, 90.0f);
	EXPECT_FLOAT_EQ (points[0].elevation, 10.0f);
	EXPECT_DOUBLE_EQ (points[1].beat, 8.0);
	EXPECT_FLOAT_EQ (points[1].azimuth, 170.0f);
	EXPECT_FLOAT_EQ (points[1].elevation, 40.0f);
	EXPECT_EQ (table->events[1].pathCount, 0);
	EXPECT_EQ (table->poolCount, 2);
}

TEST (A3tAdapter, TheVectorFormCarriesStartValuesOnly)
{
	const auto positions = positionsFrom ({ positionWithPath (1, 32.0, 0.0, 10.0, { { 4.0, 90.0, 10.0 } }) });
	ASSERT_EQ (positions.size(), 1u);
	EXPECT_EQ (positions[0].pathCount, 0) << "no pool goes with it";
	EXPECT_FLOAT_EQ (positions[0].azimuth, 0.0f);
}

TEST (A3tAdapter, AHostilePathKeepsItsValidPrefix)
{
	auto pathOf = [] (const a3t::Event& e) { return positionTableFrom ({ e }); };

	auto clamped = pathOf (positionWithPath (0, 0.0, 0.0, 0.0, { { 1.0, 400.0, -200.0 }, { 2.0, notANumber, 0.0 }, { 3.0, 1.0, 1.0 } }));
	ASSERT_EQ (clamped->count, 1);
	ASSERT_EQ (clamped->events[0].pathCount, 1) << "a NaN point ends the path";
	EXPECT_FLOAT_EQ (clamped->pool[0].azimuth, 180.0f);
	EXPECT_FLOAT_EQ (clamped->pool[0].elevation, -90.0f);

	EXPECT_EQ (pathOf (positionWithPath (0, 0.0, 0.0, 0.0, { { 2.0, 1.0, 1.0 }, { 2.0, 2.0, 2.0 }, { 3.0, 3.0, 3.0 } }))->events[0].pathCount, 1)
		<< "offsets strictly increasing";
	EXPECT_EQ (pathOf (positionWithPath (0, 0.0, 0.0, 0.0, { { 2.0, 1.0, 1.0 }, { 1.0, 2.0, 2.0 } }))->events[0].pathCount, 1);
	EXPECT_EQ (pathOf (positionWithPath (0, 0.0, 0.0, 0.0, { { 0.0, 1.0, 1.0 }, { 1.0, 2.0, 2.0 } }))->events[0].pathCount, 0)
		<< "the first offset is above 0";
	EXPECT_EQ (pathOf (positionWithPath (0, 0.0, 0.0, 0.0, { { 1.0, 1.0, 1.0 }, { a3t::maxPathBeats + 1.0, 2.0, 2.0 } }))->events[0].pathCount, 1)
		<< "the last offset at most maxPathBeats";
	EXPECT_EQ (pathOf (positionWithPath (0, 0.0, 0.0, 0.0, { { infinity, 1.0, 1.0 } }))->events[0].pathCount, 0);

	const auto capped = pathOf (positionWithPath (0, 0.0, 0.0, 0.0, straightPath (300)));
	ASSERT_EQ (capped->events[0].pathCount, maxPathPoints);
	EXPECT_DOUBLE_EQ (capped->pool[(size_t) maxPathPoints - 1].beat, (double) maxPathPoints);
}

TEST (A3tAdapter, PathsBeyondThePoolKeepTheirStartValue)
{
	std::vector<a3t::Event> events;
	const int fitting = maxPathPointsPerTable / maxPathPoints;
	for (int i = 0; i <= fitting; ++i)
		events.push_back (positionWithPath (0, i * 1000.0, 10.0, 0.0, straightPath (maxPathPoints)));
	events.push_back (positionWithPath (1, 0.0, 20.0, 0.0, straightPath (1)));
	const auto table = positionTableFrom (events);
	ASSERT_EQ (table->count, fitting + 2);
	EXPECT_EQ (table->events[(size_t) fitting - 1].pathCount, maxPathPoints);
	EXPECT_EQ (table->events[(size_t) fitting].pathCount, 0) << "the pool is full: start value, never a partial path";
	EXPECT_FLOAT_EQ (table->events[(size_t) fitting].azimuth, 10.0f);
	EXPECT_EQ (table->events[(size_t) fitting + 1].pathCount, 0);
	EXPECT_EQ (table->poolCount, maxPathPointsPerTable);
}

namespace
{
	a3t::Event widthEvent (int stem, double beat, double width, std::vector<a3t::WidthPoint> path = {})
	{
		a3t::Event e;
		e.type = a3t::EventType::setwidth;
		e.stem = stem;
		e.beat = beat;
		e.width = width;
		e.widthPath = std::move (path);
		return e;
	}
}

namespace
{
	std::unique_ptr<WidthTable> widthTableFrom (const std::vector<a3t::Event>& events)
	{
		auto table = std::make_unique<WidthTable>();
		widthsFrom (events, *table);
		return table;
	}
}

TEST (A3tAdapter, WidthsMapWithTheirPathSortedByStemThenBeat)
{
	auto reset = widthEvent (1, 2.0, 999.0);
	reset.type = a3t::EventType::resetwidth;
	const auto widths = widthTableFrom ({ widthEvent (2, 4.0, 300.0, { { 8.0, 45.0 } }), reset, widthEvent (1, 1.0, 120.5) });
	ASSERT_EQ (widths->count, 3);
	EXPECT_EQ (widths->events[0].stem, 1);
	EXPECT_DOUBLE_EQ (widths->events[0].beat, 1.0);
	EXPECT_FALSE (widths->events[0].reset);
	EXPECT_FLOAT_EQ (widths->events[0].width, 120.5f);
	EXPECT_TRUE (widths->events[1].reset);
	EXPECT_EQ (widths->events[2].stem, 2);
	ASSERT_EQ (widths->events[2].pathCount, 1);
	EXPECT_DOUBLE_EQ (widths->pool[(size_t) widths->events[2].pathStart].beat, 8.0);
	EXPECT_FLOAT_EQ (widths->pool[(size_t) widths->events[2].pathStart].width, 45.0f);
	EXPECT_EQ (widthsFrom ({ widthEvent (2, 4.0, 300.0, { { 8.0, 45.0 } }) })[0].pathCount, 0) << "the vector form: start values only";
}

TEST (A3tAdapter, WidthClampedToDegrees)
{
	const auto widths = widthTableFrom ({ widthEvent (0, 1.0, 400.0, { { 1.0, -5.0 }, { 2.0, 720.0 }, { 3.0, notANumber }, { 4.0, 10.0 } }),
										  widthEvent (1, 1.0, -1.0), widthEvent (2, 1.0, notANumber), widthEvent (3, 1.0, infinity) });
	ASSERT_EQ (widths->count, 2) << "a non-finite width is dropped";
	EXPECT_FLOAT_EQ (widths->events[0].width, 360.0f);
	ASSERT_EQ (widths->events[0].pathCount, 2) << "a NaN point ends the path";
	EXPECT_FLOAT_EQ (widths->pool[0].width, 0.0f);
	EXPECT_FLOAT_EQ (widths->pool[1].width, 360.0f);
	EXPECT_FLOAT_EQ (widths->events[1].width, 0.0f);
}

TEST (A3tAdapter, WidthsFromSkipsInactiveAndOtherStems)
{
	auto off = widthEvent (0, 1.0, 100.0);
	off.active = false;
	const auto widths = widthsFrom ({ off, widthEvent (4, 1.0, 100.0), widthEvent (-1, 1.0, 100.0), widthEvent (0, notANumber, 100.0),
									  position (0, 1.0, 10, 10), shot (0, 1.0), unknownEvent (0, 1.0), widthEvent (3, 2.0, 50.0) });
	ASSERT_EQ (widths.size(), 1u);
	EXPECT_EQ (widths[0].stem, 3);
	EXPECT_TRUE (positionsFrom ({ widthEvent (0, 1.0, 100.0) }).empty()) << "and positions skip widths";
}

TEST (A3tAdapter, LaterWidthOnTheSameSlotWinsAndTheListIsCapped)
{
	auto reset = widthEvent (0, 4.0, 0.0);
	reset.type = a3t::EventType::resetwidth;
	auto widths = widthsFrom ({ widthEvent (0, 4.0, 10.0), widthEvent (0, 4.0, 99.0) });
	ASSERT_EQ (widths.size(), 1u);
	EXPECT_FLOAT_EQ (widths[0].width, 99.0f);
	widths = widthsFrom ({ widthEvent (0, 4.0, 10.0), reset });
	ASSERT_EQ (widths.size(), 1u);
	EXPECT_TRUE (widths[0].reset);

	std::vector<a3t::Event> many;
	for (int i = 0; i < stemevents::maxEvents + 10; ++i)
		many.push_back (widthEvent (i % 4, (double) i, 1.0));
	EXPECT_EQ ((int) widthsFrom (many).size(), stemevents::maxEvents);
}

//==============================================================================
// A setwidth inside a shot lasts as long as the shot: after it the stem's width is the
// settings' again, as if a resetwidth stood at the shot's end.
namespace
{
	constexpr float settingsWidth = 60.0f;

	a3t::Event shotOfBars (int stem, double beat, double bars)
	{
		auto e = shot (stem, beat);
		e.bars = bars;
		return e;
	}

	a3t::Event resetWidth (int stem, double beat)
	{
		auto e = widthEvent (stem, beat, 0.0);
		e.type = a3t::EventType::resetwidth;
		return e;
	}

	float widthOn (const std::vector<a3t::Event>& events, int stem, double beat)
	{
		return widthAt (*widthTableFrom (events), stem, beat, settingsWidth);
	}
}

TEST (A3tAdapter, AWidthInsideAShotFallsBackAfterTheShotsEnd)
{
	const std::vector<a3t::Event> events { shotOfBars (0, 8.0, 2.0), widthEvent (0, 8.0, 120.0) };   // the shot runs 8..16
	EXPECT_FLOAT_EQ (widthOn (events, 0, 8.0), 120.0f);
	EXPECT_FLOAT_EQ (widthOn (events, 0, 15.99), 120.0f);
	EXPECT_FLOAT_EQ (widthOn (events, 0, 16.0), settingsWidth);
	EXPECT_FLOAT_EQ (widthOn (events, 0, 400.0), settingsWidth) << "not just a moment after: for good";
	EXPECT_FLOAT_EQ (widthOn (events, 0, 12.0), 120.0f) << "a jump back into the shot finds the width again";

	const auto starts = widthsFrom (events);
	ASSERT_EQ (starts.size(), 2u) << "the vector form carries the implied reset too";
	EXPECT_TRUE (starts[1].reset);
	EXPECT_TRUE (starts[1].implied) << "no event of the file: the editor draws no marker for it";
	EXPECT_FALSE (starts[0].implied);
	EXPECT_DOUBLE_EQ (starts[1].beat, 16.0);
}

TEST (A3tAdapter, AWidthSetWithinAShotEndsWithIt)
{
	const std::vector<a3t::Event> events { shotOfBars (2, 0.0, 4.0), widthEvent (2, 6.0, 200.0) };   // 0..16, set at 6
	EXPECT_FLOAT_EQ (widthOn (events, 2, 10.0), 200.0f);
	EXPECT_FLOAT_EQ (widthOn (events, 2, 16.0), settingsWidth);
}

TEST (A3tAdapter, AnExplicitResetBeforeTheShotsEndStillWins)
{
	const std::vector<a3t::Event> events { shotOfBars (0, 8.0, 2.0), widthEvent (0, 8.0, 120.0), resetWidth (0, 12.0) };
	EXPECT_FLOAT_EQ (widthOn (events, 0, 11.0), 120.0f);
	EXPECT_FLOAT_EQ (widthOn (events, 0, 12.0), settingsWidth);
	EXPECT_FLOAT_EQ (widthOn (events, 0, 14.0), settingsWidth);
	EXPECT_FLOAT_EQ (widthOn (events, 0, 20.0), settingsWidth);
	EXPECT_EQ (widthsFrom (events).size(), 2u) << "nothing implied where the file already resets";
}

TEST (A3tAdapter, AWidthOutsideEveryShotStaysUntilAReset)
{
	const std::vector<a3t::Event> events { shotOfBars (0, 8.0, 2.0), widthEvent (0, 16.0, 120.0), widthEvent (0, 2.0, 90.0) };
	EXPECT_FLOAT_EQ (widthOn (events, 0, 6.0), 90.0f) << "before the shot";
	EXPECT_FLOAT_EQ (widthOn (events, 0, 400.0), 120.0f) << "on the shot's end is outside it";
	EXPECT_FLOAT_EQ (widthOn ({ widthEvent (0, 2.0, 90.0) }, 0, 400.0), 90.0f) << "no shot at all";
}

TEST (A3tAdapter, TheNextShotsOwnWidthIsNotCancelled)
{
	const std::vector<a3t::Event> backToBack { shotOfBars (1, 0.0, 1.0), widthEvent (1, 0.0, 100.0),
											   shotOfBars (1, 4.0, 1.0), widthEvent (1, 4.0, 200.0) };
	EXPECT_FLOAT_EQ (widthOn (backToBack, 1, 3.9), 100.0f);
	EXPECT_FLOAT_EQ (widthOn (backToBack, 1, 4.0), 200.0f);
	EXPECT_FLOAT_EQ (widthOn (backToBack, 1, 7.9), 200.0f);
	EXPECT_FLOAT_EQ (widthOn (backToBack, 1, 8.0), settingsWidth);

	const std::vector<a3t::Event> aHairLate { shotOfBars (1, 0.0, 1.0), widthEvent (1, 0.0, 100.0),
											  shotOfBars (1, 4.0, 1.0), widthEvent (1, 4.0 + 1e-7, 200.0) };
	EXPECT_FLOAT_EQ (widthOn (aHairLate, 1, 4.0), 200.0f) << "within the start tolerance the next width takes over";
	EXPECT_FLOAT_EQ (widthOn (aHairLate, 1, 6.0), 200.0f);
}

TEST (A3tAdapter, AShotEndsOnlyItsOwnStemsWidth)
{
	const std::vector<a3t::Event> events { shotOfBars (0, 0.0, 1.0), widthEvent (0, 0.0, 100.0), widthEvent (3, 0.0, 250.0) };
	EXPECT_FLOAT_EQ (widthOn (events, 0, 8.0), settingsWidth);
	EXPECT_FLOAT_EQ (widthOn (events, 3, 8.0), 250.0f);
}

//==============================================================================
// The fill-into forms: the same answers as the vector forms, into the caller's memory.
namespace
{
	std::vector<a3t::Event> mixedTrack()
	{
		std::vector<a3t::Event> events;
		for (int i = 0; i < 30; ++i)
		{
			events.push_back (shot (i % 4, (double) (i * 7 % 40)));   // repeats: the slot rule drops some
			auto p = position (i % 4, (double) (i * 3 % 20), 10.0 * i, 5.0);
			p.path = { { 0.5, 20.0, 5.0 }, { 1.0, 30.0, 5.0 } };
			events.push_back (p);
			a3t::Event w;
			w.type = i % 3 == 0 ? a3t::EventType::resetwidth : a3t::EventType::setwidth;
			w.stem = i % 4;
			w.beat = (double) (i * 5 % 24);
			w.width = 4.0 * i;
			w.widthPath = { { 1.0, 90.0 } };
			events.push_back (w);
		}
		events.push_back (shot (1, notANumber));
		return events;
	}

	template <typename Table>
	void expectSameTable (const Table& a, const Table& b)
	{
		ASSERT_EQ (a.count, b.count);
		ASSERT_EQ (a.poolCount, b.poolCount);
		for (int i = 0; i < a.count; ++i)
		{
			EXPECT_EQ (a[i].stem, b[i].stem);
			EXPECT_EQ (a[i].beat, b[i].beat);
			EXPECT_EQ (a[i].reset, b[i].reset);
			EXPECT_EQ (a[i].pathStart, b[i].pathStart);
			EXPECT_EQ (a[i].pathCount, b[i].pathCount);
		}
		for (int i = 0; i < a.poolCount; ++i)
			EXPECT_EQ (a.pool[(size_t) i].beat, b.pool[(size_t) i].beat);
	}
}

TEST (A3tAdapter, ShotsIntoAListAnswerAsTheVectorForm)
{
	const auto events = mixedTrack();
	stemevents::EventList list;
	list.add (stemevents::Event {});   // emptied first
	shotsFrom (events, list);
	const auto expected = shotsFrom (events);
	ASSERT_EQ (list.events().size(), expected.size());
	for (size_t i = 0; i < expected.size(); ++i)
	{
		EXPECT_EQ (list.events()[i].stem, expected[i].stem);
		EXPECT_EQ (list.events()[i].beat, expected[i].beat);
	}

	const auto* memory = list.events().data();
	shotsFrom (events, list);
	EXPECT_EQ (list.events().data(), memory) << "refilled in its own memory";
}

TEST (A3tAdapter, TablesWithBuffersAnswerAsWithout)
{
	const auto events = mixedTrack();
	TableBuffers buffers;
	auto positions = std::make_unique<PositionTable>();
	auto widths = std::make_unique<WidthTable>();
	auto expectedPositions = std::make_unique<PositionTable>();
	auto expectedWidths = std::make_unique<WidthTable>();
	positionsFrom (events, *expectedPositions);
	widthsFrom (events, *expectedWidths);

	positionsFrom (events, *positions, buffers);
	widthsFrom (events, *widths, buffers);
	expectSameTable (*positions, *expectedPositions);
	expectSameTable (*widths, *expectedWidths);

	const auto* order = buffers.order.data();
	positionsFrom (events, *positions, buffers);
	widthsFrom (events, *widths, buffers);
	expectSameTable (*positions, *expectedPositions);
	EXPECT_EQ (buffers.order.data(), order);
}

// Of two on one slot the later in the input wins, also without a stable sort's buffer.
TEST (A3tAdapter, TablesWithBuffersKeepTheLaterOfOneSlot)
{
	TableBuffers buffers;
	auto table = std::make_unique<PositionTable>();
	positionsFrom ({ position (2, 4.0, 10.0, 0.0), position (1, 4.0, 1.0, 0.0), position (2, 4.0, 20.0, 0.0),
					 position (2, 4.0, 30.0, 0.0) }, *table, buffers);
	ASSERT_EQ (table->size(), 2);
	EXPECT_EQ ((*table)[0].stem, 1);
	EXPECT_FLOAT_EQ ((*table)[1].azimuth, 30.0f);
}

// A document's events as they are written: a shot carries only a shot's fields, every other kind
// stays whole, paths included, and the result is sorted; nothing is dropped for a cap.
TEST (A3tAdapter, ADocumentIsWrittenWithEveryKindAndItsPaths)
{
	auto odd = shot (2, 4.0);
	odd.azimuth = 30.0;
	odd.raw = juce::JSON::parse (R"({"type":"shot"})");
	auto pos = position (1, 2.0, 10.0, 20.0);
	pos.path = { { 1.0, 30.0, 40.0 } };
	a3t::Event width;
	width.type = a3t::EventType::setwidth;
	width.stem = 0;
	width.beat = 8.0;
	width.width = 90.0;
	width.widthPath = { { 2.0, 45.0 } };
	const auto other = unknownEvent (3, 1.0);

	const auto out = toA3t (std::vector<a3t::Event> { width, odd, pos, other });
	ASSERT_EQ (out.size(), 4u);
	EXPECT_EQ (out[0], other);
	EXPECT_EQ (out[1], pos);
	EXPECT_EQ (out[2], toA3tShot (shotAsIs (odd)));
	EXPECT_DOUBLE_EQ (out[2].azimuth, 0.0);
	EXPECT_EQ (out[3], width);

	std::vector<a3t::Event> many;
	for (int i = 0; i < a3t::maxEvents + 3; ++i)
		many.push_back (shot (i % 4, (double) (i / 4)));
	EXPECT_EQ (toA3t (many).size(), many.size());
}

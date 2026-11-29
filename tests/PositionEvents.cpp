// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "EventScheduler.h"
#include "PositionEvents.h"

#include <cmath>
#include <initializer_list>
#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

// A stem's home at a beat (spec 6, plan D3): the last setpos or resetpos of the
// stem at or before the beat; a resetpos, or none at all, is the settings home.
using a3tadapter::homeAt;
using a3tadapter::PositionEvent;

namespace
{
	const spatial::Pose settingsHome { 30.0f, 10.0f, 90.0f };

	PositionEvent setpos (int stem, double beat, float azimuth, float elevation)
	{
		PositionEvent p;
		p.stem = stem;
		p.beat = beat;
		p.azimuth = azimuth;
		p.elevation = elevation;
		return p;
	}

	PositionEvent resetpos (int stem, double beat)
	{
		PositionEvent p;
		p.stem = stem;
		p.beat = beat;
		p.reset = true;
		return p;
	}

	::testing::AssertionResult isPose (const spatial::Pose& pose, float azimuth, float elevation, float width)
	{
		if (pose.azimuth == azimuth && pose.elevation == elevation && pose.width == width)
			return ::testing::AssertionSuccess();
		return ::testing::AssertionFailure() << "pose (" << pose.azimuth << ", " << pose.elevation << ", " << pose.width << ")";
	}
}

TEST (PositionHome, HomeAtBeforeAnyPositionIsTheSettingsHome)
{
	const std::vector<PositionEvent> positions { setpos (1, 8.0, -45.0f, 20.0f) };
	EXPECT_TRUE (isPose (homeAt (positions, 1, 7.5, settingsHome), 30.0f, 10.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt ({}, 1, 100.0, settingsHome), 30.0f, 10.0f, 90.0f)) << "no positions at all";
}

TEST (PositionHome, HomeAtTakesTheLastSetposAtOrBelowTheBeat)
{
	const std::vector<PositionEvent> positions { setpos (1, 8.0, -45.0f, 20.0f), setpos (1, 16.0, 120.0f, -5.0f) };
	EXPECT_TRUE (isPose (homeAt (positions, 1, 8.0, settingsHome), -45.0f, 20.0f, 90.0f)) << "exactly on its beat; the width stays the settings'";
	EXPECT_TRUE (isPose (homeAt (positions, 1, 15.9, settingsHome), -45.0f, 20.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 1, 16.0 - stemevents::EventScheduler::startTolerance, settingsHome), 120.0f, -5.0f, 90.0f))
		<< "a playhead read a hair below the beat is at it";
	EXPECT_TRUE (isPose (homeAt (positions, 1, 16.0 - 1e-3, settingsHome), -45.0f, 20.0f, 90.0f)) << "further below is not";
	EXPECT_TRUE (isPose (homeAt (positions, 1, 400.0, settingsHome), 120.0f, -5.0f, 90.0f)) << "held until the track ends";
}

TEST (PositionHome, ResetposReturnsToTheSettingsHome)
{
	const std::vector<PositionEvent> positions { setpos (2, 8.0, -45.0f, 20.0f), resetpos (2, 12.0), setpos (2, 20.0, 60.0f, 0.0f) };
	EXPECT_TRUE (isPose (homeAt (positions, 2, 11.0, settingsHome), -45.0f, 20.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 2, 12.0, settingsHome), 30.0f, 10.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 2, 19.0, settingsHome), 30.0f, 10.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 2, 20.0, settingsHome), 60.0f, 0.0f, 90.0f));
}

TEST (PositionHome, PositionsAreIndependentPerStem)
{
	const std::vector<PositionEvent> positions { setpos (0, 4.0, -90.0f, 0.0f), setpos (3, 8.0, 90.0f, 45.0f), resetpos (0, 16.0) };
	EXPECT_TRUE (isPose (homeAt (positions, 0, 10.0, settingsHome), -90.0f, 0.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 3, 10.0, settingsHome), 90.0f, 45.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 1, 10.0, settingsHome), 30.0f, 10.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 3, 20.0, settingsHome), 90.0f, 45.0f, 90.0f)) << "stem 0's resetpos is its own";
	EXPECT_TRUE (isPose (homeAt (positions, 0, 20.0, settingsHome), 30.0f, 10.0f, 90.0f));
}

// Two on one slot cannot come out of positionsFrom; given them anyway, the later
// wins, as a3t::homePoseAt reads its list.
TEST (PositionHome, OfTwoOnOneBeatTheLaterWins)
{
	const std::vector<PositionEvent> positions { setpos (1, 8.0, -45.0f, 20.0f), setpos (1, 8.0, 15.0f, 5.0f) };
	EXPECT_TRUE (isPose (homeAt (positions, 1, 8.0, settingsHome), 15.0f, 5.0f, 90.0f));
}

TEST (PositionHome, NoGridMeansSettingsHome)
{
	const std::vector<PositionEvent> positions { setpos (1, 0.0, -45.0f, 20.0f) };
	EXPECT_TRUE (isPose (homeAt (positions, 1, std::nullopt, settingsHome), 30.0f, 10.0f, 90.0f));
}

// Paths (format v1.5, "Event paths and width"): the setpos's own values stand at
// offset 0, the pose moves linearly in beats, azimuth by the shorter arc, and holds
// after the last point; the stem's next position event cuts the path where it falls.
namespace
{
	// An event with the points its path should carry in the table's pool.
	template <typename Event, typename Point>
	struct Pathed
	{
		Pathed (const Event& e, std::vector<Point> p = {}) : event (e), points (std::move (p)) {}
		Event event;
		std::vector<Point> points;
	};

	template <typename Table, typename Entry>
	Table tableOf (std::initializer_list<Entry> entries)
	{
		Table table;
		for (const auto& entry : entries)
			table.add (entry.event, entry.points.data(), (int) entry.points.size());
		return table;
	}

	using PositionEntry = Pathed<PositionEvent, a3tadapter::PathPoint>;

	PositionEntry withPath (const PositionEvent& p, std::vector<a3tadapter::PathPoint> points) { return { p, std::move (points) }; }

	a3tadapter::PositionTable positionTable (std::initializer_list<PositionEntry> entries)
	{
		return tableOf<a3tadapter::PositionTable> (entries);
	}

	::testing::AssertionResult isNear (const spatial::Pose& pose, float azimuth, float elevation, float width)
	{
		constexpr float tolerance = 1e-4f;
		if (std::abs (pose.azimuth - azimuth) <= tolerance && std::abs (pose.elevation - elevation) <= tolerance && pose.width == width)
			return ::testing::AssertionSuccess();
		return ::testing::AssertionFailure() << "pose (" << pose.azimuth << ", " << pose.elevation << ", " << pose.width << ")";
	}
}

static_assert (std::is_trivially_copyable_v<PositionEvent>, "PositionEvent lives in a TripleBank on the audio thread");
static_assert (std::is_trivially_copyable_v<a3tadapter::PositionTable>, "the table is what the TripleBank swaps");

TEST (PositionPath, PositionEventStaysTriviallyCopyable)
{
	EXPECT_TRUE (std::is_trivially_copyable_v<PositionEvent>);
	EXPECT_EQ (a3tadapter::maxPathPoints, 256);
	EXPECT_EQ (a3tadapter::maxPathPointsPerTable, 16384);
	EXPECT_LE (sizeof (PositionEvent), 48u) << "small, so the scan over 512 stays in cache";
	EXPECT_LE (sizeof (a3tadapter::PositionTable), 300u * 1024u);
}

TEST (PositionPath, TheTableKeepsPointsInEventOrderAndNeverAPartialPath)
{
	auto table = std::make_unique<a3tadapter::PositionTable>();
	std::vector<a3tadapter::PathPoint> points;
	for (int i = 1; i <= a3tadapter::maxPathPoints; ++i)
		points.push_back ({ (double) i, (float) (i % 90), 0.0f });
	const int fitting = a3tadapter::maxPathPointsPerTable / a3tadapter::maxPathPoints;
	for (int i = 0; i < fitting; ++i)
		ASSERT_TRUE (table->add (setpos (0, i * 1000.0, 0.0f, 0.0f), points.data(), (int) points.size()));
	EXPECT_EQ (table->poolCount, a3tadapter::maxPathPointsPerTable);
	EXPECT_EQ (table->events[1].pathStart, a3tadapter::maxPathPoints);

	ASSERT_TRUE (table->add (setpos (1, 0.0, 20.0f, 5.0f), points.data(), 1)) << "one point more does not fit";
	EXPECT_EQ (table->events[(size_t) fitting].pathCount, 0) << "start value only, never a partial path";
	EXPECT_EQ (table->poolCount, a3tadapter::maxPathPointsPerTable);
	EXPECT_TRUE (isPose (homeAt (*table, 1, 50.0, settingsHome), 20.0f, 5.0f, 90.0f));

	ASSERT_TRUE (table->add (setpos (2, 0.0, 0.0f, 0.0f), nullptr, 0));
	while (table->size() < stemevents::maxEvents)
		ASSERT_TRUE (table->add (setpos (3, (double) table->size(), 0.0f, 0.0f), nullptr, 0));
	EXPECT_FALSE (table->add (setpos (3, 9999.0, 0.0f, 0.0f), nullptr, 0)) << "full";
	EXPECT_EQ (table->size(), stemevents::maxEvents);
}

TEST (PositionPath, WithoutAPoolTheStartValuePlays)
{
	const auto table = positionTable ({ withPath (setpos (1, 0.0, 10.0f, 0.0f), { { 4.0, 90.0f, 0.0f } }) });
	EXPECT_TRUE (isPose (homeAt (table.events.data(), table.count, 1, 2.0, settingsHome), 10.0f, 0.0f, 90.0f));
	EXPECT_TRUE (isNear (homeAt (table.events.data(), table.count, 1, 2.0, settingsHome, table.pool.data()), 50.0f, 0.0f, 90.0f));
}

TEST (PositionPath, PathSamplesLinearlyInBeats)
{
	const auto positions = positionTable ({ withPath (setpos (1, 32.0, 0.0f, 10.0f), { { 4.0, 90.0f, 10.0f }, { 8.0, 170.0f, 40.0f } }) });
	EXPECT_TRUE (isNear (homeAt (positions, 1, 32.0, settingsHome), 0.0f, 10.0f, 90.0f)) << "the start value at offset 0";
	EXPECT_TRUE (isNear (homeAt (positions, 1, 34.0, settingsHome), 45.0f, 10.0f, 90.0f));
	EXPECT_TRUE (isNear (homeAt (positions, 1, 36.0, settingsHome), 90.0f, 10.0f, 90.0f)) << "on a point";
	EXPECT_TRUE (isNear (homeAt (positions, 1, 37.0, settingsHome), 110.0f, 17.5f, 90.0f));
}

TEST (PositionPath, PathHoldsAfterItsLastPoint)
{
	const auto positions = positionTable ({ withPath (setpos (1, 32.0, 0.0f, 10.0f), { { 4.0, 90.0f, 10.0f }, { 8.0, 170.0f, 40.0f } }) });
	EXPECT_TRUE (isNear (homeAt (positions, 1, 40.0, settingsHome), 170.0f, 40.0f, 90.0f));
	EXPECT_TRUE (isNear (homeAt (positions, 1, 4000.0, settingsHome), 170.0f, 40.0f, 90.0f));
}

TEST (PositionPath, AzimuthTakesTheShortArcAcrossPlusMinus180)
{
	const auto positions = positionTable ({ withPath (setpos (0, 0.0, 170.0f, 0.0f), { { 4.0, -170.0f, 0.0f } }),
												 withPath (setpos (1, 0.0, -170.0f, 0.0f), { { 4.0, 170.0f, 0.0f } }) });
	const auto halfway = homeAt (positions, 0, 2.0, settingsHome);
	EXPECT_NEAR (std::abs (halfway.azimuth), 180.0f, 1e-4f) << "through 180, never through 0";
	EXPECT_TRUE (isNear (homeAt (positions, 0, 1.0, settingsHome), 175.0f, 0.0f, 90.0f));
	EXPECT_TRUE (isNear (homeAt (positions, 0, 3.0, settingsHome), -175.0f, 0.0f, 90.0f));
	EXPECT_TRUE (isNear (homeAt (positions, 1, 1.0, settingsHome), -175.0f, 0.0f, 90.0f)) << "and the other way round";
	EXPECT_TRUE (isNear (homeAt (positions, 1, 3.0, settingsHome), 175.0f, 0.0f, 90.0f));
}

TEST (PositionPath, AResetposEndsTheRunningPath)
{
	const auto positions = positionTable ({ withPath (setpos (2, 0.0, 0.0f, 0.0f), { { 8.0, 80.0f, 40.0f } }), resetpos (2, 4.0) });
	EXPECT_TRUE (isNear (homeAt (positions, 2, 2.0, settingsHome), 20.0f, 10.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 2, 4.0, settingsHome), 30.0f, 10.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 2, 6.0, settingsHome), 30.0f, 10.0f, 90.0f)) << "the path does not resume";
}

TEST (PositionPath, ANextSetposEndsThePath)
{
	const auto positions = positionTable ({ withPath (setpos (2, 0.0, 0.0f, 0.0f), { { 8.0, 80.0f, 40.0f } }), setpos (2, 4.0, -60.0f, 5.0f) });
	EXPECT_TRUE (isNear (homeAt (positions, 2, 3.0, settingsHome), 30.0f, 15.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 2, 4.0, settingsHome), -60.0f, 5.0f, 90.0f)) << "cut, not stretched";
	EXPECT_TRUE (isPose (homeAt (positions, 2, 7.0, settingsHome), -60.0f, 5.0f, 90.0f));
}

TEST (PositionPath, AJumpIntoThePathSamplesThere)
{
	const auto positions = positionTable ({ withPath (setpos (3, 16.0, -90.0f, 0.0f), { { 16.0, 90.0f, 80.0f } }) });
	EXPECT_TRUE (isNear (homeAt (positions, 3, 28.0, settingsHome), 45.0f, 60.0f, 90.0f)) << "the first query of all, mid-path";
	EXPECT_TRUE (isNear (homeAt (positions, 3, 20.0, settingsHome), -45.0f, 20.0f, 90.0f)) << "and a jump back";
}

TEST (PositionPath, APlayheadAHairBelowTheBeatTakesTheStartValue)
{
	const auto positions = positionTable ({ withPath (setpos (1, 16.0, 10.0f, 0.0f), { { 4.0, 90.0f, 0.0f } }) });
	EXPECT_TRUE (isPose (homeAt (positions, 1, 16.0 - stemevents::EventScheduler::startTolerance, settingsHome), 10.0f, 0.0f, 90.0f))
		<< "no extrapolation before offset 0";
}

TEST (PositionPath, NoPathBehavesAsBefore)
{
	const std::vector<PositionEvent> positions { setpos (1, 8.0, -45.0f, 20.0f), setpos (1, 16.0, 120.0f, -5.0f) };
	EXPECT_EQ (positions[0].pathCount, 0);
	EXPECT_TRUE (isPose (homeAt (positions, 1, 8.0, settingsHome), -45.0f, 20.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 1, 12.3, settingsHome), -45.0f, 20.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 1, 400.0, settingsHome), 120.0f, -5.0f, 90.0f));
}

// Width events (setwidth / resetwidth, format v1.5): degrees 0..360, resolved on their
// own beside position; the settings' width stands where none is in force.
using a3tadapter::WidthEvent;
using a3tadapter::widthAt;

namespace
{
	constexpr float settingsWidth = 90.0f;

	using WidthEntry = Pathed<WidthEvent, a3tadapter::WidthPoint>;

	WidthEntry setwidth (int stem, double beat, float width, std::vector<a3tadapter::WidthPoint> points = {})
	{
		WidthEvent w;
		w.stem = stem;
		w.beat = beat;
		w.width = width;
		return { w, std::move (points) };
	}

	a3tadapter::WidthTable widthTable (std::initializer_list<WidthEntry> entries)
	{
		return tableOf<a3tadapter::WidthTable> (entries);
	}

	WidthEntry resetwidth (int stem, double beat)
	{
		WidthEvent w;
		w.stem = stem;
		w.beat = beat;
		w.reset = true;
		return { w };
	}
}

static_assert (std::is_trivially_copyable_v<WidthEvent>, "WidthEvent lives in a TripleBank on the audio thread");
static_assert (std::is_trivially_copyable_v<a3tadapter::WidthTable>, "the table is what the TripleBank swaps");

TEST (StemWidth, WidthAtNoEventIsTheSettingsWidth)
{
	const auto widths = widthTable ({ setwidth (1, 8.0, 200.0f) });
	EXPECT_EQ (widthAt (widths, 1, 7.0, settingsWidth), settingsWidth) << "before the first";
	EXPECT_EQ (widthAt (widths, 2, 100.0, settingsWidth), settingsWidth) << "another stem";
	EXPECT_EQ (widthAt (std::vector<WidthEvent> {}, 1, 100.0, settingsWidth), settingsWidth) << "none at all";
	EXPECT_EQ (widthAt (a3tadapter::WidthTable {}, 1, 100.0, settingsWidth), settingsWidth);
	EXPECT_EQ (widthAt (widths, 1, std::nullopt, settingsWidth), settingsWidth) << "no grid";
	EXPECT_EQ (WidthEvent {}.width, 60.0f);
}

TEST (StemWidth, SetwidthHoldsItsValue)
{
	const auto widths = widthTable ({ setwidth (1, 8.0, 200.0f), setwidth (1, 16.0, 30.0f) });
	EXPECT_EQ (widthAt (widths, 1, 8.0, settingsWidth), 200.0f);
	EXPECT_EQ (widthAt (widths, 1, 16.0 - stemevents::EventScheduler::startTolerance, settingsWidth), 30.0f) << "a hair below is at it";
	EXPECT_EQ (widthAt (widths, 1, 15.9, settingsWidth), 200.0f);
	EXPECT_EQ (widthAt (widths, 1, 400.0, settingsWidth), 30.0f);
}

TEST (StemWidth, WidthPathInterpolates)
{
	const auto widths = widthTable ({ setwidth (1, 32.0, 360.0f, { { 8.0, 40.0f }, { 12.0, 80.0f } }), setwidth (1, 42.0, 10.0f) });
	EXPECT_FLOAT_EQ (widthAt (widths, 1, 32.0, settingsWidth), 360.0f);
	EXPECT_FLOAT_EQ (widthAt (widths, 1, 36.0, settingsWidth), 200.0f) << "linear in beats, no wrap: width is not an angle round";
	EXPECT_FLOAT_EQ (widthAt (widths, 1, 41.0, settingsWidth), 50.0f);
	EXPECT_FLOAT_EQ (widthAt (widths, 1, 42.0, settingsWidth), 10.0f) << "the next setwidth cuts the path";
	EXPECT_FLOAT_EQ (widthAt (widthTable ({ setwidth (0, 0.0, 100.0f, { { 2.0, 50.0f } }) }), 0, 10.0, settingsWidth), 50.0f) << "held after the last";
}

TEST (StemWidth, ResetwidthReturnsTheSettingsWidth)
{
	const auto widths = widthTable ({ setwidth (2, 0.0, 300.0f, { { 8.0, 100.0f } }), resetwidth (2, 4.0), setwidth (2, 10.0, 20.0f) });
	EXPECT_FLOAT_EQ (widthAt (widths, 2, 2.0, settingsWidth), 250.0f);
	EXPECT_EQ (widthAt (widths, 2, 4.0, settingsWidth), settingsWidth);
	EXPECT_EQ (widthAt (widths, 2, 9.0, settingsWidth), settingsWidth);
	EXPECT_EQ (widthAt (widths, 2, 10.0, settingsWidth), 20.0f);
}

TEST (StemWidth, WidthIsIndependentOfPosition)
{
	const std::vector<PositionEvent> positions { setpos (1, 8.0, -45.0f, 20.0f), resetpos (1, 16.0) };
	const auto widths = widthTable ({ setwidth (1, 8.0, 200.0f), setwidth (1, 12.0, 300.0f) });
	EXPECT_TRUE (isPose (homeAt (positions, 1, 8.0, settingsHome), -45.0f, 20.0f, 90.0f)) << "homeAt keeps the settings' width";
	EXPECT_EQ (widthAt (widths, 1, 8.0, settingsWidth), 200.0f) << "a setwidth on the setpos's beat";
	EXPECT_TRUE (isPose (homeAt (positions, 1, 16.0, settingsHome), 30.0f, 10.0f, 90.0f));
	EXPECT_EQ (widthAt (widths, 1, 16.0, settingsWidth), 300.0f) << "a resetpos does not reset the width";
}

TEST (StemWidth, OfTwoOnOneBeatTheLaterWins)
{
	const auto widths = widthTable ({ setwidth (1, 8.0, 200.0f), setwidth (1, 8.0, 100.0f) });
	EXPECT_EQ (widthAt (widths, 1, 8.0, settingsWidth), 100.0f);
}

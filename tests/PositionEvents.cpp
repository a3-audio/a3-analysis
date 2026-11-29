// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "EventScheduler.h"
#include "PositionEvents.h"

#include <cmath>
#include <initializer_list>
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
	PositionEvent withPath (PositionEvent p, std::initializer_list<a3tadapter::PathPoint> points)
	{
		for (const auto& point : points)
			p.path[(size_t) p.pathCount++] = point;
		return p;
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

TEST (PositionPath, PositionEventStaysTriviallyCopyable)
{
	EXPECT_TRUE (std::is_trivially_copyable_v<PositionEvent>);
	EXPECT_EQ (a3tadapter::maxPathPoints, 256);
}

TEST (PositionPath, PathSamplesLinearlyInBeats)
{
	const std::vector<PositionEvent> positions { withPath (setpos (1, 32.0, 0.0f, 10.0f), { { 4.0, 90.0f, 10.0f }, { 8.0, 170.0f, 40.0f } }) };
	EXPECT_TRUE (isNear (homeAt (positions, 1, 32.0, settingsHome), 0.0f, 10.0f, 90.0f)) << "the start value at offset 0";
	EXPECT_TRUE (isNear (homeAt (positions, 1, 34.0, settingsHome), 45.0f, 10.0f, 90.0f));
	EXPECT_TRUE (isNear (homeAt (positions, 1, 36.0, settingsHome), 90.0f, 10.0f, 90.0f)) << "on a point";
	EXPECT_TRUE (isNear (homeAt (positions, 1, 37.0, settingsHome), 110.0f, 17.5f, 90.0f));
}

TEST (PositionPath, PathHoldsAfterItsLastPoint)
{
	const std::vector<PositionEvent> positions { withPath (setpos (1, 32.0, 0.0f, 10.0f), { { 4.0, 90.0f, 10.0f }, { 8.0, 170.0f, 40.0f } }) };
	EXPECT_TRUE (isNear (homeAt (positions, 1, 40.0, settingsHome), 170.0f, 40.0f, 90.0f));
	EXPECT_TRUE (isNear (homeAt (positions, 1, 4000.0, settingsHome), 170.0f, 40.0f, 90.0f));
}

TEST (PositionPath, AzimuthTakesTheShortArcAcrossPlusMinus180)
{
	const std::vector<PositionEvent> positions { withPath (setpos (0, 0.0, 170.0f, 0.0f), { { 4.0, -170.0f, 0.0f } }),
												 withPath (setpos (1, 0.0, -170.0f, 0.0f), { { 4.0, 170.0f, 0.0f } }) };
	const auto halfway = homeAt (positions, 0, 2.0, settingsHome);
	EXPECT_NEAR (std::abs (halfway.azimuth), 180.0f, 1e-4f) << "through 180, never through 0";
	EXPECT_TRUE (isNear (homeAt (positions, 0, 1.0, settingsHome), 175.0f, 0.0f, 90.0f));
	EXPECT_TRUE (isNear (homeAt (positions, 0, 3.0, settingsHome), -175.0f, 0.0f, 90.0f));
	EXPECT_TRUE (isNear (homeAt (positions, 1, 1.0, settingsHome), -175.0f, 0.0f, 90.0f)) << "and the other way round";
	EXPECT_TRUE (isNear (homeAt (positions, 1, 3.0, settingsHome), 175.0f, 0.0f, 90.0f));
}

TEST (PositionPath, AResetposEndsTheRunningPath)
{
	const std::vector<PositionEvent> positions { withPath (setpos (2, 0.0, 0.0f, 0.0f), { { 8.0, 80.0f, 40.0f } }), resetpos (2, 4.0) };
	EXPECT_TRUE (isNear (homeAt (positions, 2, 2.0, settingsHome), 20.0f, 10.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 2, 4.0, settingsHome), 30.0f, 10.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 2, 6.0, settingsHome), 30.0f, 10.0f, 90.0f)) << "the path does not resume";
}

TEST (PositionPath, ANextSetposEndsThePath)
{
	const std::vector<PositionEvent> positions { withPath (setpos (2, 0.0, 0.0f, 0.0f), { { 8.0, 80.0f, 40.0f } }), setpos (2, 4.0, -60.0f, 5.0f) };
	EXPECT_TRUE (isNear (homeAt (positions, 2, 3.0, settingsHome), 30.0f, 15.0f, 90.0f));
	EXPECT_TRUE (isPose (homeAt (positions, 2, 4.0, settingsHome), -60.0f, 5.0f, 90.0f)) << "cut, not stretched";
	EXPECT_TRUE (isPose (homeAt (positions, 2, 7.0, settingsHome), -60.0f, 5.0f, 90.0f));
}

TEST (PositionPath, AJumpIntoThePathSamplesThere)
{
	const std::vector<PositionEvent> positions { withPath (setpos (3, 16.0, -90.0f, 0.0f), { { 16.0, 90.0f, 80.0f } }) };
	EXPECT_TRUE (isNear (homeAt (positions, 3, 28.0, settingsHome), 45.0f, 60.0f, 90.0f)) << "the first query of all, mid-path";
	EXPECT_TRUE (isNear (homeAt (positions, 3, 20.0, settingsHome), -45.0f, 20.0f, 90.0f)) << "and a jump back";
}

TEST (PositionPath, APlayheadAHairBelowTheBeatTakesTheStartValue)
{
	const std::vector<PositionEvent> positions { withPath (setpos (1, 16.0, 10.0f, 0.0f), { { 4.0, 90.0f, 0.0f } }) };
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

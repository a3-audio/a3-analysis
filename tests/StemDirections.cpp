// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Moved from A³ Tunes (SphereView.PosesComeFromTheEventsAtTheBeat), on StemDirection.
#include "StemDirections.h"

#include <gtest/gtest.h>

TEST(StemDirections, DirectionsComeFromTheEventsAtTheBeat)
{
    a3t::Event pos;
    pos.type = a3t::EventType::setpos;
    pos.stem = 2;
    pos.beat = 4.0;
    pos.azimuth = 45.0;
    pos.elevation = 20.0;
    pos.path = {{4.0, 85.0, 20.0}};
    const std::vector<a3t::Event> events{pos};

    const auto before = directionsAt(events, 4, 2.0);
    ASSERT_EQ(before.size(), 4u);
    EXPECT_EQ(before[2].azimuth, 0.0f) << "the stem's default before its first event";
    EXPECT_EQ(before[2].width, (float)a3t::defaultWidthDegrees);
    const auto halfway = directionsAt(events, 4, 6.0);
    EXPECT_FLOAT_EQ(halfway[2].azimuth, 65.0f) << "moved along its path";
    EXPECT_FLOAT_EQ(halfway[2].elevation, 20.0f);
    EXPECT_EQ(directionsAt(events, 2, 6.0).size(), 2u) << "one direction per stem the file has";
    EXPECT_EQ(directionsAt(events, 6, 6.0).size(), 4u) << "at most the format's stems";
}

// The snap grid StemDeck's sheet draws in the sphere (plan 11, Task 6.4): where PathRecorder's grid
// (multiples of the step from beat 0) falls along a Pos set's path.
TEST(StemDirections, SnapMarksFollowThePathOnTheRecordersGrid)
{
    a3t::Event pos;
    pos.type = a3t::EventType::setpos;
    pos.stem = 1;
    pos.beat = 4.0;
    pos.path = {{2.0, 90.0, 0.0}}; // from the front at beat 4 to the left at beat 6
    std::vector<a3t::Event> events{pos};

    const auto beats = snapMarksAt(events, 0, 1.0);
    ASSERT_EQ(beats.size(), 3u) << "beats 4, 5 and 6";
    EXPECT_FLOAT_EQ(beats[0].azimuth, 0.0f);
    EXPECT_FLOAT_EQ(beats[1].azimuth, 45.0f);
    EXPECT_FLOAT_EQ(beats[2].azimuth, 90.0f);
    EXPECT_EQ(snapMarksAt(events, 0, 0.25).size(), 9u) << "a sixteenth: four a beat";

    events[0].beat = 4.3; // off the grid: the grid still counts from beat 0
    const auto off = snapMarksAt(events, 0, 1.0);
    ASSERT_EQ(off.size(), 2u) << "beats 5 and 6, within 4.3 .. 6.3";
    EXPECT_NEAR(off[0].azimuth, 90.0 * 0.7 / 2.0, 1e-4);

    EXPECT_TRUE(snapMarksAt(events, 0, 0.0).empty()) << "no step";
    EXPECT_TRUE(snapMarksAt(events, 1, 1.0).empty()) << "no such event";
    events[0].path.clear();
    EXPECT_TRUE(snapMarksAt(events, 0, 1.0).empty()) << "no path";
    a3t::Event width;
    width.type = a3t::EventType::setwidth;
    width.widthPath = {{2.0, 90.0}};
    EXPECT_TRUE(snapMarksAt({width}, 0, 1.0).empty()) << "a width path has no directions";

    events[0].beat = 0.0;
    events[0].path = {{a3t::maxPathBeats, 10.0, 0.0}};
    EXPECT_EQ((int)snapMarksAt(events, 0, 0.25).size(), a3t::maxPathPoints) << "never more than a path can hold";
}

TEST(StemDirections, TheTrailIsTheStartThenThePath)
{
    a3t::Event pos;
    pos.type = a3t::EventType::setpos;
    pos.azimuth = 10.0;
    pos.elevation = 5.0;
    EXPECT_TRUE(trailOf(pos).empty()) << "no path, no trail";
    pos.path = {{1.0, 20.0, 6.0}, {2.0, 30.0, 7.0}};
    const auto trail = trailOf(pos);
    ASSERT_EQ(trail.size(), 3u);
    EXPECT_FLOAT_EQ(trail[0].azimuth, 10.0f);
    EXPECT_FLOAT_EQ(trail[2].azimuth, 30.0f);
    EXPECT_FLOAT_EQ(trail[2].elevation, 7.0f);
    pos.type = a3t::EventType::setwidth;
    EXPECT_TRUE(trailOf(pos).empty()) << "only a Pos set draws a trail";
}

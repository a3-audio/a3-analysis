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

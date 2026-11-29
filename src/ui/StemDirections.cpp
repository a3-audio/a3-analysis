// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "StemDirections.h"

#include <algorithm>

std::vector<StemDirection> directionsAt(const std::vector<a3t::Event>& sortedEvents, int stemCount, double beat)
{
    std::vector<StemDirection> directions;
    for (int stem = 0; stem < std::min(stemCount, a3t::numStems); ++stem)
    {
        const auto pose = a3t::poseAt(sortedEvents, stem, beat, {});
        directions.push_back({(float)pose.azimuth, (float)pose.elevation, (float)pose.width});
    }
    return directions;
}

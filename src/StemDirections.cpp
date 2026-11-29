// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "StemDirections.h"

#include <algorithm>
#include <cmath>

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

std::vector<StemDirection> snapMarksAt(const std::vector<a3t::Event>& sortedEvents, int eventIndex, double stepBeats)
{
    std::vector<StemDirection> marks;
    if (!(stepBeats > 0.0) || eventIndex < 0 || eventIndex >= (int)sortedEvents.size())
        return marks;
    const auto& event = sortedEvents[(size_t)eventIndex];
    if (event.type != a3t::EventType::setpos || event.path.empty())
        return marks;
    // The tolerance keeps a grid beat that lies on the event's beat or on the path's end.
    constexpr double onTheGrid = 1e-9;
    const auto end = event.beat + event.path.back().beatOffset;
    for (auto step = std::ceil(event.beat / stepBeats - onTheGrid); (int)marks.size() < a3t::maxPathPoints; step += 1.0)
    {
        const auto beat = step * stepBeats;
        if (beat > end + onTheGrid)
            break;
        const auto pose = a3t::poseAt(sortedEvents, event.stem, beat, {});
        marks.push_back({(float)pose.azimuth, (float)pose.elevation, (float)pose.width});
    }
    return marks;
}

std::vector<StemDirection> trailOf(const a3t::Event& event)
{
    std::vector<StemDirection> trail;
    if (event.type != a3t::EventType::setpos || event.path.empty())
        return trail;
    trail.push_back({(float)event.azimuth, (float)event.elevation, (float)event.width});
    for (const auto& point : event.path)
        trail.push_back({(float)point.azimuth, (float)point.elevation, (float)event.width});
    return trail;
}

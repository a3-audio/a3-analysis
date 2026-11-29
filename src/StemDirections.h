// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <StemDirection.h>
#include <a3t/Events.h>
#include <a3t/Model.h>

#include <vector>

// Each stem's direction at the beat for a3-library's SphereView: a3t::poseAt over the events, from
// the format's default (as StemDeck's stem home without settings: front, level, 60 degrees wide).
// One per stem of the file, at most the format's four. Was A³ Tunes' stemPosesAt. Plain numbers, no
// GUI: in the library itself, so StemDeck's sheet and Tunes' editor take the same poses.
std::vector<StemDirection> directionsAt(const std::vector<a3t::Event>& sortedEvents, int stemCount, double beat);

// Where the recorder's snap grid falls along the path of the Pos set at `eventIndex`: the stem's
// direction (poseAt) at every whole multiple of `stepBeats` counted from beat 0 (PathRecorder's
// grid) from the event's beat to its path's last point, at most a3t::maxPathPoints of them -- the
// points a recording with that snap can land on. None for another kind, a set without a path, or
// no step.
std::vector<StemDirection> snapMarksAt(const std::vector<a3t::Event>& sortedEvents, int eventIndex, double stepBeats);

// The path a Pos set draws in the sphere: its start, then each point of its path. None for another
// kind or a set without a path. A³ Tunes' editor and StemDeck's sheet draw the same trail.
std::vector<StemDirection> trailOf(const a3t::Event&);

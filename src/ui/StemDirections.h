// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <StemDirection.h>
#include <a3t/Events.h>
#include <a3t/Model.h>

#include <vector>

// Each stem's direction at the beat for a3-library's SphereView: a3t::poseAt over the events, from
// the format's default (as StemDeck's stem home without settings: front, level, 60 degrees wide).
// One per stem of the file, at most the format's four. Was A³ Tunes' stemPosesAt.
std::vector<StemDirection> directionsAt(const std::vector<a3t::Event>& sortedEvents, int stemCount, double beat);

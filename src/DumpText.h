// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Sections.h"

#include <array>
#include <string>

// What the rules see of a set, bar by bar, as plain text for a person or a script (the dump tool, tests/tools). Pure.
namespace dumptext
{
	// A header, then a line a bar:  bar  sec  energy  onsets/beat of the four stems  level in dB of the four stems.
	// `sec` is G groove, U build, D drop, B breakdown (the section rules of Sections.h). The stems are in the set's
	// own order (slot 0 first). Without a grid (bpm 0) one line saying so.
	// One line naming the four slots (s0..s3) by the set's stem names and marking the two the rules read as drums and
	// bass, so the columns of barTable can be told apart. An empty name shows as '?'.
	std::string stemLegend (const std::array<std::string, sections::numStems>& names, sections::StemRoles roles);

	std::string barTable (const sections::Features&, double bpm, double firstBeat, sections::StemRoles);
}

// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Sections.h"

#include <string>

// What the rules see of a set, bar by bar, as plain text for a person or a script (the dump tool, tests/tools). Pure.
namespace dumptext
{
	// A header, then a line a bar:  bar  sec  energy  onsets/beat of the four stems  level in dB of the four stems.
	// `sec` is G groove, U build, D drop, B breakdown (the section rules of Sections.h). The stems are in the set's
	// own order (slot 0 first). Without a grid (bpm 0) one line saying so.
	std::string barTable (const sections::Features&, double bpm, double firstBeat, sections::StemRoles);
}

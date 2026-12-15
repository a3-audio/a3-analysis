// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../Sections.h"
#include "Bars.h"

// The attacks each stem has in each beat, for rules v4. They come from the section analysis' features; the levels
// file (shared with StemDeck's Python) is not touched, and v1 to v3 never read them.
namespace eventrules
{
	// Fills bars.onsetsPerBeat for every stem: bars.count() * 4 beats counted from the grid's first beat. A frame
	// counts in the beat its middle falls in; frames before the first beat or past the last bar are left out, and a
	// beat without a frame holds 0. Without frames, or without a tempo, bars stays as it is (hasOnsets() false).
	void attachOnsets (Bars&, const sections::Features&, double bpm, double firstBeat);
}

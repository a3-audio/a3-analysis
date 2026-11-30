// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <vector>

#include "Bars.h"

// stem_analysis.bars_from_windows in C++: whole-dB windows of 0.1 s per stem laid on the deck's grid
// as Bars. Pure, no JUCE; bit for bit the Python's on the same windows (tests/golden/bars.json).
namespace eventrules
{
	constexpr double windowSeconds = 0.1;   // WINDOW_SECONDS
	constexpr double fluxFloorDb = -60.0;   // FLUX_FLOOR_DB

	// Per stem, the level and the level above ~4 kHz of each window, whole dB. An empty slot: empty.
	struct Windows
	{
		std::array<std::vector<int>, Bars::stems> level, bright;
	};

	// The beat a window's centre falls in, counted from firstBeat (negative before it).
	int beatOfWindow (int index, double bpm, double firstBeat);

	// barCount bars (and 4 beats each) from the grid's first beat; levels average by power, a bar
	// without a window is silence.
	Bars barsFromWindows (const Windows&, double bpm, double firstBeat, int barCount);
}

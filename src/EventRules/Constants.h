// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

// The thresholds of StemDeck's passages.py, one for one (the Python name in the comment). They were
// tuned on the Python's features: change one here only together with the Python, or the golden
// fixtures (tests/golden/passages.json) fail, which is what they are for.
namespace eventrules
{
	constexpr double silenceDb = -90.0;               // SILENCE_DB
	constexpr double audibleFloorDb = -45.0;          // AUDIBLE_FLOOR_DB
	constexpr double maskedBelowDb = 30.0;            // MASKED_BELOW_DB
	constexpr double referencePercentile = 0.75;      // REFERENCE_PERCENTILE
	constexpr double quietBelowReferenceDb = 12.0;    // QUIET_BELOW_REFERENCE_DB
	constexpr double soloShare = 0.7;                 // SOLO_SHARE
	constexpr double highsOnlyShare = 0.3;            // HIGHS_ONLY_SHARE
	constexpr int minPassageBars = 4;                 // MIN_PASSAGE_BARS
	constexpr double buildRiseDb = 6.0;               // BUILD_RISE_DB
	constexpr double buildBrightRiseDb = 6.0;         // BUILD_BRIGHT_RISE_DB
	constexpr double buildDipDb = 1.0;                // BUILD_DIP_DB
	constexpr double buildStemRiseDb = 3.0;           // BUILD_STEM_RISE_DB
	constexpr int buildMaxBars = 16;                  // BUILD_MAX_BARS
	constexpr int fillPhraseBars = 8;                 // FILL_PHRASE_BARS
	constexpr double fillSpikeRatio = 1.5;            // FILL_SPIKE_RATIO
	constexpr int fillLookbackBars = 3;               // FILL_LOOKBACK_BARS
	constexpr int minGrooveBars = 8;                  // MIN_GROOVE_BARS
	constexpr int entryRestBars = 2;                  // ENTRY_REST_BARS
	constexpr int entryConfirmBars = 2;               // ENTRY_CONFIRM_BARS
	constexpr double gapBelowReferenceDb = 15.0;      // GAP_BELOW_REFERENCE_DB
	constexpr int gapMaxBeats = 4;                    // GAP_MAX_BEATS
	constexpr std::array<int, 2> gapPatternBars { 4, 8 };   // GAP_PATTERN_BARS
	constexpr double hatsPresentDb = -55.0;           // HATS_PRESENT_DB
	constexpr int hatsMinBars = 8;                    // HATS_MIN_BARS
	constexpr int floorStem = 0;                      // FLOOR
	constexpr int topsStem = 1;                       // TOPS
	constexpr int beatsPerBar = 4;                    // BEATS_PER_BAR
	// ORDER is the order of eventrules::Kind (Passages.h).
}

// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <utility>
#include <vector>

#include "Bars.h"
#include "Constants.h"
#include "Rules.h"

// Rules v5, step 3 (2026-12-21): the drums stem (tops: kick, snare, hats and percussion in one stem) moves only where
// its pattern deviates from the groove, and then at the note value its hits play. Kick and the regular backbeat snare
// never move (the maintainer's rule) -- and as they share the stem with the hats, a groove bar holds all of it still.
//
// What the data can tell: the tops' attacks per beat (Bars::onsetsPerBeat), the mix's high-band flux per bar and the
// floor's level per beat. A bar deviates when
//   - its attacks per beat are fillDensityRatio times those of the fillContextBars before it (which played a pulse),
//     in a run of at most fillMaxBars (a longer one is a new pattern). The bars around, not the track's groove level:
//     the measured attacks jitter between 8ths and 16ths in a steady hat pattern, and against the track's level that
//     jitter read as 14 to 19 "fills" a track (five reference sets, 2026-12-21); against the bars before it, 1 to 7,
//   - it is a fill bar (findFills: a flux spike on a phrase's last bar),
//   - it is in a roll (findRolls) or holds a floor gap (findGaps: a dropped hit that is no repeating pattern),
//   - or it is in a roll something else heard (the analysis' rolls).
// Since round 2 (2026-12-21, the maintainer: "only rolls of the snare may scatter or cross, the standard snare stays
// steady") every such span moves the drums only where the bars carry a roll's signature: its densest bar plays
// fillDensityRatio times the attacks of the pulsing bars before it, it rises into its landing (its second half at
// least as dense as its first) and the mix's high band does not fall into it. A flux spike on the groove's own hits,
// a dropped hit and the jitter of a 16th hat pattern are no roll. On the reference sets the analysis heard 43 rolls
// in one track's steady 16th hats; none carries the signature. Without attacks measured a span is taken as found.
// A regular snare is recognised only as "not denser than the bars before": the data has no kick or snare of its own, so a
// fill played at the groove's density, or a snare moved to another beat, reads as groove. Pure, like the rest.
namespace eventrules
{
	using BarSpans = std::vector<std::pair<int, int>>;   // bars [first, second), in order, not overlapping

	// The note value of a hit level (rollLevel's): 1/4, 1/8, 1/16, 1/32.
	a3t::NoteValue hitNoteValue (int level);
	// The stem's hit level over beats [from, to): rollLevel of each whole beat's attacks, the lower median. No attacks
	// measured there: 0.
	int hitLevel (const Bars&, double fromBeat, double toBeat, int stem = topsStem);

	// The bars where the tops deviate from their groove, as above, joined and in order.
	BarSpans topsDeviations (const Bars&, double bpm, const BarSpans& heardRolls = {});

	// The shots with the tops' held to the groove: a tops shot that starts outside a deviation is dropped, one that
	// starts in one is cut to end with it (the longest event length that fits; under a beat it is dropped) and hops at
	// its hits' note value (where attacks were measured; else its speed stays). The other stems' shots are untouched.
	std::vector<Shot> holdTheGroove (std::vector<Shot>, const Bars&, double bpm, const BarSpans& heardRolls = {});
}

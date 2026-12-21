// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Bars.h"
#include "Rules.h"

// Rules v5, round 2 (2026-12-21, the maintainer: "a drop should always enter with a cool movement"): every drop enters
// with a movement on the music stem, never on the drums (the kick stays put). Its speed is the audio's: the note value
// the music's attacks play in the drop's first bar (Art Of Trance bar 32: 16ths). Its shape alternates drop by drop, a
// CROSS, then a SCAT; the CROSS swells as the drops' CROSS did (Heights.h, dropSwell), the SCAT keeps its random
// heights. Numbers in RuleConstants.h ("v5 drops"). Pure, like the rest.
namespace eventrules
{
	// The entry of the `index`-th drop (from 0) starting on bar `dropBar`: on musicStem, dropEntryBars long, at the note
	// value of the music's attacks over that length (Percussion.h's hit levels; without attacks the shape's own hop).
	// With centroids (plan v6, Brightness.h) the CROSS swells from the height of the drop's brightness, so the drop
	// brings the height back down from a build-up's lift.
	Shot dropEntry (const Bars&, int dropBar, int index);
}

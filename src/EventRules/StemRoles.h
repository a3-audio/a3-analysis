// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include "Bars.h"
#include "Rules.h"

// What every rule set's shots are held to before they are written (2026-12-20), whatever rule placed them:
//   - no shot lands where its stem is silent: the stem's own level on the beat the shot starts in (the bar's where the
//     bars carry no beat levels) below stemSilentBelowDb drops it, and so does a stem that sounds on fewer than
//     stemContentMinShare of the shot's beats (round 2, 2026-12-21: a shot starting on a last word ran on into silence);
//   - the tops (stem 1: hats, percussion, kick, snare) hold no surface and no melody, so they never ORBIT or RISE: an
//     ORBIT there becomes a CROSS (a regular pattern), a RISE a SCAT (a build's fill), on the same beat, for the same
//     bars, with its seed and the hop of a beat.
// The rule sets (Rules.h) stay as the Python holds them; this runs on their result. Pure, like them.
namespace eventrules
{
	// The stem's own level where `beat` falls (its beat's, else its bar's) lies below stemSilentBelowDb. Outside the
	// measured beats nothing is known: not silent.
	bool silentOn (const Bars&, int stem, double beat);
	// Over `lengthBeats` from `beat` the stem sounds (its beat's level, else its bar's, at or above stemSilentBelowDb) on
	// fewer than stemContentMinShare of the measured beats: it carries nothing there. None measured: not silent.
	bool silentOver (const Bars&, int stem, double beat, double lengthBeats);

	// The shots in their order, each turned to its stem's role; without bars (v1) only the roles.
	std::vector<Shot> keepToTheStems (std::vector<Shot>, const Bars*);
}

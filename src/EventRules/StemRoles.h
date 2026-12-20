// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include "Bars.h"
#include "Rules.h"

// What every rule set's shots are held to before they are written (2026-12-20), whatever rule placed them:
//   - no shot lands where its stem is silent: the stem's own level on the beat the shot starts in (the bar's where the
//     bars carry no beat levels) below stemSilentBelowDb drops it;
//   - the tops (stem 1: hats, percussion, kick, snare) hold no surface and no melody, so they never ORBIT or RISE: an
//     ORBIT there becomes a CROSS (a regular pattern), a RISE a SCAT (a build's fill), on the same beat, for the same
//     bars, with its seed and the hop of a beat.
// The rule sets (Rules.h) stay as the Python holds them; this runs on their result. Pure, like them.
namespace eventrules
{
	// The stem's own level where `beat` falls (its beat's, else its bar's) lies below stemSilentBelowDb. Outside the
	// measured beats nothing is known: not silent.
	bool silentOn (const Bars&, int stem, double beat);

	// The shots in their order, each turned to its stem's role; without bars (v1) only the roles.
	std::vector<Shot> keepToTheStems (std::vector<Shot>, const Bars*);
}

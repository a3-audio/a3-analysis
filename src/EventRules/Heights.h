// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Rules.h"

// Rules v5's height waves (2026-12-20): what A3 Tunes' rules v5 (a3-tunes src/EventRulesV5.*) lays on a shot it
// anchors on an analysed event, as the ELEVATION tile writes the same fields (base, depth, invert; rate the RATE pot).
// Every number is in RuleConstants.h ("v5 heights"). Pure, like the rest of the rules.
//
//   drop       the tops' CROSS: SWELL (60 above its start), one wave per phrase; a shot shorter than a phrase gets
//              one wave, shallower in proportion, so the height moves as slowly as on a phrase and ends at home
//   roll       the tops' ORBIT: LIFT (30 above its start), half a wave across the roll: up to its end, home with
//              the landing's downbeat
//   build-up   RISE climbs 80 above its start (its own climb goes to 60), once across the build-up
//   breakdown  bass and drums sink from 15 to the horizon and back, once across the breakdown (RISE, so the
//              azimuth holds); music and vocals stay where they are
//
// No wave goes below the horizon: a sink names its start (base) and never goes deeper than it.
namespace eventrules
{
	// THE place where a wave's count becomes a shot's `rate`: `cycles` waves every `everyBars` bars, on a shot of
	// `lengthBars`. A rate is a note value, one wave per value (cyclesIn); a wave that is the whole shot is the RATE
	// pot's SHOT (unset), which is exact on any length.
	std::optional<a3t::NoteValue> heightRateFor (double lengthBars, double cycles, double everyBars);

	Height dropSwell (double bars);
	Height rollLift (double bars);
	Height buildUpRise (double bars);
	Height breakdownSink (double bars);
}

// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <vector>

#include "Bars.h"

// Plan v6, step 3 (2026-12-21): the height of the continuous moves follows the music's brightness. The separation server
// measures the spectral centroid of every stem on every beat (Bars::centroidPerBeat). A stem's brightness is that
// centroid in log Hz, averaged over brightSmoothBeats around the beat (not across a drop; weighted by the beat's power, so a quiet tail does
// not pull it), held over silent beats, and placed in the stem's own range: the brightLowPercentile of its audible beats
// is 0, the brightHighPercentile 1. A dark stem and a bright stem both use the whole height.
//
//   sweeps     a sweep's height is its brightness times brightSweepMaxDegrees (Sweeps.h, sweepsOver)
//   build-up   where, before a drop, the smoothed centroid climbs at least buildUpMinRiseOctaves over buildUpMinBars or
//              more (from its lowest point within buildUpLookbackBars), the height is lifted on top by up to
//              buildUpLiftDegrees, as far as the climb has come, and never falls back before the drop; the lift ends on
//              the drop's beat. Never above brightTopDegrees
//   places     a place's height is its brightness over its span times placeMaxElevationDegrees, within
//              placeBrightJitterDegrees by seed (Places.h, spreadPlaces)
//   drops      the average never reaches across a drop: the build-up does not sag into it, and the music after it is
//              as bright as it is from its first beat. A drop's CROSS enters at the height of the drop's brightness
//              (Drops.h)
//
// Without centroids (an analysis without curves) every function here answers empty, and every rule plays as before.
// Numbers in RuleConstants.h ("Brightness drives the height"). Pure, like the rest.
namespace eventrules
{
	// Per beat of `stem`, its brightness 0..1. Empty without centroids of that stem.
	std::vector<double> brightnessOf (const Bars&, int stem);

	// Per beat of `stem`, the height of a sweep in degrees, lifted in the build-ups before `dropBeats` (beats, any order).
	// Empty without centroids of that stem.
	std::vector<double> sweepHeights (const Bars&, int stem, const std::vector<int>& dropBeats);

	// The brightness of `stem` over [beat, beat + beats), 0..1; nullopt without centroids of that stem.
	std::optional<double> brightnessOver (const Bars&, int stem, double beat, double beats);
}

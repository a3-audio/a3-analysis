// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "Bars.h"
#include "Passages.h"
#include "Percussion.h"
#include "RuleConstants.h"
#include "Rules.h"

// Rules v5, round 2 (2026-12-21, the maintainer's listening): places. A place is a stem holding one direction for a
// while -- in the file a position (setpos: azimuth and elevation) and a shot from the same beat that brings the stem
// into the 3D there: a STEADY (a RISE of depth 0, the azimuth and the height held), or for the drums' sparse hits now
// and then an ORBIT, one lap from the place and back to it. A place never jumps inside itself and never goes home in
// its middle. Numbers in RuleConstants.h ("v5 places"). Pure, like the rest.
//
//   vocals       one place per sung line (a phrase, Phrases.h), starting on the beat of the phrase's first attack: the
//                quiet beats leading into the phrase (above the silence gate, under the phrase's own level) are walked
//                back, at most voiceAttackLookbackBeats, never into the phrase before. Round 3 (2026-12-21): every chop
//                (a run of sound of at most voiceChopMaxBeats, alone or in a phrase of nothing but such runs) gets a
//                place of its own, reaching up to the next one (the jump falls in the quiet beat between); every place
//                starts voiceLeadBeats ahead where that beat is quiet, so the 3D is up when the voice starts. A voice
//                never jumps, swirls, climbs or scatters: nothing but its places moves it (keepVocalsInPlace).
//   sparse hits  in an analysed breakdown the drums often leave the groove for single hits; where the tops sound but
//                no longer pulse, a place every sparsePlaceBars bars that holds a hit (a downbeat attack standing
//                sparseHitStandsOutDb above the bar: not a melody or pad sharing the stem), now and then an ORBIT.
//   lead-in      the one ORBIT the drums get outside a breakdown: where a voice enters after a pause and the floor
//                drops a hit beside its entry, the tops circle once in the bar before it and end at the voice's place,
//                on its beat (Acud bar 63/64).
// The directions are spread afterwards (spreadPlaces): every place in another sector than the one before on its stem,
// at another height; a voice's at least voiceApartDegrees from the one before (round 3).
namespace eventrules
{
	struct Place
	{
		int stem = 0;
		double beat = 0.0;        // the position and the shot start here
		double bars = 1.0;        // the shot's length
		double azimuth = 0.0;     // degrees, absolute: 0 front, as the format's setpos
		double elevation = 0.0;   // degrees above the horizon
		bool orbit = false;       // one lap over its length from the place and back to it, instead of holding it
		bool operator== (const Place& o) const
		{
			return stem == o.stem && beat == o.beat && bars == o.bars && azimuth == o.azimuth && elevation == o.elevation
				&& orbit == o.orbit;
		}
	};

	// The vocals' places, one per sung line and one per chop, in time order; directions unset (0).
	std::vector<Place> voicePlaces (const Bars&, int stem = vocalsStem);

	// The tops' places over the bars of `breakdowns` where they sound (at or above their own phrase threshold) but do
	// not pulse; directions unset. Without attacks none.
	std::vector<Place> sparseHitPlaces (const Bars&, const BarSpans& breakdowns);

	// The tops' lead-in ORBIT into `voice`, if a floor gap (findGaps) starts within leadInGapBeats of the voice's beat,
	// the voice entered after at least leadInPauseBeats without a place of its stem (`previousVoiceEnd`) and the tops
	// sound in the bar before it. It ends on the voice's beat at the voice's direction.
	std::optional<Place> leadInOrbit (const Bars&, const Place& voice, double previousVoiceEnd, const std::vector<Gap>& gaps);

	// The seed a place's directions come from.
	using PlaceSeed = std::function<std::uint64_t (const Place&)>;
	// Per stem in time order: each place's sector (phraseSectors round the front) another than the one before, its
	// azimuth within placeJitterDegrees of the sector's middle, its height between 0 and placeMaxElevationDegrees and at
	// least placeHeightStepDegrees from the one before. The tops' places ORBIT or hold by seed, never more
	// than placeMaxSameInARow alike. A lead-in is made from a spread voice: it is not spread again.
	// With `brightness` holding centroids (plan v6, Brightness.h) a place's height is its stem's brightness over its span,
	// within placeBrightJitterDegrees by seed, instead of a height drawn away from the one before.
	void spreadPlaces (std::vector<Place>&, const PlaceSeed&, const Bars* brightness = nullptr);

	// The shot that holds the place: a STEADY (a RISE of height depth 0) or the ORBIT of one lap over its length.
	Shot heldShot (const Place&);
	bool isSteady (const Shot&);
	// The shots without the vocals' movements: a voice keeps only its STEADY shots (its places).
	std::vector<Shot> keepVocalsInPlace (std::vector<Shot>);
}

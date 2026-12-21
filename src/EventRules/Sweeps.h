// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "Bars.h"
#include "RuleConstants.h"
#include "Rules.h"

#include "a3t/NoteValue.h"

// Rules v5, round 3 (2026-12-21, the maintainer's second listening): "if the panning jumps inside spherical audio, it
// must happen very deliberately and in relation to the rest of the music, or the audio is panned without jumps over its
// whole audible length". Aloka's music stem is all sustained, spherical pads; Art Of Trance's intro is one.
//
// A sustained passage of a stem is where it is audible (a beat at most sweepAudibleBelowReferenceDb under its own
// level; quieter stretches shorter than sweepPauseBeats bridged) and plays fewer than 8ths: a bar playing
// sweepRhythmicAttacksPerBeat or more is rhythmic, and sweepRhythmicMinBars such bars in a row are a rhythmic part,
// where hops (CROSS, SCAT) may go. A single such bar inside a pad is an accent of the pad (Aloka bars 36 and 38).
// Such a passage is panned as one movement, a sweep: slow ORBITs (a lap of slowLap bars) chained from its first audible
// beat to its last, each piece at most sweepMaxBars, starting at the azimuth the one before it ended on and at the same
// height, its own height waving up and back inside it (sweepWaveBars a wave, its depth by seed). The chain turns the
// other way at each new passage and after varietyMaxRepeats pieces one way (Variety.h). The players join the pieces at
// full 3D (motionlite's joinsNext), so a sweep never falls to the bed between them. Numbers in RuleConstants.h
// ("v5 sweeps"). What the data cannot tell: a held note's shape between its beats; a pad with a quarter-note pulse
// reads as sustained. Pure, like the rest.
namespace eventrules
{
	// One piece of a sweep: the position it starts from (setpos) and its ORBIT.
	struct Sweep
	{
		int stem = 0;
		double beat = 0.0;
		double bars = 1.0;
		double azimuth = 0.0;     // degrees, absolute: the piece's position
		double elevation = 0.0;   // ...and its height, where its wave starts and ends
		bool reversed = false;
		a3t::NoteValue lap = a3t::NoteValue::eightBars;
		double depth = 0.0;       // the wave's height above the position; 0: none
		a3t::NoteValue wave = a3t::NoteValue::fourBars;
		bool invert = false;      // the wave goes down by depth instead of up
		bool ramp = false;        // half a wave over the piece: it ends depth above (below) where it started (Brightness.h)
		bool operator== (const Sweep& o) const
		{
			return stem == o.stem && beat == o.beat && bars == o.bars && azimuth == o.azimuth && elevation == o.elevation
				&& reversed == o.reversed && lap == o.lap && depth == o.depth && wave == o.wave && invert == o.invert
				&& ramp == o.ramp;
		}
	};

	// The stem's sustained passages, beats [first audible, last audible + 1), in order. Without attacks measured none.
	std::vector<std::pair<int, int>> sustainedSpans (const Bars&, int stem = musicStem);

	// The seed a piece's draws come from.
	using SweepSeed = std::function<std::uint64_t (int stem, double beat)>;
	// The sweeps over `spans` (beats, in order, not overlapping) on `stem`: one chain, the azimuth carried from span to
	// span, so whatever runs between two spans (a drop's entry, a hand shot) is the only change of place.
	// `heights` (per beat, degrees: Brightness.h's sweepHeights), when given, drive the height (plan v6): a span starts at
	// its first beat's height, every piece (at most brightPieceMaxBars) starts where the one before ended and ramps to the
	// height at its end in half a wave, or, where that changes less than brightRampMinDegrees, holds it with the seeded
	// wave shrunk by brightWaveShare (never past brightTopDegrees). Empty: the seeded height of round 3.
	std::vector<Sweep> sweepsOver (const std::vector<std::pair<int, int>>& spans, int stem, double bpm, const SweepSeed&,
								   const std::vector<double>& heights = {});

	// The piece's ORBIT: its lap, its direction, its wave (none at depth 0); the base is its position's height.
	Shot sweepShot (const Sweep&);
	// The azimuth the piece ends on, as the players turn an ORBIT (forward: the azimuth falls).
	double sweepEndAzimuth (const Sweep&);
	// The height the piece ends on: its position's, or, for a ramp, depth above (below) it.
	double sweepEndElevation (const Sweep&);
}

// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <vector>

#include "Bars.h"
#include "Rules.h"

// Rules v5, step 4 (2026-12-21): a melodic stem -- music (guitars, keys, leads) and vocals -- tells its story in
// phrases. A phrase is the stem sounding between two pauses of at least phrasePauseBeats (about half a bar); each
// phrase is a place, a CROSS whose one hit is held for the phrase (its speed as long as the shot), and the next phrase
// starts from another sector (Directions.h picks the seeds). A fast run of notes at a phrase's end is a short ORBIT,
// one gesture to the next place -- on the music only: a vocal carries words, it moves between lines, never swirls on
// one (mj-playbook section 7). Numbers in RuleConstants.h ("v5 phrases"). Pure, like the rest.
//
// What the data can tell: the stem's level per beat and its attacks per beat. A breath shorter than a beat, a held
// note that fades under the pause level, and a run's pitch are not in it.
namespace eventrules
{
	struct Phrase   // beats from the grid's first beat, end exclusive
	{
		int start = 0, end = 0;
		int pauseAfter = 0;      // the quiet beats after it, up to the next sound or the track's end
		bool runAtEnd = false;   // its last runBeats play a fast run
		bool operator== (const Phrase& o) const
		{
			return start == o.start && end == o.end && pauseAfter == o.pauseAfter && runAtEnd == o.runAtEnd;
		}
	};

	// The level a beat of the stem sounds at in a phrase: its heard beats' phraseReferencePercentile less
	// phrasePauseBelowReferenceDb, not below stemSilentBelowDb. Nothing heard: none.
	std::optional<double> soundingThreshold (const std::vector<double>& beatLevels);
	// The shortest held length in bars (1/2 to 8) covering `cover` beats within `room`, else the longest within it.
	std::optional<double> holdLength (int cover, int room);

	// The stem's phrases in time order: its sound (a beat at or above its own level's phraseReferencePercentile less
	// phrasePauseBelowReferenceDb, and above stemSilentBelowDb) with pauses under phrasePauseBeats bridged, phraseMinBeats
	// to phraseMaxBeats long (longer is a held part: a pad, a drone, a riff that never rests). Without beat levels none.
	std::vector<Phrase> findPhrases (const Bars&, int stem);

	// Per phrase, on `stem`: a held CROSS from its first beat, hopping to its next place every phraseHopBars (round 2: a
	// place held longer went stale), the shortest event length that covers it and its return
	// beat inside its pause, else the longest that ends in the pause; a phrase with a run (on runOrbitStems) holds
	// until the run and then ORBITs for runOrbitBars at runOrbitLap. Seeds are 0: the caller names them.
	std::vector<Shot> phraseShots (const std::vector<Phrase>&, int stem);
}

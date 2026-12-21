// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include "Bars.h"
#include "Passages.h"
#include "Rules.h"

// Rules v4's roll finder (2026-12-17; .claude/notes/auto-3d-events-research.md, "Detection", first step): a roll is
// the tops' attacks per beat rising stepwise (1/4, 1/8, 1/16, 1/32, as a snare build doubles) into a landing, and
// it gets tops events that follow it stage by stage. Pure, like the rest of the rules. The thresholds are the note's
// proposals, to be tuned on real tracks.
namespace eventrules
{
	constexpr int maxRollLevel = 3;            // 0 = 1/4 or less, 1 = 1/8, 2 = 1/16, 3 = 1/32
	constexpr int rollTopLevelAtLeast = 2;     // a roll reaches the 16ths...
	constexpr int rollAboveTheGroove = 1;      // ...and rises above the groove's own density by this much
	constexpr int rollMinBars = 2;
	constexpr int rollMaxBars = 16;
	constexpr int rollLandingToleranceBars = 1;
	constexpr double rollBarsPerMinute = 8.0;  // the most bars of roll a minute of track may hold
	constexpr double rollMinStageBars = 0.5;   // a shorter stage joins its neighbour

	// The note value a beat's attacks play: round(log2(max(attacks, 1/2))), clamped to 0..maxRollLevel.
	int rollLevel (double attacksPerBeat);
	// The tops' level of a bar: the median of its four beats' levels, of the two middle ones the lower.
	int barRollLevel (const Bars&, int bar);
	// The groove's own level: barRollLevel's median over the bars outside breaks, builds and gaps.
	int grooveRollLevel (const Bars&, const std::vector<Passage>& found, const std::vector<Gap>& gaps);

	struct RollStage   // beats from the grid's first beat, end exclusive; level as rollLevel
	{
		double start = 0.0, end = 0.0;
		int level = 0;
		bool operator== (const RollStage& o) const { return start == o.start && end == o.end && level == o.level; }
	};

	struct Roll
	{
		int start = 0, end = 0;     // bars, end exclusive
		double landingBeat = 0.0;   // where it lands: the return's or the build end's one, the gap's first beat
		std::vector<RollStage> stages;
	};

	// The rolls of a track, in time order. A roll is the longest run of bars ending within
	// rollLandingToleranceBars of a landing (a return, a gap, the end of a build) in which the tops play a pulse (an
	// attack in three beats of four at least) and the level never falls; it rises to rollTopLevelAtLeast and
	// rollAboveTheGroove over the groove, in two steps or more or one of two levels, and lasts rollMinBars to
	// rollMaxBars. Its stages end at the landing. One roll per landing, none overlapping another, and no more than
	// rollBarsPerMinute of the track's length (the earlier first). Without attacks (bars.hasOnsets()) none.
	std::vector<Roll> findRolls (const Bars&, const std::vector<Passage>& found, const std::vector<Gap>& gaps, double bpm);

	// The roll over bars [start, end) where something else heard one (rules v5: the analysis' rolls): its stages at the
	// bars' own levels, landing on `end`'s first beat. Without attacks (bars.hasOnsets()) no stages.
	Roll rollOver (const Bars&, int start, int end);

	// The tops' shots that follow a roll: per stage a CROSS at 1/4 and a SCAT at 1/8, 1/16 and 1/32 -- every step at
	// the note value its hits play (2026-12-21: 1/32 used to hop in 16ths) -- the height waving more and faster from
	// 1/8 on. A stage is cut into the events' lengths (8, 4, 2, 1, 1/2 bars); what is under half a bar is left home.
	std::vector<Shot> rollShots (const Roll&);
}

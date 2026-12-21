// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Rules v5, round 2 (2026-12-21): every drop enters with a movement on the music stem, at the speed its audio plays.
#include <gtest/gtest.h>

#include "EventRules/Constants.h"
#include "EventRules/Drops.h"
#include "EventRules/Heights.h"
#include "EventRules/RuleConstants.h"

namespace eventrules
{
	void PrintTo (const Shot& s, std::ostream* os);   // EventRulesRules.cpp
}

using namespace eventrules;

namespace
{
	constexpr int barCount = 48;

	Bars barsWithMusicAttacks (double perBeat)
	{
		Bars bars;
		for (int s = 0; s < Bars::stems; ++s)
		{
			bars.level[(size_t) s].assign (barCount, -15.0);
			bars.bright[(size_t) s].assign (barCount, -35.0);
			bars.beatLevel[(size_t) s].assign (barCount * beatsPerBar, -15.0);
			bars.onsetsPerBeat[(size_t) s].assign (barCount * beatsPerBar, 1.0);
		}
		bars.onsetsPerBeat[(size_t) musicStem].assign (barCount * beatsPerBar, perBeat);
		bars.flux.assign (barCount, 1.0);
		return bars;
	}

	using N = a3t::NoteValue;
}

// Art Of Trance bar 32 (the maintainer's 31.1, stem 3): the music plays 16ths into the drop.
TEST (Drops, ADropEntersOnTheMusicAtTheNoteValueItsAudioPlays)
{
	const auto entry = dropEntry (barsWithMusicAttacks (4.0), 31, 0);
	EXPECT_EQ (entry.stem, musicStem) << "never on the drums: the kick stays put";
	EXPECT_EQ (entry.beat, 31.0 * beatsPerBar);
	EXPECT_EQ (entry.bars, dropEntryBars);
	EXPECT_EQ (entry.shape, Shape::ping);
	EXPECT_EQ (entry.speed, std::optional { N::sixteenth });
	EXPECT_EQ (entry.height, dropSwell (dropEntryBars));
	EXPECT_EQ (dropEntry (barsWithMusicAttacks (2.0), 31, 0).speed, std::optional { N::eighth });
	EXPECT_EQ (dropEntry (barsWithMusicAttacks (1.0), 31, 0).speed, std::optional { N::quarter });
}

TEST (Drops, TheDropsTakeTurnsCrossThenScat)
{
	const auto bars = barsWithMusicAttacks (4.0);
	EXPECT_EQ (dropEntry (bars, 8, 0).shape, Shape::ping);
	EXPECT_EQ (dropEntry (bars, 16, 1).shape, Shape::scat);
	EXPECT_EQ (dropEntry (bars, 16, 1).height, Height {}) << "a SCAT keeps its own random heights";
	EXPECT_EQ (dropEntry (bars, 24, 2).shape, Shape::ping);
}

TEST (Drops, WithoutAttacksTheEntryHopsAtItsShapesOwn)
{
	auto bars = barsWithMusicAttacks (4.0);
	for (auto& perStem : bars.onsetsPerBeat)
		perStem.clear();
	EXPECT_FALSE (dropEntry (bars, 8, 0).speed.has_value());
}

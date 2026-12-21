// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Rules v5, step 4 (2026-12-21): a melodic stem (music, vocals) is cut into phrases by its pauses of half a bar or
// more; each phrase is a place (a CROSS held for the phrase), and a fast run of notes at a phrase's end is a short
// ORBIT to the next one.
#include <gtest/gtest.h>

#include "EventRules/Constants.h"
#include "EventRules/Phrases.h"
#include "EventRules/RuleConstants.h"

namespace eventrules
{
	void PrintTo (const Shot& s, std::ostream* os);   // EventRulesRules.cpp
}

using namespace eventrules;

namespace
{
	constexpr double loud = -15.0, silent = -90.0;
	constexpr int barCount = 32;
	constexpr int music = musicStem, vocals = vocalsStem;

	Bars quietBars()
	{
		Bars bars;
		for (int s = 0; s < Bars::stems; ++s)
		{
			bars.level[(size_t) s].assign (barCount, loud);
			bars.bright[(size_t) s].assign (barCount, loud - 20.0);
			bars.beatLevel[(size_t) s].assign (barCount * beatsPerBar, silent);
			bars.onsetsPerBeat[(size_t) s].assign (barCount * beatsPerBar, 1.0);
		}
		bars.flux.assign (barCount, 1.0);
		return bars;
	}

	void sound (Bars& bars, int stem, int fromBeat, int toBeat, double db = loud)
	{
		for (int beat = fromBeat; beat < toBeat; ++beat)
			bars.beatLevel[(size_t) stem][(size_t) beat] = db;
	}

	void attacks (Bars& bars, int stem, int fromBeat, int toBeat, double perBeat)
	{
		for (int beat = fromBeat; beat < toBeat; ++beat)
			bars.onsetsPerBeat[(size_t) stem][(size_t) beat] = perBeat;
	}

	using N = a3t::NoteValue;
}

TEST (Phrases, PausesOfHalfABarCutTheLineShorterOnesDoNot)
{
	auto bars = quietBars();
	sound (bars, vocals, 8, 16);    // 2 bars
	sound (bars, vocals, 17, 22);   // a 1-beat breath: the same phrase
	sound (bars, vocals, 24, 32);   // after a 2-beat pause: the next
	const auto found = findPhrases (bars, vocals);
	ASSERT_EQ (2u, found.size());
	EXPECT_EQ (8, found[0].start);
	EXPECT_EQ (22, found[0].end);
	EXPECT_EQ (2, found[0].pauseAfter);
	EXPECT_EQ (24, found[1].start);
	EXPECT_EQ (32, found[1].end);
}

TEST (Phrases, APhraseIsABarToEightBarsLongerIsAHeldPartShorterABlip)
{
	auto bars = quietBars();
	sound (bars, music, 0, 3);       // under a bar
	sound (bars, music, 8, 12);      // a bar
	sound (bars, music, 16, 16 + phraseMaxBeats + 4);   // over eight bars: a pad, no phrase
	const auto found = findPhrases (bars, music);
	ASSERT_EQ (1u, found.size());
	EXPECT_EQ (8, found[0].start);
}

TEST (Phrases, SoundIsMeasuredAgainstTheStemsOwnLevel)
{
	// A line at -50 dB, quieter than the rules' audible floor, still has phrases: a pause is quiet against the stem.
	auto bars = quietBars();
	sound (bars, vocals, 0, 8, -50.0);
	sound (bars, vocals, 8, 12, -66.0);   // more than 15 dB under the line: a pause
	sound (bars, vocals, 12, 20, -50.0);
	const auto found = findPhrases (bars, vocals);
	ASSERT_EQ (2u, found.size());
	EXPECT_EQ (8, found[0].end);
	EXPECT_EQ (12, found[1].start);
}

TEST (Phrases, AFastRunAtTheEndIsFound)
{
	auto bars = quietBars();
	sound (bars, music, 8, 16);
	attacks (bars, music, 14, 16, 3.0);   // the last half bar plays three times the phrase's attacks
	sound (bars, music, 20, 28);
	attacks (bars, music, 26, 28, 1.5);   // not fast enough
	const auto found = findPhrases (bars, music);
	ASSERT_EQ (2u, found.size());
	EXPECT_TRUE (found[0].runAtEnd);
	EXPECT_FALSE (found[1].runAtEnd);
}

TEST (Phrases, NoBeatLevelsNoPhrases)
{
	auto bars = quietBars();
	for (auto& perStem : bars.beatLevel)
		perStem.clear();
	EXPECT_TRUE (findPhrases (bars, music).empty());
}

TEST (PhraseShots, APhraseIsOnePlaceHeldUntilThePauseTakesItHome)
{
	// 6 beats of phrase and a pause of 3: the shortest length that covers the phrase and its return beat (7 beats)
	// and ends in the pause (9) is 2 bars.
	const auto shots = phraseShots ({ { 8, 14, 3, false } }, vocals);
	ASSERT_EQ (1u, shots.size());
	EXPECT_EQ (vocals, shots[0].stem);
	EXPECT_EQ (8.0, shots[0].beat);
	EXPECT_EQ (Shape::ping, shots[0].shape);
	EXPECT_EQ (2.0, shots[0].bars);
	EXPECT_EQ (std::optional { N::oneBar }, shots[0].speed) << "a place a bar, the next bar another (round 2)";
}

// Art Of Trance, music: a CROSS held over a pad "can be a good effect if after 4 beats it jumps to the next position"
// (the maintainer, 2026-12-21): a phrase's place holds a bar, then the CROSS hops on; a shorter one holds throughout.
TEST (PhraseShots, AHeldPhraseHopsToTheNextPlaceEveryBar)
{
	const auto shots = phraseShots ({ { 8, 16, 4, false }, { 40, 42, 2, false } }, music);
	ASSERT_EQ (2u, shots.size());
	EXPECT_EQ (2.0, shots[0].bars);
	EXPECT_EQ (std::optional { N::oneBar }, shots[0].speed);
	EXPECT_EQ (1.0, shots[1].bars) << "2 beats and a 2-beat pause: 1 bar";
	EXPECT_EQ (std::optional { N::oneBar }, shots[1].speed);
	EXPECT_EQ (std::optional { N::half }, phraseShots ({ { 40, 41, 1, false } }, music).at (0).speed) << "half a bar: one hit";
}

TEST (PhraseShots, WithoutRoomForTheReturnBeatThePlaceIsTheLongestThatFits)
{
	const auto shots = phraseShots ({ { 8, 14, 2, false } }, vocals);   // 6 + 2: 8 beats fit, covering needs 7
	ASSERT_EQ (1u, shots.size());
	EXPECT_EQ (2.0, shots[0].bars);
	const auto tight = phraseShots ({ { 8, 20, 2, false } }, vocals);   // 12 + 2 = 14: 4 bars do not fit, 2 do
	ASSERT_EQ (1u, tight.size());
	EXPECT_EQ (2.0, tight[0].bars);
}

TEST (PhraseShots, ARunAtTheEndIsAShortOrbitAfterThePlace)
{
	const auto shots = phraseShots ({ { 8, 16, 2, true } }, music);
	ASSERT_EQ (2u, shots.size());
	EXPECT_EQ (Shape::ping, shots[0].shape);
	EXPECT_EQ (8.0, shots[0].beat);
	EXPECT_EQ (1.0, shots[0].bars) << "6 beats until the run: 1 bar fits";
	EXPECT_EQ (Shape::orbit, shots[1].shape);
	EXPECT_EQ (16.0 - runBeats, shots[1].beat);
	EXPECT_EQ (runOrbitBars, shots[1].bars);
	EXPECT_EQ (std::optional { runOrbitLap }, shots[1].speed);
}

TEST (PhraseShots, VocalsGetNoRunOrbit)
{
	// A vocal carries words: it moves between lines, never swirls on one (mj-playbook section 7).
	const auto shots = phraseShots ({ { 8, 16, 2, true } }, vocals);
	ASSERT_EQ (1u, shots.size());
	EXPECT_EQ (Shape::ping, shots[0].shape);
}

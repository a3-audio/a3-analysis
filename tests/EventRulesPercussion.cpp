// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Rules v5, step 3 (2026-12-21): the drums stem (tops) moves only where its pattern deviates -- a fill, a roll, a
// dropped hit -- and then at the note value its hits play. Kick and the regular backbeat snare share the stem with the
// hats, so a groove bar holds the whole stem still.
#include <gtest/gtest.h>

#include "EventRules/Constants.h"
#include "EventRules/Percussion.h"
#include "EventRules/RuleConstants.h"

namespace eventrules
{
	void PrintTo (const Shot& s, std::ostream* os);   // EventRulesRules.cpp
}

using namespace eventrules;

namespace
{
	constexpr double loud = -15.0;
	constexpr int barCount = 64;
	constexpr double bpm = 120.0;
	constexpr double grooveAttacks = 2.0;   // 8th hats: the groove's level 1

	// Every stem loud everywhere; the tops play 8ths, flux flat (no fill spike).
	Bars grooveBars()
	{
		Bars bars;
		for (int s = 0; s < Bars::stems; ++s)
		{
			bars.level[(size_t) s].assign (barCount, loud);
			bars.bright[(size_t) s].assign (barCount, loud - 20.0);
			bars.beatLevel[(size_t) s].assign (barCount * beatsPerBar, loud);
			bars.onsetsPerBeat[(size_t) s].assign (barCount * beatsPerBar, 1.0);
		}
		bars.onsetsPerBeat[topsStem].assign (barCount * beatsPerBar, grooveAttacks);
		bars.flux.assign (barCount, 1.0);
		return bars;
	}

	void topsAttacksIn (Bars& bars, int fromBar, int toBar, double attacks)
	{
		for (int beat = fromBar * beatsPerBar; beat < toBar * beatsPerBar; ++beat)
			bars.onsetsPerBeat[topsStem][(size_t) beat] = attacks;
	}

	Shot shotOf (int stem, double beat, Shape shape, double bars)
	{
		Shot s { stem, beat, shape, bars, false };
		s.seed = 42;
		return s;
	}

	const Shot* at (const std::vector<Shot>& shots, int stem, double beat)
	{
		for (const auto& s : shots)
			if (s.stem == stem && s.beat == beat)
				return &s;
		return nullptr;
	}

	using N = a3t::NoteValue;
}

TEST (Percussion, TheHitsNoteValueIsTheRollLevelsOne)
{
	EXPECT_EQ (N::quarter, hitNoteValue (0));
	EXPECT_EQ (N::eighth, hitNoteValue (1));
	EXPECT_EQ (N::sixteenth, hitNoteValue (2));
	EXPECT_EQ (N::thirtySecond, hitNoteValue (3));
}

TEST (Percussion, TheHitLevelOfASpanIsItsBeatsLowerMedian)
{
	auto bars = grooveBars();
	topsAttacksIn (bars, 10, 11, 4.0);
	EXPECT_EQ (1, hitLevel (bars, 0.0, 16.0));
	EXPECT_EQ (2, hitLevel (bars, 40.0, 44.0));
	EXPECT_EQ (1, hitLevel (bars, 38.0, 42.0)) << "two 8th beats, two 16th beats: the lower middle";
}

TEST (Percussion, InTheGrooveTheTopsHoldStillTheOthersAreLeftAlone)
{
	const auto bars = grooveBars();
	const auto kept = holdTheGroove ({ shotOf (topsStem, 16.0, Shape::ping, 1.0), shotOf (2, 16.0, Shape::orbit, 4.0) }, bars, bpm);
	ASSERT_EQ (1u, kept.size());
	EXPECT_EQ (2, kept[0].stem) << "kick and backbeat snare share the stem: a groove bar keeps it still";
}

TEST (Percussion, AFillDenserThanTheGrooveMovesAtItsHitsNoteValueAndNoLonger)
{
	auto bars = grooveBars();
	topsAttacksIn (bars, 15, 16, 4.0);   // a bar of 16ths before bar 16
	const auto kept = holdTheGroove ({ shotOf (topsStem, 60.0, Shape::scat, 4.0) }, bars, bpm);
	ASSERT_EQ (1u, kept.size());
	EXPECT_EQ (60.0, kept[0].beat);
	EXPECT_EQ (1.0, kept[0].bars) << "cut to the fill: the groove after it holds still";
	EXPECT_EQ (std::optional { N::sixteenth }, kept[0].speed);
	EXPECT_EQ (Shape::scat, kept[0].shape);
}

TEST (Percussion, ALongDensePassageIsANewPatternNotAFill)
{
	auto bars = grooveBars();
	topsAttacksIn (bars, 16, 16 + fillMaxBars + 1, 4.0);
	EXPECT_TRUE (holdTheGroove ({ shotOf (topsStem, 64.0, Shape::scat, 1.0) }, bars, bpm).empty());
}

TEST (Percussion, AFluxSpikeOnAPhrasesLastBarIsAFill)
{
	auto bars = grooveBars();
	bars.flux[(size_t) fillPhraseBars - 1] = 3.0;   // bar 7: findFills' bar
	const auto kept = holdTheGroove ({ shotOf (topsStem, 28.0, Shape::ping, 1.0) }, bars, bpm);
	ASSERT_EQ (1u, kept.size());
	EXPECT_EQ (std::optional { N::eighth }, kept[0].speed) << "the fill's hits are the groove's 8ths";
}

TEST (Percussion, AHeardRollDeviatesWhereTheBarsRiseAcrossItAndCutsTheShot)
{
	auto bars = grooveBars();
	topsAttacksIn (bars, 21, 22, 2.9);   // 8ths, then 16ths -- not half as many again: no fill of its own
	const auto kept = holdTheGroove ({ shotOf (topsStem, 80.0, Shape::scat, 4.0) }, bars, bpm, { { 20, 22 } });
	ASSERT_EQ (1u, kept.size());
	EXPECT_EQ (2.0, kept[0].bars);
	EXPECT_EQ (std::optional { N::eighth }, kept[0].speed) << "four 8th beats, four 16th beats: the lower middle";
}

TEST (Percussion, AHeardRollTheBarsDoNotConfirmMovesNothing)
{
	// The analysis hears rolls in a steady hat pattern; the kick shares the stem, so the bars must agree.
	const auto bars = grooveBars();
	EXPECT_TRUE (holdTheGroove ({ shotOf (topsStem, 80.0, Shape::scat, 4.0) }, bars, bpm, { { 20, 22 } }).empty());
}

TEST (Percussion, AShotLeftWithLessThanABeatIsDropped)
{
	auto bars = grooveBars();
	topsAttacksIn (bars, 15, 16, 4.0);
	EXPECT_TRUE (holdTheGroove ({ shotOf (topsStem, 63.5, Shape::scat, 1.0) }, bars, bpm).empty());
}

TEST (Percussion, WithoutAttacksOnlyFillsAndHeardRollsMoveAndTheSpeedStays)
{
	auto bars = grooveBars();
	for (auto& perStem : bars.onsetsPerBeat)
		perStem.clear();
	bars.flux[(size_t) fillPhraseBars - 1] = 3.0;
	auto fill = shotOf (topsStem, 28.0, Shape::ping, 1.0);
	fill.speed = N::quarter;
	const auto kept = holdTheGroove ({ fill, shotOf (topsStem, 40.0, Shape::ping, 1.0), shotOf (topsStem, 80.0, Shape::scat, 1.0) },
									 bars, bpm, { { 20, 21 } });
	ASSERT_EQ (2u, kept.size());
	EXPECT_EQ (28.0, kept[0].beat);
	EXPECT_EQ (std::optional { N::quarter }, kept[0].speed);
	EXPECT_EQ (80.0, kept[1].beat) << "without attacks a heard roll is taken as heard";
}

TEST (Percussion, TheDeviationsAreTheFillsAndConfirmedRollsInOrder)
{
	auto bars = grooveBars();
	topsAttacksIn (bars, 30, 31, 8.0);
	topsAttacksIn (bars, 21, 22, 2.9);
	bars.flux[(size_t) fillPhraseBars - 1] = 3.0;
	const std::vector<std::pair<int, int>> expected { { 7, 8 }, { 20, 22 }, { 30, 31 } };
	EXPECT_EQ (expected, topsDeviations (bars, bpm, { { 20, 22 } }));
	EXPECT_EQ (nullptr, at (holdTheGroove ({ shotOf (topsStem, 100.0, Shape::scat, 1.0) }, bars, bpm), topsStem, 100.0));
}

// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Rules v4, step 3: the roll finder (.claude/notes/auto-3d-events-research.md, "Detection", first step, 2-6).
// A roll is the tops' attacks per beat rising stepwise (1/4, 1/8, 1/16, 1/32) into a landing: a return, a gap or
// the end of a build. Each stage gets a tops event at its own speed, and the roll ends home on the landing.
// Without a roll v4 places exactly what v3 places.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>

#include "EventRules/Constants.h"
#include "EventRules/Passages.h"
#include "EventRules/Rolls.h"
#include "EventRules/Rules.h"
#include "Sections.h"

namespace eventrules
{
	void PrintTo (const Shot& s, std::ostream* os);   // EventRulesRules.cpp
}

using namespace eventrules;

namespace
{
	constexpr double full = -15.0, softer = -22.0, silent = -90.0;
	constexpr int barsInTrack = 64;
	constexpr double bpm = 120.0;

	struct Track
	{
		std::vector<double> floor, tops, music, vocals;   // per bar, dB
		std::vector<double> topsAttacks;                  // per bar, the tops' attacks in each of its beats
	};

	std::vector<double> perBar (std::initializer_list<std::pair<double, int>> parts)
	{
		std::vector<double> result;
		for (const auto& [value, count] : parts)
			result.insert (result.end(), (size_t) count, value);
		return result;
	}

	// Per-beat levels as the bars' (so the gaps are looked for); silentFloorBeats: beats where the floor is out.
	Bars barsOf (const Track& t, const std::vector<int>& silentFloorBeats = {})
	{
		Bars bars;
		bars.level = { t.floor, t.tops, t.music, t.vocals };
		for (int s = 0; s < Bars::stems; ++s)
			for (const double v : bars.level[(size_t) s])
			{
				bars.bright[(size_t) s].push_back (v - 20.0);
				bars.beatLevel[(size_t) s].insert (bars.beatLevel[(size_t) s].end(), beatsPerBar, v);
			}
		for (const int beat : silentFloorBeats)
			bars.beatLevel[floorStem][(size_t) beat] = silent;
		bars.flux.assign (t.floor.size(), 1.0);
		for (auto& perStem : bars.onsetsPerBeat)
			perStem.assign (t.floor.size() * beatsPerBar, 0.0);
		for (size_t bar = 0; bar < t.topsAttacks.size(); ++bar)
			for (int beat = 0; beat < beatsPerBar; ++beat)
				bars.onsetsPerBeat[topsStem][bar * beatsPerBar + (size_t) beat] = t.topsAttacks[bar];
		return bars;
	}

	// A groove with 8th hats in the tops, a break of 16 bars (32-47) with the floor out and the music carrying it,
	// and the floor back on bar 48, the drop. `breakAttacks` are the tops' attacks per beat in the break's bars.
	Track breakIntoADrop (const std::vector<double>& breakAttacks, double hats = 2.0)
	{
		Track t;
		t.floor = perBar ({ { full, 32 }, { silent, 16 }, { full, 16 } });
		t.tops = perBar ({ { softer, barsInTrack } });
		t.music = perBar ({ { full, barsInTrack } });
		t.vocals = perBar ({ { silent, barsInTrack } });
		t.topsAttacks = perBar ({ { hats, 32 } });
		t.topsAttacks.insert (t.topsAttacks.end(), breakAttacks.begin(), breakAttacks.end());
		t.topsAttacks.resize (48, 0.0);
		const auto after = perBar ({ { hats, 16 } });
		t.topsAttacks.insert (t.topsAttacks.end(), after.begin(), after.end());
		return t;
	}

	// The classic snare build: quarters for 2 bars, 8ths for 2, 16ths for 2, 32nds for the last bar (41-47).
	std::vector<double> classicRoll()
	{
		return perBar ({ { 0, 9 }, { 1, 2 }, { 2, 2 }, { 4, 2 }, { 8, 1 } });
	}

	std::vector<Shot> rollShotsIn (const std::vector<Shot>& shots, double from, double to)
	{
		std::vector<Shot> result;
		for (const auto& s : shots)
			if (s.stem == topsStem && from <= s.beat && s.beat < to)
				result.push_back (s);
		return result;
	}

	using N = a3t::NoteValue;

	Shot stage (double beat, Shape shape, double bars, N speed, Height height = {})
	{
		Shot s { topsStem, beat, shape, bars, false };
		s.speed = speed;
		s.height = height;
		return s;
	}

	// A height wave of `depth`; unset rate: one across the shot.
	Height wave (float depth, std::optional<N> rate = std::nullopt)
	{
		Height h;
		h.depth = depth;
		h.rate = rate;
		return h;
	}
}

// --- the level of a beat and of a bar --------------------------------------------------------------

TEST (RollLevel, AttacksPerBeatAreTheNoteValueTheyPlay)
{
	EXPECT_EQ (0, rollLevel (0.0)) << "nothing reads as quarters or less";
	EXPECT_EQ (0, rollLevel (1.0)) << "1/4";
	EXPECT_EQ (1, rollLevel (2.0)) << "1/8";
	EXPECT_EQ (2, rollLevel (3.0)) << "round(log2 3) = 2";
	EXPECT_EQ (2, rollLevel (4.0)) << "1/16";
	EXPECT_EQ (3, rollLevel (8.0)) << "1/32";
	EXPECT_EQ (3, rollLevel (16.0)) << "clamped at 1/32";
}

TEST (RollLevel, ABarsLevelIsTheMedianOfItsFourBeats)
{
	Bars bars;
	bars.flux.assign (1, 1.0);
	for (auto& perStem : bars.onsetsPerBeat)
		perStem.assign (4, 0.0);
	bars.onsetsPerBeat[topsStem] = { 8, 8, 8, 0 };   // a roll's last bar, its last beat a cut
	EXPECT_EQ (3, barRollLevel (bars, 0));
	bars.onsetsPerBeat[topsStem] = { 4, 2, 4, 2 };   // of an even count, the lower middle: a slower read is harmless
	EXPECT_EQ (1, barRollLevel (bars, 0));
}

// --- finding a roll --------------------------------------------------------------------------------

TEST (FindRolls, TheClassicSnareBuildIntoADropIsOneRollOfFourStages)
{
	const auto bars = barsOf (breakIntoADrop (classicRoll()));
	const auto rolls = findRolls (bars, findAllPassages (bars), findGaps (bars), bpm);
	ASSERT_EQ (1u, rolls.size());
	EXPECT_EQ (41, rolls[0].start) << "the silent bars before it are no part of it";
	EXPECT_EQ (48, rolls[0].end);
	EXPECT_EQ (192.0, rolls[0].landingBeat) << "the drop's one";
	const std::vector<RollStage> stages { { 41 * 4, 43 * 4, 0 }, { 43 * 4, 45 * 4, 1 }, { 45 * 4, 47 * 4, 2 }, { 47 * 4, 48 * 4, 3 } };
	EXPECT_EQ (stages, rolls[0].stages);
}

TEST (FindRolls, SteadySixteenthHatsAreNoRoll)
{
	const auto bars = barsOf (breakIntoADrop (perBar ({ { 4, 16 } }), 4.0));
	EXPECT_TRUE (findRolls (bars, findAllPassages (bars), findGaps (bars), bpm).empty());
}

TEST (FindRolls, ARollInTheGrooveThatLeadsNowhereIsNoRoll)
{
	auto track = breakIntoADrop (perBar ({ { 2, 16 } }));
	for (int bar = 16; bar < 22; ++bar)   // 1/4, 1/4, 1/8, 1/8, 1/16, 1/32, then the groove's 8ths go on
		track.topsAttacks[(size_t) bar] = std::vector<double> { 1, 1, 2, 2, 4, 8 }[(size_t) (bar - 16)];
	const auto bars = barsOf (track);
	EXPECT_TRUE (findRolls (bars, findAllPassages (bars), findGaps (bars), bpm).empty());
}

TEST (FindRolls, OneStepOfOneLevelIsNoRoll)
{
	const auto bars = barsOf (breakIntoADrop (perBar ({ { 0, 12 }, { 2, 2 }, { 4, 2 } })));
	EXPECT_TRUE (findRolls (bars, findAllPassages (bars), findGaps (bars), bpm).empty()) << "8ths then 16ths: one step of one";
}

TEST (FindRolls, OneStepOfTwoLevelsIsARoll)
{
	const auto bars = barsOf (breakIntoADrop (perBar ({ { 0, 12 }, { 1, 2 }, { 4, 2 } })));
	const auto rolls = findRolls (bars, findAllPassages (bars), findGaps (bars), bpm);
	ASSERT_EQ (1u, rolls.size());
	EXPECT_EQ (44, rolls[0].start);
}

TEST (FindRolls, ARollMustRiseAboveTheGroovesHats)
{
	// 1/4, 1/8, 1/16 into the drop over a groove of 16th hats: it never gets above them.
	const auto bars = barsOf (breakIntoADrop (perBar ({ { 0, 10 }, { 1, 2 }, { 2, 2 }, { 4, 2 } }), 4.0));
	EXPECT_TRUE (findRolls (bars, findAllPassages (bars), findGaps (bars), bpm).empty());
}

TEST (FindRolls, ARollLongerThanSixteenBarsIsNone)
{
	// The tops play quarters through the whole break and on: a 17-bar plateau before the 8ths, 16ths, 32nds.
	auto track = breakIntoADrop (perBar ({ { 1, 13 }, { 2, 1 }, { 4, 1 }, { 8, 1 } }), 1.0);
	const auto bars = barsOf (track);
	EXPECT_TRUE (findRolls (bars, findAllPassages (bars), findGaps (bars), bpm).empty());
}

TEST (FindRolls, TwoLandingsOnOneRollGiveOneRoll)
{
	const auto bars = barsOf (breakIntoADrop (classicRoll()));
	auto found = findAllPassages (bars);
	found.push_back ({ Kind::build, 40, 48, noStem });   // a build ending where the return is
	sortByStart (found);
	EXPECT_EQ (1u, findRolls (bars, found, findGaps (bars), bpm).size());
}

TEST (FindRolls, AtMostEightBarsOfRollPerMinuteOfTrack)
{
	// Two breaks, each with a 7-bar roll into its drop; at 240 BPM the 64 bars last 64 s: 8.5 bars of roll.
	Track t;
	t.floor = perBar ({ { full, 12 }, { silent, 12 }, { full, 12 }, { silent, 12 }, { full, 16 } });
	t.tops = perBar ({ { softer, barsInTrack } });
	t.music = perBar ({ { full, barsInTrack } });
	t.vocals = perBar ({ { silent, barsInTrack } });
	t.topsAttacks = perBar ({ { 2, 12 }, { 0, 5 }, { 1, 2 }, { 2, 2 }, { 4, 2 }, { 8, 1 },
							  { 2, 12 }, { 0, 5 }, { 1, 2 }, { 2, 2 }, { 4, 2 }, { 8, 1 }, { 2, 16 } });
	const auto bars = barsOf (t);
	const auto rolls = findRolls (bars, findAllPassages (bars), findGaps (bars), 240.0);
	ASSERT_EQ (1u, rolls.size());
	EXPECT_EQ (17, rolls[0].start) << "the first one in time";
	EXPECT_EQ (2u, findRolls (bars, findAllPassages (bars), findGaps (bars), 120.0).size()) << "128 s hold 17 bars";
}

TEST (FindRolls, ARollIntoAGapEndsOnTheGapsFirstBeat)
{
	// No break: the floor plays on and drops out for the last two beats of bar 29 (beats 118, 119).
	Track t;
	t.floor = perBar ({ { full, barsInTrack } });
	t.tops = perBar ({ { softer, barsInTrack } });
	t.music = perBar ({ { full, barsInTrack } });
	t.vocals = perBar ({ { silent, barsInTrack } });
	t.topsAttacks = perBar ({ { 2, 24 }, { 1, 2 }, { 4, 2 }, { 8, 2 }, { 2, 34 } });
	const auto bars = barsOf (t, { 118, 119 });
	ASSERT_EQ ((std::vector<Gap> { { 118, 120 } }), findGaps (bars));
	const auto rolls = findRolls (bars, findAllPassages (bars), findGaps (bars), bpm);
	ASSERT_EQ (1u, rolls.size());
	EXPECT_EQ (24, rolls[0].start);
	EXPECT_EQ (118.0, rolls[0].landingBeat);
	const std::vector<RollStage> stages { { 96, 104, 0 }, { 104, 112, 2 }, { 112, 118, 3 } };
	EXPECT_EQ (stages, rolls[0].stages) << "the last stage cut at the gap: space is home when the music stops";
}

TEST (FindRolls, NoAttacksNoRolls)
{
	auto bars = barsOf (breakIntoADrop (classicRoll()));
	for (auto& perStem : bars.onsetsPerBeat)
		perStem.clear();
	EXPECT_TRUE (findRolls (bars, findAllPassages (bars), findGaps (bars), bpm).empty());
}

// --- the shots a roll gets ---------------------------------------------------------------------------

TEST (RollShots, EachStageMovesTheTopsAtItsOwnSpeedAndTheHeightRisesWithIt)
{
	Roll roll;
	roll.start = 41;
	roll.end = 48;
	roll.landingBeat = 192;
	roll.stages = { { 164, 172, 0 }, { 172, 180, 1 }, { 180, 188, 2 }, { 188, 192, 3 } };
	const std::vector<Shot> expected {
		stage (164, Shape::ping, 2, N::quarter),                    // 1/4: a CROSS, a place on every hit
		stage (172, Shape::scat, 2, N::eighth, wave (15)),    // 1/8
		stage (180, Shape::scat, 2, N::sixteenth, wave (30, N::oneBar)),    // 1/16
		stage (188, Shape::scat, 1, N::thirtySecond, wave (45, N::quarter)),    // 1/32: a hop on every hit, as each step (2026-12-21)
	};
	EXPECT_EQ (expected, rollShots (roll));
}

TEST (RollShots, AStageLongerThanAnEventSplitsIntoEventLengths)
{
	Roll roll;
	roll.stages = { { 96, 104, 0 }, { 104, 112, 2 }, { 112, 118, 3 } };
	const std::vector<Shot> expected {
		stage (96, Shape::ping, 2, N::quarter),
		stage (104, Shape::scat, 2, N::sixteenth, wave (30, N::oneBar)),
		stage (112, Shape::scat, 1, N::thirtySecond, wave (45, N::quarter)),
		stage (116, Shape::scat, 0.5, N::thirtySecond, wave (45, N::eighth)),   // 1.5 bars: 1 + 1/2
	};
	EXPECT_EQ (expected, rollShots (roll));
	roll.stages = { { 0, 12, 1 } };   // 3 bars: 2 + 1
	EXPECT_EQ ((std::vector<Shot> { stage (0, Shape::scat, 2, N::eighth, wave (15)), stage (8, Shape::scat, 1, N::eighth, wave (15)) }),
			   rollShots (roll));
}

TEST (RollShots, AStageUnderHalfABarJoinsTheNext)
{
	Roll roll;
	roll.stages = { { 0, 1, 0 }, { 1, 8, 1 } };
	EXPECT_EQ ((std::vector<Shot> { stage (0, Shape::scat, 2, N::eighth, wave (15)) }), rollShots (roll));
	roll.stages = { { 0, 8, 1 }, { 8, 9, 2 } };   // the last one joins the one before it, the leftover beat is home
	EXPECT_EQ ((std::vector<Shot> { stage (0, Shape::scat, 2, N::eighth, wave (15)) }), rollShots (roll));
}

// --- rules v4 with the roll finder ------------------------------------------------------------------

TEST (TheRulesV4Rolls, TheClassicBuildGetsItsStagesAndEndsOnTheDrop)
{
	const auto bars = barsOf (breakIntoADrop (classicRoll()));
	const auto shots = rulesV4 (barsInTrack * 4.0, bars, bpm);
	const std::vector<Shot> expected {
		stage (164, Shape::ping, 2, N::quarter),
		stage (172, Shape::scat, 2, N::eighth, wave (15)),
		stage (180, Shape::scat, 2, N::sixteenth, wave (30, N::oneBar)),
		stage (188, Shape::scat, 1, N::thirtySecond, wave (45, N::quarter)),
	};
	EXPECT_EQ (expected, rollShotsIn (shots, 41 * 4, 48 * 4 + 4)) << "nothing new on the drop's one";
}

TEST (TheRulesV4Rolls, TheOtherStemsMoveAsInV3)
{
	const auto bars = barsOf (breakIntoADrop (classicRoll()));
	std::vector<Shot> v3, v4;
	for (const auto& s : rulesV3 (barsInTrack * 4.0, bars, bpm))
		if (s.stem != topsStem)
			v3.push_back (s);
	for (const auto& s : rulesV4 (barsInTrack * 4.0, bars, bpm))
		if (s.stem != topsStem)
			v4.push_back (s);
	EXPECT_EQ (v3, v4);
}

TEST (TheRulesV4Rolls, WithoutARollV4IsV3)
{
	for (const auto& track : { breakIntoADrop (perBar ({ { 4, 16 } }), 4.0), breakIntoADrop (perBar ({ { 0, 16 } })) })
	{
		const auto bars = barsOf (track);
		EXPECT_EQ (rulesV3 (barsInTrack * 4.0, bars, bpm), rulesV4 (barsInTrack * 4.0, bars, bpm));
	}
}

TEST (TheRulesV4Rolls, V3WritesNoSpeedAndNoHeight)
{
	const auto bars = barsOf (breakIntoADrop (classicRoll()));
	for (const auto& s : rulesV3 (barsInTrack * 4.0, bars, bpm))
	{
		EXPECT_FALSE (s.speed.has_value());
		EXPECT_EQ (Height {}, s.height);
	}
}

// --- what the attack counter hears of a 32nd roll --------------------------------------------------------

namespace
{
	// The tops' attacks counted in each beat of a snare playing `perBeat` hits a beat at `tempo`, every hit as loud:
	// a noise burst decaying in `decay` seconds, as a snare. 44.1 kHz, one frame a beat from 0 s.
	std::vector<float> attacksOfARoll (double tempo, int perBeat, double decay, int beats = 8)
	{
		constexpr double rate = 44100.0;
		const double beat = 60.0 / tempo;
		std::vector<float> tops ((size_t) (rate * beat * (beats + 1)), 0.0f), quiet (tops.size(), 0.0f);
		std::uint32_t state = 1;
		for (int hit = 0; hit < beats * perBeat; ++hit)
		{
			const auto start = (size_t) std::lround (hit * beat / perBeat * rate);
			for (size_t i = 0; i < (size_t) (rate * 0.1) && start + i < tops.size(); ++i)
			{
				state = state * 1664525u + 1013904223u;
				const float noise = (float) ((double) (state >> 8) / (double) (1u << 24) * 2.0 - 1.0);
				tops[start + i] += 0.5f * (float) std::exp (-(double) i / rate / decay) * noise;
			}
		}
		sections::FeatureBuilder builder (rate, 0.0, beat);
		builder.add ({ quiet.data(), tops.data(), quiet.data(), quiet.data() }, (int) tops.size());
		std::vector<float> perFrame;
		for (const auto& frame : builder.finish().frames)
			perFrame.push_back (frame.onsets[topsStem]);
		return perFrame;
	}
}

// The note's edge case: a 32nd is 58 ms at 128 BPM and 43 ms at 174. Measured 2026-12-17: at 128 BPM the counter hears
// them (7 or 8 a beat, level 3); at 174 BPM it hears 4 or 5 (level 2), because a hit 43 ms after the last one does not
// rise twice above the slices before it. So a 1/32 stage reads as 1/16 at drum & bass tempo; the roll is then found
// one level slower, which is harmless (the note's "wrong roll speed"). This pins the counter as it is.
TEST (RollAttacks, ThirtySecondsReadAsThirtySecondsAt128BpmAndAsSixteenthsAt174)
{
	const auto levelsAt = [] (double tempo)
	{
		std::vector<int> levels;
		const auto counted = attacksOfARoll (tempo, 8, 0.01);
		for (size_t beat = 1; beat < 7 && beat < counted.size(); ++beat)
			levels.push_back (rollLevel (counted[beat]));
		return levels;
	};
	EXPECT_EQ (std::vector<int> (6, 3), levelsAt (128.0));
	EXPECT_EQ (std::vector<int> (6, 2), levelsAt (174.0));
}

// --- a roll where the analysis heard one (rules v5, 2026-12-21) ----------------------------------------

TEST (RollOver, TheGivenBarsBecomeStagesAtTheirOwnLevels)
{
	auto track = breakIntoADrop (classicRoll());
	const auto bars = barsOf (track);
	const auto roll = rollOver (bars, 41, 48);
	EXPECT_EQ (41, roll.start);
	EXPECT_EQ (48, roll.end);
	EXPECT_EQ (192.0, roll.landingBeat);
	const std::vector<RollStage> stages { { 164, 172, 0 }, { 172, 180, 1 }, { 180, 188, 2 }, { 188, 192, 3 } };
	EXPECT_EQ (stages, roll.stages);
}

TEST (RollOver, NoAttacksNoStages)
{
	auto bars = barsOf (breakIntoADrop (classicRoll()));
	for (auto& perStem : bars.onsetsPerBeat)
		perStem.clear();
	EXPECT_TRUE (rollOver (bars, 41, 48).stages.empty());
}

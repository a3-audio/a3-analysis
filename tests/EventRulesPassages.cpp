// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <algorithm>
#include <optional>
#include <ostream>
#include <set>
#include <utility>

#include "EventRules/Constants.h"
#include "EventRules/Numeric.h"
#include "EventRules/Passages.h"

// a3-stemdeck/tools/tests/test_passages.py, one test for each, same class and test names in
// CamelCase. PhraseOffset's three are not here: phrase_offset has no user (plan 14, D7).

namespace eventrules
{
	void PrintTo (const Passage& p, std::ostream* os)
	{
		*os << "(" << kindName (p.kind) << ", " << p.start << ", " << p.end << ", " << p.stem << ")";
	}

	void PrintTo (const Gap& g, std::ostream* os)
	{
		*os << "Gap(" << g.start << ", " << g.end << ")";
	}
}

namespace
{
	using namespace eventrules;
	using Levels = std::vector<double>;
	using Stems = std::array<Levels, Bars::stems>;

	constexpr double full = -15.0;     // a stem playing
	constexpr double quiet = -40.0;    // a stem far below its usual level, still above the floor
	constexpr double silent = -90.0;

	Levels stretch (std::initializer_list<std::pair<double, int>> parts)
	{
		Levels result;
		for (const auto& [value, count] : parts)
			result.insert (result.end(), (size_t) count, value);
		return result;
	}

	Levels concat (Levels a, const Levels& b)
	{
		a.insert (a.end(), b.begin(), b.end());
		return a;
	}

	Levels shifted (const Levels& levels, double db)
	{
		Levels result;
		for (const double v : levels)
			result.push_back (v + db);
		return result;
	}

	// Brightness follows the level 20 dB lower unless given; flux is flat unless given.
	Bars barsFrom (const Stems& levels, std::optional<Stems> bright = {}, std::optional<Levels> flux = {})
	{
		Bars bars;
		bars.level = levels;
		if (! bright)
		{
			bright.emplace();
			for (int s = 0; s < Bars::stems; ++s)
				(*bright)[(size_t) s] = shifted (levels[(size_t) s], -20.0);
		}
		bars.bright = *bright;
		bars.flux = flux ? *flux : Levels (levels[0].size(), 1.0);
		return bars;
	}

	Stems four (const Levels& levels) { return { levels, levels, levels, levels }; }

	std::vector<Passage> kinds (const std::vector<Passage>& found, Kind kind)
	{
		std::vector<Passage> result;
		std::copy_if (found.begin(), found.end(), std::back_inserter (result), [kind] (const Passage& p) { return p.kind == kind; });
		return result;
	}

	using Found = std::vector<Passage>;
	Passage pass (Kind kind, int start, int end, int stem = noStem) { return { kind, start, end, stem }; }
}

// --- Solo --------------------------------------------------------------------------------------

TEST (Solo, AVocalAloneOverABreakIsASoloOfTheVocal)
{
	const auto drums = stretch ({ { full, 8 }, { silent, 8 }, { full, 8 } });
	const auto vocal = stretch ({ { full, 24 } });
	const auto other = stretch ({ { full, 8 }, { silent, 8 }, { full, 8 } });
	const auto found = findPassages (barsFrom ({ drums, drums, other, vocal }));
	EXPECT_EQ (Found { pass (Kind::solo, 8, 16, 3) }, kinds (found, Kind::solo));
}

TEST (Solo, ThreeBarsAloneAreNotASolo)
{
	const auto drums = stretch ({ { full, 8 }, { silent, 3 }, { full, 8 } });
	const auto vocal = stretch ({ { full, 19 } });
	EXPECT_EQ (Found {}, kinds (findPassages (barsFrom ({ drums, drums, drums, vocal })), Kind::solo));
}

TEST (Solo, TheTopsAloneOverABreakIsASoloOfTheTops)
{
	const auto floor = stretch ({ { full, 8 }, { silent, 8 }, { full, 8 } });
	const auto tops = stretch ({ { full, 24 } });
	EXPECT_EQ (Found { pass (Kind::solo, 8, 16, 1) }, kinds (findPassages (barsFrom ({ floor, tops, floor, floor })), Kind::solo));
}

TEST (Solo, NoSoloWhileTheFloorPlays)
{
	const auto drums = stretch ({ { full, 16 } });
	const auto vocal = stretch ({ { full + 10, 16 } });
	const auto none = stretch ({ { silent, 16 } });
	EXPECT_EQ (Found {}, kinds (findPassages (barsFrom ({ drums, none, none, vocal })), Kind::solo));
}

TEST (Solo, TwoUpperStemsSharingTheBreakIsNoSolo)
{
	const auto drums = stretch ({ { full, 8 }, { silent, 8 }, { full, 8 } });
	const auto upper = stretch ({ { full, 24 } });
	const auto found = findPassages (barsFrom ({ drums, drums, upper, upper }));
	EXPECT_EQ (Found {}, kinds (found, Kind::solo));
	EXPECT_EQ (Found { pass (Kind::brk, 8, 16) }, kinds (found, Kind::brk));
}

// --- Break -------------------------------------------------------------------------------------

TEST (Break, DrumsAndBassFarDownForFourBarsIsABreak)
{
	const auto low = stretch ({ { full, 8 }, { quiet, 4 }, { full, 8 } });
	const auto upper = stretch ({ { full, 20 } });
	EXPECT_EQ (Found { pass (Kind::brk, 8, 12) }, kinds (findPassages (barsFrom ({ low, low, upper, upper })), Kind::brk));
}

TEST (Break, TheFloorOutIsABreakWhileTheTopsPlayOn)
{
	const auto floor = stretch ({ { full, 8 }, { silent, 8 }, { full, 8 } });
	const auto movers = stretch ({ { full, 24 } });
	EXPECT_EQ (Found { pass (Kind::brk, 8, 16) }, kinds (findPassages (barsFrom ({ floor, movers, movers, movers })), Kind::brk));
}

TEST (Break, TheFloorPlayingIsNoBreakWhenTheMoversDrop)
{
	const auto floor = stretch ({ { full, 24 } });
	const auto movers = stretch ({ { full, 8 }, { silent, 8 }, { full, 8 } });
	EXPECT_EQ (Found {}, kinds (findPassages (barsFrom ({ floor, movers, movers, movers })), Kind::brk));
}

TEST (Break, AShortDipIsNoBreak)
{
	const auto low = stretch ({ { full, 8 }, { silent, 3 }, { full, 8 } });
	const auto upper = stretch ({ { full, 19 } });
	EXPECT_EQ (Found {}, kinds (findPassages (barsFrom ({ low, low, upper, upper })), Kind::brk));
}

// --- Return ------------------------------------------------------------------------------------

TEST (Return, TheDrumsComingBackAfterABreakIsAReturnOnThatBar)
{
	const auto low = stretch ({ { full, 8 }, { silent, 8 }, { full, 8 } });
	const auto upper = stretch ({ { full, 24 } });
	EXPECT_EQ (Found { pass (Kind::ret, 16, 17, 0) }, kinds (findPassages (barsFrom ({ low, low, upper, upper })), Kind::ret));
}

TEST (Return, NoReturnWithoutABreak)
{
	EXPECT_EQ (Found {}, kinds (findPassages (barsFrom (four (stretch ({ { full, 24 } })))), Kind::ret));
}

TEST (Return, ABreakRunningToTheEndHasNoReturn)
{
	const auto low = stretch ({ { full, 8 }, { silent, 8 } });
	const auto upper = stretch ({ { full, 16 } });
	EXPECT_EQ (Found {}, kinds (findPassages (barsFrom ({ low, low, upper, upper })), Kind::ret));
}

// --- Build -------------------------------------------------------------------------------------

namespace
{
	// Drums out for 4 bars, then `steps` bars of the other stem rising, then the drums return.
	Found rising (int steps, double stepDb = 2.0, double brightStepDb = 2.0)
	{
		const auto drums = stretch ({ { full, 4 }, { silent, 4 + steps }, { full, 4 } });
		auto other = stretch ({ { full - 12, 8 } });
		auto otherBright = stretch ({ { full - 32, 8 } });
		for (int i = 0; i < steps; ++i)
		{
			other.push_back (full - 12 + stepDb * (i + 1));
			otherBright.push_back (full - 32 + brightStepDb * (i + 1));
		}
		other = concat (other, stretch ({ { full, 4 } }));
		otherBright = concat (otherBright, stretch ({ { full - 20, 4 } }));
		const auto vocal = stretch ({ { full - 12, 8 + steps + 4 } });
		const Stems levels { drums, drums, other, vocal };
		Stems bright;
		for (int s = 0; s < Bars::stems; ++s)
			bright[(size_t) s] = shifted (levels[(size_t) s], -20.0);
		bright[2] = otherBright;
		return findPassages (barsFrom (levels, bright));
	}
}

TEST (Build, EnergyAndBrightnessRisingOverSixBarsIsABuildOfTheRisingStem)
{
	const auto builds = kinds (rising (6), Kind::build);
	ASSERT_EQ (1u, builds.size());
	const auto& build = builds[0];
	EXPECT_EQ (2, build.stem);
	EXPECT_EQ (14, build.end);                 // it ends where the drums return
	EXPECT_GE (build.end - build.start, 4);
	EXPECT_LE (build.start, 8);
}

TEST (Build, ARiserUnderASteadyLouderVocalIsABuildFromItsFirstBar)
{
	const auto low = stretch ({ { full, 4 }, { silent, 12 }, { full, 4 } });
	auto riser = stretch ({ { silent, 8 } });
	for (int i = 0; i < 8; ++i)
		riser.push_back (-38.0 + 4.0 * i);
	riser = concat (riser, stretch ({ { full, 4 } }));
	const auto vocal = stretch ({ { full, 20 } });
	const Stems bright { shifted (low, -20.0), shifted (low, -20.0), shifted (riser, -3.0), stretch ({ { -60.0, 20 } }) };
	EXPECT_EQ (Found { pass (Kind::build, 8, 16, 2) }, kinds (findPassages (barsFrom ({ low, low, riser, vocal }, bright)), Kind::build));
}

TEST (Build, ARiseOfThreeBarsIsNoBuild)
{
	EXPECT_EQ (Found {}, kinds (rising (3, 4.0, 4.0), Kind::build));
}

TEST (Build, LouderButNotBrighterIsNoBuild)
{
	EXPECT_EQ (Found {}, kinds (rising (6, 2.0, 0.0), Kind::build));
}

TEST (Build, ASteadyTrackHasNoBuild)
{
	EXPECT_EQ (Found {}, kinds (findPassages (barsFrom (four (stretch ({ { full, 32 } })))), Kind::build));
}

// --- Fill --------------------------------------------------------------------------------------

namespace
{
	Found withSpike (int bar, double value)
	{
		Levels flux (24, 1.0);
		flux[(size_t) bar] = value;
		return findPassages (barsFrom (four (stretch ({ { full, 24 } })), {}, flux));
	}
}

TEST (Fill, AnOnsetSpikeInTheLastBarOfAPhraseIsAFill)
{
	EXPECT_EQ (Found { pass (Kind::fill, 15, 16) }, kinds (withSpike (15, 3.0), Kind::fill));
}

TEST (Fill, ASpikeInsideAPhraseIsNoFill)
{
	EXPECT_EQ (Found {}, kinds (withSpike (12, 3.0), Kind::fill));
}

TEST (Fill, ASmallRiseIsNoFill)
{
	EXPECT_EQ (Found {}, kinds (withSpike (15, 1.2), Kind::fill));
}

// --- HighsOnly: the floor stem with its low end gone, hats and top percussion alone ------------

namespace
{
	constexpr double hats = -30.0, hatsBright = -32.0;   // most of the stem's energy above 4 kHz
	constexpr double kick = full, kickBright = -35.0;    // full band: almost nothing up there

	// Floor full for 8 bars, then `floorBars` ('h' hats, 'k' kick), then full for 8.
	Found highsTrack (const std::string& floorBars)
	{
		auto level = stretch ({ { kick, 8 } });
		auto bright = stretch ({ { kickBright, 8 } });
		for (const char c : floorBars)
		{
			level.push_back (c == 'h' ? hats : kick);
			bright.push_back (c == 'h' ? hatsBright : kickBright);
		}
		level = concat (level, stretch ({ { kick, 8 } }));
		bright = concat (bright, stretch ({ { kickBright, 8 } }));
		const auto movers = stretch ({ { full, (int) level.size() } });
		const auto moversBright = shifted (movers, -20.0);
		return findPassages (barsFrom ({ level, movers, movers, movers }, Stems { bright, moversBright, moversBright, moversBright }));
	}
}

TEST (HighsOnly, FourBarsOfFloorHighsInABreakAreAHighsOnlyPassage)
{
	EXPECT_EQ (Found { pass (Kind::highs, 8, 12, 0) }, kinds (highsTrack ("hhhh"), Kind::highs));
}

TEST (HighsOnly, ThreeBarsAreNot)
{
	EXPECT_EQ (Found {}, kinds (highsTrack ("hhh"), Kind::highs));
}

TEST (HighsOnly, AKickBarEndsTheStretch)
{
	EXPECT_EQ (Found { pass (Kind::highs, 8, 12, 0) }, kinds (highsTrack ("hhhhkhhh"), Kind::highs));
}

TEST (HighsOnly, AFullBandFloorIsNeverHighsOnly)
{
	EXPECT_EQ (Found {}, kinds (highsTrack ("kkkkkkkk"), Kind::highs));
}

TEST (HighsOnly, TheFloorSHatsAloneAreNoSolo)
{
	const auto floor = stretch ({ { kick, 8 }, { hats, 8 }, { kick, 8 } });
	const auto bright = stretch ({ { kickBright, 8 }, { hatsBright, 8 }, { kickBright, 8 } });
	const auto none = stretch ({ { silent, 8 }, { silent, 8 }, { full, 8 } });
	const auto noneBright = shifted (none, -20.0);
	const auto found = findPassages (barsFrom ({ floor, none, none, none }, Stems { bright, noneBright, noneBright, noneBright }));
	EXPECT_EQ (Found {}, kinds (found, Kind::solo));
	EXPECT_EQ (Found { pass (Kind::highs, 8, 16, 0) }, kinds (found, Kind::highs));
}

// --- HatsInTheTops: the floor out and the tops playing on, however quietly ---------------------

namespace
{
	Found hatsFound (const Levels& floor, const Levels& tops)
	{
		const Levels music (floor.size(), -22.0);    // the music as in a141 Aloka - Enigma's intro
		return kinds (findAllPassages (barsFrom ({ floor, tops, music, Levels (floor.size(), silent) })), Kind::hats);
	}

	Levels repeated (const Levels& part, int times)
	{
		Levels result;
		for (int i = 0; i < times; ++i)
			result = concat (result, part);
		return result;
	}
}

TEST (HatsInTheTops, TheFloorOutAndTheTopsOnForEightBarsOrMoreAreHatsAlone)
{
	const auto floor = stretch ({ { silent, 15 }, { full, 17 } });
	const auto tops = repeated (stretch ({ { -31.0, 2 }, { -50.0, 2 } }), 8);   // quiet bars count: hats are quiet
	EXPECT_EQ (Found { pass (Kind::hats, 0, 15, 1) }, hatsFound (floor, tops));
}

TEST (HatsInTheTops, SevenBarsAreNot)
{
	EXPECT_EQ (Found {}, hatsFound (stretch ({ { full, 8 }, { silent, 7 }, { full, 17 } }), stretch ({ { -31.0, 32 } })));
}

TEST (HatsInTheTops, TheFloorPlayingIsNeverHatsAlone)
{
	EXPECT_EQ (Found {}, hatsFound (stretch ({ { full, 32 } }), stretch ({ { -31.0, 32 } })));
}

TEST (HatsInTheTops, WithoutTheTopsABreakIsNoHatsPassage)
{
	const auto floor = stretch ({ { full, 8 }, { silent, 16 }, { full, 8 } });
	EXPECT_EQ (Found {}, hatsFound (floor, floor));
}

TEST (HatsInTheTops, V2SPassagesHaveNoHats)
{
	const auto bars = barsFrom ({ stretch ({ { silent, 15 }, { full, 17 } }), stretch ({ { -31.0, 32 } }), stretch ({ { full, 32 } }),
								  stretch ({ { silent, 32 } }) });
	EXPECT_EQ (Found {}, kinds (findPassages (bars), Kind::hats));
}

// --- Nothing -----------------------------------------------------------------------------------

TEST (Nothing, ASteadyFullMixHasNoPassage)
{
	EXPECT_EQ (Found {}, findPassages (barsFrom (four (stretch ({ { full, 64 } })))));
}

TEST (Nothing, ASilentTrackHasNoPassageButItsBreaks)
{
	const auto found = findPassages (barsFrom (four (stretch ({ { silent, 32 } }))));
	std::set<Kind> foundKinds;
	for (const auto& p : found)
		foundKinds.insert (p.kind);
	EXPECT_EQ (std::set<Kind> { Kind::brk }, foundKinds);
}

TEST (Nothing, AnEmptyTrackHasNoPassage)
{
	EXPECT_EQ (Found {}, findPassages (Bars {}));
}

// --- Groove: the floor playing, between the breaks ---------------------------------------------

TEST (Groove, TheStretchesBetweenBreaksAreGrooves)
{
	const auto floor = stretch ({ { full, 16 }, { silent, 8 }, { full, 16 } });
	const auto movers = stretch ({ { full, 40 } });
	EXPECT_EQ ((Found { pass (Kind::groove, 0, 16), pass (Kind::groove, 24, 40) }),
			   kinds (findAllPassages (barsFrom ({ floor, movers, movers, movers })), Kind::groove));
}

TEST (Groove, ADropoutOfABarDoesNotSplitTheGroove)
{
	const auto floor = stretch ({ { full, 15 }, { silent, 1 }, { full, 16 } });
	const auto movers = stretch ({ { full, 32 } });
	EXPECT_EQ (Found { pass (Kind::groove, 0, 32) }, kinds (findAllPassages (barsFrom ({ floor, movers, movers, movers })), Kind::groove));
}

TEST (Groove, AShortStretchOfFloorIsNoGroove)
{
	const auto floor = stretch ({ { silent, 8 }, { full, minGrooveBars - 1 }, { silent, 8 } });
	const auto movers = stretch ({ { full, (int) floor.size() } });
	EXPECT_EQ (Found {}, kinds (findAllPassages (barsFrom ({ floor, movers, movers, movers })), Kind::groove));
}

TEST (Groove, V2SPassagesHaveNoGrooves)
{
	EXPECT_EQ (Found {}, findPassages (barsFrom (four (stretch ({ { full, 64 } })))));
}

// --- Dropout: the floor out for one to three bars inside a groove ------------------------------

namespace
{
	Found dropoutsOf (const Levels& floor)
	{
		const auto movers = stretch ({ { full, (int) floor.size() } });
		return kinds (findAllPassages (barsFrom ({ floor, movers, movers, movers })), Kind::dropout);
	}
}

TEST (Dropout, OneBarWithoutTheFloorIsADropout)
{
	EXPECT_EQ (Found { pass (Kind::dropout, 15, 16) }, dropoutsOf (stretch ({ { full, 15 }, { silent, 1 }, { full, 16 } })));
}

TEST (Dropout, ThreeBarsAreADropoutFourABreak)
{
	EXPECT_EQ (Found { pass (Kind::dropout, 13, 16) }, dropoutsOf (stretch ({ { full, 13 }, { silent, 3 }, { full, 16 } })));
	EXPECT_EQ (Found {}, dropoutsOf (stretch ({ { full, 12 }, { silent, 4 }, { full, 16 } })));
}

TEST (Dropout, TheQuietStartOfATrackIsNoDropout)
{
	EXPECT_EQ (Found {}, dropoutsOf (stretch ({ { silent, 2 }, { full, 30 } })));
}

// --- Entry: a mover coming in after a rest; the passage runs while it stays ---------------------

namespace
{
	Found entriesOf (const Levels& vocal)
	{
		const auto all = stretch ({ { full, (int) vocal.size() } });
		return kinds (findAllPassages (barsFrom ({ all, all, all, vocal })), Kind::entry);
	}
}

TEST (Entry, AVocalComingInIsAnEntryLastingWhileItSings)
{
	const auto vocal = stretch ({ { silent, 8 }, { full, 12 }, { silent, 4 }, { full, 16 } });
	EXPECT_EQ ((Found { pass (Kind::entry, 8, 20, 3), pass (Kind::entry, 24, 40, 3) }), entriesOf (vocal));
}

TEST (Entry, ASingleBarIsNoEntry)
{
	EXPECT_EQ (Found {}, entriesOf (stretch ({ { silent, 8 }, { full, 1 }, { silent, 23 } })));
}

TEST (Entry, AOneBarGapIsNoNewEntry)
{
	EXPECT_EQ (Found { pass (Kind::entry, 8, 32, 3) }, entriesOf (stretch ({ { silent, 8 }, { full, 8 }, { silent, 1 }, { full, 15 } })));
}

TEST (Entry, AStemPlayingFromTheStartNeverEnters)
{
	EXPECT_EQ (Found {}, entriesOf (stretch ({ { full, 32 } })));
}

TEST (Entry, EveryMoverCanEnterTheFloorDoesNot)
{
	const auto late = stretch ({ { silent, 8 }, { full, 24 } });
	std::set<int> stems;
	for (const auto& p : kinds (findAllPassages (barsFrom (four (late))), Kind::entry))
		stems.insert (p.stem);
	EXPECT_EQ ((std::set<int> { 1, 2, 3 }), stems);
}

// --- Gap: the floor out for one to four beats, with the floor playing on both sides -------------

namespace
{
	// Per-beat levels: the floor's from floorBeats, each mover's from moverBeats or full; the
	// per-bar numbers follow by power.
	Bars barsWithBeats (const Levels& floorBeats, std::optional<std::array<Levels, 3>> moverBeats = {})
	{
		const auto count = floorBeats.size();
		const auto movers = moverBeats ? *moverBeats : std::array<Levels, 3> { Levels (count, full), Levels (count, full), Levels (count, full) };
		const Stems beatLevel { floorBeats, movers[0], movers[1], movers[2] };
		Stems level;
		for (int s = 0; s < Bars::stems; ++s)
			for (size_t b = 0; b < count; b += 4)
			{
				std::vector<double> powers;
				for (size_t i = b; i < std::min (count, b + 4); ++i)
					powers.push_back (power (beatLevel[(size_t) s][i]));
				level[(size_t) s].push_back (toDb (neumaierSum (powers) / 4));   // the Python's sum(): compensated
			}
		auto bars = barsFrom (level);
		bars.beatLevel = beatLevel;
		return bars;
	}

	Levels floorWithQuietBeats (const std::set<int>& quietBeats, int beats = 128)
	{
		Levels result;
		for (int b = 0; b < beats; ++b)
			result.push_back (quietBeats.count (b) ? silent : full);
		return result;
	}

	std::set<int> range (int start, int end)
	{
		std::set<int> result;
		for (int b = start; b < end; ++b)
			result.insert (b);
		return result;
	}
}

TEST (Gap, OneToFourBeatsOfFloorOutAreAGap)
{
	for (int length = 1; length <= 4; ++length)
		EXPECT_EQ ((std::vector<Gap> { { 41, 41 + length } }), findGaps (barsWithBeats (floorWithQuietBeats (range (41, 41 + length)))))
			<< length;
}

TEST (Gap, FiveBeatsAreNoGap)
{
	EXPECT_EQ (std::vector<Gap> {}, findGaps (barsWithBeats (floorWithQuietBeats (range (41, 46)))));
}

TEST (Gap, TheFloorAtItsUsualLevelHasNoGap)
{
	EXPECT_EQ (std::vector<Gap> {}, findGaps (barsWithBeats (Levels (128, full))));
}

TEST (Gap, ADipNotFarEnoughUnderTheUsualLevelIsNoGap)
{
	Levels floor (128, full);
	floor[41] = full - gapBelowReferenceDb + 2;
	EXPECT_EQ (std::vector<Gap> {}, findGaps (barsWithBeats (floor)));
}

TEST (Gap, ABeat13DBDownIsASofterBeatNotAGap)
{
	Levels floor (128, full);
	floor[41] = full - 13.0;
	EXPECT_EQ (std::vector<Gap> {}, findGaps (barsWithBeats (floor)));
}

TEST (Gap, TheQuietStartAndEndOfATrackAreNoGaps)
{
	EXPECT_EQ (std::vector<Gap> {}, findGaps (barsWithBeats (floorWithQuietBeats ({ 0, 1, 126, 127 }))));
}

TEST (Gap, AGapRepeatingEveryFourBarsIsTheGrooveSPattern)
{
	auto quietBeats = std::set<int> { 75, 76 };
	for (int b = 6; b < 128; b += 16)
		quietBeats.insert (b);
	EXPECT_EQ ((std::vector<Gap> { { 75, 77 } }), findGaps (barsWithBeats (floorWithQuietBeats (quietBeats))));
}

TEST (Gap, ADeeperDipInsideABreakIsNoGap)
{
	auto floor = concat (concat (Levels (32, full), Levels (32, full - 13.5)), Levels (64, full));   // bars 8-15: a break
	floor[41] = silent;
	EXPECT_EQ (std::vector<Gap> {}, findGaps (barsWithBeats (floor)));
}

TEST (Gap, NoBeatLevelsNoGaps)
{
	EXPECT_EQ (std::vector<Gap> {}, findGaps (barsFrom (four (stretch ({ { full, 32 } })))));
}

TEST (Gap, WhoSoundsInAGap)
{
	Levels gapped;
	for (int b = 0; b < 128; ++b)
		gapped.push_back (b >= 40 && b < 44 ? silent : full);
	const auto bars = barsWithBeats (floorWithQuietBeats (range (41, 43)),
									 std::array<Levels, 3> { Levels (128, full), gapped, Levels (128, -50.0) });
	EXPECT_TRUE (audibleDuring (bars, 1, 41, 43));
	EXPECT_FALSE (audibleDuring (bars, 2, 41, 43));    // silent there
	EXPECT_FALSE (audibleDuring (bars, 3, 41, 43));    // under the bleed floor
}

// --- Sounds: is there anything to move, audible or the tops' quiet hats -------------------------

TEST (Sounds, AnAudibleStemSounds)
{
	const auto bars = barsFrom ({ Levels { silent }, Levels { full }, Levels { -50.0 }, Levels { -40.0 } });
	EXPECT_TRUE (sounds (bars, 1, 0));
	EXPECT_TRUE (sounds (bars, 3, 0));
}

TEST (Sounds, QuietHatsInTheTopsSoundAQuietVocalDoesNot)
{
	const auto bars = barsFrom ({ Levels { silent }, Levels { -50.0 }, Levels { -22.0 }, Levels { -50.0 } });
	EXPECT_TRUE (sounds (bars, 1, 0));
	EXPECT_FALSE (sounds (bars, 3, 0));
}

TEST (Sounds, MaskedHatsDoNotSound)
{
	EXPECT_FALSE (sounds (barsFrom ({ Levels { -5.0 }, Levels { -50.0 }, Levels { full }, Levels { full } }), 1, 0));
}

TEST (Sounds, PerBeatTheSame)
{
	const auto bars = barsWithBeats (Levels (8, silent),
									 std::array<Levels, 3> { concat (Levels (4, full), Levels (4, silent)), Levels (8, -22.0), Levels (8, -50.0) });
	EXPECT_TRUE (soundsOnBeat (bars, 1, 3));
	EXPECT_FALSE (soundsOnBeat (bars, 1, 4));
	EXPECT_FALSE (soundsOnBeat (bars, 3, 0));
}

// --- Audible -----------------------------------------------------------------------------------

TEST (Audible, AStemUnderTheFloorOrMaskedIsNotAudible)
{
	const auto bars = barsFrom ({ Levels { -5.0 }, Levels { full }, Levels { -50.0 }, Levels { -36.0 } });
	EXPECT_TRUE (audible (bars, 0, 0));
	EXPECT_FALSE (audible (bars, 2, 0));   // under the floor
	EXPECT_FALSE (audible (bars, 3, 0));   // 31 dB under the loudest
}

// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Rules v5 (2026-12-21): where the hits and the phrases land. The rules stay free of the players' headers, so the
// azimuth of a shot's hit is handed in; here a fake that reads it from the seed.
#include <gtest/gtest.h>

#include <cmath>

#include "EventRules/Constants.h"
#include "EventRules/Directions.h"
#include "EventRules/RuleConstants.h"

namespace eventrules
{
	void PrintTo (const Shot& s, std::ostream* os);   // EventRulesRules.cpp
}

using namespace eventrules;

namespace
{
	// The fake player: a CROSS or SCAT starts at (seed % 360) degrees from home and turns a right angle on every beat's
	// hit, an ORBIT turns half a lap to 180.
	double fakeAzimuth (const Shot& s, double t)
	{
		if (s.shape == Shape::orbit)
			return 180.0 * t / (s.bars * beatsPerBar);
		return (double) (s.seed % 360) + 90.0 * std::floor (t);
	}

	Shot shotOf (int stem, double beat, Shape shape, double bars, std::uint64_t seed)
	{
		Shot s { stem, beat, shape, bars, false };
		s.seed = seed;
		return s;
	}

	double apart (double a, double b)
	{
		return std::abs (std::remainder (a - b, 360.0));
	}
}

TEST (Directions, AReseedIsAnotherSeedEveryAttemptAndTheSameEveryRun)
{
	EXPECT_EQ (77u, reseed (77, 0));
	EXPECT_NE (reseed (77, 1), reseed (77, 2));
	EXPECT_EQ (reseed (77, 5), reseed (77, 5));
	EXPECT_NE (0u, reseed (77, 3));
}

TEST (Directions, SectorsAreCentredOnHome)
{
	EXPECT_EQ (0, sectorOf (0.0));
	EXPECT_EQ (0, sectorOf (-44.0));
	EXPECT_EQ (1, sectorOf (90.0));
	EXPECT_EQ (2, sectorOf (180.0));
	EXPECT_EQ (2, sectorOf (-180.0));
	EXPECT_EQ (3, sectorOf (-90.0));
}

TEST (Directions, ATopsHitChainNeverStartsWhereTheLastHitWasNorAtHome)
{
	// The first shot's last hit (before its home beat) is at 100 + 180 = 280; the second would start there: it is
	// reseeded away from it, and from home.
	std::vector<Shot> shots { shotOf (topsStem, 0, Shape::scat, 1, 100), shotOf (topsStem, 4, Shape::scat, 1, 280 + 360) };
	turnEachHit (shots, fakeAzimuth);
	EXPECT_EQ (100u, shots[0].seed) << "100 is clear of home: kept";
	EXPECT_GE (apart (fakeAzimuth (shots[1], 0), fakeAzimuth (shots[0], 3.0 - 1e-6)), hitClearanceDegrees);
	EXPECT_GE (apart (fakeAzimuth (shots[1], 0), 0.0), hitClearanceDegrees);
}

TEST (Directions, ATopsShotStartingAtHomeIsReseeded)
{
	std::vector<Shot> shots { shotOf (topsStem, 0, Shape::scat, 1, 360 + 10) };
	turnEachHit (shots, fakeAzimuth);
	EXPECT_GE (apart (fakeAzimuth (shots[0], 0), 0.0), hitClearanceDegrees);
}

TEST (Directions, OtherStemsHitsAreNotTouched)
{
	std::vector<Shot> shots { shotOf (2, 0, Shape::scat, 1, 10) };
	turnEachHit (shots, fakeAzimuth);
	EXPECT_EQ (10u, shots[0].seed);
}

TEST (Directions, EachPhraseStartsInAnotherSectorThanTheOneBefore)
{
	std::vector<Shot> shots { shotOf (vocalsStem, 0, Shape::ping, 1, 100), shotOf (vocalsStem, 8, Shape::ping, 1, 110),
							  shotOf (vocalsStem, 16, Shape::ping, 1, 120) };
	movePhrasesAround (shots, fakeAzimuth);
	EXPECT_EQ (100u, shots[0].seed);
	EXPECT_NE (sectorOf (fakeAzimuth (shots[0], 0)), sectorOf (fakeAzimuth (shots[1], 0)));
	EXPECT_NE (sectorOf (fakeAzimuth (shots[1], 0)), sectorOf (fakeAzimuth (shots[2], 0)));
}

TEST (Directions, APhraseAfterARunStartsWhereTheRunEnded)
{
	Shot run = shotOf (musicStem, 6, Shape::orbit, 0.5, 1);   // the fake orbit ends at 180: the back
	std::vector<Shot> shots { shotOf (musicStem, 0, Shape::ping, 1, 100), run, shotOf (musicStem, 10, Shape::ping, 1, 90) };
	movePhrasesAround (shots, fakeAzimuth);
	EXPECT_EQ (2, sectorOf (fakeAzimuth (shots[2], 0)));
}

TEST (Directions, TheSameShotsGetTheSameSeeds)
{
	std::vector<Shot> a { shotOf (topsStem, 0, Shape::scat, 1, 5), shotOf (topsStem, 4, Shape::scat, 1, 5),
						  shotOf (vocalsStem, 0, Shape::ping, 1, 100), shotOf (vocalsStem, 8, Shape::ping, 1, 100) };
	auto b = a;
	turnEachHit (a, fakeAzimuth);
	movePhrasesAround (a, fakeAzimuth);
	turnEachHit (b, fakeAzimuth);
	movePhrasesAround (b, fakeAzimuth);
	EXPECT_EQ (a, b);
}

TEST (Directions, EveryHitOfADrumShotLandsAwayFromTheHitBefore)
{
	// A fake SCAT whose even seeds hop 10 degrees a hit and odd ones 100: the drums' shot gets a seed of the second
	// kind. Hit n stands at (seed % 360) + n * step for its 1/16.
	const HitAzimuth hopping = [] (const Shot& s, double t)
	{
		const auto hit = (int) std::floor (t / 0.25);
		return (double) (s.seed % 360) + hit * (s.seed % 2 == 0 ? 10.0 : 100.0);
	};
	Shot scat = shotOf (topsStem, 0, Shape::scat, 1, 100);
	scat.speed = a3t::NoteValue::sixteenth;
	std::vector<Shot> shots { scat };
	turnEachHit (shots, hopping);
	for (double t = 0.25; t < 3.0; t += 0.25)
		EXPECT_GE (apart (hopping (shots[0], t + 1e-6), hopping (shots[0], t - 0.25 + 1e-6)), hitClearanceDegrees) << t;
}

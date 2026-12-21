// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "Rules.h"

// Rules v5 (2026-12-21): where the hits and the phrases land. A shot's places come from its seed (the players'
// shapePose); the rules re-pick a seed -- deterministically, reseed (seed, 1), (seed, 2), ... -- until the places say
// what the music asks:
//   - the drums' hits: every shot of the tops starts away from home and, in a chain of shots (a roll's stages, a fill
//     after a fill), away from the last hit of the shot before, and each of its hits lands away from the one before
//     it, by hitClearanceDegrees (a CROSS does so by its own jumps; a SCAT's are random, so its seed is chosen -- on a
//     long SCAT no seed of the reseedTries may manage, and the best one is taken);
//   - the phrases: each phrase's CROSS starts in another sector than the phrase before; after a run's ORBIT, in the
//     sector the ORBIT ended in.
// The rules stay free of the players' headers: the azimuth is handed in (HitAzimuth). Home is taken as 0: CROSS and
// ORBIT turn around the stem's home, so that is exact for them; SCAT's places are absolute, so for a SCAT it holds only
// for a stem whose home is in front.
namespace eventrules
{
	// Where `shot` stands t beats into it, in degrees from its stem's home.
	using HitAzimuth = std::function<double (const Shot&, double t)>;

	// attempt 0 is the seed itself; every other attempt another seed, never 0, the same every run.
	std::uint64_t reseed (std::uint64_t seed, int attempt);
	// 0 = the phraseSectors-th of the circle centred on home, counting the way azimuths grow.
	int sectorOf (double azimuthFromHome);

	void turnEachHit (std::vector<Shot>&, const HitAzimuth&);
	void movePhrasesAround (std::vector<Shot>&, const HitAzimuth&);
}

// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Directions.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>

#include "Constants.h"
#include "RuleConstants.h"

namespace eventrules
{
	namespace
	{
		constexpr double justIn = 1e-6;   // a hair into a beat, so a hop on its boundary counts as started

		double apart (double a, double b)
		{
			return std::abs (std::remainder (a - b, 360.0));
		}

		double lengthBeats (const Shot& s) { return s.bars * beatsPerBar; }

		double firstHit (const Shot& s, const HitAzimuth& azimuth) { return azimuth (s, justIn); }

		// The last hit before the shot's last beat, which goes home (a shot of a beat or less: its last moment).
		double lastHit (const Shot& s, const HitAzimuth& azimuth)
		{
			const double length = lengthBeats (s);
			return azimuth (s, length > 1.0 ? length - 1.0 - justIn : length - justIn);
		}

		// The indices of `stem`'s shots in time order.
		std::vector<size_t> inTimeOrder (const std::vector<Shot>& shots, int stem)
		{
			std::vector<size_t> order;
			for (size_t i = 0; i < shots.size(); ++i)
				if (shots[i].stem == stem)
					order.push_back (i);
			std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return shots[a].beat < shots[b].beat; });
			return order;
		}

		// The first reseeding of `shot` whose score reaches `good`, else the best scored; ties keep the earlier.
		template <class Score>
		void reseedFor (Shot& shot, double good, Score score)
		{
			const auto original = shot.seed;
			std::uint64_t best = original;
			double bestScore = -1.0;
			for (int attempt = 0; attempt < reseedTries; ++attempt)
			{
				shot.seed = reseed (original, attempt);
				const double value = score (shot);
				if (value >= good)
					return;
				if (value > bestScore)
				{
					bestScore = value;
					best = shot.seed;
				}
			}
			shot.seed = best;
		}

		bool isHit (const Shot& s) { return s.shape == Shape::ping || s.shape == Shape::scat; }

		// The least turn from one hit of the shot to the next, over the hits before its last beat (which goes home).
		double leastTurnInside (const Shot& s, const HitAzimuth& azimuth)
		{
			const double hop = a3t::lengthInBeats (speedOf (s)), length = lengthBeats (s);
			const double moving = length > 1.0 ? length - 1.0 : length;
			double least = 360.0;
			for (double t = hop; t < moving - justIn; t += hop)
				least = std::min (least, apart (azimuth (s, t + justIn), azimuth (s, t - hop + justIn)));
			return least;
		}
	}

	std::uint64_t reseed (std::uint64_t seed, int attempt)
	{
		if (attempt == 0)
			return seed;
		std::uint64_t z = seed + (std::uint64_t) attempt * 0x9E3779B97F4A7C15ull;
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		z ^= z >> 31;
		return z == 0 ? 1 : z;
	}

	int sectorOf (double azimuthFromHome)
	{
		const double width = 360.0 / phraseSectors;
		double wrapped = std::fmod (azimuthFromHome + width / 2.0, 360.0);
		if (wrapped < 0.0)
			wrapped += 360.0;
		return std::min (phraseSectors - 1, (int) std::floor (wrapped / width));
	}

	void turnEachHit (std::vector<Shot>& shots, const HitAzimuth& azimuth)
	{
		const Shot* before = nullptr;
		for (const auto i : inTimeOrder (shots, topsStem))
		{
			auto& shot = shots[i];
			if (! isHit (shot))
				continue;
			const bool chained = before != nullptr && shot.beat - (before->beat + lengthBeats (*before)) <= hitChainGapBeats;
			const std::optional<double> last = chained ? std::optional<double> (lastHit (*before, azimuth)) : std::nullopt;
			reseedFor (shot, hitClearanceDegrees, [&] (const Shot& s)
			{
				const double first = firstHit (s, azimuth);
				return std::min ({ apart (first, 0.0), last ? apart (first, *last) : 360.0, leastTurnInside (s, azimuth) });
			});
			before = &shot;
		}
	}

	void movePhrasesAround (std::vector<Shot>& shots, const HitAzimuth& azimuth)
	{
		for (const int stem : phraseStems)
		{
			std::optional<int> lastPlace, runEnd;
			for (const auto i : inTimeOrder (shots, stem))
			{
				auto& shot = shots[i];
				if (shot.shape == Shape::orbit)
				{
					runEnd = sectorOf (azimuth (shot, lengthBeats (shot) - justIn));
					continue;
				}
				if (shot.shape != Shape::ping)
					continue;
				const auto want = runEnd, avoid = lastPlace;
				reseedFor (shot, 1.0, [&] (const Shot& s)
				{
					const int sector = sectorOf (firstHit (s, azimuth));
					if (want)
						return sector == *want ? 1.0 : (avoid && sector == *avoid ? 0.0 : 0.5);
					return avoid && sector == *avoid ? 0.0 : 1.0;
				});
				lastPlace = sectorOf (firstHit (shot, azimuth));
				runEnd.reset();
			}
		}
	}
}

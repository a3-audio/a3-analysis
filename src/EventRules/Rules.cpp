// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Rules.h"

#include "Constants.h"
#include "Numeric.h"
#include "RuleConstants.h"

namespace eventrules
{
	const char* shapeName (Shape shape)
	{
		static const char* const names[] = { "orbit", "ping", "rise", "scat" };
		return names[(int) shape];
	}

	namespace
	{
		Shot shot (int stem, double beat, Shape shape, double bars, bool reversed = false)
		{
			return Shot { stem, beat, shape, bars, reversed };
		}
	}

	std::vector<Shot> rulesV1 (double lengthBeats)
	{
		constexpr int phraseBeats = phraseBars * beatsPerBar;
		constexpr int movers = (int) movingStems.size();
		std::vector<Shot> shots;
		for (int phrase = 0; (phrase + 1) * phraseBeats <= lengthBeats; ++phrase)
		{
			const int orbitingNext = movingStems[(size_t) (phrase % movers)];
			const int resting = movingStems[(size_t) ((phrase + 1) % movers)];
			const int pingBeat = (phrase + 1) * phraseBeats - beatsPerBar + pingBeatInBar;
			shots.push_back (shot (resting, pingBeat, Shape::ping, pingBars));
			const int nextStart = (phrase + 1) * phraseBeats;
			if (nextStart + orbitBars * beatsPerBar <= lengthBeats)
				shots.push_back (shot (orbitingNext, nextStart, Shape::orbit, orbitBars, floorMod (floorDiv (phrase, 2LL), 2LL) == 1));
		}
		return shots;
	}
}

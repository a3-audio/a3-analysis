// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "StemRoles.h"

#include <algorithm>
#include <cmath>

#include "Constants.h"
#include "RuleConstants.h"

namespace eventrules
{
	namespace
	{
		// The level `index` steps into `levels`, if it was measured.
		const double* measuredAt (const std::vector<double>& levels, long long index)
		{
			if (index < 0 || index >= (long long) levels.size())
				return nullptr;
			return &levels[(size_t) index];
		}

		// The tops' ORBIT becomes a CROSS, their RISE a SCAT: same place, same bars, the shape's own hop.
		Shot inItsRole (Shot s)
		{
			if (s.stem != topsStem || (s.shape != Shape::orbit && s.shape != Shape::rise))
				return s;
			s.shape = s.shape == Shape::orbit ? Shape::ping : Shape::scat;
			s.speed.reset();
			return s;
		}
	}

	bool silentOn (const Bars& bars, int stem, double beat)
	{
		if (stem < 0 || stem >= Bars::stems)
			return false;
		const auto beatIndex = (long long) std::floor (beat);
		const auto* level = bars.hasBeats() ? measuredAt (bars.beatLevel[(size_t) stem], beatIndex)
											: measuredAt (bars.level[(size_t) stem], (long long) std::floor (beat / beatsPerBar));
		return level != nullptr && *level < stemSilentBelowDb;
	}

	bool silentOver (const Bars& bars, int stem, double beat, double lengthBeats)
	{
		if (stem < 0 || stem >= Bars::stems)
			return false;
		int measured = 0, sounding = 0;
		for (auto at = (long long) std::floor (beat); (double) at < beat + lengthBeats; ++at)
		{
			const auto* level = bars.hasBeats() ? measuredAt (bars.beatLevel[(size_t) stem], at)
												: measuredAt (bars.level[(size_t) stem], (long long) std::floor ((double) at / beatsPerBar));
			if (level == nullptr)
				continue;
			++measured;
			sounding += *level >= stemSilentBelowDb ? 1 : 0;
		}
		return measured > 0 && sounding < stemContentMinShare * measured;
	}

	std::vector<Shot> keepToTheStems (std::vector<Shot> shots, const Bars* bars)
	{
		if (bars != nullptr)
			shots.erase (std::remove_if (shots.begin(), shots.end(), [bars] (const Shot& s)
			{
				return silentOn (*bars, s.stem, s.beat) || silentOver (*bars, s.stem, s.beat, s.bars * beatsPerBar);
			}), shots.end());
		std::transform (shots.begin(), shots.end(), shots.begin(), inItsRole);
		return shots;
	}
}

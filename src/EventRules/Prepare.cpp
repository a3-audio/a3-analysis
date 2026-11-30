// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Prepare.h"

#include <algorithm>
#include <cmath>

#include "RuleConstants.h"

namespace eventrules
{
	std::uint64_t seedFor (const Sha256& sha256, const std::string& setNameUtf8, int index)
	{
		const auto bytes = sha256 (setNameUtf8 + "|" + std::to_string (index));
		std::uint64_t seed = 0;
		for (size_t i = 0; i < 8; ++i)
			seed = (seed << 8) | (unsigned char) bytes.at (i);
		return seed;
	}

	namespace
	{
		// prepare_events._thin_out: drops what would crowd a stem (under minGapBeats from a kept slot or an
		// earlier shot), in time order.
		std::vector<Shot> thinOut (std::vector<Shot> shots, std::vector<KeptSlot> taken)
		{
			std::stable_sort (shots.begin(), shots.end(), [] (const Shot& a, const Shot& b)
			{
				return a.beat != b.beat ? a.beat < b.beat : a.stem < b.stem;
			});
			std::vector<Shot> result;
			for (const auto& s : shots)
			{
				const bool crowded = std::any_of (taken.begin(), taken.end(), [&] (const KeptSlot& other)
				{
					return other.stem == s.stem && std::fabs (other.beat - s.beat) < minGapBeats;
				});
				if (crowded)
					continue;
				taken.push_back ({ s.stem, s.beat });
				result.push_back (s);
			}
			return result;
		}
	}

	std::vector<Shot> prepareShots (const std::string& seedName, double bpm, double lengthBeats, RuleSet rules, const Bars* bars,
									const std::vector<KeptSlot>& kept, const Sha256& sha256)
	{
		if (bpm <= 0)
			return {};
		auto candidates = rulesFor (rules, lengthBeats, bars, bpm);
		for (size_t index = 0; index < candidates.size(); ++index)
			candidates[index].seed = seedFor (sha256, seedName, (int) index);
		const auto room = (size_t) std::max (0, maxEvents - (int) kept.size());
		auto shots = thinOut (std::move (candidates), kept);
		if (shots.size() > room)
			shots.resize (room);
		return shots;
	}
}

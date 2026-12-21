// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Variety.h"

#include <algorithm>
#include <utility>

#include "RuleConstants.h"

namespace eventrules
{
	namespace
	{
		std::pair<Shape, bool> wayOf (const Shot& s) { return { s.shape, s.reversed }; }

		std::vector<size_t> inTimeOrder (const std::vector<Shot>& shots, int stem)
		{
			std::vector<size_t> order;
			for (size_t i = 0; i < shots.size(); ++i)
				if (shots[i].stem == stem)
					order.push_back (i);
			std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return shots[a].beat < shots[b].beat; });
			return order;
		}

		void changeTheWay (Shot& s)
		{
			if (s.shape == Shape::scat)
				s.shape = Shape::ping;
			else if (s.shape != Shape::rise)
				s.reversed = ! s.reversed;
		}

		template <class Visit>
		void runsOf (const std::vector<Shot>& shots, int stem, Visit visit)
		{
			int run = 0;
			const Shot* before = nullptr;
			for (const auto i : inTimeOrder (shots, stem))
			{
				run = before != nullptr && wayOf (*before) == wayOf (shots[i]) ? run + 1 : 1;
				visit (i, run);
				before = &shots[i];
			}
		}
	}

	std::vector<Shot> varyRuns (std::vector<Shot> shots)
	{
		for (int stem = 0; stem < Bars::stems; ++stem)
		{
			int run = 0;
			const Shot* before = nullptr;
			for (const auto i : inTimeOrder (shots, stem))
			{
				run = before != nullptr && wayOf (*before) == wayOf (shots[i]) ? run + 1 : 1;
				if (run > varietyMaxRepeats && shots[i].shape != Shape::rise)
				{
					changeTheWay (shots[i]);
					run = 1;
				}
				before = &shots[i];
			}
		}
		return shots;
	}

	int longestSameRun (const std::vector<Shot>& shots, int stem)
	{
		int longest = 0;
		runsOf (shots, stem, [&] (size_t, int run) { longest = std::max (longest, run); });
		return longest;
	}
}

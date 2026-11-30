// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "BarsFromWindows.h"

#include <algorithm>

#include "Constants.h"
#include "Numeric.h"

namespace eventrules
{
	namespace
	{
		// stem_analysis._per_bar_mean: a plain running sum (a loop in the Python, not sum()).
		std::vector<double> perBarMean (const std::vector<double>& values, const std::vector<int>& barOf, int barCount)
		{
			std::vector<double> sums ((size_t) barCount, 0.0);
			std::vector<int> counts ((size_t) barCount, 0);
			for (size_t index = 0; index < values.size(); ++index)
			{
				const int bar = barOf.at (index);
				if (0 <= bar && bar < barCount)
				{
					sums[(size_t) bar] += values[index];
					counts[(size_t) bar] += 1;
				}
			}
			std::vector<double> means ((size_t) barCount, 0.0);
			for (size_t b = 0; b < means.size(); ++b)
				if (counts[b] != 0)
					means[b] = sums[b] / counts[b];
			return means;
		}

		std::vector<double> perBarDb (const std::vector<int>& windows, const std::vector<int>& barOf, int barCount)
		{
			std::vector<double> powers;
			powers.reserve (windows.size());
			for (const int db : windows)
				powers.push_back (power (db));
			auto means = perBarMean (powers, barOf, barCount);
			for (auto& mean : means)
				mean = toDb (mean);
			return means;
		}

		// stem_analysis._high_band_flux: per window, the rise of the four stems' summed high band.
		std::vector<double> highBandFlux (const Windows& windows, int length)
		{
			std::vector<double> totals;
			for (int i = 0; i < length; ++i)
			{
				std::vector<double> powers;
				for (const auto& bright : windows.bright)
					powers.push_back (power (i < (int) bright.size() ? (double) bright[(size_t) i] : silenceDb));
				totals.push_back (std::max (fluxFloorDb, toDb (neumaierSum (powers))));
			}
			std::vector<double> flux;
			if (length == 0)
				return flux;   // the Python's [0.0] here has no window to belong to (it raises)
			flux.push_back (0.0);
			for (int i = 1; i < length; ++i)
				flux.push_back (std::max (0.0, totals[(size_t) i] - totals[(size_t) i - 1]));
			return flux;
		}
	}

	int beatOfWindow (int index, double bpm, double firstBeat)
	{
		const double centre = (index + 0.5) * windowSeconds;
		return (int) floorDiv ((centre - firstBeat) * bpm / 60.0, 1.0);
	}

	Bars barsFromWindows (const Windows& windows, double bpm, double firstBeat, int barCount)
	{
		int length = 0;
		for (const auto& level : windows.level)
			length = std::max (length, (int) level.size());
		std::vector<int> beatOf, barOf;
		for (int i = 0; i < length; ++i)
		{
			beatOf.push_back (beatOfWindow (i, bpm, firstBeat));
			barOf.push_back ((int) floorDiv ((long long) beatOf.back(), (long long) beatsPerBar));
		}
		Bars bars;
		for (size_t s = 0; s < (size_t) Bars::stems; ++s)
		{
			bars.level[s] = perBarDb (windows.level[s], barOf, barCount);
			bars.bright[s] = perBarDb (windows.bright[s], barOf, barCount);
			bars.beatLevel[s] = perBarDb (windows.level[s], beatOf, barCount * beatsPerBar);
		}
		bars.flux = perBarMean (highBandFlux (windows, length), barOf, barCount);
		return bars;
	}
}

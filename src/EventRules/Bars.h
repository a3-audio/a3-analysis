// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <vector>

// passages.Bars: one track's per-bar numbers, slot 0 the floor (drums and bass), 1-3 the movers.
namespace eventrules
{
	struct Bars
	{
		static constexpr int stems = 4;

		std::array<std::vector<double>, stems> level;    // [stem][bar] dBFS
		std::array<std::vector<double>, stems> bright;   // [stem][bar] dBFS above ~4 kHz
		std::vector<double> flux;                         // [bar] onset proxy of the mix's high band
		std::array<std::vector<double>, stems> beatLevel; // [stem][beat] dBFS; all empty: none (Python None)
		std::array<std::vector<double>, stems> onsetsPerBeat; // [stem][beat] attacks (rules v4); all empty: none
		// [stem][beat] spectral centroid in Hz, 0 where silent: the separation server's curves (plan v6), on the set's
		// beats. All empty: none (an analysis without curves), and every rule plays as without them (Brightness.h).
		std::array<std::vector<double>, stems> centroidPerBeat;

		int count() const { return (int) flux.size(); }
		bool hasBeats() const;
		bool hasOnsets() const;
		bool hasCentroids() const;
		double totalLevel (int bar) const;
		double totalBright (int bar) const;
	};

	double power (double db);
	double toDb (double value);   // silenceDb at and below the power of silence
	double powerSumDb (const std::vector<double>& levels);
}

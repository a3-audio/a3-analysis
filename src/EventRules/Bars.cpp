// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Bars.h"

#include <cmath>

#include "Constants.h"
#include "Numeric.h"

namespace eventrules
{
	bool Bars::hasBeats() const
	{
		for (const auto& stem : beatLevel)
			if (! stem.empty())
				return true;
		return false;
	}

	bool Bars::hasCentroids() const
	{
		for (const auto& stem : centroidPerBeat)
			if (! stem.empty())
				return true;
		return false;
	}

	bool Bars::hasOnsets() const
	{
		for (const auto& stem : onsetsPerBeat)
			if (! stem.empty())
				return true;
		return false;
	}

	static double barSumDb (const std::array<std::vector<double>, Bars::stems>& perStem, int bar)
	{
		std::vector<double> levels;
		for (const auto& stem : perStem)
			levels.push_back (stem.at ((size_t) bar));
		return powerSumDb (levels);
	}

	double Bars::totalLevel (int bar) const
	{
		return barSumDb (level, bar);
	}

	double Bars::totalBright (int bar) const
	{
		return barSumDb (bright, bar);
	}

	double power (double db)
	{
		return std::pow (10.0, db / 10.0);
	}

	double toDb (double value)
	{
		if (value <= power (silenceDb))
			return silenceDb;
		return 10.0 * std::log10 (value);
	}

	double powerSumDb (const std::vector<double>& levels)
	{
		std::vector<double> powers;
		powers.reserve (levels.size());
		for (const double db : levels)
			powers.push_back (power (db));
		return toDb (neumaierSum (powers));
	}
}

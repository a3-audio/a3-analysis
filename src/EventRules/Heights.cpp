// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Heights.h"

#include <algorithm>
#include <cmath>

#include "RuleConstants.h"

namespace eventrules
{
	namespace
	{
		Height wave (std::optional<float> base, double depth, std::optional<a3t::NoteValue> rate, bool invert = false)
		{
			Height h;
			h.base = base;
			h.depth = (float) depth;
			h.rate = rate;
			h.invert = invert;
			return h;
		}
	}

	std::optional<a3t::NoteValue> heightRateFor (double lengthBars, double cycles, double everyBars)
	{
		const double waveBars = everyBars / cycles;
		if (std::abs (waveBars - lengthBars) < 1e-9)
			return std::nullopt;
		return cyclesIn (everyBars, cycles);
	}

	Height dropSwell (double bars)
	{
		// A wave cut off by the shot's end would jump home: a short shot gets one whole, shallower wave.
		const double waveBars = std::min (bars, heightPhraseBars / dropSwellCyclesPerPhrase);
		const double depth = dropSwellDegrees * waveBars * dropSwellCyclesPerPhrase / heightPhraseBars;
		return wave (std::nullopt, depth, heightRateFor (bars, 1, waveBars));
	}

	Height rollLift (double bars)
	{
		return wave (std::nullopt, rollLiftDegrees, heightRateFor (bars, rollLiftCycles, bars));
	}

	Height buildUpRise (double bars)
	{
		return wave (std::nullopt, buildUpRiseDegrees, heightRateFor (bars, 1, bars));
	}

	Height breakdownSink (double bars)
	{
		return wave ((float) breakdownSinkDegrees, breakdownSinkDegrees, heightRateFor (bars, 1, bars), true);
	}
}

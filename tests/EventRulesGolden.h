// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <juce_core/juce_core.h>

#include "EventRules/Bars.h"

// tests/golden/*.json, written by the generate_*.py beside them from StemDeck's Python. Only read
// here: no Python at test time. Doubles are float.hex() strings, read with strtod, so the bits are
// exactly the Python's whatever juce::JSON does with decimals.
namespace golden
{
	inline juce::var load (const char* fileName)
	{
		return juce::JSON::parse (juce::File (A3_ANALYSIS_GOLDEN_DIR).getChildFile (fileName).loadFileAsString());
	}

	inline const juce::var& fixture()
	{
		static const juce::var parsed = load ("passages.json");
		return parsed;
	}

	inline double hex (const juce::var& v)
	{
		return std::strtod (v.toString().toRawUTF8(), nullptr);
	}

	inline std::vector<double> hexes (const juce::var& list)
	{
		std::vector<double> values;
		for (const auto& v : *list.getArray())
			values.push_back (hex (v));
		return values;
	}

	inline std::uint64_t bitsOf (double x)
	{
		std::uint64_t bits;
		std::memcpy (&bits, &x, sizeof bits);
		return bits;
	}

	// Equal to the bit, or the hex of both and their distance in ULP (a few ULP: an order of summation).
	inline std::string sameBits (double expected, double actual)
	{
		if (bitsOf (expected) == bitsOf (actual))
			return {};
		const auto ulp = (long long) (bitsOf (expected) - bitsOf (actual));
		char text[160];
		std::snprintf (text, sizeof text, "expected %a, got %a (%lld ULP)", expected, actual, ulp);
		return text;
	}

	inline eventrules::Bars barsOf (const juce::var& bars)
	{
		eventrules::Bars result;
		for (int stem = 0; stem < eventrules::Bars::stems; ++stem)
		{
			result.level[(size_t) stem] = hexes (bars["level"][stem]);
			result.bright[(size_t) stem] = hexes (bars["bright"][stem]);
			if (! bars["beat_level"].isVoid())
				result.beatLevel[(size_t) stem] = hexes (bars["beat_level"][stem]);
		}
		result.flux = hexes (bars["flux"]);
		return result;
	}
}

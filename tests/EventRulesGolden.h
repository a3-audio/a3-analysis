// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <juce_core/juce_core.h>

#include "EventRules/Bars.h"
#include "EventRules/Passages.h"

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

	inline eventrules::Kind kindNamed (const juce::String& name)
	{
		using eventrules::Kind;
		for (const auto kind : { Kind::brk, Kind::solo, Kind::highs, Kind::hats, Kind::build, Kind::fill, Kind::ret,
								 Kind::groove, Kind::dropout, Kind::entry })
			if (name == eventrules::kindName (kind))
				return kind;
		ADD_FAILURE() << "unknown kind " << name;
		return Kind::brk;
	}

	// [kind, start, end, stem or null]
	inline std::vector<eventrules::Passage> passagesOf (const juce::var& list)
	{
		std::vector<eventrules::Passage> result;
		for (const auto& p : *list.getArray())
			result.push_back ({ kindNamed (p[0].toString()), (int) p[1], (int) p[2], p[3].isVoid() ? eventrules::noStem : (int) p[3] });
		return result;
	}
}

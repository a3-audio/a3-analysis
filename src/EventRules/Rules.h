// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <vector>

// StemDeck's prepare_events.py rules in C++: the prepared shots of a track. Pure, no JUCE. Every
// function answers what the Python function of the same name (snake_case) answers on the same input
// (tests/golden/rules.json); the comments there say why each rule is as it is.
namespace eventrules
{
	// The order of motionlite::Shape and a3t::Shape; "ping" is the file's name for the pad CROSS.
	enum class Shape { orbit, ping, rise, scat };
	const char* shapeName (Shape);

	// The Python's event dict: active, origin "prepared" and no speed are implied.
	struct Shot
	{
		int stem = 0;
		double beat = 0.0;
		Shape shape = Shape::orbit;
		double bars = 4.0;
		bool reversed = false;
		std::uint64_t seed = 0;   // 0 until prepareShots sets it
		bool operator== (const Shot& o) const
		{
			return stem == o.stem && beat == o.beat && shape == o.shape && bars == o.bars && reversed == o.reversed && seed == o.seed;
		}
	};

	// RULES_V1: bars only, a ping and an orbit per 16-bar phrase.
	std::vector<Shot> rulesV1 (double lengthBeats);
}

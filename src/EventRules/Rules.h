// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "Bars.h"
#include "Passages.h"
#include "RuleConstants.h"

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
		bool operator!= (const Shot& o) const { return ! (*this == o); }
	};

	// RULES_V1: bars only, a ping and an orbit per 16-bar phrase.
	std::vector<Shot> rulesV1 (double lengthBeats);

	// An orbit's bars are its length and its speed: one lap in that many bars, chosen by tempo.
	double lapSeconds (double lapBars, double bpm);
	int cruiseLap (double bpm);
	int energeticLap (double bpm);
	int slowLap (double bpm);
	// Consecutive laps filling passageBars (it may be fractional), halving into the end.
	std::vector<int> lapPlan (double passageBars, int lap);

	// Whose sound an event must not outlast: v2's strict rule or v3's bridged one (a short rest
	// inside a stretch does not end the sound, and an entry's shot may lead its first sound).
	enum class SoundRule { strict, bridged };
	bool soundsThrough (const Bars&, const Shot&);
	bool soundsThroughBridged (const Bars&, const Shot&);
	// shot if its stem sounds through it, else the longest allowed shorter length that does, else none.
	std::optional<Shot> fitToSound (const Shot&, const Bars&, SoundRule = SoundRule::strict);
	int overruns (const std::vector<Shot>&, const Bars&, SoundRule = SoundRule::strict);

	// RULES_V2's decision on the given passages, and RULES_V2 on the passages it finds.
	std::vector<Shot> eventsFromPassages (const std::vector<Passage>&, const Bars&, double lengthBeats, double bpm);
	std::vector<Shot> rulesV2 (double lengthBeats, const Bars&, double bpm);

	// (start, end) bars of every stretch the stem sounds in, short rests bridged, at least minBars long.
	std::vector<std::pair<int, int>> soundStretches (const Bars&, int stem, int minBars = carryMinBars);
	// Per stem, a lap starting where the stem's last one ended turns the other way; the rest go forward.
	void alternatePerStem (std::vector<Shot>&);
	// RULES_V3's decision on the given passages and drum gaps, and RULES_V3 on what it finds.
	std::vector<Shot> eventsFromRoles (const std::vector<Passage>&, const Bars&, double lengthBeats, double bpm,
									   const std::vector<Gap>& gaps = {});
	std::vector<Shot> rulesV3 (double lengthBeats, const Bars&, double bpm);

	// RULES_V4 (2026-12-15), the content rules of A3 Tunes' auto 3D events: it grows beside v3, which stays as the
	// Python holds it. Step 1: it is v3 (a test pins that), so nothing moves until a later step changes it.
	std::vector<Shot> rulesV4 (double lengthBeats, const Bars&, double bpm);

	enum class RuleSet { v1, v2, v3, v4 };
	bool needsAnalysis (RuleSet);
	// The rule set's shots; v2, v3 and v4 without Bars give none.
	std::vector<Shot> rulesFor (RuleSet, double lengthBeats, const Bars*, double bpm);

	namespace detail
	{
		// The shots one break wishes for under v3, before any is fitted or taken.
		std::vector<Shot> breakWishes (int index, const Passage&, const std::vector<Passage>& found, const Bars&, double bpm);
		// _mean_level: a stem's mean level over bars [start, end) by power, sliced as Python slices.
		double meanLevel (const Bars&, int stem, int start, int end);
	}
}

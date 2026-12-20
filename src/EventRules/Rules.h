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

#include "a3t/NoteValue.h"

// StemDeck's prepare_events.py rules in C++: the prepared shots of a track. Pure, no JUCE. Every
// function answers what the Python function of the same name (snake_case) answers on the same input
// (tests/golden/rules.json); the comments there say why each rule is as it is.
namespace eventrules
{
	// The order of motionlite::Shape and a3t::Shape; "ping" is the file's name for the pad CROSS.
	enum class Shape { orbit, ping, rise, scat };
	const char* shapeName (Shape);

	// A shot's height modulation, as motionlite::ElevationMod has it (kept apart so the rules stay free of the
	// players' headers): nothing set is the shape's own height. Only rules v4 sets one. An unset rate is one wave across
	// the shot; a rule that wants N waves in it says cyclesIn (bars, N).
	struct Height
	{
		std::optional<float> base, depth;
		std::optional<a3t::NoteValue> rate;
		bool invert = false;
		bool operator== (const Height& o) const { return base == o.base && depth == o.depth && rate == o.rate && invert == o.invert; }
		bool operator!= (const Height& o) const { return ! (*this == o); }
	};

	// The Python's event dict: active and origin "prepared" are implied. v1 to v3 leave speed and height unset: speedOf
	// gives the speed they mean.
	struct Shot
	{
		int stem = 0;
		double beat = 0.0;
		Shape shape = Shape::orbit;
		double bars = 4.0;
		bool reversed = false;
		std::uint64_t seed = 0;   // 0 until prepareShots sets it
		std::optional<a3t::NoteValue> speed;   // unset: speedOf
		Height height;
		bool operator== (const Shot& o) const
		{
			return stem == o.stem && beat == o.beat && shape == o.shape && bars == o.bars && reversed == o.reversed && seed == o.seed
				&& speed == o.speed && height == o.height;
		}
		bool operator!= (const Shot& o) const { return ! (*this == o); }
	};

	// Speeds and heights are note values since 2026-12-20 (a3t/NoteValue.h): one lap, hop or wave per note value,
	// whatever the shot's length. The rules still think in cycles per shot -- an orbit's bars are its lap, a roll's
	// height waves twice in its stage -- and this is the one place that turns that into a note value: the nearest one
	// to lengthBars / cycles bars (exact for the rules' lengths, all powers of two).
	a3t::NoteValue cyclesIn (double lengthBars, double cycles);
	// The speed a shot plays at: its own, else what v1 to v3 mean: an ORBIT laps once in its bars (lapSeconds chose
	// them), CROSS and SCAT hop every beat.
	a3t::NoteValue speedOf (const Shot&);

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
	// RULES_V3's decision on the given passages and drum gaps, and RULES_V3 on what it finds. `rolls` (rules v4) are
	// wished for before any passage's shot and held to the same caps; none is v3.
	std::vector<Shot> eventsFromRoles (const std::vector<Passage>&, const Bars&, double lengthBeats, double bpm,
									   const std::vector<Gap>& gaps = {}, const std::vector<Shot>& rolls = {});
	std::vector<Shot> rulesV3 (double lengthBeats, const Bars&, double bpm);

	// RULES_V4 (2026-12-15), the content rules of A3 Tunes' auto 3D events: it grows beside v3, which stays as the
	// Python holds it. It is v3 plus the roll finder (Rolls.h): the tops follow every roll found, stage by stage, and
	// where no roll is found (or the bars carry no attacks) it places exactly what v3 places.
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

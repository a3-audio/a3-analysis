// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Percussion.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "Constants.h"
#include "Passages.h"
#include "RuleConstants.h"
#include "Rolls.h"

namespace eventrules
{
	namespace
	{
		// The event lengths in bars a cut shot may take, longest first (motionlite's valid lengths).
		constexpr std::array<double, 6> eventBars { 8, 4, 2, 1, 0.5, 0.25 };

		double meanAttacks (const Bars& bars, int bar)
		{
			const auto& attacks = bars.onsetsPerBeat[topsStem];
			double sum = 0.0;
			for (int beat = bar * beatsPerBar; beat < (bar + 1) * beatsPerBar; ++beat)
				sum += beat < (int) attacks.size() ? attacks[(size_t) beat] : 0.0;
			return sum / beatsPerBar;
		}

		// A bar denser than the fillContextBars before it, while those played a pulse.
		bool denserThanBefore (const Bars& bars, int bar)
		{
			if (bar < fillContextBars)
				return false;
			std::vector<double> before;
			for (int b = bar - fillContextBars; b < bar; ++b)
				before.push_back (meanAttacks (bars, b));
			std::sort (before.begin(), before.end());
			const double context = (before[(before.size() - 1) / 2] + before[before.size() / 2]) / 2.0;
			const double own = meanAttacks (bars, bar);
			return context >= fillContextMinAttacksPerBeat && own >= fillMinAttacksPerBeat && own >= fillDensityRatio * context;
		}

		// Runs of bars denser than what came before, no longer than fillMaxBars: a longer one is a new pattern.
		BarSpans denseFills (const Bars& bars)
		{
			BarSpans result;
			int bar = 0;
			while (bar < bars.count())
			{
				if (! denserThanBefore (bars, bar))
				{
					++bar;
					continue;
				}
				const int start = bar;
				while (bar < bars.count() && denserThanBefore (bars, bar))
					++bar;
				if (bar - start <= fillMaxBars)
					result.push_back ({ start, bar });
			}
			return result;
		}

		// A roll something else heard, as the bars see it: a bar in it denser than before, or the levels rising across
		// it. Without attacks the bars cannot say: taken as heard.
		bool confirmed (const Bars& bars, std::pair<int, int> span)
		{
			if (! bars.hasOnsets())
				return true;
			const int start = std::max (0, span.first), end = std::min (span.second, bars.count());
			for (int bar = start; bar < end; ++bar)
				if (denserThanBefore (bars, bar))
					return true;
			if (end - start < 2)
				return false;
			for (int bar = start; bar + 1 < end; ++bar)
				if (barRollLevel (bars, bar) > barRollLevel (bars, bar + 1))
					return false;
			return barRollLevel (bars, end - 1) > barRollLevel (bars, start);
		}

		BarSpans joined (BarSpans spans)
		{
			std::sort (spans.begin(), spans.end());
			BarSpans result;
			for (const auto& span : spans)
			{
				if (! result.empty() && span.first <= result.back().second)
					result.back().second = std::max (result.back().second, span.second);
				else
					result.push_back (span);
			}
			return result;
		}

		std::optional<std::pair<int, int>> spanHolding (const BarSpans& spans, int bar)
		{
			for (const auto& span : spans)
				if (span.first <= bar && bar < span.second)
					return span;
			return std::nullopt;
		}

		// The longest event length in bars that fits in `beats`; none under a beat.
		std::optional<double> longestFitting (double beats)
		{
			for (const double length : eventBars)
				if (length * beatsPerBar <= beats + 1e-9)
					return length;
			return std::nullopt;
		}
	}

	a3t::NoteValue hitNoteValue (int level)
	{
		static constexpr std::array<a3t::NoteValue, maxRollLevel + 1> values {
			a3t::NoteValue::quarter, a3t::NoteValue::eighth, a3t::NoteValue::sixteenth, a3t::NoteValue::thirtySecond
		};
		return values[(size_t) std::clamp (level, 0, maxRollLevel)];
	}

	int hitLevel (const Bars& bars, double fromBeat, double toBeat)
	{
		const auto& attacks = bars.onsetsPerBeat[topsStem];
		std::vector<int> levels;
		for (auto beat = (long long) std::floor (fromBeat); (double) beat < toBeat; ++beat)
			if (beat >= 0 && beat < (long long) attacks.size())
				levels.push_back (rollLevel (attacks[(size_t) beat]));
		if (levels.empty())
			return 0;
		std::sort (levels.begin(), levels.end());
		return levels[(levels.size() - 1) / 2];
	}

	BarSpans topsDeviations (const Bars& bars, double bpm, const BarSpans& heardRolls)
	{
		BarSpans spans;
		for (const auto& roll : heardRolls)
			if (confirmed (bars, roll))
				spans.push_back (roll);
		const auto found = findAllPassages (bars);
		const auto gaps = findGaps (bars);
		for (const auto& fill : findFills (bars))
			spans.push_back ({ fill.start, fill.end });
		for (const auto& gap : gaps)
			spans.push_back ({ gap.start / beatsPerBar, (gap.end + beatsPerBar - 1) / beatsPerBar });
		if (bars.hasOnsets())
		{
			for (const auto& span : denseFills (bars))
				spans.push_back (span);
			for (const auto& roll : findRolls (bars, found, gaps, bpm))
				spans.push_back ({ roll.start, roll.end });
		}
		return joined (std::move (spans));
	}

	std::vector<Shot> holdTheGroove (std::vector<Shot> shots, const Bars& bars, double bpm, const BarSpans& heardRolls)
	{
		const auto deviations = topsDeviations (bars, bpm, heardRolls);
		std::vector<Shot> result;
		for (auto shot : shots)
		{
			if (shot.stem != topsStem)
			{
				result.push_back (shot);
				continue;
			}
			const auto span = spanHolding (deviations, (int) std::floor (shot.beat / beatsPerBar));
			if (! span)
				continue;
			const auto room = std::min (shot.bars * beatsPerBar, span->second * beatsPerBar - shot.beat);
			const auto length = longestFitting (room);
			if (! length)
				continue;
			shot.bars = *length;
			if (bars.hasOnsets())
				shot.speed = hitNoteValue (hitLevel (bars, shot.beat, shot.beat + shot.bars * beatsPerBar));
			result.push_back (shot);
		}
		return result;
	}
}

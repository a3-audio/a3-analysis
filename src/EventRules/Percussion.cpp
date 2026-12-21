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

		bool pulses (const Bars& bars, int bar)
		{
			std::array<double, beatsPerBar> attacks {};
			for (int beat = 0; beat < beatsPerBar; ++beat)
			{
				const auto index = (size_t) (bar * beatsPerBar + beat);
				attacks[(size_t) beat] = index < bars.onsetsPerBeat[topsStem].size() ? bars.onsetsPerBeat[topsStem][index] : 0.0;
			}
			std::sort (attacks.begin(), attacks.end());
			return attacks[1] >= rollPulseMinAttacksPerBeat;
		}

		// The groove before `bar`: the median attacks per beat of the fillContextBars pulsing bars before it, sought
		// rollContextLookbackBars back (a break of silent drums between is skipped). None found: 0.
		double grooveBefore (const Bars& bars, int bar)
		{
			std::vector<double> before;
			for (int b = bar - 1; b >= 0 && b >= bar - rollContextLookbackBars && (int) before.size() < fillContextBars; --b)
				if (pulses (bars, b))
					before.push_back (meanAttacks (bars, b));
			if (before.empty())
				return 0.0;
			std::sort (before.begin(), before.end());
			return (before[(before.size() - 1) / 2] + before[before.size() / 2]) / 2.0;
		}

		double meanAttacksOver (const Bars& bars, int fromBeat, int toBeat)
		{
			const auto& attacks = bars.onsetsPerBeat[topsStem];
			double sum = 0.0;
			for (int beat = fromBeat; beat < toBeat; ++beat)
				sum += beat < (int) attacks.size() ? attacks[(size_t) beat] : 0.0;
			return toBeat > fromBeat ? sum / (toBeat - fromBeat) : 0.0;
		}

		// The roll's signature (RuleConstants.h, "v5 rolls, round 2"): denser than the groove before it, rising into
		// its landing, the high band not falling. Without attacks the bars cannot say: taken as it is.
		bool carriesARoll (const Bars& bars, std::pair<int, int> span)
		{
			if (! bars.hasOnsets())
				return true;
			const int start = std::max (0, span.first), end = std::min (span.second, bars.count());
			if (end <= start)
				return false;
			double densest = 0.0;
			for (int bar = start; bar < end; ++bar)
				densest = std::max (densest, meanAttacks (bars, bar));
			const double groove = grooveBefore (bars, start);
			const bool denser = groove >= fillContextMinAttacksPerBeat && densest >= fillMinAttacksPerBeat
				&& densest >= fillDensityRatio * groove;
			const int middle = (start + end) * beatsPerBar / 2;
			const bool rises = meanAttacksOver (bars, middle, end * beatsPerBar) >= meanAttacksOver (bars, start * beatsPerBar, middle);
			const bool brightens = start == 0 || bars.flux[(size_t) (end - 1)] >= bars.flux[(size_t) (start - 1)];
			return denser && rises && brightens;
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

	int hitLevel (const Bars& bars, double fromBeat, double toBeat, int stem)
	{
		const auto& attacks = bars.onsetsPerBeat[(size_t) stem];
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
		BarSpans spans (heardRolls);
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
		spans.erase (std::remove_if (spans.begin(), spans.end(), [&bars] (const auto& span) { return ! carriesARoll (bars, span); }),
					 spans.end());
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

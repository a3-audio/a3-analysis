// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Passages.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "Constants.h"
#include "Numeric.h"

namespace eventrules
{
	const char* kindName (Kind kind)
	{
		static const char* const names[] = { "break", "solo", "highs", "hats", "build", "fill", "return", "groove", "dropout", "entry" };
		return names[(int) kind];
	}

	namespace
	{
		double level (const Bars& bars, int stem, int bar)
		{
			return bars.level[(size_t) stem].at ((size_t) bar);
		}

		double loudestLevel (const Bars& bars, int bar)
		{
			double loudest = level (bars, 0, bar);
			for (int s = 1; s < Bars::stems; ++s)
				loudest = std::max (loudest, level (bars, s, bar));
			return loudest;
		}

		bool soundsAt (int stem, double stemLevel, double loudest)
		{
			if (stemLevel < loudest - maskedBelowDb)
				return false;
			return stemLevel >= audibleFloorDb || (stem == topsStem && stemLevel >= hatsPresentDb);
		}

		bool quiet (const Bars& bars, const References& reference, int stem, int bar)
		{
			return ! audible (bars, stem, bar) || level (bars, stem, bar) < reference[(size_t) stem] - quietBelowReferenceDb;
		}

		// passages._runs: every run of equal values that are not None, in order.
		struct Run
		{
			int start, end;
			int value;
		};

		using Flags = std::vector<std::optional<int>>;

		std::vector<Run> runs (const Flags& flags)
		{
			std::vector<Run> result;
			const int count = (int) flags.size();
			int start = 0;
			for (int bar = 1; bar <= count; ++bar)
			{
				if (bar == count || flags[(size_t) bar] != flags[(size_t) start])
				{
					if (flags[(size_t) start])
						result.push_back ({ start, bar, *flags[(size_t) start] });
					start = bar;
				}
			}
			return result;
		}

		std::vector<Run> longRuns (const Flags& flags)
		{
			std::vector<Run> result;
			for (const auto& run : runs (flags))
				if (run.end - run.start >= minPassageBars)
					result.push_back (run);
			return result;
		}

		template <class Test>
		Flags flagsWhere (int first, int last, Test test)
		{
			Flags flags;
			for (int i = first; i < last; ++i)
				flags.push_back (test (i) ? std::optional<int> (1) : std::nullopt);
			return flags;
		}

		Flags floorQuietFlags (const Bars& bars, const References& reference, int first, int last)
		{
			return flagsWhere (first, last, [&] (int bar) { return quiet (bars, reference, floorStem, bar); });
		}

		std::optional<int> soloStem (const Bars& bars, const References& reference, int bar)
		{
			if (! quiet (bars, reference, floorStem, bar))
				return std::nullopt;
			std::vector<double> powers;
			for (int s = 0; s < Bars::stems; ++s)
				powers.push_back (power (level (bars, s, bar)));
			const double total = neumaierSum (powers);
			for (int stem = floorStem + 1; stem < Bars::stems; ++stem)
				if (audible (bars, stem, bar) && power (level (bars, stem, bar)) >= soloShare * total)
					return stem;
			return std::nullopt;
		}

		// Maximal runs of bars in which neither the mix nor its high band falls by more than
		// buildDipDb; a return bar ends a run.
		std::vector<std::pair<int, int>> risingRuns (const Bars& bars, const std::set<int>& returnBars)
		{
			std::vector<std::pair<int, int>> result;
			int start = 0;
			for (int bar = 1; bar <= bars.count(); ++bar)
			{
				const bool goingOn = bar < bars.count() && returnBars.count (bar) == 0
								  && bars.totalLevel (bar) >= bars.totalLevel (bar - 1) - buildDipDb
								  && bars.totalBright (bar) >= bars.totalBright (bar - 1) - buildDipDb;
				if (! goingOn)
				{
					result.emplace_back (start, bar);
					start = bar;
				}
			}
			return result;
		}

		std::optional<Passage> buildIn (const Bars& bars, int start, int end)
		{
			std::vector<double> totals;
			for (int b = start; b < end; ++b)
				totals.push_back (bars.totalLevel (b));
			const double peak = *std::max_element (totals.begin(), totals.end());
			int firstAtPeak = 0;
			while (totals[(size_t) firstAtPeak] < peak - buildDipDb)
				++firstAtPeak;
			end = start + firstAtPeak + 1;
			totals.resize ((size_t) (end - start));
			std::vector<double> brights;
			for (int b = start; b < end; ++b)
				brights.push_back (bars.totalBright (b));
			const double lowestLevel = *std::min_element (totals.begin(), totals.end());
			const double lowestBright = *std::min_element (brights.begin(), brights.end());
			int lastAtBottom = -1, lastLowLevel = -1;
			for (int i = 0; i < (int) totals.size(); ++i)
			{
				const bool lowLevel = totals[(size_t) i] <= lowestLevel + buildDipDb;
				if (lowLevel)
					lastLowLevel = i;
				if (lowLevel && brights[(size_t) i] <= lowestBright + buildDipDb)
					lastAtBottom = i;
			}
			int base = start + (lastAtBottom >= 0 ? lastAtBottom : lastLowLevel);
			base = std::max (base, end - 1 - buildMaxBars);
			if (end - (base + 1) < minPassageBars)
				return std::nullopt;
			const int last = end - 1;
			if (bars.totalLevel (last) - bars.totalLevel (base) < buildRiseDb)
				return std::nullopt;
			if (bars.totalBright (last) - bars.totalBright (base) < buildBrightRiseDb)
				return std::nullopt;
			int stem = 0;
			double highestRise = level (bars, 0, last) - level (bars, 0, base);
			for (int s = 1; s < Bars::stems; ++s)
			{
				const double rise = level (bars, s, last) - level (bars, s, base);
				if (rise > highestRise)    // a tie goes to the lower slot, as the Python's key (rise, -s)
				{
					highestRise = rise;
					stem = s;
				}
			}
			return Passage { Kind::build, base + 1, end, stem };
		}

		bool allAudible (const Bars& bars, int stem, int start, int count)
		{
			if (start + count > bars.count())
				return false;
			for (int b = start; b < start + count; ++b)
				if (! audible (bars, stem, b))
					return false;
			return true;
		}

		bool noneAudible (const Bars& bars, int stem, int start, int count)
		{
			for (int b = std::max (0, start); b < std::min (bars.count(), start + count); ++b)
				if (audible (bars, stem, b))
					return false;
			return true;
		}

		// The first bar of the first rest of entryConfirmBars after start.
		int stretchEnd (const Bars& bars, int stem, int start)
		{
			int bar = start;
			while (bar < bars.count() && ! noneAudible (bars, stem, bar, entryConfirmBars))
				++bar;
			return bar;
		}

		bool floorOutOnBeat (const Bars& bars, const References& reference, int beat)
		{
			const double beatLevel = bars.beatLevel[floorStem].at ((size_t) beat);
			return beatLevel < audibleFloorDb || beatLevel < reference[floorStem] - gapBelowReferenceDb;
		}

		// values[start:end] as Python slices it: negative indices count from the end, all clamped.
		std::vector<double> pythonSlice (const std::vector<double>& values, int start, int end)
		{
			const int n = (int) values.size();
			const auto clamp = [n] (int i) { return std::clamp (i < 0 ? i + n : i, 0, n); };
			const int first = clamp (start), last = clamp (end);
			if (last <= first)
				return {};
			return { values.begin() + first, values.begin() + last };
		}

		double meanLevelDuring (const Bars& bars, int stem, int start, int end)
		{
			return powerSumDb (pythonSlice (bars.beatLevel[(size_t) stem], start, end)) - 10 * std::log10 (std::max (1, end - start));
		}

		std::vector<Passage> withKind (const std::vector<Passage>& found, Kind kind)
		{
			std::vector<Passage> result;
			for (const auto& p : found)
				if (p.kind == kind)
					result.push_back (p);
			return result;
		}

		void append (std::vector<Passage>& to, const std::vector<Passage>& from)
		{
			to.insert (to.end(), from.begin(), from.end());
		}
	}

	bool audible (const Bars& bars, int stem, int bar)
	{
		const double stemLevel = level (bars, stem, bar);
		return stemLevel >= audibleFloorDb && stemLevel >= loudestLevel (bars, bar) - maskedBelowDb;
	}

	bool sounds (const Bars& bars, int stem, int bar)
	{
		return soundsAt (stem, level (bars, stem, bar), loudestLevel (bars, bar));
	}

	bool soundsOnBeat (const Bars& bars, int stem, int beat)
	{
		double loudest = bars.beatLevel[0].at ((size_t) beat);
		for (int s = 1; s < Bars::stems; ++s)
			loudest = std::max (loudest, bars.beatLevel[(size_t) s].at ((size_t) beat));
		return soundsAt (stem, bars.beatLevel[(size_t) stem].at ((size_t) beat), loudest);
	}

	bool audibleDuring (const Bars& bars, int stem, int startBeat, int endBeat)
	{
		const double stemLevel = meanLevelDuring (bars, stem, startBeat, endBeat);
		double loudest = meanLevelDuring (bars, 0, startBeat, endBeat);
		for (int s = 1; s < Bars::stems; ++s)
			loudest = std::max (loudest, meanLevelDuring (bars, s, startBeat, endBeat));
		return stemLevel >= audibleFloorDb && stemLevel >= loudest - maskedBelowDb;
	}

	bool highsOnly (const Bars& bars, int bar)
	{
		const double floorLevel = level (bars, floorStem, bar);
		const double floorBright = bars.bright[floorStem].at ((size_t) bar);
		return audible (bars, floorStem, bar) && power (floorBright) >= highsOnlyShare * power (floorLevel);
	}

	References references (const Bars& bars)
	{
		References result;
		for (int s = 0; s < Bars::stems; ++s)
			result[(size_t) s] = percentile (bars.level[(size_t) s], referencePercentile);
		return result;
	}

	std::vector<Passage> findBreaks (const Bars& bars, const References& reference)
	{
		std::vector<Passage> result;
		for (const auto& run : longRuns (floorQuietFlags (bars, reference, 0, bars.count())))
			result.push_back ({ Kind::brk, run.start, run.end, noStem });
		return result;
	}

	std::vector<Passage> findSolos (const Bars& bars, const References& reference)
	{
		Flags flags;
		for (int bar = 0; bar < bars.count(); ++bar)
			flags.push_back (soloStem (bars, reference, bar));
		std::vector<Passage> result;
		for (const auto& run : longRuns (flags))
			result.push_back ({ Kind::solo, run.start, run.end, run.value });
		return result;
	}

	std::vector<Passage> findHighs (const Bars& bars, const References& reference)
	{
		const auto flags = flagsWhere (0, bars.count(), [&] (int bar)
		{
			return highsOnly (bars, bar) && quiet (bars, reference, floorStem, bar);
		});
		std::vector<Passage> result;
		for (const auto& run : longRuns (flags))
			result.push_back ({ Kind::highs, run.start, run.end, floorStem });
		return result;
	}

	std::vector<Passage> findHats (const Bars& bars, const References& reference)
	{
		const auto flags = flagsWhere (0, bars.count(), [&] (int bar)
		{
			return quiet (bars, reference, floorStem, bar) && sounds (bars, topsStem, bar);
		});
		std::vector<Passage> result;
		for (const auto& run : runs (flags))
			if (run.end - run.start >= hatsMinBars)
				result.push_back ({ Kind::hats, run.start, run.end, topsStem });
		return result;
	}

	std::vector<Passage> findReturns (const Bars& bars, const References& reference, const std::vector<Passage>& breaks)
	{
		std::vector<Passage> result;
		for (const auto& passage : breaks)
		{
			const int bar = passage.end;
			if (bar < bars.count() && ! quiet (bars, reference, floorStem, bar))
				result.push_back ({ Kind::ret, bar, bar + 1, floorStem });
		}
		return result;
	}

	std::vector<Passage> findBuilds (const Bars& bars, const std::set<int>& returnBars)
	{
		std::vector<Passage> result;
		for (const auto& [start, end] : risingRuns (bars, returnBars))
			if (end - start > minPassageBars)
				if (const auto build = buildIn (bars, start, end))
					result.push_back (*build);
		return result;
	}

	double stemRise (const Bars& bars, const Passage& build, int stem)
	{
		return level (bars, stem, build.end - 1) - level (bars, stem, build.start - 1);
	}

	std::vector<Passage> findFills (const Bars& bars)
	{
		if (bars.count() == 0)
			return {};
		const double typical = median (bars.flux);
		std::vector<Passage> result;
		for (int bar = fillPhraseBars - 1; bar < bars.count(); bar += fillPhraseBars)
		{
			const std::vector<double> before (bars.flux.begin() + std::max (0, bar - fillLookbackBars), bars.flux.begin() + bar);
			if (before.empty())
				continue;
			const double flux = bars.flux[(size_t) bar];
			if (flux > 0 && flux >= fillSpikeRatio * std::max (median (before), typical))
				result.push_back ({ Kind::fill, bar, bar + 1, noStem });
		}
		return result;
	}

	std::vector<Passage> findGrooves (const Bars& bars, const References& reference, const std::vector<Passage>& breaks)
	{
		std::vector<int> edges { 0 };
		for (const auto& p : breaks)
		{
			edges.push_back (p.start);
			edges.push_back (p.end);
		}
		edges.push_back (bars.count());
		std::vector<Passage> result;
		for (size_t i = 0; i + 1 < edges.size(); i += 2)
		{
			int start = edges[i], end = edges[i + 1];
			while (start < end && quiet (bars, reference, floorStem, start))
				++start;
			while (end > start && quiet (bars, reference, floorStem, end - 1))
				--end;
			if (end - start >= minGrooveBars)
				result.push_back ({ Kind::groove, start, end, noStem });
		}
		return result;
	}

	std::vector<Passage> findDropouts (const Bars& bars, const References& reference, const std::vector<Passage>& grooves)
	{
		std::vector<Passage> result;
		for (const auto& groove : grooves)
			for (const auto& run : runs (floorQuietFlags (bars, reference, groove.start, groove.end)))
				if (run.end - run.start < minPassageBars)
					result.push_back ({ Kind::dropout, groove.start + run.start, groove.start + run.end, noStem });
		return result;
	}

	std::vector<Passage> findEntries (const Bars& bars)
	{
		std::vector<Passage> result;
		for (int stem = floorStem + 1; stem < Bars::stems; ++stem)
		{
			int bar = entryRestBars;
			while (bar < bars.count())
			{
				if (noneAudible (bars, stem, bar - entryRestBars, entryRestBars) && allAudible (bars, stem, bar, entryConfirmBars))
				{
					const int end = stretchEnd (bars, stem, bar);
					result.push_back ({ Kind::entry, bar, end, stem });
					bar = end;
				}
				++bar;
			}
		}
		return result;
	}

	std::vector<Gap> findGaps (const Bars& bars)
	{
		if (! bars.hasBeats() || bars.count() == 0)
			return {};
		const auto reference = references (bars);
		const int beats = (int) bars.beatLevel[floorStem].size();
		const auto flags = flagsWhere (0, beats, [&] (int beat) { return floorOutOnBeat (bars, reference, beat); });
		const auto breaks = findBreaks (bars, reference);
		std::vector<Gap> shortOnes;
		for (const auto& run : runs (flags))
		{
			if (run.start <= 0 || run.end >= beats || run.end - run.start > gapMaxBeats)
				continue;
			const bool inABreak = std::any_of (breaks.begin(), breaks.end(), [&] (const Passage& p)
			{
				return p.start * beatsPerBar < run.end && run.start < p.end * beatsPerBar;
			});
			if (! inABreak)
				shortOnes.push_back ({ run.start, run.end });
		}
		std::set<int> starts;
		for (const auto& gap : shortOnes)
			starts.insert (gap.start);
		std::vector<Gap> result;
		for (const auto& gap : shortOnes)
		{
			bool pattern = false;
			for (const int barsAway : gapPatternBars)
				for (const int sign : { -1, 1 })
					pattern = pattern || starts.count (gap.start + barsAway * beatsPerBar * sign) > 0;
			if (! pattern)
				result.push_back (gap);
		}
		return result;
	}

	void sortByStart (std::vector<Passage>& found)
	{
		std::stable_sort (found.begin(), found.end(), [] (const Passage& a, const Passage& b)
		{
			if (a.start != b.start)
				return a.start < b.start;
			if (a.kind != b.kind)
				return a.kind < b.kind;
			return a.stem < b.stem;
		});
	}

	std::vector<Passage> findPassages (const Bars& bars)
	{
		if (bars.count() == 0)
			return {};
		const auto reference = references (bars);
		const auto breaks = findBreaks (bars, reference);
		const auto returns = findReturns (bars, reference, breaks);
		std::set<int> returnBars;
		for (const auto& p : returns)
			returnBars.insert (p.start);
		auto found = findSolos (bars, reference);
		append (found, findHighs (bars, reference));
		append (found, breaks);
		append (found, returns);
		append (found, findBuilds (bars, returnBars));
		append (found, findFills (bars));
		sortByStart (found);
		return found;
	}

	std::vector<Passage> findAllPassages (const Bars& bars)
	{
		if (bars.count() == 0)
			return {};
		const auto reference = references (bars);
		auto found = findPassages (bars);
		const auto grooves = findGrooves (bars, reference, withKind (found, Kind::brk));
		append (found, grooves);
		append (found, findDropouts (bars, reference, grooves));
		append (found, findEntries (bars));
		append (found, findHats (bars, reference));
		sortByStart (found);
		return found;
	}
}

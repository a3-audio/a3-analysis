// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Rolls.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "Constants.h"

namespace eventrules
{
	namespace
	{
		// Of four values, the lower of the two middle ones.
		template <class T>
		T lowerMedian (std::array<T, beatsPerBar> values)
		{
			std::sort (values.begin(), values.end());
			return values[1];
		}

		std::array<double, beatsPerBar> topsAttacks (const Bars& bars, int bar)
		{
			std::array<double, beatsPerBar> attacks {};
			const auto& perBeat = bars.onsetsPerBeat[topsStem];
			for (int beat = 0; beat < beatsPerBar; ++beat)
			{
				const auto index = (size_t) (bar * beatsPerBar + beat);
				attacks[(size_t) beat] = index < perBeat.size() ? perBeat[index] : 0.0;
			}
			return attacks;
		}

		// An attack in three beats of four at least: the tops play a pulse, so level 0 is quarters, not silence.
		bool pulses (const Bars& bars, int bar)
		{
			return lowerMedian (topsAttacks (bars, bar)) >= 1.0;
		}

		bool insideAny (int bar, const std::vector<Passage>& found, Kind kind)
		{
			return std::any_of (found.begin(), found.end(), [&] (const Passage& p) { return p.kind == kind && p.start <= bar && bar < p.end; });
		}

		bool touchesAGap (int bar, const std::vector<Gap>& gaps)
		{
			return std::any_of (gaps.begin(), gaps.end(), [&] (const Gap& g)
			{
				return g.start < (bar + 1) * beatsPerBar && bar * beatsPerBar < g.end;
			});
		}

		struct Landing
		{
			int bar;       // the bar a roll ending there ends before (exclusive)
			double beat;   // where its stages end
		};

		// Returns and build ends land on their one; a gap on its first beat, in the bar that holds it.
		std::vector<Landing> landings (const std::vector<Passage>& found, const std::vector<Gap>& gaps)
		{
			std::vector<Landing> result;
			for (const auto& p : found)
			{
				if (p.kind == Kind::ret)
					result.push_back ({ p.start, (double) (p.start * beatsPerBar) });
				else if (p.kind == Kind::build)
					result.push_back ({ p.end, (double) (p.end * beatsPerBar) });
			}
			for (const auto& g : gaps)
				result.push_back ({ (g.start + beatsPerBar - 1) / beatsPerBar, (double) g.start });
			std::stable_sort (result.begin(), result.end(), [] (const Landing& a, const Landing& b) { return a.beat < b.beat; });
			return result;
		}

		// The stretches of one level in bars [start, end), as beats, the last one cut at endBeat.
		std::vector<RollStage> stagesOf (const std::vector<int>& levels, int start, int end, double endBeat)
		{
			std::vector<RollStage> stages;
			for (int bar = start; bar < end; ++bar)
			{
				const double from = bar * beatsPerBar, to = std::min (endBeat, (double) ((bar + 1) * beatsPerBar));
				if (to <= from)
					break;
				if (! stages.empty() && stages.back().level == levels[(size_t) bar])
					stages.back().end = to;
				else
					stages.push_back ({ from, to, levels[(size_t) bar] });
			}
			return stages;
		}

		// The roll ending before bar `end`, if the bars before it make one.
		std::optional<Roll> rollEndingAt (int end, const std::vector<int>& levels, const Bars& bars, int groove)
		{
			if (end < 1 || end > bars.count() || ! pulses (bars, end - 1))
				return std::nullopt;
			int start = end - 1;
			while (start > 0 && pulses (bars, start - 1) && levels[(size_t) (start - 1)] <= levels[(size_t) start])
				--start;
			if (end - start < rollMinBars || end - start > rollMaxBars)
				return std::nullopt;
			const int top = levels[(size_t) (end - 1)];
			if (top < rollTopLevelAtLeast || top < groove + rollAboveTheGroove)
				return std::nullopt;
			int steps = 0, biggestStep = 0;
			for (int bar = start + 1; bar < end; ++bar)
			{
				const int step = levels[(size_t) bar] - levels[(size_t) (bar - 1)];
				steps += step > 0 ? 1 : 0;
				biggestStep = std::max (biggestStep, step);
			}
			if (steps < 2 && biggestStep < 2)
				return std::nullopt;
			Roll roll;
			roll.start = start;
			roll.end = end;
			return roll;
		}

		bool overlaps (const Roll& roll, const std::vector<Roll>& found)
		{
			return std::any_of (found.begin(), found.end(), [&] (const Roll& r) { return roll.start < r.end && r.start < roll.end; });
		}

		// How a stage of each level moves the tops: a hop per note value; the height `waves` times in each shot.
		struct StageMove
		{
			Shape shape;
			a3t::NoteValue speed;
			std::optional<float> depth;
			double waves;
		};

		StageMove moveOf (int level)
		{
			static const std::array<StageMove, maxRollLevel + 1> moves { {
				{ Shape::ping, a3t::NoteValue::quarter, std::nullopt, 1.0 },   // 1/4: a place on every hit, readable
				{ Shape::scat, a3t::NoteValue::eighth, 15.0f, 1.0 },           // 1/8: the doubling is the audible step
				{ Shape::scat, a3t::NoteValue::sixteenth, 30.0f, 2.0 },        // 1/16: texture, the space boils
				{ Shape::scat, a3t::NoteValue::thirtySecond, 45.0f, 4.0 },     // 1/32: a hop on every hit, the height doubles
			} };
			return moves[(size_t) std::clamp (level, 0, maxRollLevel)];
		}

		// Stages under rollMinStageBars join the next one; the last one joins the one before it.
		std::vector<RollStage> joinShortStages (std::vector<RollStage> stages)
		{
			const double shortest = rollMinStageBars * beatsPerBar;
			for (size_t i = 0; i < stages.size();)
			{
				if (stages.size() == 1 || stages[i].end - stages[i].start >= shortest)
				{
					++i;
					continue;
				}
				if (i + 1 < stages.size())
					stages[i + 1].start = stages[i].start;
				else
					stages[i - 1].end = stages[i].end;
				stages.erase (stages.begin() + (long) i);
			}
			return stages;
		}
	}

	int rollLevel (double attacksPerBeat)
	{
		return std::clamp ((int) std::lround (std::log2 (std::max (attacksPerBeat, 0.5))), 0, maxRollLevel);
	}

	int barRollLevel (const Bars& bars, int bar)
	{
		const auto attacks = topsAttacks (bars, bar);
		std::array<int, beatsPerBar> levels {};
		for (size_t beat = 0; beat < levels.size(); ++beat)
			levels[beat] = rollLevel (attacks[beat]);
		return lowerMedian (levels);
	}

	int grooveRollLevel (const Bars& bars, const std::vector<Passage>& found, const std::vector<Gap>& gaps)
	{
		std::vector<int> levels;
		for (int bar = 0; bar < bars.count(); ++bar)
			if (! insideAny (bar, found, Kind::brk) && ! insideAny (bar, found, Kind::build) && ! touchesAGap (bar, gaps))
				levels.push_back (barRollLevel (bars, bar));
		if (levels.empty())
			return 0;
		std::sort (levels.begin(), levels.end());
		return levels[(levels.size() - 1) / 2];
	}

	std::vector<Roll> findRolls (const Bars& bars, const std::vector<Passage>& found, const std::vector<Gap>& gaps, double bpm)
	{
		if (! bars.hasOnsets() || bpm <= 0.0)
			return {};
		std::vector<int> levels;
		for (int bar = 0; bar < bars.count(); ++bar)
			levels.push_back (barRollLevel (bars, bar));
		const int groove = grooveRollLevel (bars, found, gaps);
		const double budgetBars = rollBarsPerMinute * bars.count() * beatsPerBar / bpm;
		double usedBars = 0.0;
		std::vector<Roll> rolls;
		for (const auto& landing : landings (found, gaps))
		{
			std::optional<Roll> roll;
			for (const int offset : { 0, -rollLandingToleranceBars, rollLandingToleranceBars })
				if ((roll = rollEndingAt (landing.bar + offset, levels, bars, groove)))
					break;
			if (! roll || overlaps (*roll, rolls) || usedBars + (roll->end - roll->start) > budgetBars)
				continue;
			roll->landingBeat = landing.beat;
			roll->stages = stagesOf (levels, roll->start, roll->end, landing.beat);
			if (roll->stages.empty())
				continue;
			usedBars += roll->end - roll->start;
			rolls.push_back (*roll);
		}
		std::sort (rolls.begin(), rolls.end(), [] (const Roll& a, const Roll& b) { return a.start < b.start; });
		return rolls;
	}

	Roll rollOver (const Bars& bars, int start, int end)
	{
		Roll roll;
		roll.start = start;
		roll.end = end;
		roll.landingBeat = (double) (end * beatsPerBar);
		if (! bars.hasOnsets())
			return roll;
		std::vector<int> levels;
		for (int bar = 0; bar < std::min (end, bars.count()); ++bar)
			levels.push_back (barRollLevel (bars, bar));
		roll.stages = stagesOf (levels, std::max (0, start), std::min (end, bars.count()), roll.landingBeat);
		return roll;
	}

	std::vector<Shot> rollShots (const Roll& roll)
	{
		static constexpr std::array<double, 5> eventBars { 8, 4, 2, 1, 0.5 };
		std::vector<Shot> shots;
		for (const auto& stage : joinShortStages (roll.stages))
		{
			const auto move = moveOf (stage.level);
			double beat = stage.start;
			for (const double length : eventBars)
				while (stage.end - beat >= length * beatsPerBar)
				{
					Shot s { topsStem, beat, move.shape, length, false };
					s.speed = move.speed;
					if (move.depth)
					{
						s.height.depth = move.depth;
						if (move.waves != 1.0)
							s.height.rate = cyclesIn (length, move.waves);
					}
					shots.push_back (s);
					beat += length * beatsPerBar;
				}
		}
		return shots;
	}
}

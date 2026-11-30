// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Rules.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

#include "Constants.h"
#include "Numeric.h"
#include "RuleConstants.h"

namespace eventrules
{
	const char* shapeName (Shape shape)
	{
		static const char* const names[] = { "orbit", "ping", "rise", "scat" };
		return names[(int) shape];
	}

	namespace
	{
		Shot shot (int stem, double beat, Shape shape, double bars, bool reversed = false)
		{
			return Shot { stem, beat, shape, bars, reversed };
		}

		bool isMoving (int stem)
		{
			return std::find (movingStems.begin(), movingStems.end(), stem) != movingStems.end();
		}

		// SHORTEST_BARS: shorter is no move.
		double shortestBars (Shape shape)
		{
			switch (shape)
			{
				case Shape::orbit: return orbitLaps[0];
				case Shape::rise: return 1;
				case Shape::scat:
				case Shape::ping: return 0.5;
			}
			return 0.5;
		}

		// PRIORITY (v2): which passage wins a stem when two want it.
		enum Priority { buildPriority = 0, soloPriority = 1, highsPriority = 2, breakPriority = 3, fillPriority = 4 };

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

		// values[index], a negative index counting from the end as in Python.
		double pythonAt (const std::vector<double>& values, int index)
		{
			return values.at ((size_t) (index < 0 ? index + (int) values.size() : index));
		}

		std::pair<double, double> span (const Shot& s)
		{
			return { s.beat, s.beat + beatsPerBar * s.bars };
		}

		bool overlap (const Shot& a, const Shot& b)
		{
			const auto [aStart, aEnd] = span (a);
			const auto [bStart, bEnd] = span (b);
			return aStart < bEnd && bStart < aEnd;
		}

		// The bars a shot covers, at least its first, cut at the track's end.
		std::pair<int, int> coveredBars (const Bars& bars, const Shot& s)
		{
			const int start = (int) floorDiv (s.beat, (double) beatsPerBar);
			return { start, std::min (bars.count(), start + std::max (1, (int) s.bars)) };
		}

		std::optional<double> largestLength (double limit, double shortest)
		{
			std::optional<double> largest;
			for (const double bars : barLengths)
				if (shortest <= bars && bars <= limit)
					largest = bars;
			return largest;
		}

		// (beats a unit, units): the sound is judged in beats where the analysis has them, else in bars.
		std::pair<int, int> soundUnits (const Bars& bars)
		{
			if (bars.hasBeats())
				return { 1, (int) bars.beatLevel[floorStem].size() };
			return { beatsPerBar, bars.count() };
		}

		bool soundsInUnit (const Bars& bars, int stem, int unit, int index)
		{
			return unit == 1 ? soundsOnBeat (bars, stem, index) : sounds (bars, stem, index);
		}

		// The stem is silent for no more than the tolerance in [startBeat, endBeat) and sounds in its last bar.
		bool soundsOver (const Bars& bars, int stem, double startBeat, double endBeat)
		{
			const auto [unit, count] = soundUnits (bars);
			const int first = (int) floorDiv (startBeat, (double) unit);
			const int last = (int) std::ceil (endBeat / unit);
			if (first < 0 || last > count || last <= first)
				return false;
			int silent = 0;
			for (int index = first; index < last; ++index)
				silent += soundsInUnit (bars, stem, unit, index) ? 0 : 1;
			const double tolerance = std::min ((double) (soundToleranceBars * beatsPerBar), soundToleranceShare * (endBeat - startBeat));
			const int lastBar = (int) std::ceil (endBeat / beatsPerBar) - 1;
			return silent <= (int) floorDiv (tolerance, (double) unit) && sounds (bars, stem, lastBar);
		}

		bool soundsThroughBy (SoundRule, const Bars& bars, const Shot& s)
		{
			return soundsThrough (bars, s);
		}

		std::vector<double> shorterLengths (const Shot& s)
		{
			std::vector<double> lengths;
			const double shortest = shortestBars (s.shape);
			const auto keep = [&] (double bars) { if (shortest <= bars && bars < s.bars) lengths.push_back (bars); };
			if (s.shape == Shape::orbit)
				for (const int bars : orbitLaps)
					keep (bars);
			else
				for (const double bars : barLengths)
					keep (bars);
			std::sort (lengths.rbegin(), lengths.rend());
			return lengths;
		}

		// The first bar in [startBar, endBar) where the stem stops sounding, or endBar. A rest of up to
		// bridgeBars with the stem sounding after it does not stop it.
		int soundRunEnd (const Bars& bars, int stem, int startBar, int endBar, int bridgeBars = 0)
		{
			endBar = std::min (endBar, bars.count());
			int bar = startBar;
			while (bar < endBar)
			{
				if (sounds (bars, stem, bar))
				{
					++bar;
					continue;
				}
				int restEnd = bar;
				while (restEnd < bars.count() && restEnd - bar <= bridgeBars && ! sounds (bars, stem, restEnd))
					++restEnd;
				if (restEnd - bar > bridgeBars || restEnd >= bars.count())
					return bar;
				bar = restEnd;
			}
			return endBar;
		}

		double meanLevel (const Bars& bars, int stem, int start, int end)
		{
			return powerSumDb (pythonSlice (bars.level[(size_t) stem], start, end)) - 10 * std::log10 ((double) std::max (1, end - start));
		}

		// A calm passage's laps stop where a build or a return begins inside it.
		int calmEnd (const Passage& passage, const std::vector<Passage>& found)
		{
			int end = passage.end;
			for (const auto& p : found)
				if ((p.kind == Kind::build || p.kind == Kind::ret) && passage.start < p.start && p.start < passage.end)
					end = std::min (end, p.start);
			return end;
		}

		// The loudest of `among` over [start, end); a tie goes to the lower slot.
		template <class Stems>
		int loudestMover (const Bars& bars, int start, int end, const Stems& among)
		{
			int loudest = among[0];
			double loudestLevel = meanLevel (bars, loudest, start, end);
			for (size_t i = 1; i < among.size(); ++i)
			{
				const double level = meanLevel (bars, among[i], start, end);
				if (level > loudestLevel || (level == loudestLevel && among[i] < loudest))
				{
					loudest = among[i];
					loudestLevel = level;
				}
			}
			return loudest;
		}

		// v2's candidate shot: of passage `passage` (its index in the found list), one of `alternatives`.
		struct Candidate
		{
			int priority;
			int passage;
			int alternatives;
			Shot shot;
		};

		struct Plan
		{
			const std::vector<Passage>& found;
			const Bars& bars;
			double bpm;
		};

		// Consecutive laps over the passage, as far as the stem sounds (rests of up to bridgeBars bridged).
		std::vector<Candidate> laps (int stem, int startBar, int endBar, int lap, int priority, int index, const Bars& bars,
									 int bridgeBars = 0)
		{
			std::vector<Candidate> candidates;
			int bar = startBar;
			for (const int lapBars : lapPlan (soundRunEnd (bars, stem, startBar, endBar, bridgeBars) - startBar, lap))
			{
				candidates.push_back ({ priority, index, 1, shot (stem, bar * beatsPerBar, Shape::orbit, lapBars) });
				bar += lapBars;
			}
			return candidates;
		}

		std::vector<Candidate> soloCandidates (int index, const Passage& passage, const Plan& plan)
		{
			if (! isMoving (passage.stem))
				return {};
			return laps (passage.stem, passage.start, calmEnd (passage, plan.found), cruiseLap (plan.bpm), soloPriority, index, plan.bars);
		}

		// The floor stem's one exception: hats alone in a break orbit, slowly.
		std::vector<Candidate> highsCandidates (int index, const Passage& passage, const Plan& plan, int bridgeBars = 0)
		{
			return laps (floorStem, passage.start, calmEnd (passage, plan.found), slowLap (plan.bpm), highsPriority, index,
						 plan.bars, bridgeBars);
		}

		std::vector<Candidate> breakCandidates (int index, const Passage& passage, const Plan& plan)
		{
			const int end = calmEnd (passage, plan.found);
			const int stem = loudestMover (plan.bars, passage.start, end, movingStems);
			return laps (stem, passage.start, end, cruiseLap (plan.bpm), breakPriority, index, plan.bars);
		}

		// A rise of the rising mover into the build's end, and the loudest other mover lapping twice as
		// fast as the cruise through it.
		std::vector<Candidate> buildCandidates (int index, const Passage& passage, const Plan& plan, int bridgeBars = 0)
		{
			const auto& bars = plan.bars;
			const auto rise = [&] (int s) { return pythonAt (bars.level[(size_t) s], passage.end - 1) - pythonAt (bars.level[(size_t) s], passage.start - 1); };
			int stem = movingStems[0];
			double highest = rise (stem);
			for (size_t i = 1; i < movingStems.size(); ++i)
				if (rise (movingStems[i]) > highest)   // a tie goes to the lower slot, the Python's key (rise, -s)
				{
					stem = movingStems[i];
					highest = rise (stem);
				}
			if (highest < buildStemRiseDb)
				return {};
			const auto length = largestLength (std::min (riseMaxBars, passage.end - passage.start), 1);
			if (! length)
				return {};   // a build under a bar: the Python raises here
			const double start = (passage.end - *length) * beatsPerBar;
			std::vector<Candidate> candidates { { buildPriority, index, 1, shot (stem, start, Shape::rise, *length) } };
			std::vector<int> others;
			for (const int s : movingStems)
				if (s != stem)
					others.push_back (s);
			const int lapping = loudestMover (bars, passage.start, passage.end, others);
			const auto lapped = laps (lapping, passage.start, passage.end, energeticLap (plan.bpm), buildPriority, index, bars, bridgeBars);
			candidates.insert (candidates.end(), lapped.begin(), lapped.end());
			return candidates;
		}

		// A ping on the loudest mover, or the next one when that one is busy.
		std::vector<Candidate> fillCandidates (int index, const Passage& passage, const Plan& plan)
		{
			std::vector<int> byLoudness (movingStems.begin(), movingStems.end());
			const auto levelOf = [&] (int s) { return pythonAt (plan.bars.level[(size_t) s], passage.start); };
			std::stable_sort (byLoudness.begin(), byLoudness.end(), [&] (int a, int b)
			{
				return levelOf (a) != levelOf (b) ? levelOf (a) > levelOf (b) : a < b;
			});
			const int beat = passage.start * beatsPerBar + pingBeatInBar;
			std::vector<Candidate> candidates;
			for (const int stem : byLoudness)
				candidates.push_back ({ fillPriority, index, (int) byLoudness.size(), shot (stem, beat, Shape::ping, pingBars) });
			return candidates;
		}

		std::vector<Candidate> candidatesOf (const Plan& plan)
		{
			std::vector<Candidate> result;
			for (int index = 0; index < (int) plan.found.size(); ++index)
			{
				const auto& passage = plan.found[(size_t) index];
				std::vector<Candidate> made;
				switch (passage.kind)
				{
					case Kind::solo: made = soloCandidates (index, passage, plan); break;
					case Kind::highs: made = highsCandidates (index, passage, plan); break;
					case Kind::brk: made = breakCandidates (index, passage, plan); break;
					case Kind::build: made = buildCandidates (index, passage, plan); break;
					case Kind::fill: made = fillCandidates (index, passage, plan); break;
					default: break;
				}
				result.insert (result.end(), made.begin(), made.end());
			}
			return result;
		}

		// Movers always; the floor stem only as an orbit of a highs passage, over bars where it really
		// is highs only (no kick, no bass).
		bool stemMayMove (const Shot& s, bool ofHighs, const Bars& bars)
		{
			if (isMoving (s.stem))
				return true;
			if (s.stem != floorStem || s.shape != Shape::orbit || ! ofHighs)
				return false;
			const auto [first, last] = coveredBars (bars, s);
			for (int bar = first; bar < last; ++bar)
				if (! highsOnly (bars, bar))
					return false;
			return true;
		}

		// Inside the track and clear of the stem's other shots.
		bool fitsItsStem (const Shot& s, const std::vector<Shot>& accepted, double lengthBeats)
		{
			const auto [start, end] = span (s);
			if (start < 0 || end > lengthBeats)
				return false;
			for (const auto& other : accepted)
				if (other.stem == s.stem && (overlap (other, s) || std::fabs (other.beat - s.beat) < minGapBeats))
					return false;
			return true;
		}

		bool fits (const Shot& s, const std::vector<Shot>& accepted, double lengthBeats)
		{
			if (! fitsItsStem (s, accepted, lengthBeats))
				return false;
			if (s.shape != Shape::orbit)
				return true;
			for (const auto& other : accepted)
				if (other.shape == Shape::orbit && overlap (other, s))
					return false;
			return true;
		}

		// Shots in time order, a tie by stem (the Python's sort by (beat, stem), stable).
		void sortByBeatAndStem (std::vector<Shot>& shots)
		{
			std::stable_sort (shots.begin(), shots.end(), [] (const Shot& a, const Shot& b)
			{
				return a.beat != b.beat ? a.beat < b.beat : a.stem < b.stem;
			});
		}

		template <class Keep>
		std::vector<Shot*> orbitsInTimeOrder (std::vector<Shot>& shots, Keep keep)
		{
			std::vector<Shot*> orbits;
			for (auto& s : shots)
				if (s.shape == Shape::orbit && keep (s))
					orbits.push_back (&s);
			std::stable_sort (orbits.begin(), orbits.end(), [] (const Shot* a, const Shot* b) { return a->beat < b->beat; });
			return orbits;
		}

		// v2: every lap turns the other way from the one before it.
		void alternateDirections (std::vector<Shot>& shots)
		{
			const auto orbits = orbitsInTimeOrder (shots, [] (const Shot&) { return true; });
			for (size_t number = 0; number < orbits.size(); ++number)
				orbits[number]->reversed = number % 2 == 1;
		}
	}

	std::vector<Shot> rulesV1 (double lengthBeats)
	{
		constexpr int phraseBeats = phraseBars * beatsPerBar;
		constexpr int movers = (int) movingStems.size();
		std::vector<Shot> shots;
		for (int phrase = 0; (phrase + 1) * phraseBeats <= lengthBeats; ++phrase)
		{
			const int orbitingNext = movingStems[(size_t) (phrase % movers)];
			const int resting = movingStems[(size_t) ((phrase + 1) % movers)];
			const int pingBeat = (phrase + 1) * phraseBeats - beatsPerBar + pingBeatInBar;
			shots.push_back (shot (resting, pingBeat, Shape::ping, pingBars));
			const int nextStart = (phrase + 1) * phraseBeats;
			if (nextStart + orbitBars * beatsPerBar <= lengthBeats)
				shots.push_back (shot (orbitingNext, nextStart, Shape::orbit, orbitBars, floorMod (floorDiv (phrase, 2LL), 2LL) == 1));
		}
		return shots;
	}

	double lapSeconds (double lapBars, double bpm)
	{
		return lapBars * beatsPerBar * 60.0 / bpm;
	}

	namespace
	{
		// The lap whose duration is nearest `seconds` as a ratio; a tie goes to the calmer lap.
		int nearestLap (double bpm, double seconds)
		{
			int best = orbitLaps[0];
			double bestDistance = std::fabs (std::log (lapSeconds (best, bpm) / seconds));
			for (size_t i = 1; i < orbitLaps.size(); ++i)
			{
				const int bars = orbitLaps[i];
				const double distance = std::fabs (std::log (lapSeconds (bars, bpm) / seconds));
				if (distance < bestDistance || (distance == bestDistance && bars > best))
				{
					best = bars;
					bestDistance = distance;
				}
			}
			return best;
		}
	}

	int cruiseLap (double bpm)
	{
		return nearestLap (bpm, lapSecondsTarget);
	}

	int energeticLap (double bpm)
	{
		return std::max (orbitLaps[0], (int) floorDiv ((long long) cruiseLap (bpm), 2LL));
	}

	int slowLap (double bpm)
	{
		return std::max (cruiseLap (bpm), nearestLap (bpm, slowLapSeconds));
	}

	std::vector<int> lapPlan (double passageBars, int lap)
	{
		while (lap > passageBars && lap >= orbitLaps[0])
			lap = (int) floorDiv ((long long) lap, 2LL);   // the first lap: the passage is shorter than the wanted one
		std::vector<int> plan;
		double left = passageBars;
		while (lap >= orbitLaps[0] && left >= lap)
		{
			plan.push_back (lap);
			left -= lap;
			if (left < lap)
				lap = (int) floorDiv ((long long) lap, 2LL);   // into the end: one step faster, and only if that fits
		}
		return plan;
	}

	bool soundsThrough (const Bars& bars, const Shot& s)
	{
		const auto [start, end] = span (s);
		if (! soundsOver (bars, s.stem, start, end))
			return false;
		const int trackEnd = bars.count() * beatsPerBar;
		return start < trackEnd - endGuardBars * beatsPerBar || soundsOver (bars, s.stem, start, trackEnd);
	}

	std::optional<Shot> fitToSound (const Shot& s, const Bars& bars, SoundRule rule)
	{
		if (soundsThroughBy (rule, bars, s))
			return s;
		for (const double length : shorterLengths (s))
		{
			auto shorter = s;
			shorter.bars = length;
			if (soundsThroughBy (rule, bars, shorter))
				return shorter;
		}
		return std::nullopt;
	}

	int overruns (const std::vector<Shot>& shots, const Bars& bars, SoundRule rule)
	{
		int count = 0;
		for (const auto& s : shots)
			count += soundsThroughBy (rule, bars, s) ? 0 : 1;
		return count;
	}

	std::vector<Shot> eventsFromPassages (const std::vector<Passage>& found, const Bars& bars, double lengthBeats, double bpm)
	{
		const Plan plan { found, bars, bpm };
		std::vector<Candidate> candidates;
		for (const auto& c : candidatesOf (plan))
			if (stemMayMove (c.shot, found[(size_t) c.passage].kind == Kind::highs, bars))
				candidates.push_back (c);
		std::stable_sort (candidates.begin(), candidates.end(), [] (const Candidate& a, const Candidate& b)
		{
			if (a.priority != b.priority)
				return a.priority < b.priority;
			if (a.shot.beat != b.shot.beat)
				return a.shot.beat < b.shot.beat;
			return a.passage < b.passage;
		});
		std::vector<Shot> chosen;
		std::set<int> served;
		for (const auto& candidate : candidates)
		{
			if (candidate.alternatives > 1 && served.count (candidate.passage) != 0)
				continue;
			const auto fitted = fitToSound (candidate.shot, bars);
			if (fitted && fits (*fitted, chosen, lengthBeats))
			{
				chosen.push_back (*fitted);
				served.insert (candidate.passage);
			}
		}
		sortByBeatAndStem (chosen);
		alternateDirections (chosen);
		return chosen;
	}

	std::vector<Shot> rulesV2 (double lengthBeats, const Bars& bars, double bpm)
	{
		return eventsFromPassages (findPassages (bars), bars, lengthBeats, bpm);
	}
}

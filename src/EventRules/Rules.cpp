// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Rules.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <tuple>
#include <utility>

#include "Constants.h"
#include "Numeric.h"
#include "RuleConstants.h"
#include "Rolls.h"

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

		bool soundsThroughBy (SoundRule rule, const Bars& bars, const Shot& s)
		{
			return rule == SoundRule::bridged ? soundsThroughBridged (bars, s) : soundsThrough (bars, s);
		}

		// The units in [low, high) where the stem is silent and the rest is not bridged (longer than
		// soundBridgeBars, or not between two sounds).
		class BridgedSilence
		{
		public:
			BridgedSilence (const Bars& bars, int stem, int unit, int count, int first, int last)
			{
				const int bridge = (int) floorDiv ((long long) (soundBridgeBars * beatsPerBar), (long long) unit);
				low = std::max (0, first - bridge - 1);
				const int high = std::min (count, last + bridge + 1);
				std::vector<bool> sounding;
				for (int index = low; index < high; ++index)
					sounding.push_back (soundsInUnit (bars, stem, unit, index));
				silent.assign (sounding.size(), false);
				size_t index = 0;
				while (index < sounding.size())
				{
					if (sounding[index])
					{
						++index;
						continue;
					}
					size_t end = index;
					while (end < sounding.size() && ! sounding[end])
						++end;
					const bool soundBefore = index > 0, soundAfter = end < sounding.size();
					if (! (soundBefore && soundAfter && (int) (end - index) <= bridge))
						std::fill (silent.begin() + (long) index, silent.begin() + (long) end, true);
					index = end;
				}
			}

			bool contains (int index) const
			{
				return index >= low && index - low < (int) silent.size() && silent[(size_t) (index - low)];
			}

		private:
			int low = 0;
			std::vector<bool> silent;
		};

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

	a3t::NoteValue cyclesIn (double lengthBars, double cycles)
	{
		return a3t::noteValueForCycles (lengthBars * beatsPerBar, cycles);
	}

	a3t::NoteValue speedOf (const Shot& shot)
	{
		if (shot.speed)
			return *shot.speed;
		return shot.shape == Shape::orbit ? cyclesIn (shot.bars, 1.0) : a3t::defaultHopRate;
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

	bool soundsThroughBridged (const Bars& bars, const Shot& s)
	{
		const auto units = soundUnits (bars);
		const int unit = units.first, count = units.second;
		const double start = span (s).first, end = span (s).second;
		const auto soundsOverTo = [&] (double spanEnd)
		{
			const int first = (int) floorDiv (start, (double) unit);
			const int last = (int) std::ceil (spanEnd / unit);
			if (first < 0 || last > count || last <= first)
				return false;
			const BridgedSilence silence (bars, s.stem, unit, count, first, last);
			// The silence before the stem's first sound may lead it by up to entryLeadBeats.
			const int leadLimit = first + (int) floorDiv ((long long) entryLeadBeats, (long long) unit);
			int lead = first;
			while (silence.contains (lead) && lead < leadLimit)
				++lead;
			if (lead >= last)
				return false;
			for (int index = lead; index < last; ++index)
				if (silence.contains (index))
					return false;
			return true;
		};
		if (! soundsOverTo (end))
			return false;
		const int trackEnd = bars.count() * beatsPerBar;
		return start < trackEnd - endGuardBars * beatsPerBar || soundsOverTo (trackEnd);
	}

	std::vector<std::pair<int, int>> soundStretches (const Bars& bars, int stem, int minBars)
	{
		std::vector<std::pair<int, int>> stretches;
		int bar = 0;
		while (bar < bars.count())
		{
			if (! sounds (bars, stem, bar))
			{
				++bar;
				continue;
			}
			const int end = soundRunEnd (bars, stem, bar, bars.count(), soundBridgeBars);
			if (end - bar >= minBars)
				stretches.emplace_back (bar, end);
			bar = end;
		}
		return stretches;
	}

	void alternatePerStem (std::vector<Shot>& shots)
	{
		for (int stem = 0; stem < stemCount; ++stem)
		{
			const Shot* before = nullptr;
			for (auto* s : orbitsInTimeOrder (shots, [stem] (const Shot& o) { return o.stem == stem; }))
			{
				const bool chained = before != nullptr && std::fabs (s->beat - span (*before).second) <= chainToleranceBeats;
				s->reversed = chained && ! before->reversed;
				before = s;
			}
		}
	}

	namespace
	{
		// --- v3: a role per slot ---------------------------------------------------------------------

		// The reasons a v3 shot is wished for; ROLE_PRIORITY gives each its rank.
		enum class WishKind { roll, build, highs, hats, entry, vocalCarry, brk, turn, musicCarry, gap, phrase, present };

		int rolePriority (WishKind kind)
		{
			switch (kind)
			{
				case WishKind::roll: return -1;   // v4: a roll is the music's own reason, before any passage's
				case WishKind::build: return 0;
				case WishKind::highs:
				case WishKind::hats: return 1;
				case WishKind::entry:
				case WishKind::vocalCarry: return 2;
				case WishKind::brk: return 3;
				case WishKind::turn: return 4;
				case WishKind::musicCarry: return 5;   // ROLE_PRIORITY's "groove" (5) names no wish
				case WishKind::gap: return 6;
				case WishKind::phrase: return 7;
				case WishKind::present: return 8;
			}
			return 8;
		}

		// OWNING_KINDS: a stem these lap or rise is not carried there.
		bool owns (WishKind kind)
		{
			return kind == WishKind::build || kind == WishKind::highs || kind == WishKind::hats || kind == WishKind::brk;
		}

		// Of the wishes sharing a group (and a kind), only the first that fits is taken. The Python's
		// groups are (index, "ping"), (index, "scat"), (index, "last"), (index, start bar), (index, stem)
		// and a bare index: the named ones are negative tags here, a bar or a stem is itself.
		struct Group
		{
			static constexpr int pingTag = -1, scatTag = -2, lastTag = -3, bareTag = -4;
			bool present = false;
			int index = 0;
			int tag = 0;
		};

		Group group (int index, int tag) { return Group { true, index, tag }; }

		struct Wish
		{
			int priority;
			WishKind kind;
			Group group;
			Shot shot;
		};

		Wish wish (WishKind kind, Group g, const Shot& s) { return Wish { rolePriority (kind), kind, g, s }; }

		struct RolePlan
		{
			const std::vector<Passage>& found;
			const Bars& bars;
			double bpm;
			int offset;
			std::set<double> returnOnes;   // the beats of the returns' ones

			Plan v2() const { return Plan { found, bars, bpm }; }
			bool onAReturn (double beat) const { return returnOnes.count (beat) != 0; }
		};

		// Bars in [start, end) where a phrase starts.
		std::vector<int> phraseStarts (const RolePlan& plan, int start, int end)
		{
			std::vector<int> starts;
			for (int bar = start + (int) floorMod ((long long) (plan.offset - start), (long long) rolePhraseBars); bar < end; bar += rolePhraseBars)
				starts.push_back (bar);
			return starts;
		}

		std::vector<Wish> wishesOf (const std::vector<Candidate>& candidates, WishKind kind)
		{
			std::vector<Wish> wishes;
			for (const auto& c : candidates)
				wishes.push_back (wish (kind, {}, c.shot));
			return wishes;
		}

		Shot ping (int stem, int bar) { return shot (stem, bar * beatsPerBar + pingBeatInBar, Shape::ping, pingBars); }
		Shot scat (int stem, int bar, double bars = accentBars) { return shot (stem, bar * beatsPerBar, Shape::scat, bars); }

		void append (std::vector<Wish>& to, const std::vector<Wish>& from)
		{
			to.insert (to.end(), from.begin(), from.end());
		}

		// A turn (a dropout or a fill): a ping on beat 3 when the pings allow, and a one-bar scat.
		std::vector<Wish> turnWishes (int index, int bar)
		{
			std::vector<Wish> wishes;
			for (const int s : pingStems)
				wishes.push_back (wish (WishKind::turn, group (index, Group::pingTag), ping (s, bar)));
			for (const int s : accentStems)
				wishes.push_back (wish (WishKind::turn, group (index, Group::scatTag), scat (s, bar)));
			return wishes;
		}

		// The loudest mover laps (the music at its slow lap, any other at the cruise); the vocals, when
		// they are not the one lapping, scatter every breakScatEveryBars and accent the break's last bar.
		std::vector<Wish> breakWishesOf (int index, const Passage& passage, const RolePlan& plan)
		{
			const int end = calmEnd (passage, plan.found);
			if (end <= passage.start)
				return {};
			std::vector<int> byLoudness (movingStems.begin(), movingStems.end());
			std::vector<double> levels;
			for (const int s : byLoudness)
				levels.push_back (meanLevel (plan.bars, s, passage.start, end));
			const auto levelOf = [&] (int s) { return levels[(size_t) (s - movingStems[0])]; };
			std::stable_sort (byLoudness.begin(), byLoudness.end(), [&] (int a, int b)
			{
				return levelOf (a) != levelOf (b) ? levelOf (a) > levelOf (b) : a < b;
			});
			const int lapping = byLoudness[0];
			const int lap = lapping == musicStem ? slowLap (plan.bpm) : cruiseLap (plan.bpm);
			auto wishes = wishesOf (laps (lapping, passage.start, end, lap, rolePriority (WishKind::brk), index, plan.bars, soundBridgeBars),
									WishKind::brk);
			std::vector<int> others;
			for (const int s : byLoudness)
				if (s != lapping && std::find (breakScatStems.begin(), breakScatStems.end(), s) != breakScatStems.end())
					others.push_back (s);
			int turn = 0;
			for (int start = passage.start; start < end; start += breakScatEveryBars, ++turn)
			{
				const auto length = largestLength (std::min (breakScatBars, end - start), 1);
				if (others.empty() || ! length)
					continue;
				std::vector<int> inTurn (others.begin() + turn % (int) others.size(), others.end());
				inTurn.insert (inTurn.end(), others.begin(), others.begin() + turn % (int) others.size());
				for (const int s : inTurn)
					wishes.push_back (wish (WishKind::brk, group (index, start), scat (s, start, *length)));
			}
			for (const int s : others)
				wishes.push_back (wish (WishKind::brk, group (index, Group::lastTag), scat (s, passage.end - 1)));
			return wishes;
		}

		// A vocal coming in for vocalEntryBars or longer is carried (carryWishes); a one-bar scat now and
		// then while it sings on. A shorter shot: a ping on beat 3 when the pings allow, else a scat.
		std::vector<Wish> entryWishes (int index, const Passage& passage, const RolePlan& plan)
		{
			if (passage.stem != vocalsStem)
				return {};
			const int start = passage.start;
			if (passage.end - start < vocalEntryBars)
				return { wish (WishKind::entry, group (index, Group::bareTag), ping (vocalsStem, start)),
						 wish (WishKind::entry, group (index, Group::bareTag), scat (vocalsStem, start)) };
			std::vector<Wish> wishes;
			const auto starts = phraseStarts (plan, passage.start + vocalEntryBars, passage.end);
			for (size_t i = 0; i < starts.size(); i += (size_t) vocalScatEveryPhrases)
				wishes.push_back (wish (WishKind::present, {}, scat (vocalsStem, starts[i])));
			return wishes;
		}

		// Under the groove the tops accent the last bar of every topsTurnEveryPhrases-th phrase.
		std::vector<Wish> grooveWishes (const Passage& passage, const RolePlan& plan)
		{
			std::vector<Wish> wishes;
			for (const int start : phraseStarts (plan, passage.start + 1, passage.end + 1))
				if (floorMod (floorDiv ((long long) (start - plan.offset), (long long) rolePhraseBars), (long long) topsTurnEveryPhrases) == 0)
					wishes.push_back (wish (WishKind::phrase, {}, scat (topsStem, start - 1)));
			return wishes;
		}

		// Slow laps from lap to lap without a gap, the last one ending at `end` (or where the stem stops
		// sounding); what is too short for a lap is left at the start.
		std::vector<Wish> backAndForth (int stem, int start, int end, const RolePlan& plan, WishKind kind)
		{
			end = soundRunEnd (plan.bars, stem, start, end, soundBridgeBars);
			const auto plannedLaps = lapPlan (end - start, slowLap (plan.bpm));
			int bar = end;
			for (const int lap : plannedLaps)
				bar -= lap;
			std::vector<Wish> wishes;
			for (const int lap : plannedLaps)
			{
				wishes.push_back (wish (kind, {}, shot (stem, bar * beatsPerBar, Shape::orbit, lap)));
				bar += lap;
			}
			return wishes;
		}

		// The floor's hats alone: as v2 when short, carried through slowly back and forth from hatsMinBars on.
		std::vector<Wish> highsWishes (int index, const Passage& passage, const RolePlan& plan)
		{
			const int end = calmEnd (passage, plan.found);
			if (end - passage.start >= hatsMinBars)
				return backAndForth (floorStem, passage.start, end, plan, WishKind::highs);
			return wishesOf (highsCandidates (index, passage, plan.v2(), soundBridgeBars), WishKind::highs);
		}

		// Hats alone in the tops (the floor out): the tops lap slowly back and forth.
		std::vector<Wish> hatsWishes (const Passage& passage, const RolePlan& plan)
		{
			if (passage.stem < 0 || passage.stem >= stemCount)
				return {};   // a hats passage names its stem; the Python raises without one
			return backAndForth (passage.stem, passage.start, calmEnd (passage, plan.found), plan, WishKind::hats);
		}

		std::vector<Wish> passageWishes (int index, const Passage& passage, const RolePlan& plan)
		{
			switch (passage.kind)
			{
				case Kind::build: return wishesOf (buildCandidates (index, passage, plan.v2(), soundBridgeBars), WishKind::build);
				case Kind::highs: return highsWishes (index, passage, plan);
				case Kind::hats: return hatsWishes (passage, plan);
				case Kind::brk: return breakWishesOf (index, passage, plan);
				case Kind::entry: return entryWishes (index, passage, plan);
				case Kind::groove: return grooveWishes (passage, plan);
				case Kind::dropout:
				case Kind::fill: return turnWishes (index, passage.start);
				default: return {};
			}
		}

		// The parts of [start, end) no span of `taken` covers.
		std::vector<std::pair<int, int>> freeSegments (int start, int end, std::vector<std::pair<int, int>> taken)
		{
			std::sort (taken.begin(), taken.end());
			std::vector<std::pair<int, int>> segments;
			int bar = start;
			for (const auto& [takenStart, takenEnd] : taken)
			{
				if (takenEnd <= bar || takenStart >= end)
					continue;
				if (takenStart > bar)
					segments.emplace_back (bar, takenStart);
				bar = std::max (bar, takenEnd);
			}
			if (bar < end)
				segments.emplace_back (bar, end);
			return segments;
		}

		std::pair<int, int> barSpan (const Shot& s)
		{
			const auto [start, end] = span (s);
			return { (int) floorDiv (start, (double) beatsPerBar), (int) std::ceil (end / beatsPerBar) };
		}

		// Slow laps one after the other from startBeat to endBar, as lapPlan lays them; a lap that would
		// end on the one of a return is halved so the next runs across it instead of starting there.
		std::vector<Shot> chain (int stem, double startBeat, int endBar, int lap, const RolePlan& plan)
		{
			const auto left = [endBar] (double beat) { return (endBar * beatsPerBar - beat) / beatsPerBar; };
			std::vector<Shot> chained;
			double beat = startBeat;
			auto planned = lapPlan (left (beat), lap);
			size_t next = 0;
			while (next < planned.size())
			{
				int bars = planned[next++];
				const bool halved = plan.onAReturn (beat + bars * beatsPerBar) && bars > orbitLaps[0];
				if (halved)
					bars = (int) floorDiv ((long long) bars, 2LL);
				chained.push_back (shot (stem, beat, Shape::orbit, bars));
				beat += bars * beatsPerBar;
				if (halved)
				{
					planned = lapPlan (left (beat), lap);
					next = 0;
				}
			}
			return chained;
		}

		// The stem comes in at `bar`: silent for the soundBridgeBars + 1 bars before it (or since the start).
		bool entering (const Bars& bars, int stem, int bar)
		{
			if (bar <= 0)
				return false;
			for (int b = std::max (0, bar - soundBridgeBars - 1); b < bar; ++b)
				if (sounds (bars, stem, b))
					return false;
			return true;
		}

		// The laps carrying the stem over [startBar, endBar). At an entry the chain starts entryLeadBeats
		// ahead of the first sound (at the first beat at the earliest), unless that is the one of a
		// return or the led first lap does not sound by the bridged rule. Never on the one of a return.
		std::vector<Shot> carryChain (int stem, int startBar, int endBar, const RolePlan& plan, bool entry)
		{
			const int lap = slowLap (plan.bpm);
			double beat = startBar * beatsPerBar;
			if (entry && entering (plan.bars, stem, startBar))
			{
				const double led = std::max (0.0, beat - entryLeadBeats);
				const auto laps = chain (stem, led, endBar, lap, plan);
				if (! plan.onAReturn (led) && ! laps.empty() && soundsThroughBridged (plan.bars, laps[0]))
					return laps;
			}
			if (plan.onAReturn (beat))
				beat += beatsPerBar;
			return chain (stem, beat, endBar, lap, plan);
		}

		// The vocals, then the music, lap slowly through every stretch they sound in, except where a
		// passage (an owning kind among `wishes`) laps or rises them already.
		std::vector<Wish> carryWishes (const RolePlan& plan, const std::vector<Wish>& wishes)
		{
			std::vector<Wish> result;
			for (const auto& [stem, kind] : { std::pair { vocalsStem, WishKind::vocalCarry }, std::pair { musicStem, WishKind::musicCarry } })
			{
				std::vector<std::pair<int, int>> taken;
				for (const auto& w : wishes)
					if (owns (w.kind) && w.shot.stem == stem && (w.shot.shape == Shape::orbit || w.shot.shape == Shape::rise))
						taken.push_back (barSpan (w.shot));
				for (const auto& [start, end] : soundStretches (plan.bars, stem))
					for (const auto& [segmentStart, segmentEnd] : freeSegments (start, end, taken))
						for (const auto& lap : carryChain (stem, segmentStart, segmentEnd, plan, segmentStart == start))
							result.push_back (wish (kind, {}, lap));
			}
			return result;
		}

		// The longest accent not outrunning the gap by more than gapOverrunBeats.
		std::optional<double> gapAccentBars (const Gap& gap)
		{
			std::optional<double> longest;
			for (const double bars : gapAccentLengths)
				if (bars * beatsPerBar <= gap.end - gap.start + gapOverrunBeats)
					longest = std::max (longest.value_or (bars), bars);
			return longest;
		}

		// A CROSS if the pings allow, else a scat: one of the two.
		void accentWishes (std::vector<Wish>& wishes, Group g, int stem, double beat, double bars)
		{
			for (const auto shape : { Shape::ping, Shape::scat })
				wishes.push_back (wish (WishKind::gap, g, shot (stem, beat, shape, bars)));
		}

		// For each mover heard in the gap: the tops accent it from its first beat; the vocals answer
		// gapVocalDelayBeats later. The music's carry runs on across it.
		std::vector<Wish> gapWishes (int index, const Gap& gap, const RolePlan& plan)
		{
			std::vector<Wish> wishes;
			const auto heard = [&] (int stem) { return audibleDuring (plan.bars, stem, gap.start, gap.end); };
			if (heard (topsStem))
				if (const auto bars = gapAccentBars (gap))
					accentWishes (wishes, group (index, topsStem), topsStem, gap.start, *bars);
			if (heard (vocalsStem))
				accentWishes (wishes, group (index, vocalsStem), vocalsStem, gap.start + gapVocalDelayBeats, gapVocalBars);
			return wishes;
		}

		// Another gap within gapGroupEveryBars already got its answer.
		bool gapGroupTooClose (const Wish& w, const std::vector<Gap>& gaps, const std::set<int>& answered)
		{
			if (w.kind != WishKind::gap)
				return false;
			const int index = w.group.index;
			for (const int other : answered)
				if (other != index && std::abs (gaps[(size_t) other].start - gaps[(size_t) index].start) < gapGroupEveryBars * beatsPerBar)
					return true;
			return false;
		}

		// The most orbits running together anywhere in the shot's span, itself included.
		int orbitsAtOnce (const Shot& s, const std::vector<Shot>& accepted)
		{
			if (s.shape != Shape::orbit)
				return 0;
			const auto [start, end] = span (s);
			std::vector<std::pair<double, double>> others;
			for (const auto& o : accepted)
				if (o.shape == Shape::orbit && overlap (o, s))
					others.push_back (span (o));
			std::vector<double> points { start };
			for (const auto& [otherStart, otherEnd] : others)
				if (start < otherStart && otherStart < end)
					points.push_back (otherStart);
			int most = 0;
			for (const double point : points)
			{
				int running = 0;
				for (const auto& [otherStart, otherEnd] : others)
					running += (otherStart <= point && point < otherEnd) ? 1 : 0;
				most = std::max (most, running);
			}
			return 1 + most;
		}

		// Would one more start at `beat` put more than densityMaxPerWindow starts into a window of
		// `window` beats?
		bool crowded (double beat, const std::vector<Shot>& accepted, double window)
		{
			std::vector<double> starts { beat };
			for (const auto& s : accepted)
				starts.push_back (s.beat);
			std::sort (starts.begin(), starts.end());
			for (const double start : starts)
			{
				if (! (start <= beat && beat < start + window))
					continue;
				int inside = 0;
				for (const double b : starts)
					inside += (start <= b && b < start + window) ? 1 : 0;
				if (inside > densityMaxPerWindow)
					return true;
			}
			return false;
		}

		bool fitsTheRoles (const Wish& w, const std::vector<Shot>& accepted, const RolePlan& plan, double lengthBeats)
		{
			const auto& s = w.shot;
			if (plan.onAReturn (s.beat) || ! stemMayMove (s, w.kind == WishKind::highs, plan.bars))
				return false;
			if (! fitsItsStem (s, accepted, lengthBeats))
				return false;
			if (orbitsAtOnce (s, accepted) > maxOrbitsAtOnce)
				return false;
			if (s.shape == Shape::ping)
				for (const auto& o : accepted)
					if (o.shape == Shape::ping && std::fabs (o.beat - s.beat) < pingSpacingBars * beatsPerBar)
						return false;
			return ! crowded (s.beat, accepted, densityWindowSeconds * plan.bpm / 60.0);
		}

		RolePlan rolePlan (const std::vector<Passage>& found, const Bars& bars, double bpm)
		{
			RolePlan plan { found, bars, bpm, phraseOffsetBars, {} };
			for (const auto& p : found)
				if (p.kind == Kind::ret)
					plan.returnOnes.insert (p.start * beatsPerBar);
			return plan;
		}
	}

	std::vector<Shot> eventsFromRoles (const std::vector<Passage>& found, const Bars& bars, double lengthBeats, double bpm,
									   const std::vector<Gap>& gaps, const std::vector<Shot>& rolls)
	{
		const auto plan = rolePlan (found, bars, bpm);
		std::vector<Wish> wishes;
		for (const auto& s : rolls)
			wishes.push_back (wish (WishKind::roll, {}, s));
		for (int index = 0; index < (int) found.size(); ++index)
			append (wishes, passageWishes (index, found[(size_t) index], plan));
		append (wishes, carryWishes (plan, wishes));
		for (int index = 0; index < (int) gaps.size(); ++index)
			append (wishes, gapWishes (index, gaps[(size_t) index], plan));
		// The stronger reason first; wishes of one priority bar by bar, in the order made.
		std::stable_sort (wishes.begin(), wishes.end(), [] (const Wish& a, const Wish& b)
		{
			if (a.priority != b.priority)
				return a.priority < b.priority;
			return floorDiv (a.shot.beat, (double) beatsPerBar) < floorDiv (b.shot.beat, (double) beatsPerBar);
		});
		std::vector<Shot> accepted;
		std::set<std::tuple<WishKind, int, int>> takenGroups;
		std::set<int> answeredGaps;
		for (auto w : wishes)
		{
			if (w.group.present && takenGroups.count ({ w.kind, w.group.index, w.group.tag }) != 0)
				continue;
			if (gapGroupTooClose (w, gaps, answeredGaps))
				continue;
			const auto fitted = fitToSound (w.shot, bars, SoundRule::bridged);
			if (! fitted)
				continue;
			w.shot = *fitted;
			if (! fitsTheRoles (w, accepted, plan, lengthBeats))
				continue;
			accepted.push_back (w.shot);
			if (w.group.present)
				takenGroups.insert ({ w.kind, w.group.index, w.group.tag });
			if (w.kind == WishKind::gap)
				answeredGaps.insert (w.group.index);
		}
		sortByBeatAndStem (accepted);
		alternatePerStem (accepted);
		return accepted;
	}

	std::vector<Shot> rulesV3 (double lengthBeats, const Bars& bars, double bpm)
	{
		return eventsFromRoles (findAllPassages (bars), bars, lengthBeats, bpm, findGaps (bars));
	}

	std::vector<Shot> rulesV4 (double lengthBeats, const Bars& bars, double bpm)
	{
		const auto found = findAllPassages (bars);
		const auto gaps = findGaps (bars);
		std::vector<Shot> rolls;
		for (const auto& roll : findRolls (bars, found, gaps, bpm))
			for (const auto& s : rollShots (roll))
				rolls.push_back (s);
		return eventsFromRoles (found, bars, lengthBeats, bpm, gaps, rolls);
	}

	bool needsAnalysis (RuleSet rules)
	{
		return rules != RuleSet::v1;
	}

	std::vector<Shot> rulesFor (RuleSet rules, double lengthBeats, const Bars* bars, double bpm)
	{
		if (rules == RuleSet::v1)
			return rulesV1 (lengthBeats);
		if (bars == nullptr)
			return {};
		if (rules == RuleSet::v2)
			return rulesV2 (lengthBeats, *bars, bpm);
		return rules == RuleSet::v4 ? rulesV4 (lengthBeats, *bars, bpm) : rulesV3 (lengthBeats, *bars, bpm);
	}

	namespace detail
	{
		double meanLevel (const Bars& bars, int stem, int start, int end)
		{
			return eventrules::meanLevel (bars, stem, start, end);
		}

		std::vector<Shot> breakWishes (int index, const Passage& passage, const std::vector<Passage>& found, const Bars& bars, double bpm)
		{
			std::vector<Shot> shots;
			for (const auto& w : breakWishesOf (index, passage, rolePlan (found, bars, bpm)))
				shots.push_back (w.shot);
			return shots;
		}
	}
}

// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PrepareEvents.h"

#include <algorithm>
#include <cstring>
#include <memory>

#include "A3tAdapter.h"
#include "EventRules/BarsFromWindows.h"
#include "EventRules/BarsOnsets.h"
#include "EventRules/Numeric.h"
#include "EventRules/StemRoles.h"
#include "SectionAnalysis.h"
#include "Sha256.h"
#include "StemEventsFile.h"
#include "StemLevels.h"
#include "StemReader.h"

namespace prepareevents
{
	namespace
	{
		constexpr const char* eventsSuffix = ".a3events.json";
		constexpr double beatsPerBar = 4.0;

		bool aborted (const Progress& progress)
		{
			return progress.shouldAbort && progress.shouldAbort();
		}

		void announce (const Progress& progress, Stage stage)
		{
			if (progress.onStage)
				progress.onStage (stage);
		}

		void settle (PrepareResult& result, Verdict verdict, const juce::String& message)
		{
			result.verdict = verdict;
			result.message = message;
		}

		juce::String skipped (const StemSet& set, const juce::String& why)
		{
			return "skipped " + set.name + ": " + why;
		}

		void settleAborted (PrepareResult& result, const StemSet& set)
		{
			settle (result, Verdict::aborted, set.name + ": aborted, nothing written");
		}

		// prepare_library_set's first checks: a grid, then a length; the length in beats from the grid's
		// first beat, as the Python counts it.
		std::optional<double> lengthInBeats (PrepareResult& result, const StemSet& set, const std::optional<BeatGrid>& grid,
											 juce::AudioFormatManager& formats)
		{
			if (! grid || ! grid->isValid())
			{
				settle (result, Verdict::skippedNoGrid,
						skipped (set, "no grid (not analysed in the app yet, or the file changed since)"));
				return std::nullopt;
			}
			const auto seconds = trackSeconds (set, formats);
			if (! (seconds > 0.0))
			{
				settle (result, Verdict::skippedNoLength, skipped (set, "length not readable from the header"));
				return std::nullopt;
			}
			return (seconds - grid->firstBeat) * grid->bpm / 60.0;
		}

		// The levels, the bars, the passages and the rules: the shots, or false with the verdict set.
		bool compose (PrepareResult& result, const StemSet& set, const BeatGrid& grid, double lengthBeats,
					  const std::string& seedName, const std::vector<eventrules::KeptSlot>& kept, const Options& options,
					  juce::AudioFormatManager& formats, const Progress& progress)
		{
			std::optional<eventrules::Bars> bars;
			if (eventrules::needsAnalysis (options.rules))
			{
				announce (progress, Stage::levels);
				const auto levels = stemlevels::levelsFor (set, formats, options.storeLevels && ! options.dryRun,
														   [&progress] { return aborted (progress); },
														   options.storeA3mkvLevels);
				if (aborted (progress))
				{
					settleAborted (result, set);
					return false;
				}
				if (! levels.windows)
				{
					settle (result, Verdict::skippedNoAnalysis,
							skipped (set, levels.error + "; no analysis, nothing written (--rules v1 needs none)"));
					return false;
				}
				result.levelsDecoded = levels.decoded;

				announce (progress, Stage::bars);
				// int(length_beats // 4): a first beat after the end gives no bar, not a negative count.
				const auto barCount = (int) std::max (0.0, eventrules::floorDiv (lengthBeats, beatsPerBar));
				bars = eventrules::barsFromWindows (*levels.windows, grid.bpm, grid.firstBeat, barCount);
				// v4 only: the attacks per beat, from the section analysis (the levels file stays the Python's). Where
				// that cannot be measured the bars have none and v4 plays as v3 does.
				if (options.rules == eventrules::RuleSet::v4)
					if (const auto features = SectionAnalysis::analyse (set, formats, grid, [&progress] { return aborted (progress); }))
						eventrules::attachOnsets (*bars, *features, grid.bpm, grid.firstBeat);
				result.passages = options.rules == eventrules::RuleSet::v2 ? eventrules::findPassages (*bars)
																		   : eventrules::findAllPassages (*bars);
				if (options.rules == eventrules::RuleSet::v3 || options.rules == eventrules::RuleSet::v4)
					result.gaps = eventrules::findGaps (*bars);
			}
			if (aborted (progress))
			{
				settleAborted (result, set);
				return false;
			}

			announce (progress, Stage::rules);
			result.shots = eventrules::prepareShots (seedName, grid.bpm, lengthBeats, options.rules, bars ? &*bars : nullptr,
													 kept, digest::sha256);
			result.bars = bars;
			return true;
		}

		bool sameEvents (const std::vector<stemevents::Event>& a, const std::vector<stemevents::Event>& b)
		{
			return std::equal (a.begin(), a.end(), b.begin(), b.end(), [] (const stemevents::Event& x, const stemevents::Event& y)
			{
				return x.stem == y.stem && x.beat == y.beat && x.shape == y.shape && x.lengthBars == y.lengthBars
					&& x.reversed == y.reversed && x.speed == y.speed && x.seed == y.seed && x.active == y.active
					&& x.origin == y.origin;
			});
		}

		juce::String counted (const PrepareResult& result, const char* handWord)
		{
			return "(" + juce::String (result.handKept) + " hand" + handWord + ", " + juce::String (result.prepared) + " prepared)";
		}
	}

	const char* stageName (Stage stage)
	{
		switch (stage)
		{
			case Stage::levels: return "levels";
			case Stage::bars:   return "bars";
			case Stage::rules:  return "rules";
			case Stage::write:  return "write";
		}
		return "";
	}

	std::string seedNameFor (const juce::File& firstStemFile)
	{
		const auto name = stemevents::fileFor (firstStemFile).getFileName();
		return name.dropLastCharacters ((int) std::strlen (eventsSuffix)).toStdString();
	}

	double trackSeconds (const StemSet& set, juce::AudioFormatManager& formats)
	{
		for (int slot = 0; slot < StemSet::numStems; ++slot)
		{
			if (! set.hasStem (slot))
				continue;
			const std::unique_ptr<juce::AudioFormatReader> reader (createStemReader (set, slot, formats));
			if (reader == nullptr || ! (reader->sampleRate > 0.0))
				return 0.0;
			return (double) reader->lengthInSamples / reader->sampleRate;
		}
		return 0.0;
	}

	std::optional<BeatGrid> gridFor (const StemSet& set, const AnalysisCache& cache, LibraryGrids& grids)
	{
		return grids.find<BeatGrid> (set.firstFile(), cache.find (set));
	}

	PrepareResult prepareShots (const StemSet& set, const std::optional<BeatGrid>& grid, const std::string& seedName,
								const std::vector<eventrules::KeptSlot>& kept, const Options& options,
								juce::AudioFormatManager& formats, const Progress& progress)
	{
		PrepareResult result;
		if (set.numLoaded() == 0)
		{
			settle (result, Verdict::skippedNoStems, skipped (set, "no stem file"));
			return result;
		}
		if (aborted (progress))
		{
			settleAborted (result, set);
			return result;
		}
		const auto lengthBeats = lengthInBeats (result, set, grid, formats);
		if (! lengthBeats || ! compose (result, set, *grid, *lengthBeats, seedName, kept, options, formats, progress))
			return result;
		// What every shot A3 Tunes lays is held to: none where its stem is silent, and the tops neither orbit nor rise.
		result.shots = eventrules::keepToTheStems (std::move (result.shots), result.bars ? &*result.bars : nullptr);
		result.prepared = (int) result.shots.size();
		settle (result, Verdict::ready, set.name + ": " + juce::String (result.prepared) + " prepared");
		return result;
	}

	PrepareResult prepareSet (const StemSet& set, const std::optional<BeatGrid>& grid, const Options& options,
							  juce::AudioFormatManager& formats, const Progress& progress)
	{
		PrepareResult result;
		if (set.numLoaded() == 0)
		{
			settle (result, Verdict::skippedNoStems, skipped (set, "no stem file"));
			return result;
		}
		result.eventsFile = stemevents::fileFor (set.firstFile());
		const auto fileName = result.eventsFile.getFileName();
		if (set.a3mkv)
		{
			settle (result, Verdict::skippedA3mkv, skipped (set, "an .a3mkv keeps its events in its a3t.json, not in " + fileName));
			return result;
		}
		if (aborted (progress))
		{
			settleAborted (result, set);
			return result;
		}
		const auto lengthBeats = lengthInBeats (result, set, grid, formats);
		if (! lengthBeats)
			return result;

		const auto loaded = stemevents::loadStrict (result.eventsFile);
		if (loaded.status == stemevents::Status::damaged || loaded.status == stemevents::Status::newer)
		{
			const auto* status = loaded.status == stemevents::Status::damaged ? "damaged" : "newer";
			settle (result, loaded.status == stemevents::Status::damaged ? Verdict::skippedDamaged : Verdict::skippedNewer,
					skipped (set, juce::String (status) + " events file, left alone (" + fileName + ")"));
			return result;
		}
		const auto& existing = loaded.list.events();
		if (! existing.empty() && ! options.replace)
		{
			settle (result, Verdict::kept, "kept: " + set.name + " already has events; use --replace to redo the prepared ones");
			return result;
		}

		std::vector<stemevents::Event> hand;
		std::vector<eventrules::KeptSlot> handSlots;
		for (const auto& e : existing)
			if (e.origin == stemevents::Origin::hand)
			{
				hand.push_back (e);
				handSlots.push_back ({ e.stem, e.beat });
			}
		if (! compose (result, set, *grid, *lengthBeats, seedNameFor (set.firstFile()), handSlots, options, formats, progress))
			return result;

		if (result.shots.empty() && existing.empty())
		{
			settle (result, Verdict::nothingToPrepare, set.name + ": nothing to prepare");
			return result;
		}

		stemevents::EventList list;
		for (const auto& e : hand)
			result.handKept += list.add (e) == stemevents::EventList::Add::added ? 1 : 0;
		for (const auto& shot : result.shots)
			result.prepared += list.add (toStemEvent (shot)) == stemevents::EventList::Add::added ? 1 : 0;

		if (loaded.status == stemevents::Status::ok && sameEvents (existing, list.events()))
		{
			settle (result, Verdict::unchanged, set.name + ": unchanged " + counted (result, ""));
			return result;
		}
		if (options.dryRun)
		{
			settle (result, Verdict::wouldWrite, set.name + ": would write " + fileName + " " + counted (result, " kept"));
			return result;
		}
		if (aborted (progress))
		{
			settleAborted (result, set);
			return result;
		}

		announce (progress, Stage::write);
		if (! stemevents::save (result.eventsFile, list))
		{
			settle (result, Verdict::writeFailed, skipped (set, "cannot write " + fileName));
			return result;
		}
		const bool removed = list.events().empty();
		settle (result, removed ? Verdict::removed : Verdict::wrote,
				set.name + (removed ? ": removed " : ": wrote ") + fileName + " " + counted (result, " kept"));
		return result;
	}

	stemevents::Event toStemEvent (const eventrules::Shot& shot)
	{
		stemevents::Event e;
		e.stem = shot.stem;
		e.beat = shot.beat;
		switch (shot.shape)
		{
			case eventrules::Shape::orbit: e.shape = motionlite::Shape::orbit; break;
			case eventrules::Shape::ping:  e.shape = motionlite::Shape::ping;  break;
			case eventrules::Shape::rise:  e.shape = motionlite::Shape::rise;  break;
			case eventrules::Shape::scat:  e.shape = motionlite::Shape::scat;  break;
		}
		e.lengthBars = shot.bars;
		e.reversed = shot.reversed;
		e.speed = eventrules::speedOf (shot);
		e.elev.base = shot.height.base;
		e.elev.depth = shot.height.depth;
		e.elev.rate = shot.height.rate;
		e.elev.invert = shot.height.invert;
		e.seed = shot.seed;
		e.active = true;
		e.origin = stemevents::Origin::prepared;
		return e;
	}

	a3t::Event toA3tEvent (const eventrules::Shot& shot)
	{
		return a3tadapter::toA3tShot (toStemEvent (shot));
	}
}

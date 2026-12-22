// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <a3t/Events.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "EventRules/Passages.h"
#include "EventRules/Prepare.h"
#include "EventRules/Rules.h"
#include "LibraryGrids.h"
#include "StemEvents.h"
#include "StemLevelsFile.h"
#include "StemSet.h"
#include "TempoAnalysis.h"

// StemDeck's prepare_events.prepare_library_set in C++: one set's prepared events, from its stems' levels
// (StemLevels.h, through the levels cache outside the library), laid on its grid (barsFromWindows) and run through a
// rule set (eventrules::prepareShots), written to its .a3events.json through stemevents::save.
//
// The file is the DJ's before it is ours:
//   - a damaged file (anything the Python's read_events refuses) or one of a newer version is left
//     alone and reported, with or without `replace`;
//   - a file with any events is kept unless `replace`; `replace` redoes the prepared events only;
//   - hand events (origin "hand") are kept as they are, and no prepared event lands within two beats
//     of one on its stem; with the hand events at most 512 in all;
//   - a replace that leaves no event deletes the file (stemevents::save; the Python writes an empty
//     list instead).
// The levels are read from the set's cache when it holds this set's key, else measured and stored
// there (not in a dry run; an .a3mkv's only through Options::storeA3mkvLevels). Off the message thread: measuring takes a few seconds a set.
namespace prepareevents
{
	struct Options
	{
		eventrules::RuleSet rules = eventrules::RuleSet::v3;   // --rules, v3 the default
		bool replace = false;                                    // --replace
		bool dryRun = false;                                     // --dry-run: writes nothing, not even the levels
		bool storeLevels = true;                                 // measured levels go into the cache file
		// An .a3mkv's cache is the file itself: measured levels go into it through this writer (A³ Tunes' own,
		// stemlevels::A3mkvWriter), and without one they are not stored at all, never beside the file.
		stemlevels::A3mkvWriter storeA3mkvLevels;
	};

	// The steps of a preparation, in this order, each announced as it starts. levels and bars only for
	// the rule sets that read the content (v2, v3); write only when a file is written.
	//   levels  the stems' 0.1 s windows: read from the cache file, or measured (the long one)
	//   bars    the windows laid on the grid, and the passages found in them
	//   rules   the rule set, the seeds, the hand slots and the cap
	//   write   the events file
	enum class Stage { levels, bars, rules, write };
	const char* stageName (Stage);

	struct Progress
	{
		std::function<bool()> shouldAbort;        // asked between the steps and while measuring
		std::function<void (Stage)> onStage;
	};

	enum class Verdict
	{
		ready,               // prepareShots: the shots are made (maybe none)
		wrote,
		removed,             // a replace left no event: the file is gone
		wouldWrite,          // dry run
		unchanged,           // the file already holds exactly these events
		kept,                // a file with events, and no replace
		nothingToPrepare,    // no file, and the rules gave nothing
		skippedNoStems,
		skippedA3mkv,        // an .a3mkv's events live in its a3t.json sidecar, which this does not write
		skippedNoGrid,
		skippedNoLength,
		skippedDamaged,
		skippedNewer,
		skippedNoAnalysis,   // the stems could not be measured
		aborted,
		writeFailed
	};

	struct PrepareResult
	{
		Verdict verdict = Verdict::nothingToPrepare;
		juce::String message;                       // one line, the Python's wording
		juce::File eventsFile;
		int handKept = 0;                           // hand events in the file (written or as it would be)
		int prepared = 0;                           // prepared events in it
		std::vector<eventrules::Shot> shots;        // the prepared shots, seeded, in time order
		std::vector<eventrules::Passage> passages;  // what the rules saw (v2, v3): for an explanation
		std::vector<eventrules::Gap> gaps;          // v3
		std::optional<eventrules::Bars> bars;       // the bars the rules read (v2 on): what rules laid over them judge by
		bool levelsDecoded = false;                 // measured now, not read from the cache file
	};

	// What the seeds are named after: the events file's name without ".a3events.json", i.e. the first
	// stem file's name without its extension ("Song - 1 - drums").
	std::string seedNameFor (const juce::File& firstStemFile);

	// The track's length in seconds, from the audio: the first stem's reader (what the Python reads from
	// its header), whatever a scan stored in the set. 0 if it cannot be read.
	double trackSeconds (const StemSet&, juce::AudioFormatManager&);

	// The set's grid as the library shows it (LibraryGrids): an .a3mkv's own, else the analysis cache's.
	std::optional<BeatGrid> gridFor (const StemSet&, const AnalysisCache&, LibraryGrids&);

	// The prepared shots of a set without its events file (A³ Tunes): kept slots given by the caller,
	// seeds named `seedName`, held to the stems' roles (eventrules::keepToTheStems: none where its stem is silent,
	// the tops neither orbit nor rise). Verdicts: ready, skippedNoStems, skippedNoGrid, skippedNoLength,
	// skippedNoAnalysis, aborted.
	PrepareResult prepareShots (const StemSet&, const std::optional<BeatGrid>&, const std::string& seedName,
								const std::vector<eventrules::KeptSlot>& kept, const Options&, juce::AudioFormatManager&,
								const Progress& = {});

	// prepare_library_set: one set of a library, through its events file.
	PrepareResult prepareSet (const StemSet&, const std::optional<BeatGrid>&, const Options&, juce::AudioFormatManager&,
							  const Progress& = {});

	// A prepared shot as the file and the deck hold it: active, origin prepared, speed x1.
	stemevents::Event toStemEvent (const eventrules::Shot&);
	a3t::Event toA3tEvent (const eventrules::Shot&);
}

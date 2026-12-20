// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A development tool, not a test and not part of the library: the C++ preparation of real sets beside
// StemDeck's Python (prepare_events.py), and the two events files held against each other.
//
//   a3-analysis-compare-prepared prepare <library> --cache <analysis.xml> [--rules v1|v2|v3] [--replace] [--dry-run]
//       every loose set below <library> through prepareevents::prepareSet, the grid from the
//       analysis cache as the Python takes it; one line a set, as the Python prints
//   a3-analysis-compare-prepared compare <a.a3events.json> <b.a3events.json>
//       event by event: identical (every field: stem, beat, shape, bars, reversed, seed, speed,
//       active, origin), and compare_events.matched both ways, strict (same shape) and loose (same
//       kind of move), within 4 bars on the same stem; then the events that differ
#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>

#include "LibraryGrids.h"
#include "PrepareEvents.h"
#include "StemEventsFile.h"
#include "StemSet.h"
#include "TempoAnalysis.h"

namespace
{
	using stemevents::Event;

	const char* shapeName (motionlite::Shape shape)
	{
		const char* const names[] = { "orbit", "ping", "rise", "scat" };
		return names[(int) shape];
	}

	const char* familyOf (motionlite::Shape shape)
	{
		return shape == motionlite::Shape::orbit ? "orbit" : shape == motionlite::Shape::rise ? "rise" : "accent";
	}

	bool identical (const Event& a, const Event& b)
	{
		return a.stem == b.stem && a.beat == b.beat && a.shape == b.shape && a.lengthBars == b.lengthBars
			&& a.reversed == b.reversed && a.seed == b.seed && a.speed == b.speed && a.active == b.active
			&& a.origin == b.origin;
	}

	// compare_events.matched: how many of A's have one of B's on the same stem, of the same shape (strict) or
	// kind of move, starting within 4 bars.
	int matched (const std::vector<Event>& a, const std::vector<Event>& b, bool strict)
	{
		int count = 0;
		for (const auto& x : a)
			for (const auto& y : b)
				if (x.stem == y.stem && std::fabs (x.beat - y.beat) <= 16.0
					&& (strict ? x.shape == y.shape : std::string (familyOf (x.shape)) == familyOf (y.shape)))
				{
					++count;
					break;
				}
		return count;
	}

	std::vector<Event> load (const juce::File& file)
	{
		const auto loaded = stemevents::loadStrict (file);
		if (loaded.status == stemevents::Status::none)
			return {};   // no file: no event
		if (loaded.status != stemevents::Status::ok)
			std::cerr << file.getFullPathName() << ": not a valid events file\n";
		return loaded.list.events();
	}

	std::string describe (const Event& e)
	{
		char line[160];
		std::snprintf (line, sizeof line, "stem %d beat %g %s %g bars%s seed %llu speed %s %s%s", e.stem, e.beat, shapeName (e.shape),
					   e.lengthBars, e.reversed ? " reversed" : "", (unsigned long long) e.seed, a3t::noteValueText (e.speed),
					   e.origin == stemevents::Origin::hand ? "hand" : "prepared", e.active ? "" : " inactive");
		return line;
	}

	int compare (const juce::File& fileA, const juce::File& fileB)
	{
		const auto a = load (fileA), b = load (fileB);
		int same = 0;
		std::vector<Event> onlyA, onlyB;
		for (const auto& x : a)
		{
			const bool found = std::any_of (b.begin(), b.end(), [&] (const Event& y) { return identical (x, y); });
			same += found ? 1 : 0;
			if (! found)
				onlyA.push_back (x);
		}
		for (const auto& y : b)
			if (std::none_of (a.begin(), a.end(), [&] (const Event& x) { return identical (x, y); }))
				onlyB.push_back (y);

		std::printf ("RESULT a=%zu b=%zu identical=%d strictAinB=%d strictBinA=%d looseAinB=%d looseBinA=%d\n", a.size(), b.size(), same,
					 matched (a, b, true), matched (b, a, true), matched (a, b, false), matched (b, a, false));
		for (const auto& e : onlyA)
			std::printf ("  only in A: %s\n", describe (e).c_str());
		for (const auto& e : onlyB)
			std::printf ("  only in B: %s\n", describe (e).c_str());
		return 0;
	}

	int prepare (const juce::File& library, const juce::File& cacheFile, const prepareevents::Options& options)
	{
		juce::AudioFormatManager formats;
		formats.registerBasicFormats();
		const AnalysisCache cache (cacheFile);
		LibraryGrids grids;
		for (const auto& set : StemSet::scanFolder (library, formats))
		{
			const auto start = std::chrono::steady_clock::now();
			const auto result = prepareevents::prepareSet (set, prepareevents::gridFor (set, cache, grids), options, formats);
			const auto seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
			std::printf ("%s   [%.1f s%s]\n", result.message.toRawUTF8(), seconds, result.levelsDecoded ? ", measured" : "");
		}
		return 0;
	}

	int usage()
	{
		std::cerr << "a3-analysis-compare-prepared prepare <library> --cache <analysis.xml> [--rules v1|v2|v3] [--replace] [--dry-run]\n"
					 "a3-analysis-compare-prepared compare <a.a3events.json> <b.a3events.json>\n";
		return 2;
	}
}

int main (int argc, char** argv)
{
	if (argc == 4 && juce::String (argv[1]) == "compare")
		return compare (juce::File (juce::String::fromUTF8 (argv[2])), juce::File (juce::String::fromUTF8 (argv[3])));
	if (argc < 3 || juce::String (argv[1]) != "prepare")
		return usage();

	prepareevents::Options options;
	juce::File cache;
	for (int i = 3; i < argc; ++i)
	{
		const juce::String arg (argv[i]);
		if (arg == "--cache" && i + 1 < argc)
			cache = juce::File (juce::String::fromUTF8 (argv[++i]));
		else if (arg == "--rules" && i + 1 < argc)
		{
			const juce::String rules (argv[++i]);
			options.rules = rules == "v1" ? eventrules::RuleSet::v1 : rules == "v2" ? eventrules::RuleSet::v2 : eventrules::RuleSet::v3;
		}
		else if (arg == "--replace")
			options.replace = true;
		else if (arg == "--dry-run")
			options.dryRun = true;
		else
			return usage();
	}
	if (cache == juce::File())
		return usage();
	return prepare (juce::File (juce::String::fromUTF8 (argv[2])), cache, options);
}

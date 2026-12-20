// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A development tool, not a test and not part of the library: what the event rules see of a set, as text.
//
//   a3-analysis-dump <library> --cache <analysis.xml> [--match <text>] [--rules v1|v2|v3|v4]
//       every loose set below <library> whose first stem file's name contains <text> (all without
//       --match): the bar table (section, attacks per beat and level of each stem, dumptext::barTable),
//       then the shots the rules would prepare (a dry run: nothing is written), with a speed and height where v4's
//       roll finder set them.
#include <juce_audio_formats/juce_audio_formats.h>

#include <array>
#include <cstdio>
#include <iostream>

#include "DumpText.h"
#include "LibraryGrids.h"
#include "PrepareEvents.h"
#include "SectionAnalysis.h"
#include "StemSet.h"

namespace
{
	const char* shapeName (motionlite::Shape shape)
	{
		const char* const names[] = { "orbit", "ping", "rise", "scat" };
		return names[(int) shape];
	}

	std::array<std::string, sections::numStems> namesOf (const StemSet& set)
	{
		std::array<std::string, sections::numStems> names;
		for (size_t s = 0; s < names.size(); ++s)
			names[s] = set.stemNames[s].toStdString();
		return names;
	}

	void dumpSet (const StemSet& set, const std::optional<BeatGrid>& grid, const prepareevents::Options& options,
				  juce::AudioFormatManager& formats)
	{
		std::printf ("== %s\n", set.firstFile().getFileName().toRawUTF8());
		if (! grid || ! grid->isValid())
		{
			std::printf ("no grid: nothing to dump\n");
			return;
		}
		const auto features = SectionAnalysis::analyse (set, formats, *grid);
		if (! features)
		{
			std::printf ("the stems could not be measured\n");
			return;
		}
		const auto names = namesOf (set);
		const auto roles = sections::rolesFor (names);
		std::printf ("%s%s", dumptext::stemLegend (names, roles).c_str(), dumptext::barTable (*features, grid->bpm, grid->firstBeat, roles).c_str());

		const auto result = prepareevents::prepareShots (set, grid, prepareevents::seedNameFor (set.firstFile()), {}, options, formats);
		std::printf ("shots (%zu):\n", result.shots.size());
		for (const auto& shot : result.shots)
		{
			std::printf ("  stem %d beat %7.2f  %-5s %g bars%s", shot.stem, shot.beat, shapeName (shot.shape), shot.bars,
						 shot.reversed ? " reversed" : "");
			if (shot.speed)
				std::printf ("  %s", a3t::noteValueText (*shot.speed));   // rules v4's rolls
			if (shot.height.depth)
				std::printf ("  height +%g %s", (double) *shot.height.depth,
							 shot.height.rate ? a3t::noteValueText (*shot.height.rate) : "once");
			std::printf ("\n");
		}
	}

	int usage()
	{
		std::cerr << "a3-analysis-dump <library> --cache <analysis.xml> [--match <text>] [--rules v1|v2|v3|v4]\n";
		return 2;
	}
}

int main (int argc, char** argv)
{
	if (argc < 2)
		return usage();
	prepareevents::Options options;
	options.dryRun = true;
	options.storeLevels = false;
	juce::File cacheFile;
	juce::String match;
	for (int i = 2; i < argc; ++i)
	{
		const juce::String arg (argv[i]);
		if (arg == "--cache" && i + 1 < argc)
			cacheFile = juce::File (juce::String::fromUTF8 (argv[++i]));
		else if (arg == "--match" && i + 1 < argc)
			match = juce::String::fromUTF8 (argv[++i]);
		else if (arg == "--rules" && i + 1 < argc)
		{
			const juce::String rules (argv[++i]);
			options.rules = rules == "v1" ? eventrules::RuleSet::v1 : rules == "v2" ? eventrules::RuleSet::v2 : rules == "v4" ? eventrules::RuleSet::v4 : eventrules::RuleSet::v3;
		}
		else
			return usage();
	}
	if (cacheFile == juce::File())
		return usage();

	juce::AudioFormatManager formats;
	formats.registerBasicFormats();
	const AnalysisCache cache (cacheFile);
	LibraryGrids grids;
	for (const auto& set : StemSet::scanFolder (juce::File (juce::String::fromUTF8 (argv[1])), formats))
		if (match.isEmpty() || set.firstFile().getFileName().containsIgnoreCase (match))
			dumpSet (set, prepareevents::gridFor (set, cache, grids), options, formats);
	return 0;
}

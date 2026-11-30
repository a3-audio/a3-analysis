// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <juce_core/juce_core.h>

#include <optional>
#include <string>

#include "EventRules/BarsFromWindows.h"
#include "StemSet.h"

// StemDeck's levels cache (stem_analysis.py read_analysis/write_analysis): <name>.a3analysis.json beside
// a set, the whole-dB windows of its four stems under a key of the set's files. Each side reads the
// other's files, so a set the Python analysed gives the C++ the same windows and so the same events.
// The C++ writes the Python's document plus "source": "a3-analysis"; the Python ignores the field.
namespace stemlevels
{
	constexpr int fileVersion = 1;                                   // ANALYSIS_VERSION
	inline constexpr const char* fileSuffix = ".a3analysis.json";    // ANALYSIS_SUFFIX
	inline constexpr const char* sourceName = "a3-analysis";

	// prepare_events.analysis_file_for: beside the set's events file, with its name.
	juce::File fileFor (const juce::File& firstStemFile);
	juce::File fileFor (const StemSet&);

	// prepare_events.cache_key, which is AnalysisCache's key: every slot's name, size and time.
	juce::String keyFor (const StemSet&);

	// The windows stored under `key`; none if the file is missing, damaged, of another version or
	// window, or for other files. As strict as the Python's reader, no stricter.
	std::optional<eventrules::Windows> read (const juce::File&, const juce::String& key);

	// The text written: json.dumps(separators=(",", ":")) of the Python's document, the source last.
	std::string documentFor (const juce::String& key, const eventrules::Windows&);

	// Through a temporary file, so a reader never sees half a document.
	bool write (const juce::File&, const juce::String& key, const eventrules::Windows&);
}

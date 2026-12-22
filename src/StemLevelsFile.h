// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <juce_core/juce_core.h>

#include <functional>
#include <optional>
#include <string>

#include "EventRules/BarsFromWindows.h"
#include "StemSet.h"

// StemDeck's levels cache (stem_analysis.py read_analysis/write_analysis): the whole-dB windows of a set's four stems
// under a key of the set's audio. A loose set keeps it in the cache outside the library (a3t::levelsCacheFor of its
// first stem), never beside its stems: the library holds music only. The C++ writes the Python's document plus
// "source": "a3-analysis"; the Python ignores the field. (StemDeck's Python still keeps its own copy beside the set as
// <name>.a3analysis.json; the C++ no longer reads or writes that one, except a3tunes fold, which takes an .a3mkv's in.)
// An .a3mkv keeps the same document inside the file, as its levels.json attachment (a3t::readLevels), and never a file
// beside it; a3-analysis only reads the file, so a write into it goes through the caller's writer (A3mkvWriter).
namespace stemlevels
{
	constexpr int fileVersion = 1;                                   // ANALYSIS_VERSION
	inline constexpr const char* fileSuffix = ".a3analysis.json";    // ANALYSIS_SUFFIX
	inline constexpr const char* sourceName = "a3-analysis";

	// A loose set's cache: <cacheDir>/levels/<key of the first stem's path>.json (a3t::levelsCacheFor). An .a3mkv keeps
	// its levels inside and has none here.
	juce::File fileFor (const juce::File& firstStemFile);
	juce::File fileFor (const StemSet&);

	// prepare_events.analysis_file_for: beside the set's events file, with its name, where earlier runs kept the cache.
	// Read only by a3tunes fold, which takes an .a3mkv's into the file and moves it out of the library.
	juce::File besideFileFor (const juce::File& firstStemFile);

	// A loose set: prepare_events.cache_key, which is AnalysisCache's key (every slot's name, size and time).
	// An .a3mkv: "a3mkv-" and 16 hex digits of the SHA-256 of its audio as the file declares it (a3t::audioIdentity:
	// uuid, exact length, every track's codec header) and of the tracks the slots read (stems, or the Original). Every
	// rewrite of the file's metadata (an Analyze storing its result, events, a key, tags) copies the audio bit for bit
	// and keeps it; new stems or a file built anew change it. Never the file's time or size, which every rewrite
	// changes. Empty when the file does not read: such a set has no cache.
	juce::String keyFor (const StemSet&);

	// The windows a levels document holds under `key`; none if it does not parse, is of another version or window,
	// or for other files. As strict as the Python's reader, no stricter.
	std::optional<eventrules::Windows> parse (const juce::String& document, const juce::String& key);

	// parse of the file; none if it is missing.
	std::optional<eventrules::Windows> read (const juce::File&, const juce::String& key);

	// The set's own cache under keyFor: an .a3mkv's attachment, a loose set's file in the cache.
	std::optional<eventrules::Windows> read (const StemSet&);

	// The text written: json.dumps(separators=(",", ":")) of the Python's document, the source last.
	std::string documentFor (const juce::String& key, const eventrules::Windows&);

	// Through a temporary file, so a reader never sees half a document; its folder made.
	bool write (const juce::File&, const juce::String& key, const eventrules::Windows&);

	// Stores a levels document in an .a3mkv: an error text, or empty once the file holds it.
	using A3mkvWriter = std::function<juce::String (const juce::File& a3mkv, const std::string& document)>;

	// `windows` as the set's cache under keyFor: a loose set's file in the cache; an .a3mkv's through `a3mkvWriter`
	// (without one, or without a key, it is not stored). An error text, or empty.
	juce::String write (const StemSet&, const eventrules::Windows&, const A3mkvWriter& a3mkvWriter = {});
}

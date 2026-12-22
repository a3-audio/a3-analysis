// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <gtest/gtest.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <TestAudio.h>   // a3-mkv-format's: TempDir

#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <functional>
#include <vector>

#include "EventRules/BarsFromWindows.h"
#include "PrepareEvents.h"
#include "StemEventsFile.h"
#include "StemLevelsFile.h"
#include "StemSet.h"

// test_prepare_events.py's LibraryCase in C++: a scratch library with sets of four small WAVs (the length
// is real, the files stay small), a stored analysis instead of decoding, and the tool's run on one set.
namespace preparefixture
{
	constexpr double bpm = 120.0;
	constexpr double firstBeat = 0.5;
	constexpr double seconds = 400.0;   // 800 beats at 120 bpm
	constexpr int smallRate = 100;
	inline const char* const stemNames[] = { "drums", "bass", "other", "vocals" };

	// wav_file: a mono 8-bit PCM file of silence, `seconds` long.
	inline std::vector<char> wavFile (double lengthSeconds, int rate = smallRate)
	{
		const auto dataSize = (std::uint32_t) (lengthSeconds * rate);
		std::vector<char> out;
		const auto put32 = [&out] (std::uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back ((char) (v >> (8 * i))); };
		const auto put16 = [&out] (std::uint16_t v) { for (int i = 0; i < 2; ++i) out.push_back ((char) (v >> (8 * i))); };
		const auto tag = [&out] (const char* t) { out.insert (out.end(), t, t + 4); };
		tag ("RIFF"); put32 (36 + dataSize); tag ("WAVE");
		tag ("fmt "); put32 (16); put16 (1); put16 (1); put32 ((std::uint32_t) rate); put32 ((std::uint32_t) rate);
		put16 (1); put16 (8);
		tag ("data"); put32 (dataSize);
		out.insert (out.end(), dataSize, (char) 128);
		return out;
	}

	// Windows of 0.1 s from a level per stem and beat (TheToolOnContent.store_analysis by beat); the
	// bright band 20 dB under; before the first beat silence.
	using LevelOfBeat = std::function<int (int stem, int beat)>;
	inline eventrules::Windows windowsOf (double lengthSeconds, double gridBpm, double gridFirstBeat, const LevelOfBeat& level)
	{
		eventrules::Windows windows;
		const auto count = (int) (lengthSeconds / 0.1);
		for (int stem = 0; stem < 4; ++stem)
			for (int index = 0; index < count; ++index)
			{
				const auto beat = ((index + 0.5) * 0.1 - gridFirstBeat) * gridBpm / 60.0;
				const auto value = beat >= 0 ? level (stem, (int) std::floor (beat)) : -90;
				windows.level[(size_t) stem].push_back (value);
				windows.bright[(size_t) stem].push_back (value - 20);
			}
		return windows;
	}

	inline LevelOfBeat byBar (std::function<int (int stem, int bar)> level)
	{
		return [level] (int stem, int beat) { return level (stem, beat / 4); };
	}

	struct Library
	{
		TempDir temp;
		juce::File library = temp.dir.getChildFile ("stems");
		juce::AudioFormatManager formats;
		std::map<juce::String, StemSet> sets;
		std::map<juce::String, std::optional<BeatGrid>> grids;
		eventrules::RuleSet rules = eventrules::RuleSet::v1;   // file safety is about files: bar counting

		Library() { formats.registerBasicFormats(); }

		juce::File folderOf (const juce::String& folder) const { return library.getChildFile (folder); }

		StemSet& makeSet (const juce::String& name, bool grid = true, const juce::String& folder = "Artist/Album",
						  double lengthSeconds = seconds)
		{
			const auto directory = folderOf (folder);
			directory.createDirectory();
			StemSet set;
			set.name = name;
			for (int slot = 0; slot < 4; ++slot)
			{
				const auto file = directory.getChildFile (name + " - " + juce::String (slot + 1) + " - " + stemNames[slot] + ".wav");
				const auto data = wavFile (lengthSeconds);
				file.replaceWithData (data.data(), data.size());
				set.files[(size_t) slot] = file;
			}
			grids[name] = grid ? std::optional<BeatGrid> (BeatGrid { bpm, firstBeat }) : std::nullopt;
			return sets[name] = set;
		}

		juce::File eventsFile (const juce::String& name, const juce::String& folder = "Artist/Album") const
		{
			return folderOf (folder).getChildFile (name + " - 1 - drums.a3events.json");
		}

		// The set's levels: in the cache (stemlevels::fileFor), its folder made so a test can put a file there.
		juce::File analysisFile (const juce::String& name, const juce::String& folder = "Artist/Album") const
		{
			const auto file = stemlevels::fileFor (folderOf (folder).getChildFile (name + " - 1 - drums.wav"));
			file.getParentDirectory().createDirectory();
			return file;
		}

		// The old place beside the set: nothing may lie there now.
		juce::File besideAnalysisFile (const juce::String& name, const juce::String& folder = "Artist/Album") const
		{
			return folderOf (folder).getChildFile (name + " - 1 - drums.a3analysis.json");
		}

		void storeAnalysis (const juce::String& name, const LevelOfBeat& level)
		{
			const auto& set = sets.at (name);
			ASSERT_TRUE (stemlevels::write (stemlevels::fileFor (set), stemlevels::keyFor (set),
											windowsOf (seconds, bpm, firstBeat, level)));
		}

		// A slot whose file is no audio: the length still reads from the first, the levels cannot be measured.
		void spoilLastStem (const juce::String& name)
		{
			sets.at (name).files[3].replaceWithText ("no audio here");
		}

		prepareevents::PrepareResult run (const juce::String& name, prepareevents::Options options = {},
										  const prepareevents::Progress& progress = {})
		{
			options.rules = rules;
			return prepareevents::prepareSet (sets.at (name), grids.at (name), options, formats, progress);
		}

		prepareevents::Options replacing() const
		{
			prepareevents::Options options;
			options.replace = true;
			return options;
		}
	};

	inline std::vector<stemevents::Event> eventsIn (const juce::File& file)
	{
		const auto loaded = stemevents::loadStrict (file);
		EXPECT_EQ (stemevents::Status::ok, loaded.status) << file.getFullPathName();
		return loaded.list.events();
	}

	inline std::vector<stemevents::Event> withOrigin (const std::vector<stemevents::Event>& events, stemevents::Origin origin)
	{
		std::vector<stemevents::Event> result;
		for (const auto& e : events)
			if (e.origin == origin)
				result.push_back (e);
		return result;
	}

	inline bool sameEvent (const stemevents::Event& a, const stemevents::Event& b)
	{
		return a.stem == b.stem && a.beat == b.beat && a.shape == b.shape && a.lengthBars == b.lengthBars
			&& a.reversed == b.reversed && a.speed == b.speed && a.seed == b.seed && a.active == b.active
			&& a.origin == b.origin;
	}

	inline stemevents::Event event (int stem, double beat, motionlite::Shape shape, double bars, stemevents::Origin origin,
									std::uint64_t seed = 9, bool reversed = false, bool active = true,
									std::optional<a3t::NoteValue> speed = std::nullopt)
	{
		stemevents::Event e;
		e.stem = stem;
		e.beat = beat;
		e.shape = shape;
		e.lengthBars = bars;
		e.origin = origin;
		e.seed = seed;
		e.reversed = reversed;
		e.active = active;
		e.speed = speed.value_or (motionlite::defaultSpeed (shape));
		return e;
	}

	// An events file as the Python tests write one: json.dumps of a version-1 document.
	inline void writeEvents (const juce::File& file, const juce::String& eventsJson)
	{
		file.replaceWithText ("{\"version\": 1, \"events\": [" + eventsJson + "]}");
	}
}

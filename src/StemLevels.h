// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "EventRules/BarsFromWindows.h"
#include "StemLevelsFile.h"
#include "StemSet.h"

// The four stems' loudness over time, as StemDeck's stem_analysis.py has ffmpeg measure it, without
// ffmpeg: per stem and window of 0.1 s, the level (RMS, dBFS) and the level above ~4 kHz, whole dB.
//
// ffmpeg's chain is rebuilt filter by filter, so the windows come out as the Python's:
//   mono 0.5 * (L + R)                       aformat=channel_layouts=mono
//   to 16 kHz by swr's resampler             aresample=16000 (Kaiser-windowed sinc, beta 9, cutoff
//                                             0.97 of 8 kHz, 32 zero crossings, mirrored at both ends)
//   the level: that signal                   astats channel 1
//   the high band: two RBJ high-passes,      highpass=f=4000:p=2 twice on channel 2
//     4 kHz, Q 0.707, at 16 kHz
//   windows of 1600 samples, the last short  asetnsamples=n=1600:p=0
//   RMS -> dB printed with 6 decimals,       astats RMS_level, then _whole_db
//     then rounded half to even, -90 floor
// Every filter runs on across the windows, as ffmpeg's do. Offline: a stem takes about a second.
namespace stemlevels
{
	constexpr int decodeRate = 16000;          // DECODE_RATE
	constexpr double highBandHz = 4000.0;      // HIGH_BAND_HZ
	constexpr int windowSamples = 1600;        // DECODE_RATE * WINDOW_SECONDS
	constexpr int silenceDb = -90;             // SILENCE_DB

	struct StemWindows
	{
		std::vector<int> level, bright;
	};

	// _whole_db of the dB astats prints for a window of this mean square.
	int wholeDb (double meanSquare);

	// One stem's windows, fed in blocks of any size at the stem's own rate.
	class Meter
	{
	public:
		explicit Meter (int sampleRate);
		~Meter();
		Meter (const Meter&) = delete;
		Meter& operator= (const Meter&) = delete;

		void add (const float* left, const float* right, int count);
		// The windows of everything added; the meter is spent after either.
		StemWindows finish();
		// Before the rounding: each window's mean square (what astats takes the RMS of).
		struct MeanSquares
		{
			std::vector<double> level, bright;
		};
		MeanSquares finishMeanSquares();

	private:
		struct State;
		std::unique_ptr<State> state;
	};

	// A whole stem from its reader; none if aborted, unreadable or without a sample.
	std::optional<StemWindows> measure (juce::AudioFormatReader&,
										const std::function<bool()>& shouldAbort = [] { return false; });

	// stem_analysis.analyse: the windows from the set's cache (read (StemSet)) if it holds this set's key, else
	// measured slot by slot (an empty slot is empty windows) and, with `write`, stored there (write (StemSet)): an
	// .a3mkv through `a3mkvWriter` into the file, and without one not at all (never a file beside it). A failed write
	// into an .a3mkv still gives the windows, with `error` saying why they were not stored.
	struct Levels
	{
		std::optional<eventrules::Windows> windows;   // none: `error` says why
		bool decoded = false;                         // measured now, not read from the file
		juce::String error;
	};
	Levels levelsFor (const StemSet&, juce::AudioFormatManager&, bool write,
					  const std::function<bool()>& shouldAbort = [] { return false; },
					  const A3mkvWriter& a3mkvWriter = {});
}

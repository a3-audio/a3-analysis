// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A development tool, not a test and not part of the library: the C++ levels against the windows
// StemDeck's Python (stem_analysis.py) stored for the same stems, then rules v3 on both.
//
//   a3-analysis-compare-levels <set dir> [--write-cpp <file>]
//   a3-analysis-compare-levels --raw <stem file>     (the unrounded dB per window, as astats prints them)
//
// <set dir> holds a3mkv/<one .a3mkv> (for its grid and length) and loose/ with the same four stems as
// files, beside which the Python wrote its <name>.a3analysis.json. Reads only; --write-cpp stores the
// C++ windows under the loose set's key in a file of its own, for the Python to read back.
#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <cstdio>
#include <iostream>
#include <memory>

#include "EventRules/Bars.h"
#include "EventRules/BarsFromWindows.h"
#include "EventRules/Constants.h"
#include "EventRules/Numeric.h"
#include "EventRules/Passages.h"
#include "EventRules/Rules.h"
#include "StemLevels.h"
#include "StemLevelsFile.h"
#include "StemReader.h"
#include "StemSet.h"
#include "TrackEvents.h"

namespace
{
	using eventrules::Windows;

	// stem_analysis._high_band_flux, per window.
	std::vector<double> fluxOf (const Windows& w)
	{
		size_t length = 0;
		for (const auto& level : w.level)
			length = std::max (length, level.size());
		std::vector<double> totals (length);
		for (size_t i = 0; i < length; ++i)
		{
			std::vector<double> powers;
			for (const auto& bright : w.bright)
				powers.push_back (eventrules::power (i < bright.size() ? (double) bright[i] : eventrules::silenceDb));
			totals[i] = std::max (eventrules::fluxFloorDb, eventrules::toDb (eventrules::neumaierSum (powers)));
		}
		std::vector<double> flux (length, 0.0);
		for (size_t i = 1; i < length; ++i)
			flux[i] = std::max (0.0, totals[i] - totals[i - 1]);
		return flux;
	}

	struct Diff
	{
		size_t a = 0, b = 0, equal = 0, compared = 0;
		double maxAbs = 0.0, sumAbs = 0.0;
		int histogram[4] {};   // |diff| 0, 1, 2, >2 (whole dB)
		double mean() const { return compared ? sumAbs / (double) compared : 0.0; }
		double share() const { return compared ? 100.0 * (double) equal / (double) compared : 100.0; }
	};

	template <typename T>
	Diff diffOf (const std::vector<T>& a, const std::vector<T>& b)
	{
		Diff d;
		d.a = a.size();
		d.b = b.size();
		d.compared = std::min (a.size(), b.size());
		for (size_t i = 0; i < d.compared; ++i)
		{
			const auto abs = std::abs ((double) a[i] - (double) b[i]);
			d.equal += abs == 0.0 ? 1 : 0;
			d.maxAbs = std::max (d.maxAbs, abs);
			d.sumAbs += abs;
			++d.histogram[abs == 0.0 ? 0 : abs <= 1.0 ? 1 : abs <= 2.0 ? 2 : 3];
		}
		return d;
	}

	const char* family (eventrules::Shape shape)
	{
		switch (shape)
		{
			case eventrules::Shape::orbit: return "orbit";
			case eventrules::Shape::rise: return "rise";
			default: return "accent";   // scat and ping
		}
	}

	// compare_events.matched: A's events with one of B's on the same stem, of the same shape (strict) or
	// kind of move, starting within 4 bars.
	int matched (const std::vector<eventrules::Shot>& a, const std::vector<eventrules::Shot>& b, bool strict)
	{
		int count = 0;
		for (const auto& x : a)
			for (const auto& y : b)
				if (x.stem == y.stem && std::abs (x.beat - y.beat) <= 16.0
					&& (strict ? x.shape == y.shape : std::string (family (x.shape)) == family (y.shape)))
				{
					++count;
					break;
				}
		return count;
	}

	StemSet onlySet (const juce::File& folder, juce::AudioFormatManager& formats)
	{
		const auto sets = StemSet::scanFolder (folder, formats);
		if (sets.size() != 1)
			throw std::runtime_error ("expected one set in " + folder.getFullPathName().toStdString());
		return sets[0];
	}

	Windows measured (const StemSet& set, juce::AudioFormatManager& formats)
	{
		Windows windows;
		for (int slot = 0; slot < StemSet::numStems; ++slot)
		{
			std::unique_ptr<juce::AudioFormatReader> reader (createStemReader (set, slot, formats));
			if (reader == nullptr)
				throw std::runtime_error ("cannot read slot " + std::to_string (slot));
			const auto stem = stemlevels::measure (*reader);
			if (! stem)
				throw std::runtime_error ("no audio in slot " + std::to_string (slot));
			windows.level[(size_t) slot] = stem->level;
			windows.bright[(size_t) slot] = stem->bright;
		}
		return windows;
	}

	std::string passagesText (const std::vector<eventrules::Passage>& passages, eventrules::Kind kind)
	{
		std::string text;
		for (const auto& p : passages)
			if (p.kind == kind)
				text += (text.empty() ? "" : ", ") + std::to_string (p.start + 1) + "-" + std::to_string (p.end);
		return text.empty() ? "none" : text;
	}
}

namespace
{
	int printRaw (const juce::File& file, juce::AudioFormatManager& formats)
	{
		std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
		if (reader == nullptr)
			return 1;
		stemlevels::Meter meter ((int) std::lround (reader->sampleRate));
		constexpr int block = 65536;
		juce::AudioBuffer<float> buffer (2, block);
		for (juce::int64 start = 0; start < reader->lengthInSamples; start += block)
		{
			const auto count = (int) std::min ((juce::int64) block, reader->lengthInSamples - start);
			reader->read (&buffer, 0, count, start, true, true);
			meter.add (buffer.getReadPointer (0), buffer.getReadPointer (reader->numChannels > 1 ? 1 : 0), count);
		}
		const auto squares = meter.finishMeanSquares();
		for (size_t i = 0; i < squares.level.size(); ++i)
			std::printf ("%f %f\n", 10.0 * std::log10 (squares.level[i]), 10.0 * std::log10 (squares.bright[i]));
		return 0;
	}
}

int main (int argc, char** argv)
{
	if (argc == 3 && juce::String (argv[1]) == "--raw")
	{
		juce::AudioFormatManager formats;
		formats.registerBasicFormats();
		return printRaw (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]), formats);
	}
	if (argc < 2)
	{
		std::cerr << "usage: a3-analysis-compare-levels <set dir> [--write-cpp <file>]\n";
		return 2;
	}
	juce::AudioFormatManager formats;
	formats.registerBasicFormats();
	const juce::File dir (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));

	const auto loose = onlySet (dir.getChildFile ("loose"), formats);
	const auto mkv = onlySet (dir.getChildFile ("a3mkv"), formats);
	const auto python = stemlevels::read (stemlevels::besideFileFor (loose.firstFile()), stemlevels::keyFor (loose));
	if (! python)
	{
		std::cerr << "no Python analysis under the loose set's key\n";
		return 1;
	}
	const auto started = juce::Time::getMillisecondCounterHiRes();
	const auto cpp = measured (loose, formats);
	const auto seconds = (juce::Time::getMillisecondCounterHiRes() - started) / 1000.0;
	const auto cppMkv = measured (mkv, formats);
	if (argc >= 4 && juce::String (argv[2]) == "--write-cpp")
		stemlevels::write (juce::File (argv[3]), stemlevels::keyFor (loose), cpp);

	const auto grid = TrackEvents::gridOf (mkv.files[0]);
	if (! grid)
	{
		std::cerr << "the a3mkv has no grid\n";
		return 1;
	}
	const auto lengthBeats = (loose.lengthSeconds - grid->firstBeat) * grid->bpm / 60.0;
	const auto barCount = (int) eventrules::floorDiv (lengthBeats, 4.0);

	std::printf ("## %s\n\n", loose.name.toRawUTF8());
	std::printf ("grid %.4f BPM, first beat %.4f s; %.2f s, %d bars; C++ measured the four stems in %.1f s; "
				 "the a3mkv's stems give the loose files' windows: %s\n\n",
				 grid->bpm, grid->firstBeat, loose.lengthSeconds, barCount, seconds,
				 cpp.level == cppMkv.level && cpp.bright == cppMkv.bright ? "yes" : "NO");

	std::printf ("| stem | windows Py/C++ | level equal | level max/mean |dB| | level |d| 0/1/2/>2 | bright equal | bright max/mean |dB| | bright |d| 0/1/2/>2 |\n");
	std::printf ("|---|---|---|---|---|---|---|---|\n");
	size_t equal = 0, compared = 0;
	for (size_t s = 0; s < 4; ++s)
	{
		const auto l = diffOf (python->level[s], cpp.level[s]);
		const auto b = diffOf (python->bright[s], cpp.bright[s]);
		equal += l.equal + b.equal;
		compared += l.compared + b.compared;
		std::printf ("| %zu | %zu/%zu | %.3f %% | %.0f / %.4f | %d/%d/%d/%d | %.3f %% | %.0f / %.4f | %d/%d/%d/%d |\n", s + 1, l.a, l.b,
					 l.share(), l.maxAbs, l.mean(), l.histogram[0], l.histogram[1], l.histogram[2], l.histogram[3],
					 b.share(), b.maxAbs, b.mean(), b.histogram[0], b.histogram[1], b.histogram[2], b.histogram[3]);
	}
	const auto flux = diffOf (fluxOf (*python), fluxOf (cpp));
	std::printf ("\nall windows (level and bright, 4 stems): %.3f %% equal (%zu of %zu); per-window flux: max |d| %.4f dB, mean %.5f dB\n\n",
				 100.0 * (double) equal / (double) compared, equal, compared, flux.maxAbs, flux.mean());

	const auto barsPy = eventrules::barsFromWindows (*python, grid->bpm, grid->firstBeat, barCount);
	const auto barsCpp = eventrules::barsFromWindows (cpp, grid->bpm, grid->firstBeat, barCount);
	double maxLevel = 0.0, maxBright = 0.0;
	for (size_t s = 0; s < 4; ++s)
		for (int bar = 0; bar < barCount; ++bar)
		{
			maxLevel = std::max (maxLevel, std::abs (barsPy.level[s][(size_t) bar] - barsCpp.level[s][(size_t) bar]));
			maxBright = std::max (maxBright, std::abs (barsPy.bright[s][(size_t) bar] - barsCpp.bright[s][(size_t) bar]));
		}
	const auto barFlux = diffOf (barsPy.flux, barsCpp.flux);
	std::printf ("per bar, max |d|: level %.4f dB, bright %.4f dB, flux %.4f dB (mean %.5f)\n\n", maxLevel, maxBright,
				 barFlux.maxAbs, barFlux.mean());

	const auto passagesPy = eventrules::findAllPassages (barsPy);
	const auto passagesCpp = eventrules::findAllPassages (barsCpp);
	const auto gapsPy = eventrules::findGaps (barsPy);
	const auto gapsCpp = eventrules::findGaps (barsCpp);
	std::printf ("passages Py %zu, C++ %zu, identical: %s; gaps Py %zu, C++ %zu, identical: %s; breaks (bars from 1) Py: %s; C++: %s\n\n",
				 passagesPy.size(), passagesCpp.size(), passagesPy == passagesCpp ? "yes" : "no", gapsPy.size(), gapsCpp.size(),
				 gapsPy == gapsCpp ? "yes" : "no", passagesText (passagesPy, eventrules::Kind::brk).c_str(),
				 passagesText (passagesCpp, eventrules::Kind::brk).c_str());

	const auto eventsPy = eventrules::rulesV3 (lengthBeats, barsPy, grid->bpm);
	const auto eventsCpp = eventrules::rulesV3 (lengthBeats, barsCpp, grid->bpm);
	const auto pct = [] (int n, size_t of) { return of ? 100.0 * n / (double) of : 100.0; };
	const auto looseAB = matched (eventsPy, eventsCpp, false), looseBA = matched (eventsCpp, eventsPy, false);
	const auto strictAB = matched (eventsPy, eventsCpp, true), strictBA = matched (eventsCpp, eventsPy, true);
	std::printf ("rules v3: events Py %zu, C++ %zu, identical lists: %s\n", eventsPy.size(), eventsCpp.size(),
				 eventsPy == eventsCpp ? "yes" : "no");
	std::printf ("loose: Py in C++ %d/%zu (%.1f %%), C++ in Py %d/%zu (%.1f %%); strict: Py in C++ %d/%zu (%.1f %%), C++ in Py %d/%zu (%.1f %%)\n",
				 looseAB, eventsPy.size(), pct (looseAB, eventsPy.size()), looseBA, eventsCpp.size(), pct (looseBA, eventsCpp.size()),
				 strictAB, eventsPy.size(), pct (strictAB, eventsPy.size()), strictBA, eventsCpp.size(), pct (strictBA, eventsCpp.size()));
	std::printf ("key %s\n", stemlevels::keyFor (loose).toRawUTF8());
	return 0;
}

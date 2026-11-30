// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <memory>
#include <numeric>
#include <array>

#include "A3mkvFixture.h"   // makeA3mkv; TempDir and writeTestWav from a3-mkv-format's TestAudio.h
#include "EventRulesGolden.h"
#include "StemLevels.h"
#include "StemLevelsFile.h"
#include "StemSet.h"

// Levels from audio (StemLevels.h): synthetic signals of known level, the windows' layout, the
// decoding of a3-stemdeck/tools/tests/test_stem_analysis.py's Decoding class, and the golden stems
// ffmpeg measured for the Python (tests/golden/levels/audio).

namespace
{
	constexpr double pi = 3.14159265358979323846;

	std::vector<float> tone (int rate, double seconds, double hz, double amplitude)
	{
		std::vector<float> samples ((size_t) std::lround (seconds * rate));
		for (size_t n = 0; n < samples.size(); ++n)
			samples[n] = (float) (amplitude * std::sin (2.0 * pi * hz * (double) n / rate));
		return samples;
	}

	std::vector<float> noise (size_t count, float amplitude, std::uint32_t seed)
	{
		std::vector<float> samples (count);
		for (auto& s : samples)
		{
			seed = seed * 1664525u + 1013904223u;
			s = amplitude * (float) ((double) (seed >> 8) / (double) (1u << 24) * 2.0 - 1.0);
		}
		return samples;
	}

	stemlevels::StemWindows measured (int rate, const std::vector<float>& left, const std::vector<float>& right,
									  size_t block = 4096)
	{
		stemlevels::Meter meter (rate);
		for (size_t start = 0; start < left.size(); start += block)
		{
			const auto count = std::min (block, left.size() - start);
			meter.add (left.data() + start, right.data() + start, (int) count);
		}
		return meter.finish();
	}

	stemlevels::StemWindows measured (int rate, const std::vector<float>& mono)
	{
		return measured (rate, mono, mono);
	}

	// The dB of a sine of this amplitude, after the two 4 kHz high-passes at 16 kHz.
	double highBandDb (double amplitude, double hz)
	{
		const auto w0 = 2.0 * pi * stemlevels::highBandHz / stemlevels::decodeRate;
		const auto alpha = std::sin (w0) / (2.0 * 0.707);
		const auto c = std::cos (w0);
		const auto a0 = 1.0 + alpha;
		const auto z = std::polar (1.0, -2.0 * pi * hz / stemlevels::decodeRate);
		const auto h = ((1.0 + c) / 2.0 - (1.0 + c) * z + (1.0 + c) / 2.0 * z * z) / (a0 - 2.0 * c * z + (1.0 - alpha) * z * z);
		return 20.0 * std::log10 (amplitude / std::sqrt (2.0)) + 2.0 * 20.0 * std::log10 (std::abs (h));
	}

	int count (const std::vector<int>& values, int value)
	{
		return (int) std::count (values.begin(), values.end(), value);
	}

	std::vector<int> above (const std::vector<int>& values, int floor)
	{
		std::vector<int> indices;
		for (size_t i = 0; i < values.size(); ++i)
			if (values[i] > floor)
				indices.push_back ((int) i);
		return indices;
	}

	std::unique_ptr<juce::AudioFormatReader> wavReader (const juce::File& file)
	{
		juce::WavAudioFormat wav;
		return std::unique_ptr<juce::AudioFormatReader> (wav.createReaderFor (file.createInputStream().release(), true));
	}
}

TEST (StemLevels, DigitalSilenceIsTheFloor)
{
	const auto windows = measured (44100, std::vector<float> (44100, 0.0f));
	ASSERT_EQ (10u, windows.level.size());
	EXPECT_EQ (10, count (windows.level, -90));
	EXPECT_EQ (10, count (windows.bright, -90));
}

TEST (StemLevels, ASineAtHalfScaleIsMinusNineInEveryWindow)
{
	const auto windows = measured (44100, tone (44100, 2.0, 1000.0, 0.5));
	ASSERT_EQ (20u, windows.level.size());
	EXPECT_EQ (20, count (windows.level, -9));
}

TEST (StemLevels, AFiveKilohertzToneIsInTheHighBand)
{
	const auto windows = measured (44100, tone (44100, 1.0, 5000.0, 0.5));
	const auto expected = (int) std::lround (highBandDb (0.5, 5000.0));   // -10.6: 1.6 dB under the level
	ASSERT_EQ (10u, windows.level.size());
	for (size_t i = 0; i < windows.level.size(); ++i)
	{
		EXPECT_EQ (-9, windows.level[i]) << i;
		EXPECT_EQ (expected, windows.bright[i]) << i;
	}
}

TEST (StemLevels, AHundredHertzToneIsNotInTheHighBand)
{
	const auto windows = measured (44100, tone (44100, 1.0, 100.0, 0.5));
	EXPECT_EQ (10, count (windows.level, -9));
	EXPECT_LE (windows.bright[0], -60);   // the filters' start
	EXPECT_EQ (9, count ({ windows.bright.begin() + 1, windows.bright.end() }, -90));
}

TEST (StemLevels, TenKilohertzIsAboveTheBand)
{
	// The 16 kHz resample band-limits the level to about 7.5 kHz: -107 dB inside. The mirrored ends
	// put a corner into the sine, heard in the first and last window: ffmpeg 9.0.2 measured
	// -42.69 and -58.35 dB on this signal (as 24-bit WAV).
	const auto windows = measured (44100, tone (44100, 1.0, 10000.0, 0.5));
	ASSERT_EQ (10u, windows.level.size());
	EXPECT_EQ (-43, windows.level.front());
	EXPECT_EQ (-58, windows.level.back());
	EXPECT_EQ (8, count ({ windows.level.begin() + 1, windows.level.end() - 1 }, -90));
}

TEST (StemLevels, AClickLandsInExactlyOneWindow)
{
	std::vector<float> samples (2 * 44100, 0.0f);
	samples[(size_t) (1.05 * 44100)] = 0.9f;
	const auto windows = measured (44100, samples);
	EXPECT_EQ (std::vector<int> { 10 }, above (windows.level, -90));
	EXPECT_EQ (std::vector<int> { 10 }, above (windows.bright, -90));
}

TEST (StemLevels, TheLastWindowIsShort)
{
	const auto windows = measured (44100, tone (44100, 1.03, 1000.0, 0.5));
	ASSERT_EQ (11u, windows.level.size());
	EXPECT_EQ (-9, windows.level.back());
}

TEST (StemLevels, TheWindowCountIsSwrsSampleCountInWindows)
{
	// The samples ffmpeg's aresample gave for these lengths, measured: 1600, 1601, 1600, 16000, 55307.
	struct Case { int rate; size_t samples; size_t windows; };
	for (const auto& c : { Case { 44100, 4410, 1 }, Case { 44100, 4411, 2 }, Case { 48000, 4801, 1 },
						   Case { 48000, 48000, 10 }, Case { 44100, 152440, 35 } })
		EXPECT_EQ (c.windows, measured (c.rate, tone (c.rate, (double) c.samples / c.rate, 440.0, 0.25)).level.size())
			<< c.rate << " " << c.samples;
}

TEST (StemLevels, OutOfPhaseChannelsCancelInTheDownmix)
{
	const auto left = tone (44100, 1.0, 1000.0, 0.5);
	auto right = left;
	for (auto& s : right)
		s = -s;
	const auto windows = measured (44100, left, right);
	EXPECT_EQ (10, count (windows.level, -90));
	EXPECT_EQ (10, count (windows.bright, -90));
}

TEST (StemLevels, OneChannelAloneIsSixDbUnderBoth)
{
	const auto left = tone (44100, 1.0, 1000.0, 0.5);
	const auto windows = measured (44100, left, std::vector<float> (left.size(), 0.0f));
	EXPECT_EQ (10, count (windows.level, -15));   // 0.5 * (L + R): -9.03 - 6.02
}

TEST (StemLevels, FortyFourAndFortyEightKilohertzGiveTheSameWindows)
{
	for (const auto hz : { 1000.0, 5000.0 })
	{
		const auto at44 = measured (44100, tone (44100, 1.0, hz, 0.5));
		const auto at48 = measured (48000, tone (48000, 1.0, hz, 0.5));
		ASSERT_EQ (10u, at44.level.size());
		EXPECT_EQ (at44.level, at48.level) << hz;
		EXPECT_EQ (at44.bright, at48.bright) << hz;
	}
}

TEST (StemLevels, TheFiltersRunOnAcrossTheWindows)
{
	// A filter started afresh in each window would add its start to every one: tens of dB here.
	const auto windows = measured (44100, tone (44100, 2.0, 1000.0, 0.5));
	const auto steady = (int) std::lround (highBandDb (0.5, 1000.0));
	ASSERT_EQ (20u, windows.bright.size());
	for (size_t i = 1; i + 1 < windows.bright.size(); ++i)
		EXPECT_EQ (steady, windows.bright[i]) << i;
}

TEST (StemLevels, TheBlockSizeChangesNothing)
{
	const auto left = noise (44100 + 1234, 0.3f, 7);
	const auto right = noise (44100 + 1234, 0.2f, 11);
	const auto whole = measured (44100, left, right, left.size());
	ASSERT_EQ (11u, whole.level.size());
	EXPECT_TRUE (above (whole.level, -90).size() == 11u);
	for (const size_t block : { (size_t) 1, (size_t) 7, (size_t) 4096 })
	{
		const auto blocks = measured (44100, left, right, block);
		EXPECT_EQ (whole.level, blocks.level) << block;
		EXPECT_EQ (whole.bright, blocks.bright) << block;
	}
}

TEST (StemLevels, WholeDbIsWhatThePythonMakesOfAstatsText)
{
	const auto ms = [] (double db) { return std::pow (10.0, db / 10.0); };
	EXPECT_EQ (-90, stemlevels::wholeDb (0.0));                        // astats prints -inf
	EXPECT_EQ (-90, stemlevels::wholeDb (std::nan ("")));
	EXPECT_EQ (-90, stemlevels::wholeDb (ms (-120.0)));
	EXPECT_EQ (-90, stemlevels::wholeDb (ms (-89.5)));                 // half to even
	EXPECT_EQ (-10, stemlevels::wholeDb (ms (-9.5)));
	EXPECT_EQ (-10, stemlevels::wholeDb (ms (-10.5)));
	// Printed with 6 decimals these become ties, which go to the even neighbour, not the nearer one.
	EXPECT_EQ (-12, stemlevels::wholeDb (ms (-11.4999996)));
	EXPECT_EQ (-10, stemlevels::wholeDb (ms (-10.5000004)));
	EXPECT_EQ (-11, stemlevels::wholeDb (ms (-11.4999)));
	EXPECT_EQ (4, stemlevels::wholeDb (ms (3.5)));
	EXPECT_EQ (0, stemlevels::wholeDb (ms (-0.5)));
}

TEST (StemLevels, TheGoldenStemsGiveThePythonsWindows)
{
	const auto audio = juce::File (A3_ANALYSIS_GOLDEN_DIR).getChildFile ("levels/audio");
	const auto document = golden::load ("levels/levels.json");
	int stems = 0;
	for (const auto& set : *document["audio"].getArray())
	{
		const auto python = stemlevels::read (audio.getChildFile (set["cache"].toString()), "golden");
		ASSERT_TRUE (python.has_value()) << set["set"].toString();
		for (int slot = 0; slot < StemSet::numStems; ++slot)
		{
			const auto& file = set["files"][slot];
			if (file.isVoid())
			{
				EXPECT_TRUE (python->level[(size_t) slot].empty());
				continue;
			}
			auto reader = wavReader (audio.getChildFile (file.toString()));
			ASSERT_NE (nullptr, reader);
			const auto windows = stemlevels::measure (*reader);
			ASSERT_TRUE (windows.has_value());
			EXPECT_EQ (python->level[(size_t) slot], windows->level) << file.toString();
			EXPECT_EQ (python->bright[(size_t) slot], windows->bright) << file.toString();

			auto again = wavReader (audio.getChildFile (file.toString()));
			stemlevels::Meter meter ((int) again->sampleRate);
			juce::AudioBuffer<float> buffer (2, (int) again->lengthInSamples);
			again->read (&buffer, 0, (int) again->lengthInSamples, 0, true, true);
			meter.add (buffer.getReadPointer (0), buffer.getReadPointer (1), buffer.getNumSamples());
			const auto squares = meter.finishMeanSquares();
			const auto& raw = set["raw"][slot];
			ASSERT_EQ ((size_t) raw["level"].size(), squares.level.size());
			for (size_t i = 0; i < squares.level.size(); ++i)
			{
				EXPECT_NEAR (raw["level"][(int) i].toString().getDoubleValue(), 10.0 * std::log10 (squares.level[i]), 1e-3)
					<< file.toString() << " level " << i;
				EXPECT_NEAR (raw["bright"][(int) i].toString().getDoubleValue(), 10.0 * std::log10 (squares.bright[i]), 1e-3)
					<< file.toString() << " bright " << i;
			}
			++stems;
		}
	}
	EXPECT_EQ (5, stems);
}

// test_stem_analysis.py, class Decoding (same names, CamelCase), through levelsFor.
namespace
{
	struct Decoding : ::testing::Test
	{
		TempDir temp;
		juce::AudioFormatManager formats;
		void SetUp() override { formats.registerBasicFormats(); }

		StemSet setOf (std::initializer_list<juce::File> files)
		{
			StemSet set;
			size_t slot = 0;
			for (const auto& f : files)
				set.files[slot++] = f;
			return set;
		}
	};
}

TEST_F (Decoding, ATwoSecondToneDecodesToItsLevelWindowByWindow)
{
	const auto file = writeTestWav (temp.dir, "tone.wav", 16000, 1, 16, 32000, 500.0);   // sine at 0.5: -9 dBFS
	auto reader = wavReader (file);
	const auto windows = stemlevels::measure (*reader);
	ASSERT_TRUE (windows.has_value());
	EXPECT_EQ (20u, windows->level.size());
	for (const auto v : windows->level)
		EXPECT_LE (std::abs (v + 9), 1);
	for (const auto v : windows->bright)
		EXPECT_LT (v, -40);   // 500 Hz has no high band
}

TEST_F (Decoding, AFileThatDoesNotDecodeIsAnError)
{
	const auto broken = temp.dir.getChildFile ("S - 1 - x.wav");
	broken.replaceWithText ("RIFF nothing here");
	const auto set = setOf ({ broken });
	const auto levels = stemlevels::levelsFor (set, formats, true);
	EXPECT_FALSE (levels.windows.has_value());
	EXPECT_TRUE (levels.error.isNotEmpty());
	EXPECT_FALSE (stemlevels::fileFor (set).exists());
}

TEST_F (Decoding, AnalyseDecodesOnceAndThenReadsTheCache)
{
	StemSet set;
	for (int slot = 0; slot < 4; ++slot)
		set.files[(size_t) slot] = writeTestWav (temp.dir, "S - " + juce::String (slot + 1) + " - x.wav", 44100, 2, 16, 44100, 250.0);
	const auto first = stemlevels::levelsFor (set, formats, true);
	ASSERT_TRUE (first.windows.has_value()) << first.error;
	EXPECT_TRUE (first.decoded);
	EXPECT_TRUE (stemlevels::fileFor (set).existsAsFile());
	const auto again = stemlevels::levelsFor (set, formats, true);
	ASSERT_TRUE (again.windows.has_value());
	EXPECT_FALSE (again.decoded);
	EXPECT_EQ (first.windows->level, again.windows->level);
	EXPECT_EQ (first.windows->bright, again.windows->bright);
}

TEST_F (Decoding, AnalyseWithoutWriteLeavesNoFile)
{
	const auto set = setOf ({ writeTestWav (temp.dir, "S.wav", 44100, 2, 16, 44100, 250.0) });
	const auto levels = stemlevels::levelsFor (set, formats, false);
	ASSERT_TRUE (levels.windows.has_value());
	EXPECT_FALSE (stemlevels::fileFor (set).exists());
}

TEST_F (Decoding, AnEmptySlotIsEmptyWindows)
{
	StemSet set;
	set.files[2] = writeTestWav (temp.dir, "S - 3 - x.wav", 44100, 2, 16, 44100, 250.0);
	const auto levels = stemlevels::levelsFor (set, formats, false);
	ASSERT_TRUE (levels.windows.has_value());
	for (const auto slot : { 0, 1, 3 })
	{
		EXPECT_TRUE (levels.windows->level[(size_t) slot].empty());
		EXPECT_TRUE (levels.windows->bright[(size_t) slot].empty());
	}
	EXPECT_EQ (10u, levels.windows->level[2].size());
}

TEST_F (Decoding, AStoredAnalysisOfTheSameFilesIsUsedAsItIs)
{
	const auto set = setOf ({ writeTestWav (temp.dir, "S.wav", 44100, 2, 16, 44100, 250.0) });
	eventrules::Windows stored;
	stored.level[0] = { -1, -2, -3 };
	stored.bright[0] = { -4, -5, -6 };
	ASSERT_TRUE (stemlevels::write (stemlevels::fileFor (set), stemlevels::keyFor (set), stored));
	const auto levels = stemlevels::levelsFor (set, formats, true);
	ASSERT_TRUE (levels.windows.has_value());
	EXPECT_FALSE (levels.decoded);
	EXPECT_EQ (stored.level, levels.windows->level);
}

TEST_F (Decoding, AnAbortedAnalysisGivesNothingAndWritesNothing)
{
	const auto set = setOf ({ writeTestWav (temp.dir, "S.wav", 44100, 2, 16, 44100, 250.0) });
	const auto levels = stemlevels::levelsFor (set, formats, true, [] { return true; });
	EXPECT_FALSE (levels.windows.has_value());
	EXPECT_FALSE (stemlevels::fileFor (set).exists());
}

TEST_F (Decoding, AnA3mkvIsMeasuredStemByStemNotItsOriginal)
{
	makeA3mkv (temp, "lib/Track.a3mkv", {}, 2.0);
	const auto sets = StemSet::scanFolder (temp.dir.getChildFile ("lib"), formats);
	ASSERT_EQ (1u, sets.size());
	ASSERT_TRUE (sets[0].a3mkv);
	const auto levels = stemlevels::levelsFor (sets[0], formats, false);
	ASSERT_TRUE (levels.windows.has_value()) << levels.error;
	for (size_t slot = 0; slot < 4; ++slot)
	{
		ASSERT_EQ (20u, levels.windows->level[slot].size()) << slot;
		EXPECT_EQ (20, count (levels.windows->level[slot], -9)) << slot;   // each stem a sine at 0.5
	}
	// The stems are sines at 220, 330, 440 and 550 Hz: nothing above 4 kHz, the brightest the highest.
	EXPECT_LT (levels.windows->bright[0][5], levels.windows->bright[3][5]);
}

namespace
{
	bool haveFfmpeg()
	{
		juce::ChildProcess probe;
		return probe.start ("ffmpeg -version", 0) && probe.waitForProcessToFinish (10000) && probe.getExitCode() == 0;
	}
}

TEST_F (Decoding, AnNiFileDecodesEachStemFromItsOwnTrack)
{
	if (! haveFfmpeg())
		GTEST_SKIP() << "ffmpeg is not installed: it makes the NI file";
	// Master on track 0 (loudest), then the four stems at levels in no order.
	const auto file = temp.dir.getChildFile ("Song.stem.mp4");
	juce::StringArray args { "ffmpeg", "-nostdin", "-v", "error", "-y" };
	for (const auto* volume : { "0.9", "0.05", "0.4", "0.1", "0.2" })
		args.addArray ({ "-f", "lavfi", "-i", juce::String ("sine=f=500:d=1:sample_rate=44100,volume=") + volume });
	for (int t = 0; t < 5; ++t)
		args.addArray ({ "-map", juce::String (t) + ":a" });
	args.addArray ({ "-c:a", "aac", "-f", "mp4", file.getFullPathName() });
	juce::ChildProcess make;
	ASSERT_TRUE (make.start (args, 0) && make.waitForProcessToFinish (60000) && make.getExitCode() == 0);

	const auto sets = StemSet::scanFolder (temp.dir, formats);
	ASSERT_EQ (1u, sets.size());
	ASSERT_TRUE (sets[0].niStems);
	const auto levels = stemlevels::levelsFor (sets[0], formats, false);
	ASSERT_TRUE (levels.windows.has_value()) << levels.error;
	std::array<double, 4> means {};
	for (size_t slot = 0; slot < 4; ++slot)
	{
		const auto& level = levels.windows->level[slot];
		ASSERT_GE (level.size(), 8u);
		means[slot] = std::accumulate (level.begin() + 2, level.begin() + 8, 0.0) / 6.0;
	}
	std::array<int, 4> order { 0, 1, 2, 3 };
	std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return means[(size_t) a] > means[(size_t) b]; });
	EXPECT_EQ ((std::array<int, 4> { 1, 3, 2, 0 }), order);
	EXPECT_GT (means[1] - means[0], 15.0);   // 0.4 against 0.05: 18 dB
}

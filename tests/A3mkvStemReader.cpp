// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "A3mkvFixture.h"
#include "A3mkvStemReader.h"
#include "StemReader.h"
#include "StemSet.h"

#include <a3t/Audio.h>

#include <algorithm>
#include <limits>
#include <utility>

#include <vector>

// The fixture's stem s is a stereo sine at 220 + 110 s Hz, 2 s at 44.1 kHz.
namespace
{
constexpr int rate = 44100;

struct A3mkvStemReaderTest : ::testing::Test
{
	TempDir temp;
	juce::File file = makeA3mkv (temp, "set.a3mkv");

	static std::vector<std::vector<float>> readAll (juce::AudioFormatReader& reader, juce::int64 start, int num)
	{
		juce::AudioBuffer<float> buffer (2, num);
		EXPECT_TRUE (reader.read (&buffer, 0, num, start, true, true));
		std::vector<std::vector<float>> out (2);
		for (int c = 0; c < 2; ++c)
			out[(size_t) c].assign (buffer.getReadPointer (c), buffer.getReadPointer (c) + num);
		return out;
	}

	// What the library's decoder gives for audio track `track`, straight.
	std::vector<std::vector<float>> direct (int track, juce::int64 start, int num)
	{
		auto decoder = a3t::TrackDecoder::open (file, track);
		EXPECT_NE (decoder, nullptr);
		std::vector<std::vector<float>> out (2, std::vector<float> ((size_t) num, 0.0f));
		if (start > 0)
			EXPECT_TRUE (decoder->seek (start));
		float* planes[2] = { out[0].data(), out[1].data() };
		decoder->read (planes, num);
		return out;
	}

	static double frequencyOf (const std::vector<float>& left)
	{
		int crossings = 0;
		for (size_t i = 1; i < left.size(); ++i)
			crossings += (left[i - 1] < 0.0f && left[i] >= 0.0f) ? 1 : 0;
		return crossings * (double) rate / (double) left.size();
	}
};
}

TEST_F (A3mkvStemReaderTest, ReadsTheRightStemTrack)
{
	auto reader = A3mkvStemReader::open (file, 2);
	ASSERT_NE (reader, nullptr);
	EXPECT_NEAR (frequencyOf (readAll (*reader, 1000, 20000)[0]), 220.0 + 110.0 * 2, 6.0);
	EXPECT_EQ (readAll (*reader, 0, 3000), direct (3, 0, 3000));
	auto first = A3mkvStemReader::open (file, 0);
	ASSERT_NE (first, nullptr);
	EXPECT_NEAR (frequencyOf (readAll (*first, 1000, 20000)[0]), 220.0, 6.0);   // not the Original's 440
}

TEST_F (A3mkvStemReaderTest, SequentialReadsEqualOneBigRead)
{
	auto reader = A3mkvStemReader::open (file, 1);
	ASSERT_NE (reader, nullptr);
	const auto whole = readAll (*reader, 0, 20000);
	std::vector<std::vector<float>> pieces (2);
	for (juce::int64 at = 0; at < 20000; at += 1000)
	{
		const auto piece = readAll (*reader, at, 1000);
		for (int c = 0; c < 2; ++c)
			pieces[(size_t) c].insert (pieces[(size_t) c].end(), piece[(size_t) c].begin(), piece[(size_t) c].end());
	}
	EXPECT_EQ (pieces, whole);
}

TEST_F (A3mkvStemReaderTest, RandomAccessEqualsSequential)
{
	auto reader = A3mkvStemReader::open (file, 3);
	ASSERT_NE (reader, nullptr);
	const juce::int64 length = reader->lengthInSamples;
	for (const juce::int64 target : { (juce::int64) 50000, (juce::int64) 0, (juce::int64) 3968, (juce::int64) 3969,
									  (juce::int64) 70000, length - 1 })
	{
		const auto num = (int) juce::jmin ((juce::int64) 500, length - target);
		EXPECT_EQ (readAll (*reader, target, num), direct (4, target, num)) << "at " << target;
	}
}

TEST_F (A3mkvStemReaderTest, ReadPastTheEndIsZeroFilled)
{
	auto reader = A3mkvStemReader::open (file, 0);
	ASSERT_NE (reader, nullptr);
	const auto length = reader->lengthInSamples;
	const auto got = readAll (*reader, length - 100, 300);
	EXPECT_EQ (got, [&] { auto d = direct (1, length - 100, 100); d[0].resize (300, 0.0f); d[1].resize (300, 0.0f); return d; }());
	const auto beyond = readAll (*reader, length + 10, 50);
	for (const auto& channel : beyond)
		for (const auto v : channel)
			EXPECT_EQ (v, 0.0f);
}

TEST_F (A3mkvStemReaderTest, LengthAndRateMatchTheFile)
{
	auto reader = A3mkvStemReader::open (file, 0);
	ASSERT_NE (reader, nullptr);
	const auto decoder = a3t::TrackDecoder::open (file, 1);
	ASSERT_NE (decoder, nullptr);
	EXPECT_EQ (reader->sampleRate, (double) decoder->sampleRate());
	EXPECT_EQ (reader->lengthInSamples, decoder->lengthFrames());
	EXPECT_EQ (reader->numChannels, 2u);
	EXPECT_TRUE (reader->usesFloatingPointData);
	EXPECT_EQ (reader->lengthInSamples, (juce::int64) 2 * rate);
}

TEST_F (A3mkvStemReaderTest, OpenFailsOnANonA3mkvAndOnABadSlot)
{
	const auto text = temp.dir.getChildFile ("not.a3mkv");
	text.replaceWithText ("nothing to see");
	EXPECT_EQ (A3mkvStemReader::open (text, 0), nullptr);
	EXPECT_EQ (A3mkvStemReader::open (temp.dir.getChildFile ("missing.a3mkv"), 0), nullptr);
	EXPECT_EQ (A3mkvStemReader::open (file, -1), nullptr);
	EXPECT_EQ (A3mkvStemReader::open (file, 4), nullptr);
}

TEST_F (A3mkvStemReaderTest, TwoReadersOnOneFileAreIndependent)
{
	auto a = A3mkvStemReader::open (file, 0);
	auto b = A3mkvStemReader::open (file, 0);
	ASSERT_NE (a, nullptr);
	ASSERT_NE (b, nullptr);
	const auto expected = direct (1, 0, 4000);
	const auto first = readAll (*a, 0, 1000);
	readAll (*b, 30000, 1000);   // moves b, not a
	const auto second = readAll (*a, 1000, 3000);
	for (int c = 0; c < 2; ++c)
	{
		auto joined = first[(size_t) c];
		joined.insert (joined.end(), second[(size_t) c].begin(), second[(size_t) c].end());
		EXPECT_EQ (joined, expected[(size_t) c]);
	}
	EXPECT_EQ (readAll (*b, 0, 4000), expected);
}

TEST_F (A3mkvStemReaderTest, ReadingZeroSamplesIsFine)
{
	auto reader = A3mkvStemReader::open (file, 0);
	ASSERT_NE (reader, nullptr);
	juce::AudioBuffer<float> buffer (2, 8);
	EXPECT_TRUE (reader->read (&buffer, 0, 0, 500, true, true));
	EXPECT_EQ (readAll (*reader, 0, 100), direct (1, 0, 100));
}

TEST_F (A3mkvStemReaderTest, MoreDestChannelsAreZeroFilledLikeNiStems)
{
	auto reader = A3mkvStemReader::open (file, 0);
	ASSERT_NE (reader, nullptr);
	juce::AudioBuffer<float> buffer (3, 100);
	buffer.clear();
	std::vector<int*> dest { reinterpret_cast<int*> (buffer.getWritePointer (0)), reinterpret_cast<int*> (buffer.getWritePointer (1)),
							 reinterpret_cast<int*> (buffer.getWritePointer (2)) };
	EXPECT_TRUE (reader->readSamples (dest.data(), 3, 0, 0, 100));
	const auto expected = direct (1, 0, 100);
	for (int i = 0; i < 100; ++i)
	{
		EXPECT_EQ (buffer.getSample (0, i), expected[0][(size_t) i]);
		EXPECT_EQ (buffer.getSample (2, i), 0.0f);
	}
}

TEST (A3mkvCreateStemReader, ReturnsAnA3mkvReader)
{
	TempDir temp;
	const auto file = makeA3mkv (temp, "set.a3mkv");
	StemSet set;
	set.a3mkv = true;
	set.files.fill (file);
	juce::AudioFormatManager formats;
	formats.registerBasicFormats();
	std::unique_ptr<juce::AudioFormatReader> reader (createStemReader (set, 2, formats));
	ASSERT_NE (reader, nullptr);
	EXPECT_NE (dynamic_cast<A3mkvStemReader*> (reader.get()), nullptr);
	EXPECT_EQ (reader->lengthInSamples, (juce::int64) 2 * rate);
}

// A count of zero or below reads nothing and writes nothing; a start of
// INT64_MIN (whose negation overflows) reads only silence.
TEST_F (A3mkvStemReaderTest, NonPositiveCountsAndTheLowestStartAreSafe)
{
	auto reader = A3mkvStemReader::open (file, 0);
	ASSERT_NE (reader, nullptr);
	std::vector<int> left (16, 0), right (16, 0);
	int* dest[2] = { left.data(), right.data() };
	const auto lowest = std::numeric_limits<juce::int64>::min();
	for (const auto& [start, count] : { std::pair<juce::int64, int> { 500, 0 }, { 500, -5 }, { lowest, 0 }, { lowest, -5 }, { lowest, 8 } })
	{
		reader->readSamples (dest, 2, 0, start, count);
		EXPECT_TRUE (std::all_of (left.begin(), left.end(), [] (int v) { return v == 0; })) << start << " " << count;
		EXPECT_TRUE (std::all_of (right.begin(), right.end(), [] (int v) { return v == 0; })) << start << " " << count;
	}
	EXPECT_EQ (readAll (*reader, 0, 100), direct (1, 0, 100)) << "and it still reads";
}

// A file may claim more than it holds (lengthInSamples is the decoder's claim).
// Where the decoder runs dry before the asked range is complete the read says
// false, so a growing decoder stops instead of filling up to its cap with zeros.
TEST_F (A3mkvStemReaderTest, ReadFalseWhereTheDecoderRunsDryBeforeTheClaimedEnd)
{
	auto reader = A3mkvStemReader::open (file, 0);
	ASSERT_NE (reader, nullptr);
	const auto real = reader->lengthInSamples;
	reader->lengthInSamples = real + 5000;   // the lie

	juce::AudioBuffer<float> buffer (2, 300);
	EXPECT_FALSE (reader->read (&buffer, 0, 300, real + 1000, true, true)) << "wholly past the real end";

	// Crossing the real end: what exists is delivered, the rest is zero, and it says false.
	EXPECT_FALSE (reader->read (&buffer, 0, 300, real - 100, true, true));
	const auto expected = direct (1, real - 100, 100);
	for (int i = 0; i < 300; ++i)
		EXPECT_EQ (buffer.getSample (0, i), i < 100 ? expected[0][(size_t) i] : 0.0f) << i;
}

TEST_F (A3mkvStemReaderTest, ReadsFullyInsideTheAudioStayTrueAndExactToTheRealEnd)
{
	auto reader = A3mkvStemReader::open (file, 0);
	ASSERT_NE (reader, nullptr);
	const auto real = reader->lengthInSamples;
	juce::AudioBuffer<float> buffer (2, 100);
	EXPECT_TRUE (reader->read (&buffer, 0, 100, real - 100, true, true)) << "exactly to the real end";
	EXPECT_EQ (buffer.getSample (0, 99), direct (1, real - 100, 100)[0][99]);
	EXPECT_EQ (readAll (*reader, 0, 4000), direct (1, 0, 4000));
}

// An .a3mkv's Original (audio track 0) can be opened, and a set can say it
// plays the Original: A3 Tunes' Original mode on a deck (S3).
TEST_F (A3mkvStemReaderTest, OpenTrackZeroIsTheOriginal)
{
	auto original = A3mkvStemReader::openTrack (file, 0);
	ASSERT_NE (original, nullptr);
	EXPECT_NEAR (frequencyOf (readAll (*original, 1000, 20000)[0]), 440.0, 6.0);
	EXPECT_EQ (readAll (*original, 0, 3000), direct (0, 0, 3000));
	auto stem = A3mkvStemReader::openTrack (file, 4);
	ASSERT_NE (stem, nullptr);
	EXPECT_EQ (readAll (*stem, 0, 3000), direct (4, 0, 3000)) << "track 4 is the last stem";
	EXPECT_EQ (A3mkvStemReader::openTrack (file, 5), nullptr);
	EXPECT_EQ (A3mkvStemReader::openTrack (file, -1), nullptr);
}

TEST_F (A3mkvStemReaderTest, AnOriginalSetReadsTrackZeroInSlotZero)
{
	StemSet set;
	set.a3mkv = true;
	set.a3mkvOriginal = true;
	set.files[0] = file;
	juce::AudioFormatManager formats;
	formats.registerBasicFormats();
	std::unique_ptr<juce::AudioFormatReader> reader (createStemReader (set, 0, formats));
	ASSERT_NE (reader, nullptr);
	EXPECT_EQ (readAll (*reader, 0, 3000), direct (0, 0, 3000)) << "the Original, not stem 1";
}

TEST_F (A3mkvStemReaderTest, AnOriginalSetHasNothingElse)
{
	StemSet set;
	set.a3mkv = true;
	set.a3mkvOriginal = true;
	set.files[0] = file;
	EXPECT_EQ (set.numLoaded(), 1);
	juce::AudioFormatManager formats;
	formats.registerBasicFormats();
	for (int slot = 1; slot < StemSet::numStems; ++slot)
		EXPECT_EQ (std::unique_ptr<juce::AudioFormatReader> (createStemReader (set, slot, formats)), nullptr) << "slot " << slot;
	set.files.fill (file);   // even a set that names the file in every slot plays only the Original
	for (int slot = 1; slot < StemSet::numStems; ++slot)
		EXPECT_EQ (std::unique_ptr<juce::AudioFormatReader> (createStemReader (set, slot, formats)), nullptr) << "slot " << slot;
}

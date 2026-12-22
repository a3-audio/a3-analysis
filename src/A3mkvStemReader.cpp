// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "A3mkvStemReader.h"

#include <a3t/Reader.h>

#include <algorithm>

namespace
{
// The decoder's length is the container's duration, which Matroska states in whole milliseconds: it may lie a
// fraction of one past the last frame (a file whose Original was copied from another Matroska file), and a read
// up to it would then run dry and fail. a3t's layout is exact -- a3t.json's number where the container agrees
// with it, else counted -- and every track of an .a3mkv is as long as the Original (a3t/Writer.h).
juce::int64 exactLength (const juce::File& file, const a3t::TrackDecoder& decoder)
{
	const auto layout = a3t::openTrack (file).layout;
	if (layout.lengthFrames > 0 && layout.sampleRate == decoder.sampleRate())
		return layout.lengthFrames;
	return decoder.lengthFrames();
}
}

std::unique_ptr<A3mkvStemReader> A3mkvStemReader::open (const juce::File& file, int slot)
{
	if (slot < 0 || slot >= 4)
		return nullptr;
	return openTrack (file, slot + 1);
}

std::unique_ptr<A3mkvStemReader> A3mkvStemReader::openTrack (const juce::File& file, int audioTrack)
{
	if (audioTrack < 0 || audioTrack > 4)
		return nullptr;
	auto decoder = a3t::TrackDecoder::open (file, audioTrack);
	if (decoder == nullptr || decoder->sampleRate() <= 0 || decoder->channels() <= 0)
		return nullptr;

	std::unique_ptr<A3mkvStemReader> reader (new A3mkvStemReader (std::move (decoder)));
	reader->sampleRate = reader->decoder->sampleRate();
	reader->numChannels = (unsigned int) reader->decoder->channels();
	reader->lengthInSamples = exactLength (file, *reader->decoder);
	reader->bitsPerSample = 32;
	reader->usesFloatingPointData = true;
	return reader;
}

A3mkvStemReader::A3mkvStemReader (std::unique_ptr<a3t::TrackDecoder> decoderToUse)
	: juce::AudioFormatReader (nullptr, "a3mkv"), decoder (std::move (decoderToUse))
{
}

bool A3mkvStemReader::positionAt (juce::int64 frame)
{
	if (frame == nextFrame)
		return true;
	nextFrame = -1;
	if (! decoder->seek (frame))
		return false;
	nextFrame = frame;
	return true;
}

bool A3mkvStemReader::readSamples (int* const* destChannels, int numDestChannels, int startOffsetInDestBuffer,
								   juce::int64 startSampleInFile, int numSamples)
{
	if (numSamples <= 0)
		return true;   // nothing asked, nothing written

	const auto fileChannels = (int) numChannels;
	scratch.resize ((size_t) fileChannels);
	for (auto& channel : scratch)
		channel.assign ((size_t) numSamples, 0.0f);

	// What lies inside the file; before its start and past its end stays zero.
	// Compared, not negated: -INT64_MIN overflows.
	const juce::int64 lead = startSampleInFile >= 0 ? 0
		: startSampleInFile <= -(juce::int64) numSamples ? (juce::int64) numSamples
		: -startSampleInFile;
	const juce::int64 from = startSampleInFile + lead;
	const juce::int64 inside = lead >= numSamples ? 0 : std::min<juce::int64> (numSamples - lead, lengthInSamples - from);
	const auto wanted = (int) std::max<juce::int64> (0, inside);
	bool ok = true;

	if (wanted > 0 && positionAt (from))
	{
		std::vector<float*> planes ((size_t) fileChannels);
		int done = 0;
		while (done < wanted)
		{
			for (int c = 0; c < fileChannels; ++c)
				planes[(size_t) c] = scratch[(size_t) c].data() + lead + done;
			const auto got = decoder->read (planes.data(), wanted - done);
			if (got <= 0)
				break;
			done += got;
			nextFrame += got;
		}
		// The file claimed more than the decoder holds (or the decoder failed): what
		// arrived stays, the rest is zero, and the caller is told, so a growing decode
		// stops at the real end instead of filling up to its cap with silence.
		ok = done >= wanted;
	}
	else if (wanted > 0)
		ok = false;

	for (int channel = 0; channel < numDestChannels; ++channel)
	{
		if (destChannels[channel] == nullptr)
			continue;
		auto* dest = reinterpret_cast<float*> (destChannels[channel]) + startOffsetInDestBuffer;
		if (channel < fileChannels)
			std::copy_n (scratch[(size_t) channel].data(), numSamples, dest);
		else
			std::fill_n (dest, numSamples, 0.0f);
	}
	return ok && ! decoder->failed();
}

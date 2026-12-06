#include "StemReader.h"
#include "A3mkvStemReader.h"

juce::AudioFormatReader* createStemReader (const StemSet& set, int slot, juce::AudioFormatManager& formats)
{
	if (slot < 0 || slot >= StemSet::numStems || ! set.hasStem (slot))
		return nullptr;
	const auto& file = set.files[(size_t) slot];
	if (set.a3mkv && set.a3mkvOriginal)
		return slot == 0 ? A3mkvStemReader::openTrack (file, 0).release() : nullptr;   // the Original alone
	if (set.a3mkv)
		return A3mkvStemReader::open (file, slot).release();   // track 0 is the Original
	return formats.createReaderFor (file);
}

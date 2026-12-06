#include "StemReader.h"
#include "A3mkvStemReader.h"

juce::AudioFormatReader* createStemReader (const StemSet& set, int slot, juce::AudioFormatManager& formats)
{
	if (slot < 0 || slot >= StemSet::numStems || ! set.hasStem (slot))
		return nullptr;
	const auto& file = set.files[(size_t) slot];
	if (set.a3mkv)
		return A3mkvStemReader::open (file, slot).release();   // track 0 is the Original
	return formats.createReaderFor (file);
}

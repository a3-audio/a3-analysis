#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include "StemSet.h"

// A reader for one slot of a set: an NI Stems set's slot n is track n + 1 of
// its .stem.mp4 (NiStemReader.h), an .a3mkv's slot n its track n + 1 (slot 0 of
// an a3mkvOriginal set: track 0, the Original), any other slot its own file through the
// format manager. Null if the slot cannot be read. The caller owns it.
juce::AudioFormatReader* createStemReader (const StemSet& set, int slot, juce::AudioFormatManager& formats);

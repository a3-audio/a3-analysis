#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include "StemSet.h"

// A reader for one slot of a set: an .a3mkv's slot n is audio track n + 1 of
// the file (A3mkvStemReader.h; slot 0 of an a3mkvOriginal set: track 0, the Original),
// any other slot its own file through the
// format manager. Null if the slot cannot be read. The caller owns it.
juce::AudioFormatReader* createStemReader (const StemSet& set, int slot, juce::AudioFormatManager& formats);

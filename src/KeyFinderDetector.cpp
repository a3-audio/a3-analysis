// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// libKeyFinder behind KeyDetector. Compiled only with A3_ANALYSIS_KEYFINDER (which defines
// A3_ANALYSIS_HAS_KEYFINDER); without it the factory returns null.
#include "KeyDetector.h"

#ifdef A3_ANALYSIS_HAS_KEYFINDER
#include <keyfinder/keyfinder.h>
#endif

namespace keydetect
{
#ifdef A3_ANALYSIS_HAS_KEYFINDER
namespace
{
static_assert((int)KeyFinder::A_MAJOR == 0 && (int)KeyFinder::A_MINOR == 1 && (int)KeyFinder::A_FLAT_MINOR == 23
                  && (int)KeyFinder::SILENCE == silenceIndex,
              "keyOfIndex's table follows libKeyFinder's key_t order");

class LibKeyFinderDetector : public KeyDetector
{
public:
    std::optional<Key> detect(const std::vector<float>& mono, double sampleRate) override
    {
        KeyFinder::AudioData audio;
        audio.setFrameRate((unsigned int)sampleRate);
        audio.setChannels(1);
        audio.addToSampleCount((unsigned int)mono.size());
        for (size_t i = 0; i < mono.size(); ++i)
            audio.setSample((unsigned int)i, (double)mono[i]);
        return keyOfIndex((int)finder.keyOfAudio(audio));
    }

private:
    KeyFinder::KeyFinder finder;
};
} // namespace

std::unique_ptr<KeyDetector> makeLibKeyFinderDetector()
{
    return std::make_unique<LibKeyFinderDetector>();
}
#else
std::unique_ptr<KeyDetector> makeLibKeyFinderDetector()
{
    return nullptr;
}
#endif
} // namespace keydetect

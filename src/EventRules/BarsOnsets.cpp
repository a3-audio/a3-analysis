// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "BarsOnsets.h"

#include <cmath>

namespace eventrules
{
	void attachOnsets (Bars& bars, const sections::Features& features, double bpm, double firstBeat)
	{
		if (features.frames.empty() || bpm <= 0.0 || bars.count() == 0)
			return;
		const int beats = bars.count() * sections::beatsPerBar;
		const double beatSeconds = 60.0 / bpm;
		for (auto& perStem : bars.onsetsPerBeat)
			perStem.assign ((size_t) beats, 0.0);
		for (size_t i = 0; i < features.frames.size(); ++i)
		{
			const double middle = features.startSeconds + ((double) i + 0.5) * features.hopSeconds;
			const int beat = (int) std::floor ((middle - firstBeat) / beatSeconds);
			if (beat < 0 || beat >= beats)
				continue;
			for (size_t s = 0; s < (size_t) Bars::stems; ++s)
				bars.onsetsPerBeat[s][(size_t) beat] += features.frames[i].onsets[s];
		}
	}
}

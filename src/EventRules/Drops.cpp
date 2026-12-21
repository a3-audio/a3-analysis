// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Drops.h"

#include "Brightness.h"
#include "Constants.h"
#include "Heights.h"
#include "Percussion.h"
#include "RuleConstants.h"

#include <algorithm>

namespace eventrules
{
	Shot dropEntry (const Bars& bars, int dropBar, int index)
	{
		const double beat = (double) dropBar * beatsPerBar;
		Shot entry { musicStem, beat, index % 2 == 0 ? Shape::ping : Shape::scat, dropEntryBars, false };
		if (bars.hasOnsets())
			entry.speed = hitNoteValue (hitLevel (bars, beat, beat + dropEntryBars * beatsPerBar, musicStem));
		if (entry.shape == Shape::ping)
		{
			entry.height = dropSwell (dropEntryBars);
			// plan v6: the drop brings the height back from the build-up's lift, to the drop's own brightness
			if (const auto heights = sweepHeights (bars, musicStem, { (int) beat }); ! heights.empty())
				entry.height.base = (float) heights[std::min ((size_t) beat, heights.size() - 1)];
		}
		return entry;
	}
}

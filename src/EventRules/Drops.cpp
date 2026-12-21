// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Drops.h"

#include "Constants.h"
#include "Heights.h"
#include "Percussion.h"
#include "RuleConstants.h"

namespace eventrules
{
	Shot dropEntry (const Bars& bars, int dropBar, int index)
	{
		const double beat = (double) dropBar * beatsPerBar;
		Shot entry { musicStem, beat, index % 2 == 0 ? Shape::ping : Shape::scat, dropEntryBars, false };
		if (bars.hasOnsets())
			entry.speed = hitNoteValue (hitLevel (bars, beat, beat + dropEntryBars * beatsPerBar, musicStem));
		if (entry.shape == Shape::ping)
			entry.height = dropSwell (dropEntryBars);
		return entry;
	}
}

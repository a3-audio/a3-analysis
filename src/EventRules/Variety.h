// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

#include "Rules.h"

// Rules v5's variety guard (2026-12-21): no stem moves the same way -- the same shape, the same direction -- more than
// varietyMaxRepeats times in a row; "nothing is more boring than a track that keeps moving the same way" (mj-playbook
// section 7, the maintainer's principle). The shot after such a run changes: an ORBIT turns the other way, a CROSS
// runs its jumps backwards, a SCAT (which has no direction) becomes a CROSS at its speed. A RISE stays: it answers a
// build-up or a breakdown, and its height is its direction. Pure, like the rest.
namespace eventrules
{
	// The shots in their order, the runs broken.
	std::vector<Shot> varyRuns (std::vector<Shot>);
	// The most shots of `stem` in a row, in time order, with the same shape and direction (0: none).
	int longestSameRun (const std::vector<Shot>&, int stem);
}

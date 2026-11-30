// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "Bars.h"
#include "Rules.h"

// prepare_events.prepare_set without the files: a set's prepared shots, seeded, clear of the hand
// events' slots and capped. Pure: the SHA-256 the seeds come from is handed in (Sha256.h has one).
namespace eventrules
{
	// The 32-byte SHA-256 digest of the bytes given.
	using Sha256 = std::function<std::string (const std::string& bytes)>;

	// The seed of a set's index-th shot: the first 8 bytes of SHA-256("<name>|<index>"), big-endian.
	std::uint64_t seedFor (const Sha256&, const std::string& setNameUtf8, int index);

	// Where a kept (hand) event sits.
	struct KeptSlot
	{
		int stem;
		double beat;
	};

	// No grid (bpm <= 0): none. Seeds by the shot's index among all the rule set gave, before any is
	// dropped; then none closer than minGapBeats to a kept slot or an earlier shot of its stem, and at
	// most maxEvents with the kept ones.
	std::vector<Shot> prepareShots (const std::string& seedName, double bpm, double lengthBeats, RuleSet, const Bars*,
									const std::vector<KeptSlot>& kept, const Sha256&);
}

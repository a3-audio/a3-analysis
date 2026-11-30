// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <set>
#include <vector>

#include "Bars.h"

// StemDeck's passages.py in C++: the passages of a track found in its Bars. Pure, no JUCE. Every
// function answers what the Python function of the same name (snake_case) answers, bit for bit on
// the same input (tests/golden/passages.json); the comments there say what each passage means.
namespace eventrules
{
	// passages.ORDER: the tie order at one start bar.
	enum class Kind { brk, solo, highs, hats, build, fill, ret, groove, dropout, entry };
	const char* kindName (Kind);   // the Python's name: "break", "return", ...

	constexpr int noStem = -1;     // Python None

	struct Passage
	{
		Kind kind;
		int start, end;            // bars, end exclusive
		int stem = noStem;
		bool operator== (const Passage& o) const { return kind == o.kind && start == o.start && end == o.end && stem == o.stem; }
	};

	struct Gap                     // beats from the grid's first beat, end exclusive
	{
		int start, end;
		bool operator== (const Gap& o) const { return start == o.start && end == o.end; }
	};

	using References = std::array<double, Bars::stems>;

	bool audible (const Bars&, int stem, int bar);
	bool sounds (const Bars&, int stem, int bar);
	bool soundsOnBeat (const Bars&, int stem, int beat);
	bool audibleDuring (const Bars&, int stem, int startBeat, int endBeat);
	bool highsOnly (const Bars&, int bar);
	References references (const Bars&);   // count() > 0

	std::vector<Passage> findBreaks (const Bars&, const References&);
	std::vector<Passage> findSolos (const Bars&, const References&);
	std::vector<Passage> findHighs (const Bars&, const References&);
	std::vector<Passage> findHats (const Bars&, const References&);
	std::vector<Passage> findReturns (const Bars&, const References&, const std::vector<Passage>& breaks);
	std::vector<Passage> findBuilds (const Bars&, const std::set<int>& returnBars);
	double stemRise (const Bars&, const Passage& build, int stem);
	std::vector<Passage> findFills (const Bars&);
	std::vector<Passage> findGrooves (const Bars&, const References&, const std::vector<Passage>& breaks);
	std::vector<Passage> findDropouts (const Bars&, const References&, const std::vector<Passage>& grooves);
	std::vector<Passage> findEntries (const Bars&);
	std::vector<Gap> findGaps (const Bars&);

	void sortByStart (std::vector<Passage>&);
	std::vector<Passage> findPassages (const Bars&);      // RULES_V2's set
	std::vector<Passage> findAllPassages (const Bars&);   // and grooves, dropouts, entries, hats (RULES_V3)
}

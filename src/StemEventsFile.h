// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "StemEvents.h"

#include <juce_core/juce_core.h>

// The events of a set, kept beside its stem files (format v1, JSON).
namespace stemevents
{
	constexpr int fileVersion = 1;

	// "<set's name>.a3events.json" next to the first stem file. The name drops
	// the stem file's extension; for an NI Stems file that is the whole
	// ".stem.mp4", so "Song.stem.mp4" gives "Song.a3events.json".
	juce::File fileFor (const juce::File& firstStemFile);

	enum class Status { none, ok, damaged, newer };

	struct Loaded
	{
		EventList list;
		Status status = Status::none;
	};

	// Never throws. Garbage is damaged, a newer version is newer; both leave
	// the list empty. An event with a missing field, an unknown shape or
	// origin, a bad seed or a stem outside 0..3 is skipped, the rest kept; a
	// bars value that is no positive number reads as 4. The optional "speed" (the
	// shot's tempo step: 0.25, 0.5, 1, 2 or 4) reads as 1 when missing or anything
	// else; save always writes it.
	Loaded load (const juce::File&);

	// As StemDeck's prepare_events.read_events judges a file, for a tool that must never rewrite what
	// the DJ could lose by it: any event load would skip or change makes the whole file damaged (a
	// field of the wrong JSON type, a bars value outside 0.25..8 or a speed outside 0.25..4, a doubled
	// slot, more than 512 events), and so does a bars value of true, which the Python reads as 1.
	Loaded loadStrict (const juce::File&);

	// Atomic. An empty list deletes the file. Refuses (false) to overwrite a
	// file of a newer version, which a later StemDeck would still understand.
	bool save (const juce::File&, const EventList&);
}

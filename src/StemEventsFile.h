// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "StemEvents.h"

#include <juce_core/juce_core.h>

// The events of a set, kept beside its stem files (format v1, JSON).
namespace stemevents
{
	// 2 (2026-12-20): "speed" is a note value's token ("1/4", "1/8t", "2/1"); a version-1 file still reads, its
	// numeric speeds as the shape's default. StemDeck's prepare_events.py refuses version 2 as newer. An .a3mkv's
	// sidecar has the same name and must read as newer here: a3t::sidecarVersion stays above this number.
	constexpr int fileVersion = 2;

	// "<set's name>.a3events.json" next to the first stem file. The name drops
	// the stem file's extension.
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
	// bars value that is no positive number reads as 4. The optional "speed" (a note
	// value's token) reads as the shape's default when missing or anything else; save
	// always writes it.
	Loaded load (const juce::File&);

	// As StemDeck's prepare_events.read_events judges a file, for a tool that must never rewrite what
	// the DJ could lose by it: any event load would skip or change makes the whole file damaged (a
	// field of the wrong JSON type, a bars value outside 0.25..8 or a speed that is no note value's token, a doubled
	// slot, more than 512 events), and so does a bars value of true, which the Python reads as 1.
	Loaded loadStrict (const juce::File&);

	// Atomic. An empty list deletes the file. Refuses (false) to overwrite a
	// file of a newer version, which a later StemDeck would still understand.
	bool save (const juce::File&, const EventList&);
}

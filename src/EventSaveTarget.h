// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <a3t/Events.h>

#include <string>
#include <vector>

// Where an edited track's events are kept: one format of truth, several places to write it. The
// policy is one code path (eventsave::save): the document's events as toA3t writes them, every kind
// with its paths, checked against what the format's capped reader reads back whole. A target only
// says which kinds it can keep and puts the list where it belongs: StemDeck's sidecar beside an
// .a3mkv or its v1 events file beside loose stems (TrackEvents), A³ Tunes' .a3mkv itself (later).
class EventSaveTarget
{
public:
	virtual ~EventSaveTarget() = default;

	// Why this target cannot keep an event of `type`; empty when it can.
	virtual std::string cannotKeep (a3t::EventType) const = 0;

	// Keeps `events`: sorted, every kind this target keeps, within the format's caps. False when
	// nothing was written (the target refuses, or the write failed).
	virtual bool write (const std::vector<a3t::Event>& events) = 0;
};

namespace eventsave
{
	struct Prepared
	{
		std::vector<a3t::Event> events;   // what a target is handed
		std::string problem;              // why it must not be written; empty when it may
	};

	// The document's events as every target writes them (a3tadapter::toA3t), and why a3t's reader
	// would not read them back whole: more than a3t::maxEvents, a path it would cut (also one that
	// only breaks once the writer quantises its offsets), more than a3t::maxPathPointsPerFile points
	// (a merge into the .a3mkv would refuse the file).
	Prepared prepare (const std::vector<a3t::Event>& documentEvents);

	struct Saved
	{
		bool written = false;
		std::string problem;   // why nothing was written before the target was asked; empty otherwise
	};

	// prepare, then whether the target keeps every kind in the list, then the target's write.
	Saved save (const std::vector<a3t::Event>& documentEvents, EventSaveTarget&);
}

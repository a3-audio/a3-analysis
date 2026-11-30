// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "A3tAdapter.h"
#include "EventDocument.h"
#include "EventPublisher.h"
#include "EventSaveTarget.h"
#include "SphereRec.h"
#include "StemEventsFile.h"

#include <a3t/Json.h>   // a3t::Status
#include <a3t/Model.h>
#include <juce_core/juce_core.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The events of the track a deck holds: loaded from the file beside its first
// stem, handed to the deck's motion, changed by recording (and later by the
// event strip), saved back. Message thread only.
//
// A damaged file, or one from a newer StemDeck, plays plain: nothing is loaded
// and the app never writes that file, not even after a change; recording and
// edits still work in memory for this track, and the note says why nothing is
// kept. The DJ (or the preparation tool) mends the file and reloads. Saving waits a
// second after the last change and is forced on a track change and on quit
// (the destructor), so a burst of presses writes once.
//
// An .a3mkv (spec 4, 7) carries its events, grid and cues in the file; the
// rig's changes go to the sidecar beside it (a3t::sidecarFileFor), never into
// the file. Saving rewrites only the sections that changed and keeps every
// other one, and unknown keys, as the sidecar had them. A damaged or newer
// file or sidecar, or a sidecar of another track, is never written.
//
// The events live in an EventDocument, every kind (shots, positions, widths, events this app
// does not know), and every accepted record or change is one undo step. The deck's own view is
// list(): the document's shots as StemDeck's EventList, rebuilt after each change. An
// EventPublisher hands the document to the motion.
//
// What is saved is the document, every kind with its paths, through one code path
// (eventsave::save: a3tadapter::toA3t, checked against what a3t's capped reader reads back whole)
// into one of two targets (EventSaveTarget): an .a3mkv's sidecar, whose events section is then the
// whole list, or the v1 events file beside loose stems. A v1 file keeps shots only: for such a set
// the document refuses a position or a width with cannotKeep's reason, so nothing is edited that
// could not be kept. A list the reader would not read back whole is not written; the note says so.
//
// An a3t older than format v1.5 that rewrites such a sidecar (merge, add, rewriteMetadata) keeps
// setwidth/resetwidth as unknown events but writes every setpos back without its path: the paths
// are lost. The rig's a3t is updated with the packages; Tunes reads the sidecar with v1.5 or later.
class TrackEvents
{
public:
	// Where the events go: the deck's motion. newTrack always comes before the
	// new track's setEvents, setPositions and setWidths (DeckMotion.h says why).
	// setEvents follows every change of the shots (and every change call that says it
	// changed the list, even when it left it as it was). The positions and widths go
	// once per load, each as one table (events with their paths), empty for a set that
	// is not an .a3mkv, and again after a change of either: then both, the widths last,
	// so a widths sink may read positions(). An edit of the shots alone never sends them.
	struct Motion
	{
		std::function<void()> newTrack;
		std::function<void (const std::vector<stemevents::Event>&)> setEvents;
		std::function<void (const a3tadapter::PositionTable&)> setPositions;
		std::function<void (const a3tadapter::WidthTable&)> setWidths;
	};

	enum class Record { added, occupied, full, notRecording, noGrid };

	static constexpr double saveDelaySeconds = 1.0;

	explicit TrackEvents (Motion);
	~TrackEvents();

	// A new track: the old one's unsaved events are written first.
	void load (const juce::File& firstStemFile);
	// No track any more (a hand-over without a staged set): saved, then empty.
	void unload();

	void setRecording (bool on) { recording = on; }
	bool isRecording() const { return recording; }

	// A recorded press (EventRecorder.h's event; none without a grid). An
	// occupied slot is refused and keeps its event.
	Record record (const std::optional<stemevents::Event>&, double nowSeconds);
	// Any other change; `edit` returns whether it changed the list. It works on a copy of
	// list(), which then replaces the document's shots as one undo step; an edit that says
	// no must leave its list as it was (the copy is dropped). A list that would no longer
	// fit beside the document's other events (a3t::maxEvents together) is refused: false.
	bool change (const std::function<bool (stemevents::EventList&)>& edit, double nowSeconds);

	// Writes when a change is a second old; true if it wrote. The second runs from the
	// last call that changed something or said it did, not from the document's dirty().
	bool saveIfDue (double nowSeconds);
	void flush();
	// From a change (of any kind) until the next save, which writes all of it; a refused edit marks
	// nothing. A failed save does not retry: it clears this and the note says so.
	bool hasUnsaved() const { return dirty; }

	// Every kind of event of the track, as edited in memory.
	const EventDocument& document() const;
	// An edit of any kind (a position, a width, ...); `edit` returns whether it changed the document.
	bool changeDocument (const std::function<bool (EventDocument&)>& edit, double nowSeconds);

	// Why this track's events file cannot keep an event of `type` (a set that is not an .a3mkv keeps
	// shots only); empty when it can, and with no track. The document refuses such an edit with it.
	std::string cannotKeep (a3t::EventType) const;

	// 3D REC from an editor (StemDeck's sheet): the blob in the sphere or the width slider, from
	// press to release one undo step, by SphereRec's rules -- playing, the value is recorded into the
	// selected Pos set's (Width set's) path at the playhead; standing, it becomes that event's start
	// value; nothing of that kind selected, one is put on `stem` at the playhead and selected. While a
	// gesture is open the document's group holds the publish back: the caller's timer calls drain()
	// (and recTick, so a held blob keeps recording). Every other change (record, change,
	// changeDocument, undo, redo), a load and an unload end an open gesture first. False from
	// recPress, with recNotice() saying why, when nothing could be edited (no playhead beat, a kind
	// this set's file cannot keep).
	bool recPress (SphereRec::Target, SphereRec::Value, double playheadBeat, bool playing, int stem, double nowSeconds);
	void recMove (SphereRec::Value, double playheadBeat, double nowSeconds);
	void recTick (double playheadBeat, double nowSeconds);
	void recRelease (double nowSeconds);
	bool recPressed() const { return rec.pressed(); }
	juce::String recNotice() const { return rec.notice(); }
	// The grid recorded points snap to, in beats (PathRecorder); nullopt: free.
	void setRecSnap (std::optional<double> divisionBeats) { rec.setSnap (divisionBeats); }
	std::optional<double> recSnap() const { return rec.snap(); }
	// The caller's timer while a REC gesture is open: hands what waits to the motion. True if it did.
	bool drain() { return publisher.drain(); }
	// How often the document reached the motion (the publisher's count), for tests and diagnostics.
	long long publishCount() const { return publisher.publishCount(); }
	// The editor's selection in the document (not an edit: no step, nothing saved); -1 for none.
	void selectInDocument (int index) { doc.select (index); }

	// A gesture as one undo step (StemDeck's value encoder turned, nudges in a burst): `edits` (calls
	// of change or changeDocument) join the step the gesture's earlier edits made while nothing was
	// done, undone or redone since (EventDocument::joinEdits); else they begin one. Every edit is
	// published at once, as any change. `gestureMark` is 0 at a gesture's start and is set to where
	// its edits left the document; edits that changed nothing leave it as it was. A load starts the
	// marks afresh, so a gesture's mark must not outlive its track.
	void joinGesture (long long& gestureMark, const std::function<void()>& edits);

	// One step per accepted record, change or document change; cleared by load and unload.
	bool undo (double nowSeconds);
	bool redo (double nowSeconds);
	bool canUndo() const;
	bool canRedo() const;

	// The document's shots as the deck's list.
	const stemevents::EventList& list() const { return events; }
	stemevents::Status status() const { return loadedStatus; }
	// The events file: beside the first stem, or an .a3mkv's sidecar.
	const juce::File& file() const { return eventsFile; }

	// What only an .a3mkv carries; empty for any other set.
	// The home-pose changes (setpos / resetpos) and width changes (setwidth / resetwidth),
	// with their paths, played by the deck's motion.
	const a3tadapter::PositionTable& positions() const { return publisher.positions(); }
	const a3tadapter::WidthTable& widths() const { return publisher.widths(); }
	// The file's grid (the sidecar's correction over it); none without a usable one.
	std::optional<CachedGrid::Entry> grid() const;
	// An .a3mkv's damaged or newer sidecar is what status() reports, while the
	// file's own events play: the strip names the sidecar, not the file.
	bool sidecarAtFault() const;
	// The first memory cue, in seconds (D4).
	std::optional<double> memoryCue() const;
	// True when a hand correction of the grid is the .a3mkv's, never StemDeck's
	// analysis cache's: a readable .a3mkv whose sidecar may be written, or one
	// that brought its own grid (then, with an unwritable sidecar, the
	// correction holds in memory for this load and the note says it is not saved).
	bool keepsGrid() const;
	// A hand correction, saved with the events' delay; false (nothing kept) unless keepsGrid.
	bool correctGrid (const CachedGrid::Entry&, double nowSeconds);
	// RESET: the correction leaves the sidecar, grid() is the file's own again.
	bool resetGrid (double nowSeconds);
	// The grid of the .a3mkv `firstStemFile` with its sidecar, without loading it
	// (CONTINUE stages the next set); none for any other set.
	static std::optional<CachedGrid::Entry> gridOf (const juce::File& firstStemFile);

	// A short line for the event strip: why events are off or not kept; none if all is well.
	std::optional<juce::String> note (bool hasGrid) const;

private:
	// What an .a3mkv was loaded as, and what of it the rig changed.
	struct A3mkv
	{
		juce::File file;                       // the .a3mkv
		a3t::A3tData data;                     // the file with its sidecar, as loaded
		std::vector<a3t::Event> fileEvents;    // the file's own, sorted: a list equal to them needs no section
		a3t::Analysis fileAnalysis;            // the file's own: RESET goes back to its grid
		bool writable = false;                 // file ok, sidecar ours (or none), neither damaged nor newer
		bool foreign = false;                  // the sidecar beside it belongs to another track
		juce::File sibling;                    // a set in the folder whose v1 events file has the sidecar's name
		a3t::Status sidecarStatus = a3t::Status::none;
		bool ownGrid = false;                  // a usable grid came with the file (or its sidecar)
		bool eventsChanged = false;
		bool gridChanged = false;
		std::optional<CachedGrid::Entry> correction;   // the hand grid; none after RESET
	};

	void shotsPublished();
	void homesPublished (const a3tadapter::PositionTable&, const a3tadapter::WidthTable&);
	void startDocument (const stemevents::EventList& shots, const std::vector<a3t::Event>& others);
	void changed (double nowSeconds);
	void markDirty (double nowSeconds);
	void endRecGesture (double nowSeconds);
	// Counts the document's change notices, so a REC call knows whether it changed anything.
	struct EditCount : EventDocument::Listener
	{
		long long notices = 0;
		void documentChanged (EventDocument::Notice) override { ++notices; }
	};
	template <typename Call>
	void recCall (Call&&, double nowSeconds);
	void save();
	void loadA3mkv (const juce::File& track, stemevents::EventList& shots);
	std::optional<juce::String> a3mkvNote() const;

	// The two places TrackEvents keeps events (EventSaveTarget): the v1 file beside loose stems
	// (shots only) and an .a3mkv's sidecar.
	class V1FileTarget;
	class SidecarTarget;

	Motion motion;
	juce::File eventsFile;
	EventDocument doc { {} };
	stemevents::EventList events;    // list(): the document's shots, rebuilt on every publish
	stemevents::EventList scratch;   // change(): the edit's copy, its memory kept
	stemevents::Status loadedStatus = stemevents::Status::none;
	bool recording = false;
	bool dirty = false;
	bool saveFailed = false;
	std::string saveProblem;   // why the last save wrote nothing, when the list itself was the reason
	double changedAt = 0.0;
	std::optional<A3mkv> a3mkv;
	// Where this track's events are kept; none without a track. The document's kind rule asks it.
	std::unique_ptr<EventSaveTarget> target;
	// The motion hears nothing while true: the publisher's first publish (construction) and an unload.
	bool silent = true;
	// The next publish sends the tables whatever they hold: a load.
	bool homesDue = false;
	// What the motion holds of the tables, as fingerprints: a publish whose tables match sends none.
	std::uint64_t positionsSent = 0, widthsSent = 0;
	const a3tadapter::PositionTable* publishedPositions = nullptr;
	// After doc and the members its sinks touch; it owns the tables (about 0.28 MB each).
	EventPublisher publisher;
	EditCount edits;
	// After doc (it holds it): destroyed first, its destructor closes an open gesture.
	SphereRec rec { doc };
};

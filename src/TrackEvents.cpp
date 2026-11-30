// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "TrackEvents.h"

#include <a3t/Reader.h>
#include <a3t/Sidecar.h>

#include <cstring>

namespace
{
bool isA3mkv (const juce::File& file)
{
	return file.hasFileExtension ("a3mkv");
}

stemevents::Status statusOf (a3t::Status status)
{
	switch (status)
	{
		case a3t::Status::ok:      return stemevents::Status::ok;
		case a3t::Status::damaged: return stemevents::Status::damaged;
		case a3t::Status::newer:   return stemevents::Status::newer;
		case a3t::Status::none:    return stemevents::Status::none;
	}
	return stemevents::Status::none;
}

// A v1 events file has no uuid, so only its name ties it to a set. An NI Stems
// file "<base>.stem.mp4" or a loose stem "<base>.flac" beside "<base>.a3mkv"
// maps to the same "<base>.a3events.json" (stemevents::fileFor): then the file
// is that set's, and the .a3mkv neither applies nor writes it. Only the
// extensions StemDeck plays count, so a cover "<base>.jpg" claims nothing.
juce::File siblingOwning (const juce::File& track, const juce::File& sidecarFile)
{
	const auto base = sidecarFile.getFileName().dropLastCharacters (juce::String (".a3events.json").length());
	for (const auto& candidate : track.getParentDirectory().findChildFiles (juce::File::findFiles, false, base + ".*"))
		if (candidate != track && candidate.hasFileExtension ("wav;flac;aif;aiff;mp3;ogg;m4a;mp4")
			&& stemevents::fileFor (candidate) == sidecarFile)
			return candidate;
	return {};
}

// A v1 file is on disk under the sidecar's name: nothing in it names this track.
// Without one there is no collision: the .a3mkv starts its v2 sidecar even
// beside its source track (an NI set of that name then reads it as newer).
bool v1OnDisk (const a3t::LoadedSidecar& sidecar)
{
	return sidecar.status == a3t::Status::ok && sidecar.sidecar.basedOnUuid.isEmpty();
}

// A v1 file knows only shots: its shots, and every other event from the file itself.
std::vector<a3t::Event> v1ShotsOverFile (const std::vector<a3t::Event>& overlaid, const std::vector<a3t::Event>& own)
{
	std::vector<a3t::Event> merged;
	for (const auto& e : overlaid)
		if (e.type == a3t::EventType::shot)
			merged.push_back (e);
	for (const auto& e : own)
		if (e.type != a3t::EventType::shot)
			merged.push_back (e);
	a3t::sortEvents (merged);
	return merged;
}

bool emptyAnalysis (const a3t::Analysis& analysis)
{
	return ! analysis.bpm && ! analysis.key && ! analysis.grid && ! analysis.loudness
		&& analysis.extra.getDynamicObject() == nullptr;
}

// FNV-1a over the values a table carries, field by field (the structs have padding). Two tables
// that differ give the same fingerprint with odds of 2^-64; that would skip one publish.
class Fingerprint
{
public:
	template <typename T>
	void add (const T& value)
	{
		unsigned char bytes[sizeof (T)];
		std::memcpy (bytes, &value, sizeof (T));
		for (const auto b : bytes)
			hash = (hash ^ b) * 1099511628211ull;
	}

	std::uint64_t value() const { return hash; }

private:
	std::uint64_t hash = 14695981039346656037ull;
};

void addEvent (Fingerprint& f, const a3tadapter::PositionEvent& e)
{
	f.add (e.stem); f.add (e.beat); f.add (e.reset); f.add (e.azimuth); f.add (e.elevation);
	f.add (e.pathStart); f.add (e.pathCount);
}

void addEvent (Fingerprint& f, const a3tadapter::WidthEvent& e)
{
	f.add (e.stem); f.add (e.beat); f.add (e.reset); f.add (e.width); f.add (e.pathStart); f.add (e.pathCount);
}

void addPoint (Fingerprint& f, const a3tadapter::PathPoint& p) { f.add (p.beat); f.add (p.azimuth); f.add (p.elevation); }
void addPoint (Fingerprint& f, const a3tadapter::WidthPoint& p) { f.add (p.beat); f.add (p.width); }

template <typename Event, typename Point>
std::uint64_t fingerprintOf (const a3tadapter::PathTable<Event, Point>& table)
{
	Fingerprint f;
	f.add (table.count);
	for (const auto& e : table)
		addEvent (f, e);
	f.add (table.poolCount);
	for (int i = 0; i < table.poolCount; ++i)
		addPoint (f, table.pool[(size_t) i]);
	return f.value();
}
}

// The v1 events file beside loose stems: StemDeck's own format, shots only.
class TrackEvents::V1FileTarget : public EventSaveTarget
{
public:
	explicit V1FileTarget (juce::File f) : file (std::move (f)) {}

	std::string cannotKeep (a3t::EventType type) const override
	{
		if (type == a3t::EventType::shot)
			return {};
		return "positions and widths need an .a3mkv: this set's events file keeps shots only";
	}

	// The shots exactly as the deck's list holds them (appended in order, never re-added).
	bool write (const std::vector<a3t::Event>& events) override
	{
		shots.clear();
		for (const auto& e : events)
			shots.appendInOrder (a3tadapter::shotAsIs (e));
		return stemevents::save (file, shots);
	}

private:
	juce::File file;
	stemevents::EventList shots;
};

// The sidecar as it is on disk now, with only what changed here replaced: the rig's other changes
// (rating, cues, ...) and keys of a newer version stay. Its events section, once the events
// changed, is the whole list handed over: every kind, paths included.
class TrackEvents::SidecarTarget : public EventSaveTarget
{
public:
	explicit SidecarTarget (TrackEvents& t) : owner (t) {}

	std::string cannotKeep (a3t::EventType) const override { return {}; }

	bool write (const std::vector<a3t::Event>& events) override
	{
		auto& track = *owner.a3mkv;
		const auto& file = owner.eventsFile;
		if (! track.writable)
			return false;
		const auto existing = a3t::loadSidecar (file);
		if (existing.status == a3t::Status::damaged || existing.status == a3t::Status::newer)
			return false;
		if (existing.status == a3t::Status::ok && ! a3t::belongsTo (existing.sidecar, track.data))
			return false;
		// A sibling set may have written its v1 file since the load.
		if (v1OnDisk (existing) && siblingOwning (track.file, file) != juce::File())
			return false;

		auto sidecar = existing.status == a3t::Status::ok ? existing.sidecar : a3t::Sidecar {};
		sidecar.version = a3t::sidecarVersion;
		// A sidecar begun on an older revision keeps it: the merge then sees that the file changed too.
		if (sidecar.basedOnUuid.isEmpty())
		{
			sidecar.basedOnUuid = track.data.uuid;
			sidecar.basedOnRevision = track.data.revision;
		}

		// Over a v1 file the events are always written: its shots-only list would
		// otherwise hide the file's positions on the next load.
		if (track.eventsChanged || v1OnDisk (existing))
		{
			if (events == track.fileEvents)
				sidecar.events.reset();
			else
				sidecar.events = events;
		}

		if (track.gridChanged)
		{
			auto analysis = sidecar.analysis.value_or (a3t::Analysis {});
			if (track.correction)
				analysis.grid = a3tadapter::analysisWithGrid (track.data.analysis, *track.correction).grid;
			else
				analysis.grid.reset();
			if (emptyAnalysis (analysis))
				sidecar.analysis.reset();
			else
				sidecar.analysis = analysis;
		}

		return a3t::saveSidecar (file, sidecar);
	}

private:
	TrackEvents& owner;
};

// The publisher publishes once as it is made: silent, no track yet.
TrackEvents::TrackEvents (Motion m)
	: motion (std::move (m)),
	  publisher (doc, { [this] (const std::vector<stemevents::Event>&) { shotsPublished(); },
						[this] (const a3tadapter::PositionTable& table) { publishedPositions = &table; },
						[this] (const a3tadapter::WidthTable& table) { homesPublished (*publishedPositions, table); } })
{
	silent = false;
	// Assigning a new document keeps this rule (EventDocument::setKindRule) and its listeners.
	doc.setKindRule ([this] (a3t::EventType type) { return cannotKeep (type); });
	doc.addListener (&edits);
}

TrackEvents::~TrackEvents()
{
	rec.release();
	doc.removeListener (&edits);
	flush();
}

void TrackEvents::load (const juce::File& firstStemFile)
{
	rec.release();
	flush();
	a3mkv.reset();
	target.reset();
	saveFailed = false;
	saveProblem.clear();
	stemevents::EventList shots;
	if (isA3mkv (firstStemFile))
	{
		loadA3mkv (firstStemFile, shots);
	}
	else
	{
		eventsFile = stemevents::fileFor (firstStemFile);
		target = std::make_unique<V1FileTarget> (eventsFile);
		auto loaded = stemevents::load (eventsFile);
		shots = std::move (loaded.list);
		loadedStatus = loaded.status;
	}
	motion.newTrack();
	homesDue = true;
	startDocument (shots, a3mkv ? a3mkv->data.events : std::vector<a3t::Event> {});
}

void TrackEvents::unload()
{
	rec.release();
	flush();
	eventsFile = juce::File();
	a3mkv.reset();
	target.reset();
	loadedStatus = stemevents::Status::none;
	saveFailed = false;
	saveProblem.clear();
	silent = true;
	startDocument ({}, {});
	silent = false;
	motion.newTrack();
}

// A fresh document (a new history) of the shots as the deck's list holds them, beside every other
// event (`others`' shots are not used); assigning it tells the publisher nothing, so it is asked.
void TrackEvents::startDocument (const stemevents::EventList& shots, const std::vector<a3t::Event>& others)
{
	doc = EventDocument (a3tadapter::toA3t (shots, others));
	publisher.publish();
}

// list() is the document's shots exactly as they are: appended in order, never re-added, so
// nothing the deck's own list would hold is dropped or mended.
void TrackEvents::shotsPublished()
{
	events.clear();
	for (const auto& e : doc.events())
		if (e.type == a3t::EventType::shot)
			events.appendInOrder (a3tadapter::shotAsIs (e));
	if (! silent)
		motion.setEvents (events.events());
}

void TrackEvents::homesPublished (const a3tadapter::PositionTable& positionTable, const a3tadapter::WidthTable& widthTable)
{
	if (silent)
		return;
	const auto positionsNow = fingerprintOf (positionTable);
	const auto widthsNow = fingerprintOf (widthTable);
	if (! homesDue && positionsNow == positionsSent && widthsNow == widthsSent)
		return;
	homesDue = false;
	positionsSent = positionsNow;
	widthsSent = widthsNow;
	motion.setPositions (positionTable);
	motion.setWidths (widthTable);
}

TrackEvents::Record TrackEvents::record (const std::optional<stemevents::Event>& event, double nowSeconds)
{
	if (! recording)
		return Record::notRecording;
	if (! event)
		return Record::noGrid;
	endRecGesture (nowSeconds);

	// The deck's rules: the slot (1e-6), then the cap; the publisher has sent it when add returns.
	switch (doc.add (a3tadapter::toA3tShot (*event)).result)
	{
		case EventDocument::Add::occupied: return Record::occupied;
		case EventDocument::Add::full: return Record::full;
		case EventDocument::Add::invalid: jassertfalse; return Record::full;   // Rules::format only
		case EventDocument::Add::added: break;
	}
	changed (nowSeconds);
	return Record::added;
}

// The edit is opaque (any of the EventList's calls, one or several), so it cannot be named as one
// document operation; its result can: the shots it leaves become the document's, as one step.
bool TrackEvents::change (const std::function<bool (stemevents::EventList&)>& edit, double nowSeconds)
{
	endRecGesture (nowSeconds);
	scratch = events;
	if (! edit (scratch))
		return false;
	switch (doc.replaceShots (scratch.events()))
	{
		case EventDocument::Replace::replaced: break;   // published
		// As before the document: an edit that says it changed the list is heard, and saved.
		case EventDocument::Replace::unchanged: motion.setEvents (events.events()); break;
		case EventDocument::Replace::full: return false;
	}
	changed (nowSeconds);
	return true;
}

const EventDocument& TrackEvents::document() const { return doc; }

bool TrackEvents::changeDocument (const std::function<bool (EventDocument&)>& edit, double nowSeconds)
{
	endRecGesture (nowSeconds);
	if (! edit (doc))
		return false;
	jassert (! doc.inGroup());   // a group left open would hold its publish back
	changed (nowSeconds);
	return true;
}

void TrackEvents::joinGesture (long long& gestureMark, const std::function<void()>& edits)
{
	const auto before = doc.mark();
	doc.joinEdits (gestureMark == EventDocument::noJoin ? EventDocument::newStep : gestureMark);
	edits();
	doc.joinEdits (EventDocument::noJoin);
	if (doc.mark() != before)
		gestureMark = doc.mark();
}

bool TrackEvents::undo (double nowSeconds)
{
	endRecGesture (nowSeconds);
	if (! doc.undo())
		return false;
	changed (nowSeconds);
	return true;
}

bool TrackEvents::redo (double nowSeconds)
{
	endRecGesture (nowSeconds);
	if (! doc.redo())
		return false;
	changed (nowSeconds);
	return true;
}

// A REC call changed the document if the document said so: then it is saved like any change.
template <typename Call>
void TrackEvents::recCall (Call&& call, double nowSeconds)
{
	const auto before = edits.notices;
	call();
	if (edits.notices != before)
		changed (nowSeconds);
}

bool TrackEvents::recPress (SphereRec::Target target, SphereRec::Value value, double playheadBeat, bool playing, int stem,
							double nowSeconds)
{
	auto pressed = false;
	recCall ([&] { pressed = rec.press (target, value, playheadBeat, playing, stem); }, nowSeconds);
	return pressed;
}

void TrackEvents::recMove (SphereRec::Value value, double playheadBeat, double nowSeconds)
{
	recCall ([&] { rec.move (value, playheadBeat); }, nowSeconds);
}

void TrackEvents::recTick (double playheadBeat, double nowSeconds)
{
	recCall ([&] { rec.tick (playheadBeat); }, nowSeconds);
}

void TrackEvents::recRelease (double nowSeconds)
{
	recCall ([&] { rec.release(); }, nowSeconds);
}

void TrackEvents::endRecGesture (double nowSeconds)
{
	if (rec.pressed())
		recRelease (nowSeconds);
}

std::string TrackEvents::cannotKeep (a3t::EventType type) const
{
	return target ? target->cannotKeep (type) : std::string();
}

bool TrackEvents::canUndo() const { return doc.canUndo(); }
bool TrackEvents::canRedo() const { return doc.canRedo(); }

bool TrackEvents::saveIfDue (double nowSeconds)
{
	if (! dirty || nowSeconds < changedAt + saveDelaySeconds)
		return false;
	save();
	return true;
}

void TrackEvents::flush()
{
	if (dirty)
		save();
}

std::optional<juce::String> TrackEvents::note (bool hasGrid) const
{
	// The file's state first: a set without a grid must not hide a file it cannot read.
	if (a3mkv)
		if (auto said = a3mkvNote())
			return said;
	if (loadedStatus == stemevents::Status::newer)
		return juce::String ("events file from a newer StemDeck: not loaded, not saved");
	if (loadedStatus == stemevents::Status::damaged)
		return juce::String ("events file damaged: not loaded, not saved");

	if (! hasGrid)
		return juce::String ("no grid");
	if (saveFailed && ! saveProblem.empty())
		return "events not saved: " + juce::String (saveProblem);
	if (saveFailed)
		return juce::String ("events not saved");
	return std::nullopt;
}

// The publisher has told the motion already; what is left is the save.
void TrackEvents::changed (double nowSeconds)
{
	if (a3mkv)
		a3mkv->eventsChanged = true;
	markDirty (nowSeconds);
}

void TrackEvents::markDirty (double nowSeconds)
{
	dirty = true;
	changedAt = nowSeconds;
}

// A file loaded damaged or newer is never written: it may be a hand-edited or
// prepared file with one typo, or one a later StemDeck still understands. The
// events stay in memory for this track only. Everything else goes through the one
// save path into this track's target.
void TrackEvents::save()
{
	dirty = false;
	saveProblem.clear();
	if (eventsFile == juce::File() || ! target)
		return;
	if (loadedStatus == stemevents::Status::damaged || loadedStatus == stemevents::Status::newer)
	{
		saveFailed = true;
		return;
	}
	const auto saved = eventsave::save (doc.events(), *target);
	saveFailed = ! saved.written;
	saveProblem = saved.problem;
	if (saved.written)
		doc.markSaved();
}

//==============================================================================
// .a3mkv: the file and its sidecar.

void TrackEvents::loadA3mkv (const juce::File& track, stemevents::EventList& shots)
{
	const auto opened = a3t::openTrackWithSidecar (track);
	const bool applied = opened.appliedSidecar != juce::File();
	A3mkv loaded;
	loaded.file = track;
	loadedStatus = statusOf (opened.status);
	eventsFile = applied ? opened.appliedSidecar : a3t::sidecarFileFor (track);

	// D1: a damaged or newer file plays plain: no events, grid or cue from it.
	if (opened.status == a3t::Status::ok)
	{
		// The file's own, apart from the sidecar: what a list equal to them, or RESET, goes back to.
		const auto own = applied ? a3t::openTrack (track).data : opened.data;
		loaded.fileEvents = own.events;
		a3t::sortEvents (loaded.fileEvents);
		loaded.fileAnalysis = own.analysis;

		const auto sidecar = a3t::loadSidecar (eventsFile);
		loaded.sidecarStatus = sidecar.status;
		if (v1OnDisk (sidecar))
			loaded.sibling = siblingOwning (track, eventsFile);

		loaded.data = loaded.sibling != juce::File() ? own : opened.data;
		if (applied && loaded.sibling == juce::File() && sidecar.sidecar.basedOnUuid.isEmpty())
			loaded.data.events = v1ShotsOverFile (opened.data.events, own.events);

		if (sidecar.status == a3t::Status::damaged || sidecar.status == a3t::Status::newer)
			loadedStatus = statusOf (sidecar.status);
		loaded.foreign = sidecar.status == a3t::Status::ok && ! a3t::belongsTo (sidecar.sidecar, opened.data);
		loaded.writable = sidecar.status != a3t::Status::damaged && sidecar.status != a3t::Status::newer
			&& ! loaded.foreign && loaded.sibling == juce::File();
		loaded.ownGrid = a3tadapter::gridFrom (loaded.data.analysis).has_value()
			|| a3tadapter::gridFrom (loaded.fileAnalysis).has_value();
	}

	// Positions and widths come into the document with every other event (startDocument).
	a3tadapter::shotsFrom (loaded.data.events, shots);
	a3mkv = std::move (loaded);
	target = std::make_unique<SidecarTarget> (*this);
}

// A correction (here or in the sidecar) that fails the plausible-range guard
// is no grid: the file's own then, never a re-analysis.
std::optional<CachedGrid::Entry> TrackEvents::grid() const
{
	if (! a3mkv)
		return std::nullopt;
	if (a3mkv->gridChanged && a3mkv->correction)
		return a3mkv->correction;
	if (! a3mkv->gridChanged)
		if (auto loaded = a3tadapter::gridFrom (a3mkv->data.analysis))
			return loaded;
	return a3tadapter::gridFrom (a3mkv->fileAnalysis);
}

std::optional<double> TrackEvents::memoryCue() const
{
	if (! a3mkv)
		return std::nullopt;
	return a3tadapter::memoryCueSeconds (a3mkv->data.cues);
}

bool TrackEvents::keepsGrid() const
{
	return a3mkv && (a3mkv->writable || a3mkv->ownGrid);
}

bool TrackEvents::correctGrid (const CachedGrid::Entry& entry, double nowSeconds)
{
	if (! keepsGrid())
		return false;
	auto corrected = entry;
	corrected.corrected = true;
	a3mkv->correction = corrected;
	a3mkv->gridChanged = true;
	markDirty (nowSeconds);
	return true;
}

bool TrackEvents::resetGrid (double nowSeconds)
{
	if (! keepsGrid())
		return false;
	a3mkv->correction.reset();
	a3mkv->gridChanged = true;
	markDirty (nowSeconds);
	return true;
}

std::optional<CachedGrid::Entry> TrackEvents::gridOf (const juce::File& firstStemFile)
{
	if (! isA3mkv (firstStemFile))
		return std::nullopt;
	const auto opened = a3t::openTrackWithSidecar (firstStemFile);
	if (opened.status != a3t::Status::ok)
		return std::nullopt;
	if (auto grid = a3tadapter::gridFrom (opened.data.analysis))
		return grid;
	// As grid(): an implausible correction gives way to the file's own grid.
	if (opened.appliedSidecar == juce::File())
		return std::nullopt;
	return a3tadapter::gridFrom (a3t::openTrack (firstStemFile).data.analysis);
}

bool TrackEvents::sidecarAtFault() const
{
	return a3mkv && (a3mkv->sidecarStatus == a3t::Status::damaged || a3mkv->sidecarStatus == a3t::Status::newer);
}

// An .a3mkv's sidecar that is not this track's to write. The file's own events
// play in every one of these cases (a damaged or newer file says so through the
// status, as for any set).
std::optional<juce::String> TrackEvents::a3mkvNote() const
{
	if (a3mkv->sibling != juce::File())
		return "events file belongs to " + a3mkv->sibling.getFileName() + ": not loaded, not saved";
	if (a3mkv->sidecarStatus == a3t::Status::newer)
		return juce::String ("sidecar from a newer version: the file's own events play, changes not saved");
	if (a3mkv->sidecarStatus == a3t::Status::damaged)
		return juce::String ("sidecar damaged: the file's own events play, changes not saved");
	if (a3mkv->foreign)
		return juce::String ("sidecar of another track: not loaded, not saved");
	return std::nullopt;
}

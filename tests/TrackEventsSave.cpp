// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "A3mkvFixture.h"
#include "TrackEvents.h"

#include <a3t/Reader.h>
#include <a3t/Sidecar.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

// What TrackEvents saves (plan 11 Task 6.2): every kind of event, with its paths, through one code
// path. An .a3mkv's edits go to the sidecar beside it and never into the file; a set that is not an
// .a3mkv keeps its v1 events file, which carries shots only, so the document refuses the rest.
namespace
{
a3t::Event shot (int stem, double beat)
{
	a3t::Event e;
	e.type = a3t::EventType::shot;
	e.stem = stem;
	e.beat = beat;
	return e;
}

a3t::Event setpos (int stem, double beat, double azimuth, double elevation, std::vector<a3t::PathPoint> path = {})
{
	a3t::Event e;
	e.type = a3t::EventType::setpos;
	e.stem = stem;
	e.beat = beat;
	e.azimuth = azimuth;
	e.elevation = elevation;
	e.path = std::move (path);
	return e;
}

a3t::Event setwidth (int stem, double beat, double width, std::vector<a3t::WidthPoint> path = {})
{
	a3t::Event e;
	e.type = a3t::EventType::setwidth;
	e.stem = stem;
	e.beat = beat;
	e.width = width;
	e.widthPath = std::move (path);
	return e;
}

a3t::Event reset (a3t::EventType type, int stem, double beat)
{
	a3t::Event e;
	e.type = type;
	e.stem = stem;
	e.beat = beat;
	return e;
}

// The longest path the format allows: maxPathPoints points, the last at maxPathBeats.
std::vector<a3t::PathPoint> longestPath (int seed)
{
	std::vector<a3t::PathPoint> path;
	const auto step = a3t::maxPathBeats / a3t::maxPathPoints;
	for (int i = 0; i < a3t::maxPathPoints; ++i)
		path.push_back ({ step * (i + 1), (double) ((i + seed) % 360 - 180), (double) ((i * 7 + seed) % 180 - 90) });
	return path;
}

stemevents::Event press (int stem, double beat)
{
	stemevents::Event e;
	e.stem = stem;
	e.beat = beat;
	return e;
}

juce::MemoryBlock bytesOf (const juce::File& file)
{
	juce::MemoryBlock bytes;
	file.loadFileAsData (bytes);
	return bytes;
}

struct Motion
{
	int calls = 0;
	std::vector<a3tadapter::PositionEvent> positions;
	std::vector<a3tadapter::WidthEvent> widths;

	TrackEvents::Motion sink()
	{
		return { [this] { ++calls; positions.clear(); widths.clear(); },
				 [this] (const std::vector<stemevents::Event>&) { ++calls; },
				 [this] (const a3tadapter::PositionTable& p) { ++calls; positions.assign (p.begin(), p.end()); },
				 [this] (const a3tadapter::WidthTable& w) { ++calls; widths.assign (w.begin(), w.end()); } };
	}
};

::testing::AssertionResult sameEvents (const std::vector<a3t::Event>& a, const std::vector<a3t::Event>& b)
{
	if (a.size() != b.size())
		return ::testing::AssertionFailure() << "sizes " << a.size() << " and " << b.size();
	for (size_t i = 0; i < a.size(); ++i)
		if (! (a[i] == b[i]))
			return ::testing::AssertionFailure() << "event " << i << " differs (type " << (int) a[i].type << " stem " << a[i].stem
												 << " beat " << a[i].beat << " vs type " << (int) b[i].type << " stem " << b[i].stem
												 << " beat " << b[i].beat << ")";
	return ::testing::AssertionSuccess();
}

template <typename Event, typename Point>
::testing::AssertionResult sameTable (const a3tadapter::PathTable<Event, Point>& a, const a3tadapter::PathTable<Event, Point>& b)
{
	if (a.count != b.count || a.poolCount != b.poolCount)
		return ::testing::AssertionFailure() << "counts " << a.count << "/" << a.poolCount << " and " << b.count << "/" << b.poolCount;
	for (int i = 0; i < a.count; ++i)
	{
		const auto& x = a.events[(size_t) i];
		const auto& y = b.events[(size_t) i];
		if (x.stem != y.stem || x.beat != y.beat || x.reset != y.reset || x.pathStart != y.pathStart || x.pathCount != y.pathCount)
			return ::testing::AssertionFailure() << "event " << i << " differs";
	}
	for (int i = 0; i < a.poolCount; ++i)
		if (a.pool[(size_t) i].beat != b.pool[(size_t) i].beat)
			return ::testing::AssertionFailure() << "point " << i << " differs";
	return ::testing::AssertionSuccess();
}

bool samePoses (const a3tadapter::PositionTable& a, const a3tadapter::PositionTable& b)
{
	for (int i = 0; i < a.count; ++i)
		if (a.events[(size_t) i].azimuth != b.events[(size_t) i].azimuth || a.events[(size_t) i].elevation != b.events[(size_t) i].elevation)
			return false;
	for (int i = 0; i < a.poolCount; ++i)
		if (a.pool[(size_t) i].azimuth != b.pool[(size_t) i].azimuth || a.pool[(size_t) i].elevation != b.pool[(size_t) i].elevation)
			return false;
	return true;
}

bool sameWidths (const a3tadapter::WidthTable& a, const a3tadapter::WidthTable& b)
{
	for (int i = 0; i < a.count; ++i)
		if (a.events[(size_t) i].width != b.events[(size_t) i].width)
			return false;
	for (int i = 0; i < a.poolCount; ++i)
		if (a.pool[(size_t) i].width != b.pool[(size_t) i].width)
			return false;
	return true;
}

class TrackEventsSave : public ::testing::Test
{
protected:
	juce::File a3mkvWith (std::vector<a3t::Event> planned, a3t::A3tData data = {})
	{
		data.revision = 5;
		data.events = std::move (planned);
		const auto file = makeA3mkv (temp, "Song.a3mkv", std::move (data), 0.2);
		written = a3t::openTrack (file).data;
		return file;
	}

	juce::File plainSet()
	{
		const auto first = temp.dir.getChildFile ("Plain_drums.flac");
		first.replaceWithText ("audio");
		return first;
	}

	a3t::Sidecar rigSidecar() const
	{
		a3t::Sidecar sidecar;
		sidecar.basedOnUuid = written.uuid;
		sidecar.basedOnRevision = written.revision;
		return sidecar;
	}

	a3t::Sidecar sidecarOf (const juce::File& file) const
	{
		const auto loaded = a3t::loadSidecar (a3t::sidecarFileFor (file));
		EXPECT_EQ (loaded.status, a3t::Status::ok);
		return loaded.sidecar;
	}

	int indexOf (a3t::EventType type, int stem = -1) const
	{
		const auto& all = events.document().events();
		for (int i = 0; i < (int) all.size(); ++i)
			if (all[(size_t) i].type == type && (stem < 0 || all[(size_t) i].stem == stem))
				return i;
		return -1;
	}

	// The event at `index` replaced by `edit` of it, as the editor does it.
	template <typename Edit>
	bool editAt (int index, Edit edit, double now)
	{
		auto changed = events.document().events()[(size_t) index];
		edit (changed);
		return events.changeDocument ([index, changed] (EventDocument& doc) { return doc.replaceEvent (index, changed).ok(); }, now);
	}

	bool insert (const a3t::Event& event, double now)
	{
		return events.changeDocument ([event] (EventDocument& doc) { return doc.insertEvent (event).ok(); }, now);
	}

	TempDir temp;
	a3t::A3tData written;
	Motion motion;
	TrackEvents events { motion.sink() };
};
}

// Edited in memory, saved, loaded again by a fresh TrackEvents: the same document and the same
// tables, paths included. The .a3mkv itself is never touched.
TEST_F (TrackEventsSave, SidecarCarriesPositionsWidthsAndPaths)
{
	const auto file = a3mkvWith ({ shot (0, 8.0), setpos (1, 16.0, -45.0, 20.0), setwidth (2, 4.0, 300.0) });
	const auto fileBefore = bytesOf (file);
	events.load (file);

	ASSERT_TRUE (editAt (indexOf (a3t::EventType::setpos), [] (a3t::Event& e) {
		e.azimuth = 30.0;
		e.path = { { 4.0, 90.0, 10.0 }, { 8.0, 170.0, 40.0 } };
	}, 1.0));
	ASSERT_TRUE (editAt (indexOf (a3t::EventType::setwidth), [] (a3t::Event& e) {
		e.width = 90.0;
		e.widthPath = { { 8.0, 45.0 } };
	}, 2.0));
	ASSERT_TRUE (insert (setpos (3, 32.0, 10.0, -5.0, { { 2.0, 20.0, 0.0 } }), 3.0));
	ASSERT_TRUE (insert (reset (a3t::EventType::resetpos, 0, 64.0), 4.0));
	ASSERT_TRUE (insert (reset (a3t::EventType::resetwidth, 1, 12.0), 5.0));
	ASSERT_TRUE (insert (setwidth (3, 0.5, 360.0, { { 1.0, 0.0 } }), 6.0));
	events.setRecording (true);
	ASSERT_EQ (events.record (press (2, 24.0), 7.0), TrackEvents::Record::added);
	ASSERT_TRUE (events.hasUnsaved());
	events.flush();
	EXPECT_FALSE (events.hasUnsaved());
	EXPECT_FALSE (events.note (true).has_value()) << "nothing to report: everything was kept";
	EXPECT_EQ (bytesOf (file), fileBefore) << "never into the file";

	Motion otherMotion;
	TrackEvents again { otherMotion.sink() };
	again.load (file);
	EXPECT_TRUE (sameEvents (again.document().events(), events.document().events()));
	EXPECT_TRUE (sameTable (again.positions(), events.positions()));
	EXPECT_TRUE (samePoses (again.positions(), events.positions()));
	EXPECT_TRUE (sameTable (again.widths(), events.widths()));
	EXPECT_TRUE (sameWidths (again.widths(), events.widths()));
	EXPECT_EQ (events.positions().poolCount, 3);
	EXPECT_EQ (events.widths().poolCount, 2);
	EXPECT_EQ (again.list().events().size(), 2u);
}

// A load, a flush, a refused edit, a track change and the destructor write nothing: neither the
// file nor its sidecar, nor a v1 events file, is touched (bytes and modification time).
TEST_F (TrackEventsSave, FileWithoutChangeWritesNothing)
{
	const auto file = a3mkvWith ({ shot (0, 8.0), setpos (1, 16.0, -45.0, 20.0) });
	auto sidecar = rigSidecar();
	sidecar.events = std::vector<a3t::Event> { shot (0, 8.0), setpos (1, 16.0, 0.0, 0.0, { { 2.0, 45.0, 0.0 } }), setwidth (2, 4.0, 90.0) };
	ASSERT_TRUE (a3t::saveSidecar (a3t::sidecarFileFor (file), sidecar));
	const auto first = plainSet();
	stemevents::EventList shots;
	shots.add (press (1, 4.0));
	ASSERT_TRUE (stemevents::save (stemevents::fileFor (first), shots));

	const juce::Time longAgo (2020, 0, 1, 12, 0);
	const juce::Array<juce::File> files { file, a3t::sidecarFileFor (file), stemevents::fileFor (first) };
	std::vector<juce::MemoryBlock> before;
	for (const auto& f : files)
	{
		ASSERT_TRUE (f.setLastModificationTime (longAgo));
		before.push_back (bytesOf (f));
	}

	{
		Motion m;
		TrackEvents track { m.sink() };
		track.load (file);
		track.flush();
		EXPECT_FALSE (track.saveIfDue (100.0));
		EXPECT_FALSE (track.changeDocument ([] (EventDocument&) { return false; }, 101.0));
		EXPECT_FALSE (track.hasUnsaved());
		track.load (first);
		EXPECT_FALSE (track.saveIfDue (200.0));
		track.load (file);
	}

	for (int i = 0; i < files.size(); ++i)
	{
		EXPECT_EQ (bytesOf (files[i]), before[(size_t) i]) << files[i].getFileName();
		EXPECT_EQ (files[i].getLastModificationTime().toMilliseconds(), longAgo.toMilliseconds()) << files[i].getFileName();
	}
}

// A damaged, newer or foreign sidecar (and a damaged file) is never written, even after an edit of
// a position or a width; the edit holds in memory and the note says why it is not kept.
TEST_F (TrackEventsSave, DamagedOrNewerSidecarIsNeverWritten)
{
	const auto file = a3mkvWith ({ shot (0, 8.0), setpos (1, 16.0, -45.0, 20.0), setwidth (2, 4.0, 300.0) });
	const auto sidecarFile = a3t::sidecarFileFor (file);
	const auto fileBefore = bytesOf (file);

	auto foreign = rigSidecar();
	foreign.basedOnUuid = a3t::newUuid();
	foreign.events = std::vector<a3t::Event> { shot (3, 64.0) };
	ASSERT_TRUE (a3t::saveSidecar (sidecarFile, foreign));
	const auto foreignText = sidecarFile.loadFileAsString();

	const std::vector<std::pair<juce::String, juce::String>> cases {
		{ "{ not json", "damaged" }, { "{\"version\": 99, \"events\": []}", "newer" }, { foreignText, "another track" } };
	for (const auto& [text, why] : cases)
	{
		sidecarFile.replaceWithText (text);
		events.load (file);
		ASSERT_TRUE (editAt (indexOf (a3t::EventType::setpos), [] (a3t::Event& e) { e.path = { { 4.0, 90.0, 0.0 } }; }, 1.0));
		ASSERT_TRUE (editAt (indexOf (a3t::EventType::setwidth), [] (a3t::Event& e) { e.width = 10.0; }, 2.0));
		ASSERT_TRUE (insert (setpos (0, 4.0, 5.0, 5.0), 3.0));
		events.flush();
		EXPECT_EQ (sidecarFile.loadFileAsString(), text) << why;
		ASSERT_TRUE (events.note (true).has_value()) << why;
		EXPECT_TRUE (events.note (true)->contains (why)) << *events.note (true);
		EXPECT_EQ (events.positions().poolCount, 1) << "the edit holds in memory";
		events.unload();
		EXPECT_EQ (sidecarFile.loadFileAsString(), text) << why;
		EXPECT_EQ (bytesOf (file), fileBefore) << why;
	}

	// A damaged file: nothing is loaded, and an inserted position is written nowhere.
	ASSERT_TRUE (sidecarFile.deleteFile());
	patchBytes (file, "\"version\": 1", "\"version\": x");
	const auto damaged = bytesOf (file);
	events.load (file);
	ASSERT_TRUE (insert (setpos (0, 4.0, 5.0, 5.0), 1.0));
	events.flush();
	EXPECT_FALSE (sidecarFile.existsAsFile());
	EXPECT_EQ (bytesOf (file), damaged);
	ASSERT_TRUE (events.note (true).has_value());
	EXPECT_TRUE (events.note (true)->contains ("damaged"));
}

// A set that is not an .a3mkv keeps its v1 events file: shots only. A position or a width cannot
// exist there, so the document refuses it with the reason, and nothing is marked unsaved.
TEST_F (TrackEventsSave, ShotsOnlySetStillWritesTheV1File)
{
	const auto first = plainSet();
	events.load (first);
	events.setRecording (true);
	ASSERT_EQ (events.record (press (0, 4.0), 1.0), TrackEvents::Record::added);
	events.flush();
	const auto saved = stemevents::load (stemevents::fileFor (first));
	ASSERT_EQ (saved.status, stemevents::Status::ok);
	ASSERT_EQ (saved.list.events().size(), 1u);
	const auto fileBefore = bytesOf (stemevents::fileFor (first));

	const auto why = events.cannotKeep (a3t::EventType::setpos);
	EXPECT_FALSE (why.empty());
	EXPECT_TRUE (events.cannotKeep (a3t::EventType::shot).empty());
	for (const auto type : { a3t::EventType::resetpos, a3t::EventType::setwidth, a3t::EventType::resetwidth, a3t::EventType::unknown })
		EXPECT_FALSE (events.cannotKeep (type).empty());

	motion.calls = 0;
	std::string error;
	EXPECT_FALSE (events.changeDocument ([&error] (EventDocument& doc) {
		const auto edit = doc.insertEvent (setpos (1, 8.0, 10.0, 10.0));
		error = edit.error;
		return edit.ok();
	}, 2.0));
	EXPECT_EQ (error, why);
	EXPECT_FALSE (events.changeDocument ([&error] (EventDocument& doc) {
		const auto edit = doc.replaceEvent (0, setwidth (0, 4.0, 90.0));
		error = edit.error;
		return edit.ok();
	}, 3.0));
	EXPECT_EQ (error, events.cannotKeep (a3t::EventType::setwidth));
	EXPECT_FALSE (events.changeDocument ([] (EventDocument& doc) {
		return doc.add (setpos (2, 8.0, 0.0, 0.0), EventDocument::Rules::format).ok();
	}, 4.0));

	EXPECT_FALSE (events.hasUnsaved());
	EXPECT_EQ (events.document().events().size(), 1u);
	EXPECT_EQ (motion.calls, 0) << "a refused edit tells the motion nothing";
	events.flush();
	EXPECT_EQ (bytesOf (stemevents::fileFor (first)), fileBefore);

	// An .a3mkv keeps every kind; no track refuses nothing.
	events.load (a3mkvWith ({ shot (0, 8.0) }));
	EXPECT_TRUE (events.cannotKeep (a3t::EventType::setpos).empty());
	EXPECT_TRUE (insert (setpos (1, 8.0, 10.0, 10.0), 5.0));
	events.unload();
	EXPECT_TRUE (events.cannotKeep (a3t::EventType::setwidth).empty());
}

// At every limit at once (512 events, 64 paths of 256 points to the 4096th beat: 16384 points),
// what is written is what a3t's capped reader reads back, whole; the merged file would pass the
// writer's checks.
TEST_F (TrackEventsSave, RoundTripThroughTheCappedReader)
{
	const auto file = a3mkvWith ({});
	events.load (file);
	const auto added = events.changeDocument ([] (EventDocument& doc) {
		doc.beginGroup();
		bool ok = true;
		for (int i = 0; i < 64; ++i)
			ok = ok && doc.insertEvent (setpos (i % 4, 16.0 * (i / 4), 0.0, 0.0, longestPath (i))).ok();
		for (int i = 0; i < 64; ++i)
			ok = ok && doc.insertEvent (setwidth (i % 4, 16.0 * (i / 4) + 1.0, i == 0 ? 0.0 : i == 1 ? 360.0 : 5.0 * i)).ok();
		for (int i = 0; ok && (int) doc.events().size() < a3t::maxEvents; ++i)
			ok = doc.insertEvent (shot (i % 4, 2.0 + 0.5 * (i / 4))).ok();
		doc.endGroup();
		return ok;
	}, 1.0);
	ASSERT_TRUE (added);
	ASSERT_EQ ((int) events.document().events().size(), a3t::maxEvents);
	ASSERT_EQ (events.positions().poolCount, a3t::maxPathPointsPerFile);
	events.flush();
	EXPECT_FALSE (events.note (true).has_value());

	const auto read = a3t::loadSidecar (a3t::sidecarFileFor (file));
	ASSERT_EQ (read.status, a3t::Status::ok);
	ASSERT_TRUE (read.sidecar.events.has_value());
	EXPECT_TRUE (sameEvents (*read.sidecar.events, a3tadapter::toA3t (events.document().events())));
	EXPECT_EQ ((int) read.sidecar.events->size(), a3t::maxEvents);
	EXPECT_EQ (a3t::checkValues (a3t::overlay (written, read.sidecar)), juce::String()) << "a merge into the file accepts it";

	Motion otherMotion;
	TrackEvents again { otherMotion.sink() };
	again.load (file);
	EXPECT_TRUE (sameEvents (again.document().events(), events.document().events()));
	EXPECT_TRUE (sameTable (again.positions(), events.positions()));
}

// A list the reader would not read back whole (here: a rig's sidecar over the file's path-point
// cap, which a merge would refuse) is never written, not even after a shot is recorded; the note
// says the events are not kept.
TEST_F (TrackEventsSave, AListTheReaderWouldNotReadBackWholeIsNeverWritten)
{
	const auto file = a3mkvWith ({ shot (0, 8.0) });
	auto sidecar = rigSidecar();
	std::vector<a3t::Event> over;
	for (int i = 0; i < a3t::maxPathPointsPerFile / a3t::maxPathPoints + 1; ++i)
		over.push_back (setpos (i % 4, 16.0 * (i / 4), 0.0, 0.0, longestPath (i)));
	sidecar.events = over;
	ASSERT_TRUE (a3t::saveSidecar (a3t::sidecarFileFor (file), sidecar));
	const auto before = bytesOf (a3t::sidecarFileFor (file));

	events.load (file);
	events.setRecording (true);
	ASSERT_EQ (events.record (press (1, 4.0), 1.0), TrackEvents::Record::added);
	events.flush();
	EXPECT_EQ (bytesOf (a3t::sidecarFileFor (file)), before);
	ASSERT_TRUE (events.note (true).has_value());
	EXPECT_TRUE (events.note (true)->contains ("not saved")) << *events.note (true);
}

// Everything in the sidecar that is not the events stays as it was: the grid correction, cues,
// track fields, unknown keys (top level and in the analysis).
TEST_F (TrackEventsSave, UnknownKeysAndGridCorrectionSurviveAnEventWrite)
{
	a3t::A3tData data;
	data.analysis.grid = a3t::Grid {};
	data.analysis.grid->bpm = 126.0;
	data.analysis.grid->firstBeat = 0.25;
	const auto file = a3mkvWith ({ shot (0, 8.0), setpos (1, 16.0, -45.0, 20.0) }, data);
	auto sidecar = rigSidecar();
	sidecar.trackFields.set ("rating", 4);
	auto* future = new juce::DynamicObject();
	future->setProperty ("futureKey", 42);
	sidecar.extra = juce::var (future);
	a3t::Cue cue;
	cue.kind = a3t::Cue::Kind::memory;
	cue.time = 2.0;
	sidecar.cues = std::vector<a3t::Cue> { cue };
	a3t::Analysis analysis;
	auto* futureAnalysis = new juce::DynamicObject();
	futureAnalysis->setProperty ("futureAnalysis", 7);
	analysis.extra = juce::var (futureAnalysis);
	sidecar.analysis = analysis;
	ASSERT_TRUE (a3t::saveSidecar (a3t::sidecarFileFor (file), sidecar));

	events.load (file);
	ASSERT_TRUE (events.correctGrid ({ 252.0, 0.1, 2, false }, 1.0));
	events.flush();
	ASSERT_TRUE (editAt (indexOf (a3t::EventType::setpos), [] (a3t::Event& e) {
		e.azimuth = 30.0;
		e.path = { { 4.0, 90.0, 10.0 } };
	}, 2.0));
	events.flush();

	const auto after = sidecarOf (file);
	EXPECT_EQ ((int) after.trackFields["rating"], 4);
	EXPECT_EQ ((int) after.extra["futureKey"], 42);
	ASSERT_TRUE (after.cues.has_value());
	ASSERT_EQ (after.cues->size(), 1u);
	EXPECT_DOUBLE_EQ ((*after.cues)[0].time, 2.0);
	ASSERT_TRUE (after.analysis.has_value() && after.analysis->grid.has_value());
	EXPECT_DOUBLE_EQ (after.analysis->grid->bpm, 252.0);
	EXPECT_EQ ((int) after.analysis->extra["futureAnalysis"], 7);
	ASSERT_TRUE (after.events.has_value());
	const auto pos = std::find_if (after.events->begin(), after.events->end(), [] (const a3t::Event& e) { return e.type == a3t::EventType::setpos; });
	ASSERT_NE (pos, after.events->end());
	EXPECT_DOUBLE_EQ (pos->azimuth, 30.0);
	ASSERT_EQ (pos->path.size(), 1u);
	EXPECT_DOUBLE_EQ (pos->path[0].azimuth, 90.0);
}

// A burst of edits writes once, a second after the last; a track change and the destructor flush.
TEST_F (TrackEventsSave, SaveTimerAfterEditAndFlushOnLoadAndDestructor)
{
	const auto file = a3mkvWith ({ setpos (1, 16.0, -45.0, 20.0) });
	const auto sidecarFile = a3t::sidecarFileFor (file);
	const auto azimuthSaved = [&] {
		const auto loaded = a3t::loadSidecar (sidecarFile);
		if (! loaded.sidecar.events)
			return -1000.0;
		for (const auto& e : *loaded.sidecar.events)
			if (e.type == a3t::EventType::setpos)
				return e.azimuth;
		return -1000.0;
	};

	events.load (file);
	for (int i = 0; i < 5; ++i)
		ASSERT_TRUE (editAt (indexOf (a3t::EventType::setpos), [i] (a3t::Event& e) { e.azimuth = 10.0 * (i + 1); }, 10.0 + 0.2 * i));
	EXPECT_FALSE (events.saveIfDue (11.5)) << "a second after the last edit (10.8)";
	EXPECT_FALSE (sidecarFile.existsAsFile());
	EXPECT_TRUE (events.saveIfDue (11.8));
	EXPECT_DOUBLE_EQ (azimuthSaved(), 50.0);
	EXPECT_FALSE (events.saveIfDue (20.0)) << "written once";

	ASSERT_TRUE (editAt (indexOf (a3t::EventType::setpos), [] (a3t::Event& e) { e.azimuth = 60.0; }, 30.0));
	events.load (plainSet());
	EXPECT_DOUBLE_EQ (azimuthSaved(), 60.0) << "the track change flushed";

	{
		Motion m;
		TrackEvents track { m.sink() };
		track.load (file);
		auto changed = track.document().events()[0];
		changed.azimuth = 70.0;
		ASSERT_TRUE (track.changeDocument ([changed] (EventDocument& doc) { return doc.replaceEvent (0, changed).ok(); }, 1.0));
	}
	EXPECT_DOUBLE_EQ (azimuthSaved(), 70.0) << "the destructor flushed";
}

// An undo after the save timer fired: the next save writes the reverted list, positions included.
TEST_F (TrackEventsSave, UndoThenSaveWritesTheRevertedList)
{
	const auto file = a3mkvWith ({ shot (0, 8.0), setpos (1, 16.0, -45.0, 20.0) });
	events.load (file);
	events.setRecording (true);
	ASSERT_EQ (events.record (press (2, 24.0), 1.0), TrackEvents::Record::added);
	ASSERT_TRUE (editAt (indexOf (a3t::EventType::setpos), [] (a3t::Event& e) {
		e.azimuth = 30.0;
		e.path = { { 4.0, 90.0, 10.0 } };
	}, 2.0));
	ASSERT_TRUE (events.saveIfDue (3.0));
	const auto edited = sidecarOf (file);
	ASSERT_TRUE (edited.events.has_value());
	EXPECT_TRUE (sameEvents (*edited.events, a3tadapter::toA3t (events.document().events()))) << "the edit was written";
	ASSERT_TRUE (events.undo (10.0));
	EXPECT_TRUE (events.hasUnsaved());
	EXPECT_FALSE (events.saveIfDue (10.5));
	EXPECT_TRUE (events.saveIfDue (11.0));

	const auto after = sidecarOf (file);
	ASSERT_TRUE (after.events.has_value());
	EXPECT_TRUE (sameEvents (*after.events, a3tadapter::toA3t (events.document().events())));
	const auto pos = std::find_if (after.events->begin(), after.events->end(), [] (const a3t::Event& e) { return e.type == a3t::EventType::setpos; });
	ASSERT_NE (pos, after.events->end());
	EXPECT_DOUBLE_EQ (pos->azimuth, -45.0);
	EXPECT_TRUE (pos->path.empty());
	EXPECT_EQ (after.events->size(), 3u) << "the recorded shot stays";

	// Undoing the shot too brings back the file's own list: nothing left to keep.
	ASSERT_TRUE (events.undo (20.0));
	events.flush();
	EXPECT_FALSE (a3t::sidecarFileFor (file).existsAsFile());
}

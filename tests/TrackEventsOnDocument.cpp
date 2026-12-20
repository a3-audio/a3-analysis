// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "A3mkvFixture.h"
#include "TrackEvents.h"

#include <random>
#include <string>
#include <vector>

// TrackEvents holds an EventDocument (every kind of event) and feeds the deck's motion through an
// EventPublisher. For the deck's shots nothing may change: the same answers, the same list, the
// same calls into the motion. Positions and widths are now editable in memory, and every change is
// one undo step.
namespace
{
using motionlite::Shape;
using stemevents::Event;
using stemevents::EventList;

a3t::Event shot(int stem, double beat)
{
    a3t::Event e;
    e.type = a3t::EventType::shot;
    e.stem = stem;
    e.beat = beat;
    return e;
}

a3t::Event setpos(int stem, double beat, double azimuth, double elevation)
{
    a3t::Event e;
    e.type = a3t::EventType::setpos;
    e.stem = stem;
    e.beat = beat;
    e.azimuth = azimuth;
    e.elevation = elevation;
    return e;
}

a3t::Event setwidth(int stem, double beat, double width)
{
    a3t::Event e;
    e.type = a3t::EventType::setwidth;
    e.stem = stem;
    e.beat = beat;
    e.width = width;
    return e;
}

Event press(int stem, double beat)
{
    Event e;
    e.stem = stem;
    e.beat = beat;
    return e;
}

bool same(const Event& a, const Event& b)
{
    return a.stem == b.stem && a.beat == b.beat && a.shape == b.shape && a.lengthBars == b.lengthBars
        && a.reversed == b.reversed && a.speed == b.speed && a.seed == b.seed && a.active == b.active
        && a.origin == b.origin;
}

::testing::AssertionResult sameList(const std::vector<Event>& expected, const std::vector<Event>& actual)
{
    if (expected.size() != actual.size())
        return ::testing::AssertionFailure() << "sizes " << expected.size() << " and " << actual.size();
    for (size_t i = 0; i < expected.size(); ++i)
        if (!same(expected[i], actual[i]))
            return ::testing::AssertionFailure() << "event " << i << " differs (stem " << expected[i].stem << " beat "
                                                 << expected[i].beat << " vs stem " << actual[i].stem << " beat "
                                                 << actual[i].beat << ")";
    return ::testing::AssertionSuccess();
}

// What the deck's motion was told, in order, and how often each table came.
struct Motion
{
    std::vector<std::string> calls;
    std::vector<Event> published;
    std::vector<a3tadapter::PositionEvent> positions;
    std::vector<a3tadapter::WidthEvent> widths;
    int positionPublishes = 0, widthPublishes = 0;

    TrackEvents::Motion sink()
    {
        return {[this] {
                    calls.push_back("newTrack");
                    published.clear();
                    positions.clear();
                    widths.clear();
                },
                [this](const std::vector<Event>& e) {
                    calls.push_back("setEvents");
                    published = e;
                },
                [this](const a3tadapter::PositionTable& p) {
                    calls.push_back("setPositions");
                    positions.assign(p.begin(), p.end());
                    ++positionPublishes;
                },
                [this](const a3tadapter::WidthTable& w) {
                    calls.push_back("setWidths");
                    widths.assign(w.begin(), w.end());
                    ++widthPublishes;
                }};
    }
};

class TrackEventsOnDocument : public ::testing::Test
{
protected:
    juce::File a3mkvWith(std::vector<a3t::Event> planned)
    {
        a3t::A3tData data;
        data.revision = 3;
        data.events = std::move(planned);
        return makeA3mkv(temp, "Song.a3mkv", std::move(data), 0.2);
    }

    // A first stem without an events file beside it: a set that is not an .a3mkv.
    juce::File plainSet(const char* name = "Plain")
    {
        const auto first = temp.dir.getChildFile(juce::String(name) + "_drums.flac");
        first.replaceWithText("audio");
        return first;
    }

    int indexOf(a3t::EventType type) const
    {
        const auto& all = events.document().events();
        for (int i = 0; i < (int)all.size(); ++i)
            if (all[(size_t)i].type == type)
                return i;
        return -1;
    }

    TempDir temp;
    Motion motion;
    TrackEvents events{motion.sink()};
};
} // namespace

// D5 lifted: a position or a width edited in memory reaches the deck's motion at once, both tables
// as a pair, the widths last (the deck draws its path markers from both when the widths come).
TEST_F(TrackEventsOnDocument, PositionsAndWidthsReachTheMotionAfterAnEdit)
{
    events.load(a3mkvWith({shot(0, 8.0), setpos(1, 16.0, -45.0, 20.0), setwidth(2, 4.0, 300.0)}));
    ASSERT_EQ(motion.positionPublishes, 1);
    ASSERT_EQ(motion.widthPublishes, 1);
    EXPECT_FALSE(events.hasUnsaved());
    motion.calls.clear();

    const auto pos = indexOf(a3t::EventType::setpos);
    ASSERT_GE(pos, 0);
    auto moved = events.document().events()[(size_t)pos];
    moved.azimuth = 30.0;
    EXPECT_TRUE(events.changeDocument([pos, moved](EventDocument& doc) { return doc.replaceEvent(pos, moved).ok(); }, 5.0));

    ASSERT_EQ(motion.positions.size(), 1u);
    EXPECT_FLOAT_EQ(motion.positions[0].azimuth, 30.0f);
    ASSERT_EQ(events.positions().size(), 1);
    EXPECT_FLOAT_EQ(events.positions()[0].azimuth, 30.0f);
    EXPECT_EQ(motion.positionPublishes, 2);
    EXPECT_EQ(motion.widthPublishes, 2) << "the pair goes together";
    EXPECT_EQ(motion.calls, (std::vector<std::string>{"setEvents", "setPositions", "setWidths"}));
    EXPECT_TRUE(events.hasUnsaved()) << "changed in memory, saved a second later";
    ASSERT_EQ(events.list().events().size(), 1u) << "the shots are untouched";

    const auto width = indexOf(a3t::EventType::setwidth);
    auto wider = events.document().events()[(size_t)width];
    wider.width = 90.0;
    EXPECT_TRUE(events.changeDocument([width, wider](EventDocument& doc) { return doc.replaceEvent(width, wider).ok(); }, 6.0));
    ASSERT_EQ(motion.widths.size(), 1u);
    EXPECT_FLOAT_EQ(motion.widths[0].width, 90.0f);
    EXPECT_EQ(motion.widthPublishes, 3);

    motion.calls.clear();
    EXPECT_FALSE(events.changeDocument([](EventDocument&) { return false; }, 7.0));
    EXPECT_TRUE(motion.calls.empty()) << "an edit that says no tells nothing";
}

// The deck's shot edits never touch the positions or widths: the tables go once per load, and an
// edit of the shots hands the motion the shots alone.
TEST_F(TrackEventsOnDocument, SinksGetTablesOnlyOnceForAShotOnlyEdit)
{
    events.load(a3mkvWith({shot(0, 8.0), setpos(1, 16.0, -45.0, 20.0), setwidth(2, 4.0, 300.0)}));
    EXPECT_EQ(motion.calls, (std::vector<std::string>{"newTrack", "setEvents", "setPositions", "setWidths"}));
    motion.calls.clear();

    events.setRecording(true);
    ASSERT_EQ(events.record(press(3, 12.0), 1.0), TrackEvents::Record::added);
    ASSERT_TRUE(events.change([](EventList& list) { return list.nudge(0, 1.0); }, 2.0));
    ASSERT_TRUE(events.change([](EventList& list) { return list.setActive(1, false); }, 3.0));
    ASSERT_TRUE(events.change([](EventList& list) { return list.remove(0); }, 4.0));
    ASSERT_TRUE(events.undo(5.0));

    EXPECT_EQ(motion.positionPublishes, 1);
    EXPECT_EQ(motion.widthPublishes, 1);
    EXPECT_EQ(motion.calls, std::vector<std::string>(5, "setEvents"));
    EXPECT_EQ(motion.positions.size(), 1u);
    EXPECT_EQ(motion.widths.size(), 1u);
}

// Undo and redo go through the document: the list, the motion and the save follow, and a load or an
// unload starts a fresh history.
TEST_F(TrackEventsOnDocument, UndoRestoresAndRepublishes)
{
    const auto first = plainSet();
    events.load(first);
    EXPECT_FALSE(events.canUndo());
    events.setRecording(true);
    ASSERT_EQ(events.record(press(0, 4.0), 1.0), TrackEvents::Record::added);
    ASSERT_EQ(events.record(press(1, 8.0), 2.0), TrackEvents::Record::added);
    ASSERT_TRUE(events.change([](EventList& list) { return list.nudge(1, 2.0); }, 3.0));
    events.flush();
    EXPECT_FALSE(events.hasUnsaved());
    motion.calls.clear();

    ASSERT_TRUE(events.canUndo());
    EXPECT_FALSE(events.canRedo());
    ASSERT_TRUE(events.undo(50.0)) << "the nudge, as one step";
    EXPECT_EQ(events.list().indexAt(1, 8.0), 1);
    EXPECT_TRUE(sameList(events.list().events(), motion.published));
    EXPECT_EQ(motion.calls, (std::vector<std::string>{"setEvents"}));
    EXPECT_TRUE(events.canRedo());

    EXPECT_TRUE(events.hasUnsaved()) << "the timer follows the undo";
    EXPECT_FALSE(events.saveIfDue(50.5));
    EXPECT_TRUE(events.saveIfDue(51.0));
    const auto saved = stemevents::load(stemevents::fileFor(first));
    ASSERT_EQ(saved.list.events().size(), 2u);
    EXPECT_DOUBLE_EQ(saved.list.events()[1].beat, 8.0) << "the reverted list is what is written";

    ASSERT_TRUE(events.undo(52.0));
    ASSERT_EQ(events.list().events().size(), 1u);
    ASSERT_EQ(motion.published.size(), 1u);
    ASSERT_TRUE(events.redo(53.0));
    ASSERT_TRUE(events.redo(54.0));
    EXPECT_EQ(events.list().indexAt(1, 10.0), 1);
    EXPECT_FALSE(events.redo(55.0));
    EXPECT_TRUE(sameList(events.list().events(), motion.published));

    // A position edit undone puts the tables back.
    events.load(a3mkvWith({setpos(1, 16.0, -45.0, 20.0)}));
    EXPECT_FALSE(events.canUndo()) << "a new track, a new history";
    const auto pos = indexOf(a3t::EventType::setpos);
    auto moved = events.document().events()[(size_t)pos];
    moved.azimuth = 30.0;
    ASSERT_TRUE(events.changeDocument([pos, moved](EventDocument& doc) { return doc.replaceEvent(pos, moved).ok(); }, 60.0));
    const auto before = motion.positionPublishes;
    ASSERT_TRUE(events.undo(61.0));
    ASSERT_EQ(motion.positions.size(), 1u);
    EXPECT_FLOAT_EQ(motion.positions[0].azimuth, -45.0f);
    EXPECT_EQ(motion.positionPublishes, before + 1);

    events.unload();
    EXPECT_FALSE(events.canUndo());
    EXPECT_FALSE(events.canRedo());
    EXPECT_TRUE(events.document().events().empty());
}

// The Stage 3/4 caveat: an edit that says it changed the list, but left it as it was (ACTIVE to what
// it is on a hand event), records no undo step, yet the motion hears it and the save timer starts,
// exactly as before the document.
TEST_F(TrackEventsOnDocument, ChangeOnNothingStillStartsTheSaveTimer)
{
    const auto first = plainSet();
    events.load(first);
    events.setRecording(true);
    ASSERT_EQ(events.record(press(0, 4.0), 1.0), TrackEvents::Record::added);
    events.flush();
    ASSERT_TRUE(stemevents::fileFor(first).deleteFile());
    const auto steps = events.canUndo();
    motion.calls.clear();

    EXPECT_TRUE(events.change([](EventList& list) { return list.setActive(0, true); }, 10.0));
    EXPECT_EQ(motion.calls, (std::vector<std::string>{"setEvents"}));
    EXPECT_TRUE(events.hasUnsaved());
    EXPECT_EQ(events.canUndo(), steps);
    EXPECT_FALSE(events.saveIfDue(10.5));
    EXPECT_TRUE(events.saveIfDue(11.0));
    EXPECT_EQ(stemevents::load(stemevents::fileFor(first)).list.events().size(), 1u) << "written again";
}

// The parity set: a fixed-seed sequence of records and strip edits (the deck's own EventList calls,
// one or two per change) replayed through TrackEvents and through a plain EventList, which is what
// TrackEvents held before. The answers, the lists and the motion's calls and payloads agree at every
// step; every change that changed something is one undo step.
TEST_F(TrackEventsOnDocument, EditsOfShotsStillBehaveAsBefore)
{
    events.load(plainSet());
    events.setRecording(true);
    EventList reference;
    motion.calls.clear();
    std::vector<std::string> expectedCalls;

    std::mt19937_64 rng(0xa3d0c6e11ull);
    const double offsets[] = {0.0, 0.0, 0.0, 0.5e-6, 1e-6, 1.5e-6, -0.9e-6, 2.5e-6};
    const double nudges[] = {0.0, 1.0, -1.0, 0.5, -0.5, 1e-6, -1e-6, 0.25, 4.0};
    const double lengths[] = {0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 3.0};
    const a3t::NoteValue speeds[] = {a3t::NoteValue::thirtySecond, a3t::NoteValue::eighthTriplet, a3t::NoteValue::quarter,
                                     a3t::NoteValue::halfDotted,   a3t::NoteValue::oneBar,        a3t::NoteValue::eightBars};
    auto pick = [&rng](int n) { return (int)(rng() % (std::uint64_t)n); };
    auto beat = [&] { return pick(48) * 0.5 + offsets[pick(8)]; };
    auto randomEvent = [&] {
        Event e;
        e.stem = pick(4);
        e.beat = beat();
        e.shape = (Shape)pick(4);
        e.lengthBars = lengths[pick(7)];
        e.reversed = pick(2) == 1;
        e.speed = speeds[pick(6)];
        e.seed = rng();
        e.active = pick(5) != 0;
        e.origin = pick(3) == 0 ? stemevents::Origin::prepared : stemevents::Origin::hand;
        return e;
    };
    auto index = [&] { return pick((int)reference.events().size() + 2) - 1; };

    int changedSteps = 0, refusals = 0, undoChecks = 0;
    for (int step = 0; step < 1500; ++step)
    {
        const auto before = reference;
        bool expected = false, actual = false;
        const auto kind = step < 560 ? 0 : pick(9);
        if (kind == 0 || kind == 1)
        {
            if (pick(40) == 0)
            {
                events.setRecording(false);
                EXPECT_EQ(events.record(randomEvent(), 1.0), TrackEvents::Record::notRecording);
                events.setRecording(true);
                continue;
            }
            if (pick(40) == 0)
            {
                EXPECT_EQ(events.record(std::nullopt, 1.0), TrackEvents::Record::noGrid);
                continue;
            }
            const auto e = randomEvent();
            const auto answer = reference.add(e);
            const auto got = events.record(e, 1.0);
            const auto want = answer == EventList::Add::added      ? TrackEvents::Record::added
                              : answer == EventList::Add::occupied ? TrackEvents::Record::occupied
                                                                   : TrackEvents::Record::full;
            ASSERT_EQ(got, want) << "step " << step;
            expected = actual = answer == EventList::Add::added;
        }
        else
        {
            std::function<bool(EventList&)> edit;
            const auto i = index(), j = index();
            const auto by = nudges[pick(9)];
            const auto flag = pick(2) == 1;
            const stemevents::Shot shotValue{(Shape)pick(4), lengths[pick(7)], pick(2) == 1, speeds[pick(6)]};
            switch (kind)
            {
                case 2: edit = [i, by](EventList& l) { return l.nudge(i, by); }; break;
                case 3: edit = [i, flag](EventList& l) { return l.setActive(i, flag); }; break;
                case 4: edit = [i, shotValue](EventList& l) { return l.setShot(i, shotValue); }; break;
                case 5: edit = [i](EventList& l) { return l.remove(i); }; break;
                case 6:
                    edit = [i, j, by, flag](EventList& l) {
                        const auto moved = l.nudge(i, by);
                        return l.setActive(j, flag) || moved;
                    };
                    break;
                case 7: edit = [](EventList&) { return false; }; break;
                default:
                    edit = [i, by](EventList& l) {
                        const auto there = l.nudge(i, by);
                        const auto back = l.nudge(i, -by);
                        return there || back;
                    };
                    break;
            }
            expected = edit(reference);
            actual = events.change(edit, 1.0);
            ASSERT_EQ(actual, expected) << "step " << step;
        }
        if (expected)
            expectedCalls.push_back("setEvents");
        else
            ++refusals;

        ASSERT_TRUE(sameList(reference.events(), events.list().events())) << "step " << step;
        ASSERT_TRUE(sameList(reference.events(), motion.published)) << "step " << step;
        ASSERT_EQ(motion.calls, expectedCalls) << "step " << step;
        EXPECT_EQ(motion.positionPublishes, 1) << "the load's, no other";

        const bool listChanged = !sameList(before.events(), reference.events());
        changedSteps += listChanged ? 1 : 0;
        if (listChanged && step % 23 == 0)
        {
            ++undoChecks;
            ASSERT_TRUE(events.undo(1.0)) << "step " << step;
            ASSERT_TRUE(sameList(before.events(), events.list().events())) << "undo, step " << step;
            ASSERT_TRUE(sameList(before.events(), motion.published)) << "undo, step " << step;
            ASSERT_TRUE(events.redo(1.0)) << "step " << step;
            ASSERT_TRUE(sameList(reference.events(), events.list().events())) << "redo, step " << step;
            expectedCalls.push_back("setEvents");
            expectedCalls.push_back("setEvents");
            ASSERT_EQ(motion.calls, expectedCalls) << "step " << step;
        }
    }
    EXPECT_GT(changedSteps, 300);
    EXPECT_GT(refusals, 300);
    EXPECT_GT(undoChecks, 10);
    EXPECT_EQ(reference.events().size(), events.list().events().size());
}

// A gesture's edits (StemDeck's value encoder, a burst of nudges) are one undo step, through the
// shots' list and the document alike; the motion hears every one of them at once.
TEST_F(TrackEventsOnDocument, AGestureIsOneUndoStep)
{
    events.load(a3mkvWith({shot(0, 8.0), setwidth(1, 4.0, 100.0)}));
    motion.calls.clear();

    long long gesture = 0;
    events.joinGesture(gesture, [this] { events.change([](EventList& list) { return list.nudge(0, 1.0); }, 1.0); });
    EXPECT_NE(gesture, 0);
    events.joinGesture(gesture, [this] { events.change([](EventList& list) { return list.nudge(0, 1.0); }, 1.1); });
    EXPECT_EQ(motion.calls, std::vector<std::string>(2, "setEvents")) << "each nudge is heard at once";
    EXPECT_DOUBLE_EQ(events.list().events()[0].beat, 10.0);
    ASSERT_TRUE(events.undo(2.0));
    EXPECT_DOUBLE_EQ(events.list().events()[0].beat, 8.0) << "both nudges, one step";
    EXPECT_FALSE(events.canUndo());

    const auto widen = [this](double to) {
        const auto index = indexOf(a3t::EventType::setwidth);
        auto wider = events.document().events()[(size_t)index];
        wider.width = to;
        return events.changeDocument([index, wider](EventDocument& doc) { return doc.replaceEvent(index, wider).ok(); }, 3.0);
    };
    gesture = 0;
    for (const auto to : {110.0, 120.0, 130.0})
        events.joinGesture(gesture, [&] { widen(to); });
    EXPECT_EQ(motion.widths.back().width, 130.0f);
    ASSERT_TRUE(events.undo(4.0));
    EXPECT_DOUBLE_EQ(events.document().events()[(size_t)indexOf(a3t::EventType::setwidth)].width, 100.0);
    EXPECT_FALSE(events.canUndo());

    // A gesture that changed nothing keeps no mark: its next turn starts a step, not joins another.
    gesture = 0;
    events.joinGesture(gesture, [this] { events.changeDocument([](EventDocument&) { return false; }, 5.0); });
    EXPECT_EQ(gesture, 0);
}

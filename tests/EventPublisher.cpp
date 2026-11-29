// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "EventPublisher.h"

#include "A3tAdapter.h"
#include "EventBank.h"
#include "PathRecorder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <thread>
#include <vector>

namespace
{
a3t::Event shot(int stem, double beat)
{
    a3t::Event e;
    e.type = a3t::EventType::shot;
    e.stem = stem;
    e.beat = beat;
    return e;
}

a3t::Event setpos(int stem, double beat, double azimuth = 0.0, std::vector<a3t::PathPoint> path = {})
{
    a3t::Event e;
    e.type = a3t::EventType::setpos;
    e.stem = stem;
    e.beat = beat;
    e.azimuth = azimuth;
    e.path = std::move(path);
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

// What the sinks were handed, each a copy as a triple buffer would take it.
struct Received
{
    int shotCalls = 0, positionCalls = 0, widthCalls = 0;
    std::vector<stemevents::Event> shots;
    std::unique_ptr<a3tadapter::PositionTable> positions = std::make_unique<a3tadapter::PositionTable>();
    std::unique_ptr<a3tadapter::WidthTable> widths = std::make_unique<a3tadapter::WidthTable>();

    EventPublisher::Sinks sinks()
    {
        return {[this](const std::vector<stemevents::Event>& s) {
                    ++shotCalls;
                    shots = s;
                },
                [this](const a3tadapter::PositionTable& p) {
                    ++positionCalls;
                    *positions = p;
                },
                [this](const a3tadapter::WidthTable& w) {
                    ++widthCalls;
                    *widths = w;
                }};
    }
};

bool sameShots(const std::vector<stemevents::Event>& a, const std::vector<stemevents::Event>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const auto& x, const auto& y) {
        return x.stem == y.stem && x.beat == y.beat && x.shape == y.shape && x.lengthBars == y.lengthBars &&
               x.reversed == y.reversed && x.speed == y.speed && x.seed == y.seed && x.active == y.active &&
               x.origin == y.origin;
    });
}

template <typename Table>
bool sameTable(const Table& a, const Table& b)
{
    if (a.count != b.count || a.poolCount != b.poolCount)
        return false;
    for (int i = 0; i < a.count; ++i)
    {
        const auto &x = a.events[(size_t)i], &y = b.events[(size_t)i];
        if (x.stem != y.stem || x.beat != y.beat || x.reset != y.reset || x.pathStart != y.pathStart ||
            x.pathCount != y.pathCount)
            return false;
    }
    for (int i = 0; i < a.poolCount; ++i)
        if (a.pool[(size_t)i].beat != b.pool[(size_t)i].beat)
            return false;
    return true;
}

// The sinks hold exactly what the adapters make of the document now.
void expectReceivedIsTheDocument(const Received& got, const EventDocument& doc)
{
    EXPECT_TRUE(sameShots(got.shots, a3tadapter::shotsFrom(doc.events())));
    auto positions = std::make_unique<a3tadapter::PositionTable>();
    auto widths = std::make_unique<a3tadapter::WidthTable>();
    a3tadapter::positionsFrom(doc.events(), *positions);
    a3tadapter::widthsFrom(doc.events(), *widths);
    EXPECT_TRUE(sameTable(*got.positions, *positions));
    EXPECT_TRUE(sameTable(*got.widths, *widths));
}

bool sortedByBeatThenStem(const std::vector<stemevents::Event>& shots)
{
    return std::is_sorted(shots.begin(), shots.end(), [](const auto& a, const auto& b) {
        return a.beat != b.beat ? a.beat < b.beat : a.stem < b.stem;
    });
}
} // namespace

TEST(EventPublisher, PublishesTheDocumentOnceAtTheStart)
{
    EventDocument doc({setpos(1, 2.0, 30.0), shot(0, 4.0), setwidth(2, 4.0, 90.0), shot(3, 8.0)});
    Received got;
    EventPublisher publisher(doc, got.sinks());
    EXPECT_EQ(got.shotCalls, 1);
    EXPECT_EQ(got.positionCalls, 1);
    EXPECT_EQ(got.widthCalls, 1);
    EXPECT_EQ(publisher.publishCount(), 1);
    ASSERT_EQ(got.shots.size(), 2u);
    ASSERT_EQ(got.positions->size(), 1);
    ASSERT_EQ(got.widths->size(), 1);
    EXPECT_FLOAT_EQ((*got.positions)[0].azimuth, 30.0f);
    EXPECT_FLOAT_EQ((*got.widths)[0].width, 90.0f);
    expectReceivedIsTheDocument(got, doc);
}

TEST(EventPublisher, AnAddPublishesOnceSorted)
{
    EventDocument doc({shot(0, 8.0)});
    Received got;
    EventPublisher publisher(doc, got.sinks());
    ASSERT_TRUE(doc.add(shot(2, 4.0)).ok());
    EXPECT_EQ(got.shotCalls, 2);
    ASSERT_EQ(got.shots.size(), 2u);
    EXPECT_EQ(got.shots[0].stem, 2);
    EXPECT_TRUE(sortedByBeatThenStem(got.shots));
    expectReceivedIsTheDocument(got, doc);
}

TEST(EventPublisher, ANudgePastAnotherKeepsTheListSorted)
{
    EventDocument doc({shot(0, 4.0), shot(1, 8.0)});
    Received got;
    EventPublisher publisher(doc, got.sinks());
    ASSERT_TRUE(doc.nudge(0, 8.0).ok());
    EXPECT_EQ(got.shotCalls, 2);
    ASSERT_EQ(got.shots.size(), 2u);
    EXPECT_EQ(got.shots[0].stem, 1);
    EXPECT_EQ(got.shots[1].beat, 12.0);
    EXPECT_EQ(got.shots[1].origin, stemevents::Origin::hand);
    EXPECT_TRUE(sortedByBeatThenStem(got.shots));
    expectReceivedIsTheDocument(got, doc);
}

TEST(EventPublisher, UndoAndRedoPublishOnceEach)
{
    EventDocument doc({shot(0, 4.0)});
    Received got;
    EventPublisher publisher(doc, got.sinks());
    ASSERT_TRUE(doc.insertEvent(setpos(1, 2.0, 45.0)).ok());
    ASSERT_EQ(got.positions->size(), 1);

    ASSERT_TRUE(doc.undo());
    EXPECT_EQ(publisher.publishCount(), 3);
    EXPECT_TRUE(got.positions->empty());
    expectReceivedIsTheDocument(got, doc);

    ASSERT_TRUE(doc.redo());
    EXPECT_EQ(publisher.publishCount(), 4);
    EXPECT_EQ(got.positions->size(), 1);
    expectReceivedIsTheDocument(got, doc);
}

TEST(EventPublisher, ARefusedEditPublishesNothing)
{
    EventDocument doc({shot(0, 4.0)});
    Received got;
    EventPublisher publisher(doc, got.sinks());
    EXPECT_FALSE(doc.add(shot(0, 4.0)).ok());
    EXPECT_FALSE(doc.redo());
    EXPECT_EQ(publisher.publishCount(), 1);
}

// One undo group is one publish: the edits inside only mark it pending.
TEST(EventPublisher, AGroupPublishesAtItsEnd)
{
    EventDocument doc({});
    Received got;
    EventPublisher publisher(doc, got.sinks());
    doc.beginGroup();
    ASSERT_TRUE(doc.add(shot(0, 4.0)).ok());
    ASSERT_TRUE(doc.add(shot(1, 4.0)).ok());
    EXPECT_TRUE(publisher.pending());
    EXPECT_EQ(publisher.publishCount(), 1);
    doc.endGroup();
    EXPECT_FALSE(publisher.pending());
    EXPECT_EQ(publisher.publishCount(), 2);
    EXPECT_EQ(got.shots.size(), 2u);

    ASSERT_TRUE(doc.undo());
    EXPECT_EQ(publisher.publishCount(), 3);
    EXPECT_TRUE(got.shots.empty()) << "the whole group went in one undo, and in one publish";
}

// A REC gesture reaches the audio thread at the caller's timer rate (drain) and once at its end.
TEST(EventPublisher, ARecGestureIsDrainedByTheTimerAndPublishedAtTheEnd)
{
    EventDocument doc({setpos(0, 0.0)});
    Received got;
    EventPublisher publisher(doc, got.sinks());
    PathRecorder rec(doc);

    EXPECT_FALSE(publisher.drain()) << "nothing pending";
    ASSERT_TRUE(rec.begin(0, 0.0));
    ASSERT_TRUE(rec.add(1.0, 10.0, 0.0));
    ASSERT_TRUE(rec.add(2.0, 20.0, 0.0));
    EXPECT_EQ(publisher.publishCount(), 1) << "points inside the gesture publish nothing by themselves";
    EXPECT_TRUE(publisher.drain());
    EXPECT_EQ(publisher.publishCount(), 2);
    EXPECT_EQ((*got.positions)[0].pathCount, 2);
    expectReceivedIsTheDocument(got, doc);
    EXPECT_FALSE(publisher.drain()) << "drained: no second publish of the same state";

    ASSERT_TRUE(rec.add(3.0, 30.0, 0.0));
    rec.end();
    EXPECT_EQ(publisher.publishCount(), 3);
    EXPECT_EQ((*got.positions)[0].pathCount, 3);
    expectReceivedIsTheDocument(got, doc);

    // Drained just before the end: the end has nothing new to publish.
    ASSERT_TRUE(rec.begin(0, 3.0));
    ASSERT_TRUE(rec.add(4.0, 40.0, 0.0));
    EXPECT_TRUE(publisher.drain());
    rec.end();
    EXPECT_EQ(publisher.publishCount(), 4);
    expectReceivedIsTheDocument(got, doc);
}

TEST(EventPublisher, AFullDocumentIsBounded)
{
    std::vector<a3t::Event> many;
    for (int i = 0; i < a3t::maxEvents; ++i)
        many.push_back(shot(i % 4, (double)(i / 4)));
    EventDocument doc(many);
    Received got;
    EventPublisher publisher(doc, got.sinks());
    EXPECT_EQ((int)got.shots.size(), stemevents::maxEvents);
    EXPECT_TRUE(sortedByBeatThenStem(got.shots));
    EXPECT_FALSE(doc.add(shot(0, 999.0)).ok()) << "full";
    EXPECT_EQ(publisher.publishCount(), 1);
}

TEST(EventPublisher, AMissingSinkIsSkipped)
{
    EventDocument doc({shot(0, 4.0)});
    Received got;
    auto sinks = got.sinks();
    sinks.positions = nullptr;
    sinks.widths = nullptr;
    EventPublisher publisher(doc, sinks);
    ASSERT_TRUE(doc.add(shot(1, 4.0)).ok());
    EXPECT_EQ(got.shotCalls, 2);
    EXPECT_EQ(got.positionCalls, 0);
}

TEST(EventPublisher, PublishRebuildsAfterTheDocumentWasReplaced)
{
    EventDocument doc({shot(0, 4.0)});
    Received got;
    EventPublisher publisher(doc, got.sinks());
    doc = EventDocument({shot(1, 8.0), shot(2, 8.0)});
    EXPECT_EQ(got.shots.size(), 1u) << "a replaced document tells nothing";
    publisher.publish();
    EXPECT_EQ(got.shots.size(), 2u);
    ASSERT_TRUE(doc.add(shot(3, 8.0)).ok());
    EXPECT_EQ(got.shots.size(), 3u) << "still listening to the same object";
}

TEST(EventPublisher, AGonePublisherIsNoLongerTold)
{
    EventDocument doc({});
    Received got;
    {
        EventPublisher publisher(doc, got.sinks());
    }
    ASSERT_TRUE(doc.add(shot(0, 4.0)).ok());
    EXPECT_EQ(got.shotCalls, 1);
}

// The publisher's own buffers keep their memory: a second publish with no more events reallocates
// nothing it owns (the allocation count over the whole publish is a3-analysis-alloc-tests').
TEST(EventPublisher, ASecondPublishKeepsItsBuffers)
{
    EventDocument doc({shot(0, 4.0), shot(1, 8.0), setpos(0, 2.0, 10.0, {{1.0, 20.0, 0.0}})});
    Received got;
    EventPublisher publisher(doc, got.sinks());
    const auto* shots = publisher.shots().data();
    const auto capacity = publisher.shots().capacity();
    const auto* positions = &publisher.positions();
    ASSERT_TRUE(doc.eraseEvent(doc.indexAt(1, 8.0)).ok());
    ASSERT_TRUE(doc.add(shot(2, 6.0)).ok());
    ASSERT_TRUE(doc.undo());
    EXPECT_EQ(publisher.shots().data(), shots);
    EXPECT_EQ(publisher.shots().capacity(), capacity);
    EXPECT_EQ(&publisher.positions(), positions);
}

// Several publishes before the audio thread looks: it gets the newest, whole.
TEST(EventPublisher, LatestWins)
{
    EventDocument doc({});
    auto shots = std::make_unique<EventBank>();
    auto positions = std::make_unique<PositionBank>();
    EventPublisher publisher(doc, {[&](const std::vector<stemevents::Event>& s) { shots->publish(s); },
                                   [&](const a3tadapter::PositionTable& p) { positions->publish(p); }, nullptr});
    ASSERT_TRUE(doc.add(shot(0, 4.0)).ok());
    ASSERT_TRUE(doc.insertEvent(setpos(1, 4.0, 15.0)).ok());
    ASSERT_TRUE(doc.add(shot(2, 1.0)).ok());
    const auto view = shots->acquire();
    ASSERT_EQ(view.count, 2);
    EXPECT_EQ(view.events[0].stem, 2);
    ASSERT_EQ(positions->acquire().size(), 1);
    EXPECT_FLOAT_EQ(positions->acquire()[0].azimuth, 15.0f);
}

// The audio side polls while the message side edits and publishes 100k times. Each version is one
// undo group that moves every event: version n puts the shot and the setpos of stem i on beat
// n * stems + i. A whole list or table is therefore `stems` events on consecutive beats starting at a
// multiple of `stems`, all from one version; versions never go back, and the last one arrives.
TEST(EventPublisher, TheAudioSideNeverSeesATornList)
{
    constexpr int stems = 4;
    constexpr int versions = 100000;
    std::vector<a3t::Event> start;
    for (int i = 0; i < stems; ++i)
    {
        start.push_back(shot(i, (double)i));
        start.push_back(setpos(i, (double)i, 10.0 * i));
    }
    a3t::sortEvents(start);
    EventDocument doc(start);

    auto shotBank = std::make_unique<EventBank>();
    auto positionBank = std::make_unique<PositionBank>();
    EventPublisher publisher(doc, {[&](const std::vector<stemevents::Event>& s) { shotBank->publish(s); },
                                   [&](const a3tadapter::PositionTable& p) { positionBank->publish(p); }, nullptr});

    std::atomic<bool> writerDone{false};
    std::thread writer([&] {
        for (int n = 1; n <= versions; ++n)
        {
            doc.beginGroup();
            for (int i = 0; i < stems; ++i)
                for (const auto type : {a3t::EventType::shot, a3t::EventType::setpos})
                {
                    const auto index = doc.indexAt(i, (double)((n - 1) * stems + i), type);
                    auto moved = doc.events()[(size_t)index];
                    moved.beat = (double)(n * stems + i);
                    doc.replaceEvent(index, moved);
                }
            doc.endGroup();
        }
        writerDone.store(true, std::memory_order_release);
    });

    long long torn = 0, backward = 0, checked = 0;
    double lastShotBase = 0.0, lastPositionBase = 0.0;
    auto checkShots = [&] {
        const auto view = shotBank->acquire();
        if (view.count == 0)
            return;
        ++checked;
        const auto base = view.events[0].beat;
        bool whole = view.count == stems && (long long)base % stems == 0;
        for (int i = 0; i < view.count; ++i)
            whole = whole && view.events[i].stem == i && view.events[i].beat == base + i;
        torn += whole ? 0 : 1;
        backward += base < lastShotBase ? 1 : 0;
        lastShotBase = base;
    };
    auto checkPositions = [&] {
        const auto& table = positionBank->acquire();
        if (table.empty())
            return;
        ++checked;
        const auto base = table[0].beat;
        bool whole = table.size() == stems && (long long)base % stems == 0;
        // positionsFrom sorts by stem, then beat: stem i is the i-th.
        for (int i = 0; i < table.size(); ++i)
            whole = whole && table[i].stem == i && table[i].beat == base + i &&
                    table[i].azimuth == (float)(10.0 * i);
        torn += whole ? 0 : 1;
        backward += base < lastPositionBase ? 1 : 0;
        lastPositionBase = base;
    };

    while (!writerDone.load(std::memory_order_acquire))
    {
        checkShots();
        checkPositions();
    }
    writer.join();
    checkShots();
    checkPositions();

    EXPECT_EQ(torn, 0);
    EXPECT_EQ(backward, 0);
    EXPECT_GT(checked, 0);
    EXPECT_EQ(publisher.publishCount(), 1 + versions) << "one publish per group";
    EXPECT_EQ(lastShotBase, (double)(versions * stems)) << "latest wins";
    EXPECT_EQ(lastPositionBase, (double)(versions * stems));
}

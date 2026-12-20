// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// The document under the deck's rules against the deck's own list: fixed-seed sequences of the
// deck's operations go to a stemevents::EventList and to an EventDocument, and every step must give
// the same answer and leave the same list. Each change is one undo step, checked on the way.
#include "A3tAdapter.h"
#include "EventDocument.h"
#include "ShotRecorder.h"
#include "StemEvents.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <iostream>
#include <cstdint>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace
{
using stemevents::EventList;

// std::mt19937_64's sequence is fixed by the standard, its distributions are not: plain modulo.
class Draw
{
public:
    explicit Draw(std::uint64_t seed) : engine(seed) {}
    std::uint64_t raw() { return engine(); }
    int below(int n) { return (int)(engine() % (std::uint64_t)n); }
    bool oneIn(int n) { return below(n) == 0; }
    template <typename T, std::size_t N> T of(const std::array<T, N>& from) { return from[(size_t)below((int)N)]; }

private:
    std::mt19937_64 engine;
};

constexpr std::array<motionlite::Shape, 4> shapes{motionlite::Shape::orbit, motionlite::Shape::ping,
                                                  motionlite::Shape::rise, motionlite::Shape::scat};
constexpr std::array<double, 7> lengths{0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 3.0};             // 3: invalid
constexpr std::array<a3t::NoteValue, 6> speeds{a3t::NoteValue::thirtySecond, a3t::NoteValue::eighthTriplet,
                                                a3t::NoteValue::quarter,      a3t::NoteValue::halfDotted,
                                                a3t::NoteValue::oneBar,       a3t::NoteValue::eightBars};
// Around the slot tolerance (1e-6): inside, on it (as float arithmetic lands), just beyond.
constexpr std::array<double, 8> offsets{0.0, 0.5, 0.25, 0.5e-6, 1e-6, 1.5e-6, -0.9e-6, 2.5e-6};
constexpr std::array<double, 10> nudges{-4.0, -1.0, 1.0, 4.0, 0.0, 0.5, 1e-6, -0.5e-6, 1.2e-6, 0.25};
constexpr std::array<stemevents::ShotKey, 6> keys{stemevents::ShotKey::shorter, stemevents::ShotKey::longer,
                                                  stemevents::ShotKey::reverse, stemevents::ShotKey::forward,
                                                  stemevents::ShotKey::faster, stemevents::ShotKey::slower};

double drawBeat(Draw& draw, int span)
{
    const double whole = (double)(draw.below(span) - 8);
    return whole + (draw.oneIn(3) ? draw.of(offsets) : 0.0);
}

stemevents::Event drawEvent(Draw& draw, int span)
{
    stemevents::Event e;
    e.stem = draw.below(4);
    e.beat = drawBeat(draw, span);
    e.shape = draw.of(shapes);
    e.lengthBars = draw.of(lengths);
    e.reversed = draw.below(2) == 1;
    e.speed = draw.of(speeds);
    e.seed = draw.raw();
    e.active = draw.below(5) != 0;
    e.origin = draw.oneIn(3) ? stemevents::Origin::prepared : stemevents::Origin::hand;
    return e;
}

stemevents::Shot drawShot(Draw& draw)
{
    return {draw.of(shapes), draw.of(lengths), draw.below(2) == 1, draw.of(speeds)};
}

// Mostly a valid index; one in ten is -1 or one past the end.
int drawIndex(Draw& draw, int size)
{
    if (draw.oneIn(10) || size == 0)
        return draw.below(2) == 0 ? -1 : size;
    return draw.below(size);
}

const char* nameOf(EventList::Add result)
{
    switch (result)
    {
    case EventList::Add::added: return "added";
    case EventList::Add::occupied: return "occupied";
    case EventList::Add::full: return "full";
    }
    return "?";
}

const char* nameOf(EventDocument::Add result)
{
    switch (result)
    {
    case EventDocument::Add::added: return "added";
    case EventDocument::Add::occupied: return "occupied";
    case EventDocument::Add::full: return "full";
    case EventDocument::Add::invalid: return "invalid";
    }
    return "?";
}

std::string answer(bool ok)
{
    return ok ? "true" : "false";
}

struct Tally
{
    int steps = 0, changes = 0, undoChecks = 0, sharedSlots = 0;
    std::vector<std::string> answers; // every distinct "op -> answer" seen
    void saw(const std::string& op, const std::string& result)
    {
        const auto key = op + " -> " + result;
        if (std::find(answers.begin(), answers.end(), key) == answers.end())
            answers.push_back(key);
    }
    bool sawAny(const std::string& key) const { return std::find(answers.begin(), answers.end(), key) != answers.end(); }
};

class Pair
{
public:
    explicit Pair(Tally& t) : tally(t) {}

    void add(const stemevents::Event& e, const char* op = "add")
    {
        const auto expected = list.add(e);
        const auto placed = doc.add(a3tadapter::toA3tShot(e));
        ASSERT_STREQ(nameOf(placed.result), nameOf(expected)) << where;
        if (placed.ok())
        {
            ASSERT_GE(placed.index, 0) << where;
            EXPECT_EQ(doc.events()[(size_t)placed.index], a3tadapter::toA3tShot(e)) << where;
        }
        tally.saw(op, nameOf(expected));
    }

    void nudge(int index, double beats)
    {
        const auto expected = list.nudge(index, beats);
        ASSERT_EQ(doc.nudge(index, beats).ok(), expected) << where;
        tally.saw("nudge", answer(expected));
    }

    void setActive(int index, bool active)
    {
        const auto expected = list.setActive(index, active);
        ASSERT_EQ(doc.setActive(index, active).ok(), expected) << where;
        tally.saw("setActive", answer(expected));
    }

    void setShot(int index, const stemevents::Shot& shot)
    {
        const auto expected = list.setShot(index, shot);
        ASSERT_EQ(doc.setShot(index, shot).ok(), expected) << where;
        tally.saw("setShot", answer(expected));
    }

    // The deck's key: OneShotKeys edits the shown event with afterKey, setShot refuses at an end.
    void key(int index, stemevents::ShotKey key)
    {
        const auto valid = index >= 0 && index < (int)list.events().size();
        const auto expected = valid && list.setShot(index, stemevents::afterKey(stemevents::shotOf(list.events()[(size_t)index]), key));
        ASSERT_EQ(doc.applyKey(index, key).ok(), expected) << where;
        tally.saw("key", answer(expected));
    }

    void remove(int index)
    {
        const auto expected = list.remove(index);
        ASSERT_EQ(doc.eraseEvent(index).ok(), expected) << where;
        tally.saw("remove", answer(expected));
    }

    void queries(Draw& draw, int span)
    {
        const auto stem = draw.below(4);
        const auto beat = drawBeat(draw, span) + (draw.oneIn(2) ? 0.0 : 0.1 * draw.below(40));
        ASSERT_EQ(doc.indexAt(stem, beat), list.indexAt(stem, beat)) << where << " indexAt " << stem << " " << beat;
        ASSERT_EQ(doc.indexCovering(stem, beat), list.indexCovering(stem, beat)) << where << " covering " << stem << " " << beat;
        const auto standing = draw.below(2) == 1;
        ASSERT_EQ(doc.shownInSettings(stem, standing, beat), stemevents::shownInSettings(list, stem, standing, beat)) << where;
        for (int i = 0; i < 3; ++i)
        {
            const auto index = drawIndex(draw, (int)list.events().size());
            const auto shown = doc.shotAt(index);
            const auto valid = index >= 0 && index < (int)list.events().size();
            ASSERT_EQ(shown.has_value(), valid) << where;
            if (valid)
                ASSERT_TRUE(*shown == stemevents::shotOf(list.events()[(size_t)index])) << where;
        }
    }

    // The same events, field by field (toA3t is the deck list as the format carries it, raw values
    // kept), and each document change exactly one undo step back to the list before it.
    void compare(Draw& draw)
    {
        const auto asDeck = a3tadapter::toA3t(list, {});
        ASSERT_EQ(doc.events().size(), list.events().size()) << where;
        ASSERT_TRUE(doc.events() == asDeck) << where << " first difference at " << firstDifference(asDeck);
        // Read back as a file would be (shotsFrom: values mended, the slot rule applied again),
        // both give the same. The reading drops events only where the deck's own nudge let two
        // of one stem within the slot tolerance (it asks only the first in the slot).
        const auto readBack = a3tadapter::shotsFrom(doc.events());
        ASSERT_EQ(readBack.size(), a3tadapter::shotsFrom(asDeck).size()) << where;
        if (readBack.size() != list.events().size())
        {
            ASSERT_TRUE(twoShareASlot()) << where;
            ++tally.sharedSlots;
        }

        track();
        if (snapshots.size() >= 2 && draw.oneIn(8))
        {
            ASSERT_TRUE(doc.undo()) << where;
            ASSERT_TRUE(doc.events() == snapshots[snapshots.size() - 2]) << where << " undo is not one step";
            ASSERT_TRUE(doc.redo()) << where;
            ASSERT_TRUE(doc.events() == asDeck) << where << " redo";
            ++tally.undoChecks;
        }
    }

    // Back through the whole history (up to the document's cap), one step per change.
    void undoAll()
    {
        const auto steps = snapshots.size() - 1;
        for (size_t k = 1; k <= steps; ++k)
        {
            ASSERT_TRUE(doc.undo()) << "undo " << k;
            ASSERT_TRUE(doc.events() == snapshots[snapshots.size() - 1 - k]) << "undo " << k;
        }
        EXPECT_FALSE(doc.canUndo());
    }

    // The list after each change, as many as the document can undo, and the one before them.
    void track()
    {
        if (!snapshots.empty() && snapshots.back() == doc.events())
            return;
        snapshots.push_back(doc.events());
        if (snapshots.size() > (size_t)EventDocument::historyCap + 1)
            snapshots.pop_front();
        ++tally.changes;
    }

    const EventList& deck() const { return list; }
    std::string where;

private:
    bool twoShareASlot() const
    {
        const auto& events = list.events();
        for (size_t i = 0; i < events.size(); ++i)
            for (size_t j = i + 1; j < events.size(); ++j)
                if (events[i].stem == events[j].stem && std::abs(events[i].beat - events[j].beat) <= EventDocument::slotTolerance)
                    return true;
        return false;
    }

    size_t firstDifference(const std::vector<a3t::Event>& asDeck) const
    {
        for (size_t i = 0; i < std::min(asDeck.size(), doc.events().size()); ++i)
            if (!(asDeck[i] == doc.events()[i]))
                return i;
        return std::min(asDeck.size(), doc.events().size());
    }

    Tally& tally;
    EventList list;
    EventDocument doc{{}};
    std::deque<std::vector<a3t::Event>> snapshots{std::vector<a3t::Event>{}};
};

void press(Draw& draw, Pair& pair, int span)
{
    const auto stem = draw.below(4);
    const auto shape = draw.of(shapes);
    const auto beatNow = draw.oneIn(15) ? shotrecorder::noBeat : drawBeat(draw, span) + 0.01 * draw.below(400);
    const auto length = draw.of(lengths);
    const auto reversed = draw.below(2) == 1;
    const auto seed = draw.raw();
    const auto quantize = draw.below(2) == 1;
    const auto speed = draw.of(speeds);
    const auto live = draw.below(2) == 1;
    const auto e = live ? shotrecorder::eventForPress(stem, shape, draw.below(2) == 1, beatNow, length, reversed, seed, quantize, speed)
                        : shotrecorder::eventAtPlayhead(stem, shape, beatNow, length, reversed, seed, quantize, speed);
    if (e)
        pair.add(*e, "record");
}

void step(Draw& draw, Pair& pair, int span)
{
    const auto size = (int)pair.deck().events().size();
    switch (draw.below(20))
    {
    case 0: case 1: case 2: case 3: case 4: case 5:
        pair.add(drawEvent(draw, span));
        break;
    case 6: case 7:
        press(draw, pair, span);
        break;
    case 8: case 9: case 10:
    {
        const auto index = drawIndex(draw, size);
        pair.nudge(index, draw.of(nudges));
        break;
    }
    case 11: case 12:
    {
        const auto index = drawIndex(draw, size);
        pair.setActive(index, draw.below(2) == 1);
        break;
    }
    case 13: case 14:
    {
        const auto index = drawIndex(draw, size);
        pair.setShot(index, drawShot(draw));
        break;
    }
    case 15: case 16:
    {
        const auto index = drawIndex(draw, size);
        pair.key(index, draw.of(keys));
        break;
    }
    default:
        pair.remove(drawIndex(draw, size));
        break;
    }
}

struct Sequence
{
    std::uint64_t seed;
    int prefill; // adds before the checked steps (700 fills the list to 512)
    int steps;
    int span;    // beats drawn in -8 .. span-8
};

void runSequence(const Sequence& run, Tally& tally)
{
    Draw draw(run.seed);
    Pair pair(tally);
    for (int i = 0; i < run.prefill; ++i)
    {
        pair.where = "seed " + std::to_string(run.seed) + " prefill " + std::to_string(i);
        ASSERT_NO_FATAL_FAILURE(pair.add(drawEvent(draw, run.span)));
        pair.track();
    }
    for (int i = 0; i < run.steps; ++i)
    {
        pair.where = "seed " + std::to_string(run.seed) + " step " + std::to_string(i);
        ASSERT_NO_FATAL_FAILURE(step(draw, pair, run.span));
        ASSERT_NO_FATAL_FAILURE(pair.queries(draw, run.span));
        ASSERT_NO_FATAL_FAILURE(pair.compare(draw));
        ++tally.steps;
    }
    ASSERT_NO_FATAL_FAILURE(pair.undoAll());
}
} // namespace

TEST(EventDocumentParity, TheDocumentAnswersAsTheDecksList)
{
    const std::array<Sequence, 6> runs{{
        {0xa3d3c7e11ULL, 700, 600, 272}, // starts full: full and occupied both come up
        {1, 0, 500, 40},                 // a crowded short track: slot collisions
        {2, 0, 500, 272},
        {3, 200, 400, 24},
        {0x5eedULL, 0, 400, 12},
        {0xdecafULL, 900, 300, 600},
    }};
    Tally tally;
    for (const auto& run : runs)
    {
        ASSERT_NO_FATAL_FAILURE(runSequence(run, tally));
    }

    EXPECT_GE(tally.steps, 2000);
    EXPECT_GT(tally.undoChecks, 100);
    std::cout << "[ parity   ] " << tally.steps << " steps, " << tally.changes << " changes, " << tally.undoChecks
              << " undo checks, " << tally.sharedSlots << " steps with two events in one slot\n";
    // The sequences are worth their steps only if every answer comes up.
    for (const char* key : {"add -> added", "add -> occupied", "add -> full", "record -> added", "record -> occupied",
                            "record -> full", "nudge -> true", "nudge -> false", "setActive -> true", "setActive -> false",
                            "setShot -> true", "setShot -> false", "key -> true", "key -> false", "remove -> true",
                            "remove -> false"})
        EXPECT_TRUE(tally.sawAny(key)) << key;
}

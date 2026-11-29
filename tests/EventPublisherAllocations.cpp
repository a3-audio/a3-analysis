// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Its own runner (a3-analysis-alloc-tests): it replaces the global operator new to count, which
// must not leak into the shared runner. Only allocations on the counting thread between arm and
// disarm are counted.
#include "A3mkvFixture.h"
#include "A3tAdapter.h"
#include "EventBank.h"
#include "EventMarkers.h"
#include "EventPublisher.h"
#include "TrackEvents.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <memory>
#include <new>

namespace
{
thread_local bool counting = false;
std::atomic<long long> allocations{0};

void* allocate(std::size_t size)
{
    if (counting)
        allocations.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}

void* allocateAligned(std::size_t size, std::align_val_t alignment)
{
    if (counting)
        allocations.fetch_add(1, std::memory_order_relaxed);
    const auto align = (std::size_t)alignment;
    const auto rounded = (size + align - 1) / align * align;
    if (void* p = std::aligned_alloc(align, rounded == 0 ? align : rounded))
        return p;
    throw std::bad_alloc();
}

// Counts the allocations of this thread while it lives.
class AllocationCount
{
public:
    AllocationCount() : before(allocations.load()) { counting = true; }
    ~AllocationCount() { counting = false; }
    long long stop()
    {
        counting = false;
        return allocations.load() - before;
    }

private:
    long long before;
};
} // namespace

void* operator new(std::size_t size) { return allocate(size); }
void* operator new[](std::size_t size) { return allocate(size); }
void* operator new(std::size_t size, std::align_val_t a) { return allocateAligned(size, a); }
void* operator new[](std::size_t size, std::align_val_t a) { return allocateAligned(size, a); }
void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
    try { return allocate(size); } catch (...) { return nullptr; }
}
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept
{
    try { return allocate(size); } catch (...) { return nullptr; }
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { std::free(p); }
void operator delete[](void* p, std::align_val_t) noexcept { std::free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }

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

a3t::Event setpos(int stem, double beat, int points)
{
    a3t::Event e;
    e.type = a3t::EventType::setpos;
    e.stem = stem;
    e.beat = beat;
    for (int i = 1; i <= points; ++i)
        e.path.push_back({0.25 * i, (double)i, 0.0});
    return e;
}

a3t::Event setwidth(int stem, double beat, int points)
{
    a3t::Event e;
    e.type = a3t::EventType::setwidth;
    e.stem = stem;
    e.beat = beat;
    e.width = 60.0;
    for (int i = 1; i <= points; ++i)
        e.widthPath.push_back({0.25 * i, 60.0 + i});
    return e;
}

std::vector<a3t::Event> track()
{
    std::vector<a3t::Event> events;
    for (int i = 0; i < 40; ++i)
        events.push_back(shot(i % 4, 2.0 * i));
    for (int i = 0; i < 8; ++i)
    {
        events.push_back(setpos(i % 4, 4.0 * i + 1.0, 16));
        events.push_back(setwidth(i % 4, 4.0 * i + 1.0, 8));
    }
    a3t::sortEvents(events);
    return events;
}

struct Banks
{
    std::unique_ptr<EventBank> shots = std::make_unique<EventBank>();
    std::unique_ptr<PositionBank> positions = std::make_unique<PositionBank>();
    std::unique_ptr<WidthBank> widths = std::make_unique<WidthBank>();

    EventPublisher::Sinks sinks()
    {
        return {[this](const std::vector<stemevents::Event>& s) { shots->publish(s); },
                [this](const a3tadapter::PositionTable& p) { positions->publish(p); },
                [this](const a3tadapter::WidthTable& w) { widths->publish(w); }};
    }
};
} // namespace

TEST(EventPublisherAllocations, TheCounterCounts)
{
    AllocationCount count;
    auto p = std::make_unique<int>(1);
    EXPECT_EQ(count.stop(), 1);
}

// The edit is the document's business (it keeps history); the publish after it is the
// publisher's: drained under the counter, it allocates nothing, sinks into triple buffers included.
TEST(EventPublisherAllocations, APublishAfterTheFirstAllocatesNothing)
{
    EventDocument doc(track());
    Banks banks;
    EventPublisher publisher(doc, banks.sinks());

    doc.beginGroup();
    ASSERT_TRUE(doc.nudge(doc.indexAt(1, 2.0), 0.5).ok());
    auto longer = doc.events()[(size_t)doc.indexAt(0, 1.0, a3t::EventType::setpos)];
    longer.path.push_back({longer.path.back().beatOffset + 1.0, 90.0, 10.0});
    ASSERT_TRUE(doc.replaceEvent(doc.indexAt(0, 1.0, a3t::EventType::setpos), longer).ok());
    ASSERT_TRUE(doc.eraseEvent(doc.indexAt(2, 4.0)).ok());

    AllocationCount count;
    const auto drained = publisher.drain();
    const auto counted = count.stop();
    EXPECT_TRUE(drained);
    EXPECT_EQ(counted, 0);
    doc.endGroup();

    AllocationCount again;
    publisher.publish();
    EXPECT_EQ(again.stop(), 0);
    EXPECT_EQ(banks.shots->acquire().count, 39);
}

// The paths' working memory is reserved up front: a path as long as the format allows, never
// seen before, still allocates nothing.
TEST(EventPublisherAllocations, ALongestPathAllocatesNothing)
{
    EventDocument doc(track());
    Banks banks;
    EventPublisher publisher(doc, banks.sinks());
    doc.beginGroup();
    const auto index = doc.indexAt(3, 13.0, a3t::EventType::setpos);
    ASSERT_GE(index, 0);
    auto longest = doc.events()[(size_t)index];
    longest.path.clear();
    for (int i = 1; i <= a3t::maxPathPoints; ++i)
        longest.path.push_back({0.125 * i, 1.0, 1.0});
    ASSERT_TRUE(doc.replaceEvent(index, longest).ok());

    AllocationCount count;
    publisher.drain();
    EXPECT_EQ(count.stop(), 0);
    doc.endGroup();
    const auto& table = banks.positions->acquire();
    const auto played = std::find_if(table.begin(), table.end(), [](const auto& p) { return p.stem == 3 && p.beat == 13.0; });
    ASSERT_NE(played, table.end());
    EXPECT_EQ(played->pathCount, a3t::maxPathPoints);
}

// A3 Tunes' strip builds its markers on every edit: the fill-into forms keep their memory too.
TEST(EventPublisherAllocations, TheStripsBuildsAllocateNothingTheSecondTime)
{
    const auto events = track();
    stemevents::EventList shots;
    auto positions = std::make_unique<a3tadapter::PositionTable>();
    auto widths = std::make_unique<a3tadapter::WidthTable>();
    a3tadapter::TableBuffers buffers;
    std::vector<eventmarkers::Marker> markers;
    eventmarkers::MarkerBuffers markerBuffers;
    auto build = [&] {
        a3tadapter::shotsFrom(events, shots);
        a3tadapter::positionsFrom(events, *positions, buffers);
        a3tadapter::widthsFrom(events, *widths, buffers);
        eventmarkers::markersFrom(shots, *positions, *widths, markers, markerBuffers);
    };
    build();

    AllocationCount count;
    build();
    EXPECT_EQ(count.stop(), 0);
    EXPECT_EQ(markers.size(), 40u + 8u + 8u);
}

// TrackEvents feeds the deck's motion through its publisher: an undo or redo of a shot edit, once
// the buffers have grown, allocates nothing on its way to the triple buffers -- the publish, the
// list the deck reads (list()), the check whether the tables changed. (The edit itself keeps history
// and allocates; undoing a path edit copies the path.)
TEST(EventPublisherAllocations, NoAllocationOnTheSecondPublish)
{
    TempDir temp;
    a3t::A3tData data;
    data.events = track();
    const auto file = makeA3mkv(temp, "Song.a3mkv", data, 0.2);

    Banks banks;
    const auto sinks = banks.sinks();
    TrackEvents events({[] {}, sinks.shots, sinks.positions, sinks.widths});
    events.load(file);
    ASSERT_EQ(events.list().events().size(), 40u);
    ASSERT_TRUE(events.change([](stemevents::EventList& list) { return list.setActive(3, false); }, 1.0));
    ASSERT_TRUE(events.undo(2.0));
    ASSERT_TRUE(events.redo(3.0));

    AllocationCount count;
    const auto undone = events.undo(4.0);
    const auto redone = events.redo(5.0);
    EXPECT_EQ(count.stop(), 0);
    EXPECT_TRUE(undone);
    EXPECT_TRUE(redone);
    EXPECT_FALSE(events.list().events()[3].active);
    EXPECT_EQ(banks.shots->acquire().count, 40);
}

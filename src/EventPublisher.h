// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "A3tAdapter.h"
#include "EventDocument.h"
#include "PositionEvents.h"
#include "StemEvents.h"

#include <functional>
#include <memory>
#include <vector>

// The one way from an EventDocument to an audio thread. After every change of the document it
// rebuilds what the audio thread plays -- the shots, the position table, the width table, as the
// a3tadapter functions make them -- into buffers of its own and hands them to the sinks, which copy
// them into their triple buffers (EventBank.h). It runs on the editing (message) thread and never
// touches the audio thread's side.
//
// When it publishes: an edit, undo or redo outside a group publishes at once, so one undo step is
// one publish. Inside a group (a REC gesture) a change only makes it pending; the caller's timer
// calls drain(), which publishes when something is pending, and the close of the group publishes
// what is left. A gesture so reaches the audio thread at most at the timer's rate, plus once at its
// end; the publisher keeps no clock of its own.
//
// Memory: its buffers are sized by the first build, the paths' working memory up front; a later
// publish allocates nothing while the document holds no more shots.
class EventPublisher : private EventDocument::Listener
{
public:
    // Each is called with the newest list on every publish; an empty one is skipped.
    struct Sinks
    {
        std::function<void(const std::vector<stemevents::Event>&)> shots;
        std::function<void(const a3tadapter::PositionTable&)> positions;
        std::function<void(const a3tadapter::WidthTable&)> widths;
    };

    // Listens to the document and publishes it once. The document must outlive the publisher.
    EventPublisher(EventDocument&, Sinks);
    ~EventPublisher() override;
    EventPublisher(const EventPublisher&) = delete;
    EventPublisher& operator=(const EventPublisher&) = delete;

    // The caller's timer: publishes if a change inside a group waits; true if it did.
    bool drain();
    // Rebuilds and hands over now. For a document that was assigned anew, which tells nothing.
    void publish();

    bool pending() const { return waiting; }
    long long publishCount() const { return published; }

    // What the last publish handed over.
    const std::vector<stemevents::Event>& shots() const { return shotList.events(); }
    const a3tadapter::PositionTable& positions() const { return *positionTable; }
    const a3tadapter::WidthTable& widths() const { return *widthTable; }

private:
    void documentChanged(EventDocument::Notice) override;

    EventDocument& document;
    Sinks sinks;
    stemevents::EventList shotList;
    // About 280 kB each: on the heap, so a publisher can live on a stack.
    std::unique_ptr<a3tadapter::PositionTable> positionTable;
    std::unique_ptr<a3tadapter::WidthTable> widthTable;
    a3tadapter::TableBuffers buffers;
    bool waiting = false;
    long long published = 0;
};

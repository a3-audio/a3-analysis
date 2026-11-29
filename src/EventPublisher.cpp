// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "EventPublisher.h"

EventPublisher::EventPublisher(EventDocument& doc, Sinks newSinks)
    : document(doc), sinks(std::move(newSinks)), positionTable(std::make_unique<a3tadapter::PositionTable>()),
      widthTable(std::make_unique<a3tadapter::WidthTable>())
{
    document.addListener(this);
    publish();
}

EventPublisher::~EventPublisher()
{
    document.removeListener(this);
}

bool EventPublisher::drain()
{
    if (!waiting)
        return false;
    publish();
    return true;
}

void EventPublisher::publish()
{
    const auto& events = document.events();
    a3tadapter::shotsFrom(events, shotList);
    a3tadapter::positionsFrom(events, *positionTable, buffers);
    a3tadapter::widthsFrom(events, *widthTable, buffers);
    waiting = false;
    ++published;

    if (sinks.shots)
        sinks.shots(shotList.events());
    if (sinks.positions)
        sinks.positions(*positionTable);
    if (sinks.widths)
        sinks.widths(*widthTable);
}

void EventPublisher::documentChanged(EventDocument::Notice notice)
{
    if (notice != EventDocument::Notice::groupClosed)
        waiting = true;
    if (waiting && !document.inGroup())
        publish();
}

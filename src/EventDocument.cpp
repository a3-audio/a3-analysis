// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "EventDocument.h"

#include "A3tAdapter.h"

#include <a3t/Model.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace
{
constexpr int unknownSlot = 3; // a3t::EventList::slotKind of an unknown event: never occupied
static_assert(a3t::maxEvents == stemevents::maxEvents, "the deck's list and the format hold as many events");

const std::string noSuchEvent = "no such event";
const std::string slotTaken = "this stem already has an event of that kind on that beat";

int slotKindOf(a3t::EventType type)
{
    a3t::Event probe;
    probe.type = type;
    return a3t::EventList::slotKind(probe);
}

// The deck's slot (stemevents::EventList::indexAt), per slot kind.
bool inDeckSlot(const a3t::Event& e, int stem, double beat, int kind)
{
    return kind != unknownSlot && a3t::EventList::slotKind(e) == kind && e.stem == stem
        && std::abs(e.beat - beat) <= EventDocument::slotTolerance;
}

bool legalShot(const stemevents::Shot& shot)
{
    return motionlite::validLength(shot.lengthBars) == shot.lengthBars && motionlite::validSpeed(shot.speed) == shot.speed;
}

// a3t::EventList's order (Events.cpp keeps its comparator private): beat, stem, position before
// shot before width.
bool sortsBefore(const a3t::Event& a, const a3t::Event& b)
{
    if (a.beat != b.beat)
        return a.beat < b.beat;
    if (a.stem != b.stem)
        return a.stem < b.stem;
    return a3t::EventList::slotKind(a) < a3t::EventList::slotKind(b);
}

bool sameSlot(const a3t::Event& a, const a3t::Event& b)
{
    const auto kind = a3t::EventList::slotKind(a);
    return kind != unknownSlot && a.stem == b.stem && a.beat == b.beat && kind == a3t::EventList::slotKind(b);
}

EventDocument::Change inverseOf(const EventDocument::Change& change)
{
    return {change.after, change.before, change.toIndex, change.fromIndex};
}

size_t pathPoints(const a3t::Event& e)
{
    return e.path.size() + e.widthPath.size();
}

std::string problemWithShot(const a3t::Event& e)
{
    // a3t's sets are motionlite's (validLength, validSpeed): what StemDeck's keys can reach.
    if (a3t::validBars(e.bars) != e.bars)
        return "a shot is 1/4, 1/2, 1, 2, 4 or 8 bars long";
    if (a3t::validSpeed(e.speed) != e.speed)
        return "a shot's tempo is x1/4, x1/2, x1, x2 or x4";
    return {};
}

std::string problemWithStart(const a3t::Event& e)
{
    if (!std::isfinite(e.azimuth) || !std::isfinite(e.elevation))
        return "the start direction must be finite";
    if (std::abs(e.elevation) > 90.0)
        return "the elevation is within -90 and 90 degrees";
    return {};
}
// The format's own path check of the event alone, without the "event N: " it names it by. a3t speaks
// JUCE strings; this is the one place that turns one into the document's std::string.
std::string pathProblemOf(const a3t::Event& event)
{
    a3t::A3tData alone;
    alone.events = {event};
    const auto problem = a3t::checkEventPaths(alone).toStdString();
    const auto colon = problem.find(": ");
    return colon == std::string::npos ? std::string() : problem.substr(colon + 2);
}
} // namespace

EventDocument::EventDocument(std::vector<a3t::Event> sortedEvents) : list(std::move(sortedEvents))
{
}

void EventDocument::setKindRule(KindRule rule)
{
    kindRule.rule = std::move(rule);
}

std::string EventDocument::kindProblem(a3t::EventType type) const
{
    return kindRule.rule ? kindRule.rule(type) : std::string();
}

int EventDocument::select(int index)
{
    selection = index >= 0 && index < (int)list.size() ? index : -1;
    return selection;
}

std::string EventDocument::problemWith(const a3t::Event& event, int ignoreIndex) const
{
    if (auto problem = kindProblem(event.type); !problem.empty())
        return problem;
    if (event.stem < 0 || event.stem >= a3t::numStems)
        return "a deck has stems 1 to " + std::to_string(a3t::numStems);
    if (!std::isfinite(event.beat))
        return "the beat must be finite";
    if (event.type == a3t::EventType::shot)
        if (const auto problem = problemWithShot(event); !problem.empty())
            return problem;
    if (event.type == a3t::EventType::setpos)
        if (const auto problem = problemWithStart(event); !problem.empty())
            return problem;

    if (const auto problem = pathProblemOf(event); !problem.empty())
        return problem;

    const auto replacing = ignoreIndex >= 0 && ignoreIndex < (int)list.size();
    if (!replacing && (int)list.size() >= a3t::maxEvents)
        return "a track holds at most " + std::to_string(a3t::maxEvents) + " events";
    size_t points = pathPoints(event);
    for (int i = 0; i < (int)list.size(); ++i)
    {
        if (i == ignoreIndex)
            continue;
        if (sameSlot(list[(size_t)i], event))
            return "this stem already has an event of that kind on that beat";
        points += pathPoints(list[(size_t)i]);
    }
    if (points > (size_t)a3t::maxPathPointsPerFile)
        return "a track holds at most " + std::to_string(a3t::maxPathPointsPerFile) + " path points";
    return {};
}

int EventDocument::sortedPosition(const a3t::Event& event) const
{
    return (int)(std::upper_bound(list.begin(), list.end(), event, sortsBefore) - list.begin());
}

// Changes are replayed exactly: an erase takes fromIndex out, an insert puts the event at toIndex.
void EventDocument::apply(const Change& change)
{
    const auto selectedBefore = selection;
    if (change.before)
        list.erase(list.begin() + change.fromIndex);
    if (change.after)
        list.insert(list.begin() + change.toIndex, *change.after);

    if (change.before && selectedBefore == change.fromIndex)
        selection = change.after ? change.toIndex : -1;
    else if (selectedBefore >= 0)
    {
        auto moved = selectedBefore;
        if (change.before && change.fromIndex < moved)
            --moved;
        if (change.after && change.toIndex <= moved)
            ++moved;
        selection = moved;
    }
}

void EventDocument::record(const Change& change)
{
    history.erase(history.begin() + (std::ptrdiff_t)position, history.end());
    if (groupDepth > 0 && groupHasStep)
    {
        history.back().changes.push_back(change);
        listeners.notify(Notice::edited);
        return;
    }
    if (joinsLastStep())
    {
        // A new mark: the document differs from what a save at the old one wrote (dirty()).
        auto& step = history.back();
        step.changes.push_back(change);
        step.stateAfter = nextState++;
        state = joinMark = step.stateAfter;
        groupHasStep = groupDepth > 0;
        listeners.notify(Notice::edited);
        return;
    }
    history.push_back({{change}, state, nextState++});
    state = history.back().stateAfter;
    groupHasStep = groupDepth > 0;
    if (joinMark != noJoin)
        joinMark = state;
    if ((int)history.size() > historyCap)
        history.pop_front();
    position = history.size();
    listeners.notify(Notice::edited);
}

void EventDocument::selectResultOf(const Change& change)
{
    if (change.after)
        selection = change.toIndex;
}

bool EventDocument::undo()
{
    if (!canUndo())
        return false;
    const auto& step = history[--position];
    for (auto it = step.changes.rbegin(); it != step.changes.rend(); ++it)
        apply(inverseOf(*it));
    selectResultOf(inverseOf(step.changes.front()));
    state = step.stateBefore;
    listeners.notify(Notice::undone);
    return true;
}

bool EventDocument::redo()
{
    if (!canRedo())
        return false;
    const auto& step = history[position++];
    for (const auto& change : step.changes)
        apply(change);
    selectResultOf(step.changes.back());
    state = step.stateAfter;
    listeners.notify(Notice::redone);
    return true;
}

void EventDocument::joinEdits(long long mark)
{
    joinMark = mark;
}

// The step done last, while the document still stands where the gesture's previous edit left it.
// Marks never repeat (nextState only grows), so an undo, a redo or another edit in between can never
// make an older step look like the gesture's.
bool EventDocument::joinsLastStep() const
{
    return joinMark > 0 && position > 0 && state == joinMark && history[position - 1].stateAfter == joinMark;
}

void EventDocument::beginGroup()
{
    if (groupDepth++ == 0)
        groupHasStep = false;
}

void EventDocument::endGroup()
{
    if (groupDepth == 0 || --groupDepth > 0)
        return;
    const auto recorded = groupHasStep;
    groupHasStep = false;
    if (recorded)
        listeners.notify(Notice::groupClosed);
}

EventDocument::Edit EventDocument::insertEvent(a3t::Event event)
{
    Edit edit;
    edit.error = problemWith(event);
    if (!edit.ok())
        return edit;
    return insertUnchecked(std::move(event));
}

EventDocument::Edit EventDocument::insertUnchecked(a3t::Event event)
{
    Edit edit;
    edit.change.toIndex = sortedPosition(event);
    edit.change.after = std::move(event);
    apply(edit.change);
    record(edit.change);
    edit.index = edit.change.toIndex;
    return edit;
}

EventDocument::Edit EventDocument::eraseEvent(int index)
{
    Edit edit;
    if (index < 0 || index >= (int)list.size())
    {
        edit.error = "no such event";
        return edit;
    }
    edit.change.before = list[(size_t)index];
    edit.change.fromIndex = index;
    apply(edit.change);
    record(edit.change);
    return edit;
}

EventDocument::Edit EventDocument::replaceEvent(int index, a3t::Event event)
{
    Edit edit;
    if (index < 0 || index >= (int)list.size())
    {
        edit.error = "no such event";
        return edit;
    }
    edit.error = problemWith(event, index);
    if (!edit.ok())
        return edit;
    return replaceUnchecked(index, std::move(event));
}

EventDocument::Change EventDocument::replacing(int index, a3t::Event event) const
{
    Change change;
    change.before = list[(size_t)index];
    change.fromIndex = index;
    // Where it lands once taken out: the position in the list without it.
    auto without = list;
    without.erase(without.begin() + index);
    change.toIndex = (int)(std::upper_bound(without.begin(), without.end(), event, sortsBefore) - without.begin());
    change.after = std::move(event);
    return change;
}

EventDocument::Edit EventDocument::replaceUnchecked(int index, a3t::Event event)
{
    Edit edit;
    edit.change = replacing(index, std::move(event));
    apply(edit.change);
    record(edit.change);
    edit.index = edit.change.toIndex;
    return edit;
}

bool EventDocument::dirty() const
{
    return state != savedState;
}

void EventDocument::markSaved()
{
    savedState = state;
}


bool EventDocument::validIndex(int index) const
{
    return index >= 0 && index < (int)list.size();
}

EventDocument::Edit EventDocument::refused(std::string why)
{
    Edit edit;
    edit.error = std::move(why);
    return edit;
}

// The deck's edit of the event at a valid `index`: under Rules::format checked as replaceEvent
// checks; an event left exactly as it was is a yes without a step.
EventDocument::Edit EventDocument::deckReplace(int index, a3t::Event updated, Rules rules)
{
    if (rules == Rules::format)
        if (auto problem = problemWith(updated, index); !problem.empty())
            return refused(std::move(problem));
    if (updated == list[(size_t)index])
    {
        Edit unchanged;
        unchanged.index = index;
        return unchanged;
    }
    return replaceUnchecked(index, std::move(updated));
}

EventDocument::Placed EventDocument::add(a3t::Event event, Rules rules)
{
    Placed placed;
    if (auto problem = kindProblem(event.type); !problem.empty())
    {
        placed.result = Add::invalid;
        placed.error = std::move(problem);
        return placed;
    }
    if (indexAt(event.stem, event.beat, event.type) >= 0)
    {
        placed.result = Add::occupied;
        placed.error = slotTaken;
        return placed;
    }
    if ((int)list.size() >= a3t::maxEvents)
    {
        placed.result = Add::full;
        placed.error = "a track holds at most " + std::to_string(a3t::maxEvents) + " events";
        return placed;
    }
    if (rules == Rules::format)
        if (auto problem = problemWith(event); !problem.empty())
        {
            placed.result = Add::invalid;
            placed.error = std::move(problem);
            return placed;
        }
    placed.result = Add::added;
    placed.index = insertUnchecked(std::move(event)).index;
    return placed;
}

EventDocument::Edit EventDocument::nudge(int index, double beats, Rules rules)
{
    if (!validIndex(index))
        return refused(noSuchEvent);
    auto moved = list[(size_t)index];
    moved.beat += beats;
    moved.origin = a3t::Origin::hand;
    // The deck asks for the first event in the target slot, which may be this one even when a
    // later one is within the tolerance too.
    const auto target = indexAt(moved.stem, moved.beat, moved.type);
    if (target >= 0 && target != index)
        return refused(slotTaken);
    return deckReplace(index, std::move(moved), rules);
}

EventDocument::Edit EventDocument::setActive(int index, bool active, Rules rules)
{
    if (!validIndex(index))
        return refused(noSuchEvent);
    auto updated = list[(size_t)index];
    updated.active = active;
    updated.origin = a3t::Origin::hand;
    return deckReplace(index, std::move(updated), rules);
}

EventDocument::Edit EventDocument::setShot(int index, const stemevents::Shot& shot, Rules rules)
{
    const auto current = shotAt(index);
    if (!current)
        return refused(validIndex(index) ? "not a shot" : noSuchEvent);
    if (!legalShot(shot))
        return refused("a shot is 1/4 to 8 bars long and x1/4 to x4 fast");
    if (*current == shot)
        return refused("the event already has this shot");
    auto updated = list[(size_t)index];
    updated.shape = a3tadapter::a3tShapeOf(shot.shape);
    updated.bars = shot.lengthBars;
    updated.reversed = shot.reversed;
    updated.speed = shot.speed;
    updated.origin = a3t::Origin::hand;
    return deckReplace(index, std::move(updated), rules);
}

EventDocument::Edit EventDocument::applyKey(int index, stemevents::ShotKey key, Rules rules)
{
    const auto current = shotAt(index);
    if (!current)
        return refused(validIndex(index) ? "not a shot" : noSuchEvent);
    return setShot(index, stemevents::afterKey(*current, key), rules);
}

int EventDocument::shotIndex(int stem, double beat) const
{
    for (int i = 0; i < (int)list.size(); ++i)
        if (list[(size_t)i].type == a3t::EventType::shot && list[(size_t)i].stem == stem && list[(size_t)i].beat == beat)
            return i;
    return -1;
}

// Both lists of shots are in the deck's order, (beat, stem) unique within each, so one walk pairs
// them: an equal pair stays, a pair on one (beat, stem) that differs is replaced, the rest goes or
// comes. Erases run first, from the back, so the indices taken stay right; the replacements and
// inserts then each find their place in the list as it stands, the way the changes replay.
EventDocument::Replace EventDocument::replaceShots(const std::vector<stemevents::Event>& shots)
{
    std::vector<a3t::Event> wanted;
    wanted.reserve(shots.size());
    for (const auto& e : shots)
        wanted.push_back(a3tadapter::toA3tShot(e));

    std::vector<int> held;
    for (int i = 0; i < (int)list.size(); ++i)
        if (list[(size_t)i].type == a3t::EventType::shot)
            held.push_back(i);
    if (list.size() - held.size() + wanted.size() > (size_t)a3t::maxEvents)
        return Replace::full;

    auto keyBefore = [](const a3t::Event& a, const a3t::Event& b) {
        return a.beat != b.beat ? a.beat < b.beat : a.stem < b.stem;
    };
    // A replaced shot is found again by its (stem, beat): the erases move it.
    using Slot = std::optional<std::pair<int, double>>;
    std::vector<int> erased;                    // indices into list
    std::vector<std::pair<Slot, size_t>> placed; // (the shot it replaces, if any; index into wanted)
    size_t h = 0, w = 0;
    while (h < held.size() || w < wanted.size())
    {
        const auto* had = h < held.size() ? &list[(size_t)held[h]] : nullptr;
        const auto* want = w < wanted.size() ? &wanted[w] : nullptr;
        if (had != nullptr && want != nullptr && *had == *want)
        {
            ++h;
            ++w;
        }
        else if (want == nullptr || (had != nullptr && keyBefore(*had, *want)))
            erased.push_back(held[h++]);
        else if (had == nullptr || keyBefore(*want, *had))
            placed.push_back({std::nullopt, w++});
        else
        {
            placed.push_back({Slot({had->stem, had->beat}), w++});
            ++h;
        }
    }
    if (erased.empty() && placed.empty())
        return Replace::unchanged;

    beginGroup();
    for (auto it = erased.rbegin(); it != erased.rend(); ++it)
    {
        Change change;
        change.before = list[(size_t)*it];
        change.fromIndex = *it;
        apply(change);
        record(change);
    }
    for (const auto& [slot, index] : placed)
    {
        Change change;
        if (slot)
            change = replacing(shotIndex(slot->first, slot->second), wanted[index]);
        else
        {
            change.toIndex = sortedPosition(wanted[index]);
            change.after = wanted[index];
        }
        apply(change);
        record(change);
    }
    endGroup();
    return Replace::replaced;
}

std::optional<stemevents::Shot> EventDocument::shotAt(int index) const
{
    if (!validIndex(index) || list[(size_t)index].type != a3t::EventType::shot)
        return std::nullopt;
    return stemevents::shotOf(a3tadapter::shotAsIs(list[(size_t)index]));
}

int EventDocument::indexAt(int stem, double beat, a3t::EventType type) const
{
    const auto kind = slotKindOf(type);
    for (int i = 0; i < (int)list.size(); ++i)
        if (inDeckSlot(list[(size_t)i], stem, beat, kind))
            return i;
    return -1;
}

// Sorted by beat: the last match is the latest start.
int EventDocument::indexCovering(int stem, double beat) const
{
    int found = -1;
    for (int i = 0; i < (int)list.size(); ++i)
    {
        const auto& e = list[(size_t)i];
        if (e.beat - slotTolerance > beat)
            break;
        if (e.type != a3t::EventType::shot)
            continue;
        const auto end = e.beat + e.bars * motionlite::beatsPerBar;
        if (e.stem == stem && beat < end)
            found = i;
    }
    return found;
}

int EventDocument::shownInSettings(int stem, bool standing, double playheadBeat) const
{
    if (!standing || !std::isfinite(playheadBeat))
        return -1;
    return indexCovering(stem, playheadBeat);
}

void EventDocument::addListener(Listener* listener)
{
    listeners.add(listener);
}

void EventDocument::removeListener(Listener* listener)
{
    listeners.remove(listener);
}

void EventDocument::ListenerList::add(Listener* listener)
{
    if (std::find(listeners.begin(), listeners.end(), listener) == listeners.end())
        listeners.push_back(listener);
}

void EventDocument::ListenerList::remove(Listener* listener)
{
    listeners.erase(std::remove(listeners.begin(), listeners.end(), listener), listeners.end());
}

void EventDocument::ListenerList::notify(Notice notice) const
{
    for (auto* listener : listeners)
        listener->documentChanged(notice);
}

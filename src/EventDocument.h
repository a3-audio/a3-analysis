// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// The events of the open track while they are edited: no window, no file. Every edit is checked
// against what the format and StemDeck accept and refused whole (nothing changes) when it fails;
// the deck's own edits (add, nudge, ...) default to the deck's rules alone (Rules::deck).
#pragma once

#include "StemEvents.h"

#include <a3t/Events.h>

#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>

class EventDocument
{
public:
    // One edit as it happened: the event before (none for an insert) at `fromIndex`, and after
    // (none for an erase) at `toIndex`.
    struct Change
    {
        std::optional<a3t::Event> before, after;
        int fromIndex = -1, toIndex = -1;
    };

    struct Edit
    {
        std::string error; // why it was refused; empty when done
        int index = -1;     // where the event now is; -1 after an erase or a refusal
        Change change;

        bool ok() const { return error.empty(); }
    };

    // Which rules an edit of the deck's kind is checked against. deck: exactly what StemDeck's
    // stemevents::EventList accepts (values unchecked, e.g. a 3-bar shot is kept); format: that,
    // and what problemWith would refuse.
    enum class Rules { deck, format };

    // EventList::Add, plus invalid: refused by Rules::format on the event's values, or (under both
    // rules) a kind the kind rule refuses.
    enum class Add { added, occupied, full, invalid };

    struct Placed
    {
        Add result = Add::invalid;
        int index = -1;     // where the event now is; -1 when refused
        std::string error;  // why it was refused; empty when added
        bool ok() const { return result == Add::added; }
    };

    // "The same slot" of the deck: one stem, one slot kind, beats this close (float arithmetic on
    // the grid). stemevents' own value.
    static constexpr double slotTolerance = 1e-6;

    // `events` sorted as a3t::EventList sorts them (as the reader gives them).
    explicit EventDocument(std::vector<a3t::Event> sortedEvents);

    const std::vector<a3t::Event>& events() const { return list; }

    // -1, or an index outside the list, selects nothing. Returns what is selected.
    int select(int index);
    int selected() const { return selection; }

    Edit insertEvent(a3t::Event);
    Edit eraseEvent(int index);
    Edit replaceEvent(int index, a3t::Event);

    // The deck's edits (stemevents::EventList's, with the same answers). Each accepted change is
    // one undo step; an accepted edit that leaves the event exactly as it was (a nudge by 0 of a
    // hand event, ACTIVE to what it is) says yes and records nothing. Refused: nothing changes.
    //
    // add: occupied when the slot is taken (checked first), full at a3t::maxEvents. The origin
    // stays as given.
    Placed add(a3t::Event, Rules = Rules::deck);
    // nudge, setActive, setShot make the event a hand one, as the deck does. nudge is refused when
    // the first event in the target slot is another one.
    Edit nudge(int index, double beats, Rules = Rules::deck);
    Edit setActive(int index, bool active, Rules = Rules::deck);
    // The clip settings' edit of a shot: refused for a non-shot, a length or tempo outside their
    // sets (under both rules), or the shot the event already is.
    Edit setShot(int index, const stemevents::Shot&, Rules = Rules::deck);
    // The clip settings' key: setShot with stemevents::afterKey of the event's shot.
    Edit applyKey(int index, stemevents::ShotKey, Rules = Rules::deck);

    // The deck's whole-list edit (TrackEvents::change hands StemDeck's EventList to an edit it cannot
    // see into): the shots become `shots`, as given (Rules::deck: values unchecked, origin kept),
    // every other event stays as it is. `shots` in the deck's order (beat, then stem), as an
    // EventList holds them. Only what differs changes (a shot whose fields changed is replaced in
    // place, so a selection of it holds), all of it one undo step. unchanged: the shots are already
    // these, nothing recorded or told. full: the other events and `shots` together exceed
    // a3t::maxEvents; nothing changes.
    enum class Replace { replaced, unchanged, full };
    Replace replaceShots(const std::vector<stemevents::Event>& shots);

    // The shot of the event at `index`, as the clip settings show it; none for a non-shot.
    std::optional<stemevents::Shot> shotAt(int index) const;
    // The first event in the slot (stem, beat within slotTolerance, kind of `type`); -1 if none.
    int indexAt(int stem, double beat, a3t::EventType type = a3t::EventType::shot) const;
    // stemevents::EventList::indexCovering over the shots: the stem's shot whose length (as it is,
    // valid or not) holds `beat`; of two, the later start. Active or not.
    int indexCovering(int stem, double beat) const;
    // stemevents::shownInSettings: indexCovering while the deck stands with a grid, else -1.
    int shownInSettings(int stem, bool standing, double playheadBeat) const;

    bool dirty() const;
    void markSaved();

    // Every accepted edit is one step, or part of the open group (one REC gesture is one step).
    // At most historyCap steps are kept; the oldest goes first. Undo and redo select the event
    // they brought back (nothing when they took it out).
    static constexpr int historyCap = 500;
    bool undo();
    bool redo();
    bool canUndo() const { return position > 0; }
    bool canRedo() const { return position < history.size(); }
    void beginGroup();
    void endGroup();
    bool inGroup() const { return groupDepth > 0; }

    // A gesture's edits as one step without a group (a group holds the publish back until it
    // closes, and the motion must follow every detent of an encoder). While joining, an edit joins
    // the last step done if the document still stands where the gesture's previous edit left it
    // (`mark`), and the mark moves on with it; anything done, undone or redone in between ends it,
    // and the edit begins a step of its own. newStep: the first edit begins the gesture's step, the
    // rest join it. noJoin ends joining; a caller always ends it, so no later edit joins by accident.
    static constexpr long long newStep = -1, noJoin = 0;
    // Where the document stands: changes with every recorded edit, undo and redo, never repeats.
    long long mark() const { return state; }
    void joinEdits(long long mark);

    // What a listener is told, after it happened: an accepted edit (one per change, also inside a
    // group), an undo, a redo, and the close of the outermost group when it recorded a step.
    // Refusals and edits that change nothing tell nothing.
    enum class Notice { edited, undone, redone, groupClosed };
    struct Listener
    {
        virtual ~Listener() = default;
        // Runs on the editing thread. It may read the document, not edit it or change the listeners.
        virtual void documentChanged(Notice) = 0;
    };
    // A listener added twice is told once. Listeners belong to this object: a copy of the document
    // starts with none, and assigning a document to it keeps its own (and tells them nothing).
    void addListener(Listener*);
    void removeListener(Listener*);

    // Which kinds the document may hold, from where its events are kept (EventSaveTarget::cannotKeep):
    // why an event of a type cannot be kept, empty when it can. An insert, a replace or an add of a
    // kind it names is refused with that reason (under both rules); none set: every kind. Events
    // already held are not checked. Like the listeners, the rule is not copied with the document.
    using KindRule = std::function<std::string(a3t::EventType)>;
    void setKindRule(KindRule);

    // Why the format or StemDeck would refuse `event` in this document (beside the event at
    // `ignoreIndex`, the one it replaces); empty when it fits.
    std::string problemWith(const a3t::Event& event, int ignoreIndex = -1) const;

private:
    // One undo step; the states name the document before and after it, for dirty().
    struct Step
    {
        std::vector<Change> changes;
        long long stateBefore = 0, stateAfter = 0;
    };

    bool validIndex(int index) const;
    bool joinsLastStep() const;
    std::string kindProblem(a3t::EventType) const;
    static Edit refused(std::string why);
    Edit insertUnchecked(a3t::Event);
    Edit replaceUnchecked(int index, a3t::Event);
    Change replacing(int index, a3t::Event) const;
    int shotIndex(int stem, double beat) const;
    Edit deckReplace(int index, a3t::Event updated, Rules);
    void apply(const Change&);
    void record(const Change&);
    void selectResultOf(const Change&);
    int sortedPosition(const a3t::Event&) const;

    // Not copied with the document (see addListener).
    class ListenerList
    {
    public:
        ListenerList() = default;
        ListenerList(const ListenerList&) {}
        ListenerList& operator=(const ListenerList&) { return *this; }

        void add(Listener*);
        void remove(Listener*);
        void notify(Notice) const;

    private:
        std::vector<Listener*> listeners;
    };

    // Not copied with the document (see setKindRule).
    class KindRuleSlot
    {
    public:
        KindRuleSlot() = default;
        KindRuleSlot(const KindRuleSlot&) {}
        KindRuleSlot& operator=(const KindRuleSlot&) { return *this; }

        KindRule rule;
    };

    std::vector<a3t::Event> list;
    ListenerList listeners;
    KindRuleSlot kindRule;
    int selection = -1;
    long long state = 0, savedState = 0, nextState = 1;
    std::deque<Step> history;
    size_t position = 0; // history[0, position) is applied
    int groupDepth = 0;
    bool groupHasStep = false;
    long long joinMark = noJoin;
};

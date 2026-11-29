// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "EventDocument.h"
#include "PathRecorder.h"

#include <gtest/gtest.h>

#include <vector>

namespace
{
using Notice = EventDocument::Notice;

a3t::Event shot(int stem, double beat)
{
    a3t::Event e;
    e.type = a3t::EventType::shot;
    e.stem = stem;
    e.beat = beat;
    return e;
}

a3t::Event setpos(int stem, double beat)
{
    a3t::Event e;
    e.type = a3t::EventType::setpos;
    e.stem = stem;
    e.beat = beat;
    return e;
}

// Records what it is told, and the document's events at that moment.
struct Recorder : EventDocument::Listener
{
    explicit Recorder(const EventDocument& doc) : document(doc) {}

    void documentChanged(Notice notice) override
    {
        notices.push_back(notice);
        seen.push_back(document.events());
    }

    const EventDocument& document;
    std::vector<Notice> notices;
    std::vector<std::vector<a3t::Event>> seen;
};
} // namespace

TEST(EventDocumentNotify, EveryAcceptedEditIsToldAfterItHappened)
{
    EventDocument doc({shot(0, 4.0)});
    Recorder heard(doc);
    doc.addListener(&heard);

    ASSERT_TRUE(doc.insertEvent(shot(1, 8.0)).ok());
    ASSERT_EQ(heard.notices, std::vector<Notice>{Notice::edited});
    EXPECT_EQ(heard.seen.back(), doc.events()) << "the listener reads the document as it is after the edit";

    auto moved = doc.events()[1];
    moved.beat = 2.0;
    ASSERT_TRUE(doc.replaceEvent(1, moved).ok());
    ASSERT_TRUE(doc.eraseEvent(0).ok());
    ASSERT_TRUE(doc.add(shot(2, 16.0)).ok());
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    ASSERT_TRUE(doc.setActive(0, false).ok());
    EXPECT_EQ(heard.notices.size(), 6u);
    EXPECT_EQ(heard.seen.back(), doc.events());
}

TEST(EventDocumentNotify, UndoAndRedoAreTold)
{
    EventDocument doc({});
    Recorder heard(doc);
    doc.addListener(&heard);
    ASSERT_TRUE(doc.insertEvent(shot(0, 4.0)).ok());

    ASSERT_TRUE(doc.undo());
    EXPECT_EQ(heard.notices.back(), Notice::undone);
    EXPECT_TRUE(heard.seen.back().empty());
    ASSERT_TRUE(doc.redo());
    EXPECT_EQ(heard.notices.back(), Notice::redone);
    EXPECT_EQ(heard.seen.back(), doc.events());

    // Nothing to undo or redo: nothing happened, nothing is told.
    const auto told = heard.notices.size();
    EXPECT_FALSE(doc.redo());
    EXPECT_EQ(heard.notices.size(), told);
}

TEST(EventDocumentNotify, ARefusalOrANoOpTellsNothing)
{
    EventDocument doc({shot(0, 4.0)});
    Recorder heard(doc);
    doc.addListener(&heard);

    EXPECT_FALSE(doc.add(shot(0, 4.0)).ok()) << "occupied";
    EXPECT_FALSE(doc.insertEvent(shot(9, 1.0)).ok()) << "no such stem";
    EXPECT_FALSE(doc.eraseEvent(5).ok());
    ASSERT_TRUE(doc.setActive(0, false).ok());
    heard.notices.clear();
    EXPECT_TRUE(doc.setActive(0, false).ok()) << "already so: yes, and no step";
    EXPECT_TRUE(heard.notices.empty());
}

TEST(EventDocumentNotify, AGroupTellsEachEditAndItsCloseOnce)
{
    EventDocument doc({});
    Recorder heard(doc);
    doc.addListener(&heard);

    doc.beginGroup();
    EXPECT_TRUE(doc.inGroup());
    doc.beginGroup();
    ASSERT_TRUE(doc.insertEvent(shot(0, 4.0)).ok());
    ASSERT_TRUE(doc.insertEvent(shot(1, 4.0)).ok());
    doc.endGroup();
    EXPECT_TRUE(doc.inGroup()) << "the outer group is still open";
    doc.endGroup();
    EXPECT_FALSE(doc.inGroup());
    EXPECT_EQ(heard.notices, (std::vector<Notice>{Notice::edited, Notice::edited, Notice::groupClosed}));

    // A group that recorded nothing closes silently.
    heard.notices.clear();
    doc.beginGroup();
    EXPECT_FALSE(doc.add(shot(0, 4.0)).ok());
    doc.endGroup();
    EXPECT_TRUE(heard.notices.empty());
    doc.endGroup(); // one too many: no notice, no harm
    EXPECT_TRUE(heard.notices.empty());
}

TEST(EventDocumentNotify, ARecGestureIsEditsThenOneClose)
{
    EventDocument doc({setpos(0, 0.0)});
    Recorder heard(doc);
    doc.addListener(&heard);

    PathRecorder rec(doc);
    ASSERT_TRUE(rec.begin(0, 0.0));
    ASSERT_TRUE(rec.add(1.0, 10.0, 0.0));
    ASSERT_TRUE(rec.add(2.0, 20.0, 0.0));
    rec.end();
    ASSERT_GE(heard.notices.size(), 2u);
    EXPECT_EQ(heard.notices.back(), Notice::groupClosed);
    for (size_t i = 0; i + 1 < heard.notices.size(); ++i)
        EXPECT_EQ(heard.notices[i], Notice::edited);
}

TEST(EventDocumentNotify, ARemovedListenerHearsNothing)
{
    EventDocument doc({});
    Recorder first(doc), second(doc);
    doc.addListener(&first);
    doc.addListener(&second);
    doc.addListener(&second); // twice is once
    doc.removeListener(&first);
    ASSERT_TRUE(doc.insertEvent(shot(0, 4.0)).ok());
    EXPECT_TRUE(first.notices.empty());
    EXPECT_EQ(second.notices.size(), 1u);
}

// Who listens belongs to the document object: a copy starts deaf, an assignment keeps the target's.
TEST(EventDocumentNotify, ListenersStayWithTheirDocument)
{
    EventDocument doc({});
    Recorder heard(doc);
    doc.addListener(&heard);

    EventDocument copy = doc;
    ASSERT_TRUE(copy.insertEvent(shot(0, 4.0)).ok());
    EXPECT_TRUE(heard.notices.empty());

    doc = EventDocument({shot(1, 8.0)});
    ASSERT_TRUE(doc.insertEvent(shot(2, 8.0)).ok());
    EXPECT_EQ(heard.notices.size(), 1u);
}

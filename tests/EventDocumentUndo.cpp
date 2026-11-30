// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "EventDocument.h"

#include <gtest/gtest.h>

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

a3t::Event setpos(int stem, double beat, std::vector<a3t::PathPoint> path = {})
{
    a3t::Event e;
    e.type = a3t::EventType::setpos;
    e.stem = stem;
    e.beat = beat;
    e.path = std::move(path);
    return e;
}
} // namespace

TEST(EventDocumentUndo, UndoRestoresExactEvents)
{
    const std::vector<a3t::Event> start{setpos(0, 4.0, {{1.0, 10.0, 5.0}, {2.0, 20.0, 5.0}}), shot(1, 8.0),
                                        shot(2, 12.0)};
    EventDocument doc(start);
    EXPECT_FALSE(doc.canUndo());

    ASSERT_TRUE(doc.insertEvent(shot(3, 2.0)).ok());
    auto moved = doc.events()[2];
    moved.beat = 20.0;
    ASSERT_TRUE(doc.replaceEvent(2, moved).ok());
    ASSERT_TRUE(doc.eraseEvent(0).ok());
    ASSERT_NE(doc.events(), start);

    EXPECT_TRUE(doc.undo());
    EXPECT_TRUE(doc.undo());
    EXPECT_TRUE(doc.undo());
    EXPECT_EQ(doc.events(), start);
    EXPECT_FALSE(doc.canUndo());
    EXPECT_FALSE(doc.undo());
    EXPECT_FALSE(doc.dirty());
}

TEST(EventDocumentUndo, RedoAfterUndo)
{
    EventDocument doc({shot(0, 4.0)});
    ASSERT_TRUE(doc.insertEvent(shot(1, 8.0)).ok());
    const auto after = doc.events();
    ASSERT_TRUE(doc.undo());
    EXPECT_TRUE(doc.canRedo());
    EXPECT_TRUE(doc.redo());
    EXPECT_EQ(doc.events(), after);
    EXPECT_FALSE(doc.canRedo());
    EXPECT_FALSE(doc.redo());
}

TEST(EventDocumentUndo, NewEditClearsRedo)
{
    EventDocument doc({shot(0, 4.0)});
    ASSERT_TRUE(doc.insertEvent(shot(1, 8.0)).ok());
    ASSERT_TRUE(doc.undo());
    ASSERT_TRUE(doc.canRedo());
    ASSERT_TRUE(doc.insertEvent(shot(2, 8.0)).ok());
    EXPECT_FALSE(doc.canRedo());
}

TEST(EventDocumentUndo, ARefusedEditLeavesNoStep)
{
    EventDocument doc({shot(0, 4.0)});
    EXPECT_FALSE(doc.insertEvent(shot(0, 4.0)).ok());
    EXPECT_FALSE(doc.canUndo());
}

TEST(EventDocumentUndo, GroupIsOneStep)
{
    const std::vector<a3t::Event> start{setpos(0, 0.0)};
    EventDocument doc(start);
    doc.beginGroup();
    for (int i = 1; i <= 5; ++i)
    {
        auto e = doc.events()[0];
        e.path.push_back({(double)i, 10.0 * i, 0.0});
        ASSERT_TRUE(doc.replaceEvent(0, e).ok());
    }
    doc.endGroup();
    EXPECT_EQ(doc.events()[0].path.size(), 5u);
    EXPECT_TRUE(doc.undo());
    EXPECT_EQ(doc.events(), start);
    EXPECT_FALSE(doc.canUndo());
    EXPECT_TRUE(doc.redo());
    EXPECT_EQ(doc.events()[0].path.size(), 5u);

    // A group with nothing in it is no step.
    doc.beginGroup();
    doc.endGroup();
    EXPECT_TRUE(doc.undo());
    EXPECT_FALSE(doc.canUndo());
}

TEST(EventDocumentUndo, HistoryCapDropsOldest)
{
    EventDocument doc({});
    for (int i = 0; i < EventDocument::historyCap + 10; ++i)
        ASSERT_TRUE(doc.insertEvent(shot(i % 4, (double)(i / 4))).ok()) << i;
    int undone = 0;
    while (doc.undo())
        ++undone;
    EXPECT_EQ(undone, EventDocument::historyCap);
    EXPECT_EQ(doc.events().size(), 10u) << "the ten oldest edits can no longer be undone";
    EXPECT_TRUE(doc.dirty()) << "the saved state is out of reach";
}

TEST(EventDocumentUndo, UndoAfterMarkSavedIsDirtyAgain)
{
    EventDocument doc({shot(0, 4.0)});
    ASSERT_TRUE(doc.insertEvent(shot(1, 8.0)).ok());
    doc.markSaved();
    EXPECT_FALSE(doc.dirty());
    ASSERT_TRUE(doc.undo());
    EXPECT_TRUE(doc.dirty());
    ASSERT_TRUE(doc.redo());
    EXPECT_FALSE(doc.dirty()) << "back at the saved state";
}

TEST(EventDocumentUndo, UndoSelectsTheEventItChanged)
{
    EventDocument doc({shot(0, 4.0), shot(1, 8.0)});
    doc.select(0);
    auto e = doc.events()[0];
    e.beat = 12.0;
    ASSERT_TRUE(doc.replaceEvent(0, e).ok());
    EXPECT_EQ(doc.selected(), 1);
    ASSERT_TRUE(doc.undo());
    EXPECT_EQ(doc.selected(), 0);
    ASSERT_TRUE(doc.eraseEvent(0).ok());
    EXPECT_EQ(doc.selected(), -1);
    ASSERT_TRUE(doc.undo());
    EXPECT_EQ(doc.selected(), 0) << "the restored event is selected";
}

// A gesture (an encoder turned, nudges in a burst) is one step without a group: a group holds the
// publish back until it closes, and the motion must follow each detent.
TEST(EventDocumentUndo, JoinedEditsAreOneStep)
{
    EventDocument doc({shot(0, 4.0)});
    doc.joinEdits(EventDocument::newStep);
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    doc.joinEdits(EventDocument::noJoin);
    EXPECT_DOUBLE_EQ(doc.events()[0].beat, 7.0);

    ASSERT_TRUE(doc.undo());
    EXPECT_DOUBLE_EQ(doc.events()[0].beat, 4.0) << "the whole gesture";
    EXPECT_FALSE(doc.canUndo());
    ASSERT_TRUE(doc.redo());
    EXPECT_DOUBLE_EQ(doc.events()[0].beat, 7.0);
}

// The gesture's caller keeps the mark between its turns and joins again with it.
TEST(EventDocumentUndo, AJoinResumesAtItsMark)
{
    EventDocument doc({shot(0, 4.0)});
    doc.joinEdits(EventDocument::newStep);
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    const auto mark = doc.mark();
    doc.joinEdits(EventDocument::noJoin);

    doc.joinEdits(mark);
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    doc.joinEdits(EventDocument::noJoin);

    ASSERT_TRUE(doc.undo());
    EXPECT_DOUBLE_EQ(doc.events()[0].beat, 4.0);
    EXPECT_FALSE(doc.canUndo());
}

// Anything done, undone or redone between two turns ends the gesture's step: the next turn is a new one.
TEST(EventDocumentUndo, AnotherEditEndsTheJoin)
{
    EventDocument doc({shot(0, 4.0)});
    doc.joinEdits(EventDocument::newStep);
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    const auto mark = doc.mark();
    doc.joinEdits(EventDocument::noJoin);
    ASSERT_TRUE(doc.insertEvent(shot(1, 8.0)).ok());

    doc.joinEdits(mark);
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    doc.joinEdits(EventDocument::noJoin);

    ASSERT_TRUE(doc.undo());
    EXPECT_DOUBLE_EQ(doc.events()[0].beat, 5.0) << "only the turn after the insert";
    EXPECT_EQ(doc.events().size(), 2u);
    ASSERT_TRUE(doc.undo());
    EXPECT_EQ(doc.events().size(), 1u);
    ASSERT_TRUE(doc.undo());
    EXPECT_DOUBLE_EQ(doc.events()[0].beat, 4.0);
}

TEST(EventDocumentUndo, UndoEndsTheJoin)
{
    EventDocument doc({shot(0, 4.0)});
    doc.joinEdits(EventDocument::newStep);
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    const auto mark = doc.mark();
    doc.joinEdits(EventDocument::noJoin);
    ASSERT_TRUE(doc.undo());

    doc.joinEdits(mark);
    ASSERT_TRUE(doc.nudge(0, 2.0).ok());
    doc.joinEdits(EventDocument::noJoin);
    EXPECT_DOUBLE_EQ(doc.events()[0].beat, 6.0);
    EXPECT_FALSE(doc.canRedo()) << "a new step, the undone one is gone";
    ASSERT_TRUE(doc.undo());
    EXPECT_DOUBLE_EQ(doc.events()[0].beat, 4.0);
    EXPECT_FALSE(doc.canUndo());
}

// A joined edit is a change of the document: saved before it, it is dirty after it.
TEST(EventDocumentUndo, AJoinedEditIsUnsaved)
{
    EventDocument doc({shot(0, 4.0)});
    doc.joinEdits(EventDocument::newStep);
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    doc.markSaved();
    EXPECT_FALSE(doc.dirty());
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    doc.joinEdits(EventDocument::noJoin);
    EXPECT_TRUE(doc.dirty());
}

// A refused edit records nothing and leaves the mark where it was.
TEST(EventDocumentUndo, ARefusedEditKeepsTheMark)
{
    EventDocument doc({shot(0, 4.0), shot(0, 6.0)});
    doc.joinEdits(EventDocument::newStep);
    ASSERT_TRUE(doc.nudge(0, 1.0).ok());
    const auto mark = doc.mark();
    EXPECT_FALSE(doc.nudge(0, 1.0).ok()) << "the slot at 6 is taken";
    EXPECT_EQ(doc.mark(), mark);
    doc.joinEdits(EventDocument::noJoin);
    ASSERT_TRUE(doc.undo());
    EXPECT_FALSE(doc.canUndo());
}

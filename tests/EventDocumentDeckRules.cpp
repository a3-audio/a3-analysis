// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// The deck's rules (stemevents::EventList) inside the document: the same answers, and every change
// one undo step.
#include "EventDocument.h"

#include <gtest/gtest.h>

#include <limits>

namespace
{
using Add = EventDocument::Add;
using Rules = EventDocument::Rules;

a3t::Event shot(int stem, double beat, double bars = 4.0)
{
    a3t::Event e;
    e.type = a3t::EventType::shot;
    e.stem = stem;
    e.beat = beat;
    e.bars = bars;
    return e;
}

a3t::Event prepared(a3t::Event e)
{
    e.origin = a3t::Origin::prepared;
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

a3t::Event unknown(int stem, double beat)
{
    a3t::Event e;
    e.type = a3t::EventType::unknown;
    e.stem = stem;
    e.beat = beat;
    return e;
}

stemevents::Shot deckShot(motionlite::Shape shape, double bars, bool reversed = false,
                          std::optional<a3t::NoteValue> speed = std::nullopt)
{
    return {shape, bars, reversed, speed.value_or(motionlite::defaultSpeed(shape))};
}

std::vector<double> beatsOf(const EventDocument& doc)
{
    std::vector<double> beats;
    for (const auto& e : doc.events())
        beats.push_back(e.beat);
    return beats;
}
} // namespace

TEST(EventDocumentDeckRules, AddKeepsOrderAndSaysWhere)
{
    EventDocument doc({});
    EXPECT_EQ(doc.add(shot(0, 8.0)).result, Add::added);
    EXPECT_EQ(doc.add(shot(1, 2.0)).result, Add::added);
    const auto placed = doc.add(shot(2, 4.0));
    EXPECT_EQ(placed.result, Add::added);
    EXPECT_TRUE(placed.ok());
    EXPECT_EQ(placed.index, 1);
    EXPECT_EQ(beatsOf(doc), (std::vector<double>{2.0, 4.0, 8.0}));
}

TEST(EventDocumentDeckRules, AddRefusesTheSameStemWithinTheSlotTolerance)
{
    EventDocument doc({shot(1, 0.0)});
    EXPECT_EQ(doc.add(shot(1, 1e-9)).result, Add::occupied);
    EXPECT_EQ(doc.add(shot(1, 1e-6)).result, Add::occupied) << "a millionth of a beat is still the slot";
    EXPECT_EQ(doc.add(shot(1, 1.1e-6)).result, Add::added);
    EXPECT_EQ(doc.add(shot(2, 0.0)).result, Add::added) << "another stem";
    EXPECT_EQ(doc.events().size(), 3u);
}

TEST(EventDocumentDeckRules, ASlotIsPerKind)
{
    EventDocument doc({shot(1, 4.0)});
    EXPECT_EQ(doc.add(setpos(1, 4.0)).result, Add::added) << "a position is another kind";
    EXPECT_EQ(doc.add(setpos(1, 4.0 + 1e-7)).result, Add::occupied);
    EXPECT_EQ(doc.add(unknown(1, 4.0)).result, Add::added);
    EXPECT_EQ(doc.add(unknown(1, 4.0)).result, Add::added) << "an unknown event never occupies";
    EXPECT_EQ(doc.indexAt(1, 4.0), 1) << "a shot's slot, by default";
    EXPECT_EQ(doc.indexAt(1, 4.0, a3t::EventType::setpos), 0);
    EXPECT_EQ(doc.indexAt(1, 4.0, a3t::EventType::resetpos), 0) << "setpos and resetpos share a slot";
    EXPECT_EQ(doc.indexAt(2, 4.0), -1);
}

TEST(EventDocumentDeckRules, AnOccupiedSlotIsReportedBeforeAFullList)
{
    std::vector<a3t::Event> full;
    for (int i = 0; i < a3t::maxEvents; ++i)
        full.push_back(shot(0, i));
    EventDocument doc(full);
    EXPECT_EQ(doc.add(shot(0, 3.0)).result, Add::occupied);
    EXPECT_EQ(doc.add(shot(0, 1000.0)).result, Add::full);
    EXPECT_EQ(doc.add(shot(0, 1000.0), Rules::format).result, Add::full);
    EXPECT_EQ(doc.events().size(), (size_t)a3t::maxEvents);
    EXPECT_FALSE(doc.canUndo());
}

TEST(EventDocumentDeckRules, TheDeckAcceptsWhatTheFormatRefuses)
{
    EventDocument doc({});
    auto odd = shot(0, 4.0, 3.0);
    EXPECT_EQ(doc.add(odd, Rules::format).result, Add::invalid);
    EXPECT_FALSE(doc.add(odd, Rules::format).error.empty());
    EXPECT_TRUE(doc.events().empty());

    const auto placed = doc.add(odd);
    EXPECT_EQ(placed.result, Add::added) << "the deck's list keeps an unchecked shot";
    ASSERT_EQ(doc.events().size(), 1u);
    EXPECT_EQ(doc.events()[0].bars, 3.0);
}

TEST(EventDocumentDeckRules, AddKeepsTheOriginAndIsOneUndoStep)
{
    EventDocument doc({shot(0, 0.0)});
    ASSERT_TRUE(doc.add(prepared(shot(1, 4.0))).ok());
    EXPECT_EQ(doc.events()[1].origin, a3t::Origin::prepared);
    EXPECT_TRUE(doc.dirty());
    EXPECT_TRUE(doc.undo());
    EXPECT_EQ(beatsOf(doc), (std::vector<double>{0.0}));
    EXPECT_FALSE(doc.canUndo());
    EXPECT_FALSE(doc.dirty());
    EXPECT_TRUE(doc.redo());
    EXPECT_EQ(beatsOf(doc), (std::vector<double>{0.0, 4.0}));
}

TEST(EventDocumentDeckRules, ARefusedAddIsNoStep)
{
    EventDocument doc({shot(0, 0.0)});
    EXPECT_EQ(doc.add(shot(0, 0.0)).index, -1);
    EXPECT_FALSE(doc.canUndo());
    EXPECT_FALSE(doc.dirty());
}

TEST(EventDocumentDeckRules, NudgeMovesKeepsOrderAndMakesAHandOne)
{
    EventDocument doc({prepared(shot(0, 4.0)), shot(1, 8.0)});
    const auto edit = doc.nudge(0, 6.0);
    ASSERT_TRUE(edit.ok()) << edit.error;
    EXPECT_EQ(edit.index, 1);
    EXPECT_EQ(doc.events()[0].stem, 1);
    EXPECT_EQ(doc.events()[1].stem, 0);
    EXPECT_EQ(doc.events()[1].beat, 10.0);
    EXPECT_EQ(doc.events()[1].origin, a3t::Origin::hand);

    EXPECT_TRUE(doc.undo());
    EXPECT_EQ(doc.events()[0].beat, 4.0);
    EXPECT_EQ(doc.events()[0].origin, a3t::Origin::prepared);
    EXPECT_FALSE(doc.canUndo());
}

TEST(EventDocumentDeckRules, NudgeOntoAnOccupiedSlotIsRefusedAndChangesNothing)
{
    EventDocument doc({prepared(shot(0, 4.0)), shot(0, 8.0)});
    const auto before = doc.events();
    EXPECT_FALSE(doc.nudge(0, 4.0).ok());
    EXPECT_FALSE(doc.nudge(0, 4.0 - 1e-7).ok()) << "within the slot tolerance";
    EXPECT_EQ(doc.events(), before);
    EXPECT_FALSE(doc.canUndo());
    EXPECT_TRUE(doc.nudge(0, 4.0, Rules::format).error.size() > 0);
}

TEST(EventDocumentDeckRules, NudgeOntoAnotherKindsSlotIsFine)
{
    EventDocument doc({shot(0, 4.0), setpos(0, 8.0)});
    EXPECT_TRUE(doc.nudge(0, 4.0).ok());
}

TEST(EventDocumentDeckRules, NudgeRefusesABadIndex)
{
    EventDocument doc({shot(0, 4.0)});
    EXPECT_FALSE(doc.nudge(-1, 1.0).ok());
    EXPECT_FALSE(doc.nudge(1, 1.0).ok());
}

TEST(EventDocumentDeckRules, NudgeByNothingSucceedsAndMakesAHandOne)
{
    EventDocument doc({prepared(shot(0, 4.0))});
    EXPECT_TRUE(doc.nudge(0, 0.0).ok());
    EXPECT_EQ(doc.events()[0].origin, a3t::Origin::hand);
    EXPECT_TRUE(doc.undo()) << "the origin changed: one step";
    EXPECT_EQ(doc.events()[0].origin, a3t::Origin::prepared);

    EventDocument hand({shot(0, 4.0)});
    EXPECT_TRUE(hand.nudge(0, 0.0).ok()) << "the deck says yes";
    EXPECT_FALSE(hand.canUndo()) << "nothing changed: no step";
    EXPECT_FALSE(hand.dirty());
}

TEST(EventDocumentDeckRules, NudgeOntoItsOwnSlotWithinTheToleranceSucceeds)
{
    EventDocument doc({shot(0, 4.0)});
    EXPECT_TRUE(doc.nudge(0, 5e-7).ok());
    EXPECT_EQ(doc.events()[0].beat, 4.0 + 5e-7);
}

TEST(EventDocumentDeckRules, TheDeckNudgesWhereTheFormatRefuses)
{
    EventDocument doc({shot(0, 4.0, 3.0)});
    EXPECT_FALSE(doc.nudge(0, 1.0, Rules::format).ok()) << "the format refuses a 3-bar shot";
    EXPECT_FALSE(doc.nudge(0, std::numeric_limits<double>::infinity(), Rules::format).ok());
    EXPECT_TRUE(doc.nudge(0, 1.0).ok());
    EXPECT_EQ(doc.events()[0].bars, 3.0);
}

TEST(EventDocumentDeckRules, ANudgedEventKeepsItsSelection)
{
    EventDocument doc({shot(0, 4.0), shot(1, 8.0), shot(2, 12.0)});
    doc.select(0);
    ASSERT_TRUE(doc.nudge(0, 10.0).ok());
    EXPECT_EQ(doc.selected(), 2);
    EXPECT_EQ(doc.events()[2].beat, 14.0);
}

TEST(EventDocumentDeckRules, SetActiveMakesAHandOneEvenWithoutAChange)
{
    EventDocument doc({prepared(shot(0, 4.0))});
    EXPECT_TRUE(doc.setActive(0, true).ok());
    EXPECT_EQ(doc.events()[0].origin, a3t::Origin::hand);
    EXPECT_TRUE(doc.events()[0].active);
    EXPECT_TRUE(doc.undo());
    EXPECT_EQ(doc.events()[0].origin, a3t::Origin::prepared);
}

TEST(EventDocumentDeckRules, SetActiveSwitchesAndIsOneUndoStep)
{
    EventDocument doc({shot(0, 4.0)});
    EXPECT_TRUE(doc.setActive(0, false).ok());
    EXPECT_FALSE(doc.events()[0].active);
    EXPECT_TRUE(doc.setActive(0, false).ok()) << "again: yes, as the deck";
    EXPECT_TRUE(doc.undo());
    EXPECT_TRUE(doc.events()[0].active);
    EXPECT_FALSE(doc.canUndo()) << "the second one changed nothing";
    EXPECT_FALSE(doc.setActive(1, true).ok());
    EXPECT_FALSE(doc.setActive(-1, true).ok());
}

TEST(EventDocumentDeckRules, TheFormatRefusesToSwitchAnInvalidShot)
{
    EventDocument doc({shot(0, 4.0, 3.0)});
    EXPECT_FALSE(doc.setActive(0, false, Rules::format).ok());
    EXPECT_TRUE(doc.setActive(0, false).ok());
}

TEST(EventDocumentDeckRules, SetShotReplacesTheShotAndMakesAHandOne)
{
    auto start = prepared(shot(1, 4.0));
    start.seed = 99;
    EventDocument doc({start});
    const auto edit = doc.setShot(0, deckShot(motionlite::Shape::scat, 2.0, true, a3t::NoteValue::half));
    ASSERT_TRUE(edit.ok()) << edit.error;
    const auto& e = doc.events()[0];
    EXPECT_EQ(e.shape, a3t::Shape::scat);
    EXPECT_EQ(e.bars, 2.0);
    EXPECT_TRUE(e.reversed);
    EXPECT_EQ(e.speed, a3t::NoteValue::half);
    EXPECT_EQ(e.seed, 99u) << "the seed is the strip's";
    EXPECT_EQ(e.origin, a3t::Origin::hand);
    EXPECT_EQ(doc.shotAt(0), deckShot(motionlite::Shape::scat, 2.0, true, a3t::NoteValue::half));

    EXPECT_TRUE(doc.undo());
    EXPECT_EQ(doc.events()[0], start);
    EXPECT_FALSE(doc.canUndo());
}

TEST(EventDocumentDeckRules, SetShotRefusesWhatTheDeckRefuses)
{
    EventDocument doc({shot(0, 4.0), setpos(1, 4.0)});
    const auto before = doc.events();
    EXPECT_FALSE(doc.setShot(2, deckShot(motionlite::Shape::ping, 2.0)).ok()) << "no such event";
    EXPECT_FALSE(doc.setShot(-1, deckShot(motionlite::Shape::ping, 2.0)).ok());
    EXPECT_FALSE(doc.setShot(0, deckShot(motionlite::Shape::ping, 3.0)).ok()) << "a length outside the set";
    EXPECT_FALSE(doc.setShot(0, deckShot(motionlite::Shape::orbit, 4.0)).ok()) << "the shot it already is";
    EXPECT_FALSE(doc.setShot(1, deckShot(motionlite::Shape::ping, 2.0)).ok()) << "not a shot";
    EXPECT_EQ(doc.events(), before);
    EXPECT_FALSE(doc.canUndo());
    EXPECT_FALSE(doc.shotAt(1).has_value());
    EXPECT_FALSE(doc.shotAt(2).has_value());
}

TEST(EventDocumentDeckRules, SetShotMendsAnInvalidLength)
{
    EventDocument doc({shot(0, 4.0, 3.0)});
    EXPECT_TRUE(doc.setShot(0, deckShot(motionlite::Shape::orbit, 4.0)).ok());
    EXPECT_EQ(doc.events()[0].bars, 4.0);
}

TEST(EventDocumentDeckRules, KeysAreTheClipSettingsKeys)
{
    EventDocument doc({shot(0, 4.0, 4.0)});
    EXPECT_TRUE(doc.applyKey(0, stemevents::ShotKey::longer).ok());
    EXPECT_EQ(doc.events()[0].bars, 8.0);
    EXPECT_FALSE(doc.applyKey(0, stemevents::ShotKey::longer).ok()) << "at its end: refused, as setShot";
    EXPECT_TRUE(doc.applyKey(0, stemevents::ShotKey::reverse).ok());
    EXPECT_FALSE(doc.applyKey(0, stemevents::ShotKey::reverse).ok()) << "set, not toggled";
    EXPECT_TRUE(doc.applyKey(0, stemevents::ShotKey::faster).ok());
    EXPECT_EQ(doc.events()[0].speed, a3t::NoteValue::half) << "a lap a bar, halved";
    EXPECT_FALSE(doc.applyKey(1, stemevents::ShotKey::faster).ok());

    EXPECT_TRUE(doc.undo());
    EXPECT_TRUE(doc.undo());
    EXPECT_TRUE(doc.undo());
    EXPECT_EQ(doc.events()[0], shot(0, 4.0, 4.0));
}

TEST(EventDocumentDeckRules, AKeyOnAnInvalidLengthHalvesItAsItIs)
{
    EventDocument doc({shot(0, 4.0, 3.0)});
    EXPECT_FALSE(doc.applyKey(0, stemevents::ShotKey::shorter).ok()) << "1.5 bars is no length: setShot refuses";
    EXPECT_EQ(doc.events()[0].bars, 3.0);
}

TEST(EventDocumentDeckRules, IndexCoveringUsesTheRawLengthAndTheLaterStart)
{
    auto off = shot(0, 0.0, 3.0);
    off.active = false;
    EventDocument doc({off, setpos(0, 2.0), shot(1, 4.0, 1.0), shot(0, 8.0, 0.25)});
    EXPECT_EQ(doc.indexCovering(0, 0.0), 0);
    EXPECT_EQ(doc.indexCovering(0, -1e-6), 0) << "the start tolerance";
    EXPECT_EQ(doc.indexCovering(0, -2e-6), -1);
    EXPECT_EQ(doc.indexCovering(0, 2.0), 0) << "a position is never the shown shot";
    EXPECT_EQ(doc.indexCovering(0, 7.9), 0) << "3 bars are 12 beats, inactive or not";
    EXPECT_EQ(doc.indexCovering(0, 8.0), 3) << "the later start takes the stem over";
    EXPECT_EQ(doc.indexCovering(0, 9.0), 0) << "a quarter bar is one beat; the long one holds";
    EXPECT_EQ(doc.indexCovering(0, 12.0), -1);
    EXPECT_EQ(doc.indexCovering(1, 7.99), 2);
    EXPECT_EQ(doc.indexCovering(1, 8.0), -1);
}

TEST(EventDocumentDeckRules, ShownInSettingsOnlyWhileStanding)
{
    EventDocument doc({shot(2, 4.0)});
    EXPECT_EQ(doc.shownInSettings(2, true, 5.0), 0);
    EXPECT_EQ(doc.shownInSettings(2, false, 5.0), -1);
    EXPECT_EQ(doc.shownInSettings(2, true, std::numeric_limits<double>::quiet_NaN()), -1);
    EXPECT_EQ(doc.shownInSettings(2, true, std::numeric_limits<double>::infinity()), -1);
    EXPECT_EQ(doc.shownInSettings(1, true, 5.0), -1);
}

namespace
{
stemevents::Event deckEvent(int stem, double beat, double bars = 4.0)
{
    stemevents::Event e;
    e.stem = stem;
    e.beat = beat;
    e.lengthBars = bars;
    return e;
}
} // namespace

// TrackEvents::change: the deck's whole list after an edit the document cannot see into. Only the
// shots change, as given, in one undo step.
TEST(EventDocumentDeckRules, ReplaceShotsKeepsTheOtherKindsAndIsOneStep)
{
    EventDocument doc({shot(0, 0.0), setpos(0, 2.0), shot(1, 4.0), unknown(2, 4.0), shot(3, 8.0)});
    const auto before = doc.events();
    auto active = deckEvent(1, 4.0);
    active.active = false;
    auto odd = deckEvent(2, 1.0, 3.0);
    odd.origin = stemevents::Origin::prepared;
    odd.seed = 99;
    const std::vector<stemevents::Event> shots{odd, active, deckEvent(3, 8.0), deckEvent(0, 12.0)};

    EXPECT_EQ(doc.replaceShots(shots), EventDocument::Replace::replaced);
    ASSERT_EQ(doc.events().size(), 6u);
    EXPECT_EQ(beatsOf(doc), (std::vector<double>{1.0, 2.0, 4.0, 4.0, 8.0, 12.0}));
    EXPECT_EQ(doc.events()[0].bars, 3.0) << "values as given, the deck's rules";
    EXPECT_EQ(doc.events()[0].origin, a3t::Origin::prepared);
    EXPECT_EQ(doc.events()[0].seed, 99u);
    EXPECT_EQ(doc.events()[1].type, a3t::EventType::setpos);
    EXPECT_FALSE(doc.events()[2].active);
    EXPECT_EQ(doc.events()[3].type, a3t::EventType::unknown);
    EXPECT_TRUE(doc.dirty());

    ASSERT_TRUE(doc.undo());
    EXPECT_EQ(doc.events(), before) << "one step back";
    EXPECT_FALSE(doc.canUndo());
    ASSERT_TRUE(doc.redo());
    EXPECT_EQ(beatsOf(doc), (std::vector<double>{1.0, 2.0, 4.0, 4.0, 8.0, 12.0}));
}

TEST(EventDocumentDeckRules, ReplaceShotsWithTheSameShotsRecordsNothing)
{
    EventDocument doc({shot(0, 0.0), setpos(0, 2.0), shot(1, 4.0)});
    EXPECT_EQ(doc.replaceShots({deckEvent(0, 0.0), deckEvent(1, 4.0)}), EventDocument::Replace::unchanged);
    EXPECT_FALSE(doc.canUndo());
    EXPECT_FALSE(doc.dirty());
}

TEST(EventDocumentDeckRules, ReplaceShotsInPlaceKeepsTheSelection)
{
    EventDocument doc({shot(0, 0.0), shot(1, 4.0), shot(2, 8.0)});
    doc.select(1);
    auto off = deckEvent(1, 4.0);
    off.active = false;
    EXPECT_EQ(doc.replaceShots({deckEvent(0, 0.0), off, deckEvent(2, 8.0)}), EventDocument::Replace::replaced);
    EXPECT_EQ(doc.selected(), 1);
    EXPECT_FALSE(doc.events()[1].active);
}

TEST(EventDocumentDeckRules, ReplaceShotsOverTheCapChangesNothing)
{
    std::vector<a3t::Event> positions;
    for (int i = 0; i < 12; ++i)
        positions.push_back(setpos(i % 4, 1.0 * i));
    EventDocument doc(positions);
    std::vector<stemevents::Event> shots;
    for (int i = 0; i < a3t::maxEvents - 11; ++i)
        shots.push_back(deckEvent(0, 1.0 * i + 0.5));
    EXPECT_EQ(doc.replaceShots(shots), EventDocument::Replace::full);
    EXPECT_EQ(doc.events().size(), 12u);
    EXPECT_FALSE(doc.canUndo());
    shots.pop_back();
    EXPECT_EQ(doc.replaceShots(shots), EventDocument::Replace::replaced);
    EXPECT_EQ((int)doc.events().size(), a3t::maxEvents);
}

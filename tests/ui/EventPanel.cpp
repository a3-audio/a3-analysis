// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Moved from A³ Tunes (tests/ui/EventPanelTest.cpp and SphereRec's panel case), with the style and
// the deck's sizes added.
#include "EventDocument.h"
#include "EventPanel.h"
#include "UiTestImages.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

namespace
{
a3t::Event shot(int stem, double beat)
{
    a3t::Event e;
    e.type = a3t::EventType::shot;
    e.stem = stem;
    e.beat = beat;
    e.origin = a3t::Origin::prepared;
    e.seed = 7;
    return e;
}

a3t::Event setpos(int stem, double beat, double azimuth, double elevation)
{
    a3t::Event e;
    e.type = a3t::EventType::setpos;
    e.stem = stem;
    e.beat = beat;
    e.azimuth = azimuth;
    e.elevation = elevation;
    return e;
}

juce::Image paint(EventPanel& panel)
{
    panel.setBounds(0, 0, 560, 330);
    return panel.createComponentSnapshot(panel.getLocalBounds(), false, 1.0f);
}
} // namespace

TEST(EventPanel, DisabledWithoutGridSaysWhy)
{
    const EditorStyle style;
    EventPanel panel(style);
    EXPECT_TRUE(panel.reason().contains("track")) << panel.reason();
    EXPECT_FALSE(panel.canAdd());

    EventDocument doc({shot(0, 4.0)});
    doc.select(0);
    panel.setDocument(&doc, false);
    EXPECT_TRUE(panel.reason().contains("grid")) << panel.reason();
    EXPECT_FALSE(panel.canAdd());
    EXPECT_FALSE(panel.canEdit());
    panel.pressAdd(a3t::EventType::setpos);
    panel.enterBeat("12");
    EXPECT_EQ(doc.events().size(), 1u);
    EXPECT_EQ(doc.events()[0].beat, 4.0) << "nothing edits without a grid";

    // The reason is drawn, not only stored.
    const auto image = paint(panel);
    EXPECT_GT(uitest::pixelsUnlike(image, panel.reasonArea(), style.panel), 30);
}

TEST(EventPanel, WithoutASelectionItSaysHowToGetOne)
{
    EventDocument doc({});
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    EXPECT_TRUE(panel.reason().isEmpty());
    EXPECT_TRUE(panel.canAdd()) << "adding needs no selection";
    EXPECT_FALSE(panel.canEdit());
    EXPECT_TRUE(panel.shownText(EventPanel::Field::header).contains("No event")) << panel.shownText(EventPanel::Field::header);
}

TEST(EventPanel, ShowsSelectedSetposFields)
{
    auto pos = setpos(1, 8.0, -42.0, 18.0);
    pos.path = {{1.0, -30.0, 18.0}, {2.0, -10.0, 20.0}, {4.0, 10.0, 25.0}};
    EventDocument doc({shot(0, 4.0), pos});
    doc.select(1);
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    panel.setBeatsPerBar(4);

    EXPECT_TRUE(panel.canEdit());
    const auto header = panel.shownText(EventPanel::Field::header);
    EXPECT_TRUE(header.contains("Stem 2")) << header;
    EXPECT_TRUE(header.contains("Pos set")) << header;
    EXPECT_EQ(panel.shownText(EventPanel::Field::beat), "8");
    EXPECT_EQ(panel.shownText(EventPanel::Field::bar), "bar 3.1");
    EXPECT_EQ(panel.shownText(EventPanel::Field::azimuth), "-42");
    EXPECT_EQ(panel.shownText(EventPanel::Field::elevation), "18");
    EXPECT_EQ(panel.shownText(EventPanel::Field::path), "3 points, 4 beats");
    EXPECT_FALSE(panel.isShown(EventPanel::Field::shape)) << "a setpos has no shape";
    EXPECT_TRUE(panel.isShown(EventPanel::Field::azimuth));

    const auto image = paint(panel);
    EXPECT_GT(uitest::distinctColours(image), 4);
}

TEST(EventPanel, EditingBeatReordersThroughTheDocument)
{
    EventDocument doc({shot(0, 4.0), shot(1, 8.0)});
    doc.select(0);
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    int edits = 0;
    panel.onEdited = [&edits] { ++edits; };

    panel.enterBeat("12");
    ASSERT_EQ(doc.events().size(), 2u);
    EXPECT_EQ(doc.events()[1].beat, 12.0);
    EXPECT_EQ(doc.events()[1].stem, 0);
    EXPECT_EQ(doc.selected(), 1) << "the edited event stays selected";
    EXPECT_EQ(doc.events()[1].origin, a3t::Origin::hand) << "an edit makes it a hand event, as in StemDeck";
    EXPECT_TRUE(doc.canUndo());
    EXPECT_EQ(edits, 1);
    EXPECT_EQ(panel.shownText(EventPanel::Field::beat), "12");

    panel.nudge(-4.0); // one bar back, as StemDeck's nudge keys
    EXPECT_EQ(doc.events()[doc.selected()].beat, 8.0);
}

TEST(EventPanel, ARefusedEditIsShownAndChangesNothing)
{
    EventDocument doc({shot(0, 4.0), shot(0, 8.0)});
    doc.select(0);
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    const auto before = doc.events();

    panel.enterBeat("8"); // stem 1 already has a shot on beat 8
    EXPECT_EQ(doc.events(), before);
    EXPECT_FALSE(panel.notice().isEmpty());
    EXPECT_EQ(panel.shownText(EventPanel::Field::beat), "4") << "the field shows the event again";

    panel.enterBeat("soon");
    EXPECT_EQ(doc.events(), before);
    EXPECT_FALSE(panel.notice().isEmpty());
}

TEST(EventPanel, AddSetposAtPlayhead)
{
    auto pos = setpos(2, 0.0, 90.0, 10.0);
    EventDocument doc({pos});
    doc.select(0);
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    panel.setPlayheadBeat(9.4);

    panel.pressAdd(a3t::EventType::setpos);
    ASSERT_EQ(doc.events().size(), 2u);
    const auto& added = doc.events()[(size_t)doc.selected()];
    EXPECT_EQ(added.type, a3t::EventType::setpos);
    EXPECT_EQ(added.stem, 2) << "on the shown stem";
    EXPECT_EQ(added.beat, 9.0) << "on the nearest beat, as StemDeck places an event while it stands";
    EXPECT_EQ(added.azimuth, 90.0) << "starting where the stem is at that beat";
    EXPECT_EQ(added.elevation, 10.0);
    EXPECT_EQ(added.origin, a3t::Origin::hand);

    panel.setPlayheadBeat(-0.6);
    panel.pressAdd(a3t::EventType::shot);
    EXPECT_EQ(doc.events()[(size_t)doc.selected()].beat, 0.0) << "never before the first beat";
    EXPECT_EQ(doc.events()[(size_t)doc.selected()].type, a3t::EventType::shot);
}

TEST(EventPanel, AddWithoutSelectionUsesTheChosenStem)
{
    EventDocument doc({});
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    panel.setPlayheadBeat(4.0);
    panel.chooseStem(3);
    panel.pressAdd(a3t::EventType::setwidth);
    ASSERT_EQ(doc.events().size(), 1u);
    EXPECT_EQ(doc.events()[0].stem, 3);
    EXPECT_EQ(doc.events()[0].width, a3t::defaultWidthDegrees);
}

TEST(EventPanel, ShotFieldsEditThroughTheDocument)
{
    EventDocument doc({shot(1, 4.0)});
    doc.select(0);
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    ASSERT_TRUE(panel.isShown(EventPanel::Field::shape));
    EXPECT_EQ(panel.shownText(EventPanel::Field::origin), "prepared");
    const auto event = [&doc] { return doc.events()[(size_t)doc.selected()]; };

    panel.chooseShape(a3t::Shape::ping);
    EXPECT_EQ(event().shape, a3t::Shape::ping);
    EXPECT_EQ(panel.shownText(EventPanel::Field::shape), "CROSS") << "ping is the pad CROSS";
    EXPECT_EQ(panel.shownText(EventPanel::Field::origin), "hand");

    panel.pressShotKey(stemevents::ShotKey::longer);
    EXPECT_EQ(event().bars, 8.0);
    panel.pressShotKey(stemevents::ShotKey::longer);
    EXPECT_EQ(event().bars, 8.0) << "clamped as StemDeck's key";
    panel.chooseBars(0.25);
    EXPECT_EQ(event().bars, 0.25);

    panel.pressShotKey(stemevents::ShotKey::faster);
    EXPECT_EQ(event().speed, a3t::NoteValue::half) << "a lap a bar, halved";
    panel.chooseSpeed(a3t::NoteValue::eighthTriplet);
    EXPECT_EQ(event().speed, a3t::NoteValue::eighthTriplet);
    EXPECT_EQ(panel.shownText(EventPanel::Field::speed), "1/8T");

    panel.pressShotKey(stemevents::ShotKey::reverse);
    EXPECT_TRUE(event().reversed);
    panel.pressShotKey(stemevents::ShotKey::forward);
    EXPECT_FALSE(event().reversed);

    const auto seed = event().seed;
    panel.pressNewSeed();
    EXPECT_NE(event().seed, seed);

    panel.setActive(false);
    EXPECT_FALSE(event().active);

    int steps = 0;
    while (doc.undo())
        ++steps;
    EXPECT_EQ(steps, 9) << "every edit is one undo step; a clamped key is none";
    EXPECT_EQ(doc.events()[0], shot(1, 4.0));
}

TEST(EventPanel, TheHeightModulationIsEditedAsOneUndoStepEach)
{
    EventDocument doc({shot(1, 4.0)});
    doc.select(0);
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    const auto event = [&doc] { return doc.events()[(size_t)doc.selected()]; };

    panel.chooseElevationBase(35.0);
    EXPECT_EQ(event().elevBase, std::optional<double>(35.0));
    panel.chooseElevationBase(35.0);
    panel.chooseElevationDepth(120.0);
    EXPECT_EQ(event().elevDepth, std::optional<double>(90.0)) << "the format's ceiling";
    panel.chooseElevationRate(a3t::NoteValue::twoBars);
    EXPECT_EQ(event().elevRate, a3t::NoteValue::twoBars);
    panel.chooseElevationRate(a3t::NoteValue::twoBars);
    panel.chooseElevationInvert(true);
    EXPECT_TRUE(event().elevInvert);
    panel.chooseElevationBase(std::nullopt);
    EXPECT_FALSE(event().elevBase.has_value()) << "unset is the shape's own";

    int steps = 0;
    while (doc.undo())
        ++steps;
    EXPECT_EQ(steps, 5) << "a repeated value is no step";
    EXPECT_EQ(doc.events()[0], shot(1, 4.0));
}

TEST(EventPanel, LengthAndTempoChoicesAreStemDecksSets)
{
    EXPECT_EQ(EventPanel::lengthChoices(), (std::vector<double>{0.25, 0.5, 1.0, 2.0, 4.0, 8.0}));
    const auto& all = a3t::allNoteValues();
    EXPECT_EQ(EventPanel::speedChoices(), (std::vector<a3t::NoteValue>(all.begin(), all.end())))
        << "every note value, in order of length";
}

TEST(EventPanel, SetposAndWidthFieldsEditAndDeletePath)
{
    auto pos = setpos(0, 4.0, 0.0, 0.0);
    pos.path = {{1.0, 20.0, 0.0}};
    a3t::Event width;
    width.type = a3t::EventType::setwidth;
    width.stem = 1;
    width.beat = 4.0;
    width.widthPath = {{2.0, 90.0}};
    EventDocument doc({pos, width});
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);

    doc.select(0);
    panel.refresh();
    panel.enterAzimuth("190"); // wraps, as StemDeck's home does
    EXPECT_EQ(doc.events()[0].azimuth, -170.0);
    panel.enterElevation("120");
    EXPECT_EQ(doc.events()[0].elevation, 90.0);
    panel.pressDeletePath();
    EXPECT_TRUE(doc.events()[0].path.empty());

    doc.select(1);
    panel.refresh();
    EXPECT_EQ(panel.shownText(EventPanel::Field::path), "1 point, 2 beats");
    panel.enterWidth("400");
    EXPECT_EQ(doc.events()[1].width, 360.0);
    panel.pressDeletePath();
    EXPECT_TRUE(doc.events()[1].widthPath.empty());
    EXPECT_EQ(panel.shownText(EventPanel::Field::path), "none");

    panel.pressDeleteEvent();
    EXPECT_EQ(doc.events().size(), 1u);
    EXPECT_EQ(doc.selected(), -1);
    EXPECT_TRUE(doc.undo());
    EXPECT_EQ(doc.events().size(), 2u);
}

TEST(EventPanel, UndoAndRedoKeys)
{
    EventDocument doc({shot(0, 4.0)});
    doc.select(0);
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    panel.enterBeat("6");
    panel.pressUndo();
    EXPECT_EQ(doc.events()[0].beat, 4.0);
    EXPECT_EQ(panel.shownText(EventPanel::Field::beat), "4");
    panel.pressRedo();
    EXPECT_EQ(doc.events()[0].beat, 6.0);
}

// From A³ Tunes' SphereRec suite: the REC row is the panel's.
TEST(EventPanel, PanelRecIsRedWhenArmedAndSnapDefaultsOff)
{
    EventDocument doc({});
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    panel.setBounds(0, 0, 640, 400);
    EXPECT_FALSE(panel.recArmed());
    EXPECT_FALSE(panel.snapDivision().has_value());

    bool told = false;
    panel.onRecChanged = [&told](bool armed) { told = armed; };
    panel.pressRec();
    EXPECT_TRUE(panel.recArmed());
    EXPECT_TRUE(told);
    const auto image = panel.createComponentSnapshot(panel.getLocalBounds(), false, 1.0f);
    const auto area = panel.recArea();
    ASSERT_FALSE(area.isEmpty());
    const auto colour = image.getPixelAt(area.getX() + 3, area.getCentreY());
    EXPECT_LT(std::abs(colour.getRed() - style.rec.getRed()) + std::abs(colour.getGreen() - style.rec.getGreen())
                  + std::abs(colour.getBlue() - style.rec.getBlue()),
              40)
        << colour.toDisplayString(false).toStdString();

    std::optional<double> snap;
    panel.onSnapChanged = [&snap](std::optional<double> division) { snap = division; };
    panel.chooseSnap(0.5);
    EXPECT_EQ(panel.snapDivision(), std::optional<double>(0.5));
    EXPECT_EQ(snap, std::optional<double>(0.5));
    EXPECT_EQ(EventPanel::snapChoices(), (std::vector<double>{1.0, 0.5, 0.25}));
    panel.chooseSnap(std::nullopt);
    EXPECT_FALSE(panel.snapDivision().has_value());
}

namespace
{
bool near(juce::Colour a, juce::Colour b, int tolerance)
{
    return std::abs(a.getRed() - b.getRed()) + std::abs(a.getGreen() - b.getGreen())
               + std::abs(a.getBlue() - b.getBlue())
           < tolerance;
}

int pixelsNear(const juce::Image& image, juce::Rectangle<int> area, juce::Colour colour, int tolerance = 40)
{
    int count = 0;
    area = area.getIntersection(image.getBounds());
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
            count += near(image.getPixelAt(x, y), colour, tolerance) ? 1 : 0;
    return count;
}

juce::Rectangle<int> boundsIn(const juce::Component& root, const juce::Component& child)
{
    return root.getLocalArea(&child, child.getLocalBounds());
}

template <typename Type>
Type* findChild(juce::Component& root, const std::function<bool(Type&)>& matches)
{
    for (auto* child : root.getChildren())
    {
        if (auto* typed = dynamic_cast<Type*>(child); typed != nullptr && matches(*typed))
            return typed;
        if (auto* found = findChild<Type>(*child, matches))
            return found;
    }
    return nullptr;
}

juce::Label& labelWithText(juce::Component& root, const juce::String& text)
{
    auto* label = findChild<juce::Label>(root, [&text](juce::Label& l) { return l.getText() == text; });
    if (label == nullptr)
        throw std::runtime_error(("no label " + text).toStdString());
    return *label;
}

EditorStyle loudStyle()
{
    EditorStyle style;
    style.background = juce::Colour(0xff102080);
    style.panel = juce::Colour(0xff206020);
    style.outline = juce::Colour(0xffff8000);
    style.text = juce::Colour(0xffffffff);
    style.textDim = juce::Colour(0xffffff00);
    style.selected = juce::Colour(0xff00ffff);
    style.rec = juce::Colour(0xffff00ff);
    style.recIdle = juce::Colour(0xff800000);
    style.recIdleText = juce::Colour(0xff00ff00);
    style.stems = {juce::Colour(0xffff0000), juce::Colour(0xff00ff00), juce::Colour(0xff0000ff),
                   juce::Colour(0xff808080)};
    return style;
}

// What the panel draws, sampled where each style colour must show.
void expectStyleShown(EventPanel& panel, const EditorStyle& style, int selectedStem)
{
    const auto image = panel.createComponentSnapshot(panel.getLocalBounds(), false, 1.0f);
    EXPECT_TRUE(near(image.getPixelAt(1, 1), style.panel, 12)) << "the ground";
    const auto& stemCaption = labelWithText(panel, "Stem");
    EXPECT_GT(pixelsNear(image, boundsIn(panel, stemCaption), style.textDim, 60), 3) << "a caption";
    const auto& beatField = labelWithText(panel, panel.shownText(EventPanel::Field::beat));
    EXPECT_GT(pixelsNear(image, boundsIn(panel, beatField), style.background, 12), 50) << "a field's well";
    EXPECT_GT(pixelsNear(image, boundsIn(panel, beatField), style.outline, 60), 20) << "a field's outline";
    const auto rec = panel.recArea();
    EXPECT_TRUE(near(image.getPixelAt(rec.getX() + 3, rec.getCentreY()), style.recIdle, 40)) << "REC idle";
    EXPECT_GT(pixelsNear(image, rec, style.recIdleText, 90), 3) << "REC idle text";
    // The stem's mark beside the header.
    const auto& header = labelWithText(panel, panel.shownText(EventPanel::Field::header));
    const auto line = boundsIn(panel, header);
    EXPECT_GT(pixelsNear(image, line.withX(line.getX() - line.getHeight() / 2).withWidth(line.getHeight() / 2),
                         style.stem(selectedStem), 12),
              5)
        << "the stem's mark";
    panel.pressRec();
    const auto armed = panel.createComponentSnapshot(panel.getLocalBounds(), false, 1.0f);
    EXPECT_TRUE(near(armed.getPixelAt(rec.getX() + 3, rec.getCentreY()), style.rec, 40)) << "REC armed";
    panel.pressRec();
}
} // namespace

TEST(EventPanel, PanelReadsItsStyle)
{
    auto pos = setpos(1, 8.0, -42.0, 18.0);
    EventDocument doc({pos});
    doc.select(0);
    auto style = loudStyle();
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    panel.setBounds(0, 0, 560, 330);
    expectStyleShown(panel, style, 1);

    // A skin switch at run time: the owner changes the style and says so; nothing stays stale.
    style.background = juce::Colour(0xff303030);
    style.panel = juce::Colour(0xff602020);
    style.outline = juce::Colour(0xff00ff80);
    style.textDim = juce::Colour(0xff00ffff);
    style.rec = juce::Colour(0xff0080ff);
    style.recIdle = juce::Colour(0xff004000);
    style.recIdleText = juce::Colour(0xffff00ff);
    style.stems = {juce::Colour(0xff00ffff), juce::Colour(0xffffff00), juce::Colour(0xffff00ff),
                   juce::Colour(0xff000000)};
    panel.styleChanged();
    expectStyleShown(panel, style, 1);
}

namespace
{
// A fingertip as a share of the panel's height. The panel is ten rows (a header, a notice and eight
// rows of controls) in its own height, so a control can never be more than a tenth of it; less the
// margins and the gap between rows (14 % of a row) it is 8.0 to 8.6 %, depending on rounding. 8 %
// is that floor: no control may be smaller than a whole row's key, the most the layout can give.
// At the deck's 300 px popup that is 24 px, at 400 px 32 px. Whether 24 px is a fingertip on the
// deck's screen depends on its physical size, which this test cannot know (plan 11, Task 5.4).
constexpr float fingertipShare = 0.08f;

float widthOf(const juce::Font& font, const juce::String& text)
{
    return juce::GlyphArrangement::getStringWidth(font, text);
}

// Every text the panel shows, measured in the font and the room its control draws it with
// (JUCE's LookAndFeel_V4 geometry): a text wider or taller than its room is cut or squashed.
void findClippedTexts(juce::Component& component, std::vector<std::string>& clipped)
{
    const auto report = [&clipped](const juce::String& what, const juce::String& text, float need, float room) {
        clipped.push_back((what + " '" + text + "' needs " + juce::String(need, 1) + " of " + juce::String(room, 1))
                              .toStdString());
    };
    for (auto* child : component.getChildren())
    {
        if (!child->isVisible() || child->getBounds().isEmpty())
            continue;
        if (auto* box = dynamic_cast<juce::ComboBox*>(child))
        {
            auto* shown = findChild<juce::Label>(*box, [](juce::Label&) { return true; });
            if (shown == nullptr)
                continue;
            const auto font = box->getLookAndFeel().getComboBoxFont(*box);
            const auto room = shown->getBorderSize().subtractedFrom(shown->getLocalBounds()).toFloat();
            for (int i = 0; i < box->getNumItems(); ++i)
                if (widthOf(font, box->getItemText(i)) > room.getWidth() || font.getHeight() > room.getHeight())
                    report("box item", box->getItemText(i), widthOf(font, box->getItemText(i)), room.getWidth());
            continue;
        }
        if (auto* label = dynamic_cast<juce::Label*>(child))
        {
            const auto text = label->getText();
            const auto room = label->getBorderSize().subtractedFrom(label->getLocalBounds()).toFloat();
            const auto font = label->getLookAndFeel().getLabelFont(*label);
            if (text.isNotEmpty() && (widthOf(font, text) > room.getWidth() || font.getHeight() > room.getHeight()))
                report("label", text, widthOf(font, text), room.getWidth());
        }
        else if (auto* toggle = dynamic_cast<juce::ToggleButton*>(child))
        {
            // LookAndFeel_V4::drawToggleButton.
            const auto size = std::min(15.0f, (float)toggle->getHeight() * 0.75f);
            const auto room = (float)(toggle->getWidth() - juce::roundToInt(size * 1.1f) - 10 - 2);
            const auto need = widthOf(juce::Font(juce::FontOptions(size)), toggle->getButtonText());
            if (need > room)
                report("toggle", toggle->getButtonText(), need, room);
        }
        else if (auto* button = dynamic_cast<juce::TextButton*>(child))
        {
            // LookAndFeel_V2::drawButtonText, which V4 keeps.
            const auto font = button->getLookAndFeel().getTextButtonFont(*button, button->getHeight());
            const auto yIndent = std::min(4, button->proportionOfHeight(0.3f));
            const auto corner = std::min(button->getHeight(), button->getWidth()) / 2;
            const auto fontHeight = juce::roundToInt(font.getHeight() * 0.6f);
            const auto indent = std::min(fontHeight, 2 + corner / 2);
            const auto room = (float)(button->getWidth() - 2 * indent);
            const auto need = widthOf(font, button->getButtonText());
            if (need > room || font.getHeight() > (float)(button->getHeight() - 2 * yIndent))
                report("key", button->getButtonText(), need, room);
        }
        findClippedTexts(*child, clipped);
    }
}

// Every control a finger presses: keys, boxes, the slider and the typed fields.
void findSmallControls(juce::Component& panel, juce::Component& component, float least,
                       std::vector<std::string>& small)
{
    for (auto* child : component.getChildren())
    {
        if (!child->isVisible() || child->getBounds().isEmpty())
            continue;
        const auto* label = dynamic_cast<juce::Label*>(child);
        const auto pressed = dynamic_cast<juce::Button*>(child) != nullptr || dynamic_cast<juce::ComboBox*>(child) != nullptr
                             || dynamic_cast<juce::Slider*>(child) != nullptr
                             || (label != nullptr && label->isEditableOnSingleClick());
        if (pressed && (float)child->getHeight() < least)
            small.push_back((child->getName() + " " + boundsIn(panel, *child).toString() + " below "
                             + juce::String(least, 1))
                                .toStdString());
        if (!pressed)
            findSmallControls(panel, *child, least, small);
    }
}

void expectFitsAt(EventPanel& panel, int width, int height, const std::string& state)
{
    panel.setBounds(0, 0, width, height);
    std::vector<std::string> clipped, small;
    findClippedTexts(panel, clipped);
    findSmallControls(panel, panel, fingertipShare * (float)height, small);
    for (const auto& text : clipped)
        ADD_FAILURE() << state << " at " << width << "x" << height << ": " << text;
    for (const auto& control : small)
        ADD_FAILURE() << state << " at " << width << "x" << height << ": " << control;
    // Nothing drawn outside the panel: every visible control lies inside it.
    for (auto* child : panel.getChildren())
        if (child->isVisible())
            EXPECT_TRUE(panel.getLocalBounds().contains(child->getBounds()))
                << state << " at " << width << "x" << height << ": " << child->getBounds().toString().toStdString();
}

a3t::Event setwidthEvent(int stem, double beat)
{
    a3t::Event e;
    e.type = a3t::EventType::setwidth;
    e.stem = stem;
    e.beat = beat;
    e.widthPath = {{2.0, 90.0}};
    return e;
}
} // namespace

TEST(EventPanel, PanelWorksAtDeckSize)
{
    const EditorStyle style;
    for (const auto& [width, height] : std::vector<std::pair<int, int>>{{480, 300}, {900, 400}})
    {
        EventPanel panel(style);
        expectFitsAt(panel, width, height, "no track");

        auto pos = setpos(1, 8.0, -42.0, 18.0);
        pos.path = {{1.0, -30.0, 18.0}, {2.0, -10.0, 20.0}, {4.0, 10.0, 25.0}};
        EventDocument doc({shot(0, 4.0), pos, setwidthEvent(3, 12.0)});
        panel.setDocument(&doc, false);
        doc.select(0);
        panel.refresh();
        expectFitsAt(panel, width, height, "no grid");

        panel.setDocument(&doc, true);
        panel.setPlayheadBeat(4.0);
        doc.select(-1);
        panel.refresh();
        expectFitsAt(panel, width, height, "nothing selected");
        for (int index = 0; index < 3; ++index)
        {
            doc.select(index);
            panel.refresh();
            expectFitsAt(panel, width, height, "event " + std::to_string(index));
        }
        doc.select(0);
        panel.refresh();
        panel.enterBeat("soon");
        ASSERT_FALSE(panel.notice().isEmpty());
        expectFitsAt(panel, width, height, "a refusal");

        std::vector<a3t::Event> full;
        for (int i = 0; i < 512; ++i)
            full.push_back(shot(i % 4, (double)(i / 4) * 4.0));
        EventDocument fullDoc(full);
        panel.setDocument(&fullDoc, true);
        fullDoc.select(511);
        panel.refresh();
        expectFitsAt(panel, width, height, "512 events");
        panel.setDocument(nullptr, false);
    }
}

// Plan 11, Task 5.5: the editor works on one stem, chosen by a row of stem keys.
namespace
{
int keysOn(const EventPanel& panel)
{
    int on = 0;
    for (int s = 0; s < a3t::numStems; ++s)
        on += panel.stemKey(s).getToggleState() ? 1 : 0;
    return on;
}

void expectOneKeyOn(const EventPanel& panel, const std::string& step)
{
    EXPECT_EQ(keysOn(panel), 1) << step;
    EXPECT_TRUE(panel.stemKey(panel.selectedStem()).getToggleState()) << step;
}
} // namespace

TEST(EventPanel, StemButtonsAreExactlyOneSelected)
{
    const EditorStyle style;
    EventPanel panel(style);
    EXPECT_EQ(panel.selectedStem(), 0);
    expectOneKeyOn(panel, "at the start, without a track");
    for (int s = 0; s < a3t::numStems; ++s)
        EXPECT_EQ(panel.stemKey(s).getButtonText(), juce::String(s + 1)) << "neutral numbers, no function names";

    EventDocument doc({shot(1, 4.0)});
    panel.setDocument(&doc, true);
    expectOneKeyOn(panel, "with a track");
    panel.chooseStem(2);
    EXPECT_EQ(panel.selectedStem(), 2);
    expectOneKeyOn(panel, "a key");
    panel.chooseStem(2);
    EXPECT_EQ(panel.selectedStem(), 2);
    expectOneKeyOn(panel, "the same key again stays on");
    panel.setSelectedStem(3);
    EXPECT_EQ(panel.selectedStem(), 3);
    expectOneKeyOn(panel, "the owner");
    panel.chooseStem(-1);
    panel.chooseStem(a3t::numStems);
    panel.setSelectedStem(7);
    EXPECT_EQ(panel.selectedStem(), 3) << "no such stem: the selection stays";
    expectOneKeyOn(panel, "no such stem");
    doc.select(0);
    panel.refresh();
    EXPECT_EQ(panel.selectedStem(), 1);
    expectOneKeyOn(panel, "a marker");
    panel.setDocument(nullptr, false);
    expectOneKeyOn(panel, "the track closed");
    EXPECT_EQ(panel.selectedStem(), 1);
}

TEST(EventPanel, MarkerSelectionSelectsItsStem)
{
    EventDocument doc({shot(0, 4.0), setpos(3, 8.0, 10.0, 0.0)});
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    std::vector<int> heard;
    panel.onStemSelected = [&heard](int stem) { heard.push_back(stem); };

    doc.select(1); // as the strip does: select, then refresh the panel
    panel.refresh();
    EXPECT_EQ(panel.selectedStem(), 3);
    EXPECT_EQ(panel.shownStem(), 3);
    EXPECT_TRUE(panel.stemKey(3).getToggleState());
    EXPECT_EQ(heard, std::vector<int>{3}) << "the owner hears the stem change once";

    panel.refresh();
    EXPECT_EQ(heard, std::vector<int>{3}) << "no change, nothing heard";
    doc.select(0);
    panel.refresh();
    EXPECT_EQ(panel.selectedStem(), 0);
    EXPECT_EQ(heard, (std::vector<int>{3, 0}));
}

TEST(EventPanel, StemButtonClearsForeignEventSelection)
{
    EventDocument doc({shot(0, 4.0), setpos(2, 8.0, 10.0, 0.0)});
    doc.select(0);
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    std::vector<int> heard;
    panel.onStemSelected = [&heard](int stem) { heard.push_back(stem); };
    ASSERT_EQ(panel.selectedStem(), 0);

    panel.chooseStem(0);
    EXPECT_EQ(doc.selected(), 0) << "the event's own stem keeps it selected";
    EXPECT_TRUE(heard.empty());

    panel.chooseStem(2);
    EXPECT_EQ(doc.selected(), -1) << "another stem's key clears the selection";
    EXPECT_EQ(doc.events()[0].stem, 0) << "the event stays on its stem: the key selects, it does not move";
    EXPECT_EQ(panel.selectedStem(), 2);
    EXPECT_FALSE(panel.canEdit());
    EXPECT_EQ(heard, std::vector<int>{2});

    doc.select(1); // stem 2's own event
    panel.refresh();
    panel.chooseStem(2);
    EXPECT_EQ(doc.selected(), 1) << "an event of the selected stem stays selected";

    panel.setSelectedStem(1); // the owner: the same rule, nothing heard
    EXPECT_EQ(doc.selected(), -1);
    EXPECT_EQ(panel.selectedStem(), 1);
    EXPECT_EQ(heard, std::vector<int>{2});
    EXPECT_FALSE(doc.canUndo()) << "selecting a stem is no edit";
}

TEST(EventPanel, TitlesReplaceNumbers)
{
    EventDocument doc({shot(2, 4.0)});
    const EditorStyle style;
    EventPanel panel(style);
    panel.setDocument(&doc, true);
    // Whatever the host's file calls its stems; the panel names none itself.
    panel.setStemTitles({"Low end", "", "Voice", ""});
    EXPECT_EQ(panel.stemKey(0).getButtonText(), "Low end");
    EXPECT_EQ(panel.stemKey(1).getButtonText(), "2") << "no title: the number";
    EXPECT_EQ(panel.stemKey(2).getButtonText(), "Voice");
    EXPECT_EQ(panel.stemKey(3).getButtonText(), "4");
    doc.select(0);
    panel.refresh();
    EXPECT_TRUE(panel.shownText(EventPanel::Field::header).contains("Voice"))
        << panel.shownText(EventPanel::Field::header);

    panel.setStemTitles({});
    EXPECT_EQ(panel.stemKey(2).getButtonText(), "3");
    EXPECT_TRUE(panel.shownText(EventPanel::Field::header).contains("Stem 3"))
        << panel.shownText(EventPanel::Field::header);

    // A long title fits its key at the deck's size: set smaller, never clipped.
    panel.setStemTitles({"A very long stem title", "Voice", "Low end", "Everything else"});
    expectFitsAt(panel, 480, 300, "long titles");
}

TEST(EventPanel, StemButtonsAreFingertipsAtDeckSize)
{
    const EditorStyle style;
    EventPanel panel(style);
    EventDocument doc({shot(0, 4.0)});
    panel.setDocument(&doc, true);
    // Narrow sizes only: tiled (A³ Tunes), the lanes of the host's strip choose the stem instead.
    for (const auto& [width, height] : std::vector<std::pair<int, int>>{{480, 300}, {700, 400}})
    {
        panel.setBounds(0, 0, width, height);
        ASSERT_FALSE(panel.tiled()) << width << "x" << height;
        for (int s = 0; s < a3t::numStems; ++s)
        {
            const auto& key = panel.stemKey(s);
            const auto bounds = boundsIn(panel, key);
            EXPECT_TRUE(key.isVisible()) << s;
            EXPECT_TRUE(panel.getLocalBounds().contains(bounds)) << s << " " << bounds.toString();
            EXPECT_GE((float)bounds.getHeight(), fingertipShare * (float)height) << width << "x" << height << " key " << s;
            EXPECT_GE(bounds.getWidth(), bounds.getHeight()) << width << "x" << height << " key " << s
                                                             << ": at least as wide as tall";
            for (int other = s + 1; other < a3t::numStems; ++other)
                EXPECT_FALSE(bounds.intersects(boundsIn(panel, panel.stemKey(other)))) << s << " and " << other;
        }
        // Real numbers for the deck's review (plan 11, Task 6.0): its 768 x 1024 sheet wants 9 mm,
        // 63 px, for a fingertip. Reported, not asserted: the panel's size there is not decided.
        const auto key = boundsIn(panel, panel.stemKey(0));
        std::cout << "[ stem key ] panel " << width << "x" << height << ": key " << key.getWidth() << "x"
                  << key.getHeight() << " px; 63 px tall needs a panel about "
                  << juce::roundToInt(63.0f * (float)height / (float)key.getHeight()) << " px tall\n";
    }
}

// The mockup of 2026-12-06 (tunes-play-edit3d): on a wide screen the panel groups its controls into
// tiles with a caption each, and the tiles follow the selected event's type. Narrow (the deck's
// popup), the rows above stay. Only the layout changes: every control is the same one.
namespace
{
// A³ Tunes' panel on a 1440 x 900 window, under the strip and the sphere.
constexpr int tunesWidth = 1416, tunesHeight = 340;

void showState(EventPanel& panel, EventDocument& doc, int selected)
{
    doc.select(selected);
    panel.refresh();
}

juce::Button* buttonWithText(juce::Component& root, const juce::String& text)
{
    return findChild<juce::Button>(root, [&text](juce::Button& b) { return b.getButtonText() == text; });
}

// Every control a hand can reach, by what it is: visible, with bounds, and pressed or typed into.
std::vector<const juce::Component*> reachable(juce::Component& component)
{
    std::vector<const juce::Component*> found;
    for (auto* child : component.getChildren())
    {
        if (!child->isVisible() || child->getBounds().isEmpty())
            continue;
        const auto* label = dynamic_cast<juce::Label*>(child);
        const auto pressed = dynamic_cast<juce::Button*>(child) != nullptr || dynamic_cast<juce::ComboBox*>(child) != nullptr
                             || dynamic_cast<juce::Slider*>(child) != nullptr
                             || (label != nullptr && label->isEditableOnSingleClick());
        if (pressed)
            found.push_back(child);
        else
            for (const auto* inner : reachable(*child))
                found.push_back(inner);
    }
    return found;
}

struct TileDocument
{
    TileDocument()
    {
        auto pos = setpos(1, 8.0, -42.0, 18.0);
        pos.path = {{1.0, -30.0, 18.0}, {2.0, -10.0, 20.0}};
        doc = std::make_unique<EventDocument>(std::vector<a3t::Event>{shot(0, 4.0), pos, setwidthEvent(3, 12.0)});
    }
    std::unique_ptr<EventDocument> doc;
};
} // namespace

TEST(EventPanelTiles, ATunesSizedPanelGroupsAShotIntoTheMockupsTiles)
{
    const EditorStyle style;
    EventPanel panel(style);
    TileDocument tiles;
    panel.setDocument(tiles.doc.get(), true);
    panel.setPlayheadBeat(4.0);
    panel.setBounds(0, 0, tunesWidth, tunesHeight);
    showState(panel, *tiles.doc, 0);
    ASSERT_TRUE(panel.tiled());
    EXPECT_EQ(panel.tileTitles(),
              juce::StringArray({"SELECTED", "TIME", "SHAPE", "LENGTH AND TEMPO", "DIRECTION AND SEED",
                                 "ADD AT PLAYHEAD", "RECORD", "EDIT"}));

    // Each key sits in its tile.
    const std::vector<std::pair<juce::String, juce::StringArray>> members{
        {"TIME", {"-1 BAR", "-1", "+1", "+1 BAR"}},
        {"SHAPE", {"ORBIT", "CROSS", "RISE", "SCAT"}},
        {"LENGTH AND TEMPO", {"SHORTER", "LONGER", "SLOWER", "FASTER"}},
        {"DIRECTION AND SEED", {"FORWARD", "REVERSE", "NEW SEED"}},
        {"ADD AT PLAYHEAD", {"+ SHOT", "+ POS SET", "+ POS RESET", "+ WIDTH SET", "+ WIDTH RESET"}},
        {"EDIT", {"UNDO", "REDO", "DELETE"}},
        {"SELECTED", {"ACTIVE"}},
    };
    for (const auto& [title, texts] : members)
    {
        const auto tile = panel.tileBounds(title);
        ASSERT_FALSE(tile.isEmpty()) << title;
        for (const auto& text : texts)
        {
            auto* button = buttonWithText(panel, text);
            ASSERT_NE(button, nullptr) << text;
            EXPECT_TRUE(button->isVisible()) << text;
            EXPECT_TRUE(tile.contains(boundsIn(panel, *button))) << text << " in " << title;
        }
    }
    EXPECT_TRUE(panel.tileBounds("RECORD").contains(panel.recArea()));
    const auto shown = reachable(panel);
    for (int s = 0; s < a3t::numStems; ++s)
        EXPECT_EQ(std::count(shown.begin(), shown.end(), &panel.stemKey(s)), 0)
            << s << ": tiled, the strip's lanes choose the stem";
    const auto& stemName = labelWithText(panel, "Stem 1");
    EXPECT_TRUE(stemName.isVisible());
    EXPECT_TRUE(panel.tileBounds("SELECTED").contains(boundsIn(panel, stemName))) << "SELECTED names the stem";

    // The mockup's order: SELECTED, TIME and SHAPE in one row; then the others under them.
    EXPECT_EQ(panel.tileBounds("TIME").getY(), panel.tileBounds("SELECTED").getY());
    EXPECT_EQ(panel.tileBounds("SHAPE").getY(), panel.tileBounds("SELECTED").getY());
    EXPECT_LT(panel.tileBounds("SELECTED").getRight(), panel.tileBounds("TIME").getX());
    EXPECT_LT(panel.tileBounds("TIME").getRight(), panel.tileBounds("SHAPE").getX());
    EXPECT_GE(panel.tileBounds("LENGTH AND TEMPO").getY(), panel.tileBounds("SELECTED").getBottom());
    EXPECT_EQ(panel.tileBounds("ADD AT PLAYHEAD").getY(), panel.tileBounds("LENGTH AND TEMPO").getY());
    EXPECT_GE(panel.tileBounds("RECORD").getY(), panel.tileBounds("ADD AT PLAYHEAD").getBottom());
    EXPECT_EQ(panel.tileBounds("EDIT").getY(), panel.tileBounds("RECORD").getY());
}

TEST(EventPanelTiles, TheTilesFollowTheEventType)
{
    const EditorStyle style;
    EventPanel panel(style);
    TileDocument tiles;
    panel.setDocument(tiles.doc.get(), true);
    panel.setBounds(0, 0, tunesWidth, tunesHeight);

    showState(panel, *tiles.doc, 1);
    EXPECT_EQ(panel.tileTitles(),
              juce::StringArray({"SELECTED", "TIME", "POSITION", "PATH", "ADD AT PLAYHEAD", "RECORD", "EDIT"}));
    EXPECT_TRUE(panel.tileBounds("PATH").contains(boundsIn(panel, *buttonWithText(panel, "DELETE PATH"))));

    showState(panel, *tiles.doc, 2);
    EXPECT_EQ(panel.tileTitles(),
              juce::StringArray({"SELECTED", "TIME", "WIDTH", "PATH", "ADD AT PLAYHEAD", "RECORD", "EDIT"}));

    showState(panel, *tiles.doc, -1);
    EXPECT_EQ(panel.tileTitles(), juce::StringArray({"SELECTED", "ADD AT PLAYHEAD", "RECORD", "EDIT"}))
        << "without a selection: where to add (the stem), the add keys, REC and undo";
}

TEST(EventPanelTiles, ANarrowPanelKeepsItsRows)
{
    const EditorStyle style;
    EventPanel panel(style);
    TileDocument tiles;
    panel.setDocument(tiles.doc.get(), true);
    showState(panel, *tiles.doc, 0);
    panel.setBounds(0, 0, 480, 300);
    EXPECT_FALSE(panel.tiled());
    EXPECT_TRUE(panel.tileTitles().isEmpty());
    EXPECT_NE(buttonWithText(panel, "Shorter"), nullptr) << "the rows keep their faces";
    panel.setBounds(0, 0, tunesWidth, tunesHeight);
    EXPECT_TRUE(panel.tiled());
    EXPECT_EQ(buttonWithText(panel, "Shorter"), nullptr);
    panel.setBounds(0, 0, 480, 300);
    EXPECT_NE(buttonWithText(panel, "Shorter"), nullptr) << "and get them back";
}

TEST(EventPanelTiles, EveryControlStaysReachable)
{
    const EditorStyle style;
    EventPanel panel(style);
    TileDocument tiles;
    panel.setDocument(tiles.doc.get(), true);
    panel.setPlayheadBeat(4.0);
    for (int selected = -1; selected < 3; ++selected)
    {
        showState(panel, *tiles.doc, selected);
        panel.setBounds(0, 0, 480, 300);
        const auto rows = reachable(panel);
        panel.setBounds(0, 0, tunesWidth, tunesHeight);
        const auto tiled = reachable(panel);
        // The stem keys are the one difference: tiled, the host's strip lanes choose the stem.
        std::set<const juce::Component*> rowsWithoutStemKeys(rows.begin(), rows.end());
        for (int s = 0; s < a3t::numStems; ++s)
            rowsWithoutStemKeys.erase(&panel.stemKey(s));
        EXPECT_EQ(rowsWithoutStemKeys, std::set<const juce::Component*>(tiled.begin(), tiled.end()))
            << "event " << selected << ": the tiles hold the same controls as the rows, less the stem keys";
    }
}

TEST(EventPanelTiles, FitsAtTunesSizesInEveryState)
{
    const EditorStyle style;
    for (const auto& [width, height] : std::vector<std::pair<int, int>>{{tunesWidth, tunesHeight}, {876, 240}})
    {
        EventPanel panel(style);
        TileDocument tiles;
        panel.setDocument(tiles.doc.get(), true);
        panel.setPlayheadBeat(4.0);
        for (int selected = -1; selected < 3; ++selected)
        {
            showState(panel, *tiles.doc, selected);
            expectFitsAt(panel, width, height, "event " + std::to_string(selected));
            EXPECT_TRUE(panel.tiled()) << width << "x" << height;
        }
        panel.enterBeat("soon");
        expectFitsAt(panel, width, height, "a refusal");
    }
}

TEST(EventPanelTiles, TilesPaintAWellWithAnOutlineAndADimCaption)
{
    auto style = loudStyle();
    EventPanel panel(style);
    TileDocument tiles;
    panel.setDocument(tiles.doc.get(), true);
    panel.setBounds(0, 0, tunesWidth, tunesHeight);
    showState(panel, *tiles.doc, 0);
    const auto image = panel.createComponentSnapshot(panel.getLocalBounds(), false, 1.0f);
    for (const auto& title : panel.tileTitles())
    {
        const auto tile = panel.tileBounds(title);
        EXPECT_GT(pixelsNear(image, tile.withHeight(2), style.outline, 60), tile.getWidth() / 2) << title << ": outline";
        EXPECT_GT(pixelsNear(image, tile.reduced(4), style.background, 12), 100) << title << ": the well";
        const auto& caption = labelWithText(panel, title);
        EXPECT_TRUE(tile.contains(boundsIn(panel, caption))) << title;
        EXPECT_GT(pixelsNear(image, boundsIn(panel, caption), style.textDim, 60), 3) << title << ": the caption";
    }
    EXPECT_TRUE(near(image.getPixelAt(1, 1), style.panel, 12)) << "the panel's ground around the tiles";
}

TEST(EventPanelTiles, EveryControlExplainsItselfOnHover)
{
    const EditorStyle style;
    EventPanel panel(style);
    TileDocument tiles;
    panel.setDocument(tiles.doc.get(), true);
    panel.setBounds(0, 0, tunesWidth, tunesHeight);
    for (int selected = -1; selected < 3; ++selected)
    {
        showState(panel, *tiles.doc, selected);
        for (const auto* control : reachable(panel))
        {
            // JUCE's TooltipWindow asks the control under the mouse itself, not its parents.
            auto* client = dynamic_cast<juce::SettableTooltipClient*>(const_cast<juce::Component*>(control));
            EXPECT_TRUE(client != nullptr && client->getTooltip().isNotEmpty()) << "event " << selected << ": " << boundsIn(panel, *control).toString();
        }
    }
}

// Tiled, no stem keys: SELECTED names the stem the editor works on, in the stem's colour, with or
// without a selected event, and follows the owner's choice (the host's strip lanes).
TEST(EventPanelTiles, SelectedNamesTheStemInsteadOfKeys)
{
    const EditorStyle style;
    EventPanel panel(style);
    TileDocument tiles;
    panel.setDocument(tiles.doc.get(), true);
    panel.setBounds(0, 0, tunesWidth, tunesHeight);
    showState(panel, *tiles.doc, -1);
    panel.setSelectedStem(2);
    auto& name = labelWithText(panel, "Stem 3");
    EXPECT_TRUE(name.isVisible());
    EXPECT_TRUE(panel.tileBounds("SELECTED").contains(boundsIn(panel, name)));
    EXPECT_EQ(name.findColour(juce::Label::textColourId), style.stem(2));
    EXPECT_FALSE(name.getTooltip().isEmpty());
    panel.setStemTitles({"", "", "Voice", ""});
    EXPECT_EQ(labelWithText(panel, "Voice").isVisible(), true) << "a title replaces the number";
    panel.setBounds(0, 0, 480, 300);
    EXPECT_FALSE(labelWithText(panel, "Voice").isVisible()) << "the rows have their keys";
}

// A host's own keys in a tile of its own (A³ Tunes: LISTEN) after EDIT; RECORD gives it a column.
TEST(EventPanelTiles, AHostTileSitsAfterEdit)
{
    const EditorStyle style;
    EventPanel panel(style);
    TileDocument tiles;
    panel.setDocument(tiles.doc.get(), true);
    panel.setBounds(0, 0, tunesWidth, tunesHeight);
    showState(panel, *tiles.doc, 0);
    const auto recordAlone = panel.tileBounds("RECORD");

    juce::Component keys;
    panel.setHostTile("LISTEN", &keys);
    EXPECT_EQ(keys.getParentComponent(), &panel);
    EXPECT_TRUE(keys.isVisible());
    EXPECT_EQ(panel.tileTitles(),
              juce::StringArray({"SELECTED", "TIME", "SHAPE", "LENGTH AND TEMPO", "DIRECTION AND SEED",
                                 "ADD AT PLAYHEAD", "RECORD", "EDIT", "LISTEN"}));
    const auto listen = panel.tileBounds("LISTEN");
    EXPECT_TRUE(listen.contains(keys.getBounds()));
    EXPECT_FALSE(keys.getBounds().isEmpty());
    EXPECT_EQ(listen.getY(), panel.tileBounds("EDIT").getY());
    EXPECT_LT(panel.tileBounds("EDIT").getRight(), listen.getX());
    EXPECT_LT(panel.tileBounds("RECORD").getWidth(), recordAlone.getWidth()) << "RECORD gives up a column";
    EXPECT_TRUE(panel.tileBounds("RECORD").contains(panel.recArea()));

    showState(panel, *tiles.doc, -1);
    EXPECT_TRUE(panel.tileTitles().contains("LISTEN")) << "with or without a selection";

    panel.setBounds(0, 0, 480, 300);
    EXPECT_FALSE(keys.isVisible()) << "the rows have no room for it: the host keeps the keys elsewhere";
    panel.setBounds(0, 0, tunesWidth, tunesHeight);
    EXPECT_TRUE(keys.isVisible());

    panel.setHostTile({}, nullptr);
    EXPECT_EQ(keys.getParentComponent(), nullptr) << "handed back";
    EXPECT_FALSE(panel.tileTitles().contains("LISTEN"));
    EXPECT_EQ(panel.tileBounds("RECORD"), recordAlone);
}

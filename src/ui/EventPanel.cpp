// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "EventPanel.h"

#include <MotionLite.h>
#include <PathRecorder.h>
#include <a3t/Model.h>

#include <algorithm>
#include <cmath>
#include <functional>

namespace
{
constexpr int choiceIdBase = 1;
constexpr int shapeGroup = 11, directionGroup = 12;
// Shares of a row's height.
constexpr float gapShare = 0.14f;
constexpr float fontShare = 0.5f;
constexpr float headerFontShare = 0.58f;
constexpr float stemMarkShare = 0.18f;
// Narrower than this many row heights, the panel lays out in rows (the deck's popup); wider, in tiles.
constexpr float compactWidthInRows = 20.0f;
constexpr float disabledAlpha = 0.35f; // as a disabled key draws
// A stem key's width in the stem row, against the caption's 1: at the deck's 480 x 300 the keys
// are about twice as wide as tall, never narrower than tall.
constexpr float stemKeyWeight = 0.8f;
// The tiles (the mockup of 2026-12-06), in units of a key's height: the title row (header and
// notice), a tile's caption, its padding, the gap between its rows of keys and between tiles.
constexpr float titleUnits = 0.8f, captionUnits = 0.5f, paddingUnits = 0.2f, keyGapUnits = 0.15f,
                tileGapUnits = 0.2f, tileCornerUnits = 0.15f;
constexpr int tileColumns = 4;
constexpr std::array<int, 3> keyRowsPerTileRow{2, 2, 1};
constexpr float captionFontShare = 0.85f;   // of a tile caption's height
constexpr float headerWidthShare = 0.55f;   // of the title row; the notice has the rest
constexpr float tileOutlineThickness = 1.0f; // as the fields' outline
static_assert(a3t::numStems == StemKeys::count, "the stem row (a3-library's StemKeys) has a key per stem");

// The panel's own names for the stems, as A³ Tunes' strip rows and StemDeck's decks count them.
juce::String stemName(int stem)
{
    return "Stem " + juce::String(stem + 1);
}

// StemDeck's pad names (OneShotKeys.cpp): ping is the pad CROSS, the file keeps "ping".
const char* const shapeNames[] = {"ORBIT", "CROSS", "RISE", "SCAT"};

const a3t::EventType addTypes[] = {a3t::EventType::shot, a3t::EventType::setpos, a3t::EventType::resetpos,
                                   a3t::EventType::setwidth, a3t::EventType::resetwidth};

juce::String typeName(a3t::EventType type)
{
    switch (type)
    {
    case a3t::EventType::shot: return "Shot";
    case a3t::EventType::setpos: return "Pos set";
    case a3t::EventType::resetpos: return "Pos reset";
    case a3t::EventType::setwidth: return "Width set";
    case a3t::EventType::resetwidth: return "Width reset";
    case a3t::EventType::unknown: break;
    }
    return "Unknown type";
}

// Whole numbers without a point, else up to three decimals.
juce::String numberText(double value)
{
    if (std::abs(value - std::round(value)) < 1e-9)
        return juce::String((long long)std::llround(value));
    auto text = juce::String(value, 3);
    while (text.endsWithChar('0'))
        text = text.dropLastCharacters(1);
    return text;
}

juce::String fractionText(double value)
{
    if (value == 0.25)
        return "1/4";
    if (value == 0.5)
        return "1/2";
    return numberText(value);
}

// -180 <= azimuth < 180, as StemDeck keeps a stem's home.
double wrapDegrees(double degrees)
{
    return degrees - 360.0 * std::floor((degrees + 180.0) / 360.0);
}

template <typename Point>
juce::String pathText(const std::vector<Point>& path)
{
    if (path.empty())
        return "none";
    return juce::String((int)path.size()) + (path.size() == 1 ? " point, " : " points, ")
           + numberText(path.back().beatOffset) + " beats";
}

motionlite::Shape toMotion(a3t::Shape shape)
{
    return static_cast<motionlite::Shape>(shape); // the same four, in the same order
}

a3t::Shape toFormat(motionlite::Shape shape)
{
    return static_cast<a3t::Shape>(shape);
}

std::vector<double> stepsFrom(double start, double (*down)(double), double (*up)(double))
{
    auto value = start;
    while (down(value) != value)
        value = down(value);
    std::vector<double> steps{value};
    while (up(value) != value)
        steps.push_back(value = up(value));
    return steps;
}

void fillChoices(juce::ComboBox& box, const std::vector<double>& values, const juce::String& prefix,
                 const juce::String& suffix)
{
    for (size_t i = 0; i < values.size(); ++i)
        box.addItem(prefix + fractionText(values[i]) + suffix, choiceIdBase + (int)i);
}

void fillNoteValues(juce::ComboBox& box, const std::vector<a3t::NoteValue>& values)
{
    for (size_t i = 0; i < values.size(); ++i)
        box.addItem(a3t::noteValueText(values[i]), choiceIdBase + (int)i);
}

template <typename T> int choiceId(const std::vector<T>& values, T value)
{
    for (size_t i = 0; i < values.size(); ++i)
        if (values[i] == value)
            return choiceIdBase + (int)i;
    return 0;
}

// Lays `parts` side by side in `row`, each as wide as its weight says.
void layRow(juce::Rectangle<int> row, std::initializer_list<std::pair<juce::Component*, float>> parts, int gap)
{
    float total = 0.0f;
    for (const auto& part : parts)
        total += part.second;
    const auto width = (float)(row.getWidth() - gap * ((int)parts.size() - 1));
    for (const auto& [component, weight] : parts)
    {
        const auto w = juce::roundToInt(width * weight / total);
        if (component != nullptr)
            component->setBounds(row.removeFromLeft(w));
        else
            row.removeFromLeft(w);
        row.removeFromLeft(gap);
    }
}
} // namespace

// JUCE's own look, with one change: a control that carries a fitted font height (fitTexts) draws
// its text at that height, so a long label in a narrow key gets smaller instead of squashed or cut.
class EventPanel::Look : public juce::LookAndFeel_V4
{
public:
    // The style's scale: it grows the fonts as far as their controls leave room.
    float scale = 1.0f;

    juce::Font getTextButtonFont(juce::TextButton& button, int height) override
    {
        auto font = LookAndFeel_V4::getTextButtonFont(button, height);
        // The room LookAndFeel_V2::drawButtonText leaves the text; its indent follows the font.
        const auto yIndent = std::min(4, button.proportionOfHeight(0.3f));
        font = font.withHeight(std::min(font.getHeight() * scale, (float)(height - 2 * yIndent)));
        return fitted(font, button.getButtonText(), [&button](const juce::Font& f) {
            const auto corner = std::min(button.getHeight(), button.getWidth()) / 2;
            const auto indent = std::min(juce::roundToInt(f.getHeight() * 0.6f), 2 + corner / 2);
            return (float)(button.getWidth() - 2 * indent);
        });
    }

    // Every item fits, so the box keeps one font whatever it shows.
    juce::Font getComboBoxFont(juce::ComboBox& box) override
    {
        auto font = LookAndFeel_V4::getComboBoxFont(box);
        const auto shown = textArea(box);
        font = font.withHeight(std::min(font.getHeight() * scale, (float)shown.getHeight()));
        for (int i = 0; i < box.getNumItems(); ++i)
            font = fitted(font, box.getItemText(i), [&shown](const juce::Font&) { return (float)shown.getWidth(); });
        return font;
    }

    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds(1, 1, box.getWidth() - arrowWidth(box), box.getHeight() - 2);
        label.setFont(getComboBoxFont(box));
    }

    // LookAndFeel_V4's box, with the arrow's zone as wide as positionComboBoxText leaves it.
    void drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto bounds = juce::Rectangle<int>(0, 0, width, height).toFloat();
        constexpr float corner = 3.0f;
        g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle(bounds, corner);
        g.setColour(box.findColour(juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle(bounds.reduced(0.5f, 0.5f), corner, 1.0f);

        const auto arrow = arrowWidth(box);
        const juce::Rectangle<int> zone(width - arrow, 0, arrow * 2 / 3, height);
        const auto inset = (float)zone.getWidth() * 0.15f;
        juce::Path path;
        path.startNewSubPath((float)zone.getX() + inset, (float)zone.getCentreY() - 2.0f);
        path.lineTo((float)zone.getCentreX(), (float)zone.getCentreY() + 3.0f);
        path.lineTo((float)zone.getRight() - inset, (float)zone.getCentreY() - 2.0f);
        g.setColour(box.findColour(juce::ComboBox::arrowColourId).withAlpha(box.isEnabled() ? 0.9f : 0.2f));
        g.strokePath(path, juce::PathStrokeType(2.0f));
    }

    juce::Font getLabelFont(juce::Label& label) override
    {
        const auto room = label.getBorderSize().subtractedFrom(label.getLocalBounds());
        auto font = label.getFont();
        font = font.withHeight(std::min(font.getHeight(), (float)room.getHeight()));
        return fitted(font, label.getText(), [&room](const juce::Font&) { return (float)room.getWidth(); });
    }

private:
    // JUCE's 30 pixels for the arrow, less in a low box: a share of its height.
    static int arrowWidth(const juce::ComboBox& box)
    {
        return std::min(30, juce::roundToInt((float)box.getHeight() * 0.8f));
    }

    // Where the box's label draws its text: its bounds, less the label's border.
    static juce::Rectangle<int> textArea(juce::ComboBox& box)
    {
        const juce::Rectangle<int> label(1, 1, box.getWidth() - arrowWidth(box), box.getHeight() - 2);
        for (auto* child : box.getChildren())
            if (auto* shown = dynamic_cast<juce::Label*>(child))
                return shown->getBorderSize().subtractedFrom(label);
        return label;
    }

    // `font`, made smaller until `text` fits on one line in the room the control leaves it.
    static juce::Font fitted(juce::Font font, const juce::String& text,
                             const std::function<float(const juce::Font&)>& roomFor)
    {
        constexpr float smallest = 1.0f;
        for (int attempt = 0; attempt < 8 && text.isNotEmpty(); ++attempt)
        {
            const auto need = juce::GlyphArrangement::getStringWidth(font, text);
            const auto room = roomFor(font);
            if (need <= room || font.getHeight() <= smallest)
                break;
            font = font.withHeight(std::max(smallest, font.getHeight() * std::max(0.5f, room / need) * 0.98f));
        }
        return font;
    }
};

std::vector<double> EventPanel::lengthChoices()
{
    return stepsFrom(motionlite::validLength(0.0), motionlite::shorterLength, motionlite::longerLength);
}

std::vector<a3t::NoteValue> EventPanel::speedChoices()
{
    const auto& all = a3t::allNoteValues();
    return {all.begin(), all.end()};
}

std::vector<double> EventPanel::snapChoices()
{
    return PathRecorder::snapChoices();
}

EventPanel::EventPanel(const EditorStyle& editorStyle) : style(editorStyle), look(std::make_unique<Look>())
{
    setLookAndFeel(look.get());
    // First among the children, so a caption is found before a control's own label of that name.
    for (auto& t : tiles)
    {
        t.caption.setJustificationType(juce::Justification::centredLeft);
        t.caption.setBorderSize({});
        addChildComponent(t.caption);
    }
    tile(Slot::selected).caption.setText("SELECTED", juce::dontSendNotification);
    tile(Slot::time).caption.setText("TIME", juce::dontSendNotification);
    tile(Slot::direction).caption.setText("DIRECTION AND SEED", juce::dontSendNotification);
    tile(Slot::add).caption.setText("ADD AT PLAYHEAD", juce::dontSendNotification);
    tile(Slot::record).caption.setText("RECORD", juce::dontSendNotification);
    tile(Slot::edit).caption.setText("EDIT", juce::dontSendNotification);
    tile(Slot::selected).members = {&stemRow, &stemNameLabel, &beatField, &barLabel, &activeToggle, &originLabel};
    tile(Slot::time).members = {&barBack, &beatBack, &beatForward, &barForward};
    tile(Slot::type).members = {&shapeButtons[0], &shapeButtons[1], &shapeButtons[2], &shapeButtons[3],
                                &azimuthField,    &elevationField,  &widthField};
    tile(Slot::typeMore).members = {&shorterButton, &barsBox,  &longerButton, &slowerButton,
                                    &speedBox,      &fasterButton, &pathLabel, &deletePathButton};
    tile(Slot::direction).members = {&forwardButton, &reverseButton, &newSeedButton, &seedLabel};
    tile(Slot::add).members = {&addButtons[0], &addButtons[1], &addButtons[2], &addButtons[3], &addButtons[4]};
    tile(Slot::record).members = {&recButton, &snapButton, &snapBox, &widthSlider};
    tile(Slot::edit).members = {&undoButton, &redoButton, &deleteEventButton};
    for (auto* field : {&beatField, &azimuthField, &elevationField, &widthField})
    {
        field->setEditable(true, true, false);
        field->setJustificationType(juce::Justification::centred);
    }
    beatField.onTextChange = [this] { enterBeat(beatField.getText()); };
    azimuthField.onTextChange = [this] { enterAzimuth(azimuthField.getText()); };
    elevationField.onTextChange = [this] { enterElevation(elevationField.getText()); };
    widthField.onTextChange = [this] { enterWidth(widthField.getText()); };

    stemRow.onPressed = [this](int s) { chooseStem(s); };
    addAndMakeVisible(stemRow);
    stemNameLabel.setJustificationType(juce::Justification::centredLeft);
    addChildComponent(stemNameLabel);
    showStemKeys();

    barBack.onClick = [this] { nudge(-(double)beatsPerBar); };
    beatBack.onClick = [this] { nudge(-1.0); };
    beatForward.onClick = [this] { nudge(1.0); };
    barForward.onClick = [this] { nudge((double)beatsPerBar); };
    activeToggle.onClick = [this] { setActive(activeToggle.getToggleState()); };

    for (int i = 0; i < 4; ++i)
    {
        shapeButtons[i].setButtonText(shapeNames[i]);
        shapeButtons[i].setRadioGroupId(shapeGroup);
        shapeButtons[i].onClick = [this, i] { chooseShape((a3t::Shape)i); };
    }
    for (auto* button : {&forwardButton, &reverseButton})
        button->setRadioGroupId(directionGroup);

    shorterButton.onClick = [this] { pressShotKey(stemevents::ShotKey::shorter); };
    longerButton.onClick = [this] { pressShotKey(stemevents::ShotKey::longer); };
    slowerButton.onClick = [this] { pressShotKey(stemevents::ShotKey::slower); };
    fasterButton.onClick = [this] { pressShotKey(stemevents::ShotKey::faster); };
    forwardButton.onClick = [this] { pressShotKey(stemevents::ShotKey::forward); };
    reverseButton.onClick = [this] { pressShotKey(stemevents::ShotKey::reverse); };
    fillChoices(barsBox, lengthChoices(), {}, " bar");
    fillNoteValues(speedBox, speedChoices());
    barsBox.onChange = [this] { chooseBars(lengthChoices()[(size_t)(barsBox.getSelectedId() - choiceIdBase)]); };
    speedBox.onChange = [this] { chooseSpeed(speedChoices()[(size_t)(speedBox.getSelectedId() - choiceIdBase)]); };
    newSeedButton.onClick = [this] { pressNewSeed(); };

    deletePathButton.onClick = [this] { pressDeletePath(); };
    deleteEventButton.onClick = [this] { pressDeleteEvent(); };
    undoButton.onClick = [this] { pressUndo(); };
    redoButton.onClick = [this] { pressRedo(); };
    recButton.onClick = [this] { pressRec(); };
    snapButton.onClick = [this] { chooseSnap(snapDivision() ? std::nullopt : std::optional<double>(snapChoices()[(size_t)(snapBox.getSelectedId() - choiceIdBase)])); };
    for (size_t i = 0; i < snapChoices().size(); ++i)
        snapBox.addItem(PathRecorder::snapName(snapChoices()[i]), choiceIdBase + (int)i);
    snapBox.setSelectedId(choiceIdBase + (int)snapChoices().size() - 1, juce::dontSendNotification); // 1/16
    snapBox.onChange = [this] { chooseSnap(snapChoices()[(size_t)(snapBox.getSelectedId() - choiceIdBase)]); };
    widthSlider.setRange(a3t::minWidthDegrees, a3t::maxWidthDegrees, 1.0);
    widthSlider.setTextValueSuffix(juce::String::fromUTF8("\xc2\xb0"));
    widthSlider.setValue(a3t::defaultWidthDegrees, juce::dontSendNotification);
    widthSlider.onDragStart = [this] { dragWidth(Gesture::begin, widthSlider.getValue()); };
    widthSlider.onValueChange = [this] {
        if (draggingWidth)
            dragWidth(Gesture::move, widthSlider.getValue());
    };
    widthSlider.onDragEnd = [this] { dragWidth(Gesture::end, widthSlider.getValue()); };

    for (int i = 0; i < 5; ++i)
        addButtons[i].onClick = [this, i] { pressAdd(addTypes[i]); };
    showFaces();
    giveTooltips();

    for (auto* c : std::initializer_list<juce::Component*>{
             &header, &noticeLabel, &stemCaption, &activeToggle, &originLabel, &beatCaption, &beatField,
             &barLabel, &barBack, &beatBack, &beatForward, &barForward, &shapeCaption, &lengthCaption, &shorterButton,
             &barsBox, &longerButton, &tempoCaption, &slowerButton, &speedBox, &fasterButton, &forwardButton,
             &reverseButton, &seedCaption, &seedLabel, &newSeedButton, &azimuthCaption, &azimuthField,
             &elevationCaption, &elevationField, &widthCaption, &widthField, &pathCaption, &pathLabel,
             &deletePathButton, &deleteEventButton, &undoButton, &redoButton, &recButton, &snapButton, &snapBox,
             &recWidthCaption, &widthSlider})
        addAndMakeVisible(c);
    for (auto& button : shapeButtons)
        addAndMakeVisible(button);
    for (auto& button : addButtons)
        addAndMakeVisible(button);
    applyColours();
    refresh();
}

EventPanel::~EventPanel()
{
    setLookAndFeel(nullptr);
}

void EventPanel::styleChanged()
{
    applyColours();
    resized();
    sendLookAndFeelChange(); // the boxes set their text's font again, at the new scale
    repaint();
}

void EventPanel::applyColours()
{
    header.setColour(juce::Label::textColourId, style.text);
    noticeLabel.setColour(juce::Label::textColourId, style.selected);
    for (auto* caption : {&stemCaption, &beatCaption, &shapeCaption, &lengthCaption, &tempoCaption, &seedCaption,
                          &azimuthCaption, &elevationCaption, &widthCaption, &pathCaption, &barLabel, &originLabel,
                          &recWidthCaption})
        caption->setColour(juce::Label::textColourId, style.textDim);
    for (auto* value : {&seedLabel, &pathLabel})
        value->setColour(juce::Label::textColourId, style.text);
    for (auto& t : tiles)
        t.caption.setColour(juce::Label::textColourId, style.textDim);
    // Typed values sit in a well, so they read as fields.
    for (auto* field : {&beatField, &azimuthField, &elevationField, &widthField})
    {
        field->setColour(juce::Label::textColourId, style.text);
        field->setColour(juce::Label::backgroundColourId, style.background);
        field->setColour(juce::Label::outlineColourId, style.outline);
    }
    for (auto& button : shapeButtons)
        button.setColour(juce::TextButton::buttonOnColourId, style.selected);
    stemRow.styleChanged();
    for (auto* button : {&forwardButton, &reverseButton})
        button->setColour(juce::TextButton::buttonOnColourId, style.selected);
    recButton.setColour(juce::TextButton::buttonColourId, style.recIdle);
    recButton.setColour(juce::TextButton::textColourOffId, style.recIdleText);
    recButton.setColour(juce::TextButton::buttonOnColourId, style.rec);
    recButton.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    snapButton.setColour(juce::TextButton::buttonOnColourId, style.selected);
    snapButton.setColour(juce::TextButton::textColourOnId, style.background);
    widthSlider.setColour(juce::Slider::trackColourId, style.rec);
    widthSlider.setColour(juce::Slider::thumbColourId, style.text);
}

void EventPanel::setDocument(EventDocument* newDocument, bool hasGrid)
{
    document = newDocument;
    grid = hasGrid;
    lastNotice = {};
    refresh();
}

void EventPanel::setPlayheadBeat(std::optional<double> beat)
{
    playheadBeat = beat;
}

void EventPanel::setBeatsPerBar(int perBar)
{
    beatsPerBar = perBar >= 1 && perBar <= 32 ? perBar : 4;
    refresh();
}

juce::String EventPanel::reason() const
{
    if (document == nullptr)
        return "No track open.";
    if (!grid)
        return "This file has no beat grid: events are placed in beats, so they cannot be edited here.";
    return {};
}

bool EventPanel::canAdd() const
{
    return reason().isEmpty();
}

const a3t::Event* EventPanel::selectedEvent() const
{
    if (document == nullptr || document->selected() < 0)
        return nullptr;
    return &document->events()[(size_t)document->selected()];
}

bool EventPanel::canEdit() const
{
    const auto* event = selectedEvent();
    return canAdd() && event != nullptr && event->type != a3t::EventType::unknown;
}

void EventPanel::refresh()
{
    const auto before = stem;
    if (const auto* event = selectedEvent(); event != nullptr && event->stem >= 0 && event->stem < a3t::numStems)
        stem = event->stem;
    showAll();
    if (stem != before && onStemSelected)
        onStemSelected(stem);
}

void EventPanel::showAll()
{
    showStemKeys();
    showFields();
    showAvailability();
    resized();
    repaint();
}

juce::String EventPanel::stemLabel(int stemIndex) const
{
    if (stemIndex >= 0 && stemIndex < a3t::numStems && stemTitles[(size_t)stemIndex].isNotEmpty())
        return stemTitles[(size_t)stemIndex];
    return stemName(stemIndex);
}

void EventPanel::showStemKeys()
{
    stemRow.setTitles(stemTitles);
    stemRow.setSelected(stem);
    stemNameLabel.setText(stemLabel(stem), juce::dontSendNotification);
    stemNameLabel.setColour(juce::Label::textColourId, style.stem(stem));
}

void EventPanel::showFields()
{
    const auto* event = selectedEvent();
    noticeLabel.setText(reason().isNotEmpty() ? reason() : lastNotice, juce::dontSendNotification);
    if (event == nullptr)
    {
        header.setText(canAdd() ? "No event selected: click a marker in the strip, or add one at the playhead"
                                : "No event",
                       juce::dontSendNotification);
        for (auto* label : {&beatField, &barLabel, &originLabel})
            label->setText({}, juce::dontSendNotification);
        a3t::Event none;
        none.type = a3t::EventType::unknown;
        showShot(none);
        showDirection(none);
        showWidth(none);
        setTileCaptions(nullptr);
        return;
    }
    header.setText(stemLabel(event->stem) + "  ·  " + typeName(event->type) + "  ·  beat " + numberText(event->beat),
                   juce::dontSendNotification);
    beatField.setText(numberText(event->beat), juce::dontSendNotification);
    const auto whole = (long long)std::floor(event->beat + 1e-9);
    const auto bar = (long long)std::floor((double)whole / beatsPerBar);
    barLabel.setText("bar " + juce::String(bar + 1) + "." + juce::String(whole - bar * beatsPerBar + 1),
                     juce::dontSendNotification);
    originLabel.setText(event->origin == a3t::Origin::prepared ? "prepared" : "hand", juce::dontSendNotification);
    activeToggle.setToggleState(event->active, juce::dontSendNotification);
    showShot(*event);
    showDirection(*event);
    showWidth(*event);
    setTileCaptions(event);
}

// The type's tiles say what they hold: a shot's three, or a pos or width set's value and path.
void EventPanel::setTileCaptions(const a3t::Event* event)
{
    const auto type = event != nullptr ? event->type : a3t::EventType::unknown;
    const auto set = type == a3t::EventType::setpos || type == a3t::EventType::setwidth;
    tile(Slot::type).caption.setText(type == a3t::EventType::setpos     ? "POSITION"
                                     : type == a3t::EventType::setwidth ? "WIDTH"
                                                                        : "SHAPE",
                                     juce::dontSendNotification);
    tile(Slot::typeMore).caption.setText(set ? "PATH" : "LENGTH AND TEMPO", juce::dontSendNotification);
}

// The keys' faces: the rows' words, or the tiles' capitals (the mockup's).
void EventPanel::showFaces()
{
    const auto button = [this](juce::Button& b, const juce::String& rows) {
        b.setButtonText(tiledLayout ? rows.toUpperCase() : rows);
    };
    const auto caption = [this](juce::Label& l, const juce::String& rows, const juce::String& tiles) {
        l.setText(tiledLayout ? tiles : rows, juce::dontSendNotification);
    };
    button(barBack, "-1 bar");
    button(barForward, "+1 bar");
    button(activeToggle, "Active");
    button(shorterButton, "Shorter");
    button(longerButton, "Longer");
    button(slowerButton, "Slower");
    button(fasterButton, "Faster");
    button(forwardButton, "Forward");
    button(reverseButton, "Reverse");
    button(newSeedButton, "New seed");
    button(deletePathButton, "Delete path");
    button(undoButton, "Undo");
    button(redoButton, "Redo");
    button(snapButton, "Snap");
    deleteEventButton.setButtonText(tiledLayout ? "DELETE" : "Delete event");
    for (int i = 0; i < 5; ++i)
        button(addButtons[i], "+ " + typeName(addTypes[i]));
    caption(stemCaption, "Stem", "STEM");
    caption(beatCaption, "Beat", "START");
    caption(seedCaption, "Seed", "SEED");
    caption(azimuthCaption, "Azimuth", "AZIMUTH");
    caption(elevationCaption, "Elevation", "ELEVATION");
    caption(recWidthCaption, "Width", "WIDTH");
}

// A short word on every control, for the host's TooltipWindow.
void EventPanel::giveTooltips()
{
    for (auto* child : stemRow.getChildren())
        if (auto* key = dynamic_cast<juce::TextButton*>(child))
            key->setTooltip("The stem the editor works on: REC and the add keys act on it");
    stemNameLabel.setTooltip("The stem the editor works on: REC and the add keys act on it; click a lane in the "
                             "strip (or press 1-4) for another");
    beatField.setTooltip("The event's start in beats from the grid's first beat: type a number");
    barBack.setTooltip("Move the event one bar earlier");
    beatBack.setTooltip("Move the event one beat earlier");
    beatForward.setTooltip("Move the event one beat later");
    barForward.setTooltip("Move the event one bar later");
    activeToggle.setTooltip("Off: the event stays in the file but does not play");
    const char* const shapeTips[] = {"ORBIT: the stem circles; the tempo sets the laps",
                                     "CROSS: the stem hops from side to side, a hop per beat at x1",
                                     "RISE: the stem climbs and narrows",
                                     "SCAT: the stem hops to places the seed picks"};
    for (int i = 0; i < 4; ++i)
        shapeButtons[i].setTooltip(shapeTips[i]);
    shorterButton.setTooltip("The next shorter length (StemDeck's lengths)");
    longerButton.setTooltip("The next longer length");
    barsBox.setTooltip("The shot's length in bars");
    slowerButton.setTooltip("The next slower tempo");
    fasterButton.setTooltip("The next faster tempo");
    speedBox.setTooltip("The shot's speed as a note value: an ORBIT laps, a CROSS or SCAT hops, once per value");
    forwardButton.setTooltip("The shot runs forward");
    reverseButton.setTooltip("The shot runs backwards: ORBIT turns the other way, CROSS hops in reverse");
    newSeedButton.setTooltip("A new random seed: another pattern of the same shape");
    azimuthField.setTooltip("Direction in degrees, -180 to 180, 0 is the front: type a number");
    elevationField.setTooltip("Height in degrees, -90 to 90: type a number");
    widthField.setTooltip("Width in degrees: type a number");
    deletePathButton.setTooltip("Delete the recorded path; the start value stays");
    deleteEventButton.setTooltip("Delete the selected event");
    undoButton.setTooltip("Undo the last edit");
    redoButton.setTooltip("Redo the edit undone last");
    recButton.setTooltip("3D REC: record a path by dragging on the sphere or the width slider");
    snapButton.setTooltip("Snap recorded points to the grid, at the division beside it");
    snapBox.setTooltip("The snap division");
    widthSlider.setTooltip("With 3D REC armed: drag to record a width path");
    const char* const addTips[] = {"Add a shot at the playhead, on the selected stem",
                                   "Add a position at the playhead, on the selected stem",
                                   "Add a position reset (back home) at the playhead",
                                   "Add a width at the playhead, on the selected stem",
                                   "Add a width reset (back home) at the playhead"};
    for (int i = 0; i < 5; ++i)
        addButtons[i].setTooltip(addTips[i]);
}

void EventPanel::showShot(const a3t::Event& event)
{
    const auto shown = selectedEvent() != nullptr && event.type == a3t::EventType::shot;
    for (auto& button : shapeButtons)
        button.setVisible(shown);
    for (auto* c : std::initializer_list<juce::Component*>{&shapeCaption, &lengthCaption, &shorterButton, &barsBox,
                                                           &longerButton, &tempoCaption, &slowerButton, &speedBox,
                                                           &fasterButton, &forwardButton, &reverseButton,
                                                           &seedCaption, &seedLabel, &newSeedButton})
        c->setVisible(shown);
    if (!shown)
        return;
    shapeButtons[(int)event.shape].setToggleState(true, juce::dontSendNotification);
    barsBox.setSelectedId(choiceId(lengthChoices(), event.bars), juce::dontSendNotification);
    speedBox.setSelectedId(choiceId(speedChoices(), event.speed), juce::dontSendNotification);
    (event.reversed ? reverseButton : forwardButton).setToggleState(true, juce::dontSendNotification);
    seedLabel.setText(juce::String(event.seed), juce::dontSendNotification);
}

void EventPanel::showDirection(const a3t::Event& event)
{
    const auto shown = event.type == a3t::EventType::setpos;
    for (auto* c : std::initializer_list<juce::Component*>{&azimuthCaption, &azimuthField, &elevationCaption,
                                                           &elevationField})
        c->setVisible(shown);
    azimuthField.setText(numberText(event.azimuth), juce::dontSendNotification);
    elevationField.setText(numberText(event.elevation), juce::dontSendNotification);
}

void EventPanel::showWidth(const a3t::Event& event)
{
    const auto isWidth = event.type == a3t::EventType::setwidth;
    const auto hasPath = isWidth || event.type == a3t::EventType::setpos;
    widthCaption.setVisible(isWidth);
    widthField.setVisible(isWidth);
    widthField.setText(numberText(event.width), juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*>{&pathCaption, &pathLabel, &deletePathButton})
        c->setVisible(hasPath);
    pathLabel.setText(isWidth ? pathText(event.widthPath) : pathText(event.path), juce::dontSendNotification);
    deletePathButton.setEnabled(!(isWidth ? event.widthPath.empty() : event.path.empty()));
}

void EventPanel::showAvailability()
{
    const auto editable = canEdit();
    for (auto* c : std::initializer_list<juce::Component*>{
             &beatField, &barBack, &beatBack, &beatForward, &barForward, &activeToggle, &shorterButton, &longerButton,
             &barsBox, &slowerButton, &fasterButton, &speedBox, &forwardButton, &reverseButton, &newSeedButton,
             &azimuthField, &elevationField, &widthField, &deleteEventButton})
        c->setEnabled(editable);
    for (auto& button : shapeButtons)
        button.setEnabled(editable);
    if (!editable)
        deletePathButton.setEnabled(false);
    for (auto* label : {&beatField, &azimuthField, &elevationField, &widthField})
        label->setEditable(editable, editable, false);
    stemRow.setKeysEnabled(document != nullptr);
    for (auto& button : addButtons)
        button.setEnabled(canAdd());
    if (!canAdd() && recArmed())
        setRecArmed(false);
    recButton.setEnabled(canAdd());
    showWidthSliderEnabled(canAdd() && recArmed());
    undoButton.setEnabled(canAdd() && document->canUndo());
    redoButton.setEnabled(canAdd() && document->canRedo());
    // Without a selection only the stem (where to add) and the add keys remain.
    const auto shown = selectedEvent() != nullptr;
    for (auto* c : std::initializer_list<juce::Component*>{&activeToggle, &originLabel, &beatCaption, &beatField,
                                                           &barLabel, &barBack, &beatBack, &beatForward, &barForward,
                                                           &deleteEventButton})
        c->setVisible(shown);
}

juce::String EventPanel::shownText(Field field) const
{
    switch (field)
    {
    case Field::header: return header.getText();
    case Field::beat: return beatField.getText();
    case Field::bar: return barLabel.getText();
    case Field::origin: return originLabel.getText();
    case Field::shape:
        for (const auto& button : shapeButtons)
            if (button.getToggleState())
                return button.getButtonText();
        return {};
    case Field::bars: return barsBox.getText();
    case Field::speed: return speedBox.getText();
    case Field::direction: return reverseButton.getToggleState() ? "Reverse" : "Forward";
    case Field::seed: return seedLabel.getText();
    case Field::azimuth: return azimuthField.getText();
    case Field::elevation: return elevationField.getText();
    case Field::width: return widthField.getText();
    case Field::path: return pathLabel.getText();
    }
    return {};
}

bool EventPanel::isShown(Field field) const
{
    switch (field)
    {
    case Field::shape: return shapeButtons[0].isVisible();
    case Field::bars: return barsBox.isVisible();
    case Field::speed: return speedBox.isVisible();
    case Field::direction: return forwardButton.isVisible();
    case Field::seed: return seedLabel.isVisible();
    case Field::azimuth: return azimuthField.isVisible();
    case Field::elevation: return elevationField.isVisible();
    case Field::width: return widthField.isVisible();
    case Field::path: return pathLabel.isVisible();
    case Field::header:
    case Field::beat:
    case Field::bar:
    case Field::origin: return true;
    }
    return false;
}

void EventPanel::refuse(const juce::String& why)
{
    lastNotice = why;
    refresh();
}

void EventPanel::finish(const EventDocument::Edit& result)
{
    if (!result.ok())
        return refuse(result.error);
    lastNotice = {};
    refresh();
    if (onEdited)
        onEdited();
}

void EventPanel::edit(const std::function<void(a3t::Event&)>& change)
{
    if (!canEdit())
        return;
    const auto& original = *selectedEvent();
    auto changed = original;
    change(changed);
    if (changed == original)
        return refresh(); // a clamped key, or the value it already had: no step
    changed.origin = a3t::Origin::hand;
    finish(document->replaceEvent(document->selected(), std::move(changed)));
}

std::optional<double> EventPanel::numberIn(const juce::String& text)
{
    const auto trimmed = text.trim();
    if (trimmed.isEmpty() || !trimmed.containsOnly("0123456789.-+eE"))
    {
        refuse("Not a number: " + trimmed);
        return std::nullopt;
    }
    const auto value = trimmed.getDoubleValue();
    if (!std::isfinite(value))
    {
        refuse("Not a number: " + trimmed);
        return std::nullopt;
    }
    return value;
}

void EventPanel::chooseStem(int stemIndex)
{
    if (selectStem(stemIndex) && onStemSelected)
        onStemSelected(stem);
}

void EventPanel::setSelectedStem(int stemIndex)
{
    selectStem(stemIndex);
}

// The stem keys' rule: another stem clears an event selection that is not that stem's. False when
// nothing changed (no such stem, or the stem already selected).
bool EventPanel::selectStem(int stemIndex)
{
    if (stemIndex < 0 || stemIndex >= a3t::numStems || stemIndex == stem)
    {
        showStemKeys(); // a key pressed for nothing, or for the stem already on, stays as it was
        return false;
    }
    stem = stemIndex;
    if (const auto* event = selectedEvent(); event != nullptr && event->stem != stem)
        document->select(-1);
    lastNotice = {};
    showAll();
    return true;
}

void EventPanel::setStemTitles(std::array<juce::String, a3t::numStems> titles)
{
    stemTitles = std::move(titles);
    showStemKeys();
    showFields();
    resized();
    repaint();
}

const juce::TextButton& EventPanel::stemKey(int stemIndex) const
{
    return stemRow.key(stemIndex);
}

void EventPanel::enterBeat(const juce::String& text)
{
    if (!canEdit())
        return;
    if (const auto beat = numberIn(text))
        edit([beat](a3t::Event& e) { e.beat = *beat; });
}

void EventPanel::nudge(double beats)
{
    edit([beats](a3t::Event& e) { e.beat += beats; });
}

void EventPanel::setActive(bool active)
{
    edit([active](a3t::Event& e) { e.active = active; });
}

void EventPanel::chooseShape(a3t::Shape shape)
{
    edit([shape](a3t::Event& e) { e.shape = shape; });
}

void EventPanel::pressShotKey(stemevents::ShotKey key)
{
    edit([key](a3t::Event& e) {
        const auto shot = stemevents::afterKey({toMotion(e.shape), e.bars, e.reversed, e.speed}, key);
        e.shape = toFormat(shot.shape);
        e.bars = shot.lengthBars;
        e.reversed = shot.reversed;
        e.speed = shot.speed;
    });
}

void EventPanel::chooseBars(double bars)
{
    edit([bars](a3t::Event& e) { e.bars = bars; });
}

void EventPanel::chooseSpeed(a3t::NoteValue speed)
{
    edit([speed](a3t::Event& e) { e.speed = speed; });
}

void EventPanel::chooseElevationBase(std::optional<double> base)
{
    edit([base](a3t::Event& e) { e.elevBase = base ? std::optional<double>(std::clamp(*base, a3t::minElevationDegrees, a3t::maxElevationDegrees)) : std::nullopt; });
}

void EventPanel::chooseElevationDepth(std::optional<double> depth)
{
    edit([depth](a3t::Event& e) { e.elevDepth = depth ? std::optional<double>(std::clamp(*depth, a3t::minElevationDegrees, a3t::maxElevationDegrees)) : std::nullopt; });
}

void EventPanel::chooseElevationRate(std::optional<a3t::NoteValue> rate)
{
    edit([rate](a3t::Event& e) { e.elevRate = rate; });
}

void EventPanel::chooseElevationInvert(bool invert)
{
    edit([invert](a3t::Event& e) { e.elevInvert = invert; });
}

void EventPanel::pressNewSeed()
{
    edit([](a3t::Event& e) {
        auto& random = juce::Random::getSystemRandom();
        std::uint64_t seed = 0;
        while (seed == 0 || seed == e.seed)
            seed = (std::uint64_t)random.nextInt64();
        e.seed = seed;
    });
}

void EventPanel::enterAzimuth(const juce::String& text)
{
    if (!canEdit())
        return;
    if (const auto value = numberIn(text))
        edit([value](a3t::Event& e) { e.azimuth = wrapDegrees(*value); });
}

void EventPanel::enterElevation(const juce::String& text)
{
    if (!canEdit())
        return;
    if (const auto value = numberIn(text))
        edit([value](a3t::Event& e) { e.elevation = juce::jlimit(-90.0, 90.0, *value); });
}

void EventPanel::enterWidth(const juce::String& text)
{
    if (!canEdit())
        return;
    if (const auto value = numberIn(text))
        edit([value](a3t::Event& e) { e.width = juce::jlimit(a3t::minWidthDegrees, a3t::maxWidthDegrees, *value); });
}

void EventPanel::pressDeletePath()
{
    edit([](a3t::Event& e) {
        if (e.type == a3t::EventType::setwidth)
            e.widthPath.clear();
        else
            e.path.clear();
    });
}

void EventPanel::pressDeleteEvent()
{
    if (!canEdit())
        return;
    finish(document->eraseEvent(document->selected()));
}

a3t::Event EventPanel::newEventAtPlayhead(a3t::EventType type) const
{
    a3t::Event event;
    event.type = type;
    event.stem = stem;
    // As StemDeck places an event while the deck stands (EventRecorder's eventAtPlayhead with
    // quantize): on the nearest beat, never before the first.
    event.beat = std::max(0.0, std::round(*playheadBeat));
    event.origin = a3t::Origin::hand;
    const auto pose = a3t::poseAt(document->events(), stem, event.beat, {});
    event.azimuth = pose.azimuth;
    event.elevation = pose.elevation;
    event.width = pose.width;
    event.seed = (std::uint64_t)juce::Random::getSystemRandom().nextInt64();
    return event;
}

void EventPanel::pressAdd(a3t::EventType type)
{
    if (!canAdd())
        return;
    if (!playheadBeat)
        return refuse("No playhead beat to add at");
    const auto result = document->insertEvent(newEventAtPlayhead(type));
    if (result.ok())
        document->select(result.index);
    finish(result);
}

void EventPanel::pressUndo()
{
    if (!canAdd() || !document->undo())
        return;
    lastNotice = {};
    refresh();
    if (onEdited)
        onEdited();
}

void EventPanel::pressRedo()
{
    if (!canAdd() || !document->redo())
        return;
    lastNotice = {};
    refresh();
    if (onEdited)
        onEdited();
}

// A slider draws the same enabled or not; dimmed, it does not look like it would record.
void EventPanel::showWidthSliderEnabled(bool enabled)
{
    widthSlider.setEnabled(enabled);
    widthSlider.setAlpha(enabled ? 1.0f : disabledAlpha);
}

void EventPanel::pressRec()
{
    setRecArmed(!recArmed());
}

void EventPanel::setRecArmed(bool armed)
{
    armed = armed && canAdd();
    if (armed == recArmed())
        return;
    recButton.setToggleState(armed, juce::dontSendNotification);
    showWidthSliderEnabled(armed);
    if (onRecChanged)
        onRecChanged(armed);
}

std::optional<double> EventPanel::snapDivision() const
{
    if (!snapButton.getToggleState())
        return std::nullopt;
    return snapChoices()[(size_t)(snapBox.getSelectedId() - choiceIdBase)];
}

void EventPanel::chooseSnap(std::optional<double> division)
{
    if (division)
    {
        const auto choices = snapChoices();
        const auto found = std::find(choices.begin(), choices.end(), *division);
        if (found == choices.end())
            return;
        snapBox.setSelectedId(choiceIdBase + (int)(found - choices.begin()), juce::dontSendNotification);
    }
    snapButton.setToggleState(division.has_value(), juce::dontSendNotification);
    if (onSnapChanged)
        onSnapChanged(division);
}

void EventPanel::setShownWidth(double width)
{
    if (!draggingWidth)
        widthSlider.setValue(width, juce::dontSendNotification);
}

void EventPanel::dragWidth(Gesture gesture, double width)
{
    if (!recArmed())
        return;
    if (gesture == Gesture::begin)
        draggingWidth = true;
    else if (!draggingWidth)
        return;
    if (gesture == Gesture::end)
        draggingWidth = false;
    if (onWidthGesture)
        onWidthGesture(gesture, width);
}

void EventPanel::showNotice(const juce::String& text)
{
    lastNotice = text;
    refresh();
}

void EventPanel::paint(juce::Graphics& g)
{
    g.fillAll(style.panel);
    // A tile is a well with an outline, as the fields are.
    const auto corner = (float)header.getHeight() / titleUnits * tileCornerUnits;
    for (const auto& t : tiles)
    {
        if (!t.caption.isVisible())
            continue;
        const auto area = t.bounds.toFloat();
        g.setColour(style.background);
        g.fillRoundedRectangle(area, corner);
        g.setColour(style.outline);
        g.drawRoundedRectangle(area.reduced(tileOutlineThickness / 2.0f), corner, tileOutlineThickness);
    }
    if (selectedEvent() == nullptr)
        return;
    // The stem's identity beside the header: its colour, as in the strip and the sphere.
    const auto line = header.getBounds().toFloat();
    const auto mark = line.getHeight() * stemMarkShare;
    g.setColour(style.stem(stem));
    g.fillRect(line.withX(line.getX() - mark * 2.0f).withWidth(mark));
}

juce::StringArray EventPanel::tileTitles() const
{
    juce::StringArray titles;
    for (const auto& t : tiles)
        if (t.caption.isVisible())
            titles.add(t.caption.getText());
    return titles;
}

juce::Rectangle<int> EventPanel::tileBounds(const juce::String& title) const
{
    for (const auto& t : tiles)
        if (t.caption.isVisible() && t.caption.getText() == title)
            return t.bounds;
    return {};
}

// A tile shows while any of its controls does; none while the panel lays out in rows.
void EventPanel::showTiles()
{
    for (auto& t : tiles)
    {
        const auto shown = tiledLayout && std::any_of(t.members.begin(), t.members.end(),
                                                      [](const juce::Component* c) { return c->isVisible(); });
        t.caption.setVisible(shown);
    }
}

void EventPanel::resized()
{
    auto area = getLocalBounds();
    const auto gap = juce::jmax(2, juce::roundToInt((float)getHeight() / rowCount * gapShare));
    area.reduce(gap * 2, gap);
    // The rows share what the margins leave, so the last one is as tall as the others.
    const auto line = area.getHeight() / rowCount;
    look->scale = style.scale;
    // Narrow (the deck's popup) in rows, else in tiles.
    const auto tiledNow = line > 0 && (float)getWidth() >= compactWidthInRows * (float)line;
    if (tiledNow != tiledLayout)
    {
        tiledLayout = tiledNow;
        showFaces();
    }
    // Tiled, the host's strip lanes choose the stem: SELECTED names it instead of keying it.
    stemRow.setVisible(!tiledLayout);
    stemNameLabel.setVisible(tiledLayout);
    tile(Slot::host).members.clear();
    if (holdsHostKeys())
    {
        hostKeys->setVisible(tiledLayout);
        tile(Slot::host).members.push_back(hostKeys);
    }
    if (tiledLayout)
        layTiles(getLocalBounds().reduced(gap));
    else
        layRows(area, line, gap);
    showTiles();
}

void EventPanel::layTiles(juce::Rectangle<int> area)
{
    auto units = titleUnits;
    for (const auto rows : keyRowsPerTileRow)
        units += tileGapUnits + captionUnits + 2.0f * paddingUnits + (float)rows + (float)(rows - 1) * keyGapUnits;
    const auto unit = (float)area.getHeight() / units;
    const auto px = [unit](float count) { return juce::roundToInt(count * unit); };
    const auto gap = juce::jmax(1, px(keyGapUnits));

    const auto font = juce::FontOptions(unit * fontShare * style.scale);
    for (auto* label : {&stemCaption, &beatCaption, &seedCaption, &azimuthCaption, &elevationCaption, &barLabel,
                        &originLabel, &seedLabel, &pathLabel, &beatField, &azimuthField, &elevationField, &widthField,
                        &noticeLabel, &recWidthCaption})
        label->setFont(font);
    stemNameLabel.setFont(font.withStyle("Bold"));
    header.setFont(juce::FontOptions(unit * titleUnits * headerFontShare * style.scale, juce::Font::bold));
    const auto captionHeight = px(captionUnits);
    for (auto& t : tiles)
        t.caption.setFont(juce::FontOptions((float)captionHeight * captionFontShare * style.scale, juce::Font::bold));
    // The rows' own captions that a tile's caption says already.
    for (auto* c : {&shapeCaption, &lengthCaption, &tempoCaption, &widthCaption, &pathCaption})
        c->setBounds({});

    auto title = area.removeFromTop(px(titleUnits));
    header.setBounds(title.removeFromLeft(juce::roundToInt((float)title.getWidth() * headerWidthShare))
                         .withTrimmedLeft(gap * 2));
    noticeLabel.setBounds(title.withTrimmedLeft(gap));

    const auto tileGap = px(tileGapUnits);
    std::array<juce::Rectangle<int>, keyRowsPerTileRow.size()> tileRows;
    for (size_t r = 0; r < tileRows.size(); ++r)
    {
        const auto rows = keyRowsPerTileRow[r];
        area.removeFromTop(tileGap);
        const auto height = px(captionUnits + 2.0f * paddingUnits + (float)rows + (float)(rows - 1) * keyGapUnits);
        tileRows[r] = r + 1 == tileRows.size() ? area : area.removeFromTop(height);
    }
    const auto column = (float)(area.getWidth() - tileGap * (tileColumns - 1)) / (float)tileColumns;
    const auto pad = px(paddingUnits);
    // The tile's bounds, its caption, then its rows of keys.
    const auto place = [&](Slot slot, size_t row, int first, int span) {
        auto& t = tile(slot);
        const auto left = area.getX() + juce::roundToInt((float)first * (column + (float)tileGap));
        const auto right = area.getX() + juce::roundToInt((float)(first + span) * (column + (float)tileGap) - (float)tileGap);
        t.bounds = tileRows[row].withLeft(left).withRight(right);
        auto inner = t.bounds.reduced(pad);
        t.caption.setBounds(inner.removeFromTop(captionHeight));
        const auto count = keyRowsPerTileRow[row];
        const auto height = (inner.getHeight() - gap * (count - 1)) / count;
        std::vector<juce::Rectangle<int>> keys;
        for (int k = 0; k < count; ++k)
        {
            keys.push_back(inner.removeFromTop(height));
            inner.removeFromTop(gap);
        }
        return keys;
    };

    const auto selected = place(Slot::selected, 0, 0, 2);
    stemRow.setBounds({});
    layRow(selected[0], {{&stemCaption, 1.0f}, {&stemNameLabel, (float)StemKeys::count}}, gap);
    layRow(selected[1], {{&beatCaption, 0.9f}, {&beatField, 1.0f}, {&barLabel, 1.0f}, {&activeToggle, 1.5f},
                         {&originLabel, 1.0f}},
           gap);
    const auto time = place(Slot::time, 0, 2, 1);
    layRow(time[0], {{&barBack, 1.0f}, {&barForward, 1.0f}}, gap);
    layRow(time[1], {{&beatBack, 1.0f}, {&beatForward, 1.0f}}, gap);
    // A shot, a pos set or a width set: one set is visible, in the same tiles.
    const auto type = place(Slot::type, 0, 3, 1);
    layRow(type[0], {{&shapeButtons[0], 1.0f}, {&shapeButtons[1], 1.0f}}, gap);
    layRow(type[1], {{&shapeButtons[2], 1.0f}, {&shapeButtons[3], 1.0f}}, gap);
    layRow(type[0], {{&azimuthCaption, 1.0f}, {&azimuthField, 1.0f}}, gap);
    layRow(type[1], {{&elevationCaption, 1.0f}, {&elevationField, 1.0f}}, gap);
    layRow(type[0], {{&widthField, 1.0f}, {nullptr, 1.0f}}, gap);
    const auto more = place(Slot::typeMore, 1, 0, 1);
    layRow(more[0], {{&shorterButton, 1.0f}, {&barsBox, 1.0f}, {&longerButton, 1.0f}}, gap);
    layRow(more[1], {{&slowerButton, 1.0f}, {&speedBox, 1.0f}, {&fasterButton, 1.0f}}, gap);
    layRow(more[0], {{&pathLabel, 1.0f}}, gap);
    layRow(more[1], {{&deletePathButton, 1.0f}, {nullptr, 0.5f}}, gap);
    const auto direction = place(Slot::direction, 1, 1, 1);
    layRow(direction[0], {{&forwardButton, 1.0f}, {&reverseButton, 1.0f}}, gap);
    layRow(direction[1], {{&newSeedButton, 1.2f}, {&seedCaption, 0.6f}, {&seedLabel, 1.2f}}, gap);
    const auto add = place(Slot::add, 1, 2, 2);
    layRow(add[0], {{&addButtons[0], 1.0f}, {&addButtons[1], 1.0f}, {&addButtons[2], 1.0f}}, gap);
    layRow(add[1], {{&addButtons[3], 1.0f}, {&addButtons[4], 1.0f}, {nullptr, 1.0f}}, gap);
    // A host tile (A³ Tunes: LISTEN) takes RECORD's third column.
    const auto host = holdsHostKeys();
    const auto record = place(Slot::record, 2, 0, host ? 2 : 3);
    layRow(record[0], {{&recButton, 1.2f}, {&snapButton, 0.8f}, {&snapBox, 0.7f}, {&recWidthCaption, 0.6f},
                       {&widthSlider, 3.0f}},
           gap);
    widthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, px(2.0f), record[0].getHeight());
    const auto edit = place(Slot::edit, 2, host ? 2 : 3, 1);
    layRow(edit[0], {{&undoButton, 1.0f}, {&redoButton, 1.0f}, {&deleteEventButton, 1.0f}}, gap);
    if (host)
        hostKeys->setBounds(place(Slot::host, 2, 3, 1)[0]);
    else
        tile(Slot::host).bounds = {};
}

void EventPanel::layRows(juce::Rectangle<int> area, int line, int gap)
{
    // The deck's popup: the Length and Tempo captions give their room to the keys and boxes; the
    // boxes still say "4 bar" and "x1".
    const auto font = juce::FontOptions((float)line * fontShare * style.scale);
    for (auto* label : {&stemCaption, &beatCaption, &shapeCaption, &lengthCaption, &tempoCaption, &seedCaption,
                        &azimuthCaption, &elevationCaption, &widthCaption, &pathCaption, &barLabel, &originLabel,
                        &seedLabel, &pathLabel, &beatField, &azimuthField, &elevationField, &widthField, &noticeLabel,
                        &recWidthCaption})
        label->setFont(font);
    header.setFont(juce::FontOptions((float)line * headerFontShare * style.scale, juce::Font::bold));

    stemNameLabel.setBounds({});
    const auto next = [&] { return area.removeFromTop(line).reduced(0, gap / 2); };
    header.setBounds(next().withTrimmedLeft(gap * 2));
    noticeLabel.setBounds(next());
    layRow(next(),
           {{&stemCaption, 1.0f}, {&stemRow, stemKeyWeight * (float)StemKeys::count}, {&activeToggle, 1.4f},
            {&originLabel, 1.2f}},
           gap);
    layRow(next(),
           {{&beatCaption, 1.0f}, {&beatField, 1.4f}, {&barLabel, 1.2f}, {&barBack, 1.0f}, {&beatBack, 0.8f},
            {&beatForward, 0.8f}, {&barForward, 1.0f}},
           gap);

    const auto typeRow1 = next(), typeRow2 = next(), typeRow3 = next();
    layRow(typeRow1, {{&shapeCaption, 1.0f}, {&shapeButtons[0], 1.0f}, {&shapeButtons[1], 1.0f},
                      {&shapeButtons[2], 1.0f}, {&shapeButtons[3], 1.0f}},
           gap);
    lengthCaption.setBounds({});
    tempoCaption.setBounds({});
    layRow(typeRow2, {{&shorterButton, 1.0f}, {&barsBox, 1.6f}, {&longerButton, 1.0f}, {&slowerButton, 1.0f},
                      {&speedBox, 1.4f}, {&fasterButton, 1.0f}},
           gap);
    layRow(typeRow3, {{nullptr, 1.0f}, {&forwardButton, 1.0f}, {&reverseButton, 1.0f}, {&seedCaption, 0.7f},
                      {&seedLabel, 2.0f}, {&newSeedButton, 1.1f}},
           gap);
    // A setpos or setwidth uses the same rows as a shot; only one set is visible.
    layRow(typeRow1, {{&azimuthCaption, 1.0f}, {&azimuthField, 1.0f}, {&elevationCaption, 1.0f},
                      {&elevationField, 1.0f}, {nullptr, 1.0f}},
           gap);
    layRow(typeRow1, {{&widthCaption, 1.0f}, {&widthField, 1.0f}, {nullptr, 3.0f}}, gap);
    layRow(typeRow2, {{&pathCaption, 1.0f}, {&pathLabel, 2.5f}, {&deletePathButton, 1.2f}, {nullptr, 0.3f}}, gap);

    layRow(next(), {{&recButton, 1.4f}, {&snapButton, 0.8f}, {&snapBox, 0.8f}, {nullptr, 0.2f}, {&recWidthCaption, 0.7f},
                    {&widthSlider, 2.6f}},
           gap);
    widthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, line * 2, line - gap);
    layRow(next(), {{&deleteEventButton, 1.4f}, {nullptr, 1.6f}, {&undoButton, 1.0f}, {&redoButton, 1.0f}}, gap);
    layRow(next(), {{&addButtons[0], 1.0f}, {&addButtons[1], 1.0f}, {&addButtons[2], 1.0f}, {&addButtons[3], 1.0f},
                    {&addButtons[4], 1.0f}},
           gap);
}

void EventPanel::setHostTile(const juce::String& caption, juce::Component* keys)
{
    if (holdsHostKeys() && hostKeys != keys)
        removeChildComponent(hostKeys);
    hostKeys = keys;
    tile(Slot::host).caption.setText(caption, juce::dontSendNotification);
    if (keys != nullptr)
        addChildComponent(keys);
    resized();
    repaint();
}

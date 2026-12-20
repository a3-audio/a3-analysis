// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "EventDocument.h"

#include <EditorStyle.h>
#include <StemKeys.h>
#include <StemEvents.h>
#include <a3t/Model.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

// The editor of the selected event, on the stem chosen by the row of stem keys: its beat, ACTIVE and origin, and per type the shot (shape,
// length, tempo, direction, seed), the start direction or the width, and the path. Adds any type at
// the playhead and deletes an event or its path; Undo and Redo. Every edit goes through the
// EventDocument, which refuses what the format or StemDeck refuse; a refusal is shown, nothing
// changes. The values and steps are StemDeck's (motionlite, stemevents), and an edit makes the
// event a hand one, as StemDeck's own edits do. Without a track or a beat grid nothing edits and the
// panel says why: events are in beats, and there is no silent fallback to seconds.
// The REC row arms 3D REC (red when armed), turns snapping of recorded points on the grid on or off
// (1/4, 1/8, 1/16; off by default), and holds the width slider REC records a width path with. The
// panel only says what was chosen; SphereRec in the window records.
// Moved from A³ Tunes (2026-11-29) for StemDeck and Tunes alike: colours come from the owner's
// EditorStyle, every size from the panel's own height (ten rows) and width; a text that would not
// fit its control on one line is set smaller, never clipped.
// Wide (A³ Tunes, the mockup of 2026-12-06), the same controls sit in captioned tiles, their faces
// in capitals: SELECTED (the stem keys, the start, ACTIVE), TIME, the type's tiles (a shot: SHAPE,
// LENGTH AND TEMPO, DIRECTION AND SEED; a pos set: POSITION and PATH; a width set: WIDTH and PATH),
// ADD AT PLAYHEAD, RECORD and EDIT. A tile shows while any of its controls does. Every control
// carries a tooltip; it shows where the host has a juce::TooltipWindow.
class EventPanel : public juce::Component
{
public:
    enum class Field
    {
        header,
        beat,
        bar,
        origin,
        shape,
        bars,
        speed,
        direction,
        seed,
        azimuth,
        elevation,
        width,
        path
    };

    // The style outlives the panel (its owner holds both).
    explicit EventPanel(const EditorStyle&);
    ~EventPanel() override;

    // After the owner changed the style: the controls take its colours and sizes again.
    void styleChanged();

    // nullptr: no track. The document outlives the panel's use of it (the window owns both).
    void setDocument(EventDocument*, bool hasGrid);
    void setPlayheadBeat(std::optional<double>);
    void setBeatsPerBar(int);
    // Shows the document's selection again (after a selection or an edit made elsewhere).
    void refresh();

    // After every edit the panel made in the document.
    std::function<void()> onEdited;

    // Why nothing can be edited (no track, no grid); empty when the panel works.
    juce::String reason() const;
    // The last refused edit; cleared by the next accepted one.
    juce::String notice() const { return lastNotice; }
    bool canAdd() const;
    bool canEdit() const;
    // The stem the editor works on (plan 11, Task 5.5): a row of stem keys, exactly one on at all
    // times. The sphere shows it in full, REC and the add keys act on it. Selecting an event (the
    // owner selects in the document, then calls refresh) selects the event's stem; a key for
    // another stem clears an event selection of a different stem. A key selects, it never moves
    // an event. setSelectedStem is the owner's call (the same rule, nothing heard); onStemSelected
    // hears what the panel changed itself, a key or a selection on another stem.
    void setSelectedStem(int stem);
    int selectedStem() const { return stem; }
    std::function<void(int stem)> onStemSelected;
    // A title per stem from the host's file, shown on its key and in the header; an empty one
    // shows the number. The panel names no stem itself.
    void setStemTitles(std::array<juce::String, a3t::numStems>);
    const juce::TextButton& stemKey(int stemIndex) const;
    // The same as selectedStem (the older name).
    int shownStem() const { return stem; }

    juce::String shownText(Field) const;
    bool isShown(Field) const;
    juce::Rectangle<int> reasonArea() const { return noticeLabel.getBounds(); }

    // What the controls do, callable from a test. chooseStem is a stem key.
    void chooseStem(int stemIndex);
    void enterBeat(const juce::String&);
    void nudge(double beats);
    void setActive(bool);
    void chooseShape(a3t::Shape);
    void pressShotKey(stemevents::ShotKey);
    void chooseBars(double);
    void chooseSpeed(a3t::NoteValue);
    // The shot's height modulation: nullopt is the shape's own; depth and base stay within 0..90, the rate is a note value.
    void chooseElevationBase(std::optional<double>);
    void chooseElevationDepth(std::optional<double>);
    void chooseElevationRate(std::optional<a3t::NoteValue>);   // unset: one wave across the shot
    void chooseElevationInvert(bool);
    void pressNewSeed();
    void enterAzimuth(const juce::String&);
    void enterElevation(const juce::String&);
    void enterWidth(const juce::String&);
    void pressDeletePath();
    void pressDeleteEvent();
    void pressAdd(a3t::EventType);
    void pressUndo();
    void pressRedo();

    // 3D REC and its snap; the division in beats (1/4 note = 1 beat), nullopt: free.
    bool recArmed() const { return recButton.getToggleState(); }
    void pressRec();
    void setRecArmed(bool);
    std::optional<double> snapDivision() const;
    void chooseSnap(std::optional<double> divisionBeats);
    static std::vector<double> snapChoices(); // 1/4, 1/8, 1/16 in beats
    juce::Rectangle<int> recArea() const { return recButton.getBounds(); }
    std::function<void(bool armed)> onRecChanged;
    std::function<void(std::optional<double>)> onSnapChanged;

    // The width slider, a REC control: a drag is one gesture (begin, moves, end) of widths.
    enum class Gesture
    {
        begin,
        move,
        end
    };
    std::function<void(Gesture, double width)> onWidthGesture;
    // The shown stem's width at the playhead, while nobody drags the slider.
    void setShownWidth(double);
    void dragWidth(Gesture, double width); // what the slider does, callable from a test
    // A message from elsewhere (REC stopped at a limit, a refused save), shown as a refusal is.
    void showNotice(const juce::String&);

    // StemDeck's one-shot lengths (bars) and tempo steps, shortest first.
    static std::vector<double> lengthChoices();
    static std::vector<a3t::NoteValue> speedChoices();   // every note value, in order of length

    void paint(juce::Graphics&) override;
    void resized() override;

    // The panel is ten rows tall: a row is its height, less the margins, in ten.
    static constexpr int rowCount = 10;

    // Wide enough (A³ Tunes), the controls sit in captioned tiles as in the mockup of 2026-12-06;
    // narrow (the deck's popup), in the rows above. The shown tiles' captions in reading order, and
    // where a tile is; empty when not tiled or no such tile is shown.
    bool tiled() const { return tiledLayout; }
    juce::StringArray tileTitles() const;
    juce::Rectangle<int> tileBounds(const juce::String& title) const;
    // A host's own keys in a tile after EDIT (A³ Tunes: LISTEN). The panel takes `keys` as its
    // child and shows it only while tiled; the host takes it back (another parent) when it wants it
    // elsewhere. nullptr: no host tile (the keys are removed from the panel).
    void setHostTile(const juce::String& caption, juce::Component* keys);

private:
    class Look;

    // The tiles in reading order (three rows of the mockup's four columns).
    enum class Slot
    {
        selected,
        time,
        type,
        typeMore,
        direction,
        add,
        record,
        edit,
        host
    };
    static constexpr int slotCount = 9;
    struct Tile
    {
        juce::Label caption;
        juce::Rectangle<int> bounds;
        std::vector<juce::Component*> members; // shown while any of these is
    };

    const a3t::Event* selectedEvent() const;
    bool selectStem(int stemIndex);
    void showAll();
    void showStemKeys();
    juce::String stemLabel(int stemIndex) const;
    void applyColours();
    void fitTexts();
    void edit(const std::function<void(a3t::Event&)>& change);
    void finish(const EventDocument::Edit&);
    void refuse(const juce::String&);
    void showFields();
    void showShot(const a3t::Event&);
    void showDirection(const a3t::Event&);
    void showWidth(const a3t::Event&);
    void showAvailability();
    void showWidthSliderEnabled(bool);
    std::optional<double> numberIn(const juce::String&);
    a3t::Event newEventAtPlayhead(a3t::EventType) const;
    void layRows(juce::Rectangle<int> area, int line, int gap);
    void layTiles(juce::Rectangle<int> area);
    void showFaces();
    void showTiles();
    void setTileCaptions(const a3t::Event*);
    void giveTooltips();
    Tile& tile(Slot slot) { return tiles[(size_t)slot]; }
    const Tile& tile(Slot slot) const { return tiles[(size_t)slot]; }

    const EditorStyle& style;
    std::unique_ptr<Look> look;
    EventDocument* document = nullptr;
    bool grid = false;
    std::optional<double> playheadBeat;
    int beatsPerBar = 4;
    int stem = 0;
    juce::String lastNotice;

    juce::Label header, noticeLabel;
    juce::Label stemCaption{{}, "Stem"}, beatCaption{{}, "Beat"};
    StemKeys stemRow{style};
    juce::Label stemNameLabel; // tiled: the stem by name, chosen by the host's strip lanes
    std::array<juce::String, a3t::numStems> stemTitles;
    juce::Label beatField, barLabel, originLabel;
    juce::TextButton barBack{"-1 bar"}, beatBack{"-1"}, beatForward{"+1"}, barForward{"+1 bar"};
    juce::ToggleButton activeToggle{"Active"};

    // shot
    juce::Label shapeCaption{{}, "Shape"}, lengthCaption{{}, "Length"}, tempoCaption{{}, "Tempo"},
        seedCaption{{}, "Seed"};
    juce::TextButton shapeButtons[4];
    juce::TextButton shorterButton{"Shorter"}, longerButton{"Longer"}, slowerButton{"Slower"}, fasterButton{"Faster"};
    juce::ComboBox barsBox, speedBox;
    juce::TextButton forwardButton{"Forward"}, reverseButton{"Reverse"};
    juce::Label seedLabel;
    juce::TextButton newSeedButton{"New seed"};

    // setpos, setwidth
    juce::Label azimuthCaption{{}, "Azimuth"}, elevationCaption{{}, "Elevation"}, widthCaption{{}, "Width"},
        pathCaption{{}, "Path"};
    juce::Label azimuthField, elevationField, widthField, pathLabel;
    juce::TextButton deletePathButton{"Delete path"};

    juce::TextButton deleteEventButton{"Delete event"}, undoButton{"Undo"}, redoButton{"Redo"};

    // REC row
    juce::TextButton recButton{juce::String::fromUTF8("\xe2\x97\x8f 3D REC")};
    juce::TextButton snapButton{"Snap"};
    juce::ComboBox snapBox;
    juce::Label recWidthCaption{{}, "Width"};
    juce::Slider widthSlider{juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight};
    bool draggingWidth = false;
    juce::TextButton addButtons[5];

    std::array<Tile, slotCount> tiles;
    juce::Component* hostKeys = nullptr;
    bool holdsHostKeys() const { return hostKeys != nullptr && hostKeys->getParentComponent() == this; }
    bool tiledLayout = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EventPanel)
};

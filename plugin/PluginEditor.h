// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#pragma once

// The editor, drawn as a hardware front panel on a fixed 1480 x 941 design
// grid that is scaled to the window:
//   top rail    vent, output level meter, power lamp
//   programmer  brand, balance joystick, volume, LCD with the preset and its
//               buttons, part and partial selection, structure
//   tabs        TONE | LFO | WG | TVF | TVA | EFFECTS | PERFORM
//   deck        one bank of faders for the selected part, partial and tab,
//               and a strip with the envelope, the structure and the tuning
//   keyboard    C2..C7
// A control that does nothing in the current context is dimmed (waveform on
// a P partial, ring mix in Classic mode, ...).

#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "PresetManager.h"

class DonaldD500Processor;

namespace dd500::ui {

// Colours and fonts, in one place. Sizes are CSS pixels of the design.
struct Theme {
    static const juce::Colour text, textDim, caption, blue, blueBright, blueLine, lcd, lcdDim, readout, deck, panel;
    static juce::Font font(float px, int style = juce::Font::plain, float kerning = 0.0f);
    static juce::Font mono(float px);
};

class LookAndFeel final : public juce::LookAndFeel_V4 {
public:
    LookAndFeel();
    void drawLinearSlider(juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                          juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius(juce::Slider&) override { return 16; }
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end,
                          juce::Slider&) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;
    juce::Font getPopupMenuFont() override;
    // Menus open inside the editor, not as windows of their own: a host that
    // runs the plugin in another process (GarageBand) shows such windows
    // late or not at all and passes no click to a submenu's.
    juce::Component* getParentComponentForMenuOptions(const juce::PopupMenu::Options&) override;
    void drawCallOutBoxBackground(juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
};

// A push button with a lamp bar above its caption.
class LedButton final : public juce::Button {
public:
    explicit LedButton(const juce::String& text);
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    // A right click is for the context menu, not a press.
    void mouseDown(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
};

// An invisible button over a part of the painted panel (the brand).
class ClickArea final : public juce::Button {
public:
    ClickArea() : Button({}) {}
    void paintButton(juce::Graphics&, bool, bool) override {}
};

// The value of a choice parameter in a small display; a click opens the list.
class Readout final : public juce::Component, public juce::SettableTooltipClient {
public:
    std::function<void()> onClick;
    void setText(const juce::String& text);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    juce::String text_;
};

// One parameter: a fader with its caption and value, a lamp button for a
// switch, or (kKnob) a knob with the value beside it.
class ParamControl final : public juce::Component {
public:
    enum class Style { kAuto, kKnob, kLed };
    ParamControl(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& caption,
                 Style style = Style::kAuto);
    void resized() override;
    // A right click anywhere on the control opens the MIDI learn menu.
    void mouseDown(const juce::MouseEvent&) override;
    const juce::String& parameterId() const noexcept { return id_; }
    juce::String parameterName() const { return name_; }
    void setActive(bool active);

private:
    juce::String id_, name_;
    Style style_;
    juce::Label caption_;
    std::unique_ptr<juce::Slider> slider_;
    std::unique_ptr<LedButton> button_;
    std::unique_ptr<Readout> readout_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonAttachment_;
    std::unique_ptr<juce::ParameterAttachment> readoutAttachment_;
};

// The structure of one tone as a signal map; a click on a number picks one.
class StructurePicker final : public juce::Component, public juce::SettableTooltipClient {
public:
    StructurePicker(juce::AudioProcessorValueTreeState& apvts, const juce::String& id);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    const juce::String& parameterId() const noexcept { return id_; }
    int selected() const noexcept { return value_; }

private:
    juce::Rectangle<float> cell(int index) const;

    juce::String id_;
    int value_ = 1;
    std::unique_ptr<juce::ParameterAttachment> attachment_;
};

// Draws an envelope from its time and level parameters, polling them.
class EnvelopeView final : public juce::Component, private juce::Timer {
public:
    // times: ids of T1..Tn (panel 0..100). levels: ids of the targets of
    // T1..T(n-1), the last being the sustain; endLevel: target of Tn (empty: 0);
    // startLevel: empty starts at 0.
    EnvelopeView(juce::AudioProcessorValueTreeState& apvts, juce::String name, juce::StringArray times,
                 juce::StringArray levels, juce::String startLevel, juce::String endLevel, bool bipolar);
    void paint(juce::Graphics&) override;

private:
    void timerCallback() override;
    std::vector<float> read() const;

    juce::AudioProcessorValueTreeState& apvts_;
    juce::String name_;
    juce::StringArray times_, levels_;
    juce::String start_, end_;
    bool bipolar_;
    std::vector<float> last_;
};

// The two balances on one stick: up/down Upper against Lower, left/right
// partial 1 against partial 2 of the tone being edited.
class Joystick final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit Joystick(juce::AudioProcessorValueTreeState& apvts);
    void setTone(const juce::String& prefix);   // "u_" or "l_"
    void setVerticalActive(bool active);         // the tone balance only counts in Dual mode
    juce::StringArray parameterIds() const { return {"toneBalance", "u_balance", "l_balance"}; }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

private:
    void moveTo(juce::Point<float> position);

    juce::AudioProcessorValueTreeState& apvts_;
    float x_ = 50.0f, y_ = 50.0f;   // panel values 0..100
    bool verticalActive_ = true, dragging_ = false;
    std::unique_ptr<juce::ParameterAttachment> xAttachment_, yAttachment_;
};

struct GroupSpec {
    juce::String title;
    std::vector<std::pair<juce::String, juce::String>> controls;   // id, caption
};

// The banks: patch-wide, per tone ("u_", "l_") and per partial ("u_p1_", ...).
std::vector<GroupSpec> performGroups();
std::vector<GroupSpec> effectsGroups();
std::vector<GroupSpec> effects2Groups();
std::vector<GroupSpec> toneGroups(const juce::String& tone);
std::vector<GroupSpec> lfoGroups(const juce::String& tone);
std::vector<GroupSpec> wgGroups(const juce::String& partial);
std::vector<GroupSpec> tvfGroups(const juce::String& partial);
std::vector<GroupSpec> tvaGroups(const juce::String& partial);

// One bank of faders: groups side by side, each as wide as its controls need.
class Page final : public juce::Component {
public:
    Page(juce::AudioProcessorValueTreeState& apvts, const std::vector<GroupSpec>& groups);
    void paint(juce::Graphics&) override;
    void resized() override;
    void collectControls(std::map<juce::String, ParamControl*>& out);

private:
    struct Group {
        juce::String title;
        std::vector<std::unique_ptr<ParamControl>> controls;
        juce::Rectangle<int> bounds;
    };
    std::vector<Group> groups_;
};

enum Tab { kTabTone = 0, kTabLfo, kTabWg, kTabTvf, kTabTva, kTabEffects, kTabEffects2, kTabPerform, kNumTabs };

class PageTabs final : public juce::Component {
public:
    std::function<void(int)> onSelect;
    void setSelected(int tab);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> cell(int tab) const;
    int selected_ = kTabTone;
};

// The LCD with the preset, its two step buttons and the memory buttons below.
class PresetBar final : public juce::Component, private juce::ChangeListener {
public:
    explicit PresetBar(DonaldD500Processor& proc);
    ~PresetBar() override;
    juce::String selectedName() const { return name_; }
    void setInfo(const juce::String& text);   // the LCD's second line
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void refresh();   // reads the user presets again; the current one stays current
    int numEntries() const noexcept { return static_cast<int>(entries_.size()); }
    void select(int index);

    struct Entry {
        juce::String name, category;
        int factoryIndex = -1;   // >= 0: factory program
        juce::File file;         // user preset
    };
    const std::vector<Entry>& entries() const noexcept { return entries_; }
    int current() const noexcept { return current_; }
    std::function<void()> onBrowse;   // PATCH or a click on the LCD
    std::function<void()> onChange;   // another preset or another list
    void updateHistory();             // the lamps and the dimming of UNDO, REDO, A and B

private:
    void step(int delta);
    void show(int index);   // what the LCD says, without loading anything
    // Follows a program change that did not come from this bar (MIDI, host).
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    int entryForProgram(int program) const;   // -1 if none
    void save();
    void load();
    juce::Rectangle<int> lcdBounds() const;

    DonaldD500Processor& proc_;
    std::vector<Entry> entries_;
    int current_ = 0;
    juce::String name_{"Init"}, number_, info_;
    juce::ArrowButton prev_, next_;
    LedButton patch_{"PATCH"}, save_{"SAVE"}, load_{"LOAD"}, samples_{"SAMPLES"};
    LedButton undo_{"UNDO"}, redo_{"REDO"}, a_{"A"}, b_{"B"}, copy_{"COPY"};
    std::unique_ptr<juce::FileChooser> chooser_;
};

// The preset browser, over the faders while it is open (the keys stay free to
// try a sound): categories, a search field and the presets with a star each.
// A component of the editor, not a window, for the reason the menus are.
class PresetBrowser final : public juce::Component, private juce::ListBoxModel, private juce::KeyListener {
public:
    PresetBrowser(DonaldD500Processor& proc, PresetBar& bar);
    void open();
    void close();
    void setSearch(const juce::String& text);
    void setCategory(const juce::String& category);   // "All", "Favorites" or a preset's category
    juce::StringArray shownNames() const;
    bool isFavorite(int entry) const;
    void toggleFavorite(int entry);
    void sync();   // marks the bar's current preset in the list
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;   // the word for an empty list
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    struct Categories final : juce::ListBoxModel {
        explicit Categories(PresetBrowser& b) : browser(b) {}
        int getNumRows() override { return names.size(); }
        void paintListBoxItem(int row, juce::Graphics&, int w, int h, bool selected) override;
        juce::String getNameForRow(int row) override { return names[row]; }
        void selectedRowsChanged(int row) override;
        PresetBrowser& browser;
        juce::StringArray names;
    };
    int getNumRows() override { return static_cast<int>(shown_.size()); }
    void paintListBoxItem(int row, juce::Graphics&, int w, int h, bool selected) override;
    juce::String getNameForRow(int row) override;
    juce::Component* refreshComponentForRow(int row, bool selected, juce::Component* existing) override;
    void selectedRowsChanged(int row) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;
    void returnKeyPressed(int row) override;
    // Up and down in the search field move through the list.
    bool keyPressed(const juce::KeyPress&, juce::Component*) override;
    void filter();
    int entryAt(int row) const;   // -1 if none

    DonaldD500Processor& proc_;
    PresetBar& bar_;
    juce::StringArray favorites_;
    juce::String category_{"All"};
    std::vector<int> shown_;   // indices into the bar's entries
    Categories categories_{*this};
    juce::ListBox categoryList_{"Categories", &categories_}, list_{"Presets", this};
    juce::TextEditor search_;
    LedButton close_{"CLOSE"};
};

// The keys, drawn like the panel's.
class Keyboard final : public juce::MidiKeyboardComponent {
public:
    using juce::MidiKeyboardComponent::MidiKeyboardComponent;
    void drawWhiteNote(int note, juce::Graphics&, juce::Rectangle<float> area, bool down, bool over,
                       juce::Colour line, juce::Colour text) override;
    void drawBlackNote(int note, juce::Graphics&, juce::Rectangle<float> area, bool down, bool over,
                       juce::Colour fill) override;
};

// The panel itself; the editor paints it and scales it to the window.
class Faceplate final : public juce::Component {
public:
    std::function<void(juce::Graphics&)> onPaint;
    void paint(juce::Graphics& g) override {
        if (onPaint) onPaint(g);
    }
};

}  // namespace dd500::ui

class DonaldD500Editor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit DonaldD500Editor(DonaldD500Processor& proc);
    ~DonaldD500Editor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    // Navigation (also used by the tests): every bank of faders is a page.
    int numPages() const noexcept { return static_cast<int>(pages_.size()); }
    juce::String pageName(int page) const;
    void showPage(int page);
    int currentPage() const noexcept { return current_; }

    // Every parameter id that has a control somewhere (for tests).
    juce::StringArray boundParameterIds() const;
    // Context rules: is this control live right now? (dimmed if not)
    bool isControlActive(const juce::String& id) const;
    void updateContext();
    dd500::ui::PresetBar& presetBar() noexcept { return presetBar_; }
    dd500::ui::PresetBrowser& presetBrowser() noexcept { return browser_; }
    // The MIDI learn menu of a parameter, at one of its controls.
    // The about box (a click on the brand): version, licence, credits.
    void showAbout();
    void showMidiMenu(const juce::String& id, const juce::String& name, juce::Component& target);

    static constexpr int kKeyboardLow = 36;    // C2
    static constexpr int kKeyboardHigh = 96;   // C7
    static constexpr int kDesignWidth = 1480;  // the grid everything is laid out on
    static constexpr int kDesignHeight = 941;
    static constexpr int kDefaultWidth = 1330;
    static constexpr int kDefaultHeight = 846;

private:
    struct View {
        int part;      // 0 Upper, 1 Lower, -1 patch-wide
        int partial;   // 0, 1, or -1 for the whole tone
        int tab;
        juce::String name;
    };
    void timerCallback() override;
    void buildPages();
    void buildRules();
    void select(int part, int partial, int tab);
    void paintFaceplate(juce::Graphics&);
    void layoutFaceplate();
    juce::String structureText(int part) const;

    DonaldD500Processor& proc_;
    juce::AudioProcessorValueTreeState& apvts_;
    dd500::ui::LookAndFeel lnf_;
    dd500::ui::Faceplate plate_;
    dd500::ui::PresetBar presetBar_;
    dd500::ui::PresetBrowser browser_;
    dd500::ui::ClickArea about_;   // over the brand
    juce::Component::SafePointer<juce::CallOutBox> aboutBox_;
    dd500::ui::Joystick joystick_;
    dd500::ui::ParamControl volume_, tune_;
    dd500::ui::LedButton upper_{"UPPER"}, lower_{"LOWER"}, partial1_{"P 1"}, partial2_{"P 2"};
    std::unique_ptr<dd500::ui::ParamControl> partialOn_[2][2];
    std::unique_ptr<dd500::ui::StructurePicker> structure_[2];
    dd500::ui::PageTabs tabs_;
    std::vector<View> views_;
    std::vector<std::unique_ptr<dd500::ui::Page>> pages_;
    std::unique_ptr<dd500::ui::EnvelopeView> pitchEnv_[2], tvfEnv_[2][2], tvaEnv_[2][2];
    std::map<juce::String, dd500::ui::ParamControl*> controls_;
    std::vector<std::pair<juce::String, std::function<bool()>>> rules_;
    std::map<juce::String, bool> active_;
    int current_ = 0, part_ = 0, partial_ = 0, tab_ = dd500::ui::kTabPerform;
    juce::String editMode_, hint_, status_[2];
    int voices_ = 0, tick_ = 0, meter_ = 0;
    float level_ = 0.0f;
    bool midiOn_ = false, learning_ = false, sized_ = false;
    dd500::ui::Keyboard keyboard_;
    juce::TooltipWindow tooltips_{this, 700};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DonaldD500Editor)
};

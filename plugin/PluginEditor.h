// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// The Donald D500 editor.
//
//   header        title, preset bar
//   architecture  Performance & FX | UPPER  Tone  P1 (+/x) P2 | LOWER  Tone  P1 (+/x) P2
//                 the instrument at a glance -- S or P partials, on / off,
//                 structure operator -- and the navigation: a click opens a page
//   page          three fixed columns of sections, no scrolling at the
//                 default size; controls that do nothing in the current
//                 context (a waveform on a P partial, ring mix in Classic
//                 mode, ...) are dimmed
//   keyboard      on-screen keys, collapsible
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "PresetManager.h"

class DonaldD500Processor;

namespace dd500::ui {

// Colours, in one place. Upper is amber, Lower teal, the patch-wide pages amber.
struct Theme {
    static const juce::Colour background, panel, panelEdge, text, textDim, accent, accentLower, track;
    static juce::Colour soft(juce::Colour c) { return c.withAlpha(0.3f); }
};

class LookAndFeel final : public juce::LookAndFeel_V4 {
public:
    LookAndFeel();
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end,
                          juce::Slider&) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh,
                      juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
};

// One parameter: a caption above a knob, a menu or a switch.
class ParamControl final : public juce::Component {
public:
    ParamControl(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& caption,
                 juce::Colour accent);
    void resized() override;
    const juce::String& parameterId() const noexcept { return id_; }
    int span() const noexcept { return span_; }   // grid cells: 2 for menus with long entries
    void setActive(bool active);

    static constexpr int kHeight = 78;

private:
    juce::String id_;
    int span_ = 1;
    juce::Label caption_;
    std::unique_ptr<juce::Slider> slider_;
    std::unique_ptr<juce::ComboBox> combo_;
    std::unique_ptr<juce::ToggleButton> toggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleAttachment_;
};

// The seven structures as small circuit diagrams; a click picks one.
class StructurePicker final : public juce::Component, public juce::SettableTooltipClient {
public:
    StructurePicker(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, juce::Colour accent);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    const juce::String& parameterId() const noexcept { return id_; }
    int selected() const noexcept { return value_; }

private:
    juce::Rectangle<float> cell(int index) const;

    juce::String id_;
    juce::Colour accent_;
    int value_ = 1;
    std::unique_ptr<juce::ParameterAttachment> attachment_;
};

// Draws an envelope from its time and level parameters, polling them.
class EnvelopeView final : public juce::Component, private juce::Timer {
public:
    // times: ids of T1..Tn (panel 0..100). levels: ids of the targets of
    // T1..T(n-1), the last being the sustain; endLevel: target of Tn (empty: 0);
    // startLevel: empty starts at 0.
    EnvelopeView(juce::AudioProcessorValueTreeState& apvts, juce::StringArray times, juce::StringArray levels,
                 juce::String startLevel, juce::String endLevel, bool bipolar, juce::Colour accent);
    void paint(juce::Graphics&) override;

private:
    void timerCallback() override;
    std::vector<float> read() const;

    juce::AudioProcessorValueTreeState& apvts_;
    juce::StringArray times_, levels_;
    juce::String start_, end_;
    bool bipolar_;
    juce::Colour accent_;
    std::vector<float> last_;
};

struct SectionSpec {
    juce::String title;
    juce::String toggle;                                           // a bool parameter switched in the title bar
    std::vector<std::pair<juce::String, juce::String>> controls;   // id, caption; in grid order
    int columns = 5;
    int topHeight = 0;                                             // height of `top`
    std::function<std::unique_ptr<juce::Component>()> top;        // graph or picker above the controls
};

class Section final : public juce::Component {
public:
    Section(juce::AudioProcessorValueTreeState& apvts, SectionSpec spec, juce::Colour accent);
    void paint(juce::Graphics&) override;
    void resized() override;
    int preferredHeight() const;
    void collectIds(juce::StringArray& out) const;
    void collectControls(std::map<juce::String, ParamControl*>& out);

private:
    std::vector<juce::Point<int>> cells(int& rows) const;

    SectionSpec spec_;
    juce::Colour accent_;
    std::vector<std::unique_ptr<ParamControl>> controls_;
    std::unique_ptr<juce::Component> top_;
    std::unique_ptr<juce::ToggleButton> toggle_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleAttachment_;
};

// Sections in fixed, equal-width columns; scrolls only below the default size.
class Page final : public juce::Component {
public:
    Page(juce::AudioProcessorValueTreeState& apvts, const std::vector<std::vector<SectionSpec>>& columns,
         juce::Colour accent);
    void resized() override;
    void setNotice(const juce::String& text);   // a hint line above the columns; empty hides it
    void collectIds(juce::StringArray& out) const;
    void collectControls(std::map<juce::String, ParamControl*>& out);

private:
    class Content final : public juce::Component {
    public:
        std::vector<std::vector<std::unique_ptr<Section>>> columns;
        juce::Label notice;
        int layout(int width);   // returns the height used
    };
    Content content_;
    juce::Viewport viewport_;
};

// Pages, in the order the architecture strip addresses them.
enum PageId { kPerformance = 0, kUpperTone, kUpperP1, kUpperP2, kLowerTone, kLowerP1, kLowerP2, kNumPages };

// The instrument at a glance, and the navigation.
class ArchitectureStrip final : public juce::Component, private juce::Timer {
public:
    explicit ArchitectureStrip(juce::AudioProcessorValueTreeState& apvts);
    std::function<void(int)> onSelect;
    void setSelected(int page);
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    struct State {
        int keyMode = 0;
        int structure[2] = {1, 1};
        bool ringContinuous[2] = {false, false};
        int ringMix[2] = {50, 50};
        bool on[2][2] = {{true, true}, {true, true}};
        bool operator==(const State&) const = default;
    };
    void timerCallback() override;
    State read() const;
    void paintTone(juce::Graphics&, int tone, juce::Rectangle<float> area);

    juce::AudioProcessorValueTreeState& apvts_;
    State state_;
    int selected_ = kPerformance;
    juce::Rectangle<float> perfRect_;
    juce::Rectangle<float> nodeRects_[kNumPages];
};

// A player's setting in the title bar (Transpose, Tune): its name on the
// left, the value inside a compact bar; drag or type, double-click for 0.
class SettingBar final : public juce::Component {
public:
    SettingBar(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& name,
               const juce::String& tooltip);
    void resized() override;
    const juce::String& parameterId() const noexcept { return id_; }

private:
    juce::String id_;
    juce::Label label_;
    juce::Slider bar_{juce::Slider::LinearBar, juce::Slider::TextBoxLeft};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment_;
};

class PresetBar final : public juce::Component, private juce::ChangeListener {
public:
    explicit PresetBar(DonaldD500Processor& proc);
    ~PresetBar() override;
    juce::String selectedName() const { return combo_.getText(); }
    void resized() override;
    void refresh();
    int numEntries() const noexcept { return static_cast<int>(entries_.size()); }
    void select(int index);

private:
    struct Entry {
        juce::String name, category;
        int factoryIndex = -1;   // >= 0: factory program
        juce::File file;         // user preset
    };
    void step(int delta);
    // Follows a program change that did not come from this bar (MIDI, host).
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    int entryForProgram(int program) const;   // -1 if none
    void save();
    void load();

    DonaldD500Processor& proc_;
    std::vector<Entry> entries_;
    int current_ = 0;
    juce::ComboBox combo_;
    juce::TextButton prev_{"<"}, next_{">"}, save_{"Save"}, load_{"Load"}, samples_{"Samples"};
    std::unique_ptr<juce::FileChooser> chooser_;
};

}  // namespace dd500::ui

class DonaldD500Editor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit DonaldD500Editor(DonaldD500Processor& proc);
    ~DonaldD500Editor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    // Navigation (also used by the tests).
    int numPages() const noexcept { return dd500::ui::kNumPages; }
    juce::String pageName(int page) const;
    void showPage(int page);
    int currentPage() const noexcept { return current_; }

    // Every parameter id that has a control somewhere (for tests).
    juce::StringArray boundParameterIds() const;
    // Context rules: is this control live right now? (dimmed if not)
    bool isControlActive(const juce::String& id) const;
    void updateContext();
    dd500::ui::PresetBar& presetBar() noexcept { return presetBar_; }

    static constexpr int kKeyboardLow = 24;    // C1
    static constexpr int kKeyboardHigh = 108;  // C8
    static constexpr int kDefaultWidth = 1180;
    static constexpr int kDefaultHeight = 780;

private:
    void timerCallback() override { updateContext(); }
    void buildRules();

    juce::AudioProcessorValueTreeState& apvts_;
    dd500::ui::LookAndFeel lnf_;
    dd500::ui::PresetBar presetBar_;
    dd500::ui::SettingBar transposeBar_, tuneBar_;   // the player's, left of the presets
    dd500::ui::ArchitectureStrip strip_;
    std::vector<std::unique_ptr<dd500::ui::Page>> pages_;
    std::map<juce::String, dd500::ui::ParamControl*> controls_;
    std::vector<std::pair<juce::String, std::function<bool()>>> rules_;
    std::map<juce::String, bool> active_;
    juce::StringArray pickerIds_;
    int current_ = dd500::ui::kPerformance;
    juce::MidiKeyboardComponent keyboard_;
    juce::TextButton keysButton_{"Keys"};
    juce::TooltipWindow tooltips_{this, 700};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DonaldD500Editor)
};

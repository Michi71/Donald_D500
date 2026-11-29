// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// The Donald D500 editor: a preset bar, four pages (Patch, Upper, Lower,
// Effects; the tone pages split into Tone / Partial 1 / Partial 2), sections
// of knobs, menus and switches bound to the parameters, live envelope
// graphs and an on-screen keyboard.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>
#include <memory>
#include <vector>

#include "PresetManager.h"

class DonaldD500Processor;

namespace dd500::ui {

// Colours, in one place.
struct Theme {
    static const juce::Colour background, panel, panelEdge, text, textDim, accent, accentSoft, track;
};

class LookAndFeel final : public juce::LookAndFeel_V4 {
public:
    LookAndFeel();
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end,
                          juce::Slider&) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawTabButton(juce::TabBarButton&, juce::Graphics&, bool over, bool down) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh,
                      juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getLabelFont(juce::Label&) override;
};

// One parameter: a caption above a knob, a menu or a switch.
class ParamControl final : public juce::Component {
public:
    ParamControl(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& caption);
    void resized() override;
    const juce::String& parameterId() const noexcept { return id_; }
    // Grid columns this control takes: 2 for menus with long entries.
    int span() const noexcept { return span_; }

    static constexpr int kWidth = 76;
    static constexpr int kHeight = 86;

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

// Draws an envelope from its time and level parameters, polling them.
class EnvelopeView final : public juce::Component, private juce::Timer {
public:
    // times: ids of T1..Tn (panel 0..100). levels: ids of the targets of
    // T1..T(n-1), the last of them being the sustain level; endLevel: the
    // target of Tn (empty: 0). startLevel: empty starts at 0.
    EnvelopeView(juce::AudioProcessorValueTreeState& apvts, juce::StringArray times, juce::StringArray levels,
                 juce::String startLevel, juce::String endLevel, bool bipolar);
    void paint(juce::Graphics&) override;

private:
    void timerCallback() override;
    std::vector<float> read() const;

    juce::AudioProcessorValueTreeState& apvts_;
    juce::StringArray times_, levels_;
    juce::String start_, end_;
    bool bipolar_;
    std::vector<float> last_;
};

struct SectionSpec {
    juce::String title;
    std::vector<std::pair<juce::String, juce::String>> controls;   // id, caption
    int columns = 4;
    std::function<std::unique_ptr<juce::Component>()> graph;      // optional, drawn above the controls
};

class Section final : public juce::Component {
public:
    Section(juce::AudioProcessorValueTreeState& apvts, SectionSpec spec);
    void paint(juce::Graphics&) override;
    void resized() override;
    int preferredWidth() const;
    int preferredHeight() const;
    void collectIds(juce::StringArray& out) const;

private:
    int columns() const;
    std::vector<juce::Point<int>> cells(int& rows) const;

    SectionSpec spec_;
    std::vector<std::unique_ptr<ParamControl>> controls_;
    std::unique_ptr<juce::Component> graph_;
};

// Sections in rows, wrapped to the width, inside a vertical scroller.
class Page final : public juce::Component {
public:
    Page(juce::AudioProcessorValueTreeState& apvts, const std::vector<SectionSpec>& specs);
    void resized() override;
    void collectIds(juce::StringArray& out) const;

private:
    class Content final : public juce::Component {
    public:
        std::vector<std::unique_ptr<Section>> sections;
        int layout(int width);   // returns the height used
    };
    Content content_;
    juce::Viewport viewport_;
};

class PresetBar final : public juce::Component {
public:
    explicit PresetBar(DonaldD500Processor& proc);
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

class DonaldD500Editor final : public juce::AudioProcessorEditor {
public:
    explicit DonaldD500Editor(DonaldD500Processor& proc);
    ~DonaldD500Editor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    // Every parameter id that has a control on some page (for tests).
    juce::StringArray boundParameterIds() const;
    juce::TabbedComponent& tabs() noexcept { return tabs_; }
    dd500::ui::PresetBar& presetBar() noexcept { return presetBar_; }

    static constexpr int kDefaultWidth = 1180;
    static constexpr int kDefaultHeight = 780;

private:
    dd500::ui::LookAndFeel lnf_;
    dd500::ui::PresetBar presetBar_;
    juce::TabbedComponent tabs_{juce::TabbedButtonBar::TabsAtTop};
    std::vector<dd500::ui::Page*> pages_;   // owned by tabs_ or by their nested tab sets
    juce::MidiKeyboardComponent keyboard_;
    juce::TooltipWindow tooltips_{this, 700};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DonaldD500Editor)
};

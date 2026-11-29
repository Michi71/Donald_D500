// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include "PluginEditor.h"

#include "PluginProcessor.h"
#include "SampleLoader.h"

namespace dd500::ui {

using namespace juce;

// ---------------------------------------------------------------- theme

const Colour Theme::background{0xff14161b};
const Colour Theme::panel{0xff1d2028};
const Colour Theme::panelEdge{0xff2b303b};
const Colour Theme::text{0xffe7e9ee};
const Colour Theme::textDim{0xff8d95a5};
const Colour Theme::accent{0xffffa043};
const Colour Theme::accentSoft{0x55ffa043};
const Colour Theme::track{0xff343a47};

LookAndFeel::LookAndFeel() {
    setColour(ResizableWindow::backgroundColourId, Theme::background);
    setColour(Label::textColourId, Theme::text);
    setColour(Slider::textBoxTextColourId, Theme::text);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour(Slider::textBoxHighlightColourId, Theme::accentSoft);
    setColour(ComboBox::backgroundColourId, Theme::panelEdge);
    setColour(ComboBox::textColourId, Theme::text);
    setColour(ComboBox::outlineColourId, Theme::panelEdge);
    setColour(ComboBox::arrowColourId, Theme::textDim);
    setColour(PopupMenu::backgroundColourId, Theme::panel);
    setColour(PopupMenu::textColourId, Theme::text);
    setColour(PopupMenu::headerTextColourId, Theme::accent);
    setColour(PopupMenu::highlightedBackgroundColourId, Theme::accentSoft);
    setColour(PopupMenu::highlightedTextColourId, Theme::text);
    setColour(TextButton::buttonColourId, Theme::panelEdge);
    setColour(TextButton::buttonOnColourId, Theme::accent);
    setColour(TextButton::textColourOffId, Theme::text);
    setColour(TextButton::textColourOnId, Theme::background);
    setColour(TabbedComponent::backgroundColourId, Theme::background);
    setColour(TabbedComponent::outlineColourId, Colours::transparentBlack);
    setColour(TabbedButtonBar::tabOutlineColourId, Colours::transparentBlack);
    setColour(TabbedButtonBar::frontOutlineColourId, Colours::transparentBlack);
    setColour(ScrollBar::thumbColourId, Theme::track);
    setColour(MidiKeyboardComponent::keyDownOverlayColourId, Theme::accent);
    setColour(MidiKeyboardComponent::mouseOverKeyOverlayColourId, Theme::accentSoft);
    setColour(TextEditor::backgroundColourId, Theme::panelEdge);
    setColour(TextEditor::textColourId, Theme::text);
    setColour(TextEditor::outlineColourId, Theme::accent);
}

void LookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                   Slider&) {
    const auto bounds = Rectangle<int>(x, y, w, h).toFloat().reduced(4.0f);
    const float radius = jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const float thick = 3.5f;

    Path track;
    track.addCentredArc(c.x, c.y, radius - thick, radius - thick, 0.0f, start, end, true);
    g.setColour(Theme::track);
    g.strokePath(track, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::rounded));

    Path value;
    value.addCentredArc(c.x, c.y, radius - thick, radius - thick, 0.0f, start, angle, true);
    g.setColour(Theme::accent);
    g.strokePath(value, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::rounded));

    const float knob = radius - thick * 2.6f;
    g.setColour(Theme::panelEdge);
    g.fillEllipse(c.x - knob, c.y - knob, knob * 2.0f, knob * 2.0f);
    const Point<float> tip(c.x + (knob - 2.0f) * std::sin(angle), c.y - (knob - 2.0f) * std::cos(angle));
    g.setColour(Theme::text);
    g.drawLine({c.getPointOnCircumference(knob * 0.25f, angle), tip}, 2.0f);
}

void LookAndFeel::drawToggleButton(Graphics& g, ToggleButton& b, bool highlighted, bool) {
    const auto r = b.getLocalBounds().toFloat().withSizeKeepingCentre(34.0f, 18.0f);
    const bool on = b.getToggleState();
    g.setColour(on ? Theme::accent : Theme::track);
    g.fillRoundedRectangle(r, 9.0f);
    const float d = 14.0f;
    const float cx = on ? r.getRight() - d * 0.5f - 2.0f : r.getX() + d * 0.5f + 2.0f;
    g.setColour(on ? Theme::background : (highlighted ? Theme::text : Theme::textDim));
    g.fillEllipse(cx - d * 0.5f, r.getCentreY() - d * 0.5f, d, d);
}

void LookAndFeel::drawTabButton(TabBarButton& b, Graphics& g, bool over, bool) {
    auto r = b.getLocalBounds();
    const bool front = b.isFrontTab();
    g.setColour(front ? Theme::text : (over ? Theme::text.withAlpha(0.8f) : Theme::textDim));
    g.setFont(FontOptions(15.0f, front ? Font::bold : Font::plain));
    g.drawText(b.getButtonText(), r, Justification::centred);
    if (front) {
        g.setColour(Theme::accent);
        g.fillRect(r.removeFromBottom(3).reduced(10, 0));
    }
}

void LookAndFeel::drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox&) {
    const auto r = Rectangle<float>(0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h)).reduced(0.5f);
    g.setColour(Theme::panelEdge);
    g.fillRoundedRectangle(r, 4.0f);
    Path arrow;
    const float ax = static_cast<float>(w) - 12.0f, ay = static_cast<float>(h) * 0.5f;
    arrow.addTriangle(ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour(Theme::textDim);
    g.fillPath(arrow);
}

Font LookAndFeel::getComboBoxFont(ComboBox&) { return FontOptions(13.0f); }
Font LookAndFeel::getLabelFont(Label& l) { return FontOptions(l.getFont().getHeight() > 0 ? l.getFont().getHeight() : 13.0f); }

// ---------------------------------------------------------------- controls

ParamControl::ParamControl(AudioProcessorValueTreeState& apvts, const String& id, const String& caption)
    : id_(id) {
    auto* param = apvts.getParameter(id);
    jassert(param != nullptr);
    caption_.setText(caption, dontSendNotification);
    caption_.setJustificationType(Justification::centred);
    caption_.setFont(FontOptions(12.0f));
    caption_.setColour(Label::textColourId, Theme::textDim);
    caption_.setMinimumHorizontalScale(0.7f);
    addAndMakeVisible(caption_);

    if (auto* choice = dynamic_cast<AudioParameterChoice*>(param)) {
        for (const auto& item : choice->choices) span_ = jmax(span_, item.length() > 7 ? 2 : 1);
        combo_ = std::make_unique<ComboBox>();
        combo_->addItemList(choice->choices, 1);
        addAndMakeVisible(*combo_);
        comboAttachment_ = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, id, *combo_);
    } else if (dynamic_cast<AudioParameterBool*>(param) != nullptr) {
        toggle_ = std::make_unique<ToggleButton>();
        addAndMakeVisible(*toggle_);
        toggleAttachment_ = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(apvts, id, *toggle_);
    } else {
        slider_ = std::make_unique<Slider>(Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
        slider_->setTextBoxStyle(Slider::TextBoxBelow, false, kWidth, 16);
        slider_->setTextBoxIsEditable(true);
        slider_->setRotaryParameters(MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
        slider_->setDoubleClickReturnValue(true, param->convertFrom0to1(param->getDefaultValue()));
        // Set here, not only in the LookAndFeel: the knobs exist before they
        // are added under the editor, and the text box keeps its colours.
        slider_->setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
        slider_->setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        slider_->setColour(Slider::textBoxTextColourId, Theme::text);
        addAndMakeVisible(*slider_);
        sliderAttachment_ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(apvts, id, *slider_);
    }
    const String tip = param->getName(64);
    if (slider_) slider_->setTooltip(tip);
    if (combo_) combo_->setTooltip(tip);
    if (toggle_) toggle_->setTooltip(tip);
}

void ParamControl::resized() {
    auto r = getLocalBounds();
    caption_.setBounds(r.removeFromTop(16));
    if (slider_) slider_->setBounds(r);
    if (combo_) combo_->setBounds(r.withSizeKeepingCentre(r.getWidth() - 6, 24));
    if (toggle_) toggle_->setBounds(r.withSizeKeepingCentre(r.getWidth(), 28));
}

// ---------------------------------------------------------------- envelope graph

EnvelopeView::EnvelopeView(AudioProcessorValueTreeState& apvts, StringArray times, StringArray levels,
                           String startLevel, String endLevel, bool bipolar)
    : apvts_(apvts), times_(std::move(times)), levels_(std::move(levels)), start_(std::move(startLevel)),
      end_(std::move(endLevel)), bipolar_(bipolar) {
    jassert(levels_.size() == times_.size() - 1);
    startTimerHz(20);
}

std::vector<float> EnvelopeView::read() const {
    std::vector<float> v;
    auto get = [this](const String& id) {
        if (id.isEmpty()) return 0.0f;
        auto* p = apvts_.getRawParameterValue(id);
        return p != nullptr ? p->load() : 0.0f;
    };
    for (const auto& t : times_) v.push_back(get(t));
    v.push_back(get(start_));
    for (const auto& l : levels_) v.push_back(get(l));
    v.push_back(get(end_));
    return v;
}

void EnvelopeView::timerCallback() {
    auto v = read();
    if (v != last_) {
        last_ = std::move(v);
        repaint();
    }
}

void EnvelopeView::paint(Graphics& g) {
    if (last_.empty()) last_ = read();
    const auto r = getLocalBounds().toFloat().reduced(6.0f, 4.0f);
    g.setColour(Theme::background);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 4.0f);

    const int n = times_.size();
    const float* t = last_.data();
    const float start = last_[static_cast<std::size_t>(n)];
    const float* lv = last_.data() + n + 1;
    const float end = last_.back();
    // Panel times are already logarithmic: use them as widths, with a floor
    // so a zero time still shows, plus a fixed sustain hold.
    float total = 0.0f;
    for (int i = 0; i < n; ++i) total += 4.0f + t[i];
    const float hold = jmax(20.0f, total * 0.25f);
    total += hold;

    auto yOf = [&](float level) {
        const float u = bipolar_ ? (level + 50.0f) / 100.0f : level / 100.0f;
        return r.getBottom() - jlimit(0.0f, 1.0f, u) * r.getHeight();
    };
    auto xOf = [&](float acc) { return r.getX() + acc / total * r.getWidth(); };

    if (bipolar_) {
        g.setColour(Theme::track);
        g.drawHorizontalLine(static_cast<int>(yOf(0.0f)), r.getX(), r.getRight());
    }
    Path p;
    float acc = 0.0f;
    p.startNewSubPath(xOf(0.0f), yOf(start));
    for (int i = 0; i < n - 1; ++i) {
        acc += 4.0f + t[i];
        p.lineTo(xOf(acc), yOf(lv[i]));
    }
    acc += hold;
    const float sustain = n > 1 ? lv[n - 2] : start;
    p.lineTo(xOf(acc), yOf(sustain));
    const float keyOff = xOf(acc);
    acc += 4.0f + t[n - 1];
    p.lineTo(xOf(acc), yOf(end));

    g.setColour(Theme::track);
    g.drawVerticalLine(static_cast<int>(keyOff), r.getY(), r.getBottom());
    Path fill(p);
    fill.lineTo(xOf(acc), yOf(bipolar_ ? 0.0f : 0.0f));
    fill.lineTo(xOf(0.0f), yOf(bipolar_ ? 0.0f : 0.0f));
    fill.closeSubPath();
    g.setColour(Theme::accentSoft.withMultipliedAlpha(0.5f));
    g.fillPath(fill);
    g.setColour(Theme::accent);
    g.strokePath(p, PathStrokeType(2.0f, PathStrokeType::curved, PathStrokeType::rounded));
}

// ---------------------------------------------------------------- sections and pages

namespace {
constexpr int kPad = 10;
constexpr int kTitle = 26;
constexpr int kGraph = 92;
}  // namespace

Section::Section(AudioProcessorValueTreeState& apvts, SectionSpec spec) : spec_(std::move(spec)) {
    for (const auto& [id, caption] : spec_.controls) {
        controls_.push_back(std::make_unique<ParamControl>(apvts, id, caption));
        addAndMakeVisible(*controls_.back());
    }
    if (spec_.graph) {
        graph_ = spec_.graph();
        addAndMakeVisible(*graph_);
    }
}

int Section::columns() const {
    int cells = 0;
    for (const auto& c : controls_) cells += c->span();
    return jmax(1, jmin(spec_.columns, cells));
}

// Grid cell (column, row) of every control; a span-2 control never straddles a row end.
std::vector<Point<int>> Section::cells(int& rows) const {
    const int cols = columns();
    std::vector<Point<int>> out;
    int col = 0, row = 0;
    for (const auto& c : controls_) {
        const int span = jmin(c->span(), cols);
        if (col + span > cols) {
            col = 0;
            ++row;
        }
        out.emplace_back(col, row);
        col += span;
    }
    rows = controls_.empty() ? 0 : row + 1;
    return out;
}

int Section::preferredWidth() const { return columns() * ParamControl::kWidth + 2 * kPad; }

int Section::preferredHeight() const {
    int rows = 0;
    cells(rows);
    return kTitle + (graph_ ? kGraph + 6 : 0) + rows * ParamControl::kHeight + kPad;
}

void Section::paint(Graphics& g) {
    g.setColour(Theme::panel);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
    g.setColour(Theme::panelEdge);
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 6.0f, 1.0f);
    g.setColour(Theme::accent);
    g.setFont(FontOptions(13.0f, Font::bold));
    g.drawText(spec_.title.toUpperCase(), getLocalBounds().removeFromTop(kTitle).reduced(kPad, 0),
               Justification::centredLeft);
}

void Section::resized() {
    auto r = getLocalBounds().reduced(kPad, 0);
    r.removeFromTop(kTitle);
    if (graph_) {
        graph_->setBounds(r.removeFromTop(kGraph));
        r.removeFromTop(6);
    }
    int rows = 0;
    const auto grid = cells(rows);
    for (std::size_t i = 0; i < controls_.size(); ++i)
        controls_[i]->setBounds(r.getX() + grid[i].x * ParamControl::kWidth, r.getY() + grid[i].y * ParamControl::kHeight,
                                jmin(controls_[i]->span(), columns()) * ParamControl::kWidth, ParamControl::kHeight);
}

void Section::collectIds(StringArray& out) const {
    for (const auto& c : controls_) out.add(c->parameterId());
}

Page::Page(AudioProcessorValueTreeState& apvts, const std::vector<SectionSpec>& specs) {
    for (const auto& s : specs) {
        content_.sections.push_back(std::make_unique<Section>(apvts, s));
        content_.addAndMakeVisible(*content_.sections.back());
    }
    viewport_.setViewedComponent(&content_, false);
    viewport_.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport_);
}

int Page::Content::layout(int width) {
    int x = kPad, y = kPad, rowHeight = 0;
    for (auto& s : sections) {
        const int w = s->preferredWidth(), h = s->preferredHeight();
        if (x > kPad && x + w > width - kPad) {
            x = kPad;
            y += rowHeight + kPad;
            rowHeight = 0;
        }
        s->setBounds(x, y, w, h);
        x += w + kPad;
        rowHeight = jmax(rowHeight, h);
    }
    return y + rowHeight + kPad;
}

void Page::resized() {
    viewport_.setBounds(getLocalBounds());
    const int w = viewport_.getMaximumVisibleWidth();
    content_.setSize(w, content_.layout(w));
}

void Page::collectIds(StringArray& out) const {
    for (const auto& s : content_.sections) s->collectIds(out);
}

// ---------------------------------------------------------------- preset bar

PresetBar::PresetBar(DonaldD500Processor& proc) : proc_(proc) {
    for (auto* c : {static_cast<Component*>(&combo_), static_cast<Component*>(&prev_),
                    static_cast<Component*>(&next_), static_cast<Component*>(&save_),
                    static_cast<Component*>(&load_), static_cast<Component*>(&samples_)})
        addAndMakeVisible(*c);
    combo_.setTextWhenNothingSelected("Init");
    combo_.onChange = [this] {
        const int index = combo_.getSelectedId() - 1;
        if (index >= 0 && index != current_) select(index);
    };
    prev_.onClick = [this] { step(-1); };
    next_.onClick = [this] { step(+1); };
    save_.onClick = [this] { save(); };
    load_.onClick = [this] { load(); };
    samples_.setTooltip("Opens the folder for your own samples (WAV / AIFF / FLAC); "
                        "they are loaded when the plugin starts.");
    samples_.onClick = [] {
        auto folder = userSampleFolder();
        if (folder.createDirectory()) folder.startAsProcess();
    };
    current_ = proc_.getCurrentProgram();
    refresh();
}

void PresetBar::refresh() {
    entries_.clear();
    const auto& factory = proc_.factoryPresets();
    for (std::size_t i = 0; i < factory.size(); ++i)
        entries_.push_back({factory[i].name, factory[i].category, static_cast<int>(i), {}});
    auto files = userPresetFolder().findChildFiles(File::findFiles, false, "*.d500");
    files.sort();
    for (const auto& f : files) entries_.push_back({f.getFileNameWithoutExtension(), "User", -1, f});

    combo_.clear(dontSendNotification);
    String lastCategory;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].category != lastCategory) {
            combo_.addSectionHeading(entries_[i].category);
            lastCategory = entries_[i].category;
        }
        combo_.addItem(entries_[i].name, static_cast<int>(i) + 1);
    }
    combo_.setSelectedId(current_ + 1, dontSendNotification);
}

void PresetBar::select(int index) {
    if (index < 0 || index >= static_cast<int>(entries_.size())) return;
    const auto& e = entries_[static_cast<std::size_t>(index)];
    if (e.factoryIndex >= 0) proc_.setCurrentProgram(e.factoryIndex);
    else applyPreset(proc_.parameters(), loadPresetFile(e.file));
    current_ = index;
    combo_.setSelectedId(index + 1, dontSendNotification);
}

void PresetBar::step(int delta) {
    const int n = static_cast<int>(entries_.size());
    if (n > 0) select(((current_ + delta) % n + n) % n);
}

void PresetBar::save() {
    const auto folder = userPresetFolder();
    folder.createDirectory();
    chooser_ = std::make_unique<FileChooser>("Save preset", folder.getChildFile("My Sound.d500"), "*.d500");
    chooser_->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                              | FileBrowserComponent::warnAboutOverwriting,
                          [this](const FileChooser& fc) {
                              auto file = fc.getResult();
                              if (file == File()) return;
                              file = file.withFileExtension(".d500");
                              savePresetFile(file, capturePreset(proc_.parameters(),
                                                                 file.getFileNameWithoutExtension(), "User"));
                              refresh();
                              for (std::size_t i = 0; i < entries_.size(); ++i)
                                  if (entries_[i].file == file) {
                                      current_ = static_cast<int>(i);
                                      combo_.setSelectedId(current_ + 1, dontSendNotification);
                                  }
                          });
}

void PresetBar::load() {
    chooser_ = std::make_unique<FileChooser>("Load preset", userPresetFolder(), "*.d500;*.json");
    chooser_->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [this](const FileChooser& fc) {
                              const auto file = fc.getResult();
                              if (!file.existsAsFile()) return;
                              StringArray problems;
                              if (applyPreset(proc_.parameters(), loadPresetFile(file), &problems))
                                  combo_.setText(file.getFileNameWithoutExtension(), dontSendNotification);
                              if (!problems.isEmpty())
                                  AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "Preset",
                                                                   problems.joinIntoString("\n"));
                          });
}

void PresetBar::resized() {
    auto r = getLocalBounds().reduced(0, 8);
    samples_.setBounds(r.removeFromRight(78));
    r.removeFromRight(6);
    load_.setBounds(r.removeFromRight(60));
    r.removeFromRight(4);
    save_.setBounds(r.removeFromRight(60));
    r.removeFromRight(10);
    next_.setBounds(r.removeFromRight(30));
    r.removeFromRight(4);
    combo_.setBounds(r.removeFromRight(jmin(300, r.getWidth() - 34)));
    r.removeFromRight(4);
    prev_.setBounds(r.removeFromRight(30));
}

// ---------------------------------------------------------------- page content

namespace {

using Controls = std::vector<std::pair<String, String>>;

Controls ids(const String& prefix, std::initializer_list<std::pair<const char*, const char*>> list) {
    Controls c;
    for (const auto& [id, caption] : list) c.emplace_back(prefix + id, caption);
    return c;
}

std::vector<SectionSpec> patchSections() {
    return {
        {"Keyboard", ids("", {{"keyMode", "Key Mode"}, {"splitPoint", "Split"}, {"toneBalance", "U / L"},
                              {"polyphony", "Voices"}}), 4, nullptr},
        {"Performance", ids("", {{"bendRange", "Bend"}, {"portamento", "Porta"}, {"portaTime", "Porta Time"},
                                 {"wheelVibrato", "Wheel Vib"}, {"atVibrato", "AT Vib"}}), 5, nullptr},
        {"Output", ids("", {{"oversampling", "Oversample"}, {"master", "Master"}}), 2, nullptr},
    };
}

std::vector<SectionSpec> toneSections(AudioProcessorValueTreeState& apvts, const String& t) {
    std::vector<SectionSpec> s;
    s.push_back({"Structure", ids(t, {{"structure", "Structure"}, {"ringMode", "Ring Mode"}, {"ringMix", "Ring Mix"},
                                      {"balance", "P1 / P2"}, {"p1On", "P1"}, {"p2On", "P2"}, {"level", "Level"},
                                      {"keyShift", "Key Shift"}, {"fine", "Fine"}}), 5, nullptr});
    for (int k = 1; k <= 3; ++k) {
        const String l = t + "lfo" + String(k);
        s.push_back({"LFO " + String(k),
                     {{l + "Wave", "Wave"}, {l + "Rate", "Rate"}, {l + "Delay", "Delay"}, {l + "Sync", "Sync"}},
                     4, nullptr});
    }
    s.push_back({"Pitch Envelope",
                 ids(t, {{"penvL0", "L0"}, {"penvT1", "T1"}, {"penvL1", "L1"}, {"penvT2", "T2"}, {"penvL2", "L2"},
                         {"penvT3", "T3"}, {"penvSus", "Sustain"}, {"penvT4", "T4"}, {"penvEnd", "End"},
                         {"penvVelo", "Velocity"}, {"penvTimeKf", "Time KF"}}),
                 6, [&apvts, t] {
                     return std::make_unique<EnvelopeView>(
                         apvts, StringArray{t + "penvT1", t + "penvT2", t + "penvT3", t + "penvT4"},
                         StringArray{t + "penvL1", t + "penvL2", t + "penvSus"}, t + "penvL0", t + "penvEnd", true);
                 }});
    return s;
}

std::vector<SectionSpec> partialSections(AudioProcessorValueTreeState& apvts, const String& p) {
    std::vector<SectionSpec> s;
    s.push_back({"Source", ids(p, {{"wave", "Wave"}, {"pw", "PW"}, {"pwVelo", "PW Velo"}, {"pwLfo", "PW LFO"},
                                   {"pwLfoDepth", "PW Depth"}, {"sample", "PCM Sample"}}), 7, nullptr});
    s.push_back({"Pitch", ids(p, {{"coarse", "Coarse"}, {"fine", "Fine"}, {"keyfollow", "Key Follow"},
                                  {"pitchEnv", "P-Env"}, {"bender", "Bender"}, {"pitchLfo", "LFO"},
                                  {"pitchLfoDepth", "Depth"}}), 7, nullptr});
    s.push_back({"TVF", ids(p, {{"tvfOn", "On"}, {"cutoff", "Cutoff"}, {"reso", "Resonance"}, {"tvfKf", "Key Follow"},
                                {"tvfVelo", "Velocity"}, {"envDepth", "Env Depth"}, {"bias", "Bias"},
                                {"biasPoint", "Bias Point"}, {"biasLevel", "Bias Level"}, {"tvfLfo", "LFO"},
                                {"tvfLfoDepth", "LFO Depth"}}), 6, nullptr});
    s.push_back({"TVF Envelope",
                 ids(p, {{"tvfT1", "T1"}, {"tvfL1", "L1"}, {"tvfT2", "T2"}, {"tvfL2", "L2"}, {"tvfT3", "T3"},
                         {"tvfL3", "L3"}, {"tvfT4", "T4"}, {"tvfSus", "Sustain"}, {"tvfT5", "T5"}, {"tvfEnd", "End"},
                         {"tvfTimeKf", "Time KF"}}),
                 6, [&apvts, p] {
                     return std::make_unique<EnvelopeView>(
                         apvts, StringArray{p + "tvfT1", p + "tvfT2", p + "tvfT3", p + "tvfT4", p + "tvfT5"},
                         StringArray{p + "tvfL1", p + "tvfL2", p + "tvfL3", p + "tvfSus"}, String(), p + "tvfEnd",
                         false);
                 }});
    s.push_back({"TVA", ids(p, {{"level", "Level"}, {"velo", "Velocity"}, {"tvaLfo", "LFO"},
                                {"tvaLfoDepth", "LFO Depth"}, {"tvaTimeKf", "Time KF"}}), 5, nullptr});
    s.push_back({"TVA Envelope",
                 ids(p, {{"tvaT1", "T1"}, {"tvaL1", "L1"}, {"tvaT2", "T2"}, {"tvaL2", "L2"}, {"tvaT3", "T3"},
                         {"tvaL3", "L3"}, {"tvaT4", "T4"}, {"tvaSus", "Sustain"}, {"tvaT5", "T5"}}),
                 5, [&apvts, p] {
                     return std::make_unique<EnvelopeView>(
                         apvts, StringArray{p + "tvaT1", p + "tvaT2", p + "tvaT3", p + "tvaT4", p + "tvaT5"},
                         StringArray{p + "tvaL1", p + "tvaL2", p + "tvaL3", p + "tvaSus"}, String(), String(), false);
                 }});
    return s;
}

std::vector<SectionSpec> effectSections() {
    return {
        {"80s DAC", ids("", {{"lofiOn", "On"}, {"lofiBits", "Bits"}, {"lofiRate", "Rate"}, {"lofiTone", "Tone"},
                             {"lofiMix", "Mix"}}), 5, nullptr},
        {"Chorus", ids("", {{"chorusMode", "Mode"}, {"chorusRate", "Rate"}, {"chorusDepth", "Depth"},
                            {"chorusMix", "Mix"}}), 5, nullptr},
        {"EQ", ids("", {{"eqLowGain", "Low"}, {"eqMid1Gain", "Mid 1"}, {"eqMid2Gain", "Mid 2"}, {"eqHighGain", "High"},
                        {"eqLowFreq", "Low Hz"}, {"eqMid1Freq", "Mid 1 Hz"}, {"eqMid2Freq", "Mid 2 Hz"},
                        {"eqHighFreq", "High Hz"}}), 4, nullptr},
        {"Reverb", ids("", {{"reverbMix", "Mix"}, {"reverbDecay", "Decay"}, {"reverbSize", "Size"},
                            {"reverbDamping", "Damping"}, {"reverbPredelay", "Predelay"}, {"reverbWidth", "Width"}}),
         6, nullptr},
    };
}

}  // namespace

}  // namespace dd500::ui

// ---------------------------------------------------------------- editor

using namespace juce;

DonaldD500Editor::DonaldD500Editor(DonaldD500Processor& proc)
    : AudioProcessorEditor(proc), presetBar_(proc),
      keyboard_(proc.keyboardState(), MidiKeyboardComponent::horizontalKeyboard) {
    setLookAndFeel(&lnf_);
    auto& apvts = proc.parameters();
    const auto bg = dd500::ui::Theme::background;

    auto addPage = [this, &apvts](TabbedComponent& tabs, const String& name,
                                  const std::vector<dd500::ui::SectionSpec>& specs) {
        auto* page = new dd500::ui::Page(apvts, specs);
        pages_.push_back(page);
        tabs.addTab(name, dd500::ui::Theme::background, page, true);
    };

    addPage(tabs_, "Patch", dd500::ui::patchSections());
    for (const auto& [prefix, name] : {std::pair<const char*, const char*>{"u", "Upper"}, {"l", "Lower"}}) {
        auto* toneTabs = new TabbedComponent(TabbedButtonBar::TabsAtTop);
        toneTabs->setTabBarDepth(30);
        addPage(*toneTabs, "Tone", dd500::ui::toneSections(apvts, String(prefix) + "_"));
        addPage(*toneTabs, "Partial 1", dd500::ui::partialSections(apvts, String(prefix) + "_p1_"));
        addPage(*toneTabs, "Partial 2", dd500::ui::partialSections(apvts, String(prefix) + "_p2_"));
        tabs_.addTab(name, bg, toneTabs, true);
    }
    addPage(tabs_, "Effects", dd500::ui::effectSections());
    tabs_.setTabBarDepth(36);

    keyboard_.setKeyWidth(18.0f);
    keyboard_.setAvailableRange(24, 108);
    keyboard_.setLowestVisibleKey(36);
    keyboard_.setWantsKeyboardFocus(false);

    addAndMakeVisible(presetBar_);
    addAndMakeVisible(tabs_);
    addAndMakeVisible(keyboard_);

    setResizable(true, true);
    setResizeLimits(900, 620, 2400, 1600);
    setSize(kDefaultWidth, kDefaultHeight);
}

DonaldD500Editor::~DonaldD500Editor() { setLookAndFeel(nullptr); }

void DonaldD500Editor::paint(Graphics& g) {
    g.fillAll(dd500::ui::Theme::background);
    auto header = getLocalBounds().removeFromTop(52).reduced(16, 0);
    g.setColour(dd500::ui::Theme::text);
    g.setFont(FontOptions(22.0f, Font::bold));
    g.drawText("DONALD D500", header.removeFromLeft(170), Justification::centredLeft);
    g.setColour(dd500::ui::Theme::textDim);
    g.setFont(FontOptions(13.0f));
    g.drawText("Linear Arithmetic Synthesizer", header.removeFromLeft(220), Justification::centredLeft);
    g.setColour(dd500::ui::Theme::panelEdge);
    g.drawHorizontalLine(52, 0.0f, static_cast<float>(getWidth()));
}

void DonaldD500Editor::resized() {
    auto r = getLocalBounds();
    auto header = r.removeFromTop(52).reduced(16, 0);
    header.removeFromLeft(400);
    presetBar_.setBounds(header);
    keyboard_.setBounds(r.removeFromBottom(72).reduced(8, 6));
    tabs_.setBounds(r.reduced(6, 2));
}

StringArray DonaldD500Editor::boundParameterIds() const {
    StringArray out;
    for (const auto* p : pages_) p->collectIds(out);
    return out;
}

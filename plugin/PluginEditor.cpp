// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include "PluginEditor.h"

#include <la/structure.h>

#include "PluginProcessor.h"
#include "SampleLoader.h"

namespace dd500::ui {

using namespace juce;

// ---------------------------------------------------------------- theme

const Colour Theme::background{0xff14161b};
const Colour Theme::panel{0xff1d2028};
const Colour Theme::panelEdge{0xff2b303b};
const Colour Theme::text{0xffe7e9ee};
const Colour Theme::textDim{0xff9aa2b1};
const Colour Theme::accent{0xffffa043};
const Colour Theme::accentLower{0xff3cc8bd};
const Colour Theme::track{0xff343a47};

LookAndFeel::LookAndFeel() {
    setColour(ResizableWindow::backgroundColourId, Theme::background);
    setColour(Label::textColourId, Theme::text);
    setColour(Slider::textBoxTextColourId, Theme::text);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour(Slider::textBoxHighlightColourId, Theme::soft(Theme::accent));
    setColour(Slider::rotarySliderFillColourId, Theme::accent);
    setColour(ToggleButton::tickColourId, Theme::accent);
    setColour(ComboBox::backgroundColourId, Theme::panelEdge);
    setColour(ComboBox::textColourId, Theme::text);
    setColour(ComboBox::outlineColourId, Theme::panelEdge);
    setColour(ComboBox::arrowColourId, Theme::textDim);
    setColour(PopupMenu::backgroundColourId, Theme::panel);
    setColour(PopupMenu::textColourId, Theme::text);
    setColour(PopupMenu::headerTextColourId, Theme::accent);
    setColour(PopupMenu::highlightedBackgroundColourId, Theme::soft(Theme::accent));
    setColour(PopupMenu::highlightedTextColourId, Theme::text);
    setColour(TextButton::buttonColourId, Theme::panelEdge);
    setColour(TextButton::buttonOnColourId, Theme::accent);
    setColour(TextButton::textColourOffId, Theme::text);
    setColour(TextButton::textColourOnId, Theme::background);
    setColour(ScrollBar::thumbColourId, Theme::track);
    setColour(MidiKeyboardComponent::keyDownOverlayColourId, Theme::accent);
    setColour(MidiKeyboardComponent::mouseOverKeyOverlayColourId, Theme::soft(Theme::accent));
    setColour(TextEditor::backgroundColourId, Theme::panelEdge);
    setColour(TextEditor::textColourId, Theme::text);
    setColour(TextEditor::outlineColourId, Theme::accent);
}

void LookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                   Slider& s) {
    const auto bounds = Rectangle<int>(x, y, w, h).toFloat().reduced(3.0f);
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
    g.setColour(s.findColour(Slider::rotarySliderFillColourId));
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
    g.setColour(on ? b.findColour(ToggleButton::tickColourId) : Theme::track);
    g.fillRoundedRectangle(r, 9.0f);
    const float d = 14.0f;
    const float cx = on ? r.getRight() - d * 0.5f - 2.0f : r.getX() + d * 0.5f + 2.0f;
    g.setColour(on ? Theme::background : (highlighted ? Theme::text : Theme::textDim));
    g.fillEllipse(cx - d * 0.5f, r.getCentreY() - d * 0.5f, d, d);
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

// ---------------------------------------------------------------- controls

ParamControl::ParamControl(AudioProcessorValueTreeState& apvts, const String& id, const String& caption,
                           Colour accent)
    : id_(id) {
    auto* param = apvts.getParameter(id);
    jassert(param != nullptr);
    caption_.setText(caption, dontSendNotification);
    caption_.setJustificationType(Justification::centred);
    caption_.setFont(FontOptions(13.0f));
    caption_.setColour(Label::textColourId, Theme::textDim);
    caption_.setMinimumHorizontalScale(0.75f);
    caption_.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(caption_);

    const String tip = param->getName(64);
    if (auto* choice = dynamic_cast<AudioParameterChoice*>(param)) {
        for (const auto& item : choice->choices) span_ = jmax(span_, item.length() > 7 ? 2 : 1);
        combo_ = std::make_unique<ComboBox>();
        combo_->addItemList(choice->choices, 1);
        combo_->setTooltip(tip);
        addAndMakeVisible(*combo_);
        comboAttachment_ = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, id, *combo_);
    } else if (dynamic_cast<AudioParameterBool*>(param) != nullptr) {
        toggle_ = std::make_unique<ToggleButton>();
        toggle_->setColour(ToggleButton::tickColourId, accent);
        toggle_->setTooltip(tip);
        addAndMakeVisible(*toggle_);
        toggleAttachment_ = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(apvts, id, *toggle_);
    } else {
        slider_ = std::make_unique<Slider>(Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
        slider_->setTextBoxStyle(Slider::TextBoxBelow, false, 90, 16);
        slider_->setTextBoxIsEditable(true);
        slider_->setRotaryParameters(MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
        slider_->setDoubleClickReturnValue(true, param->convertFrom0to1(param->getDefaultValue()));
        // Set here, not only in the LookAndFeel: the knob exists before it is
        // added under the editor, and the text box keeps its first colours.
        slider_->setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
        slider_->setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        slider_->setColour(Slider::textBoxTextColourId, Theme::text);
        slider_->setColour(Slider::rotarySliderFillColourId, accent);
        slider_->setTooltip(tip);
        addAndMakeVisible(*slider_);
        sliderAttachment_ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(apvts, id, *slider_);
    }
}

void ParamControl::resized() {
    auto r = getLocalBounds();
    caption_.setBounds(r.removeFromTop(17));
    if (slider_) slider_->setBounds(r);
    if (combo_) combo_->setBounds(r.withSizeKeepingCentre(r.getWidth() - 8, 24));
    if (toggle_) toggle_->setBounds(r.withSizeKeepingCentre(r.getWidth(), 28));
}

void ParamControl::setActive(bool active) {
    if (isEnabled() == active) return;
    setEnabled(active);
    setAlpha(active ? 1.0f : 0.3f);
}

// ---------------------------------------------------------------- structure picker

StructurePicker::StructurePicker(AudioProcessorValueTreeState& apvts, const String& id, Colour accent)
    : id_(id), accent_(accent) {
    auto* param = apvts.getParameter(id);
    jassert(param != nullptr);
    attachment_ = std::make_unique<ParameterAttachment>(*param, [this](float v) {
        value_ = roundToInt(v);
        repaint();
    });
    attachment_->sendInitialUpdate();
    setTooltip("Structure: how the two partials combine -- S synth, P sample, + mix, x ring modulation");
}

Rectangle<float> StructurePicker::cell(int index) const {
    const float w = static_cast<float>(getWidth()) / static_cast<float>(la::kNumStructures);
    return {w * static_cast<float>(index), 0.0f, w, static_cast<float>(getHeight())};
}

void StructurePicker::paint(Graphics& g) {
    for (int i = 0; i < la::kNumStructures; ++i) {
        const auto& s = la::kStructures[static_cast<std::size_t>(i)];
        const bool sel = value_ == i + 1;
        auto r = cell(i).reduced(2.0f);
        g.setColour(sel ? Theme::soft(accent_) : Theme::panelEdge);
        g.fillRoundedRectangle(r, 5.0f);
        if (sel) {
            g.setColour(accent_);
            g.drawRoundedRectangle(r, 5.0f, 1.5f);
        }
        auto diagram = r.reduced(4.0f, 6.0f);
        const auto label = diagram.removeFromBottom(13.0f);
        const float box = jmin(15.0f, diagram.getHeight(), (diagram.getWidth() - 10.0f) * 0.5f);
        const Rectangle<float> b1(diagram.getX(), diagram.getCentreY() - box * 0.5f, box, box);
        const Rectangle<float> b2(diagram.getRight() - box, b1.getY(), box, box);
        const float gap = b2.getX() - b1.getRight();
        auto drawBox = [&](Rectangle<float> b, la::PartialType t) {
            g.setColour(sel ? accent_ : Theme::textDim);
            g.drawRoundedRectangle(b, 3.0f, 1.2f);
            g.setFont(FontOptions(11.0f, Font::bold));
            g.drawText(t == la::PartialType::kPcm ? "P" : "S", b, Justification::centred);
        };
        drawBox(b1, s.p1);
        drawBox(b2, s.p2);
        g.setColour(sel ? Theme::text : Theme::textDim);
        g.setFont(FontOptions(13.0f, Font::bold));
        g.drawText(s.ring ? String(CharPointer_UTF8("\xc3\x97")) : String("+"),
                   Rectangle<float>(b1.getRight(), b1.getY(), gap, box), Justification::centred);
        g.setFont(FontOptions(11.0f));
        g.drawText(String(i + 1), label, Justification::centred);
    }
}

void StructurePicker::mouseDown(const MouseEvent& e) {
    for (int i = 0; i < la::kNumStructures; ++i)
        if (cell(i).contains(e.position)) {
            attachment_->setValueAsCompleteGesture(static_cast<float>(i + 1));
            return;
        }
}

// ---------------------------------------------------------------- envelope graph

EnvelopeView::EnvelopeView(AudioProcessorValueTreeState& apvts, StringArray times, StringArray levels,
                           String startLevel, String endLevel, bool bipolar, Colour accent)
    : apvts_(apvts), times_(std::move(times)), levels_(std::move(levels)), start_(std::move(startLevel)),
      end_(std::move(endLevel)), bipolar_(bipolar), accent_(accent) {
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
    const auto r = getLocalBounds().toFloat().reduced(6.0f, 5.0f);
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
    fill.lineTo(xOf(acc), yOf(0.0f));
    fill.lineTo(xOf(0.0f), yOf(0.0f));
    fill.closeSubPath();
    g.setColour(accent_.withAlpha(0.15f));
    g.fillPath(fill);
    g.setColour(accent_);
    g.strokePath(p, PathStrokeType(2.0f, PathStrokeType::curved, PathStrokeType::rounded));
}

// ---------------------------------------------------------------- sections and pages

namespace {
constexpr int kPad = 10;
constexpr int kTitle = 28;
}  // namespace

Section::Section(AudioProcessorValueTreeState& apvts, SectionSpec spec, Colour accent)
    : spec_(std::move(spec)), accent_(accent) {
    for (const auto& [id, caption] : spec_.controls) {
        controls_.push_back(std::make_unique<ParamControl>(apvts, id, caption, accent));
        addAndMakeVisible(*controls_.back());
    }
    if (spec_.top) {
        top_ = spec_.top();
        addAndMakeVisible(*top_);
    }
    if (spec_.toggle.isNotEmpty()) {
        toggle_ = std::make_unique<ToggleButton>();
        toggle_->setColour(ToggleButton::tickColourId, accent);
        toggle_->setTooltip(apvts.getParameter(spec_.toggle)->getName(64));
        addAndMakeVisible(*toggle_);
        toggleAttachment_ = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(apvts, spec_.toggle, *toggle_);
    }
}

std::vector<Point<int>> Section::cells(int& rows) const {
    const int cols = jmax(1, spec_.columns);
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

int Section::preferredHeight() const {
    int rows = 0;
    cells(rows);
    return kTitle + (top_ ? spec_.topHeight + 6 : 0) + rows * ParamControl::kHeight + kPad;
}

void Section::paint(Graphics& g) {
    g.setColour(Theme::panel);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
    g.setColour(Theme::panelEdge);
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 6.0f, 1.0f);
    g.setColour(accent_);
    g.setFont(FontOptions(13.0f, Font::bold));
    g.drawText(spec_.title.toUpperCase(), getLocalBounds().removeFromTop(kTitle).reduced(kPad, 0),
               Justification::centredLeft);
}

void Section::resized() {
    auto r = getLocalBounds().reduced(kPad, 0);
    auto title = r.removeFromTop(kTitle);
    if (toggle_) toggle_->setBounds(title.removeFromRight(44).withSizeKeepingCentre(44, 24));
    if (top_) {
        top_->setBounds(r.removeFromTop(spec_.topHeight));
        r.removeFromTop(6);
    }
    const int cols = jmax(1, spec_.columns);
    const int cellW = r.getWidth() / cols;
    int rows = 0;
    const auto grid = cells(rows);
    for (std::size_t i = 0; i < controls_.size(); ++i)
        controls_[i]->setBounds(r.getX() + grid[i].x * cellW, r.getY() + grid[i].y * ParamControl::kHeight,
                                jmin(controls_[i]->span(), cols) * cellW, ParamControl::kHeight);
}

void Section::collectIds(StringArray& out) const {
    if (spec_.toggle.isNotEmpty()) out.add(spec_.toggle);
    if (auto* picker = dynamic_cast<StructurePicker*>(top_.get())) out.add(picker->parameterId());
    for (const auto& c : controls_) out.add(c->parameterId());
}

void Section::collectControls(std::map<String, ParamControl*>& out) {
    for (auto& c : controls_) out[c->parameterId()] = c.get();
}

Page::Page(AudioProcessorValueTreeState& apvts, const std::vector<std::vector<SectionSpec>>& columns, Colour accent) {
    for (const auto& col : columns) {
        content_.columns.emplace_back();
        for (const auto& s : col) {
            content_.columns.back().push_back(std::make_unique<Section>(apvts, s, accent));
            content_.addAndMakeVisible(*content_.columns.back().back());
        }
    }
    content_.notice.setColour(Label::textColourId, accent);
    content_.notice.setFont(FontOptions(13.0f));
    content_.addChildComponent(content_.notice);
    viewport_.setViewedComponent(&content_, false);
    viewport_.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport_);
}

int Page::Content::layout(int width) {
    int top = kPad;
    if (notice.isVisible()) {
        notice.setBounds(kPad, kPad, width - 2 * kPad, 20);
        top += 24;
    }
    const int n = static_cast<int>(columns.size());
    const int colW = (width - kPad * (n + 1)) / jmax(1, n);
    int height = top;
    for (int c = 0; c < n; ++c) {
        int y = top;
        for (auto& s : columns[static_cast<std::size_t>(c)]) {
            const int h = s->preferredHeight();
            s->setBounds(kPad + c * (colW + kPad), y, colW, h);
            y += h + kPad;
        }
        height = jmax(height, y);
    }
    return height;
}

void Page::resized() {
    viewport_.setBounds(getLocalBounds());
    const int w = viewport_.getMaximumVisibleWidth();
    content_.setSize(w, content_.layout(w));
}

void Page::setNotice(const String& text) {
    if (content_.notice.isVisible() == text.isNotEmpty() && content_.notice.getText() == text) return;
    content_.notice.setText(text, dontSendNotification);
    content_.notice.setVisible(text.isNotEmpty());
    resized();
}

void Page::collectIds(StringArray& out) const {
    for (const auto& col : content_.columns)
        for (const auto& s : col) s->collectIds(out);
}

void Page::collectControls(std::map<String, ParamControl*>& out) {
    for (auto& col : content_.columns)
        for (auto& s : col) s->collectControls(out);
}

// ---------------------------------------------------------------- architecture strip

ArchitectureStrip::ArchitectureStrip(AudioProcessorValueTreeState& apvts) : apvts_(apvts) {
    state_ = read();
    startTimerHz(15);
}

ArchitectureStrip::State ArchitectureStrip::read() const {
    auto v = [this](const char* id) { return apvts_.getRawParameterValue(id)->load(); };
    State s;
    s.keyMode = roundToInt(v("keyMode"));
    const char* t[2] = {"u_", "l_"};
    for (int i = 0; i < 2; ++i) {
        const String p(t[i]);
        s.structure[i] = roundToInt(apvts_.getRawParameterValue(p + "structure")->load());
        s.ringContinuous[i] = apvts_.getRawParameterValue(p + "ringMode")->load() > 0.5f;
        s.ringMix[i] = roundToInt(apvts_.getRawParameterValue(p + "ringMix")->load());
        s.on[i][0] = apvts_.getRawParameterValue(p + "p1On")->load() > 0.5f;
        s.on[i][1] = apvts_.getRawParameterValue(p + "p2On")->load() > 0.5f;
    }
    return s;
}

void ArchitectureStrip::timerCallback() {
    const auto s = read();
    if (!(s == state_)) {
        state_ = s;
        repaint();
    }
}

void ArchitectureStrip::setSelected(int page) {
    selected_ = page;
    repaint();
}

void ArchitectureStrip::resized() {
    auto r = getLocalBounds().toFloat().reduced(0.0f, 4.0f);
    perfRect_ = r.removeFromLeft(150.0f);
    r.removeFromLeft(10.0f);
    const float toneW = (r.getWidth() - 10.0f) * 0.5f;
    for (int tone = 0; tone < 2; ++tone) {
        auto area = r.removeFromLeft(toneW);
        r.removeFromLeft(10.0f);
        auto nodes = area.reduced(10.0f, 8.0f);
        nodes.removeFromLeft(78.0f);                       // the tone's name
        const float opW = 26.0f;   // room for the structure's + or x between P1 and P2
        const float w = (nodes.getWidth() - 10.0f - opW) / 3.0f;
        const int base = tone == 0 ? kUpperTone : kLowerTone;
        nodeRects_[base] = nodes.removeFromLeft(w);
        nodes.removeFromLeft(10.0f);
        nodeRects_[base + 1] = nodes.removeFromLeft(w);
        nodes.removeFromLeft(opW);
        nodeRects_[base + 2] = nodes.removeFromLeft(w);
    }
}

void ArchitectureStrip::paintTone(Graphics& g, int tone, Rectangle<float> area) {
    const Colour accent = tone == 0 ? Theme::accent : Theme::accentLower;
    const bool silent = (tone == 1 && state_.keyMode == 0);
    g.setColour(Theme::panel);
    g.fillRoundedRectangle(area, 6.0f);
    g.setColour(Theme::panelEdge);
    g.drawRoundedRectangle(area.reduced(0.5f), 6.0f, 1.0f);

    auto name = area.reduced(12.0f, 8.0f).removeFromLeft(74.0f);
    g.setColour(silent ? Theme::textDim : accent);
    g.setFont(FontOptions(15.0f, Font::bold));
    g.drawText(tone == 0 ? "UPPER" : "LOWER", name.removeFromTop(name.getHeight() * 0.55f), Justification::bottomLeft);
    g.setColour(Theme::textDim);
    g.setFont(FontOptions(11.0f));
    const char* const modes[3] = {"Whole", "Dual", "Split"};
    g.drawText(silent ? String("silent (Whole)") : String(modes[jlimit(0, 2, state_.keyMode)]), name,
               Justification::topLeft);

    const auto& s = la::structure(state_.structure[tone]);
    const int base = tone == 0 ? kUpperTone : kLowerTone;
    for (int k = 0; k < 3; ++k) {
        const auto r = nodeRects_[base + k];
        const bool sel = selected_ == base + k;
        const bool off = k > 0 && !state_.on[tone][k - 1];
        g.setColour(sel ? Theme::soft(accent) : Theme::panelEdge);
        g.fillRoundedRectangle(r, 5.0f);
        if (sel) {
            g.setColour(accent);
            g.drawRoundedRectangle(r, 5.0f, 1.5f);
        }
        const float alpha = (silent ? 0.5f : 1.0f) * (off ? 0.4f : 1.0f);
        if (k == 0) {
            g.setColour(Theme::text.withAlpha(alpha));
            g.setFont(FontOptions(13.0f, Font::bold));
            g.drawText("Tone", r.withTrimmedBottom(r.getHeight() * 0.4f), Justification::centredBottom);
            g.setColour(Theme::textDim.withAlpha(alpha));
            g.setFont(FontOptions(11.0f));
            g.drawText("Structure " + String(state_.structure[tone]), r.withTrimmedTop(r.getHeight() * 0.6f),
                       Justification::centredTop);
        } else {
            const bool pcm = (k == 1 ? s.p1 : s.p2) == la::PartialType::kPcm;
            g.setColour(Theme::text.withAlpha(alpha));
            g.setFont(FontOptions(13.0f, Font::bold));
            g.drawText("P" + String(k) + (pcm ? "  PCM" : "  Synth"), r.withTrimmedBottom(r.getHeight() * 0.4f),
                       Justification::centredBottom);
            g.setColour(Theme::textDim.withAlpha(alpha));
            g.setFont(FontOptions(11.0f));
            g.drawText(off ? String("off") : String(pcm ? "sample" : "oscillator"),
                       r.withTrimmedTop(r.getHeight() * 0.6f), Justification::centredTop);
        }
    }
    // The structure's operator between P1 and P2.
    const auto a = nodeRects_[base + 1], b = nodeRects_[base + 2];
    const Rectangle<float> op(a.getRight(), a.getY(), b.getX() - a.getRight(), a.getHeight());
    const bool ring = state_.ringContinuous[tone] ? state_.ringMix[tone] > 0 : s.ring;
    g.setColour(ring ? accent : Theme::textDim);
    g.setFont(FontOptions(20.0f, Font::bold));
    g.drawText(ring ? String(CharPointer_UTF8("\xc3\x97")) : String("+"), op, Justification::centred);
}

void ArchitectureStrip::paint(Graphics& g) {
    const bool selPerf = selected_ == kPerformance;
    g.setColour(selPerf ? Theme::soft(Theme::accent) : Theme::panel);
    g.fillRoundedRectangle(perfRect_, 6.0f);
    g.setColour(selPerf ? Theme::accent : Theme::panelEdge);
    g.drawRoundedRectangle(perfRect_.reduced(0.5f), 6.0f, selPerf ? 1.5f : 1.0f);
    g.setColour(Theme::text);
    g.setFont(FontOptions(14.0f, Font::bold));
    g.drawText("Performance", perfRect_.withTrimmedBottom(perfRect_.getHeight() * 0.45f), Justification::centredBottom);
    g.setColour(Theme::textDim);
    g.setFont(FontOptions(11.0f));
    g.drawText("keys, effects, output", perfRect_.withTrimmedTop(perfRect_.getHeight() * 0.58f),
               Justification::centredTop);

    const float left = perfRect_.getRight() + 10.0f;
    const float toneW = (static_cast<float>(getWidth()) - left - 10.0f) * 0.5f;
    for (int tone = 0; tone < 2; ++tone) {
        const Rectangle<float> area(left + static_cast<float>(tone) * (toneW + 10.0f), perfRect_.getY(), toneW,
                                    perfRect_.getHeight());
        paintTone(g, tone, area);
    }
}

void ArchitectureStrip::mouseDown(const MouseEvent& e) {
    int page = -1;
    if (perfRect_.contains(e.position)) page = kPerformance;
    for (int i = kUpperTone; i < kNumPages; ++i)
        if (nodeRects_[i].contains(e.position)) page = i;
    if (page >= 0 && onSelect) onSelect(page);
}

// ---------------------------------------------------------------- setting bar

SettingBar::SettingBar(AudioProcessorValueTreeState& apvts, const String& id, const String& name,
                       const String& tooltip)
    : id_(id) {
    label_.setText(name, dontSendNotification);
    label_.setJustificationType(Justification::centredRight);
    label_.setFont(FontOptions(12.5f));
    label_.setColour(Label::textColourId, Theme::textDim);
    addAndMakeVisible(label_);
    bar_.setColour(Slider::trackColourId, Theme::accent.withAlpha(0.3f));
    bar_.setColour(Slider::textBoxTextColourId, Theme::text);
    bar_.setColour(Slider::textBoxOutlineColourId, Theme::panelEdge);
    bar_.setTooltip(tooltip);
    addAndMakeVisible(bar_);
    attachment_ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(apvts, id, bar_);
    if (auto* p = apvts.getParameter(id))
        bar_.setDoubleClickReturnValue(true, static_cast<double>(p->convertFrom0to1(p->getDefaultValue())));
}

void SettingBar::resized() {
    auto r = getLocalBounds();
    label_.setBounds(r.removeFromLeft(62));
    bar_.setBounds(r.reduced(2, 13));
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
    prev_.setTooltip("Previous preset");
    next_.setTooltip("Next preset");
    save_.onClick = [this] { save(); };
    load_.onClick = [this] { load(); };
    samples_.setTooltip("Opens the folder for your own samples (WAV / AIFF / FLAC); "
                        "they are loaded when the plugin starts.");
    samples_.onClick = [] {
        auto folder = userSampleFolder();
        if (folder.createDirectory()) folder.startAsProcess();
    };
    refresh();
    current_ = entryForProgram(proc_.getCurrentProgram());
    for (std::size_t i = 0; i < entries_.size(); ++i)   // a user preset loaded last wins
        if (proc_.currentUserPreset() != File() && entries_[i].file == proc_.currentUserPreset())
            current_ = static_cast<int>(i);
    combo_.setSelectedId(current_ + 1, dontSendNotification);
    proc_.programChanges().addChangeListener(this);
}

PresetBar::~PresetBar() { proc_.programChanges().removeChangeListener(this); }

int PresetBar::entryForProgram(int program) const {
    for (std::size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].factoryIndex == program) return static_cast<int>(i);
    return -1;
}

void PresetBar::changeListenerCallback(ChangeBroadcaster*) {
    const auto user = proc_.currentUserPreset();
    if (user != File()) {
        for (std::size_t i = 0; i < entries_.size(); ++i)
            if (entries_[i].file == user) {
                current_ = static_cast<int>(i);
                combo_.setSelectedId(current_ + 1, dontSendNotification);
            }
        return;
    }
    const int program = proc_.getCurrentProgram();
    if (current_ >= 0 && current_ < static_cast<int>(entries_.size())
        && entries_[static_cast<std::size_t>(current_)].factoryIndex == program)
        return;
    const int entry = entryForProgram(program);
    if (entry < 0) return;
    current_ = entry;
    combo_.setSelectedId(current_ + 1, dontSendNotification);
}

void PresetBar::refresh() {
    entries_.clear();
    const auto& factory = proc_.factoryPresets();
    for (std::size_t i = 0; i < factory.size(); ++i)
        entries_.push_back({factory[i].name, factory[i].category, static_cast<int>(i), {}});
    // The menu groups by category and name; program numbers stay fixed apart from it.
    std::stable_sort(entries_.begin(), entries_.end(), [](const Entry& a, const Entry& b) {
        if ((a.category == "Init") != (b.category == "Init")) return a.category == "Init";
        if (a.category != b.category) return a.category < b.category;
        return a.name < b.name;
    });
    for (const auto& f : proc_.userPresetFiles()) entries_.push_back({f.getFileNameWithoutExtension(), "User", -1, f});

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
    else proc_.loadUserPreset(e.file);
    current_ = index;
    combo_.setSelectedId(index + 1, dontSendNotification);
}

void PresetBar::step(int delta) {
    const int n = static_cast<int>(entries_.size());
    if (n > 0) select(((current_ + delta) % n + n) % n);
}

void PresetBar::save() {
    const auto folder = proc_.userPresetDirectory();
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
    chooser_ = std::make_unique<FileChooser>("Load preset", proc_.userPresetDirectory(), "*.d500;*.json");
    chooser_->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [this](const FileChooser& fc) {
                              const auto file = fc.getResult();
                              if (!file.existsAsFile()) return;
                              StringArray problems;
                              if (proc_.loadUserPreset(file, &problems))
                                  combo_.setText(file.getFileNameWithoutExtension(), dontSendNotification);
                              if (!problems.isEmpty())
                                  AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "Preset",
                                                                   problems.joinIntoString("\n"));
                          });
}

void PresetBar::resized() {
    auto r = getLocalBounds().reduced(0, 9);
    samples_.setBounds(r.removeFromRight(78));
    r.removeFromRight(6);
    load_.setBounds(r.removeFromRight(60));
    r.removeFromRight(4);
    save_.setBounds(r.removeFromRight(60));
    r.removeFromRight(10);
    next_.setBounds(r.removeFromRight(34));
    r.removeFromRight(4);
    combo_.setBounds(r.removeFromRight(jmin(300, r.getWidth() - 38)));
    r.removeFromRight(4);
    prev_.setBounds(r.removeFromRight(34));
}

// ---------------------------------------------------------------- page content

namespace {

using Controls = std::vector<std::pair<String, String>>;

Controls ids(const String& prefix, std::initializer_list<std::pair<const char*, const char*>> list) {
    Controls c;
    for (const auto& [id, caption] : list) c.emplace_back(prefix + id, caption);
    return c;
}

using Columns = std::vector<std::vector<SectionSpec>>;

Columns performancePage(AudioProcessorValueTreeState&) {
    return {
        {
            {"Keyboard", {}, ids("", {{"keyMode", "Key Mode"}, {"splitPoint", "Split At"}, {"toneBalance", "Upper / Lower"},
                                      {"polyphony", "Voices"}}), 4, 0, nullptr},
            {"Performance", {}, ids("", {{"bendRange", "Bend Range"}, {"portamento", "Portamento"},
                                         {"portaTime", "Glide Time"}, {"wheelVibrato", "Wheel Vibrato"},
                                         {"atVibrato", "Touch Vibrato"}}), 5, 0, nullptr},
            {"Output", {}, ids("", {{"oversampling", "Oversampling"}, {"patchLevel", "Patch Level"},
                                    {"master", "Master"}, {"limiterOn", "Limiter"}}), 4, 0, nullptr},
        },
        {
            {"Chorus / Rotary", {}, ids("", {{"chorusMode", "Mode"}, {"chorusRate", "Rate"}, {"chorusDepth", "Depth"},
                                             {"chorusMix", "Mix"}, {"rotarySpeed", "Rotor"}}), 5, 0, nullptr},
            {"Equalizer", {}, ids("", {{"eqLowGain", "Low"}, {"eqMid1Gain", "Mid 1"}, {"eqMid2Gain", "Mid 2"},
                                       {"eqHighGain", "High"}, {"eqLowFreq", "Low Freq"}, {"eqMid1Freq", "Mid 1 Freq"},
                                       {"eqMid2Freq", "Mid 2 Freq"}, {"eqHighFreq", "High Freq"}}), 4, 0, nullptr},
        },
        {
            {"80s DAC", "lofiOn", ids("", {{"lofiBits", "Bits"}, {"lofiRate", "Rate"}, {"lofiTone", "Tone"},
                                           {"lofiMix", "Mix"}}), 4, 0, nullptr},
            {"Reverb", {}, ids("", {{"reverbMix", "Mix"}, {"reverbDecay", "Decay"}, {"reverbSize", "Size"},
                                    {"reverbDamping", "Damping"}, {"reverbPredelay", "Predelay"},
                                    {"reverbWidth", "Width"}}), 6, 0, nullptr},
            {"Delay", "delayOn", ids("", {{"delaySync", "Sync"}, {"delayTime", "Time"}, {"delayFeedback", "Feedback"},
                                          {"delayDamping", "Damping"}, {"delayMix", "Mix"},
                                          {"delayPingPong", "Ping-Pong"}}), 3, 0, nullptr},
        },
    };
}

Columns tonePage(AudioProcessorValueTreeState& apvts, const String& t, Colour accent) {
    Columns cols(3);
    cols[0].push_back({"Structure", {},
                       ids(t, {{"ringMode", "Ring Mode"}, {"ringMix", "Ring Mix"}, {"balance", "P1 / P2"},
                               {"level", "Level"}, {"keyShift", "Key Shift"}, {"fine", "Fine Tune"},
                               {"p1On", "P1 On"}, {"p2On", "P2 On"}}),
                       5, 62, [&apvts, t, accent] {
                           return std::make_unique<StructurePicker>(apvts, t + "structure", accent);
                       }});
    for (int k = 1; k <= 3; ++k) {
        const String l = t + "lfo" + String(k);
        cols[1].push_back({"LFO " + String(k), {},
                           {{l + "Wave", "Wave"}, {l + "Rate", "Rate"}, {l + "Delay", "Delay"}, {l + "Sync", "Sync"}},
                           5, 0, nullptr});
    }
    cols[2].push_back({"Pitch Envelope", {},
                       ids(t, {{"penvT1", "Time 1"}, {"penvT2", "Time 2"}, {"penvT3", "Time 3"}, {"penvT4", "Release"},
                               {"penvVelo", "Velocity"}, {"penvL0", "Start"}, {"penvL1", "Level 1"},
                               {"penvL2", "Level 2"}, {"penvSus", "Sustain"}, {"penvEnd", "End"},
                               {"penvTimeKf", "Time Key F."}}),
                       5, 84, [&apvts, t, accent] {
                           return std::make_unique<EnvelopeView>(
                               apvts, StringArray{t + "penvT1", t + "penvT2", t + "penvT3", t + "penvT4"},
                               StringArray{t + "penvL1", t + "penvL2", t + "penvSus"}, t + "penvL0", t + "penvEnd",
                               true, accent);
                       }});
    return cols;
}

Columns partialPage(AudioProcessorValueTreeState& apvts, const String& p, Colour accent) {
    Columns cols(3);
    cols[0].push_back({"Source", {},
                       ids(p, {{"wave", "Wave"}, {"pw", "Pulse Width"}, {"pwVelo", "PW Velocity"}, {"pwLfo", "PW LFO"},
                               {"pwLfoDepth", "PW Depth"}, {"sample", "PCM Sample"}}),
                       5, 0, nullptr});
    cols[0].push_back({"Pitch", {},
                       ids(p, {{"coarse", "Coarse"}, {"fine", "Fine"}, {"keyfollow", "Key Follow"},
                               {"pitchLfo", "Vibrato LFO"}, {"pitchLfoDepth", "Vibrato"}, {"pitchEnv", "Pitch Env"},
                               {"bender", "Bender"}}),
                       5, 0, nullptr});
    cols[1].push_back({"TVF  Filter", p + "tvfOn",
                       ids(p, {{"cutoff", "Cutoff"}, {"reso", "Resonance"}, {"envDepth", "Env Depth"},
                               {"tvfKf", "Key Follow"}, {"tvfVelo", "Velocity"}, {"bias", "Bias"},
                               {"biasPoint", "Bias Point"}, {"biasLevel", "Bias Level"}, {"tvfLfo", "LFO"},
                               {"tvfLfoDepth", "LFO Depth"}}),
                       5, 0, nullptr});
    cols[1].push_back({"TVF Envelope", {},
                       ids(p, {{"tvfT1", "Time 1"}, {"tvfT2", "Time 2"}, {"tvfT3", "Time 3"}, {"tvfT4", "Time 4"},
                               {"tvfT5", "Release"}, {"tvfL1", "Level 1"}, {"tvfL2", "Level 2"}, {"tvfL3", "Level 3"},
                               {"tvfSus", "Sustain"}, {"tvfEnd", "End"}, {"tvfTimeKf", "Time Key F."}}),
                       5, 76, [&apvts, p, accent] {
                           return std::make_unique<EnvelopeView>(
                               apvts, StringArray{p + "tvfT1", p + "tvfT2", p + "tvfT3", p + "tvfT4", p + "tvfT5"},
                               StringArray{p + "tvfL1", p + "tvfL2", p + "tvfL3", p + "tvfSus"}, String(), p + "tvfEnd",
                               false, accent);
                       }});
    cols[2].push_back({"TVA  Amplifier", {},
                       ids(p, {{"level", "Level"}, {"velo", "Velocity"}, {"tvaLfo", "LFO"}, {"tvaLfoDepth", "Tremolo"},
                               {"tvaTimeKf", "Time Key F."}}),
                       5, 0, nullptr});
    cols[2].push_back({"TVA Envelope", {},
                       ids(p, {{"tvaT1", "Time 1"}, {"tvaT2", "Time 2"}, {"tvaT3", "Time 3"}, {"tvaT4", "Time 4"},
                               {"tvaT5", "Release"}, {"tvaL1", "Level 1"}, {"tvaL2", "Level 2"}, {"tvaL3", "Level 3"},
                               {"tvaSus", "Sustain"}}),
                       5, 76, [&apvts, p, accent] {
                           return std::make_unique<EnvelopeView>(
                               apvts, StringArray{p + "tvaT1", p + "tvaT2", p + "tvaT3", p + "tvaT4", p + "tvaT5"},
                               StringArray{p + "tvaL1", p + "tvaL2", p + "tvaL3", p + "tvaSus"}, String(), String(),
                               false, accent);
                       }});
    return cols;
}

}  // namespace

}  // namespace dd500::ui

// ---------------------------------------------------------------- editor

using namespace juce;
namespace ui = dd500::ui;

DonaldD500Editor::DonaldD500Editor(DonaldD500Processor& proc)
    : AudioProcessorEditor(proc), apvts_(proc.parameters()), presetBar_(proc),
      transposeBar_(proc.parameters(), "transpose", "Transpose",
                    "Transpose: shifts the keys by semitones (yours: presets leave it alone)"),
      tuneBar_(proc.parameters(), "tune", "Tune",
               "Tune: the pitch of the whole instrument in cents, to match a band (presets leave it alone)"),
      strip_(proc.parameters()),
      keyboard_(proc.keyboardState(), MidiKeyboardComponent::horizontalKeyboard) {
    setLookAndFeel(&lnf_);

    pages_.push_back(std::make_unique<ui::Page>(apvts_, ui::performancePage(apvts_), ui::Theme::accent));
    for (int tone = 0; tone < 2; ++tone) {
        const String t = tone == 0 ? "u_" : "l_";
        const Colour accent = tone == 0 ? ui::Theme::accent : ui::Theme::accentLower;
        pages_.push_back(std::make_unique<ui::Page>(apvts_, ui::tonePage(apvts_, t, accent), accent));
        pages_.push_back(std::make_unique<ui::Page>(apvts_, ui::partialPage(apvts_, t + "p1_", accent), accent));
        pages_.push_back(std::make_unique<ui::Page>(apvts_, ui::partialPage(apvts_, t + "p2_", accent), accent));
    }
    for (auto& p : pages_) {
        p->collectControls(controls_);
        addChildComponent(*p);
    }
    pickerIds_ = {"u_structure", "l_structure"};

    strip_.onSelect = [this](int page) { showPage(page); };
    keysButton_.setClickingTogglesState(true);
    keysButton_.setToggleState(true, dontSendNotification);
    keysButton_.setTooltip("Show or hide the on-screen keyboard");
    keysButton_.onClick = [this] {
        keyboard_.setVisible(keysButton_.getToggleState());
        resized();
    };

    keyboard_.setAvailableRange(kKeyboardLow, kKeyboardHigh);
    keyboard_.setScrollButtonsVisible(false);
    keyboard_.setWantsKeyboardFocus(false);

    addAndMakeVisible(presetBar_);
    addAndMakeVisible(transposeBar_);
    addAndMakeVisible(tuneBar_);
    addAndMakeVisible(strip_);
    addAndMakeVisible(keyboard_);
    addAndMakeVisible(keysButton_);

    buildRules();
    showPage(ui::kPerformance);
    updateContext();
    startTimerHz(10);

    setResizable(true, true);
    setResizeLimits(980, 640, 2400, 1600);
    setSize(kDefaultWidth, kDefaultHeight);
}

DonaldD500Editor::~DonaldD500Editor() { setLookAndFeel(nullptr); }

String DonaldD500Editor::pageName(int page) const {
    static const char* const kNames[ui::kNumPages] = {"Performance", "Upper_Tone", "Upper_P1", "Upper_P2",
                                                       "Lower_Tone", "Lower_P1", "Lower_P2"};
    return (page >= 0 && page < ui::kNumPages) ? String(kNames[page]) : String();
}

void DonaldD500Editor::showPage(int page) {
    if (page < 0 || page >= ui::kNumPages) return;
    current_ = page;
    for (int i = 0; i < ui::kNumPages; ++i) pages_[static_cast<std::size_t>(i)]->setVisible(i == page);
    strip_.setSelected(page);
}

// Which controls mean something right now. A rule names a parameter id and a
// predicate over the current values; ids without a rule are always live.
void DonaldD500Editor::buildRules() {
    auto value = [this](const String& id) { return apvts_.getRawParameterValue(id)->load(); };
    auto rule = [this](const String& id, std::function<bool()> f) { rules_.emplace_back(id, std::move(f)); };

    rule("splitPoint", [value] { return roundToInt(value("keyMode")) == 2; });
    rule("toneBalance", [value] { return roundToInt(value("keyMode")) == 1; });
    rule("portaTime", [value] { return value("portamento") > 0.5f; });
    for (const char* id : {"chorusDepth", "chorusMix"})
        rule(id, [value] { return roundToInt(value("chorusMode")) != 0; });
    // Rate drives chorus, ensemble and dimension; the rotary has its own rotor speeds.
    rule("chorusRate", [value] { const int m = roundToInt(value("chorusMode")); return m >= 1 && m <= 3; });
    rule("rotarySpeed", [value] { return roundToInt(value("chorusMode")) == 4; });
    for (const char* id : {"lofiBits", "lofiRate", "lofiTone", "lofiMix"})
        rule(id, [value] { return value("lofiOn") > 0.5f; });
    for (const char* id : {"delaySync", "delayFeedback", "delayDamping", "delayMix", "delayPingPong"})
        rule(id, [value] { return value("delayOn") > 0.5f; });
    // The time knob only counts when the echo is on and not synced to the host.
    rule("delayTime", [value] { return value("delayOn") > 0.5f && roundToInt(value("delaySync")) == 0; });
    for (const char* id : {"reverbDecay", "reverbSize", "reverbDamping", "reverbPredelay", "reverbWidth"})
        rule(id, [value] { return value("reverbMix") > 0.0005f; });

    for (const String t : {"u_", "l_"}) {
        rule(t + "ringMix", [value, t] { return value(t + "ringMode") > 0.5f; });
        for (int n = 1; n <= 2; ++n) {
            const String p = t + "p" + String(n) + "_";
            auto on = [value, t, n] { return value(t + "p" + String(n) + "On") > 0.5f; };
            auto pcm = [value, t, n] {
                const auto& s = la::structure(roundToInt(value(t + "structure")));
                return (n == 1 ? s.p1 : s.p2) == la::PartialType::kPcm;
            };
            auto tvf = [value, p, on] { return on() && value(p + "tvfOn") > 0.5f; };

            rule(p + "sample", [on, pcm] { return on() && pcm(); });
            rule(p + "wave", [on, pcm] { return on() && !pcm(); });
            for (const char* id : {"pw", "pwVelo", "pwLfo", "pwLfoDepth"})
                rule(p + id, [on, pcm, value, p] {
                    return on() && !pcm() && roundToInt(value(p + "wave")) == 1;   // Square
                });
            for (const char* id : {"cutoff", "reso", "envDepth", "tvfKf", "tvfVelo", "bias", "tvfLfo", "tvfLfoDepth",
                                   "tvfT1", "tvfT2", "tvfT3", "tvfT4", "tvfT5", "tvfL1", "tvfL2", "tvfL3", "tvfSus",
                                   "tvfEnd", "tvfTimeKf"})
                rule(p + id, tvf);
            for (const char* id : {"biasPoint", "biasLevel"})
                rule(p + id, [tvf, value, p] { return tvf() && roundToInt(value(p + "bias")) != 0; });
            for (const char* id : {"coarse", "fine", "keyfollow", "pitchLfo", "pitchLfoDepth", "pitchEnv", "bender",
                                   "level", "velo", "tvaLfo", "tvaLfoDepth", "tvaTimeKf", "tvaT1", "tvaT2", "tvaT3",
                                   "tvaT4", "tvaT5", "tvaL1", "tvaL2", "tvaL3", "tvaSus"})
                rule(p + id, on);
        }
    }
}

void DonaldD500Editor::updateContext() {
    for (const auto& [id, live] : rules_) {
        const bool a = live();
        active_[id] = a;
        if (auto it = controls_.find(id); it != controls_.end()) it->second->setActive(a);
    }
    const bool whole = roundToInt(apvts_.getRawParameterValue("keyMode")->load()) == 0;
    const String notice = whole ? "The Lower tone is silent in the Whole key mode -- choose Dual or Split on the "
                                  "Performance page to hear it."
                                : String();
    for (int page : {ui::kLowerTone, ui::kLowerP1, ui::kLowerP2})
        pages_[static_cast<std::size_t>(page)]->setNotice(notice);
}

bool DonaldD500Editor::isControlActive(const String& id) const {
    const auto it = active_.find(id);
    return it == active_.end() || it->second;
}

void DonaldD500Editor::paint(Graphics& g) {
    g.fillAll(ui::Theme::background);
    auto header = getLocalBounds().removeFromTop(52).reduced(16, 0);
    g.setColour(ui::Theme::text);
    g.setFont(FontOptions(22.0f, Font::bold));
    g.drawText("DONALD D500", header.removeFromLeft(170), Justification::centredLeft);
    g.setColour(ui::Theme::textDim);
    g.setFont(FontOptions(13.0f));
    g.drawText("Linear Arithmetic Synthesizer", header.removeFromLeft(185), Justification::centredLeft);
}

void DonaldD500Editor::resized() {
    auto r = getLocalBounds();
    auto header = r.removeFromTop(52).reduced(16, 0);
    header.removeFromLeft(365);   // the title
    transposeBar_.setBounds(header.removeFromLeft(130));
    header.removeFromLeft(4);
    tuneBar_.setBounds(header.removeFromLeft(140));
    presetBar_.setBounds(header);

    auto stripRow = r.removeFromTop(78).reduced(12, 2);
    keysButton_.setBounds(stripRow.removeFromRight(56).withSizeKeepingCentre(56, 28));
    stripRow.removeFromRight(10);
    strip_.setBounds(stripRow);

    if (keyboard_.isVisible()) {
        // The whole range C1..C8 across the full width: the key width
        // follows the window.
        keyboard_.setBounds(r.removeFromBottom(64).reduced(8, 4));
        int whiteKeys = 0;
        for (int note = kKeyboardLow; note <= kKeyboardHigh; ++note)
            whiteKeys += MidiMessage::isMidiNoteBlack(note) ? 0 : 1;
        keyboard_.setKeyWidth(static_cast<float>(keyboard_.getWidth()) / static_cast<float>(whiteKeys));
        keyboard_.setLowestVisibleKey(kKeyboardLow);
    }
    const auto pageArea = r.reduced(2, 4);
    for (auto& p : pages_) p->setBounds(pageArea);
}

StringArray DonaldD500Editor::boundParameterIds() const {
    StringArray out;
    for (const auto& p : pages_) p->collectIds(out);
    out.add(transposeBar_.parameterId());
    out.add(tuneBar_.parameterId());
    return out;
}

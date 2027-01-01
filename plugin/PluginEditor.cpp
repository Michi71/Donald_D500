// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include "PluginEditor.h"

#include <la/structure.h>

#include "FontData.h"
#include "PluginProcessor.h"
#include "SampleLoader.h"

namespace dd500::ui {

using namespace juce;

namespace {

Colour rgb(uint32 v) { return Colour(0xff000000u | v); }

String utf8(const char* s) { return String(CharPointer_UTF8(s)); }

void fillVertical(Graphics& g, Rectangle<float> r, Colour top, Colour bottom) {
    g.setGradientFill(ColourGradient(top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false));
    g.fillRect(r);
}

// A lamp's halo: a few soft layers around `r`.
void glow(Graphics& g, Rectangle<float> r, Colour c, float radius) {
    for (int i = 3; i >= 1; --i) {
        const float e = radius * static_cast<float>(i) / 3.0f;
        g.setColour(c.withAlpha(0.12f));
        g.fillRoundedRectangle(r.expanded(e), e + 1.0f);
    }
}

void label(Graphics& g, const String& s, Rectangle<float> r, const Font& f, Colour c,
           Justification j = Justification::centredLeft) {
    g.setColour(c);
    g.setFont(f);
    g.drawText(s, r, j, false);
}

// A section title sitting on its rule, as on the panel.
void ruleTitle(Graphics& g, const String& s, Rectangle<float> r, Colour background) {
    const auto f = Theme::font(11.0f, Font::plain, 1.2f);
    const float lineY = r.getY() + 7.0f;
    g.setColour(Theme::blueLine);
    g.fillRect(r.getX(), lineY, r.getWidth(), 1.0f);
    const float w = jmin(r.getWidth(), GlyphArrangement::getStringWidth(f, s) + 18.0f);
    const auto box = Rectangle<float>(w, 16.0f).withCentre({r.getCentreX(), lineY});
    g.setColour(background);
    g.fillRect(box);
    label(g, s, box, f, Theme::blue, Justification::centred);
}

// The fonts are compiled in (assets/fonts), so the panel looks the same on
// every system.
Typeface::Ptr embedded(const char* data, int size) {
    return Typeface::createSystemTypefaceFor(data, static_cast<size_t>(size));
}
Typeface::Ptr narrowFace(bool bold) {
    static const Typeface::Ptr regular =
        embedded(FontData::RobotoCondensedRegular_ttf, FontData::RobotoCondensedRegular_ttfSize);
    static const Typeface::Ptr heavy = embedded(FontData::RobotoCondensedBold_ttf, FontData::RobotoCondensedBold_ttfSize);
    return bold ? heavy : regular;
}
Typeface::Ptr monoFace() {
    static const Typeface::Ptr face = embedded(FontData::RobotoMonoRegular_ttf, FontData::RobotoMonoRegular_ttfSize);
    return face;
}

// Roboto Condensed runs a little wider than the Arial Narrow of the design.
constexpr float kNarrowScale = 0.93f;

}  // namespace

// ---------------------------------------------------------------- theme

const Colour Theme::text{0xffd6dde2};
const Colour Theme::textDim{0xff778188};
const Colour Theme::caption{0xff9ba8b0};
const Colour Theme::blue{0xff75b7df};
const Colour Theme::blueBright{0xff90d2fa};
const Colour Theme::blueLine{0xff70b8e7};
const Colour Theme::lcd{0xff7cf791};
const Colour Theme::lcdDim{0xff68c977};
const Colour Theme::readout{0xff66d77d};
const Colour Theme::deck{0xff2f343a};
const Colour Theme::panel{0xff171a1d};

// `px` is the CSS size of the design; `kerning` its letter-spacing in pixels.
Font Theme::font(float px, int style, float kerning) {
    Font f(FontOptions(narrowFace((style & Font::bold) != 0)).withHeight(px * 1.2f));
    f.setHorizontalScale(kNarrowScale);
    f.setExtraKerningFactor(kerning / px);
    return f;
}

Font Theme::mono(float px) { return Font(FontOptions(monoFace()).withHeight(px * 1.2f)); }

LookAndFeel::LookAndFeel() {
    setColour(ResizableWindow::backgroundColourId, rgb(0x080a0c));
    setColour(PopupMenu::backgroundColourId, Theme::panel);
    setColour(PopupMenu::textColourId, Theme::text);
    setColour(PopupMenu::headerTextColourId, Theme::blue);
    setColour(PopupMenu::highlightedBackgroundColourId, rgb(0x2b5d7c));
    setColour(PopupMenu::highlightedTextColourId, Colours::white);
    setColour(TooltipWindow::backgroundColourId, Theme::panel);
    setColour(TooltipWindow::textColourId, Theme::text);
    setColour(TooltipWindow::outlineColourId, rgb(0x51575c));
    setColour(Label::backgroundWhenEditingColourId, rgb(0x12181a));
    setColour(Label::textWhenEditingColourId, Theme::readout);
    setColour(Label::outlineWhenEditingColourId, Theme::blue);
    setColour(TextEditor::highlightColourId, rgb(0x2b5d7c));
    setColour(TextEditor::highlightedTextColourId, Colours::white);
    setColour(CaretComponent::caretColourId, Theme::readout);
    setColour(MidiKeyboardComponent::keyDownOverlayColourId, Theme::blue.withAlpha(0.45f));
    setColour(MidiKeyboardComponent::mouseOverKeyOverlayColourId, Theme::blue.withAlpha(0.12f));
    setColour(MidiKeyboardComponent::keySeparatorLineColourId, rgb(0x111111));
    setColour(MidiKeyboardComponent::shadowColourId, Colours::transparentBlack);
}

// A fader: scale lines, a slot, and a ribbed cap.
void LookAndFeel::drawLinearSlider(Graphics& g, int x, int y, int w, int h, float pos, float min, float max,
                                   Slider::SliderStyle style, Slider& slider) {
    if (style != Slider::LinearVertical) {
        LookAndFeel_V4::drawLinearSlider(g, x, y, w, h, pos, min, max, style, slider);
        return;
    }
    const float cx = static_cast<float>(x) + static_cast<float>(w) * 0.5f;
    const float top = static_cast<float>(y) - 6.0f, bottom = static_cast<float>(y + h) + 6.0f;
    const float tickW = jmin(38.0f, static_cast<float>(w) - 6.0f);
    g.setColour(rgb(0x9da5a8).withAlpha(0.68f));
    for (float ty = top; ty <= bottom; ty += 9.0f) g.fillRect(cx - tickW * 0.5f, ty, tickW, 1.0f);

    const Rectangle<float> slot(cx - 2.5f, top - 2.0f, 5.0f, bottom - top + 4.0f);
    g.setColour(rgb(0x08090a));
    g.fillRect(slot);
    g.setColour(rgb(0x444a4e));
    g.drawRect(slot, 1.0f);

    const float capW = jmin(42.0f, static_cast<float>(w) - 4.0f), capH = 32.0f;
    const Rectangle<float> cap(cx - capW * 0.5f, pos - capH * 0.5f, capW, capH);
    g.setColour(Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(cap.translated(0.0f, 3.0f), 2.0f);
    g.setColour(rgb(0x17191b));
    g.fillRoundedRectangle(cap, 2.0f);
    g.setColour(rgb(0x0b0c0d));
    g.fillRect(cap.withHeight(capH * 0.16f));
    g.setColour(rgb(0x111111));
    g.fillRect(cap.withTop(cap.getBottom() - capH * 0.15f));
    g.setColour(rgb(0x73787c));
    g.fillRect(cap.getX(), cap.getY() + capH * 0.22f, capW, capH * 0.05f);
    g.setColour(rgb(0x50555a));
    g.fillRect(cap.getX(), cap.getY() + capH * 0.78f, capW, capH * 0.05f);
    g.setColour(rgb(0xc9d2d7).withAlpha(0.8f));
    g.fillRect(cap.getX() + 3.0f, cap.getCentreY() - 0.5f, capW - 6.0f, 1.0f);
    g.setColour(rgb(0x050606));
    g.drawRoundedRectangle(cap, 2.0f, 1.0f);
}

// The ribbed tuning knob.
void LookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                   Slider&) {
    const float d = jmin(54.0f, static_cast<float>(jmin(w, h)) - 4.0f);
    const auto r = Rectangle<float>(d, d).withCentre(Rectangle<int>(x, y, w, h).toFloat().getCentre());
    const auto c = r.getCentre();
    g.setColour(Colours::black.withAlpha(0.5f));
    g.fillEllipse(r.translated(0.0f, 3.0f));
    g.setColour(rgb(0x151719));
    g.fillEllipse(r);
    g.setColour(rgb(0x4d5357));
    for (int i = 0; i < 45; ++i) {
        const float a = MathConstants<float>::twoPi * static_cast<float>(i) / 45.0f;
        g.drawLine(Line<float>(c.getPointOnCircumference(d * 0.5f - 7.0f, a), c.getPointOnCircumference(d * 0.5f, a)),
                   1.2f);
    }
    g.setColour(rgb(0x131517));
    g.fillEllipse(r.reduced(7.0f));
    g.setColour(rgb(0x070808));
    g.drawEllipse(r, 1.0f);
    const float angle = start + pos * (end - start);
    g.setColour(rgb(0x86c9ef));
    g.drawLine(Line<float>(c.getPointOnCircumference(d * 0.5f - 20.0f, angle),
                           c.getPointOnCircumference(d * 0.5f - 4.0f, angle)),
               2.0f);
}

Label* LookAndFeel::createSliderTextBox(Slider& slider) {
    auto* l = LookAndFeel_V4::createSliderTextBox(slider);
    l->setFont(Theme::mono(slider.isRotary() ? 13.0f : 10.5f));
    l->setJustificationType(slider.isRotary() ? Justification::centredLeft : Justification::centred);
    l->setMinimumHorizontalScale(0.5f);
    l->setBorderSize(BorderSize<int>(0, 2, 0, 2));   // narrow cells: every pixel counts
    return l;
}

Font LookAndFeel::getPopupMenuFont() { return Theme::font(13.0f); }
Component* LookAndFeel::getParentComponentForMenuOptions(const PopupMenu::Options& options) {
    if (auto* parent = options.getParentComponent()) return parent;
    auto* target = options.getTargetComponent();
    if (auto* editor = dynamic_cast<AudioProcessorEditor*>(target)) return editor;
    return target != nullptr ? target->findParentComponentOfClass<AudioProcessorEditor>() : nullptr;
}

// The about box: an opaque panel with a thin edge.
void LookAndFeel::drawCallOutBoxBackground(CallOutBox&, Graphics& g, const Path& path, Image&) {
    g.setColour(rgb(0x1b1f23));
    g.fillPath(path);
    g.setColour(rgb(0x5b646b));
    g.strokePath(path, PathStrokeType(1.0f));
}

// ---------------------------------------------------------------- small parts

LedButton::LedButton(const String& text) : Button(text) {
    setButtonText(text);
    setMouseClickGrabsKeyboardFocus(false);   // a click leaves the keys to the host (Return, its shortcuts)
}

void LedButton::mouseDown(const MouseEvent& e) {
    if (!e.mods.isPopupMenu()) Button::mouseDown(e);
}

void LedButton::mouseUp(const MouseEvent& e) {
    if (!e.mods.isPopupMenu()) Button::mouseUp(e);
}

void LedButton::paintButton(Graphics& g, bool highlighted, bool down) {
    const auto r = getLocalBounds().toFloat();
    const bool lit = getToggleState() || down;
    const auto lamp = Rectangle<float>(r.getX() + 4.0f, r.getY() + 1.0f, r.getWidth() - 8.0f, 8.0f);
    if (lit) {
        glow(g, lamp, rgb(0xf32934), 4.0f);
        ColourGradient gr(rgb(0xd0303c), 0.0f, lamp.getY(), rgb(0x111111), 0.0f, lamp.getBottom(), false);
        gr.addColour(0.35, rgb(0xaa2731));
        gr.addColour(0.6, rgb(0x3d171a));
        g.setGradientFill(gr);
    } else {
        ColourGradient gr(rgb(0x4e5357), 0.0f, lamp.getY(), rgb(0x050606), 0.0f, lamp.getBottom(), false);
        gr.addColour(0.58, rgb(0x141618));
        g.setGradientFill(gr);
    }
    g.fillRect(lamp);
    g.setColour(rgb(0x050505));
    g.drawRect(lamp, 1.0f);
    label(g, getButtonText(), r.withTrimmedTop(11.0f), Theme::font(10.5f, Font::bold, 0.6f),
          !isEnabled() ? rgb(0x5d656a) : (lit || highlighted ? rgb(0xdce5ea) : rgb(0xaeb6bb)), Justification::centred);
}

void Readout::setText(const String& text) {
    if (text == text_) return;
    text_ = text;
    repaint();
}

void Readout::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    g.setColour(rgb(0x12181a));
    g.fillRect(r);
    g.setColour(rgb(0x111111));
    g.drawRect(r, 1.0f);
    g.setColour(Theme::readout);
    g.setFont(Theme::mono(10.5f));
    g.drawFittedText(text_, getLocalBounds().reduced(2, 0), Justification::centred, 1, 0.55f);
}

void Readout::mouseDown(const MouseEvent& e) {
    if (!e.mods.isPopupMenu() && onClick) onClick();
}

// ---------------------------------------------------------------- one parameter

namespace {
// A slider that leaves right clicks to the context menu.
class Fader final : public Slider {
public:
    using Slider::Slider;
    void mouseDown(const MouseEvent& e) override {
        context_ = e.mods.isPopupMenu();
        if (!context_) Slider::mouseDown(e);
    }
    void mouseDrag(const MouseEvent& e) override {
        if (!context_) Slider::mouseDrag(e);
    }
    void mouseUp(const MouseEvent& e) override {
        if (!context_) Slider::mouseUp(e);
        context_ = false;
    }

private:
    bool context_ = false;
};
}  // namespace

ParamControl::ParamControl(AudioProcessorValueTreeState& apvts, const String& id, const String& caption, Style style)
    : id_(id), style_(style) {
    auto* param = apvts.getParameter(id);
    jassert(param != nullptr);
    name_ = param->getName(64);
    addMouseListener(this, true);   // right clicks on the fader, the button, the value
    caption_.setText(caption.toUpperCase(), dontSendNotification);
    caption_.setJustificationType(style == Style::kKnob ? Justification::centredLeft : Justification::centredTop);
    caption_.setFont(Theme::font(10.5f, Font::bold, 0.4f));
    caption_.setColour(Label::textColourId, Theme::caption);
    caption_.setMinimumHorizontalScale(0.6f);
    caption_.setBorderSize({});
    caption_.setInterceptsMouseClicks(false, false);

    const String tip = param->getName(64);
    if (dynamic_cast<AudioParameterBool*>(param) != nullptr) {
        button_ = std::make_unique<LedButton>(style == Style::kLed ? caption.toUpperCase() : String("ON"));
        button_->setClickingTogglesState(true);
        button_->setTooltip(tip);
        addAndMakeVisible(*button_);
        buttonAttachment_ = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(apvts, id, *button_);
        if (style != Style::kLed) addAndMakeVisible(caption_);
        return;
    }

    auto* choice = dynamic_cast<AudioParameterChoice*>(param);
    const bool knob = style == Style::kKnob;
    slider_ = std::make_unique<Fader>(knob ? Slider::RotaryHorizontalVerticalDrag : Slider::LinearVertical,
                                       choice != nullptr ? Slider::NoTextBox
                                                         : (knob ? Slider::TextBoxRight : Slider::TextBoxBelow));
    if (knob) slider_->setRotaryParameters(MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    slider_->setTextBoxIsEditable(true);
    slider_->setDoubleClickReturnValue(true, static_cast<double>(param->convertFrom0to1(param->getDefaultValue())));
    // Set here, not only in the LookAndFeel: the fader exists before it is
    // added under the editor, and the text box keeps its first colours.
    slider_->setColour(Slider::textBoxOutlineColourId, knob ? Colours::transparentBlack : rgb(0x111111));
    slider_->setColour(Slider::textBoxBackgroundColourId, knob ? Colours::transparentBlack : rgb(0x12181a));
    slider_->setColour(Slider::textBoxTextColourId, knob ? rgb(0x6de383) : Theme::readout);
    slider_->setTooltip(tip);
    addAndMakeVisible(*slider_);
    sliderAttachment_ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(apvts, id, *slider_);

    if (choice != nullptr) {
        readout_ = std::make_unique<Readout>();
        readout_->setTooltip(tip + " (click for the list)");
        readout_->onClick = [this, choice] {
            PopupMenu menu;
            menu.setLookAndFeel(&getLookAndFeel());
            for (int i = 0; i < choice->choices.size(); ++i)
                menu.addItem(i + 1, choice->choices[i], true, i == choice->getIndex());
            menu.showMenuAsync(PopupMenu::Options().withTargetComponent(readout_.get()), [choice](int result) {
                if (result <= 0) return;
                choice->beginChangeGesture();
                choice->setValueNotifyingHost(choice->convertTo0to1(static_cast<float>(result - 1)));
                choice->endChangeGesture();
            });
        };
        addAndMakeVisible(*readout_);
        readoutAttachment_ = std::make_unique<ParameterAttachment>(*param, [this, choice](float v) {
            readout_->setText(choice->choices[jlimit(0, choice->choices.size() - 1, roundToInt(v))]);
        });
        readoutAttachment_->sendInitialUpdate();
    }
    addAndMakeVisible(caption_);
}

void ParamControl::resized() {
    auto r = getLocalBounds();
    if (style_ == Style::kLed) {
        button_->setBounds(r);
        return;
    }
    if (style_ == Style::kKnob) {
        slider_->setTextBoxStyle(Slider::TextBoxRight, false, jmax(40, r.getWidth() - 66), 18);
        slider_->setBounds(r);
        caption_.setBounds(r.withTrimmedLeft(68).withY(r.getCentreY() + 10).withHeight(14));
        return;
    }
    caption_.setBounds(r.removeFromTop(26));
    if (button_) {
        button_->setBounds(r.withSizeKeepingCentre(jmin(r.getWidth() - 4, 56), 30));
    } else if (readout_) {
        readout_->setBounds(r.removeFromBottom(18).withSizeKeepingCentre(jmin(r.getWidth() - 2, 90), 18));
        slider_->setBounds(r.withTrimmedBottom(3));
    } else {
        slider_->setTextBoxStyle(Slider::TextBoxBelow, false, jmin(r.getWidth() - 2, 72), 18);
        slider_->setBounds(r);
    }
}

void ParamControl::mouseDown(const MouseEvent& e) {
    if (!e.mods.isPopupMenu()) return;
    if (auto* editor = findParentComponentOfClass<DonaldD500Editor>())
        editor->showMidiMenu(id_, name_, button_ ? static_cast<Component&>(*button_) : *this);
}

void ParamControl::setActive(bool active) {
    if (isEnabled() == active) return;
    setEnabled(active);
    setAlpha(active ? 1.0f : 0.3f);
}

// ---------------------------------------------------------------- structure

StructurePicker::StructurePicker(AudioProcessorValueTreeState& apvts, const String& id) : id_(id) {
    auto* param = apvts.getParameter(id);
    jassert(param != nullptr);
    attachment_ = std::make_unique<ParameterAttachment>(*param, [this](float v) {
        value_ = roundToInt(v);
        repaint();
    });
    attachment_->sendInitialUpdate();
    setTooltip("Structure: how the two partials combine -- synth or PCM sample, mixed (+) or ring modulated (x)");
}

Rectangle<float> StructurePicker::cell(int index) const {
    const auto row = getLocalBounds().toFloat().reduced(12.0f, 0.0f).withY(98.0f).withHeight(28.0f);
    const float w = row.getWidth() / static_cast<float>(la::kNumStructures);
    return {row.getX() + w * static_cast<float>(index), row.getY(), w, row.getHeight()};
}

void StructurePicker::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    g.setColour(rgb(0x0b0d0f).withAlpha(0.53f));
    g.fillRect(r);
    g.setColour(rgb(0x7f898f));
    g.drawRect(r, 1.0f);
    const auto in = r.reduced(12.0f);
    label(g, "STRUCTURE", in.withHeight(14.0f), Theme::font(11.5f, Font::bold), rgb(0xbbc3c8));
    label(g, String(value_).paddedLeft('0', 2), in.withHeight(14.0f), Theme::mono(12.0f), Theme::readout,
          Justification::centredRight);

    const auto& s = la::structure(value_);
    const auto row = in.withY(42.0f).withHeight(30.0f);
    auto box = [&](Rectangle<float> b, const char* name, la::PartialType t) {
        g.setColour(rgb(0x9aa2a6));
        g.drawRect(b, 1.0f);
        label(g, t == la::PartialType::kPcm ? "PCM" : "SYNTH", b, Theme::font(10.5f, Font::bold), rgb(0xbbc3c8),
              Justification::centred);
        label(g, name, b.translated(0.0f, -15.0f).withHeight(12.0f), Theme::font(10.0f, Font::plain, 1.0f),
              Theme::textDim, Justification::centred);
    };
    const auto b1 = row.withWidth(54.0f), b2 = row.withLeft(row.getRight() - 54.0f);
    box(b1, "P1", s.p1);
    box(b2, "P2", s.p2);
    const auto op = Rectangle<float>(24.0f, 24.0f).withCentre(row.getCentre());
    g.setColour(rgb(0xaab1b4));
    g.fillRect(b1.getRight() + 7.0f, row.getCentreY(), op.getX() - b1.getRight() - 14.0f, 1.0f);
    g.fillRect(op.getRight() + 7.0f, row.getCentreY(), b2.getX() - op.getRight() - 14.0f, 1.0f);
    label(g, s.ring ? utf8("\xc3\x97") : String("+"), op, Theme::font(20.0f), rgb(0x76bbe6), Justification::centred);

    for (int i = 0; i < la::kNumStructures; ++i) {
        const bool sel = value_ == i + 1;
        const auto c = cell(i).reduced(2.0f);
        if (sel) {
            g.setColour(Theme::blueLine.withAlpha(0.14f));
            g.fillRect(c);
        }
        g.setColour(sel ? Theme::blueLine : rgb(0x4e5559));
        g.drawRect(c, 1.0f);
        label(g, String(i + 1), c, Theme::font(11.5f, Font::bold), sel ? Theme::blueBright : Theme::textDim,
              Justification::centred);
    }

    const auto out = in.withTop(in.getBottom() - 26.0f);
    g.setColour(rgb(0x4e5559));
    g.fillRect(out.withHeight(1.0f));
    const String arrow = utf8(" \xe2\x86\x92 ");
    label(g, (s.ring ? "P1 + RING (P1, P2)" + arrow + "OUTPUT" : "P1 + P2" + arrow + "MIX" + arrow + "OUTPUT"),
          out.withTrimmedTop(7.0f), Theme::font(10.5f, Font::plain, 0.5f), rgb(0x73b7e1), Justification::centred);
}

void StructurePicker::mouseDown(const MouseEvent& e) {
    for (int i = 0; i < la::kNumStructures; ++i)
        if (cell(i).contains(e.position)) {
            attachment_->setValueAsCompleteGesture(static_cast<float>(i + 1));
            return;
        }
}

// ---------------------------------------------------------------- envelope graph

EnvelopeView::EnvelopeView(AudioProcessorValueTreeState& apvts, String name, StringArray times, StringArray levels,
                           String startLevel, String endLevel, bool bipolar)
    : apvts_(apvts), name_(std::move(name)), times_(std::move(times)), levels_(std::move(levels)),
      start_(std::move(startLevel)), end_(std::move(endLevel)), bipolar_(bipolar) {
    jassert(levels_.size() == times_.size() - 1);
    setInterceptsMouseClicks(false, false);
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
    if (!isVisible()) return;
    auto v = read();
    if (v != last_) {
        last_ = std::move(v);
        repaint();
    }
}

void EnvelopeView::paint(Graphics& g) {
    last_ = read();
    const auto bounds = getLocalBounds().toFloat();
    {
        // the name, reading downwards along the left edge
        Graphics::ScopedSaveState state(g);
        const Point<float> pivot(7.0f, bounds.getCentreY());
        g.addTransform(AffineTransform::rotation(MathConstants<float>::halfPi, pivot.x, pivot.y));
        label(g, name_, Rectangle<float>(bounds.getHeight() + 20.0f, 12.0f).withCentre(pivot),
              Theme::font(10.0f, Font::plain, 1.0f), rgb(0x87949c), Justification::centred);
    }
    const auto r = bounds.withTrimmedLeft(30.0f).reduced(4.0f, 5.0f);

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

    g.setColour(rgb(0x4e5559));
    g.fillRect(r.getX(), yOf(0.0f), r.getWidth(), 1.0f);

    std::vector<Point<float>> nodes;
    float acc = 0.0f;
    nodes.emplace_back(xOf(0.0f), yOf(start));
    for (int i = 0; i < n - 1; ++i) {
        acc += 4.0f + t[i];
        nodes.emplace_back(xOf(acc), yOf(lv[i]));
    }
    acc += hold;
    nodes.emplace_back(xOf(acc), yOf(n > 1 ? lv[n - 2] : start));
    acc += 4.0f + t[n - 1];
    nodes.emplace_back(xOf(acc), yOf(end));

    Path p;
    p.startNewSubPath(nodes.front());
    for (std::size_t i = 1; i < nodes.size(); ++i) p.lineTo(nodes[i]);
    g.setColour(rgb(0x79bce4));
    g.strokePath(p, PathStrokeType(1.5f, PathStrokeType::mitered, PathStrokeType::rounded));
    for (const auto& node : nodes) {
        const auto dot = Rectangle<float>(6.0f, 6.0f).withCentre(node);
        g.setColour(rgb(0xdbe5eb));
        g.fillEllipse(dot);
        g.setColour(rgb(0x79bce4));
        g.drawEllipse(dot, 1.0f);
    }
}

// ---------------------------------------------------------------- joystick

Joystick::Joystick(AudioProcessorValueTreeState& apvts) : apvts_(apvts) {
    yAttachment_ = std::make_unique<ParameterAttachment>(*apvts.getParameter("toneBalance"), [this](float v) {
        y_ = v;
        repaint();
    });
    yAttachment_->sendInitialUpdate();
    setTone("u_");
    setTooltip("Balance: left / right between partial 1 and 2 of the tone being edited, up / down between "
               "Upper and Lower (Dual mode). Double-click centres it.");
}

void Joystick::setTone(const String& prefix) {
    xAttachment_ = std::make_unique<ParameterAttachment>(*apvts_.getParameter(prefix + "balance"), [this](float v) {
        x_ = v;
        repaint();
    });
    xAttachment_->sendInitialUpdate();
}

void Joystick::setVerticalActive(bool active) {
    if (verticalActive_ == active) return;
    verticalActive_ = active;
    repaint();
}

// A stick in a round opening of the panel, lit from above like the faders.
void Joystick::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    const auto centre = r.getCentre();
    const auto disc = [](Point<float> c, float radius) { return Rectangle<float>(radius * 2.0f, radius * 2.0f).withCentre(c); };
    // A round shade that fades out towards its edge.
    const auto soft = [&g, disc](Point<float> c, float radius, Colour colour, float solid) {
        ColourGradient sg(colour, c.x, c.y, colour.withAlpha(0.0f), c.x + radius, c.y, true);
        sg.addColour(solid, colour);
        g.setGradientFill(sg);
        g.fillEllipse(disc(c, radius));
    };
    const auto upright = [&g](Rectangle<float> e, Colour top, Colour bottom) {
        g.setGradientFill(ColourGradient(top, 0.0f, e.getY(), bottom, 0.0f, e.getBottom(), false));
        g.fillEllipse(e);
    };

    // printed on the panel
    const auto f = Theme::font(10.5f, Font::bold);
    const Colour axis = rgb(0xaeb6bb);
    label(g, "U", r.withHeight(13.0f), f, axis.withAlpha(verticalActive_ ? 1.0f : 0.35f), Justification::centred);
    label(g, "L", r.withTop(r.getBottom() - 13.0f), f, axis.withAlpha(verticalActive_ ? 1.0f : 0.35f),
          Justification::centred);
    label(g, "1", r.withWidth(12.0f), f, axis, Justification::centred);
    label(g, "2", r.withLeft(r.getRight() - 12.0f), f, axis, Justification::centred);

    // the collar around the opening: its shade on the panel, a lit upper edge
    soft(centre.translated(0.0f, 2.0f), 46.0f, Colours::black.withAlpha(0.55f), 0.84f);
    upright(disc(centre, 41.0f), rgb(0x6b7378), rgb(0x1a1d20));
    upright(disc(centre, 40.0f), rgb(0x33383c), rgb(0x1d2023));
    // the opening: dark under its upper edge, light caught on the lower one
    upright(disc(centre, 36.5f), rgb(0x020303), rgb(0x596166));
    upright(disc(centre, 35.5f), rgb(0x040505), rgb(0x1b1e21));

    // the rubber boot, its folds drawn along with the stick
    // (the square of the two balances fitted into the round opening)
    const float sx = (x_ - 50.0f) / 50.0f, sy = -(y_ - 50.0f) / 50.0f;
    const Point<float> tilt(sx * std::sqrt(1.0f - sy * sy * 0.5f), sy * std::sqrt(1.0f - sx * sx * 0.5f));
    for (int i = 0; i < 4; ++i) {
        const float k = static_cast<float>(i) / 3.0f;
        const auto fold = disc(centre + tilt * (11.0f * k), 30.0f - 16.0f * k);
        upright(fold, rgb(0x2b2f33), rgb(0x0b0c0d));
        upright(fold.reduced(1.2f), rgb(0x15181a), rgb(0x101214));
    }

    // the cap with its shade
    const auto cap = centre + tilt * 22.0f;
    soft(cap.translated(0.0f, 5.0f), 18.0f, Colours::black.withAlpha(0.7f), 0.5f);
    upright(disc(cap, 13.0f), rgb(0x7d858a), rgb(0x08090a));    // the rim
    upright(disc(cap, 12.0f), rgb(0x3d4347), rgb(0x131517));    // the shoulder
    upright(disc(cap, 8.5f), rgb(0x0d0f10), rgb(0x50575c));     // the dished top
    upright(disc(cap, 7.7f), rgb(0x1b1e21), rgb(0x31363a));
}

void Joystick::moveTo(Point<float> position) {
    const auto c = getLocalBounds().toFloat().getCentre();
    const float dx = jlimit(-1.0f, 1.0f, (position.x - c.x) / 28.0f);
    const float dy = jlimit(-1.0f, 1.0f, (position.y - c.y) / 28.0f);
    xAttachment_->setValueAsPartOfGesture(50.0f + 50.0f * dx);
    if (verticalActive_) yAttachment_->setValueAsPartOfGesture(50.0f - 50.0f * dy);
}

void Joystick::mouseDown(const MouseEvent& e) {
    if (e.getNumberOfClicks() > 1) return;   // the double click centres instead
    dragging_ = true;
    xAttachment_->beginGesture();
    if (verticalActive_) yAttachment_->beginGesture();
    moveTo(e.position);
}

void Joystick::mouseDrag(const MouseEvent& e) {
    if (dragging_) moveTo(e.position);
}

void Joystick::mouseUp(const MouseEvent&) {
    if (!dragging_) return;
    dragging_ = false;
    xAttachment_->endGesture();
    if (verticalActive_) yAttachment_->endGesture();
}

void Joystick::mouseDoubleClick(const MouseEvent&) {
    xAttachment_->beginGesture();   // both in one gesture: one step to undo
    if (verticalActive_) yAttachment_->setValueAsCompleteGesture(50.0f);
    xAttachment_->setValueAsPartOfGesture(50.0f);
    xAttachment_->endGesture();
}

// ---------------------------------------------------------------- fader banks

Page::Page(AudioProcessorValueTreeState& apvts, const std::vector<GroupSpec>& groups) {
    for (const auto& spec : groups) {
        Group group;
        group.title = spec.title;
        for (const auto& [id, caption] : spec.controls) {
            group.controls.push_back(std::make_unique<ParamControl>(apvts, id, caption));
            addAndMakeVisible(*group.controls.back());
        }
        groups_.push_back(std::move(group));
    }
}

void Page::resized() {
    constexpr int kGap = 20, kTitle = 28;
    int count = 0;
    for (const auto& group : groups_) count += static_cast<int>(group.controls.size());
    if (count == 0) return;
    const float unit =
        static_cast<float>(getWidth() - kGap * (static_cast<int>(groups_.size()) - 1)) / static_cast<float>(count);
    float x = 0.0f;
    for (auto& group : groups_) {
        const float w = unit * static_cast<float>(group.controls.size());
        group.bounds = Rectangle<float>(x, 0.0f, w, static_cast<float>(getHeight())).toNearestInt();
        for (std::size_t i = 0; i < group.controls.size(); ++i)
            group.controls[i]->setBounds(Rectangle<float>(x + unit * static_cast<float>(i), static_cast<float>(kTitle),
                                                          unit, static_cast<float>(getHeight() - kTitle))
                                             .toNearestInt()
                                             .reduced(2, 0));
        x += w + static_cast<float>(kGap);
    }
}

void Page::paint(Graphics& g) {
    for (const auto& group : groups_) ruleTitle(g, group.title, group.bounds.toFloat().withHeight(14.0f), Theme::deck);
}

void Page::collectControls(std::map<String, ParamControl*>& out) {
    for (auto& group : groups_)
        for (auto& c : group.controls) out[c->parameterId()] = c.get();
}

// ---------------------------------------------------------------- tabs

namespace {
struct TabName {
    const char* name;
    const char* sub;
};
constexpr TabName kTabNames[kNumTabs] = {{"TONE", "COMMON"},     {"LFO", "MODULATION"},  {"WG", "OSCILLATOR"},
                                         {"TVF", "FILTER"},      {"TVA", "AMPLIFIER"},   {"FX 1", "CHORUS / EQ"}, {"FX 2", "REVERB / DELAY"},
                                         {"PERFORM", "KEYBOARD"}};
}  // namespace

void PageTabs::setSelected(int tab) {
    if (selected_ == tab) return;
    selected_ = tab;
    repaint();
}

Rectangle<float> PageTabs::cell(int tab) const {
    const auto r = getLocalBounds().toFloat().reduced(24.0f, 0.0f);
    const float w = r.getWidth() / static_cast<float>(kNumTabs);
    return {r.getX() + w * static_cast<float>(tab), r.getY(), w, r.getHeight()};
}

void PageTabs::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    g.setColour(rgb(0x202429));
    g.fillRect(r);
    g.setColour(rgb(0x5f666b));
    g.fillRect(r.withHeight(1.0f));
    g.setColour(rgb(0x50565a));
    g.fillRect(r.withTop(r.getBottom() - 2.0f).withHeight(1.0f));
    g.setColour(rgb(0x101214));
    g.fillRect(r.withTop(r.getBottom() - 1.0f));

    for (int i = 0; i < kNumTabs; ++i) {
        const auto c = cell(i);
        const bool sel = i == selected_;
        if (sel) {
            g.setGradientFill(ColourGradient(rgb(0x63b9ec).withAlpha(0.0f), 0.0f, c.getY(),
                                             rgb(0x63b9ec).withAlpha(0.08f), 0.0f, c.getBottom(), false));
            g.fillRect(c);
        }
        g.setColour(rgb(0x363c41));
        g.fillRect(c.getRight() - 1.0f, c.getY() + 1.0f, 1.0f, c.getHeight() - 3.0f);
        if (i == 0) g.fillRect(c.getX(), c.getY() + 1.0f, 1.0f, c.getHeight() - 3.0f);
        const Colour colour = sel ? Theme::blueBright : Theme::textDim;
        label(g, kTabNames[i].name, c.withY(c.getY() + 15.0f).withHeight(16.0f), Theme::font(13.5f, Font::bold, 1.5f),
              colour, Justification::centred);
        label(g, kTabNames[i].sub, c.withY(c.getY() + 34.0f).withHeight(13.0f), Theme::font(10.0f, Font::plain, 1.0f),
              colour, Justification::centred);
        if (sel) {
            const auto bar = Rectangle<float>(c.getX() + c.getWidth() * 0.25f, c.getBottom() - 3.0f,
                                              c.getWidth() * 0.5f, 2.0f);
            glow(g, bar, rgb(0x5db7ef), 5.0f);
            g.setColour(rgb(0x5db7ef));
            g.fillRect(bar);
        }
    }
}

void PageTabs::mouseDown(const MouseEvent& e) {
    for (int i = 0; i < kNumTabs; ++i)
        if (cell(i).contains(e.position) && onSelect) onSelect(i);
}

// ---------------------------------------------------------------- LCD and presets

PresetBar::PresetBar(DonaldD500Processor& proc)
    : proc_(proc), prev_("Previous preset", 0.75f, Theme::lcd), next_("Next preset", 0.25f, Theme::lcd) {
    for (auto* c : {static_cast<Component*>(&prev_), static_cast<Component*>(&next_),
                    static_cast<Component*>(&patch_), static_cast<Component*>(&save_),
                    static_cast<Component*>(&load_), static_cast<Component*>(&samples_),
                    static_cast<Component*>(&undo_), static_cast<Component*>(&redo_), static_cast<Component*>(&a_),
                    static_cast<Component*>(&b_), static_cast<Component*>(&copy_)})
        addAndMakeVisible(*c);
    prev_.onClick = [this] { step(-1); };
    next_.onClick = [this] { step(+1); };
    prev_.setTooltip("Previous preset");
    next_.setTooltip("Next preset");
    patch_.setToggleState(true, dontSendNotification);
    patch_.setTooltip("Browse, search and star the presets");
    patch_.onClick = [this] { NullCheckedInvocation::invoke(onBrowse); };
    save_.setTooltip("Save the current sound as a preset file");
    save_.onClick = [this] { save(); };
    load_.setTooltip("Load a preset file");
    load_.onClick = [this] { load(); };
    samples_.setTooltip("Opens the folder for your own samples (WAV / AIFF / FLAC); "
                        "they are loaded when the plugin starts.");
    samples_.onClick = [] {
        auto folder = userSampleFolder();
        if (folder.createDirectory()) folder.startAsProcess();
    };
    undo_.setTooltip("Undo the last change or preset");
    redo_.setTooltip("Redo");
    a_.setTooltip("Sound A, to compare with B");
    b_.setTooltip("Sound B, to compare with A; it starts as a copy of A");
    const auto button = [this](LedButton& target, std::function<void(EditHistory&)> f) {
        target.onClick = [this, action = std::move(f)] {
            action(proc_.history());
            updateHistory();
        };
    };
    button(undo_, [](EditHistory& h) { h.undo(); });
    button(redo_, [](EditHistory& h) { h.redo(); });
    button(a_, [](EditHistory& h) { h.selectSlot(0); });
    button(b_, [](EditHistory& h) { h.selectSlot(1); });
    button(copy_, [](EditHistory& h) { h.copyToOther(); });
    updateHistory();
    refresh();
    current_ = entryForProgram(proc_.getCurrentProgram());
    for (std::size_t i = 0; i < entries_.size(); ++i)   // a user preset loaded last wins
        if (proc_.currentUserPreset() != File() && entries_[i].file == proc_.currentUserPreset())
            current_ = static_cast<int>(i);
    show(current_);
    proc_.programChanges().addChangeListener(this);
}

PresetBar::~PresetBar() { proc_.programChanges().removeChangeListener(this); }

int PresetBar::entryForProgram(int program) const {
    for (std::size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].factoryIndex == program) return static_cast<int>(i);
    return -1;
}

void PresetBar::show(int index) {
    current_ = index;
    if (index >= 0 && index < static_cast<int>(entries_.size())) {
        const auto& e = entries_[static_cast<std::size_t>(index)];
        name_ = e.name;
        if (e.factoryIndex >= 0) {
            number_ = "P-" + String(e.factoryIndex + 1).paddedLeft('0', 2);
        } else {
            int user = 0;
            for (int i = 0; i <= index; ++i) user += entries_[static_cast<std::size_t>(i)].factoryIndex < 0 ? 1 : 0;
            number_ = "U-" + String(user).paddedLeft('0', 2);
        }
    }
    repaint();
    NullCheckedInvocation::invoke(onChange);
}

void PresetBar::updateHistory() {
    const auto& h = proc_.history();
    undo_.setEnabled(h.canUndo());
    redo_.setEnabled(h.canRedo());
    const bool b = h.slot() == 1;
    a_.setToggleState(!b, dontSendNotification);
    b_.setToggleState(b, dontSendNotification);
    copy_.setTooltip(b ? "Copy this sound (B) to A" : "Copy this sound (A) to B");
}

void PresetBar::setInfo(const String& text) {
    if (text == info_) return;
    info_ = text;
    repaint();
}

void PresetBar::changeListenerCallback(ChangeBroadcaster*) {
    const auto user = proc_.currentUserPreset();
    if (user != File()) {
        for (std::size_t i = 0; i < entries_.size(); ++i)
            if (entries_[i].file == user) {
                show(static_cast<int>(i));
                return;
            }
        name_ = user.getFileNameWithoutExtension();   // a file from elsewhere
        number_ = "FILE";
        show(-1);
        return;
    }
    const int entry = entryForProgram(proc_.getCurrentProgram());
    if (entry >= 0) show(entry);
}

void PresetBar::refresh() {
    const Entry was = current_ >= 0 && current_ < numEntries() ? entries_[static_cast<std::size_t>(current_)] : Entry();
    entries_.clear();
    const auto& factory = proc_.factoryPresets();
    for (std::size_t i = 0; i < factory.size(); ++i)
        entries_.push_back({factory[i].name, factory[i].category, static_cast<int>(i), {}});
    // The list goes by category and name; program numbers stay fixed apart from it.
    std::stable_sort(entries_.begin(), entries_.end(), [](const Entry& a, const Entry& b) {
        if ((a.category == "Init") != (b.category == "Init")) return a.category == "Init";
        if (a.category != b.category) return a.category < b.category;
        return a.name < b.name;
    });
    for (const auto& f : proc_.userPresetFiles()) entries_.push_back({f.getFileNameWithoutExtension(), "User", -1, f});
    current_ = -1;
    for (std::size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].factoryIndex == was.factoryIndex && entries_[i].file == was.file) current_ = static_cast<int>(i);
    NullCheckedInvocation::invoke(onChange);
}

void PresetBar::select(int index) {
    if (index < 0 || index >= static_cast<int>(entries_.size())) return;
    const auto& e = entries_[static_cast<std::size_t>(index)];
    if (e.factoryIndex >= 0) proc_.setCurrentProgram(e.factoryIndex);
    else proc_.loadUserPreset(e.file);
    show(index);
}

void PresetBar::step(int delta) {
    const int n = static_cast<int>(entries_.size());
    const int from = current_ < 0 && delta < 0 ? 0 : current_;   // -1: a file from elsewhere
    if (n > 0) select(((from + delta) % n + n) % n);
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
                              if (!proc_.saveUserPreset(file))
                                  AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "Preset",
                                                                   "Cannot write " + file.getFullPathName());
                              refresh();   // the LCD follows the change message
                          });
}

void PresetBar::load() {
    chooser_ = std::make_unique<FileChooser>("Load preset", proc_.userPresetDirectory(), "*.d500;*.json");
    chooser_->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [this](const FileChooser& fc) {
                              const auto file = fc.getResult();
                              if (!file.existsAsFile()) return;
                              StringArray problems;
                              proc_.loadUserPreset(file, &problems);   // the LCD follows its change message
                              if (!problems.isEmpty())
                                  AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "Preset",
                                                                   problems.joinIntoString("\n"));
                          });
}

Rectangle<int> PresetBar::lcdBounds() const { return getLocalBounds().withHeight(84); }

void PresetBar::resized() {
    const auto lcd = lcdBounds().reduced(4);
    auto arrows = lcd.withLeft(lcd.getRight() - 25).reduced(4);
    prev_.setBounds(arrows.removeFromTop(arrows.getHeight() / 2).reduced(3, 6));
    next_.setBounds(arrows.reduced(3, 6));
    auto row = getLocalBounds().withTop(99);
    for (auto* b : {&patch_, &save_, &load_, &samples_, &undo_, &redo_, &a_, &b_, &copy_}) {
        b->setBounds(row.removeFromLeft(b == &a_ || b == &b_ ? 25 : 52));
        row.removeFromLeft(b == &a_ ? 2 : 5);
    }
}

void PresetBar::paint(Graphics& g) {
    const auto frame = lcdBounds().toFloat();
    g.setColour(rgb(0x565b5e));
    g.fillRect(frame.translated(0.0f, 1.0f));
    g.setColour(rgb(0x070808));
    g.fillRect(frame);
    const auto screen = frame.reduced(4.0f);
    fillVertical(g, screen, rgb(0x1e2d31), rgb(0x142125));
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.0f), screen.getCentreX(), screen.getCentreY(),
                                     Colours::black.withAlpha(0.55f), screen.getX(), screen.getY(), true));
    g.fillRect(screen);

    auto body = screen;
    const auto meta = body.removeFromLeft(72.0f);
    g.setColour(rgb(0x3b4a4d));
    g.fillRect(meta.getRight() - 1.0f, meta.getY(), 1.0f, meta.getHeight());
    label(g, "PATCH", meta.reduced(9.0f, 0.0f).withY(meta.getY() + 10.0f).withHeight(12.0f),
          Theme::font(10.5f, Font::plain, 1.0f), rgb(0x9ca9aa));
    label(g, number_, meta.reduced(9.0f, 0.0f).withY(meta.getY() + 28.0f).withHeight(20.0f),
          Theme::font(16.0f, Font::bold), Theme::lcd);

    body.removeFromRight(25.0f);
    const auto main = body.reduced(14.0f, 7.0f);
    const String category = current_ >= 0 && current_ < static_cast<int>(entries_.size())
                                ? entries_[static_cast<std::size_t>(current_)].category.toUpperCase()
                                : String();
    g.setColour(Theme::lcd.withAlpha(0.18f));
    g.setFont(Theme::font(20.0f));
    g.drawText(name_, main.withY(main.getY() + 9.0f).withHeight(26.0f).translated(0.0f, 1.0f),
               Justification::centredLeft, true);
    label(g, name_, main.withY(main.getY() + 9.0f).withHeight(26.0f), Theme::font(20.0f), Theme::lcd);
    label(g, category.isEmpty() ? info_ : category + utf8("  \xc2\xb7  ") + info_,
          main.withY(main.getY() + 41.0f).withHeight(16.0f), Theme::font(12.5f), Theme::lcdDim);
}

void PresetBar::mouseDown(const MouseEvent& e) {
    if (lcdBounds().contains(e.getPosition())) NullCheckedInvocation::invoke(onBrowse);
}

// ---------------------------------------------------------------- preset browser

namespace {
class StarButton final : public Button {
public:
    StarButton() : Button("Favorite") {
        setTooltip("Favorite");
        setWantsKeyboardFocus(false);
    }
    void paintButton(Graphics& g, bool highlighted, bool) override {
        Path star;
        star.addStar(getLocalBounds().toFloat().getCentre(), 5, 3.2f, 7.0f);
        g.setColour(getToggleState() ? rgb(0xf0c541) : (highlighted ? Theme::text : rgb(0x59636a)));
        if (getToggleState()) g.fillPath(star);
        else g.strokePath(star, PathStrokeType(1.0f));
    }
};

// Lies over a row of the list and takes only the clicks on its star, so a
// star can be set without loading the preset.
class StarRow final : public Component {
public:
    StarRow() {
        setInterceptsMouseClicks(false, true);
        addAndMakeVisible(star);
    }
    void resized() override { star.setBounds(getLocalBounds().withWidth(34)); }
    StarButton star;
};

constexpr int kBrowserHead = 48, kBrowserRow = 20;
constexpr const char* kAll = "All";
constexpr const char* kFavorites = "Favorites";
constexpr const char* kUser = "User";
}  // namespace

PresetBrowser::PresetBrowser(DonaldD500Processor& proc, PresetBar& bar) : proc_(proc), bar_(bar) {
    setTitle("Preset browser");
    for (auto* l : {&categoryList_, &list_}) {
        l->setRowHeight(kBrowserRow);
        l->setColour(ListBox::backgroundColourId, rgb(0x12181a));
        l->setColour(ListBox::outlineColourId, rgb(0x3b4248));
        l->setOutlineThickness(1);
        l->getVerticalScrollBar().setColour(ScrollBar::thumbColourId, rgb(0x59636a));
        addAndMakeVisible(*l);
    }
    categoryList_.setTitle("Categories");
    list_.setTitle("Presets");
    search_.setTitle("Search presets");
    search_.setFont(Theme::font(14.0f));
    search_.setTextToShowWhenEmpty("Search name or category", Theme::textDim);
    search_.setColour(TextEditor::backgroundColourId, rgb(0x12181a));
    search_.setColour(TextEditor::textColourId, Theme::readout);
    search_.setColour(TextEditor::outlineColourId, rgb(0x3b4248));
    search_.setColour(TextEditor::focusedOutlineColourId, Theme::blue);
    search_.onTextChange = [this] { filter(); };
    search_.onReturnKey = [this] { close(); };
    search_.onEscapeKey = [this] { keyPressed(KeyPress(KeyPress::escapeKey)); };
    search_.addKeyListener(this);
    addAndMakeVisible(search_);
    close_.setTooltip("Back to the faders");
    close_.onClick = [this] { close(); };
    addAndMakeVisible(close_);
}

void PresetBrowser::open() {
    bar_.refresh();   // presets may have come or gone in the folder
    favorites_ = loadFavorites(proc_.userPresetDirectory());
    categories_.names = {kAll, kFavorites};
    for (const auto& e : bar_.entries())
        if (e.category != "Init" && e.category != kUser) categories_.names.addIfNotAlreadyThere(e.category);
    categories_.names.add(kUser);
    categoryList_.updateContent();
    setVisible(true);
    setCategory(category_);
    setSearch({});
    if (isShowing()) search_.grabKeyboardFocus();
}

void PresetBrowser::close() { setVisible(false); }

void PresetBrowser::setSearch(const String& text) {
    search_.setText(text, false);
    filter();
}

void PresetBrowser::setCategory(const String& category) {
    const int row = jmax(0, categories_.names.indexOf(category));
    category_ = categories_.names[row];
    SparseSet<int> rows;
    rows.addRange({row, row + 1});
    categoryList_.setSelectedRows(rows, dontSendNotification);
    filter();
}

void PresetBrowser::filter() {
    const auto words = StringArray::fromTokens(search_.getText(), true);
    list_.setSelectedRows({}, dontSendNotification);   // a shorter list must not load what slips under the selection
    shown_.clear();
    for (int i = 0; i < bar_.numEntries(); ++i) {
        const auto& e = bar_.entries()[static_cast<std::size_t>(i)];
        if (category_ == kFavorites ? !isFavorite(i) : (category_ != kAll && category_ != e.category)) continue;
        const String text = e.name + " " + e.category;
        if (std::all_of(words.begin(), words.end(), [&](const String& w) { return text.containsIgnoreCase(w); }))
            shown_.push_back(i);
    }
    list_.updateContent();
    sync();
    repaint();
}

void PresetBrowser::sync() {
    if (!isVisible()) return;
    SparseSet<int> rows;
    const auto it = std::find(shown_.begin(), shown_.end(), bar_.current());
    const int row = static_cast<int>(it - shown_.begin());
    if (it != shown_.end()) rows.addRange({row, row + 1});
    list_.setSelectedRows(rows, dontSendNotification);
    if (it != shown_.end()) list_.scrollToEnsureRowIsOnscreen(row);
}

int PresetBrowser::entryAt(int row) const {
    const int entry = row >= 0 && row < static_cast<int>(shown_.size()) ? shown_[static_cast<std::size_t>(row)] : -1;
    return entry < bar_.numEntries() ? entry : -1;
}

StringArray PresetBrowser::shownNames() const {
    StringArray names;
    for (const int i : shown_) names.add(bar_.entries()[static_cast<std::size_t>(i)].name);
    return names;
}

bool PresetBrowser::isFavorite(int entry) const {
    const auto& e = bar_.entries()[static_cast<std::size_t>(entry)];
    return favorites_.contains(favoriteKey(e.factoryIndex, e.file));
}

void PresetBrowser::toggleFavorite(int entry) {
    const auto& e = bar_.entries()[static_cast<std::size_t>(entry)];
    const auto folder = proc_.userPresetDirectory();
    if (!setFavorite(folder, favoriteKey(e.factoryIndex, e.file), !isFavorite(entry)))
        AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "Favorites",
                                         "Cannot write " + folder.getChildFile("Favorites.txt").getFullPathName());
    favorites_ = loadFavorites(folder);   // what the file says, so a star is never only on the screen
    filter();
}

void PresetBrowser::Categories::paintListBoxItem(int row, Graphics& g, int w, int h, bool selected) {
    const auto r = Rectangle<int>(w, h).toFloat();
    if (selected) g.fillAll(rgb(0x2b5d7c));
    label(g, names[row], r.withTrimmedLeft(12.0f), Theme::font(13.0f, row < 2 ? Font::bold : Font::plain),
          selected ? Colours::white : Theme::text);
}

void PresetBrowser::Categories::selectedRowsChanged(int row) {
    if (row >= 0 && row < names.size()) browser.setCategory(names[row]);
}

void PresetBrowser::paintListBoxItem(int row, Graphics& g, int w, int h, bool selected) {
    const int entry = entryAt(row);
    if (entry < 0) return;
    const auto& e = bar_.entries()[static_cast<std::size_t>(entry)];
    const auto r = Rectangle<int>(w, h).toFloat();
    if (selected) g.fillAll(rgb(0x2b5d7c));
    else if (row % 2 == 1) g.fillAll(rgb(0x161d20));
    const auto dim = selected ? Theme::text : Theme::textDim;
    label(g, e.name, r.withTrimmedLeft(36.0f).withWidth(360.0f), Theme::font(14.0f), selected ? Colours::white : Theme::lcd);
    label(g, e.category, r.withTrimmedLeft(410.0f).withWidth(200.0f), Theme::font(12.5f), dim);
    if (e.factoryIndex >= 0)
        label(g, "P-" + String(e.factoryIndex + 1).paddedLeft('0', 2), r.withTrimmedRight(16.0f), Theme::font(12.5f), dim,
              Justification::centredRight);
}

String PresetBrowser::getNameForRow(int row) {
    const int entry = entryAt(row);
    if (entry < 0) return {};
    const auto& e = bar_.entries()[static_cast<std::size_t>(entry)];
    return e.name + ", " + e.category + (isFavorite(entry) ? ", favorite" : "");
}

Component* PresetBrowser::refreshComponentForRow(int row, bool, Component* existing) {
    std::unique_ptr<Component> old(existing);
    const int entry = entryAt(row);
    if (entry < 0) return nullptr;
    auto* stars = dynamic_cast<StarRow*>(old.get());
    if (stars == nullptr) {
        old = std::make_unique<StarRow>();
        stars = static_cast<StarRow*>(old.get());
    }
    stars->star.setToggleState(isFavorite(entry), dontSendNotification);
    // Later, not in the click: in Favorites the row goes away with its button.
    stars->star.onClick = [safe = SafePointer<PresetBrowser>(this), entry] {
        MessageManager::callAsync([safe, entry] {
            if (safe != nullptr && entry < safe->bar_.numEntries()) safe->toggleFavorite(entry);
        });
    };
    return old.release();
}

void PresetBrowser::selectedRowsChanged(int row) {
    if (const int entry = entryAt(row); entry >= 0) bar_.select(entry);
}

void PresetBrowser::listBoxItemDoubleClicked(int row, const MouseEvent&) { returnKeyPressed(row); }

void PresetBrowser::returnKeyPressed(int row) {
    selectedRowsChanged(row);   // also brings back the saved sound of the current preset
    close();
}

bool PresetBrowser::keyPressed(const KeyPress& key) {
    if (key != KeyPress::escapeKey) return false;
    if (search_.isEmpty()) close();
    else setSearch({});
    return true;
}

bool PresetBrowser::keyPressed(const KeyPress& key, Component*) {
    for (const int code : {KeyPress::upKey, KeyPress::downKey, KeyPress::pageUpKey, KeyPress::pageDownKey})
        if (key == KeyPress(code)) return list_.keyPressed(key);
    return false;
}

void PresetBrowser::resized() {
    auto r = getLocalBounds().reduced(24, 8);
    auto head = r.removeFromTop(kBrowserHead - 8);
    search_.setBounds(head.removeFromLeft(430).withSizeKeepingCentre(430, 26));
    close_.setBounds(head.removeFromRight(58).withSizeKeepingCentre(58, 26));
    categoryList_.setBounds(r.removeFromLeft(190));
    r.removeFromLeft(12);
    list_.setBounds(r);
}

void PresetBrowser::paint(Graphics& g) {
    g.fillAll(Theme::deck);
    const auto head = getLocalBounds().reduced(24, 8).removeFromTop(kBrowserHead - 8).toFloat();
    const auto n = static_cast<int>(shown_.size());
    label(g, String(n) + (n == 1 ? " PRESET" : " PRESETS"), head.withTrimmedLeft(450.0f).withWidth(110.0f),
          Theme::font(11.0f, Font::bold, 1.0f), Theme::blue);
    label(g, "Up / down: try the next sound   |   Return or double-click: take it   |   Esc: clear, close",
          head.withTrimmedLeft(570.0f).withTrimmedRight(80.0f), Theme::font(12.0f), Theme::caption);
}

void PresetBrowser::paintOverChildren(Graphics& g) {
    if (!shown_.empty()) return;
    const String text = search_.isEmpty() && category_ == kFavorites ? "No favorites yet: click the star of a preset."
                        : search_.isEmpty() && category_ == kUser    ? "No presets of your own yet: SAVE stores the current sound."
                                                                     : "No preset in " + category_ + " matches the search.";
    label(g, text, list_.getBounds().toFloat(), Theme::font(14.0f), Theme::caption, Justification::centred);
}

// ---------------------------------------------------------------- keys

void Keyboard::drawWhiteNote(int note, Graphics& g, Rectangle<float> area, bool down, bool over, Colour, Colour) {
    ignoreUnused(note, over);
    if (down) {
        fillVertical(g, area, rgb(0xaeb4b7), rgb(0xe4e7e8));
    } else {
        ColourGradient gr(rgb(0xb9bec0), area.getX(), 0.0f, rgb(0xb4b9bb), area.getRight(), 0.0f, false);
        gr.addColour(0.15, rgb(0xfbfcfb));
        gr.addColour(0.75, rgb(0xfbfcfb));
        g.setGradientFill(gr);
        g.fillRect(area);
        g.setGradientFill(ColourGradient(rgb(0x71777b).withAlpha(0.0f), 0.0f, area.getBottom() - 7.0f,
                                         rgb(0x71777b).withAlpha(0.4f), 0.0f, area.getBottom(), false));
        g.fillRect(area.withTop(area.getBottom() - 7.0f));
    }
    g.setColour(rgb(0x111111));
    g.drawRect(area, 0.6f);
}

void Keyboard::drawBlackNote(int note, Graphics& g, Rectangle<float> area, bool down, bool over, Colour) {
    ignoreUnused(note, over);
    if (down) {
        g.setColour(rgb(0x17191a));
        g.fillRect(area.withTrimmedBottom(3.0f));
        return;
    }
    g.setColour(Colours::black.withAlpha(0.5f));
    g.fillRect(area.translated(2.0f, 3.0f));
    ColourGradient gr(rgb(0x060707), area.getX(), 0.0f, rgb(0x050606), area.getRight(), 0.0f, false);
    gr.addColour(0.28, rgb(0x282b2d));
    gr.addColour(0.63, rgb(0x282b2d));
    gr.addColour(0.78, rgb(0x050606));
    g.setGradientFill(gr);
    g.fillRect(area);
    g.setColour(Colours::black);
    g.fillRect(area.withTop(area.getBottom() - 4.0f));
}

// ---------------------------------------------------------------- page content

using Controls = std::vector<std::pair<String, String>>;

static Controls ids(const String& prefix, std::initializer_list<std::pair<const char*, const char*>> list) {
    Controls c;
    for (const auto& [id, caption] : list) c.emplace_back(prefix + id, caption);
    return c;
}

std::vector<GroupSpec> performGroups() {
    return {
        {"KEYBOARD", ids("", {{"keyMode", "Key Mode"}, {"splitPoint", "Split At"}, {"polyphony", "Voices"},
                              {"transpose", "Transpose"}})},
        {"PERFORMANCE", ids("", {{"bendRange", "Bend Range"}, {"portamento", "Portamento"}, {"portaTime", "Glide Time"},
                                 {"wheelVibrato", "Wheel Vibrato"}, {"atVibrato", "Touch Vibrato"}})},
        {"OUTPUT", ids("", {{"oversampling", "Oversampling"}, {"patchLevel", "Patch Level"}, {"limiterOn", "Limiter"}})},
    };
}

std::vector<GroupSpec> effectsGroups() {
    return {
        {"CHORUS / ROTARY", ids("", {{"chorusMode", "Mode"}, {"chorusRate", "Rate"}, {"chorusDepth", "Depth"},
                                     {"chorusMix", "Mix"}, {"rotarySpeed", "Rotor"}})},
        {"EQUALIZER", ids("", {{"eqLowFreq", "Low Freq"}, {"eqLowGain", "Low"}, {"eqMid1Freq", "Mid 1 Freq"},
                               {"eqMid1Gain", "Mid 1"}, {"eqMid2Freq", "Mid 2 Freq"}, {"eqMid2Gain", "Mid 2"},
                               {"eqHighFreq", "High Freq"}, {"eqHighGain", "High"}})},
        {"80s DAC", ids("", {{"lofiOn", "DAC"}, {"lofiBits", "Bits"}, {"lofiRate", "Rate"}, {"lofiTone", "Tone"},
                             {"lofiMix", "Mix"}})},
        {"DRIVE", ids("", {{"warmth", "Warmth"}})},
    };
}

std::vector<GroupSpec> effects2Groups() {
    return {
        {"REVERB", ids("", {{"reverbMix", "Mix"}, {"reverbCharacter", "Character"}, {"reverbDecay", "Decay"},
                            {"reverbSize", "Size"}, {"reverbDamping", "Damping"}, {"reverbPredelay", "Pre Delay"},
                            {"reverbWidth", "Width"}})},
        {"DELAY", ids("", {{"delayOn", "Delay"}, {"delaySync", "Sync"}, {"delayTime", "Time"},
                           {"delayFeedback", "Feedback"}, {"delayDamping", "Damping"}, {"delayMix", "Mix"},
                           {"delayPingPong", "Ping Pong"}})},
    };
}

std::vector<GroupSpec> toneGroups(const String& t) {
    return {
        {"STRUCTURE", ids(t, {{"ringMode", "Ring Mode"}, {"ringMix", "Ring Mix"}, {"level", "Level"},
                              {"keyShift", "Key Shift"}, {"fine", "Fine Tune"}})},
        {"PITCH ENVELOPE", ids(t, {{"penvT1", "Time 1"}, {"penvT2", "Time 2"}, {"penvT3", "Time 3"},
                                   {"penvT4", "Release"}, {"penvL0", "Start"}, {"penvL1", "Level 1"},
                                   {"penvL2", "Level 2"}, {"penvSus", "Sustain"}, {"penvEnd", "End"},
                                   {"penvVelo", "Velocity"}, {"penvTimeKf", "Time Key F."}})},
    };
}

std::vector<GroupSpec> lfoGroups(const String& t) {
    std::vector<GroupSpec> groups;
    for (int k = 1; k <= 3; ++k) {
        const String l = t + "lfo" + String(k);
        groups.push_back({"LFO " + String(k),
                          {{l + "Wave", "Wave"}, {l + "Rate", "Rate"}, {l + "Delay", "Delay"}, {l + "Sync", "Sync"}}});
    }
    return groups;
}

std::vector<GroupSpec> wgGroups(const String& p) {
    return {
        {"WG WAVEFORM", ids(p, {{"wave", "Wave"}, {"pw", "Pulse Width"}, {"pwVelo", "PW Velocity"}, {"pwLfo", "PW LFO"},
                                {"pwLfoDepth", "PW Depth"}, {"sample", "PCM Sample"}})},
        {"WG PITCH", ids(p, {{"coarse", "Coarse"}, {"fine", "Fine"}, {"keyfollow", "Key Follow"},
                             {"pitchLfo", "Vibrato LFO"}, {"pitchLfoDepth", "Vibrato"}, {"pitchEnv", "Pitch Env"},
                             {"bender", "Bender"}})},
    };
}

std::vector<GroupSpec> tvfGroups(const String& p) {
    return {
        {"TVF FILTER", ids(p, {{"tvfOn", "Filter"}, {"cutoff", "Cutoff"}, {"reso", "Resonance"},
                               {"envDepth", "Env Depth"}, {"tvfKf", "Key Follow"}, {"tvfVelo", "Velocity"},
                               {"bias", "Bias"}, {"biasPoint", "Bias Point"}, {"biasLevel", "Bias Level"},
                               {"tvfLfo", "LFO"}, {"tvfLfoDepth", "LFO Depth"}})},
        {"TVF ENVELOPE", ids(p, {{"tvfT1", "Time 1"}, {"tvfT2", "Time 2"}, {"tvfT3", "Time 3"}, {"tvfT4", "Time 4"},
                                 {"tvfT5", "Release"}, {"tvfL1", "Level 1"}, {"tvfL2", "Level 2"},
                                 {"tvfL3", "Level 3"}, {"tvfSus", "Sustain"}, {"tvfEnd", "End"},
                                 {"tvfTimeKf", "Time Key F."}})},
    };
}

std::vector<GroupSpec> tvaGroups(const String& p) {
    return {
        {"TVA AMPLIFIER", ids(p, {{"level", "Level"}, {"velo", "Velocity"}, {"tvaLfo", "LFO"},
                                  {"tvaLfoDepth", "Tremolo"}, {"tvaTimeKf", "Time Key F."}})},
        {"TVA ENVELOPE", ids(p, {{"tvaT1", "Time 1"}, {"tvaT2", "Time 2"}, {"tvaT3", "Time 3"}, {"tvaT4", "Time 4"},
                                 {"tvaT5", "Release"}, {"tvaL1", "Level 1"}, {"tvaL2", "Level 2"},
                                 {"tvaL3", "Level 3"}, {"tvaSus", "Sustain"}})},
    };
}

}  // namespace dd500::ui

// ---------------------------------------------------------------- about

namespace dd500::ui {
namespace {
// Name, version, licence and credits (packaging/CREDITS.md in short), the links as buttons.
class AboutPanel final : public Component {
public:
    AboutPanel() {
        auto link = [this](const char* text, const char* url) {
            auto& b = links_.emplace_back(std::make_unique<HyperlinkButton>(text, URL(url)));
            b->setFont(Theme::font(12.0f, Font::bold, 0.4f), false, Justification::centredLeft);
            b->setColour(HyperlinkButton::textColourId, Theme::blueBright);
            addAndMakeVisible(*b);
        };
        link("Project page", "https://github.com/Michi71/Donald_D500");
        link("JUCE", "https://juce.com");
        link("MuseScore_General", "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/");
        setSize(440, 372);
    }
    void paint(Graphics& g) override {
        label(g, "Donald D500", {24.0f, 16.0f, 390.0f, 40.0f}, Theme::font(34.0f, Font::bold, -1.0f), rgb(0x8bcff8));
        label(g, String(CharPointer_UTF8("DIGITAL SYNTHESIZER  \xc2\xb7  v")) + VERSION, {25.0f, 58.0f, 390.0f, 14.0f},
              Theme::font(10.5f, Font::bold, 1.2f), Theme::caption);
        paragraph(g, "A ROM-free synthesizer of sampled attacks and synthesized partials: seven structures, "
                     "Upper and Lower tones, a filter and an amplifier per partial, and an effect chain.",
                  84.0f, 34.0f);
        heading(g, "LICENCE", 130.0f);
        paragraph(g, String(CharPointer_UTF8("AGPL-3.0-or-later. Built with JUCE (AGPLv3). \xc2\xa9 2026 Michi71. An independent "
                                             "project, not affiliated with or endorsed by Roland Corporation.")),
                  148.0f, 34.0f);
        heading(g, "CREDITS", 194.0f);
        paragraph(g, "Factory samples: cut from MuseScore_General.sf2 (MIT). FluidR3 by Frank Wen, mono conversion by "
                     "Michael Cowgill, adaptation by S. Christian Collins, temple blocks by Ethan Winer, drumline "
                     "cymbals by Michael Schorsch.",
                  212.0f, 50.0f);
        paragraph(g, "Fonts: Roboto Condensed by Google (Apache License 2.0), Roboto Mono by The Roboto Mono Project "
                     "Authors (SIL Open Font License 1.1).",
                  268.0f, 34.0f);
    }
    void resized() override {
        int x = 24;
        for (auto& b : links_) {
            b->setSize(10, 22);
            b->changeWidthToFitText();
            b->setTopLeftPosition(x, getHeight() - 40);
            x += b->getWidth() + 16;
        }
    }

private:
    void heading(Graphics& g, const String& t, float y) {
        label(g, t, {24.0f, y, 200.0f, 12.0f}, Theme::font(10.0f, Font::bold, 1.4f), Theme::blue);
    }
    void paragraph(Graphics& g, const String& t, float y, float h) {
        g.setColour(Theme::text);
        g.setFont(Theme::font(12.0f));
        g.drawFittedText(t, Rectangle<int>(24, roundToInt(y), getWidth() - 48, roundToInt(h)), Justification::topLeft, 4, 1.0f);
    }

    std::vector<std::unique_ptr<HyperlinkButton>> links_;
};
}  // namespace
}  // namespace dd500::ui

// ---------------------------------------------------------------- editor

using namespace juce;
namespace ui = dd500::ui;

namespace {
// Where things sit on the 1480 x 941 design grid.
const Rectangle<int> kMeter(1184, 22, 225, 18);
const Rectangle<int> kDeckHead(34, 370, 1412, 35);
const Rectangle<int> kStrip(34, 659, 1412, 83);
const Rectangle<int> kFooter(10, 902, 1460, 29);
constexpr int kMeterSegments = 16;

Colour rgb(uint32 v) { return Colour(0xff000000u | v); }
}  // namespace

DonaldD500Editor::DonaldD500Editor(DonaldD500Processor& proc)
    : AudioProcessorEditor(proc), proc_(proc), apvts_(proc.parameters()), presetBar_(proc), browser_(proc, presetBar_),
      joystick_(apvts_),
      volume_(apvts_, "master", "Volume"), tune_(apvts_, "tune", "Master Tune", ui::ParamControl::Style::kKnob),
      keyboard_(proc.keyboardState(), MidiKeyboardComponent::horizontalKeyboard) {
    setLookAndFeel(&lnf_);
    plate_.onPaint = [this](Graphics& g) { paintFaceplate(g); };
    addAndMakeVisible(plate_);
    about_.setTooltip("About Donald D500");
    about_.setTitle("About Donald D500");
    about_.setMouseCursor(MouseCursor::PointingHandCursor);
    about_.onClick = [this] { showAbout(); };
    plate_.addAndMakeVisible(about_);

    buildPages();
    for (auto& p : pages_) {
        p->collectControls(controls_);
        plate_.addChildComponent(*p);
    }
    controls_[volume_.parameterId()] = &volume_;
    controls_[tune_.parameterId()] = &tune_;

    static const char* const kOnCaptions[2][2] = {{"U1", "U2"}, {"L1", "L2"}};
    for (int tone = 0; tone < 2; ++tone) {
        const String t = tone == 0 ? "u_" : "l_";
        structure_[tone] = std::make_unique<ui::StructurePicker>(apvts_, t + "structure");
        plate_.addChildComponent(*structure_[tone]);
        pitchEnv_[tone] = std::make_unique<ui::EnvelopeView>(
            apvts_, "PITCH ENV", StringArray{t + "penvT1", t + "penvT2", t + "penvT3", t + "penvT4"},
            StringArray{t + "penvL1", t + "penvL2", t + "penvSus"}, t + "penvL0", t + "penvEnd", true);
        plate_.addChildComponent(*pitchEnv_[tone]);
        for (int n = 0; n < 2; ++n) {
            const String on = t + "p" + String(n + 1) + "On";
            partialOn_[tone][n] =
                std::make_unique<ui::ParamControl>(apvts_, on, kOnCaptions[tone][n], ui::ParamControl::Style::kLed);
            controls_[on] = partialOn_[tone][n].get();
            plate_.addAndMakeVisible(*partialOn_[tone][n]);

            const String p = t + "p" + String(n + 1) + "_";
            tvfEnv_[tone][n] = std::make_unique<ui::EnvelopeView>(
                apvts_, "TVF ENV", StringArray{p + "tvfT1", p + "tvfT2", p + "tvfT3", p + "tvfT4", p + "tvfT5"},
                StringArray{p + "tvfL1", p + "tvfL2", p + "tvfL3", p + "tvfSus"}, String(), p + "tvfEnd", false);
            tvaEnv_[tone][n] = std::make_unique<ui::EnvelopeView>(
                apvts_, "TVA ENV", StringArray{p + "tvaT1", p + "tvaT2", p + "tvaT3", p + "tvaT4", p + "tvaT5"},
                StringArray{p + "tvaL1", p + "tvaL2", p + "tvaL3", p + "tvaSus"}, String(), String(), false);
            plate_.addChildComponent(*tvfEnv_[tone][n]);
            plate_.addChildComponent(*tvaEnv_[tone][n]);
        }
    }

    upper_.setTooltip("Edit the Upper tone");
    lower_.setTooltip("Edit the Lower tone");
    partial1_.setTooltip("Edit partial 1 of the selected tone");
    partial2_.setTooltip("Edit partial 2 of the selected tone");
    upper_.onClick = [this] { select(0, partial_, tab_); };
    lower_.onClick = [this] { select(1, partial_, tab_); };
    partial1_.onClick = [this] { select(part_, 0, tab_); };
    partial2_.onClick = [this] { select(part_, 1, tab_); };
    tabs_.onSelect = [this](int tab) { select(part_, partial_, tab); };

    keyboard_.setAvailableRange(kKeyboardLow, kKeyboardHigh);
    keyboard_.setScrollButtonsVisible(false);
    keyboard_.setWantsKeyboardFocus(false);
    keyboard_.setBlackNoteLengthProportion(0.63f);
    keyboard_.setBlackNoteWidthProportion(0.58f);

    for (auto* c : {static_cast<Component*>(&presetBar_), static_cast<Component*>(&joystick_),
                    static_cast<Component*>(&volume_), static_cast<Component*>(&tune_),
                    static_cast<Component*>(&upper_), static_cast<Component*>(&lower_),
                    static_cast<Component*>(&partial1_), static_cast<Component*>(&partial2_),
                    static_cast<Component*>(&tabs_), static_cast<Component*>(&keyboard_)})
        plate_.addAndMakeVisible(*c);
    plate_.addChildComponent(browser_);   // last: over the faders
    presetBar_.onBrowse = [this] {
        if (browser_.isVisible()) browser_.close();
        else browser_.open();
    };
    presetBar_.onChange = [this] { browser_.sync(); };

    layoutFaceplate();
    buildRules();
    showPage(0);
    updateContext();
    startTimerHz(30);

    setResizable(true, true);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio(static_cast<double>(kDesignWidth) / static_cast<double>(kDesignHeight));
    setResizeLimits(980, 623, 2400, 1526);
    // The size the user left it at (kept with the session), else the default.
    const int width = proc_.editorWidth() > 0 ? jlimit(980, 2400, proc_.editorWidth()) : kDefaultWidth;
    setSize(width, roundToInt(static_cast<double>(width) * kDesignHeight / kDesignWidth));
    sized_ = true;
}

DonaldD500Editor::~DonaldD500Editor() {
    // An open about box goes with the editor. It belongs to its modal
    // callback, so it is dismissed here, not deleted.
    if (aboutBox_ != nullptr) aboutBox_->dismiss();
    setLookAndFeel(nullptr);
}

void DonaldD500Editor::showAbout() {
    // Inside the editor: its look, and closed with it.
    aboutBox_ = &CallOutBox::launchAsynchronously(std::make_unique<ui::AboutPanel>(),
                                                  getLocalArea(&about_, about_.getLocalBounds()), this);
}

// The pages, in an order that keeps the first three where they always were
// (Performance, Upper tone, Upper partial 1).
void DonaldD500Editor::buildPages() {
    auto add = [this](int part, int partial, int tab, const String& name, const std::vector<ui::GroupSpec>& groups) {
        views_.push_back({part, partial, tab, name});
        pages_.push_back(std::make_unique<ui::Page>(apvts_, groups));
    };
    add(-1, -1, ui::kTabPerform, "Performance", ui::performGroups());
    for (int tone = 0; tone < 2; ++tone) {
        const String t = tone == 0 ? "u_" : "l_";
        const String name = tone == 0 ? "Upper" : "Lower";
        add(tone, -1, ui::kTabTone, name + "_Tone", ui::toneGroups(t));
        for (int n = 0; n < 2; ++n) {
            const String p = t + "p" + String(n + 1) + "_";
            const String partial = name + "_P" + String(n + 1);
            add(tone, n, ui::kTabWg, partial + "_WG", ui::wgGroups(p));
            add(tone, n, ui::kTabTvf, partial + "_TVF", ui::tvfGroups(p));
            add(tone, n, ui::kTabTva, partial + "_TVA", ui::tvaGroups(p));
        }
        add(tone, -1, ui::kTabLfo, name + "_LFO", ui::lfoGroups(t));
    }
    add(-1, -1, ui::kTabEffects, "Effects", ui::effectsGroups());
    add(-1, -1, ui::kTabEffects2, "Effects_2", ui::effects2Groups());
}

String DonaldD500Editor::pageName(int page) const {
    return (page >= 0 && page < numPages()) ? views_[static_cast<std::size_t>(page)].name : String();
}

void DonaldD500Editor::select(int part, int partial, int tab) {
    browser_.close();   // a tab or part button asks for the faders
    part_ = part;
    partial_ = partial;
    for (int i = 0; i < numPages(); ++i) {
        const auto& v = views_[static_cast<std::size_t>(i)];
        if (v.tab == tab && (v.part < 0 || v.part == part) && (v.partial < 0 || v.partial == partial)) {
            showPage(i);
            return;
        }
    }
}

void DonaldD500Editor::showPage(int page) {
    if (page < 0 || page >= numPages()) return;
    current_ = page;
    const auto& v = views_[static_cast<std::size_t>(page)];
    if (v.part >= 0) part_ = v.part;
    if (v.partial >= 0) partial_ = v.partial;
    tab_ = v.tab;
    for (int i = 0; i < numPages(); ++i) pages_[static_cast<std::size_t>(i)]->setVisible(i == page);

    tabs_.setSelected(tab_);
    upper_.setToggleState(part_ == 0, dontSendNotification);
    lower_.setToggleState(part_ == 1, dontSendNotification);
    partial1_.setToggleState(partial_ == 0, dontSendNotification);
    partial2_.setToggleState(partial_ == 1, dontSendNotification);
    joystick_.setTone(part_ == 0 ? "u_" : "l_");
    for (int tone = 0; tone < 2; ++tone) {
        structure_[tone]->setVisible(tone == part_);
        pitchEnv_[tone]->setVisible(tone == part_ && (tab_ == ui::kTabTone || tab_ == ui::kTabLfo));
        for (int n = 0; n < 2; ++n) {
            const bool here = tone == part_ && n == partial_;
            tvfEnv_[tone][n]->setVisible(here && tab_ == ui::kTabTvf);
            tvaEnv_[tone][n]->setVisible(here && tab_ != ui::kTabTvf && tab_ != ui::kTabTone && tab_ != ui::kTabLfo);
        }
    }

    static const char* const kTabTitles[ui::kNumTabs] = {"TONE", "LFO", "WG", "TVF", "TVA", "FX 1", "FX 2", "PERFORM"};
    const String tone = part_ == 0 ? "UPPER" : "LOWER";
    if (v.part < 0) editMode_ = String("PATCH / ") + kTabTitles[tab_];
    else if (v.partial < 0) editMode_ = tone + " / " + kTabTitles[tab_];
    else editMode_ = tone + " / PARTIAL " + String(partial_ + 1) + " / " + kTabTitles[tab_];
    updateContext();
    plate_.repaint();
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
    // The time fader only counts when the echo is on and not synced to the host.
    rule("delayTime", [value] { return value("delayOn") > 0.5f && roundToInt(value("delaySync")) == 0; });
    for (const char* id : {"reverbCharacter", "reverbDecay", "reverbSize", "reverbDamping", "reverbPredelay", "reverbWidth"})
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

String DonaldD500Editor::structureText(int part) const {
    const auto& s = la::structure(structure_[part]->selected());
    auto letter = [](la::PartialType t) { return t == la::PartialType::kPcm ? "P" : "S"; };
    return String(letter(s.p1)) + (s.ring ? String(CharPointer_UTF8(" \xc3\x97 ")) : String(" + ")) + letter(s.p2);
}

void DonaldD500Editor::updateContext() {
    for (const auto& [id, live] : rules_) {
        const bool a = live();
        active_[id] = a;
        if (auto it = controls_.find(id); it != controls_.end()) it->second->setActive(a);
    }
    joystick_.setVerticalActive(isControlActive("toneBalance"));

    auto value = [this](const String& id) { return apvts_.getRawParameterValue(id)->load(); };
    const bool whole = roundToInt(value("keyMode")) == 0;
    const bool toneView = views_[static_cast<std::size_t>(current_)].part >= 0;
    String hint = whole && part_ == 1 && toneView
                      ? "The Lower tone is silent in the Whole key mode -- choose Dual or Split on the PERFORM tab"
                      : String(CharPointer_UTF8("Double click to reset \xc2\xb7 Right click for MIDI learn"));
    if (const auto learning = proc_.midiLearn().learning(); learning.isNotEmpty())
        if (auto* p = apvts_.getParameter(learning))
            hint = "MIDI LEARN -- move a controller for " + p->getName(64).toUpperCase();
    learning_ = hint.startsWith("MIDI LEARN");
    const int voices = roundToInt(value("polyphony"));

    const String t = part_ == 0 ? "u_" : "l_";
    const auto& s = la::structure(roundToInt(value(t + "structure")));
    auto type = [](la::PartialType p) { return p == la::PartialType::kPcm ? "PCM" : "SYNTH"; };
    const String first = "LA STRUCTURE " + String(roundToInt(value(t + "structure"))).paddedLeft('0', 2);
    String ring = s.ring ? "RING MOD ON" : "RING MOD OFF";
    if (value(t + "ringMode") > 0.5f) ring = "RING MIX " + String(roundToInt(value(t + "ringMix")));
    const String second = String(type(s.p1)) + " + " + type(s.p2) + String(CharPointer_UTF8(" \xc2\xb7 ")) + ring;

    if (hint != hint_ || voices != voices_ || first != status_[0] || second != status_[1]) {
        hint_ = hint;
        voices_ = voices;
        status_[0] = first;
        status_[1] = second;
        plate_.repaint(kDeckHead);
        plate_.repaint(kStrip);
    }
    presetBar_.setInfo("U: " + structureText(0) + "   L: " + structureText(1));
}

bool DonaldD500Editor::isControlActive(const String& id) const {
    const auto it = active_.find(id);
    return it == active_.end() || it->second;
}

void DonaldD500Editor::timerCallback() {
    level_ = jmax(proc_.takeOutputPeak(), level_ * 0.8f);
    const float db = Decibels::gainToDecibels(level_, -100.0f);
    const int lit = jlimit(0, kMeterSegments, static_cast<int>(std::floor((db + 42.0f) / 3.0f)) + 1);
    if (lit != meter_) {
        meter_ = lit;
        plate_.repaint(kMeter);
    }
    bool midi = false;
    for (int note = 0; note < 128 && !midi; ++note) midi = proc_.keyboardState().isNoteOnForChannels(0xffff, note);
    if (midi != midiOn_) {
        midiOn_ = midi;
        plate_.repaint(kFooter);
    }
    if (++tick_ % 3 == 0) {
        updateContext();
        presetBar_.updateHistory();
    }
}

void DonaldD500Editor::paint(Graphics& g) { g.fillAll(rgb(0x080a0c)); }

void DonaldD500Editor::showMidiMenu(const String& id, const String& name, Component& target) {
    auto& learn = proc_.midiLearn();
    const int cc = learn.controllerOf(id);
    const bool armed = learn.learning() == id;
    PopupMenu menu;
    menu.setLookAndFeel(&lnf_);
    menu.addSectionHeader(name + (cc >= 0 ? "  (CC " + String(cc) + ")" : String()));
    menu.addItem(1, armed ? "Cancel MIDI learn" : "MIDI learn");
    menu.addItem(2, cc >= 0 ? "Remove CC " + String(cc) : String("Remove controller"), cc >= 0);
    menu.addSeparator();
    menu.addItem(3, "Remove all controllers", learn.any());
    menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&target),
                       [safe = Component::SafePointer<DonaldD500Editor>(this), id, armed](int result) {
                           if (safe == nullptr) return;
                           auto& l = safe->proc_.midiLearn();
                           if (result == 1) l.learn(armed ? String() : id);
                           else if (result == 2) l.clear(id);
                           else if (result == 3) l.clearAll();
                           safe->updateContext();
                       });
}

void DonaldD500Editor::resized() {
    if (sized_) proc_.setEditorWidth(getWidth());
    const float scale = jmin(static_cast<float>(getWidth()) / static_cast<float>(kDesignWidth),
                             static_cast<float>(getHeight()) / static_cast<float>(kDesignHeight));
    plate_.setTransform(AffineTransform::scale(scale).translated(
        (static_cast<float>(getWidth()) - static_cast<float>(kDesignWidth) * scale) * 0.5f,
        (static_cast<float>(getHeight()) - static_cast<float>(kDesignHeight) * scale) * 0.5f));
    plate_.setBounds(0, 0, kDesignWidth, kDesignHeight);
}

void DonaldD500Editor::layoutFaceplate() {
    about_.setBounds(28, 82, 176, 82);
    joystick_.setBounds(213, 115, 112, 112);
    volume_.setBounds(344, 74, 78, 195);
    presetBar_.setBounds(441, 109, 451, 125);

    int x = 916;
    for (auto* b : {&upper_, &lower_}) {
        b->setBounds(x, 141, 56, 26);
        x += 62;
    }
    x += 6;
    for (auto* b : {&partial1_, &partial2_}) {
        b->setBounds(x, 141, 56, 26);
        x += 62;
    }
    x = 919;
    for (int tone = 0; tone < 2; ++tone)
        for (int n = 0; n < 2; ++n) {
            partialOn_[tone][n]->setBounds(x, 197, 56, 26);
            x += 62;
        }
    for (auto& s : structure_) s->setBounds(1188, 74, 258, 195);

    tabs_.setBounds(10, 291, 1460, 62);
    browser_.setBounds(10, 353, 1460, 404);   // the deck and the strip below it
    for (auto& p : pages_) p->setBounds(34, 419, 1412, 223);

    const Rectangle<int> envelope(50, 667, 590, 67);
    for (int tone = 0; tone < 2; ++tone) {
        pitchEnv_[tone]->setBounds(envelope);
        for (int n = 0; n < 2; ++n) {
            tvfEnv_[tone][n]->setBounds(envelope);
            tvaEnv_[tone][n]->setBounds(envelope);
        }
    }
    tune_.setBounds(1262, 669, 172, 63);

    keyboard_.setBounds(38, 770, 1404, 130);
    int whiteKeys = 0;
    for (int note = kKeyboardLow; note <= kKeyboardHigh; ++note) whiteKeys += MidiMessage::isMidiNoteBlack(note) ? 0 : 1;
    keyboard_.setKeyWidth(static_cast<float>(keyboard_.getWidth()) / static_cast<float>(whiteKeys));
    keyboard_.setLowestVisibleKey(kKeyboardLow);
}

void DonaldD500Editor::paintFaceplate(Graphics& g) {
    using ui::Theme;
    auto text = [&g](const String& s, Rectangle<float> r, const Font& f, Colour c,
                     Justification j = Justification::centredLeft) {
        g.setColour(c);
        g.setFont(f);
        g.drawText(s, r, j, false);
    };
    auto title = [&](const String& s, Rectangle<float> r, Colour background) {
        const auto f = Theme::font(11.0f, Font::plain, 1.2f);
        g.setColour(Theme::blueLine);
        g.fillRect(r.getX(), r.getY() + 7.0f, r.getWidth(), 1.0f);
        const auto box = Rectangle<float>(GlyphArrangement::getStringWidth(f, s) + 18.0f, 16.0f)
                             .withCentre({r.getCentreX(), r.getY() + 7.0f});
        g.setColour(background);
        g.fillRect(box);
        text(s, box, f, Theme::blue, Justification::centred);
    };

    // the case
    const Rectangle<float> shell(0.0f, 0.0f, static_cast<float>(kDesignWidth), static_cast<float>(kDesignHeight));
    ColourGradient metal(rgb(0x767a7d), 0.0f, 0.0f, rgb(0x33383d), shell.getRight(), shell.getBottom(), false);
    metal.addColour(0.03, rgb(0x1c2024));
    metal.addColour(0.65, rgb(0x0a0c0e));
    g.setGradientFill(metal);
    g.fillRoundedRectangle(shell, 9.0f);
    g.setColour(rgb(0x51575c));
    g.drawRoundedRectangle(shell.reduced(0.5f), 9.0f, 1.0f);

    // top rail: vent, level meter, power lamp
    const Rectangle<float> rail(9.0f, 9.0f, 1462.0f, 45.0f);
    g.setGradientFill(ColourGradient(rgb(0x17191b), 0.0f, rail.getY(), rgb(0x08090a), 0.0f, rail.getBottom(), false));
    g.fillRect(rail);
    g.setColour(rgb(0x3f4549));
    g.fillRect(rail.withHeight(1.0f));
    const Rectangle<float> vent(26.0f, 18.0f, 1140.0f, 27.0f);
    g.setColour(rgb(0x050606));
    g.fillRect(vent);
    g.setColour(rgb(0x323638).withAlpha(0.8f));
    for (float y = vent.getY() + 3.0f; y < vent.getBottom(); y += 4.0f) g.fillRect(vent.getX(), y, vent.getWidth(), 1.0f);

    const auto meter = kMeter.toFloat();
    g.setColour(rgb(0x0a0c0e));
    g.fillRect(meter);
    g.setColour(rgb(0x020303));
    g.drawRect(meter, 1.0f);
    for (int i = 0; i < kMeterSegments; ++i) {
        const Colour colour = i >= 12 ? rgb(0xa8252d) : (i >= 9 ? rgb(0xd7bb30) : rgb(0x35cf68));
        const Rectangle<float> seg(meter.getX() + 10.0f + 13.0f * static_cast<float>(i), meter.getY() + 6.0f, 10.0f,
                                   6.0f);
        if (i < meter_) {
            g.setColour(colour.withAlpha(0.3f));
            g.fillRect(seg.expanded(2.0f));
            g.setColour(colour);
        } else {
            g.setColour(colour.withMultipliedBrightness(0.3f));
        }
        g.fillRect(seg);
    }
    const Rectangle<float> power(1427.0f, 18.0f, 27.0f, 27.0f);
    g.setGradientFill(ColourGradient(rgb(0x3d4247), 0.0f, power.getY(), rgb(0x111315), 0.0f, power.getBottom(), false));
    g.fillEllipse(power);
    g.setColour(rgb(0x08090a));
    g.drawEllipse(power, 1.0f);
    const auto lamp = Rectangle<float>(8.0f, 8.0f).withCentre(power.getCentre());
    g.setColour(rgb(0xe52230).withAlpha(0.3f));
    g.fillEllipse(lamp.expanded(4.0f));
    g.setColour(rgb(0xee3541));
    g.fillEllipse(lamp);

    // the body: brushed metal under the deck
    const Rectangle<float> body(10.0f, 54.0f, 1460.0f, 877.0f);
    g.setColour(rgb(0x2d3238));
    g.fillRect(body);
    g.setColour(rgb(0x32373d));
    for (float x = body.getX(); x < body.getRight(); x += 5.0f) g.fillRect(x, 353.0f, 1.0f, 404.0f);

    // programmer
    const Rectangle<float> prog(10.0f, 54.0f, 1460.0f, 237.0f);
    ColourGradient pg(rgb(0x16191c), prog.getX(), 0.0f, rgb(0x191c20), prog.getRight(), 0.0f, false);
    pg.addColour(0.32, rgb(0x292d31));
    pg.addColour(0.67, rgb(0x0f1113));
    g.setGradientFill(pg);
    g.fillRect(prog);
    g.setColour(rgb(0x60666a));
    g.fillRect(prog.withHeight(1.0f));
    g.setColour(rgb(0x4b5156));
    g.fillRect(prog.withTop(prog.getBottom() - 3.0f).withHeight(1.0f));
    g.setColour(rgb(0x050606));
    g.fillRect(prog.withTop(prog.getBottom() - 2.0f));

    text("DIGITAL SYNTHESIZER", {34.0f, 86.0f, 170.0f, 13.0f}, Theme::font(10.0f, Font::bold, 1.8f), rgb(0x87c9f4));
    text("Donald D500", {33.0f, 96.0f, 175.0f, 54.0f}, Theme::font(38.0f, Font::plain, -1.2f), rgb(0x87c9f4));
    text("PARTIAL SYNTHESIS ENGINE", {34.0f, 147.0f, 170.0f, 13.0f}, Theme::font(10.0f, Font::bold, 1.2f), rgb(0xa1b4c0));

    title("PART SELECT", {911.0f, 119.0f, 258.0f, 14.0f}, Theme::panel);
    title("PARTIAL ON / OFF", {911.0f, 175.0f, 258.0f, 14.0f}, Theme::panel);

    // deck head
    const auto head = kDeckHead.toFloat();
    g.setColour(rgb(0x4a5055));
    g.fillRect(head.withTop(head.getBottom() - 1.0f));
    text("EDIT MODE", head.withWidth(84.0f).withHeight(16.0f), Theme::font(10.0f, Font::plain, 1.0f), rgb(0x77848c));
    text(editMode_, head.withTrimmedLeft(86.0f).withWidth(360.0f).withHeight(16.0f),
         Theme::font(12.5f, Font::bold, 1.0f), rgb(0x8fc9ed));
    text(hint_, head.withHeight(16.0f), Theme::font(11.0f, learning_ ? Font::bold : Font::plain, 0.6f),
         learning_ ? Theme::blueBright : rgb(0x8a9399), Justification::centred);
    text("VOICES", head.withTrimmedRight(30.0f).withHeight(16.0f), Theme::font(10.0f, Font::plain, 1.0f),
         rgb(0x77848c), Justification::centredRight);
    text(String(voices_), head.withHeight(16.0f), Theme::font(14.0f, Font::bold), rgb(0xcad3d8),
         Justification::centredRight);

    // lower strip
    const auto strip = kStrip.toFloat();
    g.setColour(rgb(0x16191c).withAlpha(0.53f));
    g.fillRect(strip);
    g.setColour(rgb(0x737a7e));
    g.drawRect(strip, 1.0f);
    text(status_[0], {665.0f, strip.getY() + 22.0f, 560.0f, 15.0f}, Theme::font(12.0f, Font::bold, 1.0f),
         rgb(0x96cdee));
    text(status_[1], {665.0f, strip.getY() + 44.0f, 560.0f, 14.0f}, Theme::font(10.5f, Font::plain, 0.8f),
         rgb(0x828d94));

    // keyboard well and footer
    g.setColour(rgb(0x101214));
    g.fillRect(Rectangle<float>(10.0f, 757.0f, 1460.0f, 145.0f));
    g.setColour(rgb(0x15181b));
    g.fillRect(Rectangle<float>(10.0f, 757.0f, 1460.0f, 13.0f));
    const auto foot = kFooter.toFloat();
    g.setColour(rgb(0x121416));
    g.fillRect(foot);
    const auto footFont = Theme::font(10.0f, Font::plain, 1.3f);
    const auto footText = foot.reduced(28.0f, 0.0f);
    text("DONALD D500 SOFTWARE INSTRUMENT", footText, footFont, rgb(0x7d8990));
    const double rate = proc_.getSampleRate();
    text(String("V") + VERSION + (rate > 0.0 ? String(CharPointer_UTF8(" \xc2\xb7 ")) + String(rate / 1000.0, 1) + " KHZ"
                                              : String()),
         footText, footFont, rgb(0x7d8990), Justification::centred);
    text("MIDI", footText, footFont, rgb(0x7d8990), Justification::centredRight);
    const auto led = Rectangle<float>(5.0f, 5.0f).withCentre({footText.getRight() - 34.0f, foot.getCentreY()});
    if (midiOn_) {
        g.setColour(rgb(0x3fd36b).withAlpha(0.3f));
        g.fillEllipse(led.expanded(3.0f));
    }
    g.setColour(midiOn_ ? rgb(0x3fd36b) : rgb(0x1f4a2c));
    g.fillEllipse(led);
}

StringArray DonaldD500Editor::boundParameterIds() const {
    StringArray out;
    for (const auto& [id, control] : controls_) out.add(id);
    out.addArray(joystick_.parameterIds());
    for (const auto& s : structure_) out.add(s->parameterId());
    return out;
}

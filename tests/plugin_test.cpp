// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Plugin-level checks: the processor as a host would see it.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <functional>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "SampleLoader.h"

namespace {

// Runs the message loop until `done` holds or `ms` have passed; the MIDI
// program change arrives through a 20 ms timer, which a busy CI machine may
// fire late, so tests wait on the result instead of a fixed time.
bool waitFor(const std::function<bool()>& done, int ms = 2000) {
    const auto deadline = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(ms);
    while (!done() && juce::Time::getMillisecondCounter() < deadline)
        juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
    return done();
}

struct JuceInit {
    juce::ScopedJuceInitialiser_GUI init;
};

double render_rms(DonaldD500Processor& proc, int note, int blocks) {
    juce::AudioBuffer<float> buf(2, 512);
    double sum = 0;
    long n = 0;
    for (int b = 0; b < blocks; ++b) {
        juce::MidiBuffer midi;
        if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, note, 0.9f), 0);
        buf.clear();
        proc.processBlock(buf, midi);
        for (int i = 0; i < buf.getNumSamples(); ++i, ++n) sum += static_cast<double>(buf.getSample(0, i)) * buf.getSample(0, i);
    }
    return std::sqrt(sum / static_cast<double>(n));
}

void set(DonaldD500Processor& proc, const char* id, float plain) {
    auto* p = proc.parameters().getParameter(id);
    REQUIRE(p != nullptr);
    p->setValueNotifyingHost(p->convertTo0to1(plain));
}

}  // namespace

TEST_CASE("note names at the end of file names", "[plugin][samples]") {
    CHECK(dd500::noteFromName("Bell_C5") == 72);
    CHECK(dd500::noteFromName("pad-F#3") == 54);
    CHECK(dd500::noteFromName("Eb2") == 39);
    CHECK(dd500::noteFromName("low_C-1") == 0);
    CHECK(dd500::noteFromName("A4") == 69);
    CHECK(dd500::noteFromName("Choir") == -1);
    CHECK(dd500::noteFromName("Take12") == -1);
    CHECK(dd500::noteFromName("ABC3") == -1);   // C3 glued to a word
}

TEST_CASE("processor loads the factory samples and plays every structure", "[plugin]") {
    JuceInit juce;
    DonaldD500Processor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);

    auto* pcm1 = dynamic_cast<juce::AudioParameterChoice*>(proc.parameters().getParameter("u_p1_sample"));
    REQUIRE(pcm1 != nullptr);
    CHECK(pcm1->choices.size() >= 99);
    CHECK(pcm1->choices.contains("atk_marimba"));
    CHECK(pcm1->choices.contains("loop_flute"));
    CHECK(pcm1->getCurrentChoiceName() == "atk_marimba");
    CHECK(proc.getLatencySamples() == 24 + 72);   // halfband 23.5 rounded, limiter lookahead 1.5 ms

    for (int structure = 1; structure <= 7; ++structure) {
        INFO("structure " << structure);
        set(proc, "u_structure", static_cast<float>(structure));
        CHECK(render_rms(proc, 60, 40) > 1.0e-3);
        juce::MidiBuffer off;
        off.addEvent(juce::MidiMessage::allSoundOff(1), 0);
        juce::AudioBuffer<float> buf(2, 512);
        proc.processBlock(buf, off);
    }
}

TEST_CASE("effect parameters exist and reach the engine", "[plugin][fx]") {
    JuceInit juce;
    DonaldD500Processor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    for (const char* id : {"chorusMode", "chorusRate", "chorusDepth", "chorusMix", "eqLowGain", "eqLowFreq",
                           "eqMid1Gain", "eqMid1Freq", "eqMid2Gain", "eqMid2Freq", "eqHighGain", "eqHighFreq",
                           "reverbMix", "reverbDecay", "reverbSize", "reverbDamping", "reverbPredelay",
                           "reverbWidth", "lofiOn", "lofiBits", "lofiRate", "lofiTone", "lofiMix"})
        CHECK(proc.parameters().getParameter(id) != nullptr);
    CHECK(proc.getTailLengthSeconds() > 2.0);

    // Default chorus + reverb: a mono LA voice comes out in stereo.
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
    double diff = 0;
    for (int b = 0; b < 40; ++b) {
        buf.clear();
        proc.processBlock(buf, midi);
        midi.clear();
        for (int i = 0; i < 512; ++i) diff += std::abs(buf.getSample(0, i) - buf.getSample(1, i));
    }
    CHECK(diff > 1.0);

    // Switching oversampling mid-stream (same rate) keeps the effects working.
    set(proc, "oversampling", 0.0f);
    midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.9f), 0);
    double energy = 0;
    for (int b = 0; b < 20; ++b) {
        buf.clear();
        proc.processBlock(buf, midi);
        midi.clear();
        energy += buf.getRMSLevel(0, 0, 512);
    }
    CHECK(energy > 0.01);
}

TEST_CASE("state round-trips through the host, samples by name", "[plugin][state]") {
    JuceInit juce;
    DonaldD500Processor a, b;
    set(a, "u_structure", 5.0f);
    set(a, "l_p2_cutoff", 33.3f);
    set(a, "lofiOn", 1.0f);
    auto* sample = dynamic_cast<juce::AudioParameterChoice*>(a.parameters().getParameter("u_p2_sample"));
    REQUIRE(sample != nullptr);
    sample->setValueNotifyingHost(sample->convertTo0to1(static_cast<float>(sample->choices.indexOf("loop_flute"))));

    juce::MemoryBlock state;
    a.getStateInformation(state);
    CHECK(state.toString().contains("\"loop_flute\""));   // stored by name, not index
    b.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(static_cast<int>(b.parameters().getRawParameterValue("u_structure")->load()) == 5);
    CHECK(b.parameters().getRawParameterValue("l_p2_cutoff")->load() == Catch::Approx(33.3f).margin(0.05f));
    CHECK(b.parameters().getRawParameterValue("lofiOn")->load() > 0.5f);
    auto* bs = dynamic_cast<juce::AudioParameterChoice*>(b.parameters().getParameter("u_p2_sample"));
    CHECK(bs->getCurrentChoiceName() == "loop_flute");
}

TEST_CASE("a CLAP host hears that a loaded state changed the values", "[plugin][state]") {
    JuceInit juce;
    struct Listener : juce::AudioProcessorListener {
        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& d) override { rescans += d.programChanged; }
        int rescans = 0;
    };
    // The CLAP wrapper sets no wrapper type, like a processor made directly.
    for (const auto& [type, rescans] : {std::pair{juce::AudioProcessor::wrapperType_Undefined, 1},
                                        std::pair{juce::AudioProcessor::wrapperType_VST3, 0}}) {
        juce::AudioProcessor::setTypeOfNextNewPlugin(type);
        DonaldD500Processor proc;
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        Listener listener;
        proc.addListener(&listener);
        proc.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        proc.removeListener(&listener);
        CHECK(listener.rescans == rescans);
    }
}

TEST_CASE("every parameter reads back the text it shows", "[plugin][params]") {
    JuceInit juce;
    DonaldD500Processor proc;
    for (auto* p : proc.getParameters()) {
        int wrong = 0;
        juce::String first;
        for (int i = 0; i <= 500; ++i) {
            const auto text = p->getText(static_cast<float>(i) / 500.0f, 64);
            const auto again = p->getText(p->getValueForText(text), 64);
            if (text != again && wrong++ == 0) first = text + " -> " + again;
        }
        INFO(p->getName(64) << ": " << first);
        CHECK(wrong == 0);
    }

    // Typed by hand: with and without the unit.
    auto typed = [&](const char* id, const char* text) {
        auto* p = proc.parameters().getParameter(id);
        return p->getText(p->getValueForText(text), 64);
    };
    for (const auto& [text, value] : {std::pair{"0 %", 0.0f}, std::pair{"100", 1.0f}})   // the ends exactly: off is off
        CHECK(juce::exactlyEqual(proc.parameters().getParameter("reverbMix")->getValueForText(text), value));
    CHECK(typed("u_p1_cutoff", "1000") == typed("u_p1_cutoff", "1 kHz"));
    CHECK(typed("u_p1_tvaT2", "0.5 s") == typed("u_p1_tvaT2", "500 ms"));
    CHECK(typed("delayTime", "250").startsWith("250"));
    CHECK(typed("reverbDecay", "3") == "3.00 s");
    CHECK(typed("u_p1_level", "-inf") == "-inf dB");
    CHECK(typed("splitPoint", "c3") == "C3");
    CHECK(typed("transpose", "3") == "+3 st");
}

TEST_CASE("parameter table: complete, unique, mapped onto the engine", "[plugin][params]") {
    JuceInit juce;
    DonaldD500Processor proc;
    const auto& all = proc.getParameters();
    CHECK(all.size() > 250);
    juce::StringArray ids;
    for (auto* base : all)
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(base)) ids.add(p->getParameterID());
    juce::StringArray unique(ids);
    unique.removeDuplicates(false);
    CHECK(unique.size() == ids.size());

    set(proc, "u_p1_cutoff", 50.0f);
    set(proc, "l_p2_tvaT2", 75.0f);
    set(proc, "u_lfo2Rate", 20.0f);
    set(proc, "keyMode", 2.0f);
    set(proc, "splitPoint", 48.0f);
    set(proc, "u_ringMode", 1.0f);
    set(proc, "u_ringMix", 30.0f);
    set(proc, "reverbDecay", 6.0f);
    CHECK_FALSE(proc.currentSettings().fx.reverb.vintage);   // both new in 0.7.0 and off by default
    CHECK(proc.currentSettings().patch.warmth == 0.0f);
    set(proc, "reverbCharacter", 1.0f);
    set(proc, "warmth", 0.6f);
    const auto s = proc.currentSettings();
    namespace c = la::curves;
    CHECK(s.patch.tone[la::kUpper].partial[0].tvf.cutoff_hz == Catch::Approx(c::cutoff_hz(50.0f)));
    CHECK(s.patch.tone[la::kLower].partial[1].tva.time[1] == Catch::Approx(c::env_time_seconds(75.0f)));
    CHECK(s.patch.tone[la::kUpper].lfo[1].rate_hz == Catch::Approx(c::lfo_rate_hz(20.0f)));
    CHECK(s.patch.key_mode == la::KeyMode::kSplit);
    CHECK(s.patch.split_point == 48);
    CHECK(s.patch.tone[la::kUpper].ring_override);
    CHECK(s.patch.tone[la::kUpper].ring_mix == Catch::Approx(0.3f));
    CHECK(s.fx.reverb.decay_s == Catch::Approx(6.0f).margin(0.01));
    CHECK(s.fx.reverb.vintage);
    CHECK(s.patch.warmth == Catch::Approx(0.6f));

    // Display text speaks the unit.
    auto* t = proc.parameters().getParameter("u_p1_tvaT2");
    CHECK(t->getCurrentValueAsText().containsAnyOf("ms"));
}

TEST_CASE("factory presets load cleanly and all sound", "[plugin][presets]") {
    JuceInit juce;
    DonaldD500Processor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    const auto& presets = proc.factoryPresets();
    REQUIRE(presets.size() >= 6);
    CHECK(presets.front().name == "Init");
    CHECK(proc.getNumPrograms() == static_cast<int>(presets.size()));
    for (std::size_t i = 0; i < presets.size(); ++i) {
        INFO("preset " << presets[i].name);
        // Fixed program numbers (tools/presets/programs.json), contiguous from 0.
        CHECK(static_cast<int>(presets[i].json["program"]) == static_cast<int>(i));
        juce::StringArray problems;
        CHECK(dd500::applyPreset(proc.parameters(), presets[i].json, &problems));
        CHECK(problems.joinIntoString("; ") == "");
        proc.setCurrentProgram(static_cast<int>(i));
        CHECK(render_rms(proc, 60, 30) > 1.0e-3);
        juce::MidiBuffer off;
        off.addEvent(juce::MidiMessage::allSoundOff(1), 0);
        juce::AudioBuffer<float> buf(2, 512);
        proc.processBlock(buf, off);
    }
}

TEST_CASE("presets: capture / apply round trip, defaults for missing ids", "[plugin][presets]") {
    JuceInit juce;
    DonaldD500Processor a, b;
    set(a, "u_p2_coarse", 12.0f);
    set(a, "chorusMode", 3.0f);
    const auto json = dd500::capturePreset(a.parameters(), "Test", "Unit");
    CHECK(json["name"].toString() == "Test");
    CHECK(json["params"]["chorusMode"].toString() == "Dimension");

    set(b, "reverbMix", 0.9f);   // must go back to its default
    CHECK(dd500::applyPreset(b.parameters(), json));
    CHECK(static_cast<int>(b.parameters().getRawParameterValue("u_p2_coarse")->load()) == 12);
    CHECK(static_cast<int>(b.parameters().getRawParameterValue("chorusMode")->load()) == 3);

    // A sparse preset: only one value, everything else default.
    auto sparse = juce::JSON::parse(R"({"format":"donald-d500-preset","version":1,"name":"x",
        "params":{"u_structure":4, "nope":1, "u_p1_sample":"no_such_sample"}})");
    juce::StringArray problems;
    CHECK(dd500::applyPreset(b.parameters(), sparse, &problems));
    CHECK(static_cast<int>(b.parameters().getRawParameterValue("u_structure")->load()) == 4);
    CHECK(static_cast<int>(b.parameters().getRawParameterValue("u_p2_coarse")->load()) == 0);
    CHECK(problems.size() == 2);

    // Not a preset: refused, nothing changes.
    CHECK_FALSE(dd500::applyPreset(b.parameters(), juce::JSON::parse(R"({"format":"other"})")));
    CHECK(static_cast<int>(b.parameters().getRawParameterValue("u_structure")->load()) == 4);

    // Files.
    const auto file = juce::File::createTempFile(".d500");
    CHECK(dd500::savePresetFile(file, json));
    CHECK(dd500::loadPresetFile(file)["params"]["chorusMode"].toString() == "Dimension");
    file.deleteFile();
}

#include "PluginEditor.h"

namespace {
void snapshot(juce::Component& c, const juce::File& dir, const juce::String& name) {
    const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, 1.0f);
    juce::FileOutputStream out(dir.getChildFile(name + ".png"));
    if (out.openedOk()) {
        out.setPosition(0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream(image, out);
    }
}
}  // namespace

TEST_CASE("editor shows every parameter exactly once", "[plugin][editor]") {
    JuceInit juce;
    DonaldD500Processor proc;
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditor());
    auto* editor = dynamic_cast<DonaldD500Editor*>(base.get());
    REQUIRE(editor != nullptr);
    CHECK(editor->getWidth() == DonaldD500Editor::kDefaultWidth);

    // The about box opens inside the editor and goes with it.
    const int before = editor->getNumChildComponents();
    editor->showAbout();
    CHECK(editor->getNumChildComponents() == before + 1);

    juce::StringArray all;
    for (auto* p : proc.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(p)) all.add(r->getParameterID());
    auto bound = editor->boundParameterIds();
    CHECK(bound.size() == all.size());
    juce::StringArray missing, twice;
    for (const auto& id : all) {
        int n = 0;
        for (const auto& b : bound) n += b == id ? 1 : 0;
        if (n == 0) missing.add(id);
        if (n > 1) twice.add(id);
    }
    CHECK(missing.joinIntoString(", ") == "");
    CHECK(twice.joinIntoString(", ") == "");
    CHECK(editor->presetBar().numEntries() >= 6);

    // The menu groups by category, independent of the program numbers.
    CHECK(editor->presetBar().selectedName() == "Init");
    // A program change from outside the bar (MIDI, host) shows up in it.
    proc.setCurrentProgram(5);
    CHECK(waitFor([&] { return editor->presetBar().selectedName() == proc.factoryPresets()[5].name; }));

    // Optional screenshots of every page, for a visual check.
    const auto dirName = juce::SystemStats::getEnvironmentVariable("DD500_SNAPSHOT_DIR", {});
    if (dirName.isNotEmpty()) {
        const juce::File dir(dirName);
        dir.createDirectory();
        for (int page = 0; page < editor->numPages(); ++page) {
            editor->showPage(page);
            snapshot(*editor, dir, editor->pageName(page));
        }
        editor->setSize(980, 640);   // the smallest allowed size
        editor->showPage(2);
        snapshot(*editor, dir, "Small_Upper_P1");
    }
}

namespace {
// The first component of a type below `root` that `accept` takes, at any depth.
template <typename T, typename Accept>
T* firstOfType(juce::Component& root, Accept accept) {
    for (auto* c : root.getChildren()) {
        if (auto* t = dynamic_cast<T*>(c); t != nullptr && accept(*t)) return t;
        if (auto* t = firstOfType<T>(*c, accept)) return t;
    }
    return nullptr;
}
}  // namespace

// A menu in a window of its own fails in GarageBand, which runs the plugin in
// another process: no click reaches the window of a submenu.
TEST_CASE("menus open inside the editor, not as windows of their own", "[plugin][editor]") {
    JuceInit juce;
    DonaldD500Processor proc;
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditor());
    auto* editor = dynamic_cast<DonaldD500Editor*>(base.get());
    REQUIRE(editor != nullptr);
    const int windows = juce::Desktop::getInstance().getNumComponents();
    const auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil(20); };
    const auto openMenu = [&]() -> juce::Component* {
        auto* menu = juce::Component::getCurrentlyModalComponent();
        REQUIRE(menu != nullptr);
        CHECK(menu->getParentComponent() == editor);
        CHECK(juce::Desktop::getInstance().getNumComponents() == windows);
        return menu;
    };
    const auto close = [&] {
        juce::PopupMenu::dismissAllActiveMenus();
        pump();
        REQUIRE(juce::Component::getCurrentlyModalComponent() == nullptr);
    };

    SECTION("the preset browser of the LCD") {
        auto& bar = editor->presetBar();
        const auto at = juce::Point<float>(40.0f, 40.0f);   // on the LCD
        const auto now = juce::Time::getCurrentTime();
        bar.mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(),
                                       0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &bar, &bar, now, at, now, 1, false));
        auto& browser = editor->presetBrowser();
        CHECK(browser.isVisible());
        CHECK(juce::Desktop::getInstance().getNumComponents() == windows);
        CHECK(editor->getLocalBounds().contains(editor->getLocalArea(&browser, browser.getLocalBounds())));
        browser.close();
    }
    SECTION("the list of a choice") {
        auto* readout = firstOfType<dd500::ui::Readout>(*editor, [](auto& r) { return r.onClick != nullptr; });
        REQUIRE(readout != nullptr);
        readout->onClick();
        openMenu();
        close();
    }
    SECTION("the MIDI learn menu") {
        const auto ids = editor->boundParameterIds();
        REQUIRE(ids.size() > 0);
        editor->showMidiMenu(ids[0], "Parameter", *editor);
        openMenu();
        close();
    }
}

TEST_CASE("undo and A/B: the player's steps, not the host's", "[plugin][editor][history]") {
    JuceInit juce;
    juce::TemporaryFile tmp;
    const auto dir = tmp.getFile();
    REQUIRE(dir.createDirectory());
    DonaldD500Processor proc;
    proc.setUserPresetDirectory(dir);
    auto& history = proc.history();
    const auto param = [&](const char* id) { return proc.parameters().getParameter(id); };
    const auto value = [&](const char* id) { return param(id)->getValue(); };
    const auto edit = [&](const char* id, float v) {   // as an attachment does it
        param(id)->beginChangeGesture();
        param(id)->setValueNotifyingHost(v);
        param(id)->endChangeGesture();
    };
    const float warmth = value("warmth"), mix = value("reverbMix");
    CHECK_FALSE(history.canUndo());

    SECTION("edits undo and redo; automation makes no step and is left alone") {
        edit("warmth", 0.5f);
        edit("reverbMix", 0.9f);
        param("chorusMix")->setValueNotifyingHost(0.77f);   // the host's
        history.undo();
        CHECK(value("reverbMix") == Catch::Approx(mix));
        CHECK(value("warmth") == Catch::Approx(0.5f));
        history.undo();
        CHECK(value("warmth") == Catch::Approx(warmth).margin(1e-6));
        CHECK_FALSE(history.canUndo());
        CHECK(value("chorusMix") == Catch::Approx(0.77f).margin(0.01));
        history.redo();
        CHECK(value("warmth") == Catch::Approx(0.5f));
        edit("reverbMix", 0.3f);   // a new edit ends the redo
        CHECK_FALSE(history.canRedo());
    }
    SECTION("a mouse wheel and a joystick make one step each") {
        for (const float v : {0.1f, 0.2f, 0.3f}) edit("warmth", v);
        history.undo();
        CHECK(value("warmth") == Catch::Approx(warmth).margin(1e-6));
        CHECK_FALSE(history.canUndo());
        for (auto* id : {"u_balance", "toneBalance"}) param(id)->beginChangeGesture();
        for (auto* id : {"u_balance", "toneBalance"}) param(id)->setValueNotifyingHost(0.2f);
        for (auto* id : {"u_balance", "toneBalance"}) param(id)->endChangeGesture();
        history.undo();
        CHECK(value("u_balance") == Catch::Approx(0.5f).margin(0.01));
        CHECK(value("toneBalance") == Catch::Approx(0.5f).margin(0.01));
        CHECK_FALSE(history.canUndo());
    }
    SECTION("a preset over an edited sound can be taken back, with its name") {
        proc.setCurrentProgram(5);
        edit("warmth", 0.66f);
        const auto file = dir.getChildFile("Mine.d500");
        REQUIRE(dd500::savePresetFile(file, dd500::capturePreset(proc.parameters(), "Mine", "User")));
        edit("tune", 0.7f);
        proc.setCurrentProgram(9);
        REQUIRE(proc.loadUserPreset(file));
        history.undo();
        CHECK(proc.getCurrentProgram() == 9);
        CHECK(proc.currentUserPreset() == juce::File());
        history.undo();
        CHECK(proc.getCurrentProgram() == 5);
        CHECK(value("warmth") == Catch::Approx(0.66f));
        CHECK(value("tune") == Catch::Approx(0.7f).margin(0.01));
        history.redo();
        history.redo();
        CHECK(proc.currentUserPreset() == file);
    }
    SECTION("A and B: two sounds with a history each; COPY can be undone") {
        edit("warmth", 0.4f);
        history.selectSlot(1);   // starts as a copy
        CHECK(value("warmth") == Catch::Approx(0.4f));
        CHECK_FALSE(history.canUndo());
        proc.setCurrentProgram(7);
        edit("warmth", 0.9f);
        edit("transpose", 1.0f);   // the player's, in neither sound
        history.selectSlot(0);
        CHECK(value("warmth") == Catch::Approx(0.4f));
        CHECK(proc.getCurrentProgram() == 0);
        CHECK(value("transpose") == Catch::Approx(1.0f));
        history.copyToOther();
        history.selectSlot(1);
        CHECK(value("warmth") == Catch::Approx(0.4f));
        history.undo();
        CHECK(value("warmth") == Catch::Approx(0.9f));
        CHECK(proc.getCurrentProgram() == 7);
        // another session starts over
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        proc.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        CHECK(history.slot() == 0);
        CHECK_FALSE(history.canUndo());
        CHECK(value("warmth") == Catch::Approx(0.9f));
    }
    SECTION("the buttons and the LCD") {
        std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditor());
        auto& bar = dynamic_cast<DonaldD500Editor&>(*base).presetBar();
        const auto button = [&](const char* text) {
            auto* b = firstOfType<dd500::ui::LedButton>(bar, [&](auto& x) { return x.getButtonText() == text; });
            REQUIRE(b != nullptr);
            return b;
        };
        CHECK_FALSE(button("UNDO")->isEnabled());
        bar.select(3);
        const auto name = bar.selectedName();
        button("B")->onClick();
        CHECK(button("B")->getToggleState());
        bar.select(4);
        button("UNDO")->onClick();
        CHECK(waitFor([&] { return bar.selectedName() == name; }));
        CHECK(button("REDO")->isEnabled());
        // A saved sound keeps its name through a look at the other one.
        REQUIRE(proc.saveUserPreset(dir.getChildFile("Kept.d500")));
        bar.refresh();
        CHECK(waitFor([&] { return bar.selectedName() == "Kept"; }));
        bar.select(4);
        button("UNDO")->onClick();
        CHECK(waitFor([&] { return bar.selectedName() == "Kept"; }));
        button("A")->onClick();
        CHECK(waitFor([&] { return bar.selectedName() == name; }));
        button("B")->onClick();
        CHECK(waitFor([&] { return bar.selectedName() == "Kept"; }));
        // A file from outside the preset folder shows its name, and goes again.
        const auto outside = dir.getChildFile("elsewhere").getChildFile("Far Away.d500");
        REQUIRE(dd500::savePresetFile(outside, dd500::capturePreset(proc.parameters(), "Far Away", "User")));
        REQUIRE(proc.loadUserPreset(outside));
        CHECK(waitFor([&] { return bar.selectedName() == "Far Away"; }));
        button("UNDO")->onClick();
        CHECK(waitFor([&] { return bar.selectedName() == "Kept"; }));
    }
    dir.deleteRecursively();
}

TEST_CASE("preset browser: search, categories, favorites", "[plugin][editor][presets]") {
    JuceInit juce;
    juce::TemporaryFile tmp;
    const auto dir = tmp.getFile();
    REQUIRE(dir.createDirectory());
    DonaldD500Processor proc;
    proc.setUserPresetDirectory(dir);
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditor());
    auto* editor = dynamic_cast<DonaldD500Editor*>(base.get());
    REQUIRE(editor != nullptr);
    auto& bar = editor->presetBar();
    auto& browser = editor->presetBrowser();
    CHECK_FALSE(browser.isVisible());

    // A preset saved after the editor opened is there, and the current one stays current.
    proc.setCurrentProgram(5);
    REQUIRE(waitFor([&] { return bar.selectedName() == proc.factoryPresets()[5].name; }));
    REQUIRE(dd500::savePresetFile(dir.getChildFile("My Brass.d500"),
                                  dd500::capturePreset(proc.parameters(), "My Brass", "User")));
    browser.open();
    CHECK(browser.shownNames().size() == static_cast<int>(proc.factoryPresets().size()) + 1);
    CHECK(bar.entries()[static_cast<std::size_t>(bar.current())].factoryIndex == 5);

    // Every word has to match, in the name or the category, in any case and order.
    browser.setSearch("80S brass");
    CHECK(browser.shownNames().contains("Digital Brass 80s"));
    CHECK_FALSE(browser.shownNames().contains("My Brass"));
    browser.setSearch("no such preset");
    CHECK(browser.shownNames().isEmpty());
    browser.setSearch({});
    browser.setCategory("User");
    CHECK(browser.shownNames() == juce::StringArray{"My Brass"});
    browser.setCategory("Bass");
    for (const auto& name : browser.shownNames())
        for (const auto& e : bar.entries())
            if (e.name == name) CHECK(e.category == "Bass");

    // Filtering and starring load nothing; the arrow keys do.
    CHECK(proc.getCurrentProgram() == 5);
    const auto entry = [&](const juce::String& name) {
        for (int i = 0; i < bar.numEntries(); ++i)
            if (bar.entries()[static_cast<std::size_t>(i)].name == name) return i;
        return -1;
    };
    browser.setCategory("Favorites");
    CHECK(browser.shownNames().isEmpty());
    browser.toggleFavorite(entry("Warm Analog Pad"));
    browser.toggleFavorite(entry("My Brass"));
    CHECK(browser.shownNames() == juce::StringArray{"Warm Analog Pad", "My Brass"});
    CHECK(proc.getCurrentProgram() == 5);
    auto* list = firstOfType<juce::ListBox>(browser, [](auto& l) { return l.getName() == "Presets"; });
    REQUIRE(list != nullptr);
    list->keyPressed(juce::KeyPress(juce::KeyPress::downKey));
    CHECK(bar.selectedName() == "Warm Analog Pad");
    CHECK(proc.getProgramName(proc.getCurrentProgram()) == "Pads: Warm Analog Pad");

    // The favorites are on disk, for every other instance, and come off again.
    DonaldD500Processor other;
    other.setUserPresetDirectory(dir);
    std::unique_ptr<juce::AudioProcessorEditor> base2(other.createEditor());
    auto& browser2 = dynamic_cast<DonaldD500Editor&>(*base2).presetBrowser();
    browser2.setCategory("Favorites");
    browser2.open();
    browser2.setCategory("Favorites");
    CHECK(browser2.shownNames() == juce::StringArray{"Warm Analog Pad", "My Brass"});
    browser2.toggleFavorite(entry("My Brass"));
    browser.toggleFavorite(entry("Warm Analog Pad"));   // must not bring the other one back
    CHECK(browser.shownNames().isEmpty());
    CHECK(dd500::loadFavorites(dir).isEmpty());

    // Esc clears the search first, then closes.
    browser.setSearch("pad");
    browser.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
    CHECK(browser.isVisible());
    browser.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
    CHECK_FALSE(browser.isVisible());
    dir.deleteRecursively();
}

TEST_CASE("editor dims what does nothing in the current context", "[plugin][editor]") {
    JuceInit juce;
    DonaldD500Processor proc;
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditor());
    auto* editor = dynamic_cast<DonaldD500Editor*>(base.get());
    REQUIRE(editor != nullptr);
    auto check = [&](const char* id) {
        editor->updateContext();
        return editor->isControlActive(id);
    };

    // Structure 1 (S + S): oscillators live, samples not.
    set(proc, "u_structure", 1.0f);
    CHECK(check("u_p1_wave"));
    CHECK_FALSE(check("u_p1_sample"));
    // Structure 3 (P + S): P1 plays a sample.
    set(proc, "u_structure", 3.0f);
    CHECK(check("u_p1_sample"));
    CHECK_FALSE(check("u_p1_wave"));
    CHECK(check("u_p2_wave"));

    // Pulse width only for the square wave.
    set(proc, "u_p2_wave", 0.0f);   // Saw
    CHECK_FALSE(check("u_p2_pw"));
    set(proc, "u_p2_wave", 1.0f);   // Square
    CHECK(check("u_p2_pw"));

    // Ring mix only in continuous ring mode.
    set(proc, "u_ringMode", 0.0f);
    CHECK_FALSE(check("u_ringMix"));
    set(proc, "u_ringMode", 1.0f);
    CHECK(check("u_ringMix"));

    // TVF off dims the filter and its envelope; bias values need a bias.
    set(proc, "l_p1_tvfOn", 0.0f);
    CHECK_FALSE(check("l_p1_cutoff"));
    CHECK_FALSE(check("l_p1_tvfT1"));
    set(proc, "l_p1_tvfOn", 1.0f);
    CHECK(check("l_p1_cutoff"));
    CHECK_FALSE(check("l_p1_biasPoint"));
    set(proc, "l_p1_bias", 1.0f);
    CHECK(check("l_p1_biasPoint"));

    // A partial switched off dims everything on its page.
    set(proc, "u_p2On", 0.0f);
    CHECK_FALSE(check("u_p2_level"));
    CHECK_FALSE(check("u_p2_cutoff"));

    // Key mode and effects.
    set(proc, "keyMode", 0.0f);
    CHECK_FALSE(check("splitPoint"));
    set(proc, "keyMode", 2.0f);
    CHECK(check("splitPoint"));
    CHECK_FALSE(check("toneBalance"));
    set(proc, "lofiOn", 0.0f);
    CHECK_FALSE(check("lofiBits"));

    // Rotary: its rotor switch is live, the chorus rate is not.
    set(proc, "chorusMode", 4.0f);
    CHECK(check("rotarySpeed"));
    CHECK_FALSE(check("chorusRate"));
    set(proc, "chorusMode", 1.0f);
    CHECK_FALSE(check("rotarySpeed"));
    CHECK(check("chorusRate"));
}

#include "preset_render.h"

// The bank is levelled by tools/presets/make_presets.py --levels: towards
// -17 LUFS integrated loudness on the phrase that suits the preset (chord,
// line or hits; see preset_render.h), never past -1.5 dBTP. A preset may be
// quieter only when the true-peak ceiling holds it back.
TEST_CASE("every factory preset is levelled, unclipped and well-behaved", "[plugin][presets][loudness]") {
    JuceInit juce;
    DonaldD500Processor proc;
    for (int i = 0; i < proc.getNumPrograms(); ++i) {
        proc.setCurrentProgram(i);
        const auto& name = proc.factoryPresets()[static_cast<std::size_t>(i)].name;
        const auto& preset = proc.factoryPresets()[static_cast<std::size_t>(i)];
        const auto s = dd500::render::renderPreset(proc, preset);
        INFO(name << ": " << s.lufs << " LUFS, true peak " << s.true_peak_db << ", tail " << s.tail_db);
        CHECK(s.finite);
        CHECK(s.true_peak_db <= -1.0);        // typical playing: under the limiter's ceiling
        CHECK(s.hard_true_peak_db <= -0.3);   // played as hard as it gets: the limiter holds it
        // Quieter only when the true-peak ceiling holds it back. Init keeps
        // the neutral defaults and is not levelled.
        if (name != "Init") CHECK((s.lufs >= -18.0 || s.true_peak_db >= -2.0));
        CHECK(proc.parameters().getRawParameterValue("master")->load() == Catch::Approx(0.0f).margin(1e-3));   // Master is the player's
        CHECK(s.lufs <= -16.0);
        CHECK(s.tail_db < -20.0);   // releases, does not hang
    }
}

// Writes a PNG of the editor to $DD500_SNAPSHOT (the README image), with the
// factory preset $DD500_SNAPSHOT_PRESET (by name; default Init) on page
// $DD500_SNAPSHOT_PAGE (0 Performance, 1 Upper Tone, 2 Upper P1 WG .. 17 FX 1, 18 FX 2; default 2).
// Hidden: ./Builds/Tests "[.snapshot]"
TEST_CASE("Editor snapshot", "[.snapshot]") {
    const auto path = juce::SystemStats::getEnvironmentVariable("DD500_SNAPSHOT", {});
    if (!juce::File::isAbsolutePath(path)) SKIP("DD500_SNAPSHOT not set");
    JuceInit juce;
    DonaldD500Processor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    if (const auto name = juce::SystemStats::getEnvironmentVariable("DD500_SNAPSHOT_PRESET", {}); name.isNotEmpty()) {
        const auto& presets = proc.factoryPresets();
        const auto it = std::find_if(presets.begin(), presets.end(), [&](const auto& p) { return p.name == name; });
        REQUIRE(it != presets.end());
        proc.setCurrentProgram(static_cast<int>(it - presets.begin()));
    }
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditor());
    auto* editor = dynamic_cast<DonaldD500Editor*>(base.get());
    REQUIRE(editor != nullptr);
    editor->showPage(juce::SystemStats::getEnvironmentVariable("DD500_SNAPSHOT_PAGE", "2").getIntValue());
    editor->updateContext();
    // With $DD500_SNAPSHOT_BROWSER set (to a search, or "*" for none), the preset browser is open.
    if (const auto search = juce::SystemStats::getEnvironmentVariable("DD500_SNAPSHOT_BROWSER", {}); search.isNotEmpty()) {
        editor->presetBrowser().open();
        editor->presetBrowser().setSearch(search == "*" ? juce::String() : search);
    }
    // With $DD500_SNAPSHOT_ABOUT set, the about box is open.
    if (juce::SystemStats::getEnvironmentVariable("DD500_SNAPSHOT_ABOUT", {}).isNotEmpty()) {
        editor->showAbout();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(50);   // (a box is dismissed after 200 ms while the process is in the background)
    }
    const juce::File file(path);
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    snapshot(*editor, file.getParentDirectory(), file.getFileNameWithoutExtension());
    CHECK(file.existsAsFile());
}

TEST_CASE("MIDI program change selects a factory preset on the message thread", "[plugin][presets]") {
    JuceInit juce;
    DonaldD500Processor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    const int target = 5;
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::programChange(1, target), 0);
    juce::AudioBuffer<float> buf(2, 512);
    proc.processBlock(buf, midi);
    CHECK(proc.getCurrentProgram() == 0);   // not in the audio callback ...
    CHECK(waitFor([&] { return proc.getCurrentProgram() == target; }));   // ... but right after it
}

TEST_CASE("bank select 1 + program change loads a user preset, bank 0 a factory one", "[plugin][presets]") {
    JuceInit juce;
    juce::TemporaryFile tmp;
    const auto dir = tmp.getFile();
    REQUIRE(dir.createDirectory());
    DonaldD500Processor proc;
    proc.setUserPresetDirectory(dir);
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);

    // Two user presets that differ in the master level; file-name order is program order.
    auto* master = proc.parameters().getParameter("master");
    for (auto [name, db] : {std::pair{"A Quiet", -12.0f}, std::pair{"B Loud", 3.0f}}) {
        master->setValueNotifyingHost(master->convertTo0to1(db));
        REQUIRE(dd500::savePresetFile(dir.getChildFile(juce::String(name) + ".d500"),
                                      dd500::capturePreset(proc.parameters(), name, "User")));
    }
    REQUIRE(proc.userPresetFiles().size() == 2);

    // Sends bank + program and waits until `done` (or, without one, 200 ms:
    // ten timer ticks, for a change that must not happen).
    auto send = [&](int bank, int program, std::function<bool()> done = nullptr) {
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 0, bank), 0);
        midi.addEvent(juce::MidiMessage::programChange(1, program), 1);
        juce::AudioBuffer<float> buf(2, 512);
        proc.processBlock(buf, midi);
        if (done) waitFor(done);
        else waitFor([] { return false; }, 200);
    };
    auto userIs = [&](const char* name) {
        return [&proc, name] { return proc.currentUserPreset().getFileNameWithoutExtension() == name; };
    };
    proc.setCurrentProgram(3);
    send(DonaldD500Processor::kUserBank, 0, userIs("A Quiet"));
    CHECK(proc.currentUserPreset().getFileNameWithoutExtension() == "A Quiet");
    CHECK(proc.parameters().getRawParameterValue("master")->load() == Catch::Approx(-12.0f));
    send(DonaldD500Processor::kUserBank, 1, userIs("B Loud"));
    CHECK(proc.currentUserPreset().getFileNameWithoutExtension() == "B Loud");
    CHECK(proc.parameters().getRawParameterValue("master")->load() == Catch::Approx(3.0f));
    send(DonaldD500Processor::kUserBank, 7);   // no such user preset: nothing changes
    CHECK(proc.currentUserPreset().getFileNameWithoutExtension() == "B Loud");
    send(DonaldD500Processor::kFactoryBank, 5, [&] { return proc.getCurrentProgram() == 5; });
    CHECK(proc.getCurrentProgram() == 5);
    CHECK(proc.currentUserPreset() == juce::File());

    // Raw bank bytes, waiting for the timer until the expected preset is
    // loaded (or 2 s have passed) instead of a fixed time.
    auto sendRaw = [&](std::initializer_list<std::pair<int, int>> ccs, int program, const juce::String& expect,
                       int waitMs = 2000) {
        juce::MidiBuffer midi;
        for (auto [cc, value] : ccs) midi.addEvent(juce::MidiMessage::controllerEvent(1, cc, value), 0);
        midi.addEvent(juce::MidiMessage::programChange(1, program), 1);
        juce::AudioBuffer<float> buf(2, 512);
        proc.processBlock(buf, midi);
        const auto deadline = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(waitMs);
        while (proc.currentUserPreset().getFileNameWithoutExtension() != expect
               && juce::Time::getMillisecondCounter() < deadline)
            juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(30);   // and nothing else arrives
        return proc.currentUserPreset().getFileNameWithoutExtension();
    };
    CHECK(sendRaw({{0, 0}, {32, 1}}, 0, "A Quiet") == "A Quiet");    // LSB convention
    CHECK(sendRaw({{0, 1}, {32, 1}}, 1, "B Loud") == "B Loud");      // both bytes say 1
    CHECK(sendRaw({{32, 1}}, 0, "A Quiet") == "A Quiet");            // LSB alone after MSB 1
    CHECK(sendRaw({{0, 1}}, 1, "B Loud") == "B Loud");               // a new MSB clears a stale LSB
    // Ignored banks (the positive cases above prove delivery within 20 ms;
    // 200 ms is ten timer ticks).
    CHECK(sendRaw({{0, 0}, {32, 5}}, 0, "A Quiet", 200) == "B Loud");   // bank 5
    CHECK(sendRaw({{0, 2}}, 0, "A Quiet", 200) == "B Loud");            // bank 256

    CHECK(DonaldD500Processor::bankFor(0, 0) == DonaldD500Processor::kFactoryBank);
    for (auto [msb, lsb] : {std::pair{1, 0}, std::pair{0, 1}, std::pair{1, 1}})
        CHECK(DonaldD500Processor::bankFor(msb, lsb) == DonaldD500Processor::kUserBank);
    for (auto [msb, lsb] : {std::pair{0, 5}, std::pair{5, 0}, std::pair{2, 0}, std::pair{1, 2}})
        CHECK(DonaldD500Processor::bankFor(msb, lsb) == -1);
    dir.deleteRecursively();
}

namespace {

// Strikes a key on the processor, holds it and returns the pitch of the
// first channel: the lag of the autocorrelation peak near `expected`. A
// negative note strikes nothing and listens to what is held.
double pitchOf(DonaldD500Processor& p, int note, double expected, bool release = true) {
    std::vector<float> x;
    juce::AudioBuffer<float> buffer(2, 512);
    for (int b = 0; b < 60; ++b) {
        juce::MidiBuffer midi;
        if (b == 0 && note >= 0) midi.addEvent(juce::MidiMessage::noteOn(1, note, 0.8f), 0);
        buffer.clear();
        p.processBlock(buffer, midi);
        if (b >= 10) x.insert(x.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + 512);
    }
    if (release) {
        juce::MidiBuffer off;
        off.addEvent(juce::MidiMessage::allSoundOff(1), 0);
        p.processBlock(buffer, off);
    }
    auto corr = [&](int lag) {
        double sum = 0.0;
        for (std::size_t i = 0; i + static_cast<std::size_t>(lag) < x.size(); ++i)
            sum += static_cast<double>(x[i]) * x[i + static_cast<std::size_t>(lag)];
        return sum / static_cast<double>(x.size() - static_cast<std::size_t>(lag));
    };
    const int lo = static_cast<int>(48000.0 / (expected * 1.12)), hi = static_cast<int>(48000.0 / (expected / 1.12)) + 1;
    int best = lo;
    for (int lag = lo; lag <= hi; ++lag)
        if (corr(lag) > corr(best)) best = lag;
    const double a = corr(best - 1), b = corr(best), c = corr(best + 1);
    return 48000.0 / (static_cast<double>(best) + 0.5 * (a - c) / (a - 2.0 * b + c));
}

void setPlain(DonaldD500Processor& p, const char* id, float value) {
    auto* param = p.parameters().getParameter(id);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

}  // namespace

TEST_CASE("Transpose shifts the keys, Tune the pitch; presets leave both alone", "[plugin][tuning]") {
    JuceInit juce;
    DonaldD500Processor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    proc.setCurrentProgram(0);   // Init: a saw
    const double a3 = pitchOf(proc, 57, 220.0);
    CHECK(a3 == Catch::Approx(220.0).epsilon(3e-3));

    setPlain(proc, "transpose", 12.0f);
    CHECK(pitchOf(proc, 57, 440.0) == Catch::Approx(440.0).epsilon(3e-3));
    setPlain(proc, "transpose", 0.0f);
    setPlain(proc, "tune", -50.0f);   // a quarter tone down
    CHECK(pitchOf(proc, 57, 220.0) == Catch::Approx(220.0 * std::pow(2.0, -0.5 / 12.0)).epsilon(1e-3));

    // A held note keeps its pitch when the transposition changes meanwhile.
    setPlain(proc, "tune", 0.0f);
    pitchOf(proc, 57, 220.0, false);              // strike and hold A3
    setPlain(proc, "transpose", 7.0f);
    CHECK(pitchOf(proc, -1, 220.0) == Catch::Approx(220.0).epsilon(3e-3));

    // Presets, program changes and user presets leave the player's settings alone ...
    setPlain(proc, "tune", 12.5f);
    proc.setCurrentProgram(5);
    CHECK(proc.parameters().getRawParameterValue("transpose")->load() == Catch::Approx(7.0f));
    CHECK(proc.parameters().getRawParameterValue("tune")->load() == Catch::Approx(12.5f));
    const auto preset = dd500::capturePreset(proc.parameters(), "Mine", "User");
    CHECK_FALSE(preset["params"].getDynamicObject()->hasProperty("transpose"));
    CHECK_FALSE(preset["params"].getDynamicObject()->hasProperty("tune"));

    // ... while the host's session state keeps them.
    juce::MemoryBlock state;
    proc.getStateInformation(state);
    DonaldD500Processor other;
    other.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(other.parameters().getRawParameterValue("transpose")->load() == Catch::Approx(7.0f));
    CHECK(other.parameters().getRawParameterValue("tune")->load() == Catch::Approx(12.5f));
}

TEST_CASE("MIDI learn: the next controller moves the armed parameter; kept with the session", "[plugin][midilearn]") {
    JuceInit juce;
    DonaldD500Processor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 256);
    proc.prepareToPlay(48000.0, 256);
    auto send = [&proc](int cc, int value) {
        juce::AudioBuffer<float> buffer(2, 256);
        buffer.clear();
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::controllerEvent(1, cc, value), 0);
        proc.processBlock(buffer, midi);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(40);   // the processor's timer applies it
    };
    auto* cutoff = proc.parameters().getParameter("u_p1_cutoff");
    REQUIRE(cutoff != nullptr);
    auto& learn = proc.midiLearn();

    // Nothing is assigned at first: a controller changes nothing.
    const float before = cutoff->getValue();
    send(74, 100);
    CHECK(cutoff->getValue() == before);
    CHECK_FALSE(learn.any());

    // Bank select and the sustain pedal cannot be learned; the next real controller is.
    learn.learn("u_p1_cutoff");
    CHECK(learn.learning() == "u_p1_cutoff");
    send(0, 1);
    send(64, 127);
    CHECK(learn.learning() == "u_p1_cutoff");
    send(74, 127);
    CHECK(learn.learning().isEmpty());
    CHECK(learn.controllerOf("u_p1_cutoff") == 74);
    // (The processor's timer applies it: wait for that, a loaded machine may take a while.)
    CHECK(waitFor([&] { return cutoff->getValue() > 0.999f; }));
    send(74, 0);
    CHECK(waitFor([&] { return cutoff->getValue() < 0.001f; }));

    // A parameter has one controller: learning again moves it.
    learn.learn("u_p1_cutoff");
    send(21, 64);
    CHECK(learn.controllerOf("u_p1_cutoff") == 21);
    CHECK(waitFor([&] { return std::abs(cutoff->getValue() - 64.0f / 127.0f) < 0.01f; }));
    send(74, 127);   // the old controller no longer moves it
    CHECK(cutoff->getValue() == Catch::Approx(64.0f / 127.0f).margin(0.01f));

    // The session keeps the assignments and the editor's width; a preset does not.
    proc.setEditorWidth(1500);
    juce::MemoryBlock state;
    proc.getStateInformation(state);
    DonaldD500Processor other;
    other.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(other.midiLearn().controllerOf("u_p1_cutoff") == 21);
    CHECK(other.editorWidth() == 1500);
    CHECK_FALSE(dd500::capturePreset(proc.parameters(), "Mine", "User").getDynamicObject()->hasProperty("midiLearn"));
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(other.createEditor());
        CHECK(editor->getWidth() == 1500);
    }

    learn.clear("u_p1_cutoff");
    CHECK_FALSE(learn.any());
}

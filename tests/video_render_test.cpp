// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Renders a MIDI file as sound and as pictures of the editor, for the feature
// video (tools/video). Sound and picture come from the same offline run, so
// they are in sync by construction. Hidden; run it explicitly:
//
//   DD500_VIDEO_MIDI=video/score.mid DD500_VIDEO_AUTOMATION=video/score.automation.txt \
//       DD500_VIDEO_DIR=video/frames ./Builds/Tests "[.video]"
//
// Writes into DD500_VIDEO_DIR: audio.wav (48 kHz, 24 bit), f00000.png ... (one
// per video frame) and controls.txt ("id x y w h" of every control on every
// page, in picture pixels, and "editor 0 0 w h").
//
// The automation file has lines "seconds id value" (the value in the
// parameter's own unit); the id "page" shows an editor page (0 Performance,
// 1 Upper Tone, 2 Upper P1, ...). Program changes in the MIDI file select a
// factory preset between two blocks, as a host does.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginEditor.h"
#include "PluginProcessor.h"

namespace {

struct Point {
    double seconds;
    juce::String id;
    float value;
};

std::vector<Point> readAutomation(const juce::File& file) {
    std::vector<Point> points;
    juce::StringArray lines;
    file.readLines(lines);
    for (auto line : lines) {
        line = line.upToFirstOccurrenceOf("#", false, false).trim();
        if (line.isEmpty()) continue;
        const auto parts = juce::StringArray::fromTokens(line, " \t", "");
        REQUIRE(parts.size() == 3);
        points.push_back({parts[0].getDoubleValue(), parts[1], parts[2].getFloatValue()});
    }
    std::stable_sort(points.begin(), points.end(), [](const Point& a, const Point& b) { return a.seconds < b.seconds; });
    return points;
}

// Every visible parameter control below `c`, with its bounds in the editor.
void collectControls(juce::Component& c, juce::Component& editor, std::map<juce::String, juce::Rectangle<int>>& out) {
    for (auto* child : c.getChildren()) {
        if (!child->isVisible()) continue;   // (isShowing needs a window on screen)
        juce::String id;
        if (auto* p = dynamic_cast<dd500::ui::ParamControl*>(child)) id = p->parameterId();
        if (auto* s = dynamic_cast<dd500::ui::SettingBar*>(child)) id = s->parameterId();
        if (id.isNotEmpty() && out.count(id) == 0) out[id] = editor.getLocalArea(child, child->getLocalBounds());
        collectControls(*child, editor, out);
    }
}

}  // namespace

TEST_CASE("Render a MIDI file as sound and pictures of the editor", "[.video]") {
    const auto env = [](const char* name) { return juce::SystemStats::getEnvironmentVariable(name, {}); };
    if (env("DD500_VIDEO_MIDI").isEmpty() || env("DD500_VIDEO_DIR").isEmpty()) SKIP("set DD500_VIDEO_MIDI and DD500_VIDEO_DIR");
    juce::ScopedJuceInitialiser_GUI juceInit;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const juce::File dir = cwd.getChildFile(env("DD500_VIDEO_DIR"));
    REQUIRE(dir.createDirectory());
    const int fps = juce::jlimit(1, 120, env("DD500_VIDEO_FPS").isEmpty() ? 30 : env("DD500_VIDEO_FPS").getIntValue());
    const float scale = juce::jlimit(0.25f, 4.0f, env("DD500_VIDEO_SCALE").isEmpty() ? 1.2f : env("DD500_VIDEO_SCALE").getFloatValue());
    const bool pictures = env("DD500_VIDEO_PICTURES") != "0";

    juce::MidiFile file;
    {
        juce::FileInputStream in(cwd.getChildFile(env("DD500_VIDEO_MIDI")));
        REQUIRE(in.openedOk());
        REQUIRE(file.readFrom(in));
    }
    file.convertTimestampTicksToSeconds();
    juce::MidiMessageSequence seq;
    for (int t = 0; t < file.getNumTracks(); ++t) seq.addSequence(*file.getTrack(t), 0.0);
    seq.sort();
    std::vector<Point> automation;
    if (env("DD500_VIDEO_AUTOMATION").isNotEmpty()) {
        const auto f = cwd.getChildFile(env("DD500_VIDEO_AUTOMATION"));
        REQUIRE(f.existsAsFile());
        automation = readAutomation(f);
    }

    constexpr double rate = 48000.0;
    const int perFrame = static_cast<int>(rate) / fps;
    REQUIRE(perFrame * fps == static_cast<int>(rate));
    DonaldD500Processor proc;
    proc.setPlayConfigDetails(0, 2, rate, perFrame);
    proc.prepareToPlay(rate, perFrame);
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditorAndMakeActive());
    auto* editor = dynamic_cast<DonaldD500Editor*>(base.get());
    REQUIRE(editor != nullptr);

    // Where every control sits, page by page.
    std::map<juce::String, juce::Rectangle<int>> controls;
    for (int page = 0; page < editor->numPages(); ++page) {
        editor->showPage(page);
        collectControls(*editor, *editor, controls);
    }
    editor->showPage(0);
    {
        const auto px = [scale](int v) { return juce::roundToInt(static_cast<float>(v) * scale); };
        juce::String text;
        for (const auto& [id, r] : controls)
            text << id << " " << px(r.getX()) << " " << px(r.getY()) << " " << px(r.getWidth()) << " " << px(r.getHeight())
                 << "\n";
        text << "editor 0 0 " << px(editor->getWidth()) << " " << px(editor->getHeight()) << "\n";
        REQUIRE(dir.getChildFile("controls.txt").replaceWithText(text));
    }

    const double length = seq.getEndTime() + 3.0;
    const int frames = static_cast<int>(std::ceil(length * fps));
    juce::AudioBuffer<float> audio(2, frames * perFrame);
    audio.clear();
    int next = 0;
    std::size_t nextPoint = 0;
    for (int f = 0; f < frames; ++f) {
        const int from = f * perFrame, to = from + perFrame;
        // Automation up to the end of this frame, then the MIDI of the frame.
        while (nextPoint < automation.size() && automation[nextPoint].seconds * rate < to) {
            const auto& p = automation[nextPoint++];
            if (p.id == "page") {
                editor->showPage(juce::roundToInt(p.value));
                continue;
            }
            auto* param = proc.parameters().getParameter(p.id);
            INFO("automation id " << p.id);
            REQUIRE(param != nullptr);
            param->setValueNotifyingHost(param->convertTo0to1(p.value));
        }
        juce::AudioBuffer<float> block(2, perFrame);
        block.clear();
        int pos = from;
        auto renderTo = [&](int end, juce::MidiBuffer& midi) {
            if (end <= pos) return;
            juce::AudioBuffer<float> part(block.getArrayOfWritePointers(), 2, pos - from, end - pos);
            proc.processBlock(part, midi);
            midi.clear();
            pos = end;
        };
        juce::MidiBuffer midi;
        for (; next < seq.getNumEvents(); ++next) {
            const auto& m = seq.getEventPointer(next)->message;
            const int at = static_cast<int>(m.getTimeStamp() * rate);
            if (at >= to) break;
            if (m.isMetaEvent()) continue;
            if (m.isProgramChange()) {   // between two blocks, as a host does
                renderTo(std::max(at, pos), midi);
                proc.setCurrentProgram(m.getProgramChangeNumber());
                continue;
            }
            midi.addEvent(m, std::max(0, at - pos));
        }
        renderTo(to, midi);
        for (int ch = 0; ch < 2; ++ch) audio.copyFrom(ch, from, block, ch, 0, perFrame);

        if (pictures) {
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20);   // editor timers: context, envelopes, keys
            const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, scale);
            juce::PNGImageFormat png;
            const auto out = dir.getChildFile(juce::String::formatted("f%05d.png", f));
            out.deleteFile();
            juce::FileOutputStream stream(out);
            REQUIRE(png.writeImageToStream(image, stream));
        }
    }

    float peak = 0.0f;
    for (int ch = 0; ch < 2; ++ch) peak = std::max(peak, audio.getMagnitude(ch, 0, audio.getNumSamples()));
    WARN(frames << " frames at " << fps << " fps, peak " << juce::Decibels::gainToDecibels(peak) << " dBFS");
    CHECK(std::isfinite(peak));
    CHECK(peak < 1.0f);

    const auto wav = dir.getChildFile("audio.wav");
    wav.deleteFile();
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(wav);
    auto writer = format.createWriterFor(
        stream, juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
    REQUIRE(writer != nullptr);
    writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples());
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include "Parameters.h"

#include <array>
#include <cmath>
#include <limits>

#include <la/curves.h>

namespace dd500 {
namespace {

using namespace juce;
namespace c = la::curves;
using Range = NormalisableRange<float>;
using Text = std::function<String(float)>;

Range panel() { return Range(0.0f, 100.0f, 0.1f); }
Range bipolar() { return Range(-50.0f, 50.0f, 0.1f); }

// Note: juce::String(x, 0) means "full precision", not "no decimals".
String num(float v, int decimals) {
    return decimals <= 0 ? String(roundToInt(v)) : String(v, decimals);
}
String seconds(float s) {
    // The limits are where the rounded number needs another digit: never "10.0 ms" beside "10 ms".
    if (s <= 0.0f) return "0 ms";
    if (s < 0.00995f) return num(s * 1000.0f, 1) + " ms";
    if (s < 0.9995f) return num(s * 1000.0f, 0) + " ms";
    return num(s, 2) + " s";
}
String hertz(float hz) {
    if (hz < 99.95f) return num(hz, 1) + " Hz";
    if (hz < 999.5f) return num(hz, 0) + " Hz";
    return num(hz / 1000.0f, 2) + " kHz";
}
String percent(float x01) { return num(x01 * 100.0f, 0) + " %"; }
String noteName(int n) { return MidiMessage::getMidiNoteName(n, true, true, 4); }

// The number in a parameter's text, in Hz, seconds or its own unit.
// `bare` scales a number typed without a unit.
double quantity(const String& text, double bare = 1.0) {
    if (text.containsIgnoreCase("-inf")) return -std::numeric_limits<double>::infinity();
    const String number = text.substring(jmax(0, text.indexOfAnyOf("+-.0123456789")));
    const String unit = number.trimCharactersAtStart("+-.0123456789 ").trim();
    const double scale = unit.isEmpty() ? bare : unit.equalsIgnoreCase("kHz") ? 1000.0 : unit.equalsIgnoreCase("ms") ? 0.001 : 1.0;
    return number.getDoubleValue() * scale;
}

// The value whose text comes closest to `typed`: the inverse of `text`, which
// must rise or fall over the whole range. Many values share one rounded text;
// this finds both ends of that stretch and takes the middle, unless an end of
// the range or the default is among them.
float valueForText(const Range& r, float def, const Text& text, const String& typed) {
    const double wanted = quantity(typed, text(def).endsWith(" ms") ? 0.001 : 1.0);
    for (const float v : {r.start, r.end, def})
        if (exactlyEqual(quantity(text(v)), wanted)) return v;
    const bool falling = quantity(text(r.end)) < quantity(text(r.start));
    auto edge = [&](bool upper) {
        float lo = r.start, hi = r.end;
        for (int i = 0; i < 32; ++i) {
            const float mid = 0.5f * (lo + hi);
            const double q = quantity(text(r.snapToLegalValue(mid)));
            const bool below = falling ? (upper ? q >= wanted : q > wanted) : (upper ? q <= wanted : q < wanted);
            (below ? lo : hi) = mid;
        }
        return lo;
    };
    return 0.5f * (edge(false) + edge(true));
}

const StringArray kLfoNames{"LFO 1", "LFO 2", "LFO 3"};

class Builder {
public:
    explicit Builder(ParameterSet& set) : set_(set) {}

    // The plugin version a parameter first appeared in (JUCE's version hint;
    // AU hosts need it to grow for parameters added later).
    void since(int version) noexcept { version_ = version; }

    void flt(const String& id, const String& name, Range r, float def, Apply a, Text text = nullptr,
             const String& label = {}) {
        auto attr = AudioParameterFloatAttributes().withLabel(label);
        if (!text) {   // decimals from the step size, plus the unit
            const int decimals = r.interval >= 1.0f ? 0 : (r.interval >= 0.1f ? 1 : 2);
            const String unit = label.isEmpty() ? String() : " " + label;
            text = [decimals, unit](float v) { return num(v, decimals) + unit; };
        }
        // "-0.00" is "0.00"
        text = [text](float v) {
            const String t = text(v);
            return t.startsWithChar('-') && exactlyEqual(quantity(t), 0.0) ? t.substring(1) : t;
        };
        attr = attr.withStringFromValueFunction([text](float v, int) { return text(v); })
                   .withValueFromStringFunction([r, def, text](const String& t) { return valueForText(r, def, text, t); });
        add(std::make_unique<AudioParameterFloat>(ParameterID{id, version_}, name, r, def, attr), std::move(a));
    }

    void integer(const String& id, const String& name, int lo, int hi, int def, Apply a,
                 std::function<String(int)> text = nullptr) {
        auto attr = AudioParameterIntAttributes();
        if (text)
            attr = attr.withStringFromValueFunction([text](int v, int) { return text(v); })
                       .withValueFromStringFunction([lo, hi, text](const String& t) {
                           for (int v = lo; v <= hi; ++v)
                               if (text(v).equalsIgnoreCase(t.trim())) return v;
                           return t.getIntValue();
                       });
        add(std::make_unique<AudioParameterInt>(ParameterID{id, version_}, name, lo, hi, def, attr), std::move(a));
    }

    void choice(const String& id, const String& name, const StringArray& items, int def, Apply a) {
        add(std::make_unique<AudioParameterChoice>(ParameterID{id, version_}, name, items, def), std::move(a));
    }

    void boolean(const String& id, const String& name, bool def, Apply a) {
        add(std::make_unique<AudioParameterBool>(ParameterID{id, version_}, name, def), std::move(a));
    }

private:
    void add(std::unique_ptr<RangedAudioParameter> p, Apply a) {
        set_.applies.emplace_back(p->getParameterID(), std::move(a));
        set_.layout.add(std::move(p));
    }

    ParameterSet& set_;
    int version_ = 1;
};

// Init-patch values per partial.
struct PartialDefaults {
    int wave;
    float pw;
    float fine;
    float cutoff, reso, env_depth;
    std::array<float, 5> tvf_t;   // T1..T5
    std::array<float, 5> tvf_l;   // L1 L2 L3 Sus End
    std::array<float, 5> tva_t;
    std::array<float, 4> tva_l;   // L1 L2 L3 Sus
    float level, velo;
    const char* sample;
};

const PartialDefaults kPartialDefaults[2] = {
    {0, 0.0f, 0.0f, 55.0f, 20.0f, 20.0f, {10, 55, 60, 65, 55}, {100, 55, 40, 30, 0},
     {5, 55, 60, 70, 50}, {100, 75, 65, 60}, 100.0f, 25.0f, "atk_marimba"},
    {1, 40.0f, 8.0f, 65.0f, 10.0f, 10.0f, {5, 45, 55, 65, 50}, {100, 50, 35, 25, 0},
     {5, 45, 55, 65, 50}, {100, 60, 45, 35}, 80.0f, 25.0f, "loop_strings"},
};

void addPartial(Builder& b, std::size_t ti, std::size_t pi, const String& tone, const StringArray& samples) {
    const String id = tone + "_p" + String(static_cast<int>(pi) + 1) + "_";
    const String nm = (ti == la::kUpper ? "Upper " : "Lower ") + String("P") + String(static_cast<int>(pi) + 1) + " ";
    const auto& d = kPartialDefaults[pi];
    auto P = [ti, pi](EngineSettings& s) -> la::PartialSpec& { return s.patch.tone[ti].partial[pi]; };
    const auto sec = [](float v) { return seconds(c::env_time_seconds(v)); };

    // Source.
    b.choice(id + "wave", nm + "Waveform", {"Saw", "Square", "Sine"}, d.wave,
             [P](EngineSettings& s, float v) { P(s).waveform = static_cast<la::Waveform>(static_cast<int>(v)); });
    b.flt(id + "pw", nm + "Pulse Width", panel(), d.pw,
          [P](EngineSettings& s, float v) { P(s).duty = c::pulse_duty(v); },
          [](float v) { return String(c::pulse_duty(v) * 100.0f, 1) + " %"; });
    b.flt(id + "pwVelo", nm + "PW Velocity", bipolar(), 0.0f,
          [P](EngineSettings& s, float v) { P(s).duty_velo = v * 0.008f; });
    b.choice(id + "pwLfo", nm + "PW LFO", kLfoNames, 1,
             [P](EngineSettings& s, float v) { P(s).pw_lfo.lfo = static_cast<int>(v); });
    b.flt(id + "pwLfoDepth", nm + "PW LFO Depth", bipolar(), 0.0f,
          [P](EngineSettings& s, float v) { P(s).pw_lfo.depth = v * 0.008f; });
    b.choice(id + "sample", nm + "PCM Sample", samples, jmax(0, samples.indexOf(d.sample)),
             [P](EngineSettings& s, float v) { P(s).sample = static_cast<int>(v); });

    // Pitch.
    b.integer(id + "coarse", nm + "Coarse", -36, 36, 0,
              [P](EngineSettings& s, float v) { P(s).coarse = v; },
              [](int v) { return (v > 0 ? "+" : "") + String(v) + " st"; });
    b.flt(id + "fine", nm + "Fine", bipolar(), d.fine,
          [P](EngineSettings& s, float v) { P(s).fine_cents = v; }, nullptr, "ct");
    b.flt(id + "keyfollow", nm + "Pitch Keyfollow", Range(-1.0f, 2.0f, 0.01f), 1.0f,
          [P](EngineSettings& s, float v) { P(s).pitch_keyfollow = v; });
    b.boolean(id + "pitchEnv", nm + "Pitch Envelope", true,
              [P](EngineSettings& s, float v) { P(s).pitch_env = v > 0.5f; });
    b.boolean(id + "bender", nm + "Bender", true,
              [P](EngineSettings& s, float v) { P(s).bender = v > 0.5f; });
    b.choice(id + "pitchLfo", nm + "Pitch LFO", kLfoNames, 0,
             [P](EngineSettings& s, float v) { P(s).pitch_lfo.lfo = static_cast<int>(v); });
    b.flt(id + "pitchLfoDepth", nm + "Pitch LFO Depth", panel(), 0.0f,
          [P](EngineSettings& s, float v) { P(s).pitch_lfo.depth = c::pitch_mod_cents(v); },
          [](float v) { return String(c::pitch_mod_cents(v), 1) + " ct"; });

    // TVF.
    b.boolean(id + "tvfOn", nm + "TVF On", true, [P](EngineSettings& s, float v) { P(s).tvf.on = v > 0.5f; });
    b.flt(id + "cutoff", nm + "Cutoff", panel(), d.cutoff,
          [P](EngineSettings& s, float v) { P(s).tvf.cutoff_hz = c::cutoff_hz(v); },
          [](float v) { return hertz(c::cutoff_hz(v)); });
    b.flt(id + "reso", nm + "Resonance", panel(), d.reso,
          [P](EngineSettings& s, float v) { P(s).tvf.q = c::resonance_q(v); },
          [](float v) { return "Q " + String(c::resonance_q(v), 2); });
    b.flt(id + "tvfKf", nm + "Cutoff Keyfollow", Range(-1.0f, 2.0f, 0.01f), 0.5f,
          [P](EngineSettings& s, float v) { P(s).tvf.keyfollow = v; });
    b.flt(id + "tvfVelo", nm + "Cutoff Velocity", panel(), 25.0f,
          [P](EngineSettings& s, float v) { P(s).tvf.velo_octaves = v * 0.04f; },
          [](float v) { return String(v * 0.04f, 2) + " oct"; });
    b.flt(id + "envDepth", nm + "TVF Env Depth", bipolar(), d.env_depth,
          [P](EngineSettings& s, float v) { P(s).tvf.env_octaves = v * 0.16f; },
          [](float v) { return String(v * 0.16f, 2) + " oct"; });
    for (std::size_t k = 0; k < 5; ++k)
        b.flt(id + "tvfT" + String(static_cast<int>(k) + 1), nm + "TVF T" + String(static_cast<int>(k) + 1), panel(),
              d.tvf_t[k], [P, k](EngineSettings& s, float v) { P(s).tvf.env.time[k] = c::env_time_seconds(v); }, sec);
    const char* tvfLevels[5] = {"L1", "L2", "L3", "Sus", "End"};
    for (std::size_t k = 0; k < 5; ++k)
        b.flt(id + "tvf" + String(tvfLevels[k]), nm + "TVF " + String(tvfLevels[k]), panel(), d.tvf_l[k],
              [P, k](EngineSettings& s, float v) {
                  auto& e = P(s).tvf.env;
                  if (k < 3) e.level[k] = v * 0.01f;
                  else if (k == 3) e.sustain = v * 0.01f;
                  else e.end = v * 0.01f;
              });
    b.flt(id + "tvfTimeKf", nm + "TVF Time Keyfollow", panel(), 0.0f,
          [P](EngineSettings& s, float v) { P(s).tvf.env_time_kf = v * 0.01f; });
    b.choice(id + "bias", nm + "TVF Bias", {"Off", "Above", "Below"}, 0,
             [P](EngineSettings& s, float v) { P(s).tvf.bias = static_cast<la::BiasDirection>(static_cast<int>(v)); });
    b.integer(id + "biasPoint", nm + "TVF Bias Point", 0, 127, 60,
              [P](EngineSettings& s, float v) { P(s).tvf.bias_point = static_cast<int>(v); }, noteName);
    b.flt(id + "biasLevel", nm + "TVF Bias Level", bipolar(), 0.0f,
          [P](EngineSettings& s, float v) { P(s).tvf.bias_octaves_per_octave = v * 0.04f; },
          [](float v) { return String(v * 0.04f, 2) + " oct/oct"; });
    b.choice(id + "tvfLfo", nm + "TVF LFO", kLfoNames, 0,
             [P](EngineSettings& s, float v) { P(s).tvf.lfo.lfo = static_cast<int>(v); });
    b.flt(id + "tvfLfoDepth", nm + "TVF LFO Depth", panel(), 0.0f,
          [P](EngineSettings& s, float v) { P(s).tvf.lfo.depth = v * 0.04f; },
          [](float v) { return String(v * 0.04f, 2) + " oct"; });

    // TVA.
    b.flt(id + "level", nm + "Level", panel(), d.level,
          [P](EngineSettings& s, float v) { P(s).level = c::level_gain(v); },
          [](float v) { return v <= 0.0f ? String("-inf dB") : String(c::gain_to_db(c::level_gain(v)), 1) + " dB"; });
    b.flt(id + "velo", nm + "Velocity", bipolar(), d.velo,
          [P](EngineSettings& s, float v) { P(s).velo_sens = v / 50.0f; });
    for (std::size_t k = 0; k < 5; ++k)
        b.flt(id + "tvaT" + String(static_cast<int>(k) + 1), nm + "TVA T" + String(static_cast<int>(k) + 1), panel(),
              d.tva_t[k], [P, k](EngineSettings& s, float v) { P(s).tva.time[k] = c::env_time_seconds(v); }, sec);
    const char* tvaLevels[4] = {"L1", "L2", "L3", "Sus"};
    for (std::size_t k = 0; k < 4; ++k)
        b.flt(id + "tva" + String(tvaLevels[k]), nm + "TVA " + String(tvaLevels[k]), panel(), d.tva_l[k],
              [P, k](EngineSettings& s, float v) {
                  auto& e = P(s).tva;
                  if (k < 3) e.level[k] = v * 0.01f;
                  else e.sustain = v * 0.01f;
              });
    b.flt(id + "tvaTimeKf", nm + "TVA Time Keyfollow", panel(), 0.0f,
          [P](EngineSettings& s, float v) { P(s).tva_time_kf = v * 0.01f; });
    b.choice(id + "tvaLfo", nm + "TVA LFO", kLfoNames, 0,
             [P](EngineSettings& s, float v) { P(s).tva_lfo.lfo = static_cast<int>(v); });
    b.flt(id + "tvaLfoDepth", nm + "TVA LFO Depth", panel(), 0.0f,
          [P](EngineSettings& s, float v) { P(s).tva_lfo.depth = v * 0.24f; },
          [](float v) { return String(v * 0.24f, 1) + " dB"; });
}

void addTone(Builder& b, std::size_t ti, const StringArray& samples) {
    const String id = ti == la::kUpper ? "u_" : "l_";
    const String nm = ti == la::kUpper ? "Upper " : "Lower ";
    auto T = [ti](EngineSettings& s) -> la::ToneSpec& { return s.patch.tone[ti]; };
    const auto sec = [](float v) { return seconds(c::env_time_seconds(v)); };

    b.integer(id + "structure", nm + "Structure", 1, la::kNumStructures, 1,
              [T](EngineSettings& s, float v) { T(s).structure = static_cast<int>(v); },
              [](int v) {
                  static const char* const kNames[7] = {"1: S+S", "2: S*S", "3: P+S", "4: P*S",
                                                        "5: S*P", "6: P+P", "7: P*P"};
                  return String(kNames[jlimit(1, 7, v) - 1]);
              });
    b.choice(id + "ringMode", nm + "Ring Mode", {"Classic", "Continuous"}, 0,
             [T](EngineSettings& s, float v) { T(s).ring_override = v > 0.5f; });
    b.flt(id + "ringMix", nm + "Ring Mix", panel(), 50.0f,
          [T](EngineSettings& s, float v) { T(s).ring_mix = v * 0.01f; });
    b.flt(id + "balance", nm + "Partial Balance", panel(), 50.0f,
          [T](EngineSettings& s, float v) { T(s).balance = v * 0.01f; });
    b.flt(id + "level", nm + "Level", panel(), 100.0f,
          [T](EngineSettings& s, float v) { T(s).level = c::level_gain(v); });
    b.integer(id + "keyShift", nm + "Key Shift", -24, 24, 0,
              [T](EngineSettings& s, float v) { T(s).key_shift = v; });
    b.flt(id + "fine", nm + "Fine Tune", bipolar(), 0.0f,
          [T](EngineSettings& s, float v) { T(s).fine_cents = v; }, nullptr, "ct");
    b.boolean(id + "p1On", nm + "P1 On", true, [T](EngineSettings& s, float v) { T(s).partial_on[0] = v > 0.5f; });
    b.boolean(id + "p2On", nm + "P2 On", true, [T](EngineSettings& s, float v) { T(s).partial_on[1] = v > 0.5f; });

    const float lfoRate[3] = {72.0f, 45.0f, 30.0f};
    const float lfoDelay[3] = {45.0f, 0.0f, 0.0f};
    for (std::size_t k = 0; k < 3; ++k) {
        const String li = id + "lfo" + String(static_cast<int>(k) + 1);
        const String ln = nm + "LFO " + String(static_cast<int>(k) + 1) + " ";
        b.choice(li + "Wave", ln + "Wave", {"Triangle", "Saw", "Square", "Random"}, 0,
                 [T, k](EngineSettings& s, float v) { T(s).lfo[k].wave = static_cast<la::LfoWave>(static_cast<int>(v)); });
        b.flt(li + "Rate", ln + "Rate", panel(), lfoRate[k],
              [T, k](EngineSettings& s, float v) { T(s).lfo[k].rate_hz = c::lfo_rate_hz(v); },
              [](float v) { return hertz(c::lfo_rate_hz(v)); });
        b.flt(li + "Delay", ln + "Delay", panel(), lfoDelay[k],
              [T, k](EngineSettings& s, float v) {
                  T(s).lfo[k].delay_s = c::lfo_delay_seconds(v);
                  T(s).lfo[k].fade_s = c::lfo_delay_seconds(v);
              },
              [](float v) { return seconds(c::lfo_delay_seconds(v)); });
        b.choice(li + "Sync", ln + "Sync", {"Free", "Key"}, 1,
                 [T, k](EngineSettings& s, float v) { T(s).lfo[k].sync = static_cast<la::LfoSync>(static_cast<int>(v)); });
    }

    const auto semis = [](float v) { return String(c::pitch_env_semitones(v), 2) + " st"; };
    b.flt(id + "penvL0", nm + "Pitch Env L0", bipolar(), 0.0f,
          [T](EngineSettings& s, float v) { T(s).penv.l0 = c::pitch_env_semitones(v); }, semis);
    b.flt(id + "penvL1", nm + "Pitch Env L1", bipolar(), 0.0f,
          [T](EngineSettings& s, float v) { T(s).penv.l1 = c::pitch_env_semitones(v); }, semis);
    b.flt(id + "penvL2", nm + "Pitch Env L2", bipolar(), 0.0f,
          [T](EngineSettings& s, float v) { T(s).penv.l2 = c::pitch_env_semitones(v); }, semis);
    b.flt(id + "penvSus", nm + "Pitch Env Sustain", bipolar(), 0.0f,
          [T](EngineSettings& s, float v) { T(s).penv.sustain = c::pitch_env_semitones(v); }, semis);
    b.flt(id + "penvEnd", nm + "Pitch Env End", bipolar(), 0.0f,
          [T](EngineSettings& s, float v) { T(s).penv.end = c::pitch_env_semitones(v); }, semis);
    b.flt(id + "penvT1", nm + "Pitch Env T1", panel(), 20.0f,
          [T](EngineSettings& s, float v) { T(s).penv.t1 = c::env_time_seconds(v); }, sec);
    b.flt(id + "penvT2", nm + "Pitch Env T2", panel(), 30.0f,
          [T](EngineSettings& s, float v) { T(s).penv.t2 = c::env_time_seconds(v); }, sec);
    b.flt(id + "penvT3", nm + "Pitch Env T3", panel(), 30.0f,
          [T](EngineSettings& s, float v) { T(s).penv.t3 = c::env_time_seconds(v); }, sec);
    b.flt(id + "penvT4", nm + "Pitch Env T4", panel(), 30.0f,
          [T](EngineSettings& s, float v) { T(s).penv.t4 = c::env_time_seconds(v); }, sec);
    b.flt(id + "penvVelo", nm + "Pitch Env Velocity", panel(), 0.0f,
          [T](EngineSettings& s, float v) { T(s).penv_velo = v * 0.01f; });
    b.flt(id + "penvTimeKf", nm + "Pitch Env Time Keyfollow", panel(), 0.0f,
          [T](EngineSettings& s, float v) { T(s).penv_time_kf = v * 0.01f; });

    for (std::size_t pi = 0; pi < 2; ++pi) addPartial(b, ti, pi, ti == la::kUpper ? "u" : "l", samples);
}

void addPatch(Builder& b) {
    b.choice("keyMode", "Key Mode", {"Whole", "Dual", "Split"}, 0,
             [](EngineSettings& s, float v) { s.patch.key_mode = static_cast<la::KeyMode>(static_cast<int>(v)); });
    b.integer("splitPoint", "Split Point", 0, 127, 60,
              [](EngineSettings& s, float v) { s.patch.split_point = static_cast<int>(v); }, noteName);
    b.flt("toneBalance", "Tone Balance", panel(), 50.0f,
          [](EngineSettings& s, float v) { s.patch.tone_balance = v * 0.01f; });
    b.integer("bendRange", "Bend Range", 0, 24, 2,
              [](EngineSettings& s, float v) { s.patch.bend_range = v; });
    b.boolean("portamento", "Portamento", false,
              [](EngineSettings& s, float v) { s.patch.portamento = v > 0.5f; });
    b.flt("portaTime", "Portamento Time", panel(), 25.0f,
          [](EngineSettings& s, float v) { s.patch.porta_time_s = c::porta_time_seconds(v); },
          [](float v) { return seconds(c::porta_time_seconds(v)); });
    b.flt("wheelVibrato", "Wheel Vibrato", panel(), 30.0f,
          [](EngineSettings& s, float v) { s.patch.wheel_vibrato_cents = c::pitch_mod_cents(v); },
          [](float v) { return String(c::pitch_mod_cents(v), 1) + " ct"; });
    b.flt("atVibrato", "Aftertouch Vibrato", panel(), 0.0f,
          [](EngineSettings& s, float v) { s.patch.at_vibrato_cents = c::pitch_mod_cents(v); },
          [](float v) { return String(c::pitch_mod_cents(v), 1) + " ct"; });
    b.integer("polyphony", "Polyphony", 1, la::kMaxVoices, 16,
              [](EngineSettings& s, float v) { s.polyphony = static_cast<int>(v); });
    b.choice("oversampling", "Oversampling", {"Off", "2x"}, 1,
             [](EngineSettings& s, float v) { s.oversampling = v > 0.5f ? 2 : 1; });
    b.flt("master", "Master", Range(-60.0f, 12.0f, 0.1f), 0.0f,
          [](EngineSettings& s, float v) { s.master_db = v; }, nullptr, "dB");
}

void addEffects(Builder& b) {
    auto skew = [](float lo, float hi, float centre) {
        Range r(lo, hi);
        r.setSkewForCentre(centre);
        return r;
    };
    b.choice("chorusMode", "Chorus Mode", {"Off", "Chorus", "Ensemble", "Dimension", "Rotary"}, 1,
             [](EngineSettings& s, float v) { s.fx.chorus.mode = static_cast<la::ChorusMode>(static_cast<int>(v)); });
    b.choice("rotarySpeed", "Rotary Speed", {"Slow", "Fast", "Wheel"}, 2,
             [](EngineSettings& s, float v) {
                 s.fx.chorus.rotary_speed = static_cast<la::RotarySpeed>(static_cast<int>(v));
             });
    b.flt("chorusRate", "Chorus Rate", skew(0.05f, 8.0f, 0.8f), 0.6f,
          [](EngineSettings& s, float v) { s.fx.chorus.rate_hz = v; }, [](float v) { return num(v, 2) + " Hz"; });
    b.flt("chorusDepth", "Chorus Depth", Range(0.0f, 8.0f), 2.5f,
          [](EngineSettings& s, float v) { s.fx.chorus.depth_ms = v; }, [](float v) { return num(v, 1) + " ms"; });
    b.flt("chorusMix", "Chorus Mix", Range(0.0f, 1.0f), 0.4f,
          [](EngineSettings& s, float v) { s.fx.chorus.mix = v; }, percent);

    auto band = [&](const char* id, const char* name, float lo, float hi, float centre, float def,
                    la::EqBand la::EqSpec::*member, float q) {
        b.flt(String(id) + "Gain", String(name) + " Gain", Range(-15.0f, 15.0f, 0.1f), 0.0f,
              [member](EngineSettings& s, float v) { (s.fx.eq.*member).gain_db = v; }, nullptr, "dB");
        b.flt(String(id) + "Freq", String(name) + " Freq", skew(lo, hi, centre), def,
              [member, q](EngineSettings& s, float v) {
                  (s.fx.eq.*member).freq = v;
                  (s.fx.eq.*member).q = q;
                  s.fx.eq.on = true;
              },
              [](float v) { return hertz(v); });
    };
    band("eqLow", "EQ Low", 30.0f, 600.0f, 120.0f, 120.0f, &la::EqSpec::low, 0.707f);
    band("eqMid1", "EQ Mid 1", 150.0f, 5000.0f, 700.0f, 600.0f, &la::EqSpec::mid1, 1.0f);
    band("eqMid2", "EQ Mid 2", 800.0f, 12000.0f, 3000.0f, 3000.0f, &la::EqSpec::mid2, 1.0f);
    band("eqHigh", "EQ High", 2000.0f, 16000.0f, 7000.0f, 8000.0f, &la::EqSpec::high, 0.707f);

    b.flt("reverbMix", "Reverb Mix", Range(0.0f, 1.0f), 0.12f,
          [](EngineSettings& s, float v) { s.fx.reverb.mix = v; }, percent);
    b.flt("reverbDecay", "Reverb Decay", skew(0.2f, 20.0f, 2.5f), 2.2f,
          [](EngineSettings& s, float v) { s.fx.reverb.decay_s = v; }, [](float v) { return num(v, 2) + " s"; });
    b.flt("reverbSize", "Reverb Size", Range(0.0f, 1.0f), 0.7f,
          [](EngineSettings& s, float v) { s.fx.reverb.size = v; }, percent);
    b.flt("reverbDamping", "Reverb Damping", skew(1000.0f, 24000.0f, 6000.0f), 5500.0f,
          [](EngineSettings& s, float v) { s.fx.reverb.damping_hz = v; }, [](float v) { return hertz(v); });
    b.flt("reverbPredelay", "Reverb Predelay", Range(0.0f, 200.0f, 0.1f), 15.0f,
          [](EngineSettings& s, float v) { s.fx.reverb.predelay_ms = v; }, nullptr, "ms");
    b.flt("reverbWidth", "Reverb Width", Range(0.0f, 1.0f), 1.0f,
          [](EngineSettings& s, float v) { s.fx.reverb.width = v; }, percent);

    b.boolean("lofiOn", "80s DAC", false, [](EngineSettings& s, float v) { s.fx.lofi.on = v > 0.5f; });
    b.flt("lofiBits", "DAC Bits", Range(4.0f, 24.0f, 0.1f), 12.0f,
          [](EngineSettings& s, float v) { s.fx.lofi.bits = v; }, [](float v) { return num(v, 1) + " bit"; });
    b.flt("lofiRate", "DAC Rate", skew(2000.0f, 48000.0f, 16000.0f), 32000.0f,
          [](EngineSettings& s, float v) { s.fx.lofi.rate_hz = v; }, [](float v) { return hertz(v); });
    b.flt("lofiTone", "DAC Tone", skew(1000.0f, 20000.0f, 8000.0f), 12000.0f,
          [](EngineSettings& s, float v) { s.fx.lofi.tone_hz = v; }, [](float v) { return hertz(v); });
    b.flt("lofiMix", "DAC Mix", Range(0.0f, 1.0f), 1.0f,
          [](EngineSettings& s, float v) { s.fx.lofi.mix = v; }, percent);

    // Echo, new in 0.5.0: appended, so existing automation keeps its indices.
    b.since(2);
    b.boolean("delayOn", "Delay", false, [](EngineSettings& s, float v) { s.fx.echo.on = v > 0.5f; });
    b.choice("delaySync", "Delay Sync", {"Free", "1/4", "1/8", "1/8 dotted", "1/16", "1/4 triplet"}, 0,
             [](EngineSettings& s, float v) {
                 constexpr float beats[] = {0.0f, 1.0f, 0.5f, 0.75f, 0.25f, 2.0f / 3.0f};
                 s.fx.echo.sync_beats = beats[juce::jlimit(0, 5, static_cast<int>(v))];
             });
    b.flt("delayTime", "Delay Time", skew(10.0f, 2000.0f, 350.0f), 375.0f,
          [](EngineSettings& s, float v) { s.fx.echo.time_ms = v; }, nullptr, "ms");
    b.flt("delayFeedback", "Delay Feedback", Range(0.0f, 0.95f), 0.35f,
          [](EngineSettings& s, float v) { s.fx.echo.feedback = v; }, percent);
    b.flt("delayDamping", "Delay Damping", skew(500.0f, 20000.0f, 5000.0f), 6000.0f,
          [](EngineSettings& s, float v) { s.fx.echo.damping_hz = v; }, [](float v) { return hertz(v); });
    b.flt("delayMix", "Delay Mix", Range(0.0f, 1.0f), 0.25f,
          [](EngineSettings& s, float v) { s.fx.echo.mix = v; }, percent);
    b.boolean("delayPingPong", "Delay Ping-Pong", false,
              [](EngineSettings& s, float v) { s.fx.echo.ping_pong = v > 0.5f; });

    // The preset's own level, also new in 0.5.0. The factory bank is levelled
    // with it, so Master stays the player's output control. Projects from
    // before keep their Master value and this default: they sound the same.
    b.flt("patchLevel", "Patch Level", Range(-24.0f, 24.0f, 0.1f), 0.0f,
          [](EngineSettings& s, float v) { s.patch_level_db = v; }, nullptr, "dB");
    // A lookahead limiter at -1 dBFS after Master, so even the hardest playing
    // never clips; below the ceiling it changes nothing. Also new in 0.5.0.
    b.boolean("limiterOn", "Safety Limiter", true, [](EngineSettings& s, float v) { s.limiter_on = v > 0.5f; });

    // The player's settings for playing in a band (see isPlayerSetting):
    // presets and program changes leave them alone. Also new in 0.5.0.
    b.integer("transpose", "Transpose", -12, 12, 0, [](EngineSettings& s, float v) { s.transpose = static_cast<int>(v); },
              [](int v) { return (v > 0 ? "+" : "") + String(v) + " st"; });
    b.flt("tune", "Tune", Range(-100.0f, 100.0f, 0.1f), 0.0f, [](EngineSettings& s, float v) { s.tune_cents = v; },
          [](float v) { return std::abs(v) < 0.05f ? String("0.0 ct") : (v > 0.0f ? "+" : "") + num(v, 1) + " ct"; });

    // New in 0.7.0, both off by default: older projects and presets sound the same.
    b.since(3);
    b.choice("reverbCharacter", "Reverb Character", {"Modern", "Vintage"}, 0,
             [](EngineSettings& s, float v) { s.fx.reverb.vintage = v > 0.5f; });
    b.flt("warmth", "Warmth", Range(0.0f, 1.0f), 0.0f, [](EngineSettings& s, float v) { s.patch.warmth = v; }, percent);
}

}  // namespace

ParameterSet buildParameters(const StringArray& sampleNames) {
    ParameterSet set;
    Builder b(set);
    const StringArray samples = sampleNames.isEmpty() ? StringArray{"(no samples)"} : sampleNames;
    addPatch(b);
    addTone(b, la::kUpper, samples);
    addTone(b, la::kLower, samples);
    addEffects(b);
    return set;
}

void ParameterReader::bind(AudioProcessorValueTreeState& apvts,
                           const std::vector<std::pair<String, Apply>>& applies) {
    values_.clear();
    applies_.clear();
    for (const auto& [id, apply] : applies) {
        auto* v = apvts.getRawParameterValue(id);
        jassert(v != nullptr);
        if (v == nullptr) continue;
        values_.push_back(v);
        applies_.push_back(&apply);
    }
    last_.assign(values_.size(), std::numeric_limits<float>::quiet_NaN());
    dirty_ = true;
}

bool ParameterReader::poll() noexcept {
    bool changed = dirty_;
    for (std::size_t i = 0; i < values_.size(); ++i) {
        const float v = values_[i]->load(std::memory_order_relaxed);
        if (!exactlyEqual(v, last_[i])) {
            last_[i] = v;
            changed = true;
        }
    }
    dirty_ = false;
    return changed;
}

EngineSettings ParameterReader::read() const {
    EngineSettings s;
    for (std::size_t i = 0; i < applies_.size(); ++i) (*applies_[i])(s, last_[i]);
    return s;
}

}  // namespace dd500

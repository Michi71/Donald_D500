// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Undo / redo and the A/B comparison. A step is what the player did: a control
// moved in the editor (a parameter gesture) or a preset loaded. Host automation
// and learned controllers make no steps, and since a step holds only the
// parameters it changed, undoing one leaves theirs alone.
// A and B are two sounds with a history each. Nothing of this is saved.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <functional>
#include <vector>

namespace dd500 {

// Which preset a sound came from, for the LCD.
struct SoundSource {
    int program = 0;
    juce::File userPreset;   // none: the factory program
    bool operator==(const SoundSource& o) const { return program == o.program && userPreset == o.userPreset; }
};

struct Sound {
    std::vector<float> values;   // normalised, by parameter index
    SoundSource source;
};

class EditHistory final : private juce::AudioProcessorParameter::Listener {
public:
    EditHistory(juce::AudioProcessor& proc, std::function<SoundSource()> getSource,
                std::function<void(const SoundSource&)> setSource);
    ~EditHistory() override;

    // Around a preset load, on any thread: before = current(), load, loaded(before).
    Sound current() const;
    void loaded(const Sound& before);

    // Message thread.
    bool canUndo() const;
    bool canRedo() const;
    void undo() { move(-1); }
    void redo() { move(+1); }
    int slot() const;            // 0: A, 1: B
    void selectSlot(int slot);   // B starts as a copy of A
    void copyToOther();          // a step in the other slot's history
    void clear();                // another session

private:
    struct Change {
        int index;
        float before, after;
    };
    struct Step {
        std::vector<Change> changes;
        SoundSource before, after;
        bool load = false;
        juce::uint32 time = 0;
    };
    struct Slot {
        Sound sound;   // while the other slot is playing
        std::vector<Step> steps;
        std::size_t position = 0;   // steps before it are done, the others undone
        bool used = false;
    };
    void parameterValueChanged(int, float) override {}
    void parameterGestureChanged(int index, bool starting) override;
    std::vector<Change> difference(const std::vector<float>& from, const std::vector<float>& to) const;
    static void push(Slot& slot, Step step);
    void move(int direction);
    void set(int index, float value);

    const juce::Array<juce::AudioProcessorParameter*>& params_;
    std::function<SoundSource()> getSource_;
    std::function<void(const SoundSource&)> setSource_;
    juce::CriticalSection lock_;   // never held while a parameter is set: hosts may load programs off the message thread
    std::array<Slot, 2> slots_;
    int slot_ = 0;
    int open_ = 0;                // gestures under way (the joystick makes two)
    std::vector<Change> moved_;   // by them
};

}  // namespace dd500

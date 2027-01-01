// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include "EditHistory.h"

#include "PresetManager.h"

#include <algorithm>

namespace dd500 {

using namespace juce;

namespace {
constexpr std::size_t kMaxSteps = 100;
constexpr uint32 kMergeMs = 600;   // the clicks of a mouse wheel are one step
}  // namespace

EditHistory::EditHistory(AudioProcessor& proc, std::function<SoundSource()> getSource,
                         std::function<void(const SoundSource&)> setSource)
    : params_(proc.getParameters()), getSource_(std::move(getSource)), setSource_(std::move(setSource)) {
    slots_[0].used = true;
    for (auto* p : params_) p->addListener(this);
}

EditHistory::~EditHistory() {
    for (auto* p : params_) p->removeListener(this);
}

Sound EditHistory::current() const {
    Sound s;
    s.values.reserve(static_cast<std::size_t>(params_.size()));
    for (const auto* p : params_) s.values.push_back(p->getValue());
    s.source = getSource_();
    return s;
}

// The player's settings (transpose, tune) belong to neither a preset nor A or B.
std::vector<EditHistory::Change> EditHistory::difference(const std::vector<float>& from,
                                                         const std::vector<float>& to) const {
    std::vector<Change> changes;
    for (int i = 0; i < params_.size(); ++i) {
        const auto n = static_cast<std::size_t>(i);
        const auto* p = dynamic_cast<AudioProcessorParameterWithID*>(params_[i]);
        if (!exactlyEqual(from[n], to[n]) && !(p != nullptr && isPlayerSetting(p->getParameterID())))
            changes.push_back({i, from[n], to[n]});
    }
    return changes;
}

void EditHistory::push(Slot& slot, Step step) {
    step.time = Time::getMillisecondCounter();
    slot.steps.resize(slot.position);   // a new step ends what could be redone
    if (!step.load && step.changes.size() == 1 && !slot.steps.empty()) {
        auto& last = slot.steps.back();
        if (!last.load && last.changes.size() == 1 && last.changes[0].index == step.changes[0].index
            && step.time - last.time < kMergeMs) {
            last.changes[0].after = step.changes[0].after;
            last.time = step.time;
            return;
        }
    }
    if (slot.steps.size() == kMaxSteps) slot.steps.erase(slot.steps.begin());
    slot.steps.push_back(std::move(step));
    slot.position = slot.steps.size();
}

void EditHistory::loaded(const Sound& before) {
    const auto after = current();
    Step step{difference(before.values, after.values), before.source, after.source, true};
    if (step.changes.empty() && before.source == after.source) return;
    const ScopedLock lock(lock_);
    push(slots_[static_cast<std::size_t>(slot_)], std::move(step));
}

void EditHistory::parameterGestureChanged(int index, bool starting) {
    const float value = params_[index]->getValue();
    const ScopedLock lock(lock_);
    const auto it = std::find_if(moved_.begin(), moved_.end(), [index](const Change& c) { return c.index == index; });
    if (starting) {
        ++open_;
        if (it == moved_.end()) moved_.push_back({index, value, value});
        return;
    }
    if (it != moved_.end()) it->after = value;
    open_ = jmax(0, open_ - 1);
    if (open_ > 0) return;
    Step step;
    for (const auto& c : moved_)
        if (!exactlyEqual(c.before, c.after)) step.changes.push_back(c);
    moved_.clear();
    if (!step.changes.empty()) push(slots_[static_cast<std::size_t>(slot_)], std::move(step));
}

bool EditHistory::canUndo() const {
    const ScopedLock lock(lock_);
    return slots_[static_cast<std::size_t>(slot_)].position > 0;
}

bool EditHistory::canRedo() const {
    const ScopedLock lock(lock_);
    const auto& s = slots_[static_cast<std::size_t>(slot_)];
    return s.position < s.steps.size();
}

void EditHistory::set(int index, float value) {
    auto* p = params_[index];
    if (!exactlyEqual(p->getValue(), value)) p->setValueNotifyingHost(value);
}

void EditHistory::move(int direction) {
    Step step;
    {
        const ScopedLock lock(lock_);
        auto& s = slots_[static_cast<std::size_t>(slot_)];
        if (direction < 0 ? s.position == 0 : s.position == s.steps.size()) return;
        if (direction < 0) step = s.steps[--s.position];
        else step = s.steps[s.position++];
        if (!s.steps.empty()) s.steps.back().time = 0;   // what comes next is a step of its own
    }
    for (const auto& c : step.changes) set(c.index, direction < 0 ? c.before : c.after);
    if (step.load) setSource_(direction < 0 ? step.before : step.after);
}

int EditHistory::slot() const {
    const ScopedLock lock(lock_);
    return slot_;
}

void EditHistory::selectSlot(int slot) {
    const auto now = current();
    Sound target;
    {
        const ScopedLock lock(lock_);
        if (slot == slot_ || slot < 0 || slot > 1) return;
        slots_[static_cast<std::size_t>(slot_)].sound = now;
        slot_ = slot;
        auto& s = slots_[static_cast<std::size_t>(slot)];
        if (!s.used) s.sound = now;
        s.used = true;
        target = s.sound;
    }
    for (const auto& c : difference(now.values, target.values)) set(c.index, c.after);
    if (!(now.source == target.source)) setSource_(target.source);
}

void EditHistory::copyToOther() {
    const auto now = current();
    const ScopedLock lock(lock_);
    auto& other = slots_[static_cast<std::size_t>(1 - slot_)];
    if (other.used) {
        Step step{difference(other.sound.values, now.values), other.sound.source, now.source, true};
        if (!step.changes.empty() || !(step.before == step.after)) push(other, std::move(step));
    }
    other.sound = now;
    other.used = true;
}

void EditHistory::clear() {
    const ScopedLock lock(lock_);
    slots_ = {};
    slots_[0].used = true;
    slot_ = 0;
}

}  // namespace dd500

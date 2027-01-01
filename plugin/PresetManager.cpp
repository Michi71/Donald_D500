// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include "PresetManager.h"

#include <PresetData.h>

#include <algorithm>
#include <limits>

namespace dd500 {

using namespace juce;

bool isPlayerSetting(const String& id) { return id == "transpose" || id == "tune"; }

var capturePreset(AudioProcessorValueTreeState& apvts, const String& name, const String& category,
                  bool withPlayerSettings) {
    auto params = std::make_unique<DynamicObject>();
    for (auto* base : apvts.processor.getParameters()) {
        auto* p = dynamic_cast<RangedAudioParameter*>(base);
        if (p == nullptr || (!withPlayerSettings && isPlayerSetting(p->getParameterID()))) continue;
        const Identifier id(p->getParameterID());
        if (auto* choice = dynamic_cast<AudioParameterChoice*>(p))
            params->setProperty(id, choice->getCurrentChoiceName());
        else if (auto* flag = dynamic_cast<AudioParameterBool*>(p))
            params->setProperty(id, flag->get());
        else
            params->setProperty(id, p->convertFrom0to1(p->getValue()));
    }
    auto root = std::make_unique<DynamicObject>();
    root->setProperty("format", kPresetFormat);
    root->setProperty("version", kPresetVersion);
    root->setProperty("name", name);
    root->setProperty("category", category);
    root->setProperty("params", var(params.release()));
    return var(root.release());
}

bool applyPreset(AudioProcessorValueTreeState& apvts, const var& json, StringArray* problems,
                 bool withPlayerSettings) {
    if (json["format"].toString() != kPresetFormat || static_cast<int>(json["version"]) > kPresetVersion) {
        if (problems != nullptr) problems->add("not a Donald D500 preset (or a newer version)");
        return false;
    }
    for (auto* base : apvts.processor.getParameters())
        if (auto* p = dynamic_cast<RangedAudioParameter*>(base);
            p != nullptr && (withPlayerSettings || !isPlayerSetting(p->getParameterID())))
            p->setValueNotifyingHost(p->getDefaultValue());

    const auto* params = json["params"].getDynamicObject();
    if (params == nullptr) return true;
    for (const auto& prop : params->getProperties()) {
        const String id = prop.name.toString();
        if (!withPlayerSettings && isPlayerSetting(id)) continue;   // a preset never changes them
        auto* p = apvts.getParameter(id);
        if (p == nullptr) {
            if (problems != nullptr) problems->add(id + ": unknown parameter");
            continue;
        }
        const var& v = prop.value;
        if (auto* choice = dynamic_cast<AudioParameterChoice*>(p); choice != nullptr && v.isString()) {
            const int index = choice->choices.indexOf(v.toString());
            if (index < 0) {
                if (problems != nullptr) problems->add(id + ": no choice '" + v.toString() + "'");
                continue;
            }
            p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(index)));
        } else if (v.isBool()) {
            p->setValueNotifyingHost(static_cast<bool>(v) ? 1.0f : 0.0f);
        } else if (v.isDouble() || v.isInt() || v.isInt64()) {
            p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(static_cast<double>(v))));
        } else if (problems != nullptr) {
            problems->add(id + ": unsupported value");
        }
    }
    return true;
}

std::vector<Preset> factoryPresets() {
    std::vector<Preset> list;
    for (int i = 0; i < PresetData::namedResourceListSize; ++i) {
        int size = 0;
        const char* data = PresetData::getNamedResource(PresetData::namedResourceList[i], size);
        const var json = JSON::parse(String::fromUTF8(data, size));
        if (json["format"].toString() != kPresetFormat) continue;
        const var program = json["program"];
        list.push_back({json["name"].toString(), json["category"].toString(), json,
                        program.isVoid() ? std::numeric_limits<int>::max() : static_cast<int>(program)});
    }
    // Program numbers are fixed so songs keep selecting the same sound; the
    // generator gives every factory preset one, contiguous from 0 (Init).
    std::sort(list.begin(), list.end(), [](const Preset& a, const Preset& b) {
        if (a.program != b.program) return a.program < b.program;
        return a.name < b.name;
    });
    for (std::size_t i = 0; i < list.size(); ++i) {
        jassert(list[i].program == static_cast<int>(i));   // programs.json: contiguous, no gaps
        list[i].program = static_cast<int>(i);
    }
    return list;
}

File userPresetFolder() {
    return File::getSpecialLocation(File::userMusicDirectory).getChildFile("Donald D500").getChildFile("Presets");
}

bool savePresetFile(const File& file, const var& json) {
    if (!file.getParentDirectory().createDirectory()) return false;
    return file.replaceWithText(JSON::toString(json, false) + "\n");
}

var loadPresetFile(const File& file) {
    return file.existsAsFile() ? JSON::parse(file.loadFileAsString()) : var();
}

String favoriteKey(int factoryProgram, const File& userFile) {
    return factoryProgram >= 0 ? "factory " + String(factoryProgram) : "user " + userFile.getFileNameWithoutExtension();
}

StringArray loadFavorites(const File& folder) {
    StringArray keys;
    keys.addLines(folder.getChildFile("Favorites.txt").loadFileAsString());
    keys.removeEmptyStrings();
    return keys;
}

bool setFavorite(const File& folder, const String& key, bool on) {
    const auto file = folder.getChildFile("Favorites.txt");
    if (file.exists() && !file.hasReadAccess()) return false;   // never replace a list that could not be read
    auto keys = loadFavorites(folder);   // read again: another instance may have changed it
    if (on) keys.addIfNotAlreadyThere(key);
    else keys.removeString(key);
    return folder.createDirectory() && file.replaceWithText(keys.joinIntoString("\n") + "\n");
}

}  // namespace dd500

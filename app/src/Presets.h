// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <pianoforge/instrument.hpp>

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

#include <utility>
#include <vector>

namespace pf::app {

/// A sound preset that comes with PianoForge (pianoforge/instrument.hpp), its values as the settings hold them.
struct FactoryPreset {
    const char* name;
    const char* description;
    std::vector<std::pair<const char*, juce::var>> values;
};

/// The settings a factory preset governs.
inline const juce::StringArray& soundPresetKeys()
{
    static const juce::StringArray keys { "modalBody", "modalResidual", "modalSympathetic", "modalHeldKeys", "modalPedalCatch",
                                          "modalReleaseNoise", "sympatheticDb", "unisonSpread", "restrikeAbsorption",
                                          "voicingBassDb", "voicingMiddleDb", "voicingTrebleDb", "voicingVelocity", "voicingCorner",
                                          "dynamicRange", "sustainLength", "damperRate", "attackSoftDb", "attackSoftMs", "lidOpen",
                                          "toneBassDb", "tonePresenceDb", "toneAirDb", "convolutionOn", "convolutionWetDb", "convolutionDryDb",
                                          "roomModel", "roomOn", "roomPreset", "roomPresetName", "roomPosition", "roomKeepLoudness",
                                          "roomLevel", "roomSize", "roomDecay", "roomBrightness", "roomWidth", "roomDistance" };
    return keys;
}

inline const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = [] {
        std::vector<FactoryPreset> list;
        for (const auto& p : instrumentPresets()) {
            FactoryPreset f { p.name, p.description, {} };
            for (const auto& [key, value] : p.values) { // the choices are whole numbers in the settings, the levels are not
                const juce::String k(key);
                const bool choice = k == "roomModel" || k == "roomPreset" || k == "roomPosition";
                f.values.emplace_back(key, choice ? juce::var((int) value) : juce::var(value));
            }
            list.push_back(std::move(f));
        }
        return list;
    }();
    return presets;
}

/// Writes a factory preset into the settings: what it names, and every other sound setting removed (its default).
inline void writeFactoryPreset(juce::PropertiesFile& settings, const FactoryPreset& preset)
{
    for (const auto& key : soundPresetKeys())
        settings.removeValue(key);
    for (const auto& [key, value] : preset.values)
        settings.setValue(key, value);
}

/// The values of `keys` as the settings hold them (a preset's snapshot, JSON).
inline juce::String presetSnapshot(juce::PropertiesFile& settings, const juce::StringArray& keys)
{
    auto* values = new juce::DynamicObject();
    for (const auto& key : keys)
        values->setProperty(key, settings.getValue(key));
    return juce::JSON::toString(juce::var(values), true);
}

/// Whether the settings have moved away from a snapshot (a value of it changed).
inline bool movedFrom(juce::PropertiesFile& settings, const juce::String& snapshot)
{
    const auto parsed = juce::JSON::parse(snapshot);
    if (auto* object = parsed.getDynamicObject())
        for (const auto& p : object->getProperties())
            if (settings.getValue(p.name.toString()) != p.value.toString())
                return true;
    return false;
}

} // namespace pf::app

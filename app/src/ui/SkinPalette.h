// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "../Stage.h"
#include "Palette.h"

#include <pianoforge/skin_tints.hpp>

#include <cmath>
#include <functional>
#include <memory>
#include <vector>

namespace pf::app {

/// A skin as the 3D piano shows it under its lamp, for the screen.
inline juce::Colour skinSeen(double depth, double undertone)
{
    const auto shown = [](float v) {
        v = juce::jlimit(0.0f, 1.0f, v * 1.35f); // (measured on its pictures: a hand's back, lit, against the colour asked for)
        return v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
    };
    const pf::SkinColour c = pf::skinColour((float) depth, (float) undertone);
    return juce::Colour::fromFloatRGBA(shown(c.r), shown(c.g), shown(c.b), 1.0f);
}

/// The hands' skin, by its colour and its name.
class SkinButton final : public PaletteButton {
public:
    explicit SkinButton(Stage& s)
        : PaletteButton("Skin",
                        [&s](juce::Graphics& g, juce::Rectangle<float> area) {
                            g.setColour(skinSeen(s.get(Stage::Setting::skin), s.get(Stage::Setting::undertone)));
                            g.fillRect(area);
                        },
                        [&s]() -> juce::String {
                            const auto* tint = pf::skinTintOf((float) s.get(Stage::Setting::skin), (float) s.get(Stage::Setting::undertone));
                            return tint != nullptr ? tint->name : "your own";
                        }) {}
};

/// What it opens: the tints that have a name, then two dials to go from one to another.
class SkinPalette final : public juce::Component {
public:
    SkinPalette(Stage& s, std::function<void()> onChange)
        : stage(s), changed(std::move(onChange)), depth(0.0, 100.0, [this](double v) { return skinSeen(v, stage.get(Stage::Setting::undertone)); }),
          undertone(-100.0, 100.0, [this](double v) { return skinSeen(stage.get(Stage::Setting::skin), v); })
    {
        for (const auto& t : pf::kSkinTints) {
            tints.push_back(std::make_unique<PaletteChoice>(
                t.name,
                [&t](juce::Graphics& g, juce::Rectangle<float> area) {
                    g.setColour(skinSeen(t.depth, t.undertone));
                    g.fillRect(area);
                },
                [this, &t] { return pf::skinTintOf((float) stage.get(Stage::Setting::skin), (float) stage.get(Stage::Setting::undertone)) == &t; },
                [this, &t] {
                    depth.setValue(t.depth, juce::sendNotificationSync);
                    undertone.setValue(t.undertone, juce::sendNotificationSync);
                }));
            addAndMakeVisible(*tints.back());
        }
        const auto dial = [this](PaletteDial& d, Stage::Setting setting) {
            d.setValue(stage.get(setting), juce::dontSendNotification);
            d.onValueChange = [this, &d, setting] {
                stage.set(setting, d.getValue());
                for (auto& t : tints)
                    t->refresh();
                repaint();
                if (changed)
                    changed();
            };
        };
        dial(depth, Stage::Setting::skin);
        dial(undertone, Stage::Setting::undertone);
        depth.setTooltip("From the fairest to the darkest");
        undertone.setTooltip("What it leans to: rose to the left, golden, then olive to the right");
        for (auto* label : { &depthLabel, &undertoneLabel })
            label->setFont(theme::font(13.0f));
        for (juce::Component* c : std::initializer_list<juce::Component*> { &depthLabel, &depth, &undertoneLabel, &undertone })
            addAndMakeVisible(c);
        setSize(kAcross * kCell + 16, ((int) tints.size() + kAcross - 1) / kAcross * kTall + 16 + 2 * 28);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(8);
        for (std::size_t i = 0; i < tints.size(); ++i)
            tints[i]->setBounds(b.getX() + (int) i % kAcross * kCell, b.getY() + (int) i / kAcross * kTall, kCell, kTall);
        const auto row = [&b](juce::Label& label, juce::Component& dial) {
            auto r = b.removeFromBottom(28);
            label.setBounds(r.removeFromLeft(80));
            dial.setBounds(r);
        };
        row(undertoneLabel, undertone);
        row(depthLabel, depth);
    }

private:
    static constexpr int kAcross = 4, kCell = 88, kTall = 60;

    Stage& stage;
    std::function<void()> changed;
    std::vector<std::unique_ptr<PaletteChoice>> tints;
    juce::Label depthLabel { {}, "Depth" }, undertoneLabel { {}, "Undertone" };
    PaletteDial depth, undertone;
};

} // namespace pf::app

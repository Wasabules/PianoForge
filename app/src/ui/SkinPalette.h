// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "../Stage.h"
#include "Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <pianoforge/skin_tints.hpp>

#include <cmath>
#include <functional>
#include <iterator>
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

/// The button in the 3D piano's bar: the hands' skin, by its colour and its name.
class SkinButton final : public juce::Button {
public:
    explicit SkinButton(Stage& s) : juce::Button("Skin"), stage(s) {}

    void paintButton(juce::Graphics& g, bool over, bool down) override
    {
        const auto area = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(theme::panel.brighter(down ? 0.25f : over ? 0.15f : 0.05f));
        g.fillRoundedRectangle(area, 4.0f);
        g.setColour(theme::panelEdge);
        g.drawRoundedRectangle(area, 4.0f, 1.0f);
        const double depth = stage.get(Stage::Setting::skin), undertone = stage.get(Stage::Setting::undertone);
        auto inner = getLocalBounds().reduced(6, 3);
        const auto disc = inner.removeFromLeft(inner.getHeight()).toFloat();
        const float alpha = isEnabled() ? 1.0f : 0.4f;
        g.setColour(skinSeen(depth, undertone).withMultipliedAlpha(alpha));
        g.fillEllipse(disc);
        inner.removeFromLeft(6);
        const auto arrow = inner.removeFromRight(16).toFloat().withSizeKeepingCentre(10.0f, 5.0f); // as the lists beside it have
        juce::Path p;
        p.startNewSubPath(arrow.getTopLeft());
        p.lineTo(arrow.getCentreX(), arrow.getBottom());
        p.lineTo(arrow.getTopRight());
        g.setColour(theme::text.withMultipliedAlpha(alpha * 0.9f));
        g.strokePath(p, juce::PathStrokeType(2.0f));
        const auto* tint = pf::skinTintOf((float) depth, (float) undertone);
        g.setColour(theme::text.withMultipliedAlpha(alpha));
        g.setFont(theme::font(14.0f));
        g.drawFittedText(tint != nullptr ? tint->name : "your own", inner, juce::Justification::centredLeft, 1);
    }

private:
    Stage& stage;
};

/// What it opens: the tints that have a name, then two dials to go from one to another, each on the colours it leads to.
class SkinPalette final : public juce::Component {
public:
    SkinPalette(Stage& s, std::function<void()> onChange)
        : stage(s), changed(std::move(onChange)), depth(*this, Stage::Setting::skin, 0.0, 100.0), undertone(*this, Stage::Setting::undertone, -100.0, 100.0)
    {
        for (const auto& t : pf::kSkinTints) {
            tints.push_back(std::make_unique<Swatch>(*this, t));
            addAndMakeVisible(*tints.back());
        }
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

    class Swatch final : public juce::Button {
    public:
        Swatch(SkinPalette& p, const pf::SkinTint& t) : juce::Button(t.name), palette(p), tint(t)
        {
            onClick = [this] { palette.choose(tint.depth, tint.undertone); };
        }
        void paintButton(juce::Graphics& g, bool over, bool) override
        {
            auto area = getLocalBounds().reduced(4, 3);
            const auto name = area.removeFromBottom(17);
            const bool on = pf::skinTintOf((float) palette.stage.get(Stage::Setting::skin), (float) palette.stage.get(Stage::Setting::undertone)) == &tint;
            g.setColour(skinSeen(tint.depth, tint.undertone));
            g.fillRoundedRectangle(area.toFloat().reduced(2.0f), 6.0f);
            if (on || over) {
                g.setColour(on ? theme::accent : theme::dim);
                g.drawRoundedRectangle(area.toFloat().reduced(0.75f), 7.0f, on ? 2.0f : 1.0f);
            }
            g.setColour(on ? theme::text : theme::dim);
            g.setFont(theme::font(13.0f));
            g.drawText(tint.name, name, juce::Justification::centred);
        }

    private:
        SkinPalette& palette;
        const pf::SkinTint& tint;
    };

    class Dial final : public juce::Slider {
    public:
        Dial(SkinPalette& p, Stage::Setting s, double low, double high)
            : juce::Slider(juce::Slider::LinearHorizontal, juce::Slider::NoTextBox), palette(p), setting(s)
        {
            setRange(low, high, 1.0);
            setValue(palette.stage.get(setting), juce::dontSendNotification);
            onValueChange = [this] {
                palette.stage.set(setting, getValue());
                palette.show();
            };
        }
        void paint(juce::Graphics& g) override
        {
            const float left = getPositionOfValue(getMinimum()), right = getPositionOfValue(getMaximum()), y = (float) getHeight() * 0.5f;
            const bool deep = setting == Stage::Setting::skin;
            juce::ColourGradient along(at(getMinimum(), deep), left, y, at(getMaximum(), deep), right, y, false);
            for (int i = 1; i < 10; ++i)
                along.addColour(0.1 * i, at(getMinimum() + 0.1 * i * (getMaximum() - getMinimum()), deep));
            g.setGradientFill(along);
            g.fillRoundedRectangle(left - 5.0f, y - 5.0f, right - left + 10.0f, 10.0f, 5.0f);
            const float x = getPositionOfValue(getValue());
            g.setColour(at(getValue(), deep));
            g.fillEllipse(x - 8.0f, y - 8.0f, 16.0f, 16.0f);
            g.setColour(juce::Colours::white);
            g.drawEllipse(x - 8.0f, y - 8.0f, 16.0f, 16.0f, 2.0f);
        }

    private:
        juce::Colour at(double value, bool deep) const
        {
            return deep ? skinSeen(value, palette.stage.get(Stage::Setting::undertone)) : skinSeen(palette.stage.get(Stage::Setting::skin), value);
        }
        SkinPalette& palette;
        const Stage::Setting setting;
    };

    void choose(double d, double u)
    {
        stage.set(Stage::Setting::skin, d);
        stage.set(Stage::Setting::undertone, u);
        depth.setValue(d, juce::dontSendNotification);
        undertone.setValue(u, juce::dontSendNotification);
        show();
    }
    void show()
    {
        repaint();
        if (changed)
            changed();
    }

    Stage& stage;
    std::function<void()> changed;
    std::vector<std::unique_ptr<Swatch>> tints;
    juce::Label depthLabel { {}, "Depth" }, undertoneLabel { {}, "Undertone" };
    Dial depth, undertone;
};

} // namespace pf::app

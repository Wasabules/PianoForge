// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <utility>

namespace pf::app {

// What the 3D piano's palettes are made of (SkinPalette.h, LampPalette.h).

/// The button in its bar that opens one: a disc of what is chosen, and its name.
class PaletteButton : public juce::Button {
public:
    using Paint = std::function<void(juce::Graphics&, juce::Rectangle<float>)>;
    PaletteButton(const juce::String& title, Paint sample, std::function<juce::String()> chosen)
        : juce::Button(title), paintSample(std::move(sample)), nameOfChosen(std::move(chosen)) {}

    void paintButton(juce::Graphics& g, bool over, bool down) override
    {
        const auto area = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(theme::panel.brighter(down ? 0.25f : over ? 0.15f : 0.05f));
        g.fillRoundedRectangle(area, 4.0f);
        g.setColour(theme::panelEdge);
        g.drawRoundedRectangle(area, 4.0f, 1.0f);
        const float alpha = isEnabled() ? 1.0f : 0.4f;
        auto inner = getLocalBounds().reduced(6, 3);
        const auto disc = inner.removeFromLeft(inner.getHeight()).toFloat();
        {
            const juce::Graphics::ScopedSaveState saved(g);
            juce::Path round;
            round.addEllipse(disc);
            g.reduceClipRegion(round);
            g.beginTransparencyLayer(alpha);
            paintSample(g, disc);
            g.endTransparencyLayer();
        }
        inner.removeFromLeft(6);
        const auto arrow = inner.removeFromRight(16).toFloat().withSizeKeepingCentre(10.0f, 5.0f); // as the lists beside it have
        juce::Path p;
        p.startNewSubPath(arrow.getTopLeft());
        p.lineTo(arrow.getCentreX(), arrow.getBottom());
        p.lineTo(arrow.getTopRight());
        g.setColour(theme::text.withMultipliedAlpha(alpha * 0.9f));
        g.strokePath(p, juce::PathStrokeType(2.0f));
        g.setColour(theme::text.withMultipliedAlpha(alpha));
        g.setFont(theme::font(14.0f));
        g.drawFittedText(nameOfChosen(), inner, juce::Justification::centredLeft, 1);
    }

private:
    Paint paintSample;
    std::function<juce::String()> nameOfChosen;
};

/// Those that have a name, each with a sample over it.
class PaletteChoice final : public juce::Button {
public:
    PaletteChoice(const juce::String& name, PaletteButton::Paint sample, std::function<bool()> chosen, std::function<void()> choose)
        : juce::Button(name), paintSample(std::move(sample)), isChosen(std::move(chosen))
    {
        onClick = std::move(choose);
        setBufferedToImage(true); // (its sample may be long to draw, and the others change more often than it does)
    }

    /// The choice changed: drawn again if that is seen here.
    void refresh()
    {
        if (std::exchange(on, isChosen()) != on)
            repaint();
    }

    void paintButton(juce::Graphics& g, bool over, bool) override
    {
        auto area = getLocalBounds().reduced(4, 3);
        const auto name = area.removeFromBottom(17);
        on = isChosen();
        {
            const juce::Graphics::ScopedSaveState saved(g);
            juce::Path round;
            round.addRoundedRectangle(area.toFloat().reduced(2.0f), 6.0f);
            g.reduceClipRegion(round);
            paintSample(g, area.toFloat().reduced(2.0f));
        }
        if (on || over) {
            g.setColour(on ? theme::accent : theme::dim);
            g.drawRoundedRectangle(area.toFloat().reduced(0.75f), 7.0f, on ? 2.0f : 1.0f);
        }
        g.setColour(on ? theme::text : theme::dim);
        g.setFont(theme::font(13.0f));
        g.drawText(getName(), name, juce::Justification::centred);
    }

private:
    PaletteButton::Paint paintSample;
    std::function<bool()> isChosen;
    bool on = false;
};

/// And the dials to go from one to another, each on the colours it leads to.
class PaletteDial final : public juce::Slider {
public:
    PaletteDial(double low, double high, std::function<juce::Colour(double)> colour)
        : juce::Slider(juce::Slider::LinearHorizontal, juce::Slider::NoTextBox), colourAt(std::move(colour))
    {
        setRange(low, high, 1.0);
    }

    void paint(juce::Graphics& g) override
    {
        const float left = getPositionOfValue(getMinimum()), right = getPositionOfValue(getMaximum()), y = (float) getHeight() * 0.5f;
        juce::ColourGradient along(colourAt(getMinimum()), left, y, colourAt(getMaximum()), right, y, false);
        for (int i = 1; i < 12; ++i)
            along.addColour(i / 12.0, colourAt(getMinimum() + i / 12.0 * (getMaximum() - getMinimum())));
        g.setGradientFill(along);
        g.fillRoundedRectangle(left - 5.0f, y - 5.0f, right - left + 10.0f, 10.0f, 5.0f);
        const float x = getPositionOfValue(getValue());
        g.setColour(colourAt(getValue()));
        g.fillEllipse(x - 8.0f, y - 8.0f, 16.0f, 16.0f);
        g.setColour(juce::Colours::white);
        g.drawEllipse(x - 8.0f, y - 8.0f, 16.0f, 16.0f, 2.0f);
    }

private:
    std::function<juce::Colour(double)> colourAt;
};

} // namespace pf::app

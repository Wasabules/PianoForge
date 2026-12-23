// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "../Stage.h"
#include "Palette.h"

#include <pianoforge/skin_tints.hpp>
#include <pianoforge/stage_lights.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

namespace pf::app {

/// What the film of the 3D piano makes of a light, for the screen (stage/shaders/final.frag.glsl).
inline juce::Colour lampShown(float r, float g, float b)
{
    const auto shown = [](float v) { v *= 1.05f; return std::pow(juce::jlimit(0.0f, 1.0f, v * (2.51f * v + 0.03f) / (v * (2.43f * v + 0.59f) + 0.14f)), 1.0f / 2.2f); };
    return juce::Colour::fromFloatRGBA(shown(r), shown(g), shown(b), 1.0f);
}

/// A white key under it, `x` keys from the left end.
inline juce::Colour lampOnKey(const pf::LitBy& by, float x = pf::LitBy::kMiddle[0])
{
    float c[3] { by.rest.r, by.rest.g, by.rest.b };
    for (int i = 0; i < by.count; ++i) {
        const auto& l = by.lamps[i];
        const float to[3] { l.at[0] - x * l.at[3], l.at[1] - pf::LitBy::kMiddle[1] * l.at[3], l.at[2] - pf::LitBy::kMiddle[2] * l.at[3] };
        const float d2 = to[0] * to[0] + to[1] * to[1] + to[2] * to[2], share = std::min(1.0f / d2, 4.0f) * std::max(to[1], 0.0f) / std::sqrt(d2);
        c[0] += l.light.r * share;
        c[1] += l.light.g * share;
        c[2] += l.light.b * share;
    }
    return lampShown(0.80f * c[0], 0.785f * c[1], 0.75f * c[2]);
}

/// What a light does, on a ball of the hands' skin set on ivory: as the 3D piano's camera would see them, 42 degrees over
/// them. A ray for each point.
inline juce::Image lampSample(int width, int height, const pf::StageLight& light, pf::SkinColour skin)
{
    const pf::LitBy by = pf::litBy(light);
    const float up = std::cos(0.733f), over = std::sin(0.733f), size = 0.36f * (float) std::min(width, height);
    const auto before = [](float x) { x = juce::jlimit(-1.0f, 1.0f, x); return 0.5f + x * (0.75f - 0.25f * x * x); };
    juce::Image image(juce::Image::RGB, width, height, false, juce::SoftwareImageType());
    juce::Image::BitmapData data(image, juce::Image::BitmapData::writeOnly);
    for (int row = 0; row < height; ++row)
        for (int column = 0; column < width; ++column) {
            const float u = ((float) column + 0.5f - 0.5f * (float) width) / size, v = (0.52f * (float) height - (float) row - 0.5f) / size;
            const float in = 1.0f - u * u - v * v;
            const bool ball = in > 0.0f;
            const float t = ball ? -std::sqrt(in) : (1.0f + v * up) / over; // along the look: to the ball about (0, 1, 0), or to the ivory under it
            const float n[3] { ball ? u : 0.0f, ball ? v * up - t * over : 1.0f, ball ? -v * over - t * up : 0.0f };
            const float q[3] { -u, -v * up + t * over, v * over + t * up }, d2 = q[0] * q[0] + q[1] * q[1] + q[2] * q[2]; // to the ball's middle
            const float room = ball ? 1.6f + 1.4f * n[1] : 1.0f - std::max(q[1], 0.0f) / (d2 * std::sqrt(d2));
            float c[3] { by.rest.r * room, by.rest.g * room, by.rest.b * room };
            for (int i = 0; i < by.count; ++i) {
                const auto& l = by.lamps[i];
                float way[3];
                for (int k = 0; k < 3; ++k)
                    way[k] = l.at[k] - pf::LitBy::kMiddle[k] * l.at[3];
                float lamp = n[0] * way[0] + n[1] * way[1] + n[2] * way[2];
                if (ball)
                    lamp = 1.95f * std::max(lamp + 0.13f, 0.0f) / 1.13f;
                else if (const float s = q[0] * way[0] + q[1] * way[1] + q[2] * way[2]; s > 0.0f) { // the ball's shade, as soft as the lamp is wide
                    const float off = std::sqrt(std::max(d2 - s * s, 0.0f)), soft = 0.04f + l.wide * s;
                    lamp *= 1.0f - before((off + 1.0f) / soft) + before((off - 1.0f) / soft);
                }
                c[0] += l.light.r * lamp;
                c[1] += l.light.g * lamp;
                c[2] += l.light.b * lamp;
            }
            data.setPixelColour(column, row, ball ? lampShown(skin.r * c[0], skin.g * c[1], skin.b * c[2]) : lampShown(0.80f * c[0], 0.785f * c[1], 0.75f * c[2]));
        }
    return image;
}

inline void paintLamp(juce::Graphics& g, juce::Rectangle<float> area, const Stage& stage, const pf::StageLight& light)
{
    const float scale = 2.0f * g.getInternalContext().getPhysicalPixelScaleFactor(); // (four rays a pixel: its edges are smooth)
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImage(lampSample(juce::jlimit(1, 512, juce::roundToInt(area.getWidth() * scale)), juce::jlimit(1, 512, juce::roundToInt(area.getHeight() * scale)), light,
                           pf::skinColour((float) stage.get(Stage::Setting::skin), (float) stage.get(Stage::Setting::undertone))),
                area);
}

/// The light of the place, by what it does and by its name.
class LampButton final : public PaletteButton {
public:
    explicit LampButton(Stage& s)
        : PaletteButton("Lamps", [&s](juce::Graphics& g, juce::Rectangle<float> area) { paintLamp(g, area, s, s.light()); },
                        [&s]() -> juce::String {
                            const auto l = s.light();
                            const auto* named = pf::stageLightOf(l);
                            return l.own < 0.5f ? "the mood's" : named != nullptr ? named->name : "your own";
                        }) {}
};

/// Whose light the palette below is for: that of the place whatever the mood, or that of one mood.
struct LampsOf {
    std::function<pf::StageLight()> light; // as it is, `own` at 0 when it is the one that comes by itself
    std::function<void(const pf::StageLight&)> choose;
    std::function<void(bool)> byItself; // the one that comes by itself again (true), or the last one chosen
    juce::String name, help;            // of the button for that
    static LampsOf all(Stage& s)
    {
        return { [&s] { return s.light(); }, [&s](const pf::StageLight& l) { s.setLight(l); }, [&s](bool so) { s.set(Stage::Setting::lamp, so ? 0.0 : 1.0); }, "Each mood's own light",
                 "Each mood has a light of its own, which comes and goes with it: the flames of the fire, a moon over the tide, a pink and a blue sign "
                 "in the neon's. Off: the one chosen here, whatever the mood" };
    }
    static LampsOf mood(Stage& s, const juce::String& key)
    {
        const auto now = [&s, key] { const auto* e = s.moods().find(key); return s.lightOf(e != nullptr ? *e : s.mood()); };
        return { now, [&s, key](const pf::StageLight& l) { s.setLightOf(key, l); }, [&s, key, now](bool so) { auto l = now(); l.own = so ? 0.0f : 1.0f; s.setLightOf(key, l); }, "The light it came with",
                 "The light of the stage's mood that this one is made from. Off: the one chosen here, for this mood alone" };
    }
};

/// What it opens: the moods' own light, those that have a name, the lamps themselves to put where one likes (up to three),
/// and the dials of the one that is held. Touching anything makes the light one's own, from what it was.
class LampPalette final : public juce::Component {
public:
    LampPalette(Stage& s, LampsOf target, std::function<void()> onChange) : stage(s), whose(std::move(target)), changed(std::move(onChange)), moods(whose.name), place(*this)
    {
        moods.onClick = [this] {
            whose.byItself(moods.getToggleState());
            show();
        };
        moods.setTooltip(whose.help);
        addAndMakeVisible(moods);
        for (const auto& n : pf::kStageLights) {
            lights.push_back(std::make_unique<PaletteChoice>(
                n.name, [this, &n](juce::Graphics& g, juce::Rectangle<float> area) { paintLamp(g, area, stage, n.light); },
                [this, &n] { const auto l = whose.light(); return l.own > 0.5f && pf::stageLightOf(l) == &n; }, [this, &n] { choose(n.light); }));
            addAndMakeVisible(*lights.back());
        }
        place.setTooltip("The lamps over the keyboard, seen from the stool: drag them. Low, their shades are long; high, they are under the hands");
        addAndMakeVisible(place);
        for (int i = 0; i < pf::StageLight::kLamps; ++i) {
            auto& t = tabs[(std::size_t) i];
            t.setTooltip("The lamp that the dials below are for. Up to three: one more with the last button");
            t.onClick = [this, i] {
                auto l = whose.light();
                if (i >= count(l)) { // one more: from the other side, in another colour
                    l.lamps[i] = i == 1 ? pf::StageLamp { 38, 0, 205, 50, -l.lamps[0].side, 38, 20, 45, 0 } : pf::StageLamp { 30, 0, 330, 45, 0, 60, 20, 45, 0 };
                    held = i;
                    choose(l);
                    return;
                }
                held = i;
                show();
            };
            addAndMakeVisible(t);
        }
        remove.setTooltip("Puts out the lamp held");
        remove.onClick = [this] {
            auto l = whose.light();
            std::rotate(l.lamps + held, l.lamps + held + 1, l.lamps + pf::StageLight::kLamps);
            l.lamps[pf::StageLight::kLamps - 1] = {};
            choose(l);
        };
        addAndMakeVisible(remove);

        const auto alone = [this](float pf::StageLamp::*of, double v) { // the lamp held by itself, one of its numbers at v
            pf::StageLight l;
            l.shadows = 100;
            l.lamps[0] = whose.light().lamps[held];
            l.lamps[0].*of = (float) v;
            return l;
        };
        const auto grey = [](double from, double to) { return [from, to](double v) { return juce::Colour::greyLevel((float) (from + (to - from) * v * 0.01)); }; };
        using L = pf::StageLamp;
        dial("Power", &L::power, 1, "How strong it is. At the left end hardly there: alone, it leaves the notes to light the keys and the hands", [alone](double v) { return lampOnKey(pf::litBy(alone(&L::power, v))); });
        dial("Warmth", &L::warmth, -100, "From the blue of a clear sky, by white in the middle, to a candle", [](double v) { return lampOnKey(pf::litBy({ 1, 100, { { 60, (float) v } } })); });
        dial("Colour", &L::hue, 0, "A coloured glass before it: which colour", [](double v) { return lampOnKey(pf::litBy({ 1, 100, { { 60, 0, (float) v, 85 } } })); });
        dial("How much", &L::tint, 0, "How much of that colour", [this](double v) { const auto now = whose.light().lamps[held]; return lampOnKey(pf::litBy({ 1, 100, { { 60, now.warmth, now.hue, (float) v } } })); });
        dial("Nearness", &L::nearness, 0, "Far away it lights every key the same, as the sun does; near, a candle on the piano, what is about it", grey(0.30, 0.75));
        dial("Softness", &L::softness, 0, "How wide it is: a point, whose shades are cut out, to a window, whose shades hardly have an edge", grey(0.75, 0.35));
        dial("Flicker", &L::flicker, 0, "How much it trembles, and the shades with it, like a flame", grey(0.25, 0.70));
        dials.push_back(std::make_unique<Dial>("Shadows", 0.0, 100.0, grey(0.60, 0.05)));
        dials.back()->slider.setTooltip("How dark is what no lamp reaches: between the fingers, under the hands");
        dials.back()->slider.onValueChange = [this] {
            auto l = whose.light();
            l.shadows = (float) dials.back()->slider.getValue();
            choose(l);
        };
        for (auto& d : dials) {
            d->label.setFont(theme::font(13.0f));
            addAndMakeVisible(d->label);
            addAndMakeVisible(d->slider);
        }
        show();
        setSize(kAcross * kCell + 16, 16 + kTop + ((int) lights.size() + kAcross - 1) / kAcross * kTall + kPlace + kTabs + (int) dials.size() * kRow);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(8);
        moods.setBounds(b.removeFromTop(kTop).reduced(4, 2));
        for (std::size_t i = 0; i < lights.size(); ++i)
            lights[i]->setBounds(b.getX() + (int) i % kAcross * kCell, b.getY() + (int) i / kAcross * kTall, kCell, kTall);
        b.removeFromTop(((int) lights.size() + kAcross - 1) / kAcross * kTall);
        place.setBounds(b.removeFromTop(kPlace).reduced(4, 4));
        auto row = b.removeFromTop(kTabs).reduced(4, 2);
        remove.setBounds(row.removeFromRight(78));
        for (auto& t : tabs) {
            t.setBounds(row.removeFromLeft(82));
            row.removeFromLeft(5);
        }
        for (auto& d : dials) {
            auto r = b.removeFromTop(kRow);
            d->label.setBounds(r.removeFromLeft(80));
            d->slider.setBounds(r);
        }
    }

private:
    static constexpr int kAcross = 4, kCell = 88, kTall = 64, kTop = 28, kPlace = 104, kTabs = 28, kRow = 25;

    static int count(const pf::StageLight& l) // (those that are on are the first ones)
    {
        int n = 0;
        while (n < pf::StageLight::kLamps && l.lamps[n].power > 0.0f)
            ++n;
        return n;
    }
    static juce::Colour colourOf(const pf::StageLamp& s) { return lampOnKey(pf::litBy({ 1, 100, { { 75, s.warmth, s.hue, s.tint, 0, 80 } } })); }

    /// The keyboard from the stool, as they light it, and the lamps over it.
    class Place final : public juce::Component, public juce::SettableTooltipClient {
    public:
        explicit Place(LampPalette& p) : palette(p) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }

        void paint(juce::Graphics& g) override
        {
            const auto area = getLocalBounds().toFloat();
            const auto l = palette.whose.light();
            juce::Path round;
            round.addRoundedRectangle(area, 6.0f);
            g.reduceClipRegion(round);
            g.fillAll(juce::Colour(0xff0b0c10));
            const auto board = area.withTrimmedTop(area.getHeight() - 17.0f).reduced(30.0f, 0.0f);
            const int lamps = count(l);
            for (int i = 0; i < lamps; ++i) { // what each lights: a cone to the keys, the narrower the nearer it is
                const auto at = whereIs(l.lamps[i]);
                const float power = juce::jlimit(0.0f, 1.0f, l.lamps[i].power * 0.01f), wide = board.getWidth() * (0.5f - 0.0033f * l.lamps[i].nearness);
                const float to = juce::jmap(0.01f * l.lamps[i].nearness, board.getCentreX(), juce::jlimit(board.getX(), board.getRight(), at.x));
                juce::Path cone;
                cone.addTriangle(at.x, at.y, to - wide, area.getBottom(), to + wide, area.getBottom());
                g.setGradientFill(juce::ColourGradient(colourOf(l.lamps[i]).withAlpha(0.40f * power), at, colourOf(l.lamps[i]).withAlpha(0.04f * power), { to, area.getBottom() - 8.0f }, true));
                g.fillPath(cone);
            }
            constexpr int kKeys = 21;
            const float wide = board.getWidth() / (float) kKeys;
            const pf::LitBy by = pf::litBy(l);
            for (int i = 0; i < kKeys; ++i) {
                g.setColour(lampOnKey(by, 52.0f * ((float) i + 0.5f) / (float) kKeys));
                g.fillRect(board.getX() + wide * (float) i + 0.5f, board.getY(), wide - 1.0f, board.getHeight());
            }
            g.setColour(juce::Colour(0xff050506));
            for (int i = 1; i < kKeys; ++i)
                if (const int k = i % 7; k != 0 && k != 3)
                    g.fillRect(board.getX() + wide * (float) i - 0.28f * wide, board.getY(), 0.56f * wide, 10.0f);
            for (int i = 0; i < lamps; ++i) { // the lamps, as wide as they are soft
                const auto at = whereIs(l.lamps[i]);
                const auto colour = colourOf(l.lamps[i]);
                const float r = 7.0f + 0.06f * l.lamps[i].softness, halo = r * (2.2f + 0.016f * l.lamps[i].power);
                g.setGradientFill(juce::ColourGradient(colour.withAlpha(0.70f), at, colour.withAlpha(0.0f), at.translated(halo, 0.0f), true));
                g.fillEllipse(at.x - halo, at.y - halo, 2.0f * halo, 2.0f * halo);
                g.setColour(colour);
                g.fillEllipse(at.x - r, at.y - r, 2.0f * r, 2.0f * r);
                g.setColour(juce::Colours::white.withAlpha(i == palette.held ? 1.0f : 0.35f));
                g.drawEllipse(at.x - r, at.y - r, 2.0f * r, 2.0f * r, i == palette.held ? 2.0f : 1.0f);
                if (lamps > 1) {
                    g.setColour(juce::Colours::black.withAlpha(0.75f));
                    g.setFont(theme::font(12.0f));
                    g.drawText(juce::String(i + 1), juce::Rectangle<float>(20.0f, 20.0f).withCentre(at), juce::Justification::centred);
                }
            }
        }
        void mouseDown(const juce::MouseEvent& e) override
        {
            const auto l = palette.whose.light();
            float nearest = 22.0f; // the lamp under the pointer, else the one held comes there
            for (int i = 0; i < count(l); ++i)
                if (const float d = whereIs(l.lamps[i]).getDistanceFrom(e.position); d < nearest) {
                    nearest = d;
                    palette.held = i;
                }
            from = nearest < 22.0f ? whereIs(l.lamps[palette.held]) - e.position : juce::Point<float>();
            if (nearest < 22.0f)
                palette.show();
            else
                mouseDrag(e);
        }
        void mouseDrag(const juce::MouseEvent& e) override
        {
            const auto in = inside();
            const auto to = e.position + from;
            auto l = palette.whose.light();
            l.lamps[palette.held].side = std::round(juce::jlimit(-100.0f, 100.0f, (to.x - in.getCentreX()) / (0.5f * in.getWidth()) * 100.0f));
            l.lamps[palette.held].height = std::round(juce::jlimit(8.0f, 88.0f, 8.0f + (in.getBottom() - to.y) / in.getHeight() * 80.0f));
            palette.choose(l);
        }

    private:
        juce::Rectangle<float> inside() const { return getLocalBounds().toFloat().withTrimmedBottom(26.0f).withTrimmedTop(14.0f).reduced(18.0f, 0.0f); }
        juce::Point<float> whereIs(const pf::StageLamp& s) const
        {
            const auto in = inside();
            return { in.getCentreX() + s.side * 0.005f * in.getWidth(), in.getBottom() - (s.height - 8.0f) / 80.0f * in.getHeight() };
        }
        LampPalette& palette;
        juce::Point<float> from;
    };

    struct Dial {
        Dial(const juce::String& name, double low, double high, std::function<juce::Colour(double)> colour) : label({}, name), slider(low, high, std::move(colour)) {}
        juce::Label label;
        PaletteDial slider;
        float pf::StageLamp::*of = nullptr; // (none: of them all)
    };
    void dial(const juce::String& name, float pf::StageLamp::*of, double low, const juce::String& help, std::function<juce::Colour(double)> colour)
    {
        double high = 100.0;
        for (const auto& n : pf::kLampNumbers)
            if (n.of == of)
                high = n.high;
        dials.push_back(std::make_unique<Dial>(name, low, high, std::move(colour)));
        auto& d = *dials.back();
        d.of = of;
        d.slider.setTooltip(help);
        d.slider.onValueChange = [this, &d] {
            auto l = whose.light();
            auto& lamp = l.lamps[held];
            lamp.*d.of = (float) d.slider.getValue();
            if (d.of == &pf::StageLamp::hue && lamp.tint < 1.0f) // a colour is wanted: some of it, to begin with
                lamp.tint = 35.0f;
            choose(l);
        };
    }

    void choose(const pf::StageLight& l)
    {
        whose.choose(l);
        show();
    }
    void show()
    {
        const auto l = whose.light();
        const int lamps = count(l);
        held = juce::jlimit(0, std::max(0, lamps - 1), held);
        moods.setToggleState(l.own < 0.5f, juce::dontSendNotification);
        for (int i = 0; i < pf::StageLight::kLamps; ++i) {
            auto& t = tabs[(std::size_t) i];
            t.setVisible(i <= lamps);
            t.setButtonText(i < lamps ? "Lamp " + juce::String(i + 1) : "+ lamp");
            t.setToggleState(i == held && i < lamps, juce::dontSendNotification);
        }
        remove.setEnabled(lamps > 1);
        for (auto& d : dials)
            d->slider.setValue(d->of != nullptr ? l.lamps[held].*d->of : l.shadows, juce::dontSendNotification);
        for (auto& c : lights)
            c->refresh();
        repaint();
        if (changed)
            changed();
    }

    Stage& stage;
    LampsOf whose;
    std::function<void()> changed;
    juce::ToggleButton moods;
    std::vector<std::unique_ptr<PaletteChoice>> lights;
    Place place;
    std::array<juce::TextButton, pf::StageLight::kLamps> tabs;
    juce::TextButton remove { "Remove" };
    std::vector<std::unique_ptr<Dial>> dials;
    int held = 0; // the lamp the dials are for
};

} // namespace pf::app

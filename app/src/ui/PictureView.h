// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <pianoforge/audio_feed.hpp>
#include <pianoforge/stage_channel.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>

namespace pf::app {

/// The pictures of the drawing program (the 3D piano's, the 2D one's), asked for at the display's pace and at the view's size in the
/// screen's own pixels. The feed's clock is read here as any reader of it would: the picture asked for shows the instant of the
/// sound at the display's next refresh.
class PictureView final : public juce::Component {
public:
    explicit PictureView(pf::StageChannel& pictures) : channel(pictures)
    {
        setOpaque(true);
        setWantsKeyboardFocus(true);
    }

    int shape = 0; // 0 the window's, 1 16:9, 2 9:16
    std::function<void()> onDoubleClick;

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colours::black);
        if (!image.isValid())
            return;
        // One pixel of the picture on one of the screen when the picture was made for this view, else fitted.
        const float scale = displayScale();
        const auto area = placed();
        const float s = std::min((float) area.getWidth() / (float) image.getWidth(), (float) area.getHeight() / (float) image.getHeight());
        const bool same = std::abs(s * scale - 1.0f) < 0.004f;
        const float used = same ? 1.0f / scale : s;
        const float w = (float) image.getWidth() * used, h = (float) image.getHeight() * used;
        g.setImageResamplingQuality(same ? juce::Graphics::lowResamplingQuality : juce::Graphics::mediumResamplingQuality);
        g.drawImageTransformed(image, juce::AffineTransform::scale(used).translated(std::round(((float) getWidth() - w) * 0.5f * scale) / scale,
                                                                                    std::round(((float) getHeight() - h) * 0.5f * scale) / scale));
    }

    void mouseDoubleClick(const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }

private:
    float displayScale() const
    {
        const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
        return d != nullptr ? (float) d->scale : 1.0f;
    }

    juce::Rectangle<int> placed() const
    {
        const auto b = getLocalBounds();
        if (shape == 0)
            return b;
        const double r = shape == 1 ? 16.0 / 9.0 : 9.0 / 16.0;
        const int w = std::min(b.getWidth(), (int) (b.getHeight() * r)), h = std::min(b.getHeight(), (int) (b.getWidth() / r));
        return b.withSizeKeepingCentre(w, h);
    }

    void refresh()
    {
        if (!isShowing())
            return;
        pf::StageChannel::Picture p;
        if (channel.newest(serial, p)) {
            if (image.getWidth() != (int) p.width || image.getHeight() != (int) p.height)
                image = juce::Image(juce::Image::RGB, (int) p.width, (int) p.height, false, juce::SoftwareImageType());
            juce::Image::BitmapData data(image, juce::Image::BitmapData::writeOnly);
            const auto* from = p.pixels;
            for (int y = 0; y < data.height; ++y) {
                auto* to = data.getLinePointer(y);
                for (int x = 0; x < data.width; ++x, from += 4, to += data.pixelStride)
                    std::memcpy(to, from, 3); // blue, green, red: JUCE's order on every desktop system but the Mac's
#if JUCE_MAC
                to = data.getLinePointer(y);
                for (int x = 0; x < data.width; ++x, to += data.pixelStride)
                    std::swap(to[0], to[2]);
#endif
            }
            repaint();
        }

        // The feed's clock, smoothed: the audio device gives its blocks by bursts.
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001, dt = juce::jlimit(0.0, 0.1, now - last);
        last = now;
        if (!feed.isOpen())
            feed.open();
        pf::AudioFeedReader::Format format;
        std::uint64_t frames = 0, ns = 0;
        if (feed.isOpen() && feed.format(format) && feed.clock(frames, ns)) {
            const double rate = format.sampleRate, there = (double) frames + (double) (pf::feedClockNs() - ns) * 1e-9 * rate;
            clock += dt * rate;
            clock += (std::abs(there - clock) > 0.05 * rate ? 1.0 : 0.05) * (there - clock);
        }
        const float scale = displayScale();
        const auto area = placed();
        // (Past the channel's most pixels, a smaller picture of the same shape.)
        const double wide = area.getWidth() * scale, tall = area.getHeight() * scale;
        const double fit = std::min(1.0, std::sqrt((double) pf::StageChannel::kMaxPixels / std::max(1.0, wide * tall)));
        pf::StageChannel::Request ask;
        ask.width = (std::uint32_t) (wide * fit);
        ask.height = (std::uint32_t) (tall * fit);
        ask.feedFrame = clock;
        channel.ask(pf::StageChannel::window, ask);
    }

    pf::StageChannel& channel;
    juce::Image image;
    std::uint64_t serial = 0;
    pf::AudioFeedReader feed;
    double clock = 0.0, last = 0.0;
    juce::VBlankAttachment vblank { this, [this] { refresh(); } };
};

} // namespace pf::app

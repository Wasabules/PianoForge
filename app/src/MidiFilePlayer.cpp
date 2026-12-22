// SPDX-License-Identifier: AGPL-3.0-or-later

#include "MidiFilePlayer.h"

namespace pf::app {

std::shared_ptr<const MidiFilePlayer::Sequence> MidiFilePlayer::read(const juce::File& file, juce::String& error)
{
    juce::MemoryBlock bytes;
    if (!file.loadFileAsData(bytes)) {
        error = "cannot read " + file.getFileName();
        return nullptr;
    }
    std::string why;
    auto sequence = pf::readMidiFile(static_cast<const std::uint8_t*>(bytes.getData()), bytes.getSize(), why);
    if (sequence == nullptr) {
        error = file.getFileName() + ": " + juce::String::fromUTF8(why.c_str());
        return nullptr;
    }
    sequence->name = file.getFileNameWithoutExtension().toStdString();
    sequence->path = file.getFullPathName().toStdString();
    return sequence;
}

void MidiFilePlayer::render(juce::MidiBuffer& midi, int numSamples, double sampleRate, int stride, int offset) noexcept
{
    const int count = pf::SequencePlayer::render(scratch.data(), (int) scratch.size(), numSamples, sampleRate);
    for (int i = 0; i < count; ++i) {
        const auto& e = scratch[(std::size_t) i];
        midi.addEvent(juce::MidiMessage(e.status, e.data1, e.data2), offset + (int) e.offset * stride);
    }
}

juce::MidiMessageSequence MidiFilePlayer::asPlayed(double sampleRate) const
{
    juce::MidiMessageSequence result;
    const auto file = sequence();
    if (file == nullptr)
        return result;
    pf::SequencePlayer copy;
    copy.load(file);
    for (int i = 0; i < (int) file->parts.size(); ++i)
        copy.setPartEnabled(i, partEnabled(i));
    copy.setTranspose(getTranspose());
    copy.setSpeed(getSpeed());
    copy.play();
    constexpr int kBlock = 512;
    std::vector<pf::Event> events(4096);
    const auto last = (std::int64_t) std::ceil((file->length / std::max(copy.getSpeed(), 1e-3) + 1.0) * sampleRate);
    for (std::int64_t at = 0; at < last; at += kBlock) {
        const int n = copy.render(events.data(), (int) events.size(), kBlock, sampleRate);
        for (int k = 0; k < n; ++k) {
            const auto& e = events[(std::size_t) k];
            result.addEvent(juce::MidiMessage(e.status, e.data1, e.data2, (double) (at + e.offset) / sampleRate));
        }
        if (!copy.isPlaying())
            break;
    }
    return result;
}

} // namespace pf::app

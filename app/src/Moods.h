// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <pianoforge/stage_mood.hpp>

#include <juce_data_structures/juce_data_structures.h>
#include <juce_graphics/juce_graphics.h>

#include <cstdint>
#include <map>
#include <vector>

namespace pf::app {

/// One of the 3D piano's moods, as the application lists them.
struct StageMoodEntry {
    enum class From { stage, gallery, own };
    juce::String key;   // in the settings: "fire", "gallery/rainy-window", "own/evening"
    juce::String name, author, licence, about;
    juce::String video; // of one of one's own: where its video is on this computer
    From from = From::stage;
    int base = 0;       // the stage's mood it is (made from)
    pf::StageMood made; // how it is tuned to begin with
    juce::File folder;  // mood.txt, and what it brings: place.glsl, picture.jpg or .png (none for the stage's)
    std::uint32_t id = 0;
};

/// A mood on its way in or out: what a .pfmood file holds (a zip of mood.txt and of what it brings).
struct StageMoodParcel {
    pf::StageMoodFile file;
    juce::MemoryBlock picture;
    juce::String pictureName; // picture.jpg, picture.png, or nothing
    juce::String place;       // place.glsl, or nothing
};

/// The 3D piano's moods: the stage's seventeen, those of the gallery that come with PianoForge (moods/), and those people make
/// or are sent, a folder each beside the settings (Moods/<name>). How one of the first two is tuned is in the settings; one of
/// one's own is its folder, whose mood.txt may be written by hand too: it is read again when it changes.
class Moods {
public:
    explicit Moods(juce::PropertiesFile& settings);
    ~Moods() { flush(); }

    const std::vector<StageMoodEntry>& all() const noexcept { return list; }
    const StageMoodEntry* find(const juce::String& key) const;
    /// As it is tuned now.
    pf::StageMood numbers(const StageMoodEntry&) const;
    bool tuned(const StageMoodEntry&) const;
    void tune(const juce::String& key, const pf::StageMood&);
    /// As it was made; one of one's own, as the mood it is made from (but for what it brings).
    void reset(const juce::String& key);
    /// What the stage is told: its numbers, and where its files are.
    pf::StageMoodTuned forStage(const StageMoodEntry&) const;

    // One's own. What gives a string says what went wrong, or nothing.
    juce::String saveAs(const juce::String& key, const juce::String& name, juce::String& newKey);
    juce::String describe(const juce::String& key, const juce::String& name, const juce::String& author, const juce::String& licence, const juce::String& about);
    bool remove(const juce::String& key); // to the recycle bin
    juce::String setPicture(const juce::String& key, const juce::File& picture);
    juce::String setVideo(const juce::String& key, const juce::File& video); // it stays where it is
    juce::String startPlace(const juce::String& key); // writes a small one to begin with, if there is none

    /// To a file for others. A video does not go with it: it is large, seldom one's own to give, and its place on this computer is
    /// nobody's business.
    juce::String exportTo(const juce::String& key, const juce::File& file) const;
    static juce::String open(const juce::File& file, StageMoodParcel& out);
    /// Without its place when `withPlace` is false (somebody else's program for the graphics card).
    juce::String add(const StageMoodParcel&, bool withPlace, juce::String& newKey);

    /// Ten times a second: writes what was tuned, a moment after; reads again what was written by hand. `current`: the moods in
    /// use, the only ones watched. True if one changed.
    bool poll(const juce::StringArray& current);
    void flush();
    void rescan();

    /// A picture anybody may have sent: its size read before anything is made of it, turned as the camera was held.
    static juce::Image readPicture(const juce::File& file, juce::String& error);

    static juce::File ownFolder(const juce::PropertiesFile&);
    static juce::File galleryFolder();

private:
    StageMoodEntry* own(const juce::String& key);
    void readFolder(const juce::File& folder, StageMoodEntry::From from);
    juce::File newFolder(const juce::String& name) const;
    juce::String freeName(const juce::String& name) const;
    static pf::StageMoodFile fileOf(const StageMoodEntry&);
    juce::File shownPicture(const StageMoodEntry&) const;

    juce::PropertiesFile& settings;
    std::vector<StageMoodEntry> list;
    juce::StringArray unwritten; // keys
    juce::uint32 tunedAt = 0, lookedAt = 0;
    std::map<juce::String, juce::Time> written; // each mood.txt as it was last read or written here
    mutable std::map<juce::String, juce::File> pictures; // as the stage reads them, by what they are made of
};

} // namespace pf::app

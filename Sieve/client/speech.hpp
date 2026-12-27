// Sieve hallway -- reading the menus aloud (IDEAS 19.74, 6 November 2026): the item chosen in a
// menu spoken when it changes, as a screen reader would, in Sieve's own voice (cli/voice.hpp) where
// its files are, on any system (11 November 2026); without them, by Windows' own speech (SAPI).
// Off unless Settings, Controls turns it on.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace hallway {

void set_read_aloud(bool on);
bool read_aloud();
bool speech_available(); // a voice to speak with (Windows)

// Says `text` (UTF-8) unless it is what was said last: so a menu can call it every frame with the
// item chosen, and it speaks only when the choice (or its value) changes. Whatever is being said
// is cut short by the next.
void announce(const std::string& text);

// Forgets what was said last, so the next announce speaks even the same words: called when a menu
// opens or changes screen, where the item chosen may be the one chosen before (the review of 6
// November 2026: the pause menu reopened on Resume was silent).
void forget_announced();

// A line as it is shown, as it should be said: a tick box ("[x] name", "[ ] name") as "name, on" or
// "name, off", and the spaces that line up columns as one.
std::string spoken(const std::string& shown);

// What was said last (empty if nothing since it was forgotten): scripted runs print it, since a
// machine without a voice says nothing (--read-aloud).
std::string last_announced();

// Text to Voice (Edward, 9 November 2026): the AI's replies in the CHAT tab spoken aloud, by the
// system's voice where there is one (Windows); Sieve's own voice model is to speak them once one is
// trained. Off unless Settings, Controls turns it on. Each reply cuts short the one before.
void set_text_to_voice(bool on);
bool text_to_voice();
void speak_reply(const std::string& text);
// `text` said now, whatever the settings (CHAT's /say): by Sieve's voice, else Windows'.
void say_now(const std::string& text);
// What is being said, cut short; and whether Sieve's voice is saying (or making) something now.
void stop_saying();
bool saying();
// The voice that speaks: one of data/voice by its folder's name (empty: Sieve's own), how fast and how
// high it speaks, in percent of the voice as it is ([controls] voice, voice_speed, voice_pitch).
struct VoiceChoice
{
    std::string name;
    int speed = 100, pitch = 100; // 50 to 200
    bool operator==(const VoiceChoice&) const = default;
};
void set_voice_choice(const VoiceChoice& v);
VoiceChoice voice_choice();
std::vector<std::string> voice_names(); // the voices there are
std::string next_voice(const std::string& name, int dir); // the one after (or before) `name`, round again; Sieve's own is empty
// `text` as the chosen voice says it, a WAV file's bytes. Waits for it to be made. Throws without a voice.
std::vector<uint8_t> spoken_wav(const std::string& text);
// The reply spoken last (empty if none): scripted runs print it, as they print what is read aloud.
std::string last_voiced();
// Whether Sieve's own voice is here (its files found: data/voice/lj-speech and its clips); Text to
// Voice speaks with it where it is, on any system, and with the system's voice (Windows) where not.
bool sieve_voice_available();
// Each frame: a reply Sieve's voice has finished making is played (SDL audio, on the frame's thread).
void pump_speech();
// Before SDL goes: the voice's audio stream let go.
void stop_speech();

} // namespace hallway

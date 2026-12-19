#pragma once
// Import of instruments from .sid songs (PSID / RSID).
//
// The song's own player routine runs on a small 6502 emulator; every write to the
// SID registers is logged per player call. Note starts are found from the gate and
// test bits, each note's first frames (waveform/control byte, pitch relative to the
// first frame, pulse width, filter) are collected, notes with the same sound are
// grouped, and every group becomes an outSIDer instrument (step sequence + ADSR +
// pulse/filter programs).

#include "Importer.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace bk
{

struct SidTune
{
    bool ok = false;
    std::string error;
    bool rsid = false;
    std::string name, author, released;
    uint16_t load = 0, init = 0, play = 0;
    int songs = 1, startSong = 1;
    uint32_t speed = 0;            // bit n set: song n+1 uses a CIA timer instead of 50 Hz
    bool ntsc = false;             // clock flag from the header (v2+)
    int model = 0;                 // 0 unknown, 1 = 6581, 2 = 8580, 3 = both
    std::vector<uint8_t> data;     // C64 binary (without load address)
};

SidTune parseSidFile (const std::vector<uint8_t>& file);

// SID register state after each player call, plus the writes of that call in order
struct SidFrame
{
    std::array<uint8_t, 25> regs {};
    std::vector<std::pair<uint8_t, uint8_t>> writes;
};

struct SidLog
{
    bool ok = false;
    std::string error;
    double callsPerSecond = 50.0;  // player calls per second (multi-speed songs: 100, 150, 200 ...)
    int speedFactor = 1;           // callsPerSecond / 50 (PAL) rounded, 1..8
    int tickMul() const noexcept { return speedFactor <= 4 ? speedFactor : 4; }   // outSIDer player speed
    double clockHz = 985248.0;
    std::vector<SidFrame> frames;
};

// Runs a song (subtune 1..songs) for the given number of seconds and logs the SID writes.
SidLog runSidTune (const SidTune& tune, int subtune, double seconds);

struct DetectedInstrument
{
    ImportedInstrument data;       // ready for OutsiderProcessor::importInstrument style use
    int voice = 0;                 // SID voice it was found on (first use)
    int uses = 0;                  // how many notes used this sound
    int firstFrame = 0;            // player call of the first use (for "jump to")
    double firstSeconds = 0.0;
    bool absolutePitch = false;    // drums: always the same pitch
};

// Groups the notes of a log into instruments, most used first.
std::vector<DetectedInstrument> detectInstruments (const SidLog& log, const SidTune& tune, int maxInstruments = 64);

// Renders the logged register writes through a SID emulation (the song itself), e.g. for
// a preview: mono floats at sampleRate. voiceMask: bit n = voice n audible.
std::vector<float> renderSidLog (const SidLog& log, bool chip6581, double sampleRate, int voiceMask = 7);

} // namespace bk

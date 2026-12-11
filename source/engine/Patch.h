// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Plain data shared between the engine, the plugin and the presets.
// Nothing in here depends on JUCE.

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>

namespace bk
{

constexpr int kNumVoices   = 3;
constexpr int kMaxSteps    = 32;

// ---------------------------------------------------------------------------
// Waveform bits as written to the SID control register (upper nibble).
// ---------------------------------------------------------------------------
enum Wave : uint8_t
{
    WaveOff   = 0x0,
    WaveTri   = 0x1,
    WaveSaw   = 0x2,
    WavePulse = 0x4,
    WaveNoise = 0x8
};

// The waveform choices offered in the UI, in display order.
struct WaveChoice { uint8_t bits; const char* shortName; const char* longName; };
inline const std::array<WaveChoice, 9>& waveChoices()
{
    static const std::array<WaveChoice, 9> c {{
        { WaveOff,                         "--",  "Off"                  },
        { WaveTri,                         "TRI", "Triangle"              },
        { WaveSaw,                         "SAW", "Sawtooth"            },
        { WavePulse,                       "PUL", "Pulse"                },
        { WaveNoise,                       "NOI", "Noise"             },
        { WaveTri | WaveSaw,               "T+S", "Tri + Saw"      },
        { WaveTri | WavePulse,             "T+P", "Tri + Pulse"       },
        { WaveSaw | WavePulse,             "S+P", "Saw + Pulse"         },
        { WaveTri | WaveSaw | WavePulse,   "TSP", "Tri + Saw + Pulse"   },
    }};
    return c;
}

inline bool isValidWave (uint8_t bits)
{
    for (const auto& c : waveChoices())
        if (c.bits == bits) return true;
    return false;
}

inline int waveChoiceIndex (uint8_t bits)
{
    const auto& c = waveChoices();
    for (int i = 0; i < (int) c.size(); ++i)
        if (c[(size_t) i].bits == bits) return i;
    return 0;
}

// ---------------------------------------------------------------------------
// One row of the waveform sequence ("wavetable" in tracker speak).
// ---------------------------------------------------------------------------
struct Step
{
    uint8_t wave    = WavePulse; // waveform bits (Wave enum)
    bool    gate    = true;      // gate bit while the key is held
    bool    ring    = false;     // ring modulation (needs triangle)
    bool    sync    = false;     // hard sync
    bool    absNote = false;     // note is absolute (MIDI note) instead of relative
    int8_t  note    = 0;         // relative: -48..+48 semitones, absolute: 0..127

    // the SID control register byte ($D404) as shown in trackers: waveform in the
    // upper nibble, then test (unused here), ring, sync and gate
    uint8_t controlByte() const noexcept
    {
        return (uint8_t) (((wave & 0x0f) << 4) | (ring ? 0x04 : 0) | (sync ? 0x02 : 0) | (gate ? 0x01 : 0));
    }

    void setControlByte (uint8_t b) noexcept
    {
        wave = (uint8_t) (b >> 4);
        ring = (b & 0x04) != 0;
        sync = (b & 0x02) != 0;
        gate = (b & 0x01) != 0;
    }

    uint32_t pack() const noexcept
    {
        return (uint32_t) (wave & 0x0f)
             | (gate    ? 0x10u : 0u)
             | (ring    ? 0x20u : 0u)
             | (sync    ? 0x40u : 0u)
             | (absNote ? 0x80u : 0u)
             | ((uint32_t) (uint8_t) note << 8);
    }

    static Step unpack (uint32_t v) noexcept
    {
        Step s;
        s.wave    = (uint8_t) (v & 0x0f);
        s.gate    = (v & 0x10) != 0;
        s.ring    = (v & 0x20) != 0;
        s.sync    = (v & 0x40) != 0;
        s.absNote = (v & 0x80) != 0;
        s.note    = (int8_t) (uint8_t) ((v >> 8) & 0xff);
        return s;
    }
};

// Lock free storage of a sequence: written by the UI, read by the audio thread.
struct Sequence
{
    std::array<std::atomic<uint32_t>, kMaxSteps> steps;
    std::array<std::atomic<int>, kMaxSteps> pw;       // pulse table: -1 = no change, else 0..4095
    std::array<std::atomic<int>, kMaxSteps> cutoff;   // filter table: -1 = no change, else 0..2047
    std::atomic<int> length { 1 };   // 1..kMaxSteps
    std::atomic<int> loop   { 0 };   // -1 = no loop (hold last step), else loop start

    Sequence() { clear(); }

    void clear()
    {
        Step s;
        for (auto& a : steps) a.store (s.pack());
        for (auto& a : pw) a.store (-1);
        for (auto& a : cutoff) a.store (-1);
        length = 1;
        loop   = 0;
    }

    Step get (int i) const noexcept          { return Step::unpack (steps[(size_t) i].load (std::memory_order_relaxed)); }
    void set (int i, const Step& s) noexcept { steps[(size_t) i].store (s.pack(), std::memory_order_relaxed); }
    int  getPw (int i) const noexcept        { return pw[(size_t) i].load (std::memory_order_relaxed); }
    int  getCutoff (int i) const noexcept    { return cutoff[(size_t) i].load (std::memory_order_relaxed); }
    void setPw (int i, int v) noexcept       { pw[(size_t) i].store (v < 0 ? -1 : (v > 4095 ? 4095 : v), std::memory_order_relaxed); }
    void setCutoff (int i, int v) noexcept   { cutoff[(size_t) i].store (v < 0 ? -1 : (v > 2047 ? 2047 : v), std::memory_order_relaxed); }
};

// ---------------------------------------------------------------------------
// Per voice instrument settings (everything but the sequence).
// ---------------------------------------------------------------------------
enum class PulseMode : int { Static = 0, PingPong = 1, Rising = 2 };

struct Instrument
{
    bool  enabled   = true;
    int   attack    = 0, decay = 9, sustain = 0, release = 0;   // 0..15 each
    int   transpose = 0;       // semitones
    float detune    = 0.0f;    // cents
    bool  filter    = false;   // route through SID filter

    int       pwStart = 2048;  // 0..4095
    PulseMode pwMode  = PulseMode::Static;
    int       pwSpeed = 32;    // units per tick
    int       pwMin   = 512, pwMax = 3584;

    float vibDepth = 0.0f;     // cents
    int   vibSpeed = 8;        // ticks per LFO cycle
    int   vibDelay = 10;       // ticks before vibrato starts

    int   glide    = 0;        // ticks to slide to a new note (0 = off)
    int   seqSpeed = 1;        // ticks per sequence step
};

enum class PlayMode : int { Poly = 0, Mono = 1, Arp = 2 };
enum class HardRestart : int { Off = 0, Short = 1, Long = 2, TwoFrames = 3 };

struct Global
{
    PlayMode    mode        = PlayMode::Mono;
    bool        linkVoices  = false;   // voices 2 and 3 use voice 1's instrument and sequence
    bool        legato      = false;
    int         arpSpeed    = 2;       // ticks per arp note
    bool        is6581      = true;
    bool        ntsc        = false;
    int         tickMul     = 1;       // 1..4 (multispeed), 5 = follow the host tempo
    float       filterChar  = 0.5f;    // filter curve 0..1
    int         cutoff      = 1024;    // 0..2047
    int         resonance   = 8;       // 0..15
    bool        lp = true, bp = false, hp = false;
    int         filterSweep = 0;       // cutoff change per tick
    int         fEnvAttack = 0, fEnvDecay = 8, fEnvSustain = 0, fEnvRelease = 4;   // 0..15, SID time table
    int         fEnvAmount = 0;        // cutoff units at full envelope, -2047..2047
    int         volume      = 15;      // 0..15
    HardRestart hardRestart = HardRestart::Short;
    int         bendRange   = 2;       // semitones
    float       outputGainDb = 0.0f;
    bool        origNoise = false;     // false: stop idle oscillators (no bleed) and settle the chip quietly
};

struct Patch
{
    Global global;
    std::array<Instrument, kNumVoices> inst;
};

} // namespace bk

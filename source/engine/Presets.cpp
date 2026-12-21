// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Presets.h"

#include <algorithm>

namespace bk
{

void writeSequence (Sequence& dst, const SeqData& src)
{
    const int n = std::clamp ((int) src.steps.size(), 1, kMaxSteps);
    for (int i = 0; i < kMaxSteps; ++i)
    {
        dst.set (i, i < (int) src.steps.size() ? src.steps[(size_t) i] : Step());
        dst.setPw (i, i < (int) src.pw.size() ? src.pw[(size_t) i] : -1);
        dst.setCutoff (i, i < (int) src.cutoff.size() ? src.cutoff[(size_t) i] : -1);
    }
    dst.length = n;
    dst.loop   = src.loop < n ? src.loop : -1;
}

SeqData readSequence (const Sequence& src)
{
    SeqData d;
    const int n = std::clamp (src.length.load(), 1, kMaxSteps);
    for (int i = 0; i < n; ++i)
    {
        d.steps.push_back (src.get (i));
        d.pw.push_back (src.getPw (i));
        d.cutoff.push_back (src.getCutoff (i));
    }
    d.loop = src.loop.load();
    return d;
}

namespace
{
    // small helpers to keep the preset table readable
    Step S (uint8_t wave, int note = 0, bool gate = true)
    {
        Step s; s.wave = wave; s.note = (int8_t) note; s.gate = gate; return s;
    }
    Step A (uint8_t wave, int absNote, bool gate = true)
    {
        Step s = S (wave, absNote, gate); s.absNote = true; return s;
    }
    Step Ring (int note = 0)  { Step s = S (WaveTri, note); s.ring = true; return s; }
    Step Sync (uint8_t wave, int note) { Step s = S (wave, note); s.sync = true; return s; }

    constexpr uint8_t T = WaveTri, W = WaveSaw, P = WavePulse, N = WaveNoise, OFF = WaveOff;

    Instrument adsr (int a, int d, int s, int r)
    {
        Instrument i; i.attack = a; i.decay = d; i.sustain = s; i.release = r; return i;
    }

    Preset base (const char* name, const char* cat, PlayMode mode)
    {
        Preset p;
        p.name = name;
        p.category = cat;
        p.patch.global.mode = mode;
        for (auto& in : p.patch.inst) in.enabled = false;
        p.patch.inst[0].enabled = true;
        for (auto& s : p.seq) s.steps = { S (P) };
        return p;
    }

    std::vector<Preset> build()
    {
        std::vector<Preset> list;

        // ---------------------------------------------------------------- Init
        {
            auto p = base ("Init", "Other", PlayMode::Mono);
            p.patch.inst[0] = adsr (0, 9, 10, 4);
            p.seq[0] = { { S (P) }, 0 };
            list.push_back (p);
        }

        // ---------------------------------------------------------------- Bass
        {
            auto p = base ("Hubbard Bass", "Bass", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 8, 10, 2);
            i.transpose = -12;
            i.pwStart = 1024; i.pwMode = PulseMode::PingPong; i.pwSpeed = 64; i.pwMin = 512; i.pwMax = 3072;
            i.filter = true;
            p.patch.global.cutoff = 700; p.patch.global.resonance = 10;
            p.seq[0] = { { S (W, 12), S (P, 0) }, 1 };
            list.push_back (p);
        }
        {
            auto p = base ("Squelch Bass", "Bass", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 10, 3);
            i.transpose = -12;
            i.pwStart = 1536; i.pwMode = PulseMode::PingPong; i.pwSpeed = 40; i.pwMin = 768; i.pwMax = 3072;
            i.filter = true;
            auto& g = p.patch.global;
            g.cutoff = 160; g.resonance = 14;
            g.fEnvAttack = 0; g.fEnvDecay = 7; g.fEnvSustain = 2; g.fEnvRelease = 3; g.fEnvAmount = 1300;
            p.seq[0] = { { S (W, 0), S (P, 0) }, 1 };
            list.push_back (p);
        }
        {
            auto p = base ("Saw Sweep Bass", "Bass", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 8, 3);
            i.transpose = -12;
            i.filter = true;
            p.patch.global.cutoff = 1500; p.patch.global.resonance = 13; p.patch.global.filterSweep = -40;
            p.seq[0] = { { S (W) }, 0 };
            list.push_back (p);
        }

        // ---------------------------------------------------------------- Leads
        {
            auto p = base ("Arp Lead Major 0-4-7", "Arp", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 10, 5);
            i.pwStart = 1536; i.pwMode = PulseMode::PingPong; i.pwSpeed = 24; i.pwMin = 768; i.pwMax = 3328;
            p.seq[0] = { { S (P, 0), S (P, 4), S (P, 7) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Arp Lead Minor 0-3-7", "Arp", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 10, 5);
            i.pwStart = 1536; i.pwMode = PulseMode::PingPong; i.pwSpeed = 24; i.pwMin = 768; i.pwMax = 3328;
            p.seq[0] = { { S (P, 0), S (P, 3), S (P, 7) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Octave Arp 0-12", "Arp", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 9, 4);
            i.pwStart = 2048; i.pwMode = PulseMode::PingPong; i.pwSpeed = 40; i.pwMin = 512; i.pwMax = 3584;
            p.seq[0] = { { S (P, 0), S (P, 12) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Chord Arp (hold a chord)", "Arp", PlayMode::Arp);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 10, 6);
            i.pwStart = 1024; i.pwMode = PulseMode::PingPong; i.pwSpeed = 32; i.pwMin = 512; i.pwMax = 3584;
            p.patch.global.arpSpeed = 1;
            p.seq[0] = { { S (P) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Galway Lead", "Lead", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 12, 6);
            i.pwStart = 2048; i.pwMode = PulseMode::PingPong; i.pwSpeed = 20; i.pwMin = 1024; i.pwMax = 3072;
            i.vibDepth = 30; i.vibSpeed = 8; i.vibDelay = 20;
            i.glide = 4;
            p.patch.global.legato = true;
            p.seq[0] = { { S (W, 0), S (P, 0) }, 1 };
            list.push_back (p);
        }
        {
            auto p = base ("Sync Lead", "Lead", PlayMode::Mono);
            p.patch.inst[2].enabled = true;          // voice 3 = sync source, silent
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 11, 5);
            i.vibDepth = 20; i.vibDelay = 25;
            p.patch.inst[2] = adsr (0, 0, 0, 0);
            p.seq[0] = { { Sync (W, 12), Sync (W, 14), Sync (W, 16), Sync (W, 18), Sync (W, 20),
                           Sync (W, 22), Sync (W, 24), Sync (W, 26), Sync (W, 28) }, -1 };
            p.seq[2] = { { S (OFF, 0, false) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Ring Bell", "Lead", PlayMode::Mono);
            p.patch.inst[2].enabled = true;          // voice 3 = ring modulator source
            auto& i = p.patch.inst[0];
            i = adsr (0, 10, 0, 10);
            p.patch.inst[2] = adsr (0, 0, 0, 0);
            p.patch.inst[2].transpose = 19;
            p.patch.inst[2].detune = 13;
            p.seq[0] = { { Ring (0) }, 0 };
            p.seq[2] = { { S (OFF, 0, false) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Laser Zap", "FX", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 8, 0, 0);
            p.seq[0] = { { S (P, 36), S (P, 30), S (P, 24), S (P, 19), S (P, 14), S (P, 10),
                           S (P, 6), S (P, 3), S (P, 0) }, -1 };
            list.push_back (p);
        }

        // ---------------------------------------------------------------- Pads / Poly
        {
            auto p = base ("PWM Pad", "Pad", PlayMode::Poly);
            p.patch.global.linkVoices = true;
            for (auto& in : p.patch.inst) in.enabled = true;
            auto& i = p.patch.inst[0];
            i = adsr (9, 8, 10, 9);
            i.pwStart = 512; i.pwMode = PulseMode::PingPong; i.pwSpeed = 12; i.pwMin = 256; i.pwMax = 3840;
            i.vibDepth = 12; i.vibSpeed = 12; i.vibDelay = 30;
            i.filter = true;
            p.patch.global.cutoff = 1300; p.patch.global.resonance = 6;
            p.seq[0] = { { S (P) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Poly Organ", "Pad", PlayMode::Poly);
            p.patch.global.linkVoices = true;
            for (auto& in : p.patch.inst) in.enabled = true;
            p.patch.inst[0] = adsr (1, 0, 15, 3);
            p.patch.inst[0].pwStart = 2048;
            p.seq[0] = { { S (P) }, 0 };
            list.push_back (p);
        }

        // ---------------------------------------------------------------- Drums
        {
            auto p = base ("Kick", "Drums", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 8, 0, 0);
            p.seq[0] = { { A (N, 84), A (P, 50), A (P, 46), A (T, 42), A (T, 39), A (T, 36),
                           A (T, 34), A (T, 32), A (T, 31) }, -1 };
            p.patch.global.hardRestart = HardRestart::Long;
            list.push_back (p);
        }
        {
            auto p = base ("Snare", "Drums", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 8, 0, 0);
            p.seq[0] = { { A (N, 88), A (P, 55), A (P, 52), A (N, 84), A (N, 82), A (N, 80) }, -1 };
            p.patch.global.hardRestart = HardRestart::Long;
            list.push_back (p);
        }
        {
            auto p = base ("Hi-Hat", "Drums", PlayMode::Mono);
            p.patch.inst[0] = adsr (0, 5, 0, 0);
            p.seq[0] = { { A (N, 110) }, -1 };
            p.patch.global.hardRestart = HardRestart::Long;
            list.push_back (p);
        }
        {
            auto p = base ("Tom (follows key)", "Drums", PlayMode::Poly);
            for (auto& in : p.patch.inst) in.enabled = true;
            p.patch.global.linkVoices = true;
            p.patch.inst[0] = adsr (0, 9, 0, 0);
            p.seq[0] = { { S (N, 24), S (T, 0), S (T, -2), S (T, -4), S (T, -6), S (T, -8) }, -1 };
            p.patch.global.hardRestart = HardRestart::Long;
            list.push_back (p);
        }

        // ---------------------------------------------------------------- FX
        {
            auto p = base ("Wind (noise + filter)", "FX", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (10, 0, 15, 10);
            i.filter = true;
            p.patch.global.lp = false; p.patch.global.bp = true;
            p.patch.global.cutoff = 300; p.patch.global.resonance = 15; p.patch.global.filterSweep = 6;
            p.seq[0] = { { S (N) }, 0 };
            list.push_back (p);
        }

        // ---------------------------------------------------------------- 1.0 additions
        {
            auto p = base ("Wah Bass", "Bass", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 10, 4);
            i.transpose = -12;
            i.filter = true;
            auto& g = p.patch.global;
            g.cutoff = 260; g.resonance = 12;
            g.fEnvAttack = 0; g.fEnvDecay = 7; g.fEnvSustain = 0; g.fEnvRelease = 4; g.fEnvAmount = 1400;
            p.seq[0] = { { S (W) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Funk Pulse Bass", "Bass", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 7, 6, 2);
            i.transpose = -12;
            i.pwStart = 800; i.pwMode = PulseMode::Rising; i.pwSpeed = 40; i.pwMin = 600; i.pwMax = 1800;
            p.patch.global.hardRestart = HardRestart::Long;
            p.seq[0] = { { S (W, 12), S (P), S (P) }, 2 };
            list.push_back (p);
        }
        {
            auto p = base ("Triangle Sub Bass", "Bass", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 0, 15, 4);
            i.transpose = -12;
            p.seq[0] = { { S (T) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Vibrato Lead", "Lead", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 11, 6);
            i.pwStart = 1600; i.pwMode = PulseMode::PingPong; i.pwSpeed = 12; i.pwMin = 1200; i.pwMax = 2400;
            i.vibDepth = 35; i.vibSpeed = 10; i.vibDelay = 18;
            i.glide = 2;
            p.patch.global.legato = true;
            p.seq[0] = { { S (P) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Arp 7th 0-4-7-10", "Arp", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 10, 5);
            i.pwStart = 1200;
            p.seq[0] = { { S (P, 0), S (P, 4), S (P, 7), S (P, 10) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Strings 8580", "Pad", PlayMode::Poly);
            p.patch.global.linkVoices = true;
            p.patch.global.is6581 = false;
            for (auto& in : p.patch.inst) in.enabled = true;
            auto& i = p.patch.inst[0];
            i = adsr (9, 9, 12, 10);
            i.pwStart = 1800; i.pwMode = PulseMode::PingPong; i.pwSpeed = 6; i.pwMin = 700; i.pwMax = 3300;
            i.vibDepth = 8; i.vibSpeed = 16; i.vibDelay = 30;
            i.filter = true;
            p.patch.global.cutoff = 1300; p.patch.global.resonance = 4;
            p.seq[0] = { { S (P) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Ring Mod Gong", "FX", PlayMode::Mono);
            p.patch.inst[2].enabled = true;          // voice 3 runs silently as ring source
            auto& i = p.patch.inst[0];
            i = adsr (0, 11, 0, 11);
            i.transpose = -12;
            p.patch.inst[2] = adsr (0, 0, 0, 0);
            p.patch.inst[2].transpose = -5;
            p.patch.inst[2].detune = 31;
            p.seq[0] = { { Ring (0) }, 0 };
            p.seq[2] = { { S (OFF, 0, true) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Open Hi-Hat", "Drums", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 0, 9);
            i.filter = true;
            p.patch.global.lp = false; p.patch.global.hp = true;
            p.patch.global.cutoff = 1500; p.patch.global.resonance = 2;
            p.patch.global.hardRestart = HardRestart::TwoFrames;
            p.seq[0] = { { A (N, 100) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Explosion", "FX", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 12, 0, 12);
            i.filter = true;
            i.seqSpeed = 3;
            auto& g = p.patch.global;
            g.cutoff = 150; g.resonance = 6;
            g.fEnvAttack = 0; g.fEnvDecay = 11; g.fEnvSustain = 0; g.fEnvRelease = 11; g.fEnvAmount = 1700;
            p.seq[0] = { { S (N, 0), S (N, -2), S (N, -4), S (N, -6), S (N, -8), S (N, -10), S (N, -12),
                           S (N, -14), S (N, -16), S (N, -18), S (N, -20), S (N, -22) }, -1 };
            list.push_back (p);
        }
        {
            auto p = base ("Siren", "FX", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (2, 0, 15, 6);
            i.seqSpeed = 3;
            p.seq[0] = { { S (T, 0), S (T, 1), S (T, 2), S (T, 3), S (T, 4), S (T, 5), S (T, 6), S (T, 7),
                           S (T, 7), S (T, 6), S (T, 5), S (T, 4), S (T, 3), S (T, 2), S (T, 1), S (T, 0) }, 0 };
            list.push_back (p);
        }
        {
            auto p = base ("Coin", "FX", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 9, 0, 9);
            i.pwStart = 1024;
            p.seq[0] = { { S (P, 0), S (P, 0), S (P, 0), S (P, 0), S (P, 5) }, -1 };
            list.push_back (p);
        }
        {
            auto p = base ("Power Up", "FX", PlayMode::Mono);
            auto& i = p.patch.inst[0];
            i = adsr (0, 10, 0, 8);
            i.seqSpeed = 2;
            i.pwStart = 1400;
            p.seq[0] = { { S (P, 0), S (P, 4), S (P, 7), S (P, 12), S (P, 16), S (P, 19), S (P, 24),
                           S (W, 28), S (W, 31), S (W, 36) }, -1 };
            list.push_back (p);
        }

        return list;
    }
}

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets = build();
    return presets;
}

} // namespace bk

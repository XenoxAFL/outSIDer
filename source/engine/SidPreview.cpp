#include "SidPreview.h"

#include "residfp/residfp.h"

#include <algorithm>

namespace bk
{

SidPreview::SidPreview() : tmp (4096) {}
SidPreview::~SidPreview() = default;

void SidPreview::prepare (double sr)
{
    std::lock_guard<std::mutex> g (lock);
    sampleRate = sr > 0 ? sr : 44100.0;
    sid.reset();
    playing = false;
}

void SidPreview::setSong (std::shared_ptr<const SidLog> log, bool is6581)
{
    std::lock_guard<std::mutex> g (lock);
    playing = false;
    song = std::move (log);
    chip6581 = is6581;
    sid.reset();
    numFrames = song ? (int) song->frames.size() : 0;
    rate = song ? song->callsPerSecond : 50.0;
    frame = 0;
}

void SidPreview::play (int fromFrame)
{
    seekTo = std::max (0, fromFrame);
    playing = true;
}

void SidPreview::stop() { playing = false; }

void SidPreview::writeFrame (const SidFrame& f, int mask)
{
    for (const auto& w : f.writes)
    {
        uint8_t v = w.second;
        if (w.first < 21 && ! ((mask >> (w.first / 7)) & 1))
        {
            // muted voice: gate off, test bit, no waveform and the shortest release
            if (w.first % 7 == 4) v = 0x08;
            else if (w.first % 7 == 6) v = 0x00;
        }
        sid->write (w.first, v);
    }
}

void SidPreview::restart (int at)
{
    if (sid == nullptr)
    {
        sid = std::make_unique<reSIDfp::residfp>();
        sid->setChipModel (chip6581 ? reSIDfp::MOS6581 : reSIDfp::CSG8580);
        sid->setSamplingParameters (song->clockHz, reSIDfp::RESAMPLE, sampleRate);
    }
    sid->reset();
    const int n = (int) song->frames.size();
    at = std::min (at, n - 1);
    // registers as they were before the jump (without gates, so no old note sounds)
    if (at > 0)
    {
        const auto& r = song->frames[(size_t) (at - 1)].regs;
        for (int i = 0; i < 25; ++i)
            sid->write (i, (i < 21 && i % 7 == 4) ? (uint8_t) (r[(size_t) i] & 0xfe) : r[(size_t) i]);
    }
    frame = at;
    cyclesPerFrame = song->clockHz / song->callsPerSecond;
    cycleFrac = 0.0;
    cyclesLeft = 0;
    appliedMask = voiceMask.load();
}

void SidPreview::render (float* out, int numSamples)
{
    if (! playing.load()) return;
    std::unique_lock<std::mutex> g (lock, std::try_to_lock);
    if (! g.owns_lock() || song == nullptr || song->frames.empty()) return;

    if (const int s = seekTo.exchange (-1); s >= 0 || sid == nullptr)
        restart (s >= 0 ? s : frame.load());

    const int mask = voiceMask.load();
    if (mask != appliedMask)
    {
        // unmuted voices get their current control register back
        const auto& r = song->frames[(size_t) std::max (0, frame.load() - 1)].regs;
        for (int v = 0; v < 3; ++v)
        {
            const bool on = (mask >> v) & 1;
            sid->write (v * 7 + 6, on ? r[(size_t) (v * 7 + 6)] : (uint8_t) 0x00);
            sid->write (v * 7 + 4, on ? r[(size_t) (v * 7 + 4)] : (uint8_t) 0x08);
        }
        appliedMask = mask;
    }

    int done = 0;
    while (done < numSamples)
    {
        if (cyclesLeft <= 0)
        {
            int f = frame.load();
            if (f >= (int) song->frames.size()) { playing = false; return; }
            writeFrame (song->frames[(size_t) f], mask);
            frame = f + 1;
            const double exact = cyclesPerFrame + cycleFrac;
            cyclesLeft = (int) exact;
            cycleFrac = exact - cyclesLeft;
        }
        // clock at most as many cycles as fit into the remaining samples
        const double cyclesPerSample = song->clockHz / sampleRate;
        const int room = std::min ((int) tmp.size(), numSamples - done);
        const int cyc = std::max (1, std::min (cyclesLeft, (int) ((room - 1) * cyclesPerSample)));
        const int got = sid->clock ((unsigned int) cyc, tmp.data());
        cyclesLeft -= cyc;
        for (int i = 0; i < got && done < numSamples; ++i)
            out[done++] += tmp[(size_t) i] * (0.85f / 32768.0f);
    }
}

} // namespace bk

#pragma once
// Plays a logged .sid song (SidLog) live on its own SID emulation, for the import
// browser: start, jump, stop and mute voices. render() runs on the audio thread.

#include "SidImport.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace reSIDfp { class residfp; }

namespace bk
{

class SidPreview
{
public:
    SidPreview();
    ~SidPreview();

    void prepare (double sampleRate);
    void setSong (std::shared_ptr<const SidLog> log, bool chip6581);   // stops playback

    void play (int fromFrame);                 // player call index
    void stop();
    bool isPlaying() const noexcept   { return playing.load(); }
    int  position() const noexcept    { return frame.load(); }
    int  length() const noexcept      { return numFrames.load(); }
    double callsPerSecond() const noexcept { return rate.load(); }

    void setVoiceMask (int mask) noexcept { voiceMask.store (mask & 7); }
    int  getVoiceMask() const noexcept    { return voiceMask.load(); }

    // adds the song to out (mono)
    void render (float* out, int numSamples);

private:
    void restart (int at);
    void writeFrame (const SidFrame&, int mask);

    std::mutex lock;                           // song swap (message thread) vs render (try_lock)
    std::shared_ptr<const SidLog> song;
    std::unique_ptr<reSIDfp::residfp> sid;
    bool chip6581 = true;
    double sampleRate = 44100.0;
    double cyclesPerFrame = 19656.0, cycleFrac = 0.0;
    int cyclesLeft = 0;
    int appliedMask = 7;
    std::vector<short> tmp;

    std::atomic<bool> playing { false };
    std::atomic<int> frame { 0 }, seekTo { -1 }, voiceMask { 7 }, numFrames { 0 };
    std::atomic<double> rate { 50.0 };
};

} // namespace bk

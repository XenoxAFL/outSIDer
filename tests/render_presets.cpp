// Renders every factory preset to a WAV file (no JUCE needed).
// Usage: render_presets <output-dir>

#include "../source/engine/Presets.h"
#include "../source/engine/SidEngine.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

static void writeWav (const std::string& path, const std::vector<float>& s, int sr)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) return;
    auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    const uint32_t data = (uint32_t) s.size() * 2;
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + data); std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16); u16 (1); u16 (1); u32 ((uint32_t) sr); u32 ((uint32_t) sr * 2); u16 (2); u16 (16);
    std::fwrite ("data", 1, 4, f); u32 (data);
    for (float x : s)
    {
        const int v = (int) std::lround (std::fmax (-1.0f, std::fmin (1.0f, x)) * 32767.0f);
        u16 ((uint16_t) (int16_t) v);
    }
    std::fclose (f);
}

struct Ev { double t; int note; bool on; };

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    const int sr = 48000;
    const int block = 256;

    auto seqs = std::make_unique<std::array<bk::Sequence, bk::kNumVoices>>();
    int idx = 0;
    int failures = 0;

    for (const auto& pr : bk::factoryPresets())
    {
        for (int v = 0; v < bk::kNumVoices; ++v)
            bk::writeSequence ((*seqs)[(size_t) v], pr.seq[(size_t) v]);

        bk::SidEngine eng;
        eng.setPatch (pr.patch);
        eng.prepare (sr);
        eng.setSequences (seqs.get());

        // phrase: a few notes, a chord for poly/arp
        std::vector<Ev> ev;
        if (pr.patch.global.mode == bk::PlayMode::Mono)
            ev = { {0.0, 48, true}, {0.45, 48, false}, {0.5, 55, true}, {0.95, 55, false},
                   {1.0, 60, true}, {1.6, 60, false}, {1.7, 52, true}, {2.4, 52, false} };
        else
            ev = { {0.0, 48, true}, {0.0, 52, true}, {0.0, 55, true},
                   {1.4, 48, false}, {1.4, 52, false}, {1.4, 55, false},
                   {1.6, 50, true}, {1.6, 53, true}, {1.6, 57, true},
                   {2.4, 50, false}, {2.4, 53, false}, {2.4, 57, false} };

        const int total = (int) (3.2 * sr);
        std::vector<float> out ((size_t) total);
        size_t e = 0;
        for (int pos = 0; pos < total; pos += block)
        {
            eng.setPatch (pr.patch);
            int done = 0;
            const int n = std::min (block, total - pos);
            while (done < n)
            {
                int until = n;
                while (e < ev.size() && (int) (ev[e].t * sr) <= pos + done)
                {
                    if (ev[e].on) eng.noteOn (ev[e].note, 100); else eng.noteOff (ev[e].note);
                    ++e;
                }
                if (e < ev.size()) until = std::min (n, std::max (done + 1, (int) (ev[e].t * sr) - pos));
                eng.render (out.data() + pos + done, until - done);
                done = until;
            }
        }

        double peak = 0, rms = 0;
        for (float x : out) { peak = std::fmax (peak, std::fabs (x)); rms += x * x; }
        rms = std::sqrt (rms / out.size());
        std::printf ("%2d %-28s peak %.3f  rms %.4f%s\n", idx, pr.name.c_str(), peak, rms,
                     rms < 0.005 ? "   <-- leise?" : "");
        if (rms < 0.002 || ! std::isfinite (rms)) ++failures;

        char name[256];
        std::snprintf (name, sizeof name, "%s/%02d.wav", dir.c_str(), idx);
        writeWav (name, out, sr);
        ++idx;
    }
    return failures == 0 ? 0 : 1;
}

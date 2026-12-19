#include "SidImport.h"
#include "Cpu6502.h"

#include "residfp/residfp.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <sstream>

namespace bk
{
namespace
{
    int clampi (int v, int lo, int hi) { return std::max (lo, std::min (hi, v)); }

    uint16_t be16 (const std::vector<uint8_t>& d, size_t at) { return (uint16_t) ((d[at] << 8) | d[at + 1]); }

    std::string latin1Field (const std::vector<uint8_t>& d, size_t at, size_t len)
    {
        std::string s;
        for (size_t i = 0; i < len && at + i < d.size() && d[at + i] != 0; ++i)
        {
            const uint8_t c = d[at + i];
            if (c < 0x80) s += (char) c;
            else { s += (char) (0xc0 | (c >> 6)); s += (char) (0x80 | (c & 0x3f)); }   // latin-1 -> UTF-8
        }
        while (! s.empty() && s.back() == ' ') s.pop_back();
        return s;
    }

    double freqToSemis (int reg, double clockHz)
    {
        if (reg <= 0) return -1.0;
        const double hz = reg * clockHz / 16777216.0;
        return 69.0 + 12.0 * std::log2 (hz / 440.0);
    }

    const char* waveName (int ctrl)
    {
        switch ((ctrl >> 4) & 0x0f)
        {
            case 1: return "TRI";  case 2: return "SAW";  case 4: return "PUL";  case 8: return "NOI";
            case 3: return "TRI+SAW"; case 5: return "TRI+PUL"; case 6: return "SAW+PUL"; case 7: return "T+S+P";
            case 0: return "";
            default: return "NOI+";
        }
    }
}

// ============================================================================ file
SidTune parseSidFile (const std::vector<uint8_t>& d)
{
    SidTune t;
    if (d.size() < 0x7c || ! ((d[0] == 'P' || d[0] == 'R') && d[1] == 'S' && d[2] == 'I' && d[3] == 'D'))
    {
        t.error = "Not a .sid file (PSID/RSID header missing).";
        return t;
    }
    t.rsid = d[0] == 'R';
    const int version = be16 (d, 4);
    const size_t dataOffset = be16 (d, 6);
    t.load      = be16 (d, 8);
    t.init      = be16 (d, 10);
    t.play      = be16 (d, 12);
    t.songs     = std::max (1, (int) be16 (d, 14));
    t.startSong = clampi (be16 (d, 16), 1, t.songs);
    t.speed     = ((uint32_t) d[18] << 24) | ((uint32_t) d[19] << 16) | ((uint32_t) d[20] << 8) | d[21];
    t.name      = latin1Field (d, 22, 32);
    t.author    = latin1Field (d, 54, 32);
    t.released  = latin1Field (d, 86, 32);
    if (version >= 2 && d.size() >= 0x78)
    {
        const int flags = be16 (d, 118);
        t.ntsc  = ((flags >> 2) & 3) == 2;
        t.model = (flags >> 4) & 3;
    }
    if (dataOffset >= d.size()) { t.error = "The .sid file is truncated."; return t; }
    size_t at = dataOffset;
    if (t.load == 0)
    {
        if (at + 2 > d.size()) { t.error = "The .sid file is truncated."; return t; }
        t.load = (uint16_t) (d[at] | (d[at + 1] << 8));
        at += 2;
    }
    t.data.assign (d.begin() + (long) at, d.end());
    if (t.data.empty() || t.load + t.data.size() > 0x10000) { t.error = "The .sid data does not fit into C64 memory."; return t; }
    if (t.init == 0) t.init = t.load;
    t.ok = true;
    return t;
}

// ============================================================================ run
SidLog runSidTune (const SidTune& tune, int subtune, double seconds)
{
    SidLog log;
    if (! tune.ok) { log.error = tune.error; return log; }
    subtune = clampi (subtune, 1, tune.songs);
    log.clockHz = tune.ntsc ? 1022727.0 : 985248.0;

    auto cpu = std::make_unique<Cpu6502>();
    auto& mem = cpu->mem;
    std::copy (tune.data.begin(), tune.data.end(), mem.begin() + tune.load);
    const uint32_t tuneEnd = tune.load + (uint32_t) tune.data.size();
    auto inTune = [&] (uint32_t a, uint32_t len) { return a < tuneEnd && a + len > tune.load; };
    if (! inTune (0xea31, 0x60) && ! inTune (0xff48, 8))
        cpu->installKernalStubs();
    mem[0x01] = 0x37;

    std::array<uint8_t, 25> regs {};
    SidFrame* frame = nullptr;
    int timerA = -1, timerLo = 0x25;
    uint32_t rnd = 0x1234567;

    cpu->onWrite = [&] (uint16_t addr, uint8_t v)
    {
        if ((addr & 0xffe0) == 0xd400)
        {
            const int r = addr & 0x1f;
            if (r < 25)
            {
                regs[(size_t) r] = v;
                if (frame != nullptr) frame->writes.emplace_back ((uint8_t) r, v);
            }
        }
        else if (addr == 0xdc04) timerLo = v;
        else if (addr == 0xdc05) timerA = (v << 8) | timerLo;
    };
    cpu->onRead = [&] (uint16_t addr) -> uint8_t
    {
        const uint64_t line = (cpu->cycles / 63) % 312;
        switch (addr)
        {
            case 0xd012: return (uint8_t) (line & 0xff);
            case 0xd011: return (uint8_t) (((line >> 1) & 0x80) | 0x1b);
            case 0xd019: return 0x81;
            case 0xd41b: rnd = rnd * 1103515245u + 12345u; return (uint8_t) (rnd >> 16);
            case 0xd41c: return 0;
            case 0xdc0d: case 0xdd0d: return 0x81;
            case 0xdc00: case 0xdc01: return 0xff;      // no joystick / key pressed
            case 0xdc04: return (uint8_t) (cpu->cycles & 0xff);
            case 0xdc05: return (uint8_t) ((cpu->cycles >> 8) & 0xff);
            default: return cpu->mem[addr];
        }
    };

    // init: A = subtune - 1 (RSID inits may never return; that is fine when they install an IRQ)
    const bool initDone = cpu->call (tune.init, (uint8_t) (subtune - 1), 20'000'000);
    cpu->sp = 0xff;

    uint16_t playAddr = tune.play;
    bool asIrq = false;
    if (playAddr == 0)
    {
        const uint16_t v314 = (uint16_t) (mem[0x314] | (mem[0x315] << 8));
        const uint16_t vfffe = (uint16_t) (mem[0xfffe] | (mem[0xffff] << 8));
        playAddr = ((mem[1] & 0x02) && v314 != 0) ? v314 : vfffe;
        asIrq = true;
        if (playAddr == 0)
        {
            log.error = initDone ? "The song has no play routine." : "The song's init routine did not finish.";
            return log;
        }
    }

    const bool cia = tune.rsid ? timerA > 0 : ((tune.speed >> std::min (subtune - 1, 31)) & 1) != 0;
    double rate = tune.ntsc ? 60.0 : 50.0;
    if (cia)
        rate = log.clockHz / (double) (timerA > 0 ? timerA : 0x4025);
    rate = std::max (10.0, std::min (rate, 1000.0));
    log.callsPerSecond = rate;
    log.speedFactor = clampi ((int) std::lround (rate / (tune.ntsc ? 60.0 : 50.0)), 1, 8);

    const int calls = (int) (seconds * rate);
    const uint64_t budget = (uint64_t) (log.clockHz / rate) * 2 + 20000;
    log.frames.reserve ((size_t) calls);
    int failures = 0;
    for (int k = 0; k < calls; ++k)
    {
        log.frames.emplace_back();
        frame = &log.frames.back();
        if (! cpu->call (playAddr, 0, budget, asIrq))
        {
            cpu->sp = 0xff;
            if (++failures > 20 && k < 40) { log.error = "The song's player routine does not run in this emulation."; return log; }
        }
        frame->regs = regs;
        frame = nullptr;
    }
    log.ok = ! log.frames.empty();
    if (! log.ok) log.error = "The song produced no frames.";
    return log;
}

// ============================================================================ detect
namespace
{
    struct Occurrence
    {
        int voice = 0, frame = 0;
        int ad = 0, sr = 0;
        double base = 0.0;                      // semitones of the first frame
        std::vector<int> ctrl;                  // per step (gate-on part, max 32)
        std::vector<double> rel, absS;          // pitch per step: relative / absolute semitones
        std::vector<int> pw, cutoff;            // per frame from the start (max 256)
        bool routed = false;
        int res = 0, mode = 0;
        int gateFrames = 0;
        int length = 1;                         // calls until gate off / next note
        std::vector<double> modOffsets;         // ring/sync frames: modulator pitch (semitones), relative to base later
    };

    std::string waveKey (const Occurrence& o)
    {
        std::ostringstream k;
        k << o.ad << ',' << o.sr << ',' << (o.routed ? 1 : 0) << '|';
        for (size_t i = 0; i < std::min<size_t> (o.ctrl.size(), 16); ++i) k << o.ctrl[i] << ' ';
        return k.str();
    }

    // repeating tail -> loop; trims the steps
    int findLoop (std::vector<Step>& st)
    {
        const int len = (int) st.size();
        int bestLen = len, bestLoop = -1;
        for (int p = 1; p <= 8 && p * 2 <= len; ++p)
        {
            int t = 0;
            while (t < len - p && st[(size_t) (len - 1 - t)].pack() == st[(size_t) (len - 1 - t - p)].pack()) ++t;
            if (t >= p)
            {
                const int loopStart = len - t - p;
                const int newLen = loopStart + p;
                if (newLen < bestLen) { bestLen = newLen; bestLoop = loopStart; }
            }
        }
        if (bestLoop >= 0)
        {
            st.resize ((size_t) bestLen);
            // a one-step loop is the same as holding the last step
            return bestLen - bestLoop == 1 ? -1 : bestLoop;
        }
        // no loop: drop identical trailing steps, hold the last one
        while (st.size() > 1 && st.back().pack() == st[st.size() - 2].pack()) st.pop_back();
        return -1;
    }

    bool keepsChanging (const std::vector<int>& v)
    {
        if (v.size() < 20) return false;
        const size_t from = v.size() * 2 / 3;
        for (size_t i = from + 1; i < v.size(); ++i)
            if (v[i] != v[i - 1] && v[i] >= 0 && v[i - 1] >= 0) return true;
        return false;
    }
}

std::vector<DetectedInstrument> detectInstruments (const SidLog& log, const SidTune& tune, int maxInstruments)
{
    std::vector<DetectedInstrument> out;
    if (! log.ok) return out;
    const auto& F = log.frames;
    const int nFrames = (int) F.size();

    // outSIDer plays up to 4 steps per frame: faster songs are sampled every n-th call
    const int stride = std::max (1, (log.speedFactor + 3) / 4);
    const int hrCalls = 4 * log.speedFactor;            // longest hard restart: 4 frames
    std::vector<Occurrence> occ;
    for (int v = 0; v < 3; ++v)
    {
        const int cr = v * 7 + 4;
        bool gate = false, test = false;
        std::vector<int> starts;
        for (int f = 0; f < nFrames; ++f)
            for (const auto& w : F[(size_t) f].writes)
                if (w.first == cr)
                {
                    const bool g = w.second & 1, t = (w.second & 8) != 0;
                    if (g && ! gate)
                    {
                        if (starts.empty() || starts.back() != f) starts.push_back (f);
                    }
                    else if (g && test && ! t)
                    {
                        // test bit released while the gate is on: a new note, unless it only ends
                        // the hard restart of a note that just started (gate + test, then the wave)
                        if (starts.empty() || f - starts.back() > hrCalls) starts.push_back (f);
                    }
                    gate = g; test = t;
                }

        for (size_t s = 0; s < starts.size(); ++s)
        {
            const int f0 = starts[s];
            const int fEnd = s + 1 < starts.size() ? starts[s + 1] : nFrames;
            const int window = std::min (fEnd - f0, 256);
            if (window < 1) continue;

            // skip leading hard-restart frames (test bit)
            int k0 = 0;
            while (k0 < std::min (window - 1, hrCalls) && (F[(size_t) (f0 + k0)].regs[(size_t) cr] & 0x08)) ++k0;

            Occurrence o;
            o.voice = v;
            o.frame = f0;
            {
                int k = 1;
                while (f0 + k < fEnd && (F[(size_t) (f0 + k)].regs[(size_t) cr] & 1)) ++k;
                o.length = k;
            }
            const auto& r0 = F[(size_t) (f0 + k0)].regs;
            o.ad = r0[(size_t) (v * 7 + 5)];
            o.sr = r0[(size_t) (v * 7 + 6)];
            o.routed = (r0[23] >> v) & 1;
            o.res = r0[23] >> 4;
            o.mode = r0[24] & 0x70;
            const int f0reg = r0[(size_t) (v * 7)] | (r0[(size_t) (v * 7 + 1)] << 8);
            o.base = freqToSemis (f0reg, log.clockHz);

            int afterGate = -1;                                // frames taken after an early gate off
            for (int k = k0; k < window; k += stride)
            {
                const auto& r = F[(size_t) (f0 + k)].regs;
                const int ctrl = r[(size_t) cr];
                if (! (ctrl & 1) && afterGate < 0)
                {
                    // gate off: a melodic note ends here (its length belongs to the song);
                    // a drum switches the gate off within a few frames as part of its sound
                    bool drumLike = (ctrl & 0xf0) != (o.ctrl.empty() ? 0 : (o.ctrl.back() & 0xf0));
                    for (int c : o.ctrl) drumLike = drumLike || (c & 0x80) != 0;
                    if (o.gateFrames >= 6 || ! drumLike) break;   // (counted in steps)
                    afterGate = 0;
                }
                if (afterGate >= 0 && (afterGate += stride) > 8 * stride) break;
                if (afterGate < 0) ++o.gateFrames;
                if ((int) o.ctrl.size() < kMaxSteps)
                {
                    const int fr = r[(size_t) (v * 7)] | (r[(size_t) (v * 7 + 1)] << 8);
                    const double semis = freqToSemis (fr, log.clockHz);
                    o.ctrl.push_back (ctrl);
                    o.absS.push_back (semis);
                    o.rel.push_back (0.0);
                }
            }
            if (o.ctrl.empty())                                // very short note: take its first frame
            {
                o.ctrl.push_back (r0[(size_t) cr] | 1);
                o.absS.push_back (o.base);
                o.rel.push_back (0.0);
            }
            for (int k = k0; k < window; k += stride)
            {
                const auto& r = F[(size_t) (f0 + k)].regs;
                const int ctrl = r[(size_t) cr];
                if ((ctrl & 0x01) && (ctrl & 0x06))
                {
                    const int m  = (v + 2) % 3;
                    const int fc = r[(size_t) (v * 7)] | (r[(size_t) (v * 7 + 1)] << 8);
                    const int fm = r[(size_t) (m * 7)] | (r[(size_t) (m * 7 + 1)] << 8);
                    if (fc > 0 && fm > 0) o.modOffsets.push_back (freqToSemis (fm, log.clockHz));
                }
                o.pw.push_back (r[(size_t) (v * 7 + 2)] | ((r[(size_t) (v * 7 + 3)] & 0x0f) << 8));
                o.cutoff.push_back ((r[21] & 7) | (r[22] << 3));
            }
            bool audible = false;                              // only gate/test, no waveform: skip
            for (int c : o.ctrl) audible = audible || (c & 0xf0) != 0;
            if (audible) occ.push_back (std::move (o));
        }
    }

    // stage 1: same envelope, routing and waveform program
    // (a shorter note that plays only the start of a longer program joins that program)
    std::map<std::string, std::vector<int>> waveGroups;
    {
        auto header = [] (const Occurrence& o)
        {
            return std::to_string (o.ad) + ',' + std::to_string (o.sr) + ',' + (o.routed ? "1" : "0");
        };
        auto program = [] (const Occurrence& o)
        {
            std::vector<int> c;
            for (size_t i = 0; i < std::min<size_t> (o.ctrl.size(), 16) && (o.ctrl[i] & 1); ++i) c.push_back (o.ctrl[i]);
            if (c.empty() && ! o.ctrl.empty()) c.push_back (o.ctrl[0]);
            while (c.size() > 1 && c.back() == c[c.size() - 2]) c.pop_back();
            return c;
        };
        std::vector<int> order ((size_t) occ.size());
        for (int i = 0; i < (int) occ.size(); ++i) order[(size_t) i] = i;
        std::stable_sort (order.begin(), order.end(), [&] (int a, int b)
                          { return program (occ[(size_t) a]).size() > program (occ[(size_t) b]).size(); });
        struct Prog { std::string head; std::vector<int> ctrl; std::string key; };
        std::vector<Prog> progs;
        for (int i : order)
        {
            const auto& o = occ[(size_t) i];
            const auto h = header (o);
            const auto c = program (o);
            const Prog* best = nullptr;
            for (const auto& pr : progs)
                if (pr.head == h && pr.ctrl.size() >= c.size() && std::equal (c.begin(), c.end(), pr.ctrl.begin())
                    && (best == nullptr || waveGroups[pr.key].size() > waveGroups[best->key].size()))
                    best = &pr;
            if (best == nullptr)
            {
                progs.push_back ({ h, c, waveKey (o) });
                best = &progs.back();
            }
            waveGroups[best->key].push_back (i);
        }
    }

    // stage 2: per step, a pitch that never changes between uses is absolute (drums,
    // noise hits); the first other step follows the played note (reference), and the
    // remaining steps are relative to it. Different relative patterns (e.g. chord
    // arpeggios) are different instruments.
    struct G { std::vector<int> idx; std::vector<bool> stepAbs; size_t ref = 0; bool allAbs = false; };
    std::vector<G> gs;
    for (auto& [key, idx] : waveGroups)
    {
        size_t steps = 0;
        for (int i : idx) steps = std::max (steps, occ[(size_t) i].absS.size());
        std::vector<bool> stepAbs (steps, false);
        for (size_t st = 0; st < steps; ++st)
        {
            double lo = 1e9, hi = -1e9; int n = 0;
            for (int i : idx)
            {
                const auto& q = occ[(size_t) i];
                if (st >= q.absS.size()) continue;
                lo = std::min (lo, q.absS[st]); hi = std::max (hi, q.absS[st]); ++n;
            }
            if (idx.size() >= 2) stepAbs[st] = n >= 2 && n * 2 >= (int) idx.size() && hi - lo < 0.5;
            else                 stepAbs[st] = (occ[(size_t) idx[0]].ctrl[st] & 0x80) != 0;   // one use: noise only
        }
        size_t ref = 0;
        while (ref < steps && stepAbs[ref]) ++ref;
        const bool allAbs = ref >= steps;
        if (allAbs && idx.size() < 2) { stepAbs.assign (steps, false); ref = 0; }

        // relative pitch pattern of the first steps; short notes join a longer pattern they start
        auto pattern = [&] (const Occurrence& q)
        {
            std::vector<int> pt;
            if (allAbs) return pt;
            for (size_t st = 0; st < q.rel.size() && st < 6; ++st)
                pt.push_back (st < stepAbs.size() && stepAbs[st] ? 999
                                                               : (int) std::lround (std::abs (q.rel[st]) < 0.6 ? 0.0 : q.rel[st]));
            return pt;
        };
        for (int i : idx)
        {
            auto& q = occ[(size_t) i];
            const double base = (ref < q.absS.size() && ! allAbs) ? q.absS[ref] : (q.absS.empty() ? 0.0 : q.absS[0]);
            q.base = base;
            for (size_t st = 0; st < q.absS.size(); ++st)
                q.rel[st] = q.absS[st] >= 0 && base >= 0 ? q.absS[st] - base : 0.0;
        }
        std::vector<int> byLen (idx);
        std::stable_sort (byLen.begin(), byLen.end(), [&] (int x, int y)
                          { return occ[(size_t) x].rel.size() > occ[(size_t) y].rel.size(); });
        std::vector<std::pair<std::vector<int>, std::vector<int>>> sub;   // pattern -> members
        for (int i : byLen)
        {
            const auto pt = pattern (occ[(size_t) i]);
            int best = -1;
            for (int j = 0; j < (int) sub.size(); ++j)
            {
                const auto& sp = sub[(size_t) j].first;
                if (sp.size() >= pt.size() && std::equal (pt.begin(), pt.end(), sp.begin())
                    && (best < 0 || sub[(size_t) j].second.size() > sub[(size_t) best].second.size()))
                    best = j;
            }
            if (best < 0) { sub.push_back ({ pt, {} }); best = (int) sub.size() - 1; }
            sub[(size_t) best].second.push_back (i);
        }
        for (auto& [pt, idx2] : sub)
            gs.push_back ({ idx2, stepAbs, ref, allAbs && idx.size() >= 2 });
    }
    std::sort (gs.begin(), gs.end(), [&] (const G& a, const G& b)
    {
        if (a.idx.size() != b.idx.size()) return a.idx.size() > b.idx.size();
        return occ[(size_t) a.idx[0]].frame < occ[(size_t) b.idx[0]].frame;
    });

    int number = 0;
    for (const auto& g : gs)
    {
        if ((int) out.size() >= maxInstruments) break;
        // representative: the longest held note of the group
        int rep = g.idx[0];
        for (int i : g.idx) if (occ[(size_t) i].gateFrames > occ[(size_t) rep].gateFrames) rep = i;
        const auto& o = occ[(size_t) rep];

        const bool absolute = g.allAbs;
        std::vector<bool> stepAbs = g.stepAbs;
        stepAbs.resize (o.ctrl.size(), false);

        DetectedInstrument di;
        auto& r = di.data;
        r.ok = true;
        r.format = "SID";
        auto& in = r.inst;
        in.attack = o.ad >> 4; in.decay = o.ad & 15; in.sustain = o.sr >> 4; in.release = o.sr & 15;
        in.seqSpeed = 1;

        // vibrato instead of steps when the pitch only wobbles a little
        double maxDev = 0.0;
        for (double x : o.rel) maxDev = std::max (maxDev, std::abs (x));
        const bool vibrato = maxDev > 0.04 && maxDev < 0.95 && o.rel.size() >= 8;
        if (vibrato)
        {
            int delay = 0, changes = 0;
            while (delay < (int) o.rel.size() && std::abs (o.rel[(size_t) delay]) < 0.02) ++delay;
            for (size_t i = 2; i < o.rel.size(); ++i)
                if ((o.rel[i] - o.rel[i - 1]) * (o.rel[i - 1] - o.rel[i - 2]) < 0) ++changes;
            in.vibDepth = (float) std::min (100.0, maxDev * 100.0);
            in.vibSpeed = clampi (changes > 0 ? (int) (2 * (o.rel.size() - (size_t) delay) / (size_t) changes) : 8, 2, 64);
            in.vibDelay = clampi (delay, 0, 100);
        }

        std::vector<Step> st;
        for (size_t i = 0; i < o.ctrl.size(); ++i)
        {
            Step s;
            applyControlByte (s, o.ctrl[i]);
            if (stepAbs[i])
            {
                s.absNote = true;
                s.note = (int8_t) clampi ((int) std::lround (o.absS[i] >= 0 ? o.absS[i] : 60.0), 0, 127);
            }
            else
            {
                s.absNote = false;
                s.note = (int8_t) (vibrato ? 0 : clampi ((int) std::lround (o.rel[i]), -48, 48));
            }
            st.push_back (s);
        }
        r.seq.loop = findLoop (st);
        r.seq.steps = st;

        // ring / sync: the most common distance of the modulating voice in the song
        {
            std::map<int, std::pair<int, double>> bins;      // semitone -> count, sum of cents
            for (int i : g.idx)
                for (double modPitch : occ[(size_t) i].modOffsets)
                {
                    const double off = modPitch - occ[(size_t) i].base;   // distance to the played note
                    const int st = (int) std::lround (off);
                    auto& b = bins[st];
                    ++b.first;
                    b.second += (off - st) * 100.0;
                }
            if (! bins.empty())
            {
                auto best = bins.begin();
                for (auto it = bins.begin(); it != bins.end(); ++it)
                    if (it->second.first > best->second.first) best = it;
                r.needsModulator = true;
                r.modTranspose = clampi (best->first, -36, 36);
                r.modDetune = (float) std::max (-50.0, std::min (50.0, best->second.second / best->second.first));
            }
        }

        r.usesFilter = o.routed;
        in.filter = o.routed;
        r.cutoff = o.cutoff.empty() ? 1024 : o.cutoff[0];
        r.resonance = o.res;
        r.lp = (o.mode & 0x10) != 0; r.bp = (o.mode & 0x20) != 0; r.hp = (o.mode & 0x40) != 0;
        finishPrograms (r, o.pw, keepsChanging (o.pw), o.routed ? &o.cutoff : nullptr, keepsChanging (o.cutoff), 1);

        // name: number, waveforms of the first steps, voice
        std::string waves;
        int lastWave = -1;
        for (size_t i = 0; i < std::min<size_t> (o.ctrl.size(), 4); ++i)
        {
            const int w = (o.ctrl[i] >> 4) & 0x0f;
            if (w == lastWave || w == 0) continue;
            if (! waves.empty()) waves += ">";
            waves += waveName (o.ctrl[i]);
            lastWave = w;
        }
        char buf[96];
        std::snprintf (buf, sizeof (buf), "%02d %s%s", ++number, waves.empty() ? "Sound" : waves.c_str(), absolute ? " (drum)" : "");
        r.name = buf;

        di.voice = o.voice;
        di.uses = (int) g.idx.size();
        di.firstFrame = occ[(size_t) g.idx[0]].frame;
        for (int i : g.idx) di.firstFrame = std::min (di.firstFrame, occ[(size_t) i].frame);
        di.firstSeconds = di.firstFrame / log.callsPerSecond;
        for (int i : g.idx)
        {
            const auto& q = occ[(size_t) i];
            SidNote n;
            n.voice = q.voice; n.frame = q.frame; n.length = std::max (1, q.length);
            const double pitch = absolute ? 60.0 : q.base;
            n.note = clampi ((int) std::lround (pitch >= 0 ? pitch : 60.0), 0, 127);
            di.notes.push_back (n);
        }
        di.absolutePitch = absolute;
        out.push_back (std::move (di));
    }
    (void) tune;
    return out;
}

// ============================================================================ MIDI
std::vector<uint8_t> writeMidiFile (const SidLog& log, const std::vector<DetectedInstrument>& sounds,
                                    const std::string& title, double* bpmOut, const std::vector<int>* programOf)
{
    auto programFor = [&] (int sound)
    {
        if (programOf != nullptr && sound < (int) programOf->size() && (*programOf)[(size_t) sound] >= 0)
            return (*programOf)[(size_t) sound];
        return sound;
    };
    struct Ev { int voice, frame, length, note, sound; };
    std::vector<Ev> evs;
    for (int si = 0; si < (int) sounds.size(); ++si)
        for (const auto& n : sounds[(size_t) si].notes)
            evs.push_back ({ n.voice, n.frame, n.length, n.note, si });
    std::sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b)
               { return a.frame != b.frame ? a.frame < b.frame : a.voice < b.voice; });

    // grid: player calls per 16th note, the step that most note starts sit on
    // grid: player calls per 16th note. Take the coarsest step that nearly all note starts
    // sit on, as long as the tempo stays at 80 BPM or faster; else the best-fitting step.
    int grid = 6 * std::max (1, log.speedFactor);
    int phase = 0;
    {
        // only starts that are not a quick retrigger (echo / double hit) of the voice's last note
        std::vector<int> starts;
        int lastOn[3] = { -1000000, -1000000, -1000000 };
        const int minGap = 3 * std::max (1, log.speedFactor);
        for (const auto& e : evs)
        {
            if (e.frame - lastOn[e.voice] >= minGap) starts.push_back (e.frame);
            lastOn[e.voice] = e.frame;
        }
        int bestFit = grid; double bestScore = -1.0; int coarse = -1;
        for (int gsz = std::max (1, log.speedFactor); ! starts.empty() && gsz <= 16 * std::max (1, log.speedFactor); ++gsz)
        {
            std::vector<int> perPhase ((size_t) gsz, 0);
            for (int f : starts) ++perPhase[(size_t) (f % gsz)];
            const int hit = *std::max_element (perPhase.begin(), perPhase.end());
            const double score = (double) hit / (double) starts.size();
            const double bpmHere = 60.0 / (gsz / log.callsPerSecond * 4.0);
            if (score > bestScore + 1e-9) { bestScore = score; bestFit = gsz; }
            if (score >= 0.9 && bpmHere >= 80.0) coarse = gsz;
        }
        grid = coarse > 0 ? coarse : bestFit;
        std::vector<int> perPhase ((size_t) grid, 0);
        for (int f : starts) ++perPhase[(size_t) (f % grid)];
        phase = (int) (std::max_element (perPhase.begin(), perPhase.end()) - perPhase.begin());
    }
    constexpr int ppq = 480, ticks16 = ppq / 4;
    const double secondsPer16 = grid / log.callsPerSecond;
    const double bpm = 60.0 / (secondsPer16 * 4.0);
    if (bpmOut != nullptr) *bpmOut = bpm;
    // notes on the grid, after one bar of lead-in
    auto tickOf = [&] (int frame)
    {
        return (uint32_t) std::max (0L, std::lround ((double) (frame - phase) * ticks16 / grid) + 16L * ticks16);
    };

    auto varLen = [] (std::vector<uint8_t>& v, uint32_t x)
    {
        uint8_t buf[5]; int n = 0;
        buf[n++] = (uint8_t) (x & 0x7f);
        while ((x >>= 7) != 0) buf[n++] = (uint8_t) (0x80 | (x & 0x7f));
        while (n > 0) v.push_back (buf[--n]);
    };
    auto be32 = [] (std::vector<uint8_t>& v, uint32_t x) { for (int i = 3; i >= 0; --i) v.push_back ((uint8_t) (x >> (i * 8))); };
    auto chunk = [&] (std::vector<uint8_t>& file, const std::vector<uint8_t>& body)
    {
        file.insert (file.end(), { 'M', 'T', 'r', 'k' });
        be32 (file, (uint32_t) body.size());
        file.insert (file.end(), body.begin(), body.end());
    };
    auto text = [&] (std::vector<uint8_t>& t, uint8_t type, const std::string& s)
    {
        varLen (t, 0); t.push_back (0xff); t.push_back (type); varLen (t, (uint32_t) s.size());
        t.insert (t.end(), s.begin(), s.end());
    };

    std::vector<uint8_t> file { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 4, (uint8_t) (ppq >> 8), (uint8_t) (ppq & 0xff) };

    std::vector<uint8_t> t0;
    text (t0, 0x03, title);
    const uint32_t usPerQ = (uint32_t) std::lround (60000000.0 / bpm);
    varLen (t0, 0); t0.insert (t0.end(), { 0xff, 0x51, 0x03, (uint8_t) (usPerQ >> 16), (uint8_t) (usPerQ >> 8), (uint8_t) usPerQ });
    varLen (t0, 0); t0.insert (t0.end(), { 0xff, 0x58, 0x04, 4, 2, 24, 8 });
    varLen (t0, 0); t0.insert (t0.end(), { 0xff, 0x2f, 0x00 });
    chunk (file, t0);

    for (int v = 0; v < 3; ++v)
    {
        struct Raw { uint32_t tick; int order; uint8_t a, b, c; int len; };
        std::vector<Raw> raw;
        std::vector<const Ev*> mine;
        for (const auto& e : evs) if (e.voice == v) mine.push_back (&e);
        int lastSound = -1;
        for (size_t i = 0; i < mine.size(); ++i)
        {
            const auto& e = *mine[i];
            const uint32_t on = tickOf (e.frame);
            uint32_t off = tickOf (e.frame + e.length);
            if (i + 1 < mine.size()) off = std::min (off, tickOf (mine[i + 1]->frame));
            if (off <= on) off = on + 1;
            const auto ch = (uint8_t) v;
            if (e.sound != lastSound && programFor (e.sound) < 32)
            {
                raw.push_back ({ on, 1, (uint8_t) (0xc0 | ch), (uint8_t) programFor (e.sound), 0, 2 });
                lastSound = e.sound;
            }
            raw.push_back ({ on, 2, (uint8_t) (0x90 | ch), (uint8_t) e.note, 100, 3 });
            raw.push_back ({ off, 0, (uint8_t) (0x80 | ch), (uint8_t) e.note, 0, 3 });
        }
        std::stable_sort (raw.begin(), raw.end(), [] (const Raw& a, const Raw& b)
                          { return a.tick != b.tick ? a.tick < b.tick : a.order < b.order; });
        std::vector<uint8_t> t;
        text (t, 0x03, "SID voice " + std::to_string (v + 1));
        uint32_t now = 0;
        for (const auto& r : raw)
        {
            varLen (t, r.tick - now); now = r.tick;
            t.push_back (r.a); t.push_back (r.b);
            if (r.len == 3) t.push_back (r.c);
        }
        varLen (t, 0); t.insert (t.end(), { 0xff, 0x2f, 0x00 });
        chunk (file, t);
    }
    return file;
}

// ============================================================================ render
std::vector<float> renderSidLog (const SidLog& log, bool chip6581, double sampleRate, int voiceMask)
{
    std::vector<float> out;
    if (! log.ok) return out;
    auto sidPtr = std::make_unique<reSIDfp::residfp>();
    auto& sid = *sidPtr;
    sid.setChipModel (chip6581 ? reSIDfp::MOS6581 : reSIDfp::CSG8580);
    sid.setSamplingParameters (log.clockHz, reSIDfp::RESAMPLE, sampleRate);
    sid.reset();

    const double cyclesPerFrame = log.clockHz / log.callsPerSecond;
    double frac = 0.0;
    std::vector<short> buf (8192);
    out.reserve ((size_t) (log.frames.size() * sampleRate / log.callsPerSecond) + 1024);
    for (const auto& f : log.frames)
    {
        for (const auto& w : f.writes)
        {
            const int v = w.first < 21 ? w.first / 7 : -1;
            uint8_t val = w.second;
            if (v >= 0 && ! ((voiceMask >> v) & 1) && w.first % 7 == 4) val = 0x08;   // muted voice: test bit, silent
            sid.write (w.first, val);
        }
        const double exact = cyclesPerFrame + frac;
        unsigned int cyc = (unsigned int) exact;
        frac = exact - cyc;
        while (cyc > 0)
        {
            const unsigned int chunk = std::min (cyc, 4000u);
            const int got = sid.clock (chunk, buf.data());
            for (int i = 0; i < got; ++i) out.push_back (buf[(size_t) i] * (1.0f / 32768.0f));
            cyc -= chunk;
        }
    }
    return out;
}

} // namespace bk

#include "Importer.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace bk
{
namespace
{
    constexpr int kSimFrames = 256;   // frames simulated for pulse / filter programs
    constexpr int kNoValue   = -1;

    // ---------------------------------------------------------------- helpers
    int clampi (int v, int lo, int hi) { return std::max (lo, std::min (hi, v)); }

    // tracker note index (0 = C-0) -> MIDI note (C-0 = 12)
    int trackerToMidi (int n) { return clampi (n + 12, 0, 127); }

    void applyControl (Step& s, int ctrl)
    {
        uint8_t wave = (uint8_t) ((ctrl >> 4) & 0x0f);
        if (! isValidWave (wave))
            wave = (wave & 0x08) ? 0x08 : (uint8_t) (wave & 0x07);   // noise combinations -> noise
        s.wave = wave;
        s.ring = (ctrl & 0x04) != 0;
        s.sync = (ctrl & 0x02) != 0;
        s.gate = (ctrl & 0x01) != 0;
    }

    void setRelative (Step& s, int semis) { s.absNote = false; s.note = (int8_t) clampi (semis, -48, 48); }
    void setAbsolute (Step& s, int midi)  { s.absNote = true;  s.note = (int8_t) clampi (midi, 0, 127); }

    std::string trimName (const char* p, size_t n)
    {
        std::string s;
        for (size_t i = 0; i < n && p[i] != 0; ++i)
        {
            char c = p[i];
            if (c >= 'a' && c <= 'z') { s += c; continue; }
            if (c < 32 || c > 126) c = ' ';
            s += c;
        }
        while (! s.empty() && s.back() == ' ') s.pop_back();
        while (! s.empty() && s.front() == ' ') s.erase (s.begin());
        return s;
    }

    // Result of running a pulse or filter program frame by frame.
    struct Sim
    {
        std::vector<int> v = std::vector<int> ((size_t) kSimFrames, kNoValue);
        bool loops = false;
    };

    // Sequence builder shared by both formats: rows push steps, jumps close the loop.
    struct SeqBuilder
    {
        std::vector<Step> steps;
        std::map<int, int> rowFirstStep;   // table row -> first step it produced
        int  loop = -1;
        Step cur;
        bool done = false;

        SeqBuilder() { cur.wave = 0; cur.gate = false; cur.note = 0; }

        void push()
        {
            if ((int) steps.size() >= kMaxSteps) { done = true; return; }
            steps.push_back (cur);
        }
        void mark (int row)
        {
            if (rowFirstStep.find (row) == rowFirstStep.end())
                rowFirstStep[row] = (int) steps.size();
        }
        // returns true if the jump closes a loop (builder is finished)
        bool jump (int row)
        {
            auto it = rowFirstStep.find (row);
            if (it == rowFirstStep.end()) return false;
            loop = it->second < (int) steps.size() ? it->second : -1;
            done = true;
            return true;
        }
    };

    // Turn the simulated pulse program into the instrument's PW settings or the pulse table.
    void finishPulse (ImportedInstrument& r, const Sim& pw, int framesPerStep)
    {
        auto& in = r.inst;
        int first = -1;
        for (int f = 0; f < kSimFrames; ++f) if (pw.v[(size_t) f] >= 0) { first = f; break; }
        if (first < 0) { in.pwStart = 2048; in.pwMode = PulseMode::Static; return; }

        std::vector<int> v (pw.v);
        for (int f = 0; f < first; ++f) v[(size_t) f] = v[(size_t) first];
        in.pwStart = v[0];
        in.pwMode  = PulseMode::Static;

        int lastChange = -1;
        for (int f = 1; f < kSimFrames; ++f) if (v[(size_t) f] != v[(size_t) f - 1]) lastChange = f;
        if (lastChange < 0) return;   // constant pulse width

        const int nSteps  = (int) r.seq.steps.size();
        const int covered = nSteps * framesPerStep;

        if (! pw.loops && lastChange < covered)
        {
            // one-shot pulse program: write it into the pulse table
            r.seq.pw.assign ((size_t) nSteps, -1);
            int prev = -1;
            for (int i = 0; i < nSteps; ++i)
            {
                const int val = v[(size_t) std::min (kSimFrames - 1, i * framesPerStep)];
                if (val != prev) r.seq.pw[(size_t) i] = val;
                prev = val;
            }
            return;
        }

        // continuous modulation: describe it with the PW modulation settings
        int lo = 4095, hi = 0, sum = 0, cnt = 0;
        bool up = false, down = false;
        for (int f = 1; f < kSimFrames; ++f)
        {
            const int d = v[(size_t) f] - v[(size_t) f - 1];
            lo = std::min (lo, v[(size_t) f]);
            hi = std::max (hi, v[(size_t) f]);
            if (d != 0 && std::abs (d) < 2048) { sum += std::abs (d); ++cnt; up |= d > 0; down |= d < 0; }
        }
        lo = std::min (lo, v[0]); hi = std::max (hi, v[0]);
        in.pwMode  = (up && down) ? PulseMode::PingPong : PulseMode::Rising;
        in.pwMin   = lo;
        in.pwMax   = std::max (hi, lo + 1);
        in.pwSpeed = clampi (cnt > 0 ? (int) std::lround ((double) sum / cnt) : 32, 1, 255);
    }

    void finishFilter (ImportedInstrument& r, const Sim& fc, int framesPerStep)
    {
        int first = -1;
        for (int f = 0; f < kSimFrames; ++f) if (fc.v[(size_t) f] >= 0) { first = f; break; }
        if (first < 0) return;   // filtered, but the program never sets a cutoff

        std::vector<int> v (fc.v);
        for (int f = 0; f < first; ++f) v[(size_t) f] = v[(size_t) first];
        r.cutoff = v[0];

        bool changes = false;
        for (int f = 1; f < kSimFrames; ++f) changes |= v[(size_t) f] != v[(size_t) f - 1];
        if (! changes) return;

        const int nSteps = (int) r.seq.steps.size();
        r.seq.cutoff.assign ((size_t) nSteps, -1);
        int prev = -1;
        for (int i = 0; i < nSteps; ++i)
        {
            const int val = v[(size_t) std::min (kSimFrames - 1, i * framesPerStep)];
            if (val != prev) r.seq.cutoff[(size_t) i] = val;
            prev = val;
        }
    }

    int lastChangeOf (const Sim& s)
    {
        int last = -1;
        for (int f = 1; f < kSimFrames; ++f)
            if (s.v[(size_t) f] != s.v[(size_t) f - 1] && s.v[(size_t) f - 1] >= 0) last = f;
        return last;
    }

    // One-shot pulse/filter programs often run longer than a short (looping) wave
    // program. Repeat the loop body (or hold the last step) so the per-step tables
    // can carry the whole program, as long as it fits into the 32 steps.
    void finishAll (ImportedInstrument& r, const Sim& pw, const Sim* fc, int fps)
    {
        int need = 0;
        if (! pw.loops) need = std::max (need, lastChangeOf (pw) + 1);
        if (fc != nullptr && ! fc->loops) need = std::max (need, lastChangeOf (*fc) + 1);

        auto& st = r.seq.steps;
        if ((int) st.size() * fps < need)
        {
            const int needSteps = (need + fps - 1) / fps;
            if (r.seq.loop >= 0)
            {
                const std::vector<Step> body (st.begin() + r.seq.loop, st.end());
                const int L = (int) body.size();
                const int copies = (needSteps - (int) st.size() + L - 1) / L;
                if ((int) st.size() + copies * L <= kMaxSteps)
                {
                    for (int c = 0; c < copies; ++c) st.insert (st.end(), body.begin(), body.end());
                    r.seq.loop = (int) st.size() - L;
                }
            }
            else if (needSteps <= kMaxSteps)
            {
                const Step last = st.back();
                while ((int) st.size() < needSteps) st.push_back (last);
            }
        }

        finishPulse (r, pw, fps);
        if (fc != nullptr) finishFilter (r, *fc, fps);
    }

    // ===================================================================== GoatTracker
    struct GtTable { std::vector<uint8_t> l, r; };

    ImportedInstrument importGoat (const std::vector<uint8_t>& d)
    {
        ImportedInstrument res;
        res.format = "GoatTracker";
        if (d.size() < 29 || ! (d[0] == 'G' && d[1] == 'T' && d[2] == 'I' && (d[3] >= '2' && d[3] <= '5')))
        {
            res.error = "Not a GoatTracker 2 instrument (GTI2-GTI5 header missing).";
            return res;
        }

        const uint8_t ad = d[4], sr = d[5];
        const bool v2 = d[3] == '2';                 // GTI2: 3 tables, vibrato as a parameter byte
        const uint8_t vibDelay = v2 ? d[9] : d[10];
        res.name = trimName ((const char*) &d[13], 16);

        // tables follow: wave, pulse, filter, speed
        GtTable t[4];
        size_t pos = 29;
        for (int c = 0; c < (v2 ? 3 : 4); ++c)
        {
            if (pos >= d.size()) break;
            const int n = d[pos++];
            if (pos + (size_t) n * 2 > d.size()) { res.error = "The instrument file is truncated."; return res; }
            t[c].l.assign (d.begin() + (long) pos, d.begin() + (long) pos + n);
            t[c].r.assign (d.begin() + (long) pos + n, d.begin() + (long) pos + 2 * n);
            pos += (size_t) n * 2;
        }
        // The saved tables start at the instrument's pointers, jump targets are relative to them.
        const uint8_t optr[3] = { d[6], d[7], d[8] };
        auto jumpRow = [&optr] (int table, int target) { return target == 0 ? 0 : target - optr[table] + 1; };

        auto& in = res.inst;
        in.attack = ad >> 4; in.decay = ad & 15; in.sustain = sr >> 4; in.release = sr & 15;
        in.seqSpeed = 1;

        // ---- wavetable -> steps
        SeqBuilder b;
        const auto& wt = t[0];
        int row = wt.l.empty() ? 0 : 1;
        for (int guard = 0; guard < 512 && ! b.done && row >= 1 && row <= (int) wt.l.size(); ++guard)
        {
            const int L = wt.l[(size_t) row - 1], R = wt.r[(size_t) row - 1];
            if (L == 0xff)
            {
                const int target = jumpRow (0, R);
                if (target <= 0 || b.jump (target)) break;
                row = target;
                continue;
            }
            b.mark (row);

            auto applyNote = [&b] (int r)
            {
                if (r <= 0x5f)      setRelative (b.cur, r);
                else if (r <= 0x7f) setRelative (b.cur, r - 0x80);
                else if (r >= 0x81 && r <= 0xdf) setAbsolute (b.cur, trackerToMidi (r - 0x80));
                // 0x80: keep frequency
            };

            if (L >= 0x01 && L <= 0x0f)            // delay, then the note of this row
            {
                for (int k = 0; k < L; ++k) b.push();
                applyNote (R);
                b.push();
            }
            else if (L >= 0x10 && L <= 0xdf) { applyControl (b.cur, L); applyNote (R); b.push(); }
            else if (L == 0x00)              { applyNote (R); b.push(); }
            else if (L >= 0xe0 && L <= 0xef) { applyControl (b.cur, L & 0x0f); applyNote (R); b.push(); }
            else                             { b.push(); }   // pattern command: no wave/note change this frame
            ++row;
        }
        if (b.steps.empty()) { Step s; s.wave = 0; s.gate = true; b.steps.push_back (s); }
        res.seq.steps = b.steps;
        res.seq.loop  = b.loop;

        // ---- pulse table
        Sim pw;
        {
            const auto& pt = t[1];
            int r = pt.l.empty() ? 0 : 1, cnt = 0, val = -1;
            for (int f = 0; f < kSimFrames && r >= 1 && r <= (int) pt.l.size(); ++f)
            {
                for (int g = 0; g < 4; ++g)   // follow jumps within the same frame
                {
                    if (pt.l[(size_t) r - 1] != 0xff) break;
                    const int target = jumpRow (1, pt.r[(size_t) r - 1]);
                    if (target <= 0) { r = 0; break; }
                    pw.loops = true;
                    r = target;
                }
                if (r < 1 || r > (int) pt.l.size()) { pw.v[(size_t) f] = val; for (int k = f; k < kSimFrames; ++k) pw.v[(size_t) k] = val; break; }
                const int L = pt.l[(size_t) r - 1], R = pt.r[(size_t) r - 1];
                if (L >= 0x80) { val = ((L & 0x0f) << 8) | R; ++r; cnt = 0; }
                else
                {
                    if (val < 0) val = 2048;
                    val = (val + (int8_t) R) & 0xfff;
                    if (++cnt >= L) { ++r; cnt = 0; }
                }
                pw.v[(size_t) f] = val;
            }
            // a stopped program keeps its last value
            for (int f = 1; f < kSimFrames; ++f) if (pw.v[(size_t) f] < 0) pw.v[(size_t) f] = pw.v[(size_t) f - 1];
        }
        // ---- filter table
        Sim fc;
        {
            const auto& ft = t[2];
            if (! ft.l.empty())
            {
                int r = 1, cnt = 0, val = -1;
                bool paramsSeen = false;
                for (int f = 0; f < kSimFrames && r >= 1 && r <= (int) ft.l.size(); ++f)
                {
                    for (int g = 0; g < 4; ++g)
                    {
                        if (ft.l[(size_t) r - 1] != 0xff) break;
                        const int target = jumpRow (2, ft.r[(size_t) r - 1]);
                        if (target <= 0) { r = 0; break; }
                        fc.loops = true;
                        r = target;
                    }
                    if (r < 1 || r > (int) ft.l.size()) break;
                    int L = ft.l[(size_t) r - 1], R = ft.r[(size_t) r - 1];
                    if (L >= 0x80)
                    {
                        if (! paramsSeen)
                        {
                            paramsSeen = true;
                            res.lp = (L & 0x10) != 0; res.bp = (L & 0x20) != 0; res.hp = (L & 0x40) != 0;
                            res.resonance = R >> 4;
                            res.usesFilter = (R & 0x0f) != 0;
                        }
                        ++r;
                        // "set cutoff" directly below runs in the same frame
                        if (r >= 1 && r <= (int) ft.l.size() && ft.l[(size_t) r - 1] == 0x00) { val = ft.r[(size_t) r - 1] << 3; ++r; }
                    }
                    else if (L == 0x00) { val = R << 3; ++r; }
                    else
                    {
                        if (val < 0) val = 1024;
                        val = clampi (val + (int8_t) R * 8, 0, 2047);
                        if (++cnt >= L) { ++r; cnt = 0; }
                    }
                    fc.v[(size_t) f] = val;
                }
                for (int f = 1; f < kSimFrames; ++f) if (fc.v[(size_t) f] < 0) fc.v[(size_t) f] = fc.v[(size_t) f - 1];
                if (! paramsSeen) res.usesFilter = true;   // cutoff-only program: the instrument is meant to be filtered
            }
        }
        finishAll (res, pw, res.usesFilter ? &fc : nullptr, 1);
        in.filter = res.usesFilter;

        // ---- vibrato from the first speedtable row
        if (v2 && d[10] != 0)
        {
            t[3].l = { (uint8_t) (d[10] >> 4) };
            t[3].r = { (uint8_t) ((d[10] & 0x0f) << 4) };
        }
        if (! t[3].l.empty() && vibDelay > 0)
        {
            const int speed = t[3].l[0] & 0x7f, depth = t[3].r[0];
            if (speed > 0 && depth > 0)
            {
                const double amp = depth * speed / 2.0;                       // frequency units at C-4
                in.vibDepth = (float) std::min (100.0, 1200.0 * std::log2 (1.0 + amp / 4455.0));
                in.vibSpeed = clampi (speed * 2, 2, 64);
                in.vibDelay = clampi (vibDelay, 0, 100);
            }
        }

        res.ok = true;
        return res;
    }

    // ===================================================================== SID-Wizard
    ImportedInstrument importWizard (const std::vector<uint8_t>& file)
    {
        ImportedInstrument res;
        res.format = "SID-Wizard";
        // 2 header bytes, the instrument (its last byte is its own size), 8 name characters
        if (file.size() < 2 + 0x10 + 1 + 8)
        {
            res.error = "Not a SID-Wizard instrument (file too short).";
            return res;
        }
        std::vector<uint8_t> d (file.begin() + 2, file.end());
        const int size = (int) d.size() - 8 - 1;
        if (d[(size_t) size] != size || size < 0x10)
        {
            res.error = "Not a SID-Wizard instrument (unexpected layout).";
            return res;
        }
        res.name = trimName ((const char*) &d[(size_t) size + 1], 8);
        d.resize ((size_t) size + 1);
        d[(size_t) size] = 0xff;                 // restore the table end signal
        auto at = [&d] (int i) -> int { return (i >= 0 && i < (int) d.size()) ? d[(size_t) i] : 0xff; };

        auto& in = res.inst;
        in.attack = at (3) >> 4; in.decay = at (3) & 15; in.sustain = at (4) >> 4; in.release = at (4) & 15;
        in.transpose = clampi ((int8_t) at (9), -36, 36);
        const int framesPerStep = clampi ((at (7) & 0x3f) + 1, 1, 16);
        in.seqSpeed = framesPerStep;

        // ---- WF/ARP table: rows of 3 bytes (waveform, arpeggio, detune) from offset $10
        SeqBuilder b;
        int o = 0x10;
        for (int guard = 0; guard < 512 && ! b.done && o < (int) d.size(); ++guard)
        {
            const int wf = at (o);
            if (wf == 0xff) break;
            if (wf == 0xfe)
            {
                const int target = at (o + 1);
                if (target >= 0x80 || target == o || b.jump (target)) break;
                o = target;
                continue;
            }
            b.mark (o);
            const int arp = at (o + 1);
            if (arp <= 0x5f)                    setRelative (b.cur, arp);
            else if (arp == 0x7f)               setRelative (b.cur, 0);            // chord: the chord table is not part of the file
            else if (arp >= 0x81 && arp <= 0xdf) setAbsolute (b.cur, trackerToMidi (arp & 0x7f));
            else if (arp >= 0xe0)               setRelative (b.cur, (int8_t) arp);
            // 0x80 = NOP

            int frames = framesPerStep;
            if (wf < 0x10) frames = wf + 1;     // repeat row: waveform unchanged
            else applyControl (b.cur, wf);
            const int n = std::max (1, (int) std::lround ((double) frames / framesPerStep));
            for (int k = 0; k < n; ++k) b.push();
            o += 3;
        }
        if (b.steps.empty()) { Step s; s.wave = 0; s.gate = true; b.steps.push_back (s); }
        res.seq.steps = b.steps;
        res.seq.loop  = b.loop;

        // ---- pulse and filter programs (rows of 3 bytes)
        auto runProgram = [&at] (int start, bool filter, Sim& sim, ImportedInstrument& r)
        {
            int o = start, cnt = 0, val = -1;
            bool paramsSeen = false;
            for (int f = 0; f < kSimFrames; ++f)
            {
                for (int g = 0; g < 4; ++g)
                {
                    if (at (o) != 0xfe) break;
                    const int target = at (o + 1);
                    if (target == o || target >= 0x80) { o = -1; break; }
                    sim.loops = true;
                    o = target;
                }
                const int b0 = o < 0 ? 0xff : at (o), b1 = at (o + 1);
                if (b0 == 0xff || o < 0) { sim.v[(size_t) f] = val; continue; }
                if (b0 >= 0x80)
                {
                    if (filter)
                    {
                        if (! paramsSeen)
                        {
                            paramsSeen = true;
                            const int band = (b0 >> 4) & 7;
                            r.lp = (band & 1) != 0; r.bp = (band & 2) != 0; r.hp = (band & 4) != 0;
                            r.resonance = b0 & 0x0f;
                        }
                        val = b1 << 3;
                    }
                    else val = ((b0 & 0x0f) << 8) | b1;
                    o += 3; cnt = 0;
                }
                else
                {
                    if (val < 0) val = filter ? 1024 : 2048;
                    if (cnt >= b0) { o += 3; cnt = 0; }
                    else
                    {
                        ++cnt;
                        val = filter ? clampi (val + (int8_t) b1, 0, 2047) : ((val + (int8_t) b1) & 0xfff);
                    }
                }
                sim.v[(size_t) f] = val;
            }
            for (int f = 1; f < kSimFrames; ++f) if (sim.v[(size_t) f] < 0) sim.v[(size_t) f] = sim.v[(size_t) f - 1];
        };

        Sim pw, fc;
        if (const int p = at (0x0a); p > 0 && at (p) != 0xff) runProgram (p, false, pw, res);
        if (const int p = at (0x0b); p > 0 && at (p) != 0xff)
        {
            res.usesFilter = true;
            runProgram (p, true, fc, res);
        }
        finishAll (res, pw, res.usesFilter ? &fc : nullptr, framesPerStep);
        in.filter = res.usesFilter;

        // ---- vibrato: amplitude in the high nibble, rate in the low nibble
        if (const int vib = at (5); (vib >> 4) > 0)
        {
            in.vibDepth = (float) std::min (100, (vib >> 4) * 6);
            in.vibSpeed = clampi (2 * (16 - (vib & 0x0f)), 2, 64);
            in.vibDelay = clampi (at (6), 0, 100);
        }

        res.ok = true;
        return res;
    }
}

void finishPrograms (ImportedInstrument& r, const std::vector<int>& pw, bool pwLoops,
                     const std::vector<int>* cutoff, bool cutoffLoops, int framesPerStep)
{
    auto toSim = [] (const std::vector<int>& v, bool loops)
    {
        Sim sim;
        sim.loops = loops;
        int last = kNoValue;
        for (int f = 0; f < kSimFrames; ++f)
        {
            if (f < (int) v.size() && v[(size_t) f] >= 0) last = v[(size_t) f];
            sim.v[(size_t) f] = last;
        }
        return sim;
    };
    const Sim p = toSim (pw, pwLoops);
    if (cutoff != nullptr)
    {
        const Sim c = toSim (*cutoff, cutoffLoops);
        finishAll (r, p, &c, framesPerStep);
    }
    else
        finishAll (r, p, nullptr, framesPerStep);
}

void applyControlByte (Step& s, int ctrl) { applyControl (s, ctrl); }

ImportedInstrument importInstrument (const std::vector<uint8_t>& data, const std::string& ext)
{
    if (data.size() >= 4 && data[0] == 'G' && data[1] == 'T' && data[2] == 'I')
        return importGoat (data);
    if (ext == "swi")
        return importWizard (data);
    if (ext == "ins")
        return importGoat (data);

    ImportedInstrument r;
    r.error = "Unknown instrument format. Supported: GoatTracker (.ins) and SID-Wizard (.swi).";
    return r;
}

} // namespace bk

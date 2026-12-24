// outSIDer – SID synthesizer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The fields of a patch as one list, shared by the WebAssembly build and the preset
// exporter, so both agree on the order. X (name)
#pragma once
#include "Patch.h"
#include <type_traits>

#define BK_GLOBAL_FIELDS(X) \
    X (mode) X (linkVoices) X (legato) X (arpSpeed) X (is6581) X (ntsc) X (tickMul) X (filterChar) \
    X (cutoff) X (resonance) X (lp) X (bp) X (hp) X (filterSweep) X (fEnvAttack) X (fEnvDecay) \
    X (fEnvSustain) X (fEnvRelease) X (fEnvAmount) X (volume) X (hardRestart) X (bendRange) \
    X (outputGainDb) X (origNoise)

#define BK_INST_FIELDS(X) \
    X (enabled) X (attack) X (decay) X (sustain) X (release) X (transpose) X (detune) X (filter) \
    X (pwStart) X (pwMode) X (pwSpeed) X (pwMin) X (pwMax) X (vibDepth) X (vibSpeed) X (vibDelay) \
    X (glide) X (seqSpeed)

namespace bk::fields
{
    template <class T> inline void put (T& f, double v)
    {
        if constexpr (std::is_enum_v<T>)               f = (T) (int) v;
        else if constexpr (std::is_same_v<T, bool>)    f = v != 0.0;
        else if constexpr (std::is_floating_point_v<T>) f = (T) v;
        else                                            f = (T) (v < 0 ? v - 0.5 : v + 0.5);
    }
    template <class T> inline double get (const T& f)
    {
        if constexpr (std::is_enum_v<T>) return (double) (int) f;
        else return (double) f;
    }

    inline const char* const globalNames[] = {
#define BK_N(n) #n,
        BK_GLOBAL_FIELDS (BK_N)
    };
    inline const char* const instNames[] = {
        BK_INST_FIELDS (BK_N)
#undef BK_N
    };
    constexpr int numGlobal = (int) (sizeof (globalNames) / sizeof (globalNames[0]));
    constexpr int numInst   = (int) (sizeof (instNames) / sizeof (instNames[0]));

    inline void setGlobal (Global& g, int id, double v)
    {
        int i = 0;
#define BK_S(n) if (i++ == id) { put (g.n, v); return; }
        BK_GLOBAL_FIELDS (BK_S)
#undef BK_S
    }
    inline double getGlobal (const Global& g, int id)
    {
        int i = 0;
#define BK_G(n) if (i++ == id) return get (g.n);
        BK_GLOBAL_FIELDS (BK_G)
#undef BK_G
        return 0.0;
    }
    inline void setInst (Instrument& in, int id, double v)
    {
        int i = 0;
#define BK_S(n) if (i++ == id) { put (in.n, v); return; }
        BK_INST_FIELDS (BK_S)
#undef BK_S
    }
    inline double getInst (const Instrument& in, int id)
    {
        int i = 0;
#define BK_G(n) if (i++ == id) return get (in.n);
        BK_INST_FIELDS (BK_G)
#undef BK_G
        return 0.0;
    }
}

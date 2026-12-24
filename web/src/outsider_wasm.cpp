// outSIDer – SID synthesizer, WebAssembly entry points for the browser demo
// SPDX-License-Identifier: GPL-3.0-or-later
#include "SidEngine.h"
#include "PatchFields.h"

#include <algorithm>
#include <cstdint>

using namespace bk;

namespace
{
    SidEngine* engine = nullptr;
    Patch patch;
    std::array<Sequence, kNumVoices>* seqs = nullptr;
    float out[2048];
    float scope[2048];
}

#define EXPORT extern "C" __attribute__ ((visibility ("default")))

EXPORT void bk_init (float sampleRate)
{
    if (engine == nullptr)
    {
        engine = new SidEngine();
        seqs = new std::array<Sequence, kNumVoices>();
    }
    engine->prepare (sampleRate);
    engine->setSequences (seqs);
    engine->setPatch (patch);
}

EXPORT float* bk_out()   { return out; }
EXPORT int bk_num_global() { return fields::numGlobal; }
EXPORT int bk_num_inst()   { return fields::numInst; }

EXPORT void   bk_set_global (int id, double v)         { fields::setGlobal (patch.global, id, v); }
EXPORT double bk_get_global (int id)                   { return fields::getGlobal (patch.global, id); }
EXPORT void   bk_set_inst (int voice, int id, double v) { if (voice >= 0 && voice < kNumVoices) fields::setInst (patch.inst[(size_t) voice], id, v); }
EXPORT double bk_get_inst (int voice, int id)          { return (voice >= 0 && voice < kNumVoices) ? fields::getInst (patch.inst[(size_t) voice], id) : 0.0; }
EXPORT void   bk_apply()                               { if (engine) engine->setPatch (patch); }

EXPORT void bk_seq_clear (int v)                      { (*seqs)[(size_t) v].clear(); }
EXPORT void bk_seq_step (int v, int i, uint32_t packed) { (*seqs)[(size_t) v].set (i, Step::unpack (packed)); }
EXPORT void bk_seq_pw (int v, int i, int value)       { (*seqs)[(size_t) v].setPw (i, value); }
EXPORT void bk_seq_cutoff (int v, int i, int value)   { (*seqs)[(size_t) v].setCutoff (i, value); }
EXPORT void bk_seq_length (int v, int len)            { (*seqs)[(size_t) v].length = std::clamp (len, 1, kMaxSteps); }
EXPORT void bk_seq_loop (int v, int loop)             { (*seqs)[(size_t) v].loop = loop; }

EXPORT void bk_note_on (int note, int velocity) { if (engine) engine->noteOn (note, velocity); }
EXPORT void bk_note_off (int note)              { if (engine) engine->noteOff (note); }
EXPORT void bk_all_off()                        { if (engine) engine->allNotesOff(); }
EXPORT void bk_pitch_bend (int value14)         { if (engine) engine->pitchBend (value14); }
EXPORT int  bk_step (int v)                     { return engine ? engine->currentStep (v) : 0; }
EXPORT int  bk_gate (int v)                     { return engine && engine->voiceGate (v) ? 1 : 0; }

EXPORT void bk_render (int n)
{
    n = std::clamp (n, 0, 2048);
    if (engine) engine->render (out, n);
    else std::fill (out, out + n, 0.0f);
}

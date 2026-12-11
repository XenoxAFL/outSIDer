#pragma once
// Import of instruments from C64 trackers:
//   GoatTracker 2 (.ins, "GTI3/GTI4/GTI5")
//   SID-Wizard    (.swi)
//
// The tracker's wave/arp table becomes the outSIDer step sequence (one step per
// frame, or per arp-speed frames), its pulse and filter programs become either
// the pulse width modulation settings or the per-step pulse/filter tables.

#include "Patch.h"
#include "Presets.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bk
{

struct ImportedInstrument
{
    bool        ok = false;
    std::string error;       // English, shown to the user when ok == false
    std::string name;
    std::string format;      // "GoatTracker" / "SID-Wizard"

    Instrument  inst;
    SeqData     seq;

    // the SID filter is shared, so these only apply when usesFilter is true
    bool usesFilter = false;
    int  cutoff     = 1024;  // 0..2047
    int  resonance  = 0;     // 0..15
    bool lp = true, bp = false, hp = false;
};

// ext: file extension in lower case without dot ("ins", "swi")
ImportedInstrument importInstrument (const std::vector<uint8_t>& data, const std::string& ext);

} // namespace bk

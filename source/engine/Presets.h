// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Patch.h"

#include <string>
#include <vector>

namespace bk
{

struct SeqData
{
    std::vector<Step> steps;
    int loop = 0;           // -1 = hold last step
    std::vector<int>  pw {};      // optional pulse table, -1 = no change (missing entries = -1)
    std::vector<int>  cutoff {};  // optional filter table, -1 = no change
};

struct Preset
{
    std::string name;
    std::string category;
    Patch patch;
    std::array<SeqData, kNumVoices> seq;
};

const std::vector<Preset>& factoryPresets();

// Categories used by factory and user presets, in display order.
inline const std::vector<std::string>& presetCategories()
{
    static const std::vector<std::string> c { "Bass", "Lead", "Arp", "Pad", "Drums", "FX", "Other" };
    return c;
}

// Copies a sequence description into the lock free storage.
void writeSequence (Sequence& dst, const SeqData& src);
SeqData readSequence (const Sequence& src);

} // namespace bk

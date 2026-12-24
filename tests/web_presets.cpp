// Writes the factory bank as JSON for the browser demo (web/site/presets.json).
#include "PluginProcessor.h"
#include "PatchFields.h"
using namespace juce;

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    std::unique_ptr<OutsiderProcessor> p (dynamic_cast<OutsiderProcessor*> (createPluginFilter()));
    p->setPlayConfigDetails (0, 2, 48000, 256);
    p->prepareToPlay (48000, 256);

    auto names = [] (const char* const* n, int count)
    {
        var a; for (int i = 0; i < count; ++i) a.append (String (n[i])); return a;
    };
    DynamicObject::Ptr root = new DynamicObject();
    root->setProperty ("global", names (bk::fields::globalNames, bk::fields::numGlobal));
    root->setProperty ("inst", names (bk::fields::instNames, bk::fields::numInst));
    var list;
    for (int i = 0; i < p->getNumPrograms(); ++i)
    {
        p->setCurrentProgram (i);
        const auto patch = p->currentPatch();
        DynamicObject::Ptr pr = new DynamicObject();
        pr->setProperty ("name", p->getProgramName (i));
        pr->setProperty ("cat", p->factoryCategory (i));
        var g; for (int f = 0; f < bk::fields::numGlobal; ++f) g.append (bk::fields::getGlobal (patch.global, f));
        pr->setProperty ("g", g);
        var inst, seqs;
        for (int v = 0; v < bk::kNumVoices; ++v)
        {
            var in; for (int f = 0; f < bk::fields::numInst; ++f) in.append (bk::fields::getInst (patch.inst[(size_t) v], f));
            inst.append (in);
            const auto& s = p->sequences[(size_t) v];
            DynamicObject::Ptr so = new DynamicObject();
            so->setProperty ("len", s.length.load());
            so->setProperty ("loop", s.loop.load());
            var steps, pw, cut;
            for (int k = 0; k < s.length.load(); ++k)
            {
                steps.append ((int) s.get (k).pack());
                pw.append (s.getPw (k));
                cut.append (s.getCutoff (k));
            }
            so->setProperty ("steps", steps); so->setProperty ("pw", pw); so->setProperty ("cut", cut);
            seqs.append (var (so.get()));
        }
        pr->setProperty ("i", inst);
        pr->setProperty ("s", seqs);
        list.append (var (pr.get()));
    }
    root->setProperty ("presets", list);
    const File out (argc > 1 ? String (argv[1]) : String ("presets.json"));
    out.replaceWithText (JSON::toString (var (root.get()), true));
    std::printf ("%d presets -> %s\n", p->getNumPrograms(), out.getFullPathName().toRawUTF8());
}

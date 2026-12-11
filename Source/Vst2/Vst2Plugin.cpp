// MGA Processador - wrapper VST2 (sem JUCE). Usa o mesmo motor (Dsp.h) e a mesma tabela de parametros do VST3.
#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <vector>
#include "../ParamTable.h"
#include "vst2_abi.h"
#include "Vst2Gui.h"

using namespace vst2;

namespace
{
constexpr Int32 makeId (char a, char b, char c, char d) { return ((Int32) a << 24) | ((Int32) b << 16) | ((Int32) c << 8) | (Int32) d; }

// hosts VST2 esperam texto ANSI/ASCII: dobra acentos do UTF-8 (a, e, i, o, u, c)
std::string asciiFold (const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); ++i)
    {
        const unsigned char c = (unsigned char) s[i];
        if (c < 0x80) { o += (char) c; continue; }
        if (c == 0xC3 && i + 1 < s.size())
        {
            const unsigned char d = (unsigned char) s[++i]; char r = '?';
            if (d >= 0xA0 && d <= 0xA5) r = 'a'; else if (d == 0xA7) r = 'c'; else if (d >= 0xA8 && d <= 0xAB) r = 'e';
            else if (d >= 0xAC && d <= 0xAF) r = 'i'; else if (d >= 0xB2 && d <= 0xB6) r = 'o'; else if (d >= 0xB9 && d <= 0xBC) r = 'u';
            else if (d >= 0x80 && d <= 0x85) r = 'A'; else if (d == 0x87) r = 'C'; else if (d >= 0x88 && d <= 0x8B) r = 'E';
            else if (d >= 0x8C && d <= 0x8F) r = 'I'; else if (d >= 0x92 && d <= 0x96) r = 'O'; else if (d >= 0x99 && d <= 0x9C) r = 'U';
            o += r;
        }
        else { while (i + 1 < s.size() && ((unsigned char) s[i + 1] & 0xC0) == 0x80) ++i; o += '?'; }
    }
    return o;
}

void copyStr (void* dst, const std::string& s, size_t maxLen)
{
    if (! dst) return;
    const std::string a = asciiFold (s);
    std::strncpy ((char*) dst, a.c_str(), maxLen - 1);
    ((char*) dst)[maxLen - 1] = 0;
}

struct Plugin : opx::UiHost
{
    AEffect effect {};
    HostCallback host = nullptr;
    opx::Engine engine;
    const std::vector<opx::ParamDef>& defs = opx::paramDefs();
    std::unique_ptr<std::atomic<float>[]> values;
    std::atomic<int> curProgram { 0 };
    double sr = 44100.0;
    std::vector<float> tmpL, tmpR;
    void* guiHandle = nullptr;
    opx::ChangeTracker tracker;

    explicit Plugin (HostCallback cb) : host (cb)
    {
        values.reset (new std::atomic<float>[defs.size()]);
        for (size_t i = 0; i < defs.size(); ++i) values[i].store (defs[i].def);

        effect.magic = kMagic;
        effect.dispatcher = &dispatch;
        effect.process = &processAccumulating;
        effect.setParameter = &setParam;
        effect.getParameter = &getParam;
        effect.processReplacing = &processReplacing;
        effect.processDoubleReplacing = nullptr;
        effect.numPrograms = (Int32) opx::presets().size();
        effect.numParams = (Int32) defs.size();
        effect.numInputs = 2; effect.numOutputs = 2;
        effect.flags = kFlagCanReplacing | (gui::available() ? kFlagHasEditor : 0);
        effect.uniqueID = makeId ('M', 'G', 'A', 'P');
        effect.version = 1000;
        effect.object = this;
        prepare (false);
    }

    std::vector<float> snapshot() const
    {
        std::vector<float> v (defs.size());
        for (size_t i = 0; i < defs.size(); ++i) v[i] = values[i].load();
        return v;
    }
    void prepare (bool notify = true)
    {
        engine.setParams (opx::buildParams (snapshot()));
        engine.prepare (sr);
        engine.setParams (opx::buildParams (snapshot()));
        const Int32 lat = (Int32) engine.latency();
        const bool changed = effect.initialDelay != lat;
        effect.initialDelay = lat;
        if (notify && changed && host) host (&effect, hostIOChanged, 0, 0, nullptr, 0.0f);
    }
    void applyPreset (int idx)
    {
        idx = std::max (0, std::min (idx, effect.numPrograms - 1));
        curProgram = idx;
        const auto v = opx::presetValues (idx);
        tracker.markChanges (snapshot(), v);          // destaca na interface o que mudou
        for (size_t i = 0; i < defs.size(); ++i) values[i].store (v[i]);
    }

    // ---- gui::Host ----
    float get (int i) override { return values[(size_t) i].load(); }
    void set (int i, float v) override
    {
        values[(size_t) i].store (v);
        if (host) host (&effect, hostAutomate, i, 0, nullptr, defs[(size_t) i].toNorm (v));
    }
    int program() override { return curProgram.load(); }
    void setProgram (int idx) override { applyPreset (idx); if (host) host (&effect, hostUpdateDisplay, 0, 0, nullptr, 0.0f); }
    const opx::Meters& meters() override { return engine.meters; }
    const opx::ChangeTracker& changes() override { return tracker; }
    const opx::Analyzer& analyzer() override { return engine.analyzer; }
    double sampleRate() override { return sr; }
    int latency() override { return engine.latency(); }
    std::string formatName() override { return "VST2"; }
    void gesture (int i, bool begin) override { if (host) host (&effect, begin ? hostBeginEdit : hostEndEdit, i, 0, nullptr, 0.0f); }

    static Plugin* self (AEffect* e) { return (Plugin*) e->object; }

    static void setParam (AEffect* e, Int32 i, float norm)
    {
        auto* p = self (e);
        if (i >= 0 && i < e->numParams) p->values[(size_t) i].store (p->defs[(size_t) i].fromNorm (norm));
    }
    static float getParam (AEffect* e, Int32 i)
    {
        auto* p = self (e);
        return (i >= 0 && i < e->numParams) ? p->defs[(size_t) i].toNorm (p->values[(size_t) i].load()) : 0.0f;
    }

    static void processReplacing (AEffect* e, float** in, float** out, Int32 n)
    {
        auto* p = self (e);
        if (n <= 0) return;
        if (in[0] != out[0]) std::memcpy (out[0], in[0], sizeof (float) * (size_t) n);
        if (in[1] != out[1]) std::memcpy (out[1], in[1], sizeof (float) * (size_t) n);
        p->engine.setParams (opx::buildParams (p->snapshot()));
        p->engine.process (out[0], out[1], n);
    }
    static void processAccumulating (AEffect* e, float** in, float** out, Int32 n)
    {
        auto* p = self (e);
        if (n <= 0) return;
        p->tmpL.assign (in[0], in[0] + n); p->tmpR.assign (in[1], in[1] + n);
        p->engine.setParams (opx::buildParams (p->snapshot()));
        p->engine.process (p->tmpL.data(), p->tmpR.data(), n);
        for (Int32 i = 0; i < n; ++i) { out[0][i] += p->tmpL[(size_t) i]; out[1][i] += p->tmpR[(size_t) i]; }
    }

    static IntPtr dispatch (AEffect* e, Int32 op, Int32 index, IntPtr value, void* ptr, float opt)
    {
        auto* p = self (e);
        switch (op)
        {
            case opClose:            if (p->guiHandle) gui::close (p->guiHandle); delete p; return 0;
            case opEditGetRect:
            {
                static ERect rect;
                rect = { 0, 0, (std::int16_t) gui::height(), (std::int16_t) gui::width() };
                if (! gui::available()) return 0;
                *(ERect**) ptr = &rect; return 1;
            }
            case opEditOpen:
                if (! gui::available()) return 0;
                if (p->guiHandle) gui::close (p->guiHandle);
                p->guiHandle = gui::open (p, ptr);
                return p->guiHandle ? 1 : 0;
            case opEditClose:        if (p->guiHandle) { gui::close (p->guiHandle); p->guiHandle = nullptr; } return 0;
            case opEditIdle:         return 0;
            case opSetProgram:       p->applyPreset ((int) value); return 0;
            case opGetProgram:       return p->curProgram.load();
            case opGetProgramName:   copyStr (ptr, opx::presets()[(size_t) p->curProgram.load()].name, 24); return 0;
            case opGetProgramNameIndexed:
                if (index < 0 || index >= e->numPrograms) return 0;
                copyStr (ptr, opx::presets()[(size_t) index].name, 24); return 1;
            case opGetParamLabel:    copyStr (ptr, "", 8); return 0;
            case opGetParamDisplay:
                if (index >= 0 && index < e->numParams) copyStr (ptr, p->defs[(size_t) index].display (p->values[(size_t) index].load()), 24);
                return 0;
            case opGetParamName:
                if (index >= 0 && index < e->numParams) copyStr (ptr, p->defs[(size_t) index].name, 32);
                return 0;
            case opSetSampleRate:    p->sr = (double) opt; p->prepare(); return 0;
            case opMainsChanged:     if (value) p->prepare(); return 0;
            case opCanBeAutomated:   return 1;
            case opGetPlugCategory:  return kCategoryEffect;
            case opGetEffectName:    copyStr (ptr, "MGA Processador", 32); return 1;
            case opGetVendorString:  copyStr (ptr, "MGA", 32); return 1;
            case opGetProductString: copyStr (ptr, "MGA Processador", 32); return 1;
            case opGetVendorVersion: return 1000;
            case opGetTailSize:      return 0;
            case opGetVstVersion:    return kVstVersion;
            case opCanDo:            return 0;
            default:                 return 0;
        }
    }
};
} // namespace

extern "C"
{
#if defined (_WIN32)
__declspec (dllexport)
#else
__attribute__ ((visibility ("default")))
#endif
AEffect* VSTPluginMain (HostCallback cb)
{
    if (! cb || cb (nullptr, hostVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr;
    auto* p = new Plugin (cb);
    return &p->effect;
}
}

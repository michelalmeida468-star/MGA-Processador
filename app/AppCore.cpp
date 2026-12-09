#include "AppCore.h"

namespace
{
float peakOf (const float* p, int n) { float m = 0; for (int i = 0; i < n; ++i) m = std::max (m, std::fabs (p[i])); return m; }
void raise (std::atomic<float>& a, float v) { const float cur = a.load(); a.store (std::max (v, cur * 0.9f)); }   // maximo com queda lenta
juce::String join (const std::vector<float>& v) { juce::StringArray a; for (float x : v) a.add (juce::String (x, 6)); return a.joinIntoString (","); }
std::vector<float> split (const juce::String& s) { std::vector<float> v; juce::StringArray a; a.addTokens (s, ",", ""); for (auto& t : a) v.push_back (t.getFloatValue()); return v; }
}

AppCore::AppCore()
{
    formats.registerBasicFormats();
    stream[0].reset (new StreamWorker (0)); stream[1].reset (new StreamWorker (1));
    juce::PropertiesFile::Options o; o.applicationName = "OptiPCx Studio"; o.folderName = "OptiPCx Studio"; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support";
    props.setStorageParameters (o);
    exA.fmEnabled = true; exA.mpxOn = false; chanB.applyPreset (0); chanA.applyPreset (0);
    rdsCfg.ps = "OPTIPCX";
}
AppCore::~AppCore() { shutdown(); }

void AppCore::start()
{
    loadSettings();
    std::unique_ptr<juce::XmlElement> saved = props.getUserSettings()->getXmlValue ("audioDevice");
    const juce::String err = deviceManager.initialise (4, 4, saved.get(), true);
    if (err.isNotEmpty()) juce::Logger::writeToLog ("Audio: " + err);
    deviceManager.addAudioCallback (this);
    for (int i = 0; i < 2; ++i) applyStream (i);
}
void AppCore::shutdown()
{
    if (! prepared && stream[0] == nullptr) return;
    saveSettings();
    for (auto& s : stream) if (s) { s->disconnect(); s->stopThread (4000); }
    deviceManager.removeAudioCallback (this);
    transport.setSource (nullptr); readerSource.reset();
    deviceManager.closeAudioDevice();
    prepared = false; stream[0].reset(); stream[1].reset();
}

void AppCore::applyStream (int i) { if (stream[i]) { stream[i]->configure (streamSettings[i], sampleRate.load()); streamSource[i] = streamSettings[i].source; } }

void AppCore::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    const double fs = d->getCurrentSampleRate(); const int bs = d->getCurrentBufferSizeSamples();
    sampleRate = fs; blockSize = bs; numIn = d->getActiveInputChannels().countNumberOfSetBits(); numOut = d->getActiveOutputChannels().countNumberOfSetBits();
    maxBlock = std::max (4096, bs * 2);
    verA = verB = -1; exSeen = -1; snap.assign (opx::paramDefs().size(), 0.0f);
    zeros.assign ((size_t) maxBlock, 0.0f); fileBuf.setSize (2, maxBlock);
    paramsA = opx::buildParams (chanA.snapshot(), true); paramsB = opx::buildParams (chanB.snapshot(), true);
    exCacheA = extras (0); exCacheB = extras (1); exCacheB.fmEnabled = false;
    chainA.prepare (fs, maxBlock, paramsA, exCacheA); chainB.prepare (fs, maxBlock, paramsB, exCacheB);
    chainA.rds.setConfig (rdsCfg);
    transport.prepareToPlay (maxBlock, fs);
    for (int i = 0; i < 2; ++i) applyStream (i);
    prepared = true;
}
void AppCore::audioDeviceStopped() { prepared = false; transport.releaseResources(); }

void AppCore::audioDeviceIOCallbackWithContext (const float* const* in, int nIn, float* const* out, int nOut, int n, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < nOut; ++c) if (out[c]) std::fill (out[c], out[c] + n, 0.0f);
    if (! prepared) return;
    for (int off = 0; off < n; off += maxBlock) processChunk (in, nIn, out, nOut, off, std::min (maxBlock, n - off));
}

void AppCore::processChunk (const float* const* in, int nIn, float* const* out, int nOut, int off, int m)
{
    // ---- parametros (so recalcula quando algo mudou) ----
    bool dirtyA = false, dirtyB = false;
    if (chanA.version.load() != verA) { verA = chanA.version.load(); for (size_t i = 0; i < snap.size(); ++i) snap[i] = chanA.v[i].load(); paramsA = opx::buildParams (snap, true); dirtyA = true; }
    if (chanB.version.load() != verB) { verB = chanB.version.load(); for (size_t i = 0; i < snap.size(); ++i) snap[i] = chanB.v[i].load(); paramsB = opx::buildParams (snap, true); dirtyB = true; }
    if (exVersion.load() != exSeen)
    {
        const juce::SpinLock::ScopedTryLockType l (exLock);
        if (l.isLocked()) { exSeen = exVersion.load(); exCacheA = exA; exCacheB = exB; exCacheB.fmEnabled = false; dirtyA = dirtyB = true; }
    }
    if (dirtyA) { exCacheA.fmMx = paramsA.limMx; chainA.setParams (paramsA, exCacheA); }
    if (dirtyB) chainB.setParams (paramsB, exCacheB);

    // ---- entradas ----
    auto pair = [&] (int first, const float*& L, const float*& R)
    {
        L = (first >= 0 && first < nIn && in[first]) ? in[first] + off : zeros.data();
        R = (first + 1 < nIn && in[first + 1]) ? in[first + 1] + off : L;
    };
    const float *i1L, *i1R, *i2L, *i2R; pair (routing.in1.load(), i1L, i1R); pair (routing.in2.load(), i2L, i2R);
    raise (pkIn1[0], peakOf (i1L, m)); raise (pkIn1[1], peakOf (i1R, m)); raise (pkIn2[0], peakOf (i2L, m)); raise (pkIn2[1], peakOf (i2R, m));
    const float *fL = zeros.data(), *fR = zeros.data();
    if (routing.srcA.load() == 2 || routing.srcB.load() == 2)
    {
        juce::AudioSourceChannelInfo info (&fileBuf, 0, m); transport.getNextAudioBlock (info);
        fL = fileBuf.getReadPointer (0); fR = fileBuf.getReadPointer (1);
    }
    auto pick = [&] (int code, const float*& L, const float*& R)
    { if (code == 0) { L = i1L; R = i1R; } else if (code == 1) { L = i2L; R = i2R; } else { L = fL; R = fR; } };
    const float *aL, *aR, *bL, *bR; pick (routing.srcA.load(), aL, aR);
    if (routing.srcB.load() == 3) { bL = aL; bR = aR; } else pick (routing.srcB.load(), bL, bR);

    chainA.process (aL, aR, m);
    chainB.process (bL, bR, m);

    // ---- saidas ----
    auto src = [&] (int code, const float*& L, const float*& R)
    {
        switch (code)
        {
            case 0: L = chainA.hdL.data(); R = chainA.hdR.data(); break;
            case 1: L = chainA.fmL.data(); R = chainA.fmR.data(); break;
            case 2: L = chainB.hdL.data(); R = chainB.hdR.data(); break;
            case 3: L = R = chainA.mpx.data(); break;
            case 4: L = aL; R = aR; break;
            default: L = R = zeros.data(); break;
        }
    };
    const float *sL, *sR;
    for (int p = 0; p < 2; ++p)
    {
        src (p == 0 ? routing.out1Src.load() : routing.out2Src.load(), sL, sR);
        const int ch = p == 0 ? routing.out1Ch.load() : routing.out2Ch.load();
        if (ch >= 0 && ch < nOut && out[ch]) std::copy (sL, sL + m, out[ch] + off);
        if (ch + 1 < nOut && out[ch + 1]) std::copy (sR, sR + m, out[ch + 1] + off);
    }
    raise (pkHd1[0], peakOf (chainA.hdL.data(), m)); raise (pkHd1[1], peakOf (chainA.hdR.data(), m));
    raise (pkHd2[0], peakOf (chainB.hdL.data(), m)); raise (pkHd2[1], peakOf (chainB.hdR.data(), m));
    raise (pkMpx, peakOf (chainA.mpx.data(), m));

    // ---- streaming ----
    for (int i = 0; i < 2; ++i)
        if (stream[i] && stream[i]->wantsAudio())
        {
            const int s = streamSource[i].load(); const float *xl, *xr;
            if (s == 1) { xl = chainB.hdL.data(); xr = chainB.hdR.data(); } else if (s == 2) { xl = chainA.fmL.data(); xr = chainA.fmR.data(); } else { xl = chainA.hdL.data(); xr = chainA.hdR.data(); }
            stream[i]->pushAudio (xl, xr, m);
        }
}

// ---------------- arquivo de teste ----------------
bool AppCore::openFile (const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
    if (! r) return false;
    transport.stop(); transport.setSource (nullptr); const double rate = r->sampleRate;
    readerSource.reset (new juce::AudioFormatReaderSource (r.release(), true)); readerSource->setLooping (loopFile);
    transport.setSource (readerSource.get(), 0, nullptr, rate); currentFile = f; return true;
}
void AppCore::playFile (bool play) { if (play) transport.start(); else { transport.stop(); transport.setPosition (0.0); } }

// ---------------- persistencia ----------------
void AppCore::saveSettings()
{
    auto* p = props.getUserSettings(); if (! p) return;
    p->setValue ("chanA", join (chanA.snapshot())); p->setValue ("chanB", join (chanB.snapshot()));
    p->setValue ("progA", chanA.program.load()); p->setValue ("progB", chanB.program.load());
    for (int c = 0; c < 2; ++c)
    {
        const opx::ChainExtras x = extras (c);
        p->setValue ("extras" + juce::String (c), join ({ (float) x.fmEnabled, (float) x.preEmph, x.fmCeilDb, x.fmRelMs, (float) x.fmMx, (float) x.mpxOn, (float) x.lpf15, (float) x.bs412On, (float) x.rdsOn, x.bs412Thr, x.pilotPct, x.rdsPct, x.divFmMs, x.divHdMs }));
    }
    p->setValue ("routing", join ({ (float) routing.in1.load(), (float) routing.in2.load(), (float) routing.srcA.load(), (float) routing.srcB.load(), (float) routing.out1Src.load(), (float) routing.out2Src.load(), (float) routing.out1Ch.load(), (float) routing.out2Ch.load() }));
    p->setValue ("rds", juce::String (rdsCfg.pi) + "|" + juce::String (rdsCfg.pty) + "|" + juce::String ((int) rdsCfg.tp) + "|" + juce::String ((int) rdsCfg.ta) + "|" + juce::String ((int) rdsCfg.music) + "|" + juce::String ((int) rdsCfg.scrollPs) + "|" + juce::String (rdsCfg.scrollMs)
                 + "|" + juce::String (rdsCfg.ps) + "|" + juce::String (rdsCfg.psScroll) + "|" + juce::String (rdsCfg.rt));
    for (int i = 0; i < 2; ++i)
    {
        const StreamSettings& s = streamSettings[i]; juce::ValueTree t ("S");
        t.setProperty ("en", s.enabled, nullptr).setProperty ("src", s.source, nullptr).setProperty ("codec", s.codec, nullptr).setProperty ("br", s.bitrate, nullptr).setProperty ("sr", s.sampleRate, nullptr)
         .setProperty ("server", s.net.server, nullptr).setProperty ("host", juce::String (s.net.host), nullptr).setProperty ("port", s.net.port, nullptr).setProperty ("mount", juce::String (s.net.mount), nullptr)
         .setProperty ("user", juce::String (s.net.user), nullptr).setProperty ("pass", juce::String (s.net.password), nullptr).setProperty ("name", juce::String (s.net.name), nullptr)
         .setProperty ("genre", juce::String (s.net.genre), nullptr).setProperty ("url", juce::String (s.net.url), nullptr).setProperty ("pub", s.net.isPublic, nullptr)
         .setProperty ("rec", s.record, nullptr).setProperty ("recPath", s.recordPath, nullptr);
        p->setValue ("stream" + juce::String (i), t.toXmlString());
    }
    if (auto xml = deviceManager.createStateXml()) p->setValue ("audioDevice", xml.get());
    p->saveIfNeeded();
}

void AppCore::loadSettings()
{
    auto* p = props.getUserSettings(); if (! p) return;
    auto loadChain = [&] (ChainState& c, const juce::String& key, const juce::String& prog)
    {
        const auto v = split (p->getValue (key));
        if (v.size() == c.v.size()) { for (size_t i = 0; i < v.size(); ++i) c.v[i].store (v[i]); c.program = p->getIntValue (prog, 0); ++c.version; }
    };
    loadChain (chanA, "chanA", "progA"); loadChain (chanB, "chanB", "progB");
    for (int c = 0; c < 2; ++c)
    {
        const auto v = split (p->getValue ("extras" + juce::String (c)));
        if (v.size() == 14) { opx::ChainExtras x; x.fmEnabled = v[0] > 0.5f; x.preEmph = (int) v[1]; x.fmCeilDb = v[2]; x.fmRelMs = v[3]; x.fmMx = v[4] > 0.5f; x.mpxOn = v[5] > 0.5f; x.lpf15 = v[6] > 0.5f; x.bs412On = v[7] > 0.5f; x.rdsOn = v[8] > 0.5f; x.bs412Thr = v[9]; x.pilotPct = v[10]; x.rdsPct = v[11]; x.divFmMs = v[12]; x.divHdMs = v[13]; setExtras (c, x); }
    }
    const auto r = split (p->getValue ("routing"));
    if (r.size() == 8) { routing.in1 = (int) r[0]; routing.in2 = (int) r[1]; routing.srcA = (int) r[2]; routing.srcB = (int) r[3]; routing.out1Src = (int) r[4]; routing.out2Src = (int) r[5]; routing.out1Ch = (int) r[6]; routing.out2Ch = (int) r[7]; }
    juce::StringArray rd; rd.addTokens (p->getValue ("rds"), "|", "");
    if (rd.size() >= 10) { rdsCfg.pi = (std::uint16_t) rd[0].getIntValue(); rdsCfg.pty = rd[1].getIntValue(); rdsCfg.tp = rd[2].getIntValue() != 0; rdsCfg.ta = rd[3].getIntValue() != 0; rdsCfg.music = rd[4].getIntValue() != 0; rdsCfg.scrollPs = rd[5].getIntValue() != 0; rdsCfg.scrollMs = rd[6].getIntValue(); rdsCfg.ps = rd[7].toStdString(); rdsCfg.psScroll = rd[8].toStdString(); rdsCfg.rt = rd[9].toStdString(); }
    for (int i = 0; i < 2; ++i)
    {
        const juce::ValueTree t = juce::ValueTree::fromXml (p->getValue ("stream" + juce::String (i)));
        if (! t.isValid()) continue;
        StreamSettings& s = streamSettings[i];
        s.enabled = (bool) t["en"]; s.source = (int) t["src"]; s.codec = (int) t["codec"]; s.bitrate = (int) t["br"]; s.sampleRate = (int) t["sr"];
        s.net.server = (int) t["server"]; s.net.host = t["host"].toString().toStdString(); s.net.port = (int) t["port"]; s.net.mount = t["mount"].toString().toStdString();
        s.net.user = t["user"].toString().toStdString(); s.net.password = t["pass"].toString().toStdString(); s.net.name = t["name"].toString().toStdString();
        s.net.genre = t["genre"].toString().toStdString(); s.net.url = t["url"].toString().toStdString(); s.net.isPublic = (bool) t["pub"]; s.record = (bool) t["rec"]; s.recordPath = t["recPath"].toString();
    }
}

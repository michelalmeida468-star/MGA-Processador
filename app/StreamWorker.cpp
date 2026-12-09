#include "StreamWorker.h"

namespace
{
// Saida em memoria usada pelo codificador Ogg Vorbis do JUCE
class ByteSink : public juce::OutputStream
{
public:
    std::vector<std::uint8_t>* target = nullptr; juce::int64 pos = 0;
    bool write (const void* d, size_t n) override { if (target) { auto* p = static_cast<const std::uint8_t*> (d); target->insert (target->end(), p, p + n); } pos += (juce::int64) n; return true; }
    juce::int64 getPosition() override { return pos; }
    bool setPosition (juce::int64) override { return false; }
    void flush() override {}
};

class VorbisEncoder : public opx::IEncoder
{
public:
    bool open (const opx::EncoderConfig& c, std::string& err) override
    {
        auto* s = new ByteSink(); sink = s;
        const juce::StringArray q = fmt.getQualityOptions(); int best = 0, bestDiff = 1 << 30;
        for (int i = 0; i < q.size(); ++i) { const int kb = q[i].getIntValue(); const int d = std::abs (kb - c.bitrateKbps); if (kb > 0 && d < bestDiff) { bestDiff = d; best = i; } }
        writer.reset (fmt.createWriterFor (s, (double) c.sampleRate, 2, 16, {}, best));
        if (writer == nullptr) { delete s; sink = nullptr; err = "Ogg Vorbis indisponivel nesta compilacao"; return false; }
        return true;
    }
    void encode (const float* l, const float* r, int n, std::vector<std::uint8_t>& out) override
    {
        sink->target = &out; const float* ch[2] { l, r }; writer->writeFromFloatArrays (ch, 2, n);
    }
    void flush (std::vector<std::uint8_t>& out) override { if (sink) sink->target = &out; writer.reset(); sink = nullptr; }
    const char* contentType() const override { return "application/ogg"; }
    const char* name() const override { return "Ogg Vorbis"; }
private:
    juce::OggVorbisAudioFormat fmt; std::unique_ptr<juce::AudioFormatWriter> writer; ByteSink* sink = nullptr;
};
}

StreamWorker::StreamWorker (int index) : juce::Thread ("Stream " + juce::String (index + 1)), idx (index), fl ((size_t) kFifo), fr ((size_t) kFifo) {}
StreamWorker::~StreamWorker() { wantRun = false; stopThread (4000); }

bool StreamWorker::codecAvailable (int codec) { return codec == opx::kVorbis ? true : opx::coreCodecAvailable (codec); }

void StreamWorker::configure (const StreamSettings& s, double deviceRate) { const juce::ScopedLock l (lock); cfg = s; devRate = deviceRate; }
void StreamWorker::connect() { if (! isThreadRunning()) startThread(); wantRun = true; notify(); }
void StreamWorker::disconnect() { wantRun = false; notify(); }
void StreamWorker::setStatus (const juce::String& s, int st) { { const juce::ScopedLock l (lock); status = s; } stateValue = st; }
juce::String StreamWorker::statusText() const { const juce::ScopedLock l (const_cast<juce::CriticalSection&> (lock)); return status; }

std::unique_ptr<opx::IEncoder> StreamWorker::makeEncoder (int codec)
{
    if (codec == opx::kVorbis) return std::unique_ptr<opx::IEncoder> (new VorbisEncoder());
    return opx::makeCoreEncoder (codec);
}

void StreamWorker::pushAudio (const float* l, const float* r, int n)
{
    if (! wantRun.load()) return;
    int s1, n1, s2, n2; fifo.prepareToWrite (n, s1, n1, s2, n2);
    if (n1 + n2 < n) { ++overruns; }
    std::copy (l, l + n1, fl.begin() + s1); std::copy (r, r + n1, fr.begin() + s1);
    if (n2 > 0) { std::copy (l + n1, l + n1 + n2, fl.begin() + s2); std::copy (r + n1, r + n1 + n2, fr.begin() + s2); }
    fifo.finishedWrite (n1 + n2);
}

void StreamWorker::run()
{
    while (! threadShouldExit())
    {
        if (! wantRun.load()) { if (stateValue.load() != 0) setStatus ("Desligado", 0); wait (200); continue; }
        const bool ok = runSession();
        if (! wantRun.load() || threadShouldExit()) break;
        if (! ok) { for (int i = 0; i < 50 && wantRun.load() && ! threadShouldExit(); ++i) wait (100); }   // espera 5 s antes de tentar de novo
    }
    setStatus ("Desligado", 0);
}

bool StreamWorker::runSession()
{
    StreamSettings s; double dev; { const juce::ScopedLock l (lock); s = cfg; dev = devRate; }
    setStatus ("Preparando o codificador...", 1);
    auto enc = makeEncoder (s.codec); std::string err;
    opx::EncoderConfig ec; ec.codec = s.codec; ec.sampleRate = s.sampleRate; ec.bitrateKbps = s.bitrate;
    if (! enc) { setStatus ("Codec indisponivel nesta compilacao", 3); return false; }
    if (! enc->open (ec, err)) { setStatus (juce::String ("Erro no codec: ") + err, 3); return false; }
    s.net.contentType = enc->contentType(); s.net.bitrateKbps = s.bitrate; s.net.sampleRate = s.sampleRate; s.net.channels = 2;

    // ---- conexao ----
    setStatus ("Conectando a " + juce::String (s.net.host) + ":" + juce::String (opx::connectPort (s.net)) + "...", 1);
    juce::StreamingSocket sock;
    if (! sock.connect (s.net.host, opx::connectPort (s.net), 6000)) { setStatus ("Nao foi possivel conectar ao servidor", 3); return false; }
    auto sendAll = [&] (const std::string& d) { return sock.write (d.data(), (int) d.size()) == (int) d.size(); };
    auto readReply = [&] { std::string r; if (sock.waitUntilReady (true, 4000) == 1) { char b[1024]; const int k = sock.read (b, (int) sizeof b - 1, false); if (k > 0) r.assign (b, (size_t) k); } return r; };
    if (! sendAll (opx::handshake (s.net))) { setStatus ("Falha ao enviar o handshake", 3); return false; }
    std::string reply = readReply();
    if (! opx::handshakeAccepted (reply, s.net.server)) { setStatus (juce::String ("Servidor recusou: ") + opx::describeRejection (reply), 3); sock.close(); return false; }
    if (s.net.server == 2 && ! sendAll (opx::shoutcastHeaders (s.net))) { setStatus ("Falha ao enviar cabecalhos SHOUTcast", 3); return false; }

    std::unique_ptr<juce::FileOutputStream> rec;
    if (s.record && s.recordPath.isNotEmpty()) { rec.reset (new juce::FileOutputStream (juce::File (s.recordPath))); if (! rec->openedOk()) rec.reset(); }

    opx::SincResampler rl, rr; const bool resample = std::abs (dev - (double) s.sampleRate) > 0.5;
    if (resample) { rl.prepare (dev, (double) s.sampleRate); rr.prepare (dev, (double) s.sampleRate); }
    std::vector<float> tl (4096), tr (4096), ol (8192), orr (8192); std::vector<std::uint8_t> bytes;
    startedMs = juce::Time::getMillisecondCounter(); bytesSent = 0; fifo.reset();
    setStatus ("No ar", 2);

    bool ok = true;
    while (wantRun.load() && ! threadShouldExit())
    {
        int s1, n1, s2, n2; const int avail = fifo.getNumReady();
        if (avail < 256) { wait (5); continue; }
        const int n = std::min (avail, 4096); fifo.prepareToRead (n, s1, n1, s2, n2);
        std::copy (fl.begin() + s1, fl.begin() + s1 + n1, tl.begin()); std::copy (fr.begin() + s1, fr.begin() + s1 + n1, tr.begin());
        if (n2 > 0) { std::copy (fl.begin() + s2, fl.begin() + s2 + n2, tl.begin() + n1); std::copy (fr.begin() + s2, fr.begin() + s2 + n2, tr.begin() + n1); }
        fifo.finishedRead (n1 + n2);
        const float* pl = tl.data(); const float* pr = tr.data(); int cnt = n1 + n2;
        if (resample) { const int a = rl.process (tl.data(), cnt, ol.data()); rr.process (tr.data(), cnt, orr.data()); pl = ol.data(); pr = orr.data(); cnt = a; }
        bytes.clear(); enc->encode (pl, pr, cnt, bytes);
        if (bytes.empty()) continue;
        if (rec) rec->write (bytes.data(), bytes.size());
        size_t off = 0;
        while (off < bytes.size() && wantRun.load())
        {
            const int w = sock.write (bytes.data() + off, (int) (bytes.size() - off));
            if (w < 0) { ok = false; break; }
            off += (size_t) w;
        }
        bytesSent += (long long) off;
        if (! ok) { setStatus ("Conexao perdida - tentando reconectar", 3); break; }
        const juce::int64 secs = (juce::Time::getMillisecondCounter() - startedMs) / 1000;
        setStatus ("No ar - " + juce::String ((double) bytesSent.load() / 1024.0, 0) + " KB enviados, " + juce::String ((int) (secs / 60)) + " min " + juce::String ((int) (secs % 60)) + " s", 2);
    }
    bytes.clear(); enc->flush (bytes);
    if (ok && ! bytes.empty()) { if (rec) rec->write (bytes.data(), bytes.size()); sock.write (bytes.data(), (int) bytes.size()); }
    sock.close();
    return ok;
}

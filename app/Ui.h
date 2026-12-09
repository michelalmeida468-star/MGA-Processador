// Interface do aplicativo (JUCE): navegacao lateral + paginas (Painel, Cadeia A, Cadeia B, Encoder, MPX/RDS, Audio, Sistema).
// O editor de processamento de cada cadeia usa a mesma tela do plugin (TrioUi), desenhada com juce::Graphics.
#pragma once
#include "AppCore.h"
#include "../core/TrioUi.h"

namespace ui_app
{
using namespace juce;

// ---------------------------------------------------------------- Canvas JUCE para a tela de processamento
struct JuceCanvas : opx::Canvas
{
    Graphics& g;
    explicit JuceCanvas (Graphics& gr) : g (gr) {}
    static Colour col (opx::Color c) { return Colour (0xff000000u | (uint32) c); }
    static Font font (int size, bool bold) { return Font (FontOptions ((float) size, bold ? Font::bold : Font::plain)); }
    void fillRect (int x, int y, int w, int h, opx::Color c) override { if (w > 0 && h > 0) { g.setColour (col (c)); g.fillRect (x, y, w, h); } }
    void frameRect (int x, int y, int w, int h, opx::Color c) override { if (w > 0 && h > 0) { g.setColour (col (c)); g.drawRect (x, y, w, h, 1); } }
    void line (int x1, int y1, int x2, int y2, opx::Color c, int t) override { g.setColour (col (c)); g.drawLine ((float) x1, (float) y1, (float) x2, (float) y2, (float) t); }
    void polyline (const std::vector<int>& xy, opx::Color c, int t) override
    {
        if (xy.size() < 4) return;
        Path p; p.startNewSubPath ((float) xy[0], (float) xy[1]);
        for (size_t i = 2; i + 1 < xy.size(); i += 2) p.lineTo ((float) xy[i], (float) xy[i + 1]);
        g.setColour (col (c)); g.strokePath (p, PathStrokeType ((float) t));
    }
    void circle (int cx, int cy, int r, opx::Color c, bool filled) override
    {
        g.setColour (col (c));
        if (filled) g.fillEllipse ((float) (cx - r), (float) (cy - r), (float) (2 * r + 1), (float) (2 * r + 1));
        else g.drawEllipse ((float) (cx - r) + 0.5f, (float) (cy - r) + 0.5f, (float) (2 * r), (float) (2 * r), 1.0f);
    }
    void text (const std::string& s, int x, int y, int w, int h, opx::Color c, int size, bool bold, int align) override
    {
        if (s.empty() || w <= 0) return;
        g.setColour (col (c)); g.setFont (font (size, bold));
        g.drawText (String::fromUTF8 (s.c_str()), x, y, w, h, align == 0 ? Justification::centredLeft : (align == 1 ? Justification::centred : Justification::centredRight), true);
    }
    int textWidth (const std::string& s, int size, bool bold) override
    {
        GlyphArrangement ga; ga.addLineOfText (font (size, bold), String::fromUTF8 (s.c_str()), 0.0f, 0.0f);
        return (int) std::ceil (ga.getBoundingBox (0, -1, true).getWidth());
    }
    void clip (int x, int y, int w, int h) override { g.saveState(); g.reduceClipRegion (x, y, w, h); }
    void unclip() override { g.restoreState(); }
};

// ---------------------------------------------------------------- adaptador: parametros de uma cadeia -> TrioUi
class ChainHost : public opx::UiHost
{
public:
    ChainHost (AppCore& c, int index) : core (c), idx (index) {}
    float get (int i) override { return state().v[(size_t) i].load(); }
    void set (int i, float x) override { state().setValue (i, x); }
    int program() override { return state().program.load(); }
    void setProgram (int p) override { state().applyPreset (p); }
    const opx::Meters& meters() override { return chain().engine.meters; }
    const opx::ChangeTracker& changes() override { return state().tracker; }
    const opx::Analyzer& analyzer() override { return chain().engine.analyzer; }
    double sampleRate() override { return core.sampleRate.load(); }
    int latency() override { return chain().engine.latency(); }
    std::string formatName() override { return idx == 0 ? "Cadeia A (FM/HD1)" : "Cadeia B (HD2)"; }
private:
    ChainState& state() { return idx == 0 ? core.chanA : core.chanB; }
    opx::Chain& chain() { return idx == 0 ? core.chainA : core.chainB; }
    AppCore& core; int idx;
};

class TrioComponent : public Component, private Timer
{
public:
    explicit TrioComponent (opx::UiHost& h) : ui (new opx::TrioUi (h, true)) { setSize (opx::TrioUi::width(), opx::TrioUi::height()); }
    void paint (Graphics& g) override { JuceCanvas c (g); ui->paint (c); }
    void visibilityChanged() override { if (isShowing()) startTimerHz (25); else stopTimer(); }
    void mouseDown (const MouseEvent& e) override { ui->mouseDown (e.x, e.y, e.mods.isRightButtonDown(), false, e.mods.isShiftDown()); }
    void mouseDoubleClick (const MouseEvent& e) override { ui->mouseDown (e.x, e.y, false, true, e.mods.isShiftDown()); }
    void mouseDrag (const MouseEvent& e) override { ui->mouseDrag (e.x, e.y); }
    void mouseUp (const MouseEvent&) override { ui->mouseUp(); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { ui->wheel (e.x, e.y, w.deltaY, e.mods.isShiftDown()); }
private:
    void timerCallback() override { repaint(); }
    std::unique_ptr<opx::TrioUi> ui;
};

// ---------------------------------------------------------------- utilitarios de formulario
struct Form
{
    Component& owner; std::vector<std::pair<std::unique_ptr<Label>, Component*>> rows;
    explicit Form (Component& o) : owner (o) {}
    void add (const String& text, Component& c)
    {
        auto l = std::make_unique<Label> (String(), text); l->setJustificationType (Justification::centredLeft);
        owner.addAndMakeVisible (*l); owner.addAndMakeVisible (c); rows.push_back ({ std::move (l), &c });
    }
    void layout (Rectangle<int> a, int rowH = 28, int labelW = 190, int compW = 260)
    {
        for (auto& r : rows) { auto row = a.removeFromTop (rowH); r.first->setBounds (row.removeFromLeft (labelW)); r.second->setBounds (row.removeFromLeft (compW).reduced (0, 2)); }
    }
};

struct Page : Component { virtual void refresh() {} };

static Slider* makeSlider (Slider& s, double lo, double hi, double step, const String& suffix, double value)
{
    s.setSliderStyle (Slider::LinearHorizontal); s.setTextBoxStyle (Slider::TextBoxRight, false, 80, 22); s.setRange (lo, hi, step); s.setTextValueSuffix (suffix); s.setValue (value, dontSendNotification);
    return &s;
}

class LevelMeter : public Component
{
public:
    String name; float l = 0, r = 0;
    void set (float lin, float lin2) { l = lin; r = lin2; repaint(); }
    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff1a1c19)); g.setColour (Colours::white); g.setFont (13.0f);
        g.drawText (name, 6, 2, getWidth() - 12, 16, Justification::centredLeft);
        auto bar = [&] (float lin, int y)
        {
            const float db = Decibels::gainToDecibels (lin, -90.0f), pos = jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            g.setColour (Colour (0xff000000)); g.fillRect (6, y, getWidth() - 12, 10);
            g.setColour (db > -1.0f ? Colour (0xffd04040) : (db > -9.0f ? Colour (0xffe2bd44) : Colour (0xff4cae5a))); g.fillRect (6.0f, (float) y, (getWidth() - 12) * pos, 10.0f);
        };
        bar (l, 22); bar (r, 36);
    }
};

// ---------------------------------------------------------------- Painel
class DashboardPage : public Page
{
public:
    explicit DashboardPage (AppCore& c) : core (c)
    {
        const char* names[5] { "Entrada 1", "Entrada 2", "Saida HD1 (cadeia A)", "Saida HD2 (cadeia B)", "MPX (cadeia A)" };
        for (int i = 0; i < 5; ++i) { meters[i].name = names[i]; addAndMakeVisible (meters[i]); }
        for (auto* l : { &info, &loudA, &loudB, &mpxInfo, &st0, &st1, &fileLabel }) { addAndMakeVisible (*l); l->setJustificationType (Justification::centredLeft); }
        srcA.addItemList ({ "Entrada 1", "Entrada 2", "Arquivo de teste" }, 1); srcB.addItemList ({ "Entrada 1", "Entrada 2", "Arquivo de teste", "Mesma fonte da cadeia A" }, 1);
        srcA.setSelectedId (core.routing.srcA.load() + 1, dontSendNotification); srcB.setSelectedId (core.routing.srcB.load() + 1, dontSendNotification);
        srcA.onChange = [this] { core.routing.srcA = srcA.getSelectedId() - 1; }; srcB.onChange = [this] { core.routing.srcB = srcB.getSelectedId() - 1; };
        form.reset (new Form (*this)); form->add ("Fonte da cadeia A (FM/HD1)", srcA); form->add ("Fonte da cadeia B (HD2)", srcB);
        openBtn.setButtonText ("Abrir arquivo..."); playBtn.setButtonText ("Tocar"); stopBtn.setButtonText ("Parar"); loopBtn.setButtonText ("Repetir");
        for (auto* b : { (Component*) &openBtn, (Component*) &playBtn, (Component*) &stopBtn, (Component*) &loopBtn }) addAndMakeVisible (*b);
        openBtn.onClick = [this] { chooser = std::make_shared<FileChooser> ("Escolha um arquivo de audio", File(), "*.wav;*.mp3;*.flac;*.ogg;*.aif;*.aiff");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) { const File f = fc.getResult(); if (f.existsAsFile()) core.openFile (f); }); };
        playBtn.onClick = [this] { core.playFile (true); }; stopBtn.onClick = [this] { core.playFile (false); }; loopBtn.onClick = [this] { core.setFileLoop (loopBtn.getToggleState()); };
        title.setText ("Painel", dontSendNotification); title.setFont (Font (FontOptions (22.0f, Font::bold))); addAndMakeVisible (title);
    }
    void resized() override
    {
        auto a = getLocalBounds().reduced (16); title.setBounds (a.removeFromTop (34));
        auto row = a.removeFromTop (60); for (int i = 0; i < 5; ++i) meters[i].setBounds (row.removeFromLeft (getWidth() / 5 - 12).reduced (4, 2));
        a.removeFromTop (8); info.setBounds (a.removeFromTop (24)); loudA.setBounds (a.removeFromTop (24)); loudB.setBounds (a.removeFromTop (24)); mpxInfo.setBounds (a.removeFromTop (24));
        st0.setBounds (a.removeFromTop (24)); st1.setBounds (a.removeFromTop (24)); a.removeFromTop (10);
        form->layout (a.removeFromTop (60), 28, 240, 300); a.removeFromTop (8);
        auto fr = a.removeFromTop (30); openBtn.setBounds (fr.removeFromLeft (150).reduced (2)); playBtn.setBounds (fr.removeFromLeft (80).reduced (2)); stopBtn.setBounds (fr.removeFromLeft (80).reduced (2)); loopBtn.setBounds (fr.removeFromLeft (100).reduced (2)); fileLabel.setBounds (fr);
    }
    void refresh() override
    {
        meters[0].set (core.pkIn1[0], core.pkIn1[1]); meters[1].set (core.pkIn2[0], core.pkIn2[1]); meters[2].set (core.pkHd1[0], core.pkHd1[1]); meters[3].set (core.pkHd2[0], core.pkHd2[1]); meters[4].set (core.pkMpx, core.pkMpx);
        auto* d = core.deviceManager.getCurrentAudioDevice();
        info.setText (d ? ("Dispositivo: " + d->getName() + "  |  " + String ((int) core.sampleRate.load()) + " Hz  |  buffer " + String (core.blockSize.load()) + " amostras  |  CPU " + String (core.deviceManager.getCpuUsage() * 100.0, 1) + " %") : String ("Nenhum dispositivo de audio aberto (veja a aba Audio)"), dontSendNotification);
        loudA.setText ("Cadeia A: loudness momentaneo " + String (core.chainA.engine.meters.mom.load(), 1) + " LUFS  |  curto prazo " + String (core.chainA.engine.meters.shortT.load(), 1) + " LUFS  |  latencia HD " + String (core.chainA.latencyHdSamples() * 1000.0 / core.sampleRate.load(), 2) + " ms", dontSendNotification);
        loudB.setText ("Cadeia B: loudness momentaneo " + String (core.chainB.engine.meters.mom.load(), 1) + " LUFS  |  curto prazo " + String (core.chainB.engine.meters.shortT.load(), 1) + " LUFS", dontSendNotification);
        mpxInfo.setText (core.chainA.mpxAvailable() ? "MPX: pico " + String (core.chainA.mpxPeak.load() * 100.0f, 0) + " %  |  BS.412: " + String (core.chainA.bs412Dbr.load(), 1) + " dBr (10 s), " + String (core.chainA.bs412Dbr60.load(), 1) + " dBr (60 s), reducao " + String (core.chainA.bs412Gr.load(), 1) + " dB"
                                                     : String ("MPX indisponivel: abra a placa a 192 kHz (aba Audio) para gerar o sinal MPX"), dontSendNotification);
        st0.setText ("Stream 1: " + core.stream[0]->statusText(), dontSendNotification); st1.setText ("Stream 2: " + core.stream[1]->statusText(), dontSendNotification);
        fileLabel.setText (core.fileName().isEmpty() ? "(nenhum arquivo)" : core.fileName() + (core.filePlaying() ? "  - tocando" : ""), dontSendNotification);
    }
private:
    AppCore& core; LevelMeter meters[5]; Label title, info, loudA, loudB, mpxInfo, st0, st1, fileLabel; ComboBox srcA, srcB; std::unique_ptr<Form> form;
    TextButton openBtn, playBtn, stopBtn; ToggleButton loopBtn; std::shared_ptr<FileChooser> chooser;
};

// ---------------------------------------------------------------- Cadeia (A ou B)
class ChainPage : public Page
{
public:
    ChainPage (AppCore& c, int index) : core (c), idx (index), host (c, index), trio (host)
    {
        structure.addItemList ({ "Cinco bandas", "Cinco bandas - baixa latencia", "Cinco bandas - latencia ultrabaixa", "Duas bandas", "Cinco bandas MX", "Duas bandas MX" }, 1);
        addAndMakeVisible (structure); addAndMakeVisible (lbl); addAndMakeVisible (latLabel); addAndMakeVisible (vp);
        lbl.setText ("Estrutura de processamento:", dontSendNotification); lbl.setJustificationType (Justification::centredRight);
        vp.setViewedComponent (&trio, false); vp.setScrollBarsShown (true, true);
        structure.onChange = [this] { applyStructure(); };
        updateCombo();
    }
    void resized() override { auto a = getLocalBounds(); auto top = a.removeFromTop (38).reduced (8, 5); lbl.setBounds (top.removeFromLeft (190)); structure.setBounds (top.removeFromLeft (320)); latLabel.setBounds (top); vp.setBounds (a); }
    void refresh() override
    {
        latLabel.setText ("   Latencia de processamento: " + String ((idx == 0 ? core.chainA : core.chainB).engine.latencyMs(), 2) + " ms", dontSendNotification);
        if (! structure.isPopupActive()) updateCombo();
    }
private:
    ChainState& st() { return idx == 0 ? core.chanA : core.chanB; }
    void setP (const char* id, float v) { st().setValue (opx::paramIndex (id), v); }
    void applyStructure()
    {
        static const int bands[6] { 0, 0, 0, 1, 0, 1 }, lat[6] { 0, 1, 2, 0, 0, 0 }, mx[6] { 0, 0, 0, 0, 1, 1 };
        const int i = structure.getSelectedId() - 1; if (i < 0) return;
        setP ("struct_mode", (float) bands[i]); setP ("lat_mode", (float) lat[i]); setP ("lim_mode", (float) mx[i]);
    }
    void updateCombo()
    {
        const int b = (int) st().v[(size_t) opx::paramIndex ("struct_mode")].load(), l = (int) st().v[(size_t) opx::paramIndex ("lat_mode")].load(), m = (int) st().v[(size_t) opx::paramIndex ("lim_mode")].load();
        int id = b == 1 ? (m ? 6 : 4) : (l == 1 ? 2 : (l == 2 ? 3 : (m ? 5 : 1)));
        if (structure.getSelectedId() != id) structure.setSelectedId (id, dontSendNotification);
    }
    AppCore& core; int idx; ChainHost host; TrioComponent trio; Viewport vp; ComboBox structure; Label lbl, latLabel;
};

// ---------------------------------------------------------------- Encoder / Streaming
class StreamPanel : public Component
{
public:
    StreamPanel (AppCore& c, int index) : core (c), idx (index), form (*this)
    {
        const StreamSettings& s = core.streamSettings[idx];
        source.addItemList ({ "HD1 (cadeia A)", "HD2 (cadeia B)", "Audio FM (cadeia A)" }, 1);
        codec.addItem ("MP3 (LAME)", 1); codec.addItem ("AAC / HE-AAC (FDK-AAC)", 2); codec.addItem ("Ogg Vorbis", 3);
        for (int i = 0; i < 3; ++i) codec.setItemEnabled (i + 1, StreamWorker::codecAvailable (i));
        bitrate.addItemList ({ "32 kbps", "48 kbps", "64 kbps", "96 kbps", "128 kbps", "160 kbps", "192 kbps", "256 kbps", "320 kbps" }, 1);
        rate.addItemList ({ "44100 Hz", "48000 Hz" }, 1);
        server.addItemList ({ "Icecast 2 (PUT)", "Icecast legado (SOURCE)", "SHOUTcast v1" }, 1);
        source.setSelectedId (s.source + 1, dontSendNotification); codec.setSelectedId (s.codec + 1, dontSendNotification);
        { static const int br[9] { 32, 48, 64, 96, 128, 160, 192, 256, 320 }; int sel = 5; for (int i = 0; i < 9; ++i) if (br[i] == s.bitrate) sel = i + 1; bitrate.setSelectedId (sel, dontSendNotification); }
        rate.setSelectedId (s.sampleRate == 48000 ? 2 : 1, dontSendNotification); server.setSelectedId (s.net.server + 1, dontSendNotification);
        enabled.setToggleState (s.enabled, dontSendNotification); pub.setToggleState (s.net.isPublic, dontSendNotification); rec.setToggleState (s.record, dontSendNotification);
        host.setText (String (s.net.host), false); port.setText (String (s.net.port), false); mount.setText (String (s.net.mount), false); user.setText (String (s.net.user), false);
        pass.setText (String (s.net.password), false); pass.setPasswordCharacter ((juce_wchar) 0x2022); nameE.setText (String (s.net.name), false); genre.setText (String (s.net.genre), false); url.setText (String (s.net.url), false); recPath.setText (s.recordPath, false);
        form.add ("Conectar ao iniciar", enabled); form.add ("Fonte de audio", source); form.add ("Codec", codec); form.add ("Bitrate", bitrate); form.add ("Taxa de amostragem", rate);
        form.add ("Servidor", server); form.add ("Endereco (host)", host); form.add ("Porta", port); form.add ("Mountpoint", mount); form.add ("Usuario", user); form.add ("Senha", pass);
        form.add ("Nome da estacao", nameE); form.add ("Genero", genre); form.add ("Site (URL)", url); form.add ("Listar no diretorio", pub); form.add ("Gravar copia em arquivo", rec); form.add ("Arquivo da gravacao", recPath);
        for (auto* b : { &connectBtn, &disconnectBtn }) addAndMakeVisible (*b);
        addAndMakeVisible (status); connectBtn.setButtonText ("Conectar"); disconnectBtn.setButtonText ("Desconectar");
        auto changed = [this] { push(); };
        for (auto* cb : { &source, &codec, &bitrate, &rate, &server }) cb->onChange = changed;
        for (auto* tb : { &enabled, &pub, &rec }) tb->onClick = changed;
        for (auto* te : { &host, &port, &mount, &user, &pass, &nameE, &genre, &url, &recPath }) { te->onTextChange = changed; }
        connectBtn.onClick = [this] { push(); core.stream[idx]->connect(); }; disconnectBtn.onClick = [this] { core.stream[idx]->disconnect(); };
    }
    void resized() override { auto a = getLocalBounds().reduced (8); form.layout (a, 27, 170, 280); auto b = getLocalBounds().reduced (8).removeFromBottom (64); auto r = b.removeFromTop (30); connectBtn.setBounds (r.removeFromLeft (130).reduced (2)); disconnectBtn.setBounds (r.removeFromLeft (130).reduced (2)); status.setBounds (b); }
    void refresh() override { status.setText (core.stream[idx]->statusText(), dontSendNotification); }
    void push()
    {
        StreamSettings& s = core.streamSettings[idx]; static const int br[9] { 32, 48, 64, 96, 128, 160, 192, 256, 320 };
        s.enabled = enabled.getToggleState(); s.source = jmax (0, source.getSelectedId() - 1); s.codec = jmax (0, codec.getSelectedId() - 1); s.bitrate = br[jlimit (0, 8, bitrate.getSelectedId() - 1)];
        s.sampleRate = rate.getSelectedId() == 2 ? 48000 : 44100; s.net.server = jmax (0, server.getSelectedId() - 1); s.net.host = host.getText().toStdString(); s.net.port = port.getText().getIntValue();
        s.net.mount = mount.getText().toStdString(); s.net.user = user.getText().toStdString(); s.net.password = pass.getText().toStdString(); s.net.name = nameE.getText().toStdString();
        s.net.genre = genre.getText().toStdString(); s.net.url = url.getText().toStdString(); s.net.isPublic = pub.getToggleState(); s.record = rec.getToggleState(); s.recordPath = recPath.getText();
        if (s.record && s.recordPath.isEmpty()) { File d = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("OptiPCx Studio"); d.createDirectory(); s.recordPath = d.getChildFile ("gravacao-" + String (idx + 1) + (s.codec == opx::kMp3 ? ".mp3" : (s.codec == opx::kAac ? ".aac" : ".ogg"))).getFullPathName(); recPath.setText (s.recordPath, false); }
        core.applyStream (idx);
    }
private:
    AppCore& core; int idx; Form form; ComboBox source, codec, bitrate, rate, server; ToggleButton enabled, pub, rec; TextEditor host, port, mount, user, pass, nameE, genre, url, recPath;
    TextButton connectBtn, disconnectBtn; Label status;
public:
    void refreshAll() { refresh(); }
};

class EncoderPage : public Page
{
public:
    explicit EncoderPage (AppCore& c) : p0 (c, 0), p1 (c, 1)
    {
        addAndMakeVisible (p0); addAndMakeVisible (p1); addAndMakeVisible (t0); addAndMakeVisible (t1);
        t0.setText ("Stream 1", dontSendNotification); t1.setText ("Stream 2", dontSendNotification); for (auto* l : { &t0, &t1 }) l->setFont (Font (FontOptions (18.0f, Font::bold)));
        note.setText ("Dica: Icecast 2 usa a porta do servidor (ex.: 8000). SHOUTcast v1 usa a porta de fonte = porta + 1 (o programa soma automaticamente). Os dados enviados sao os mesmos que voce ouve na saida da cadeia escolhida.", dontSendNotification);
        addAndMakeVisible (note); note.setJustificationType (Justification::topLeft);
    }
    void resized() override { auto a = getLocalBounds().reduced (10); note.setBounds (a.removeFromBottom (44)); auto l = a.removeFromLeft (a.getWidth() / 2); t0.setBounds (l.removeFromTop (28)); p0.setBounds (l); t1.setBounds (a.removeFromTop (28)); p1.setBounds (a); }
    void refresh() override { p0.refreshAll(); p1.refreshAll(); }
private:
    StreamPanel p0, p1; Label t0, t1, note;
};

// ---------------------------------------------------------------- MPX / RDS / diversidade
class MpxPage : public Page
{
public:
    explicit MpxPage (AppCore& c) : core (c), left (*this), right (*this)
    {
        const opx::ChainExtras a = core.extras (0), b = core.extras (1); const opx::RdsConfig r = core.rdsConfig();
        preEmph.addItemList ({ "Desligada", "50 us (Europa/Brasil FM)", "75 us (Americas)" }, 1); preEmph.setSelectedId (a.preEmph + 1, dontSendNotification);
        fmOn.setToggleState (a.fmEnabled, dontSendNotification); mpxOn.setToggleState (a.mpxOn, dontSendNotification); lpf.setToggleState (a.lpf15, dontSendNotification);
        bsOn.setToggleState (a.bs412On, dontSendNotification); rdsOn.setToggleState (a.rdsOn, dontSendNotification);
        makeSlider (fmCeil, -3.0, 0.0, 0.1, " dBFS", a.fmCeilDb); makeSlider (bsThr, -6.0, 3.0, 0.1, " dBr", a.bs412Thr); makeSlider (pilot, 7.0, 10.0, 0.1, " %", a.pilotPct); makeSlider (rdsLvl, 0.5, 6.0, 0.1, " %", a.rdsPct);
        makeSlider (divFm, 0, 12000, 10, " ms", a.divFmMs); makeSlider (divHd1, 0, 12000, 10, " ms", a.divHdMs); makeSlider (divHd2, 0, 12000, 10, " ms", b.divHdMs);
        left.add ("Via FM ativa (pre-enfase + limitador)", fmOn); left.add ("Pre-enfase", preEmph); left.add ("Teto do limitador FM", fmCeil); left.add ("Gerar MPX (precisa >= 128 kHz)", mpxOn); left.add ("Filtro de 15 kHz no MPX", lpf);
        left.add ("Controle de potencia BS.412", bsOn); left.add ("Limite de potencia MPX", bsThr); left.add ("Nivel do piloto (19 kHz)", pilot); left.add ("Gerar RDS", rdsOn); left.add ("Nivel do RDS", rdsLvl);
        left.add ("Atraso de diversidade - audio FM", divFm); left.add ("Atraso de diversidade - HD1", divHd1); left.add ("Atraso de diversidade - HD2", divHd2);
        piE.setText (String::toHexString ((int) r.pi).toUpperCase(), false); psE.setText (String (r.ps), false); rtE.setText (String (r.rt), false); scrollE.setText (String (r.psScroll), false);
        makeSlider (pty, 0, 31, 1, "", r.pty); makeSlider (scrollMs, 200, 5000, 50, " ms", r.scrollMs); tp.setToggleState (r.tp, dontSendNotification); ta.setToggleState (r.ta, dontSendNotification);
        music.setToggleState (r.music, dontSendNotification); scrollOn.setToggleState (r.scrollPs, dontSendNotification);
        right.add ("PI (hexadecimal)", piE); right.add ("PS (8 caracteres)", psE); right.add ("RadioText (64)", rtE); right.add ("PTY (0 a 31)", pty); right.add ("TP (programa de transito)", tp); right.add ("TA (anuncio de transito)", ta);
        right.add ("Musica (desmarcado = fala)", music); right.add ("PS dinamico (rolagem)", scrollOn); right.add ("Texto do PS dinamico", scrollE); right.add ("Velocidade da rolagem", scrollMs);
        addAndMakeVisible (status); status.setJustificationType (Justification::topLeft);
        auto pushE = [this] { push(); };
        for (auto* t : { &fmOn, &mpxOn, &lpf, &bsOn, &rdsOn, &tp, &ta, &music, &scrollOn }) t->onClick = pushE;
        preEmph.onChange = pushE; for (auto* s : { &fmCeil, &bsThr, &pilot, &rdsLvl, &divFm, &divHd1, &divHd2, &pty, &scrollMs }) s->onValueChange = pushE;
        for (auto* e : { &piE, &psE, &rtE, &scrollE }) e->onTextChange = pushE;
    }
    void resized() override { auto a = getLocalBounds().reduced (12); status.setBounds (a.removeFromBottom (70)); auto l = a.removeFromLeft (a.getWidth() * 11 / 20); left.layout (l, 30, 250, 260); right.layout (a, 30, 190, 240); }
    void refresh() override
    {
        const bool ok = core.chainA.mpxAvailable();
        status.setText (String (ok ? "MPX disponivel (" : "MPX indisponivel (") + String ((int) core.sampleRate.load()) + " Hz). " + (ok ? "" : "Para gerar o MPX abra a placa em 192 kHz na aba Audio e envie a saida 'MPX' para um canal. ")
                        + "Pico do MPX: " + String (core.chainA.mpxPeak.load() * 100.0f, 0) + " % | BS.412: " + String (core.chainA.bs412Dbr.load(), 1) + " dBr (10 s), " + String (core.chainA.bs412Dbr60.load(), 1) + " dBr (60 s) | reducao: "
                        + String (core.chainA.bs412Gr.load(), 1) + " dB | limitador FM: " + String (core.chainA.fmGr.load(), 1) + " dB", dontSendNotification);
    }
private:
    void push()
    {
        opx::ChainExtras a = core.extras (0), b = core.extras (1);
        a.fmEnabled = fmOn.getToggleState(); a.preEmph = jmax (0, preEmph.getSelectedId() - 1); a.fmCeilDb = (float) fmCeil.getValue(); a.mpxOn = mpxOn.getToggleState(); a.lpf15 = lpf.getToggleState();
        a.bs412On = bsOn.getToggleState(); a.bs412Thr = (float) bsThr.getValue(); a.pilotPct = (float) pilot.getValue(); a.rdsOn = rdsOn.getToggleState(); a.rdsPct = (float) rdsLvl.getValue();
        a.divFmMs = (float) divFm.getValue(); a.divHdMs = (float) divHd1.getValue(); b.divHdMs = (float) divHd2.getValue();
        core.setExtras (0, a); core.setExtras (1, b);
        opx::RdsConfig r = core.rdsConfig(); r.pi = (std::uint16_t) piE.getText().getHexValue32(); r.ps = psE.getText().toStdString(); r.rt = rtE.getText().toStdString(); r.pty = (int) pty.getValue();
        r.tp = tp.getToggleState(); r.ta = ta.getToggleState(); r.music = music.getToggleState(); r.scrollPs = scrollOn.getToggleState(); r.psScroll = scrollE.getText().toStdString(); r.scrollMs = (int) scrollMs.getValue();
        core.setRds (r);
    }
    AppCore& core; Form left, right; ToggleButton fmOn, mpxOn, lpf, bsOn, rdsOn, tp, ta, music, scrollOn; ComboBox preEmph; Slider fmCeil, bsThr, pilot, rdsLvl, divFm, divHd1, divHd2, pty, scrollMs;
    TextEditor piE, psE, rtE, scrollE; Label status;
};

// ---------------------------------------------------------------- Audio e roteamento
class AudioPage : public Page
{
public:
    explicit AudioPage (AppCore& c) : core (c), selector (c.deviceManager, 0, 8, 0, 8, false, false, true, false), form (*this)
    {
        addAndMakeVisible (selector);
        StringArray pairs { "Canais 1-2", "Canais 3-4", "Canais 5-6", "Canais 7-8" };
        for (auto* cb : { &in1, &in2, &out1c, &out2c }) cb->addItemList (pairs, 1);
        StringArray outs { "HD1 (cadeia A)", "Audio FM (cadeia A, pre-MPX)", "HD2 (cadeia B)", "MPX (cadeia A, mono)", "Entrada seca (cadeia A)", "Silencio" };
        out1s.addItemList (outs, 1); out2s.addItemList (outs, 1);
        in1.setSelectedId (core.routing.in1.load() / 2 + 1, dontSendNotification); in2.setSelectedId (core.routing.in2.load() / 2 + 1, dontSendNotification);
        out1c.setSelectedId (core.routing.out1Ch.load() / 2 + 1, dontSendNotification); out2c.setSelectedId (core.routing.out2Ch.load() / 2 + 1, dontSendNotification);
        out1s.setSelectedId (core.routing.out1Src.load() + 1, dontSendNotification); out2s.setSelectedId (core.routing.out2Src.load() + 1, dontSendNotification);
        form.add ("Entrada 1 - canais", in1); form.add ("Entrada 2 - canais", in2); form.add ("Saida 1 - conteudo", out1s); form.add ("Saida 1 - canais", out1c); form.add ("Saida 2 - conteudo", out2s); form.add ("Saida 2 - canais", out2c);
        auto ch = [this] { core.routing.in1 = (in1.getSelectedId() - 1) * 2; core.routing.in2 = (in2.getSelectedId() - 1) * 2; core.routing.out1Ch = (out1c.getSelectedId() - 1) * 2; core.routing.out2Ch = (out2c.getSelectedId() - 1) * 2;
                          core.routing.out1Src = out1s.getSelectedId() - 1; core.routing.out2Src = out2s.getSelectedId() - 1; };
        for (auto* cb : { &in1, &in2, &out1c, &out2c, &out1s, &out2s }) cb->onChange = ch;
        addAndMakeVisible (hint); hint.setText ("Para o MPX FM selecione uma placa/driver que aceite 192 kHz e envie a saida 'MPX' para um canal. Em 44,1/48 kHz a via FM entrega apenas o audio pre-enfatizado.", dontSendNotification); hint.setJustificationType (Justification::topLeft);
    }
    void resized() override { auto a = getLocalBounds().reduced (12); hint.setBounds (a.removeFromBottom (44)); form.layout (a.removeFromBottom (6 * 30), 30, 220, 300); selector.setBounds (a); }
private:
    AppCore& core; AudioDeviceSelectorComponent selector; Form form; ComboBox in1, in2, out1s, out1c, out2s, out2c; Label hint;
};

// ---------------------------------------------------------------- Sistema
class SystemPage : public Page
{
public:
    explicit SystemPage (AppCore& c) : core (c)
    {
        addAndMakeVisible (text); text.setMultiLine (true); text.setReadOnly (true); text.setCaretVisible (false);
        text.setText (String::fromUTF8 (
            "OptiPCx Studio 0.1\n\n"
            "Processador de audio com duas cadeias independentes (FM/HD1 e HD2), seis estruturas de processamento, AGC de duas bandas com janela, "
            "compressor de cinco bandas, limitador MX com true-peak, controle de loudness ITU-R BS.1770-4, atraso de diversidade, "
            "gerador MPX estereo com controle de potencia ITU-R BS.412, gerador RDS e encoder de audio (MP3, AAC, Ogg Vorbis) com envio para Icecast e SHOUTcast.\n\n"
            "Projeto independente; nao e produto nem tem codigo da Orban. \"Orban\" e \"OPTIMOD\" sao marcas de seus donos.\n\n"
            "Licencas: JUCE (AGPLv3 ou comercial), LAME (LGPL), FDK-AAC (licenca Fraunhofer; verifique antes de distribuir binarios), libvorbis/libogg (BSD).\n\n"
            "Nao incluido nesta versao: uMPX (MPX por IP) e UECP/IP do RDS."));
        for (auto* b : { &saveBtn, &resetBtn, &folderBtn }) addAndMakeVisible (*b);
        saveBtn.setButtonText ("Salvar configuracoes agora"); resetBtn.setButtonText ("Restaurar padrao das cadeias"); folderBtn.setButtonText ("Abrir pasta das configuracoes");
        saveBtn.onClick = [this] { core.saveSettings(); }; resetBtn.onClick = [this] { core.chanA.reset(); core.chanB.reset(); core.chanA.applyPreset (0); core.chanB.applyPreset (0); };
        folderBtn.onClick = [] { File (File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("OptiPCx Studio")).revealToUser(); };
    }
    void resized() override { auto a = getLocalBounds().reduced (14); auto b = a.removeFromBottom (40); saveBtn.setBounds (b.removeFromLeft (230).reduced (3)); resetBtn.setBounds (b.removeFromLeft (230).reduced (3)); folderBtn.setBounds (b.removeFromLeft (230).reduced (3)); text.setBounds (a); }
private:
    AppCore& core; TextEditor text; TextButton saveBtn, resetBtn, folderBtn;
};

// ---------------------------------------------------------------- janela principal
class MainComponent : public Component, private Timer
{
public:
    explicit MainComponent (AppCore& c) : core (c)
    {
        const char* names[7] { "Painel", "Cadeia A  (FM / HD1)", "Cadeia B  (HD2)", "Encoder / Streaming", "MPX, RDS e atraso", "Audio e roteamento", "Sistema" };
        pages.add (new DashboardPage (c)); pages.add (new ChainPage (c, 0)); pages.add (new ChainPage (c, 1)); pages.add (new EncoderPage (c)); pages.add (new MpxPage (c)); pages.add (new AudioPage (c)); pages.add (new SystemPage (c));
        for (int i = 0; i < 7; ++i)
        {
            auto* b = navButtons.add (new TextButton (names[i])); b->setClickingTogglesState (true); b->setRadioGroupId (77); b->setConnectedEdges (Button::ConnectedOnTop | Button::ConnectedOnBottom);
            b->onClick = [this, i] { show (i); }; addAndMakeVisible (b); addChildComponent (pages[i]);
        }
        setSize (1320, 840); show (0); startTimerHz (10);
    }
    void paint (Graphics& g) override { g.fillAll (Colour (0xff202220)); g.setColour (Colour (0xff2e302d)); g.fillRect (0, 0, 190, getHeight()); }
    void resized() override
    {
        auto a = getLocalBounds(); auto nav = a.removeFromLeft (190).reduced (6, 10);
        for (auto* b : navButtons) b->setBounds (nav.removeFromTop (44).reduced (0, 2));
        for (auto* p : pages) p->setBounds (a);
    }
private:
    void show (int i) { current = i; for (int k = 0; k < pages.size(); ++k) pages[k]->setVisible (k == i); navButtons[i]->setToggleState (true, dontSendNotification); }
    void timerCallback() override { pages[current]->refresh(); }
    AppCore& core; OwnedArray<Page> pages; OwnedArray<TextButton> navButtons; int current = 0;
};
}

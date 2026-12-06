#include "PluginEditor.h"

namespace
{
const juce::Colour cBg (0xff181820), cPanel (0xff24242a), cFrame (0xff60606c), cHead (0xffeba53c), cTxt (0xffd0d0d6),
                   cDim (0xff828290), cBox (0xff2c2c34), cPeak (0xfff0be28), cGr (0xff3ca0eb), cLoud (0xff3cc85a), cFlash (0xffeb8c28);
inline juce::String U (const std::string& s) { return OptiProcessor::U (s); }
}

OptiEditor::OptiEditor (OptiProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    laf.setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
    laf.setColour (juce::Slider::thumbColourId, juce::Colour (0xffe1c8ff));
    laf.setColour (juce::Slider::trackColourId, juce::Colour (0xff9650c8));
    setLookAndFeel (&laf);

    const auto& defs = opx::paramDefs();
    const auto& pages = opx::uiPages();

    for (size_t pi = 0; pi < pages.size(); ++pi)
    {
        for (auto& it : opx::uiPageItems ((int) pi, opx::kUiW - 2 * opx::kUiMargin))
        {
            if (it.type != 1) continue;
            const auto& d = defs[(size_t) it.param];
            const juce::String id (d.id), lab = U (opx::uiLabel (d));
            Ctl c { (int) pi, it, nullptr, nullptr };
            auto* l = labels.add (new juce::Label ({}, lab)); l->setFont (juce::FontOptions (13.0f)); addChildComponent (l);
            if (d.kind == 1)
            {
                auto* b = buttons.add (new juce::ToggleButton ({})); addChildComponent (b);
                bAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, *b));
                c.control = b;
            }
            else if (d.kind == 2)
            {
                auto* cb = combos.add (new juce::ComboBox());
                int i = 1; for (auto& ch : d.choices) cb->addItem (U (ch), i++);
                addChildComponent (cb);
                cAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id, *cb));
                c.control = cb;
            }
            else
            {
                auto* s = sliders.add (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
                s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 18);
                s->setDoubleClickReturnValue (true, d.def);
                addChildComponent (s);
                sAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, *s));
                c.control = s;
            }
            c.label = l;
            ctls.push_back (c);
        }
    }

    for (size_t i = 0; i < pages.size(); ++i)
    {
        auto* t = tabs.add (new juce::TextButton (U (pages[i].title)));
        t->onClick = [this, i] { showPage ((int) i); };
        addAndMakeVisible (t);
    }

    for (int i = 0; i < p.getNumPrograms(); ++i) presetBox.addItem (p.getProgramName (i), i + 1);
    presetBox.setSelectedId (p.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    prevBtn.onClick = [this] { const int n = proc.getNumPrograms(); presetBox.setSelectedId ((presetBox.getSelectedId() - 2 + n) % n + 1, juce::sendNotificationSync); };
    nextBtn.onClick = [this] { const int n = proc.getNumPrograms(); presetBox.setSelectedId (presetBox.getSelectedId() % n + 1, juce::sendNotificationSync); };
    addAndMakeVisible (presetBox); addAndMakeVisible (prevBtn); addAndMakeVisible (nextBtn);

    bypassBtn.setClickingTogglesState (true);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "bypass", bypassBtn);
    addAndMakeVisible (bypassBtn);

    setSize (opx::kUiW, opx::kUiH);
    showPage (0);
    startTimerHz (25);
}

OptiEditor::~OptiEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void OptiEditor::timerCallback()
{
    const bool byp = bypassBtn.getToggleState();
    bypassBtn.setButtonText (byp ? juce::CharPointer_UTF8 ("BYPASS ATIVO") : juce::CharPointer_UTF8 ("PROCESSANDO"));
    bypassBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff287846));
    bypassBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffcd3c3c));
    bypassBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    bypassBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::white);

    // predefinicao trocada pelo host: atualiza a lista
    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    // destaque de abas e controles alterados pela predefinicao
    bool anyGlow = false;
    const auto& pages = opx::uiPages();
    for (size_t i = 0; i < pages.size(); ++i)
    {
        float g = 0; for (auto& gr : pages[i].groups) for (int pp : gr.params) g = std::max (g, proc.tracker.glow (pp));
        anyGlow = anyGlow || g > 0;
        const bool on = (int) i == currentPage;
        tabs[(int) i]->setColour (juce::TextButton::textColourOffId, g > 0 && ! on ? cFlash : cTxt);
        tabs[(int) i]->setButtonText (g > 0 && ! on ? juce::String (juce::CharPointer_UTF8 ("\xE2\x97\x8F ")) + U (pages[i].title) : U (pages[i].title));
    }
    const bool onAnalyzer = pages[(size_t) currentPage].analyzer;
    if (onAnalyzer) view.update (proc.engine.analyzer, proc.engine.sampleRate());
    repaint (0, 0, getWidth(), opx::kUiTabY);
    if (anyGlow || onAnalyzer) repaint (0, opx::kUiPageY, getWidth(), opx::kUiPageH + 6);
}

void OptiEditor::showPage (int page)
{
    currentPage = page;
    for (auto& c : ctls)
    {
        const bool vis = c.page == page;
        c.control->setVisible (vis); c.label->setVisible (vis);
    }
    for (int i = 0; i < tabs.size(); ++i)
        tabs[i]->setColour (juce::TextButton::buttonColourId, i == page ? juce::Colour (0xff3a3a48) : juce::Colour (0xff22222a));
    repaint();
}

void OptiEditor::resized()
{
    prevBtn.setBounds (10, 7, 24, 28);
    presetBox.setBounds (38, 7, 362, 28);
    nextBtn.setBounds (404, 7, 24, 28);
    bypassBtn.setBounds (440, 7, 150, 28);
    for (int i = 0; i < tabs.size(); ++i)
        tabs[i]->setBounds (opx::kUiMargin + i * (opx::kUiTabW + 2), opx::kUiTabY, opx::kUiTabW, opx::kUiTabH);

    for (auto& c : ctls)
    {
        const int x = opx::kUiMargin + c.item.x, y = opx::kUiPageY + c.item.y, w = c.item.w, h = c.item.h;
        const int lw = std::max (80, (int) (w * 0.44));
        c.label->setBounds (x, y, lw, h);
        c.control->setBounds (x + lw + 2, y, w - lw - 2, h);
    }
}

void OptiEditor::paintBridge (juce::Graphics& g)
{
    auto& m = proc.engine.meters;
    const float target = *proc.apvts.getRawParameterValue ("ld_tgt");
    const auto groups = opx::bridgeGroups (m, target);
    const int top = opx::kUiBridgeY + 22, bot = opx::kUiBridgeY + opx::kUiBridgeH - 22, h = bot - top;
    int x = opx::kUiMargin;
    g.setFont (juce::FontOptions (11.0f));
    for (const auto& gr : groups)
    {
        const int barW = 15, gap = 4, scaleW = 26, gw = opx::bridgeGroupW (gr);
        g.setColour (cTxt);
        g.drawText (U (gr.title), x, opx::kUiBridgeY + 2, gw, 18, juce::Justification::centredLeft);
        for (int k = 0; k <= 4; ++k)
        {
            const float v = gr.type == 1 ? gr.hi * k / 4.0f : gr.hi - (gr.hi - gr.lo) * k / 4.0f;
            g.setColour (juce::Colour (0xff9696a0));
            g.drawText (juce::String ((int) std::lround (v)), x, top + (h * k) / 4 - 7, scaleW - 2, 14, juce::Justification::centredRight);
        }
        for (int i = 0; i < gr.n; ++i)
        {
            const int bx = x + scaleW + i * (barW + gap);
            g.setColour (cBox); g.fillRect (bx, top, barW, h);
            const float nrm = opx::bridgeNorm (gr, gr.v[i]);
            g.setColour (gr.type == 1 ? cGr : (opx::bridgeIsLoud (gr) ? cLoud : cPeak));
            if (gr.type == 1) g.fillRect (bx, top, barW, (int) (h * nrm));
            else if (gr.type == 2)
            {
                const int mid = top + h / 2, y = bot - (int) (h * nrm);
                g.fillRect (bx, std::min (mid, y), barW, std::abs (mid - y));
            }
            else g.fillRect (bx, bot - (int) (h * nrm), barW, (int) (h * nrm));
            g.setColour (cDim);
            g.drawText (gr.labels[i], bx - 6, bot + 2, barW + 12, 16, juce::Justification::centred);
        }
        x += gw + 8;
    }
    g.setColour (cTxt); g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("OptiPCx", opx::kUiW - 190, opx::kUiBridgeY + 50, 180, 34, juce::Justification::centredRight);
    g.setColour (cHead); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("N A T I V O", opx::kUiW - 190, opx::kUiBridgeY + 84, 180, 20, juce::Justification::centredRight);
    g.setColour (cDim); g.setFont (juce::FontOptions (11.0f));
    g.drawText (juce::CharPointer_UTF8 ("Processador de \xC3\xA1udio para broadcast"), opx::kUiW - 250, opx::kUiBridgeY + 106, 240, 18, juce::Justification::centredRight);

    const auto leds = opx::bridgeLeds (m);   // gates, fala/musica
    for (size_t i = 0; i < leds.size(); ++i)
    {
        const int lx = opx::kUiW - 262 + (int) i * 64, ly = opx::kUiBridgeY + 140;
        g.setColour (leds[i].on ? (i < 2 ? juce::Colour (0xfff0aa28) : cLoud) : juce::Colour (0xff3e3e48)); g.fillRect (lx, ly, 10, 10);
        g.setColour (leds[i].on ? cTxt : cDim); g.drawText (U (leds[i].label), lx + 13, ly - 4, 50, 18, juce::Justification::centredLeft);
    }
    g.setColour (cHead);
    g.drawText (m.structure.load() > 0.5f ? "ESTRUTURA: 2 BANDAS" : "ESTRUTURA: 5 BANDAS", opx::kUiW - 262, opx::kUiBridgeY + 158, 252, 18, juce::Justification::centredRight);
}

void OptiEditor::paintAnalyzer (juce::Graphics& g)
{
    const int y0 = opx::kUiPageY + 8, h = opx::kUiPageH - 20;
    const juce::Rectangle<int> sc (10, y0, 390, h), sp (412, y0, opx::kUiW - 422, h);
    g.setColour (cBox); g.fillRect (sc); g.fillRect (sp);
    g.setColour (cFrame); g.drawRect (sc); g.drawRect (sp);
    g.setColour (cHead); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (juce::CharPointer_UTF8 ("Oscilosc\xC3\xB3pio (sa\xC3\xADda)"), sc.getX() + 8, sc.getY() + 2, sc.getWidth() - 16, 18, juce::Justification::centredLeft);
    g.drawText (juce::CharPointer_UTF8 ("Analisador de espectro (verde = sa\xC3\xADda, cinza = entrada)"), sp.getX() + 8, sp.getY() + 2, sp.getWidth() - 16, 18, juce::Justification::centredLeft);

    const int sx0 = sp.getX() + 8, sw = sp.getWidth() - 16, sy0 = sp.getY() + 24, sy1 = sp.getBottom() - 18;
    g.setFont (juce::FontOptions (10.0f));
    for (int db = 0; db >= -90; db -= 20)
    {
        const int y = sy0 + (int) ((sy1 - sy0) * (-db / 90.0f));
        g.setColour (juce::Colour (0xff3e3e48)); g.drawHorizontalLine (y, (float) sx0, (float) (sx0 + sw));
        g.setColour (juce::Colour (0xff9696a0)); g.drawText (juce::String (db), sx0 + 2, y - 12, 36, 12, juce::Justification::left);
    }
    for (double f : { 50.0, 100.0, 500.0, 1000.0, 5000.0, 10000.0, 20000.0 })
    {
        const int x = sx0 + (int) (sw * std::log (f / 20.0) / std::log (1000.0));
        g.setColour (juce::Colour (0xff3e3e48)); g.drawVerticalLine (x, (float) sy0, (float) sy1);
        g.setColour (juce::Colour (0xff9696a0));
        g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), x - 16, sy1 + 2, 32, 14, juce::Justification::centred);
    }
    auto curve = [&] (const std::vector<float>& s, juce::Colour col, float thick)
    {
        juce::Path p; const int P = opx::AnalyzerView::P;
        for (int i = 0; i < P; ++i)
        {
            const float x = (float) sx0 + (float) sw * (float) i / (float) (P - 1), y = (float) sy0 + (float) (sy1 - sy0) * juce::jlimit (0.0f, 1.0f, -s[(size_t) i] / 90.0f);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (col); g.strokePath (p, juce::PathStrokeType (thick));
    };
    curve (view.specIn, juce::Colour (0xff828290), 1.0f);
    curve (view.specOut, cLoud, 2.0f);

    const float cy = (float) (sc.getY() + 24 + sc.getBottom() - 8) / 2.0f, amp = (float) (sc.getHeight() - 40) / 2.0f;
    g.setColour (juce::Colour (0xff3e3e48)); g.drawHorizontalLine ((int) cy, (float) sc.getX() + 6, (float) sc.getRight() - 6);
    juce::Path sp2; const int n = (int) view.scope.size();
    for (int i = 0; i < n; ++i)
    {
        const float x = (float) sc.getX() + 6.0f + (float) (sc.getWidth() - 12) * (float) i / (float) (n - 1), y = cy - amp * juce::jlimit (-1.0f, 1.0f, view.scope[(size_t) i]);
        if (i == 0) sp2.startNewSubPath (x, y); else sp2.lineTo (x, y);
    }
    g.setColour (cPeak); g.strokePath (sp2, juce::PathStrokeType (1.0f));
}

void OptiEditor::paint (juce::Graphics& g)
{
    g.fillAll (cBg);

    // descricao da predefinicao + resumo do que mudou
    const auto& ps = opx::presets();
    juce::String desc = U (ps[(size_t) juce::jlimit (0, (int) ps.size() - 1, proc.getCurrentProgram())].desc);
    const auto age = opx::ChangeTracker::nowMs() - proc.tracker.lastAt.load();
    if (proc.tracker.lastAt.load() != 0 && age < 6000)
        desc << "   [" << proc.tracker.lastCount.load() << juce::CharPointer_UTF8 (" ajustes alterados - destacados em laranja]");
    g.setColour (cDim); g.setFont (juce::FontOptions (11.0f));
    g.drawFittedText (desc, 602, 3, opx::kUiW - 612, opx::kUiBarH - 4, juce::Justification::centredLeft, 2);

    g.setColour (cPanel); g.fillRect (0, opx::kUiBridgeY, getWidth(), opx::kUiBridgeH);
    paintBridge (g);

    g.setColour (juce::Colour (0xff3a3a48)); g.fillRect (0, opx::kUiPageY - 2, getWidth(), getHeight());
    g.setColour (cBg); g.fillRect (4, opx::kUiPageY, getWidth() - 8, getHeight() - opx::kUiPageY - 4);

    const auto& pg = opx::uiPages()[(size_t) currentPage];
    if (pg.analyzer) { paintAnalyzer (g); return; }
    for (auto& it : opx::uiPageItems (currentPage, opx::kUiW - 2 * opx::kUiMargin))
    {
        const juce::Rectangle<int> r (opx::kUiMargin + it.x, opx::kUiPageY + it.y, it.w, it.h);
        if (it.type == 0)
        {
            g.setColour (cFrame); g.drawRect (r, 1);
            g.setColour (cHead); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawText (U (pg.groups[(size_t) it.group].title), r.getX() + 8, r.getY() + 3, r.getWidth() - 16, 18, juce::Justification::centredLeft);
        }
        else
        {
            const float glow = proc.tracker.glow (it.param);
            if (glow > 0.0f)   // realce laranja nos controles que a predefinicao alterou
            {
                g.setColour (cFlash.withAlpha (0.45f * glow));
                g.fillRect (r.expanded (3, 1));
            }
        }
    }
}

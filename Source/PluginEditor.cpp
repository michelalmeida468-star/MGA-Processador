#include "PluginEditor.h"

namespace
{
const juce::Colour cBg (0xff181820), cPanel (0xff24242a), cFrame (0xff60606c), cHead (0xffeba53c), cTxt (0xffd0d0d6),
                   cDim (0xff828290), cBox (0xff2c2c34), cPeak (0xfff0be28), cGr (0xff3ca0eb), cLoud (0xff3cc85a);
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
            const juce::String id (d.id), lab (opx::uiLabel (d));
            Ctl c { (int) pi, it, nullptr, nullptr };
            if (d.kind == 1)
            {
                auto* l = labels.add (new juce::Label ({}, lab)); l->setFont (juce::FontOptions (13.0f)); addChildComponent (l);
                auto* b = buttons.add (new juce::ToggleButton ({})); addChildComponent (b);
                bAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, *b));
                c.control = b; c.label = l;
            }
            else if (d.kind == 2)
            {
                auto* l = labels.add (new juce::Label ({}, lab)); l->setFont (juce::FontOptions (13.0f)); addChildComponent (l);
                auto* cb = combos.add (new juce::ComboBox());
                int i = 1; for (auto& ch : d.choices) cb->addItem (juce::String (ch), i++);
                addChildComponent (cb);
                cAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id, *cb));
                c.control = cb; c.label = l;
            }
            else
            {
                auto* l = labels.add (new juce::Label ({}, lab)); l->setFont (juce::FontOptions (13.0f)); addChildComponent (l);
                auto* s = sliders.add (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
                s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 18);
                s->setDoubleClickReturnValue (true, d.def);
                addChildComponent (s);
                sAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, *s));
                c.control = s; c.label = l;
            }
            ctls.push_back (c);
        }
    }

    for (size_t i = 0; i < pages.size(); ++i)
    {
        auto* t = tabs.add (new juce::TextButton (juce::String (pages[i].title)));
        t->setClickingTogglesState (false);
        t->onClick = [this, i] { showPage ((int) i); };
        addAndMakeVisible (t);
    }

    for (int i = 0; i < p.getNumPrograms(); ++i) presetBox.addItem (p.getProgramName (i), i + 1);
    presetBox.setSelectedId (p.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    prevBtn.onClick = [this] { const int n = proc.getNumPrograms(); presetBox.setSelectedId ((presetBox.getSelectedId() - 2 + n) % n + 1, juce::sendNotificationSync); };
    nextBtn.onClick = [this] { const int n = proc.getNumPrograms(); presetBox.setSelectedId (presetBox.getSelectedId() % n + 1, juce::sendNotificationSync); };
    addAndMakeVisible (presetBox); addAndMakeVisible (prevBtn); addAndMakeVisible (nextBtn);

    setSize (opx::kUiW, opx::kUiH);
    showPage (0);
    startTimerHz (25);
}

OptiEditor::~OptiEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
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
    prevBtn.setBounds (10, 6, 24, 26);
    presetBox.setBounds (38, 6, 422, 26);
    nextBtn.setBounds (464, 6, 24, 26);
    for (int i = 0; i < tabs.size(); ++i)
        tabs[i]->setBounds (opx::kUiMargin + i * (opx::kUiTabW + 2), opx::kUiTabY, opx::kUiTabW, opx::kUiTabH);

    for (auto& c : ctls)
    {
        const int x = opx::kUiMargin + c.item.x, y = opx::kUiPageY + c.item.y, w = c.item.w, h = c.item.h;
        const int lw = std::max (70, (int) (w * 0.40));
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
        const int barW = 15, gap = 4, scaleW = 26, gw = scaleW + gr.n * (barW + gap);
        g.setColour (cTxt);
        g.drawText (gr.title, x, opx::kUiBridgeY + 2, std::max (gw, 70), 18, juce::Justification::centredLeft);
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
            const bool isLoud = juce::String (gr.title) == "Loudness" || juce::String (gr.title) == "LU";
            g.setColour (gr.type == 1 ? cGr : (isLoud ? cLoud : cPeak));
            if (gr.type == 1) g.fillRect (bx, top, barW, (int) (h * nrm));
            else if (gr.type == 2)
            {
                const int mid = top + h / 2, y = bot - (int) (h * nrm);
                g.fillRect (bx, std::min (mid, y), barW, std::abs (mid - y));
            }
            else g.fillRect (bx, bot - (int) (h * nrm), barW, (int) (h * nrm));
            g.setColour (cDim);
            g.drawText (gr.labels[i], bx - 4, bot + 2, barW + 8, 16, juce::Justification::centred);
        }
        x += gw + 14;
    }
    g.setColour (cTxt); g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("OptiPCx", opx::kUiW - 190, opx::kUiBridgeY + 50, 180, 34, juce::Justification::centredRight);
    g.setColour (cHead); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("N A T I V E", opx::kUiW - 190, opx::kUiBridgeY + 84, 180, 20, juce::Justification::centredRight);
    g.setColour (cDim); g.setFont (juce::FontOptions (11.0f));
    g.drawText ("Broadcast Audio Processor", opx::kUiW - 230, opx::kUiBridgeY + 106, 220, 18, juce::Justification::centredRight);
}

void OptiEditor::paint (juce::Graphics& g)
{
    g.fillAll (cBg);
    g.setColour (cPanel); g.fillRect (0, opx::kUiBridgeY, getWidth(), opx::kUiBridgeH);
    paintBridge (g);

    // moldura da pagina
    g.setColour (juce::Colour (0xff3a3a48)); g.fillRect (0, opx::kUiPageY - 2, getWidth(), getHeight());
    g.setColour (cBg); g.fillRect (4, opx::kUiPageY, getWidth() - 8, getHeight() - opx::kUiPageY - 4);

    const auto& pg = opx::uiPages()[(size_t) currentPage];
    for (auto& it : opx::uiPageItems (currentPage, opx::kUiW - 2 * opx::kUiMargin))
    {
        if (it.type != 0) continue;
        const juce::Rectangle<int> r (opx::kUiMargin + it.x, opx::kUiPageY + it.y, it.w, it.h);
        g.setColour (cFrame); g.drawRect (r, 1);
        g.setColour (cHead); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (juce::String (pg.groups[(size_t) it.group].title), r.getX() + 8, r.getY() + 3, r.getWidth() - 16, 18, juce::Justification::centredLeft);
    }
}

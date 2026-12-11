#include "PluginEditor.h"
#include "MgaEncoderLogo.h"

namespace
{
inline juce::Colour col (opx::Color c) { return juce::Colour (0xff000000u | (juce::uint32) c); }

// Canvas -> juce::Graphics
struct JuceCanvas : opx::Canvas
{
    juce::Graphics& g;
    explicit JuceCanvas (juce::Graphics& gr) : g (gr) {}
    static juce::Font font (int size, bool bold) { return juce::Font (juce::FontOptions ((float) size, bold ? juce::Font::bold : juce::Font::plain)); }

    static juce::Image& mgaLogo()
    {
        static juce::Image image = []
        {
            juce::MemoryOutputStream decoded;
            juce::Base64::convertFromBase64 (decoded, juce::String (mga_logo::pngBase64));
            juce::MemoryInputStream stream (decoded.getMemoryBlock(), false);
            juce::PNGImageFormat png;
            return png.decodeImage (stream);
        }();
        return image;
    }
    void drawMGAEncoderLogo (int x, int y, int w, int h) override
    {
        auto& logo = mgaLogo();
        if (logo.isValid()) g.drawImage (logo, juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h));
    }
    void fillRect (int x, int y, int w, int h, opx::Color c) override { if (w > 0 && h > 0) { g.setColour (col (c)); g.fillRect (x, y, w, h); } }
    void frameRect (int x, int y, int w, int h, opx::Color c) override { if (w > 0 && h > 0) { g.setColour (col (c)); g.drawRect (x, y, w, h, 1); } }
    void line (int x1, int y1, int x2, int y2, opx::Color c, int t) override { g.setColour (col (c)); g.drawLine ((float) x1, (float) y1, (float) x2, (float) y2, (float) t); }
    void polyline (const std::vector<int>& xy, opx::Color c, int t) override
    {
        if (xy.size() < 4) return;
        juce::Path p; p.startNewSubPath ((float) xy[0], (float) xy[1]);
        for (size_t i = 2; i + 1 < xy.size(); i += 2) p.lineTo ((float) xy[i], (float) xy[i + 1]);
        g.setColour (col (c)); g.strokePath (p, juce::PathStrokeType ((float) t));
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
        g.drawText (juce::String::fromUTF8 (s.c_str()), x, y, w, h, align == 0 ? juce::Justification::centredLeft : (align == 1 ? juce::Justification::centred : juce::Justification::centredRight), true);
    }
    int textWidth (const std::string& s, int size, bool bold) override
    {
        juce::GlyphArrangement ga; ga.addLineOfText (font (size, bold), juce::String::fromUTF8 (s.c_str()), 0.0f, 0.0f);
        return (int) std::ceil (ga.getBoundingBox (0, -1, true).getWidth());
    }
    void clip (int x, int y, int w, int h) override { g.saveState(); g.reduceClipRegion (x, y, w, h); }
    void unclip() override { g.restoreState(); }
};
}

OptiEditor::OptiEditor (OptiProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    for (const auto& d : opx::paramDefs()) params.push_back (static_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (juce::String (d.id))));
    ui.reset (new opx::TrioUi (*this));
    setSize (opx::TrioUi::width(), opx::TrioUi::height());
    startTimerHz (25);
}

void OptiEditor::paint (juce::Graphics& g) { JuceCanvas c (g); ui->paint (c); }

void OptiEditor::mouseDown (const juce::MouseEvent& e) { ui->mouseDown (e.x, e.y, e.mods.isRightButtonDown(), false, e.mods.isShiftDown()); }
void OptiEditor::mouseDoubleClick (const juce::MouseEvent& e) { ui->mouseDown (e.x, e.y, false, true, e.mods.isShiftDown()); }
void OptiEditor::mouseDrag (const juce::MouseEvent& e) { ui->mouseDrag (e.x, e.y); }
void OptiEditor::mouseUp (const juce::MouseEvent&) { ui->mouseUp(); }
void OptiEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { ui->wheel (e.x, e.y, w.deltaY, e.mods.isShiftDown()); }

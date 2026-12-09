#include "Ui.h"

class OptiPCxStudioApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "OptiPCx Studio"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String&) override
    {
        laf.setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
        juce::LookAndFeel::setDefaultLookAndFeel (&laf);
        core.reset (new AppCore());
        core->start();
        window.reset (new Window (*core));
        for (int i = 0; i < 2; ++i) if (core->streamSettings[i].enabled) core->stream[i]->connect();
    }
    void shutdown() override
    {
        window.reset();
        if (core) core->shutdown();
        core.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
    void systemRequestedQuit() override { quit(); }

private:
    class Window : public juce::DocumentWindow
    {
    public:
        explicit Window (AppCore& c) : juce::DocumentWindow ("OptiPCx Studio", juce::Colour (0xff202220), juce::DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true); setContentOwned (new ui_app::MainComponent (c), true);
            setResizable (true, true); setResizeLimits (1000, 600, 3000, 2000); centreWithSize (getWidth(), getHeight()); setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    juce::LookAndFeel_V4 laf; std::unique_ptr<AppCore> core; std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (OptiPCxStudioApp)

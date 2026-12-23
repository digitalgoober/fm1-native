// The FM-1 Native app (the standalone build): one FM-1, or two side by side (A and B), each with its
// own firmware, controller and MIDI channel, mixed to one audio output. Each FM-1 is a full plugin
// instance, so the BeatStep Pro companion, the VIBE FM Link controllers and the Firmware Hub all work
// as they do in a host.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Theme.h"
#include "FourTrack.h"
#include "TapePanel.h"
#include "Skins.h"
#include "FxChain.h"
#include "FxPanel.h"

namespace
{
juce::PropertiesFile::Options settingsOptions()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "FM-1 Native App";
    o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
    o.folderName = "FM-1 Native";
    return o;
}

// Both FM-1s into one stereo output: a processor of its own (with a stereo bus, so the audio player
// gives it the device's outputs) that runs A and B and adds them up
class Mixer : public juce::AudioProcessor
{
public:
    Mixer (FM1Processor& a, FM1Processor& b, FourTrack& t, FxChain* f)
        : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)), fm { &a, &b }, tape (t), fx (f) {}

    std::atomic<bool> two { true };

    void prepareToPlay (double rate, int block) override
    {
        for (auto* p : fm)
        {
            p->setPlayConfigDetails (0, 2, rate, block);
            p->prepareToPlay (rate, block);
        }
        for (auto& b : bufs) b.setSize (2, juce::jmax (block, 4096));
        tape.prepare (rate);
        for (int i = 0; i < 2; ++i) fx[i].prepare (rate, block);
    }
    void releaseResources() override { for (auto* p : fm) p->releaseResources(); }
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainInputChannelSet().isDisabled() && ! l.getMainOutputChannelSet().isDisabled();
    }
    // A and B live, each also to the 4-track (which records them and adds its playback)
    void processBlock (juce::AudioBuffer<float>& out, juce::MidiBuffer&) override
    {
        const int n = out.getNumSamples();
        out.clear();
        for (auto& b : bufs) if (b.getNumSamples() < n) b.setSize (2, n, false, false, true);
        for (int i = 0; i < 2; ++i)
        {
            juce::AudioBuffer<float> b (bufs[i].getArrayOfWritePointers(), 2, n);
            b.clear();
            if (i == 0 || two.load())
            {
                juce::MidiBuffer none;
                fm[i]->processBlock (b, none);
                // its DAC model and effects, heard live and recorded by the 4-track
                // delays follow the BeatStep Pro's clock when it runs, else 120
                const double bsp = fm[i]->beatstep->getBpm();
                fx[i].bpm = bsp > 0.0 ? bsp : fm[i]->getHostBpm();
                fx[i].process (b.getWritePointer (0), b.getWritePointer (1), n);
                for (int ch = 0; ch < out.getNumChannels(); ++ch)
                    out.addFrom (ch, 0, b, juce::jmin (ch, 1), 0, n);
            }
        }
        tape.process (bufs[0].getArrayOfReadPointers(), bufs[1].getArrayOfReadPointers(), out.getArrayOfWritePointers(), out.getNumChannels(), n);
        tape.limitMaster (out.getArrayOfWritePointers(), out.getNumChannels(), n);
        for (int ch = 0; ch < juce::jmin (2, out.getNumChannels()); ++ch)
            tape.outPeak[ch].store (juce::jmax (tape.outPeak[ch].load(), out.getMagnitude (ch, 0, n)));
    }

    const juce::String getName() const override { return "FM-1 Native"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

private:
    FM1Processor* fm[2];
    FourTrack& tape;
    FxChain* fx;
    juce::AudioBuffer<float> bufs[2];
};

class Engine
{
public:
    Engine()
    {
        for (int i = 0; i < 2; ++i)
        {
            own[i].reset (dynamic_cast<FM1Processor*> (createPluginFilter()));
            own[i]->setSide (i);
            fm[i] = own[i].get();
        }
        mixer = std::make_unique<Mixer> (*fm[0], *fm[1], tape, fx);
        player.setProcessor (mixer.get());
    }

    ~Engine()
    {
        devices.removeAudioCallback (&player);
        player.setProcessor (nullptr);
    }

    void start (const juce::XmlElement* saved)
    {
        auto err = devices.initialise (0, 2, saved, true);
        if (err.isNotEmpty() || devices.getCurrentAudioDevice() == nullptr)
            devices.initialiseWithDefaultDevices (0, 2);
        devices.addAudioCallback (&player);
    }

    void setTwo (bool on) { mixer->two.store (on); }

    juce::AudioDeviceManager devices;
    FM1Processor* fm[2] {};
    FourTrack tape;
    FxChain fx[2];

private:
    std::unique_ptr<FM1Processor> own[2];
    std::unique_ptr<Mixer> mixer;
    juce::AudioProcessorPlayer player;
};

class AppContent : public juce::Component, private juce::Timer
{
public:
    AppContent()
    {
        settings = std::make_unique<juce::PropertiesFile> (settingsOptions());
        for (int i = 0; i < 2; ++i)
        {
            juce::MemoryBlock mb;
            if (mb.fromBase64Encoding (settings->getValue (i == 0 ? "stateA" : "stateB")) && mb.getSize() > 0)
                engine.fm[i]->setStateInformation (mb.getData(), (int) mb.getSize());
            engine.fm[i]->setSide (i);
            editor[i].reset (dynamic_cast<FM1Editor*> (engine.fm[i]->createEditorIfNeeded()));
            editor[i]->setFixedScale (true);
            addChildComponent (*editor[i]);
        }
        two = settings->getBoolValue ("two", true);
        view = settings->getIntValue ("view", 2);
        engine.fx[0].fromString (settings->getValue ("fxA"));
        engine.fx[1].fromString (settings->getValue ("fxB"));
        tapePanel.recordingsFolder = [this] { return recordFolder(); };
        tapePanel.externalBpm = [this] { return engine.fm[0]->beatstep->getBpm(); };
        tapePanel.setTitle (settings->getValue ("tapeTitle", "FM-1 native sessions"));
        tapePanel.onTitleChange = [this] (const juce::String& t) { settings->setValue ("tapeTitle", t); };
        tapePanel.onShowFx = [this] (int i, juce::Rectangle<int> r) { showFx (i, getLocalArea (&tapePanel, r)); };
        tapePanel.twoInputs = [this] { return two; };
        tapePanel.onTapeChange = [this] (const juce::File& f) { settings->setValue ("tape", f.getFullPathName()); };
        engine.tape.clickOn = settings->getBoolValue ("click", false);
        engine.tape.countIn = settings->getBoolValue ("countIn", true);
        engine.tape.clickBpm = settings->getDoubleValue ("clickBpm", 120.0);
        addChildComponent (tapePanel);
        auto audio = settings->getXmlValue ("audio");
        engine.start (audio.get());
        // the tape that was loaded last time (once the device has set the rate)
        if (auto last = juce::File (settings->getValue ("tape")); settings->getValue ("tape").isNotEmpty() && last.existsAsFile())
            tapePanel.openTape (last);
        engine.setTwo (two);
        layout();
        setSize (1280, 800);
        startTimer (10000);
    }

    ~AppContent() override
    {
        tapePanel.saveIfDirty();
        save();
        for (int i = 0; i < 2; ++i)
        {
            editor[i].reset();
        }
    }

    void saveAll() { tapePanel.saveIfDirty(); save(); settings->saveIfNeeded(); }

    void save()
    {
        for (int i = 0; i < 2; ++i)
        {
            juce::MemoryBlock mb;
            engine.fm[i]->getStateInformation (mb);
            settings->setValue (i == 0 ? "stateA" : "stateB", mb.toBase64Encoding());
        }
        settings->setValue ("two", two);
        settings->setValue ("view", view);
        settings->setValue ("click", engine.tape.clickOn.load());
        settings->setValue ("countIn", engine.tape.countIn.load());
        settings->setValue ("clickBpm", engine.tape.clickBpm.load());
        settings->setValue ("fxA", engine.fx[0].toString());
        settings->setValue ("fxB", engine.fx[1].toString());
        if (auto xml = engine.devices.createStateXml())
            settings->setValue ("audio", xml.get());
        settings->saveIfNeeded();
    }

    static constexpr int barH = 40;
    juce::Rectangle<int> oneArea() const   { return { 16, 7, 70, 26 }; }
    juce::Rectangle<int> twoArea() const   { return { 86, 7, 90, 26 }; }
    // the view tabs: A, B, A + B and 4-TRACK with two FM-1s; FM-1 and 4-TRACK with one
    struct Tab { juce::Rectangle<int> r; const char* name; int view; };
    std::vector<Tab> tabs() const
    {
        if (two) return { { { 210, 7, 50, 26 }, "A", 0 }, { { 260, 7, 50, 26 }, "B", 1 }, { { 310, 7, 70, 26 }, "A + B", 2 }, { { 380, 7, 90, 26 }, "4-TRACK", 3 } };
        return { { { 210, 7, 70, 26 }, "FM-1", 0 }, { { 280, 7, 90, 26 }, "4-TRACK", 3 } };
    }
    bool tapeView() const { return view == 3; }
    juce::Rectangle<int> audioArea() const { return { getWidth() - 116, 7, 100, 26 }; }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (tapeView() ? juce::Colour (0xff151413) : juce::Colour (0xffdedcd6));
        g.setColour (Theme::paper);
        g.fillRect (0, 0, getWidth(), barH);
        g.setColour (Theme::ink);
        g.fillRect (0, barH - 2, getWidth(), 2);
        auto seg = [&] (juce::Rectangle<int> r, const juce::String& t, bool on)
        {
            if (on) { g.setColour (Theme::ink); g.fillRect (r); }
            g.setColour (Theme::ink);
            g.drawRect (r.toFloat(), 1.5f);
            g.setColour (on ? Theme::paper : Theme::ink);
            g.setFont (Theme::mono (12.0f));
            g.drawText (t, r, juce::Justification::centred);
        };
        seg (oneArea(), "ONE", ! two);
        seg (twoArea(), "TWO FM-1s", two);
        for (auto& t : tabs())
            seg (t.r, t.name, t.view == 3 ? tapeView() : two ? view == t.view : ! tapeView());
        seg (audioArea(), "SETTINGS", false);
        if (two && view == 2 && ! tapeView())
        {
            g.setColour (Theme::ink);
            g.setFont (Theme::mono (11.0f));
            for (int i = 0; i < 2; ++i)
                if (editor[i]->isVisible())
                {
                    auto b = editor[i]->getBoundsInParent();
                    g.drawText (i == 0 ? "FM-1 A" : "FM-1 B", b.getX(), b.getY() - 18, 200, 16, juce::Justification::bottomLeft);
                }
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        auto p = e.getPosition();
        if (oneArea().contains (p)) { two = false; engine.setTwo (false); }
        else if (twoArea().contains (p)) { two = true; engine.setTwo (true); }
        else if (audioArea().contains (p)) { showSettingsMenu(); return; }
        else if (const auto ts = tabs(); std::any_of (ts.begin(), ts.end(), [&] (const Tab& t) { return t.r.contains (p); }))
        {
            for (auto& t : ts)
                if (t.r.contains (p)) view = t.view;
        }
        else return;
        layout();
        repaint();
    }

    void resized() override { layout(); }

private:
    // each FM-1's editor is 1240 x 720; it's scaled so that the 240 x 240 screen lands on whole device
    // pixels when it can be, else just to fit
    void layout()
    {
        if (editor[0] == nullptr) return;
        auto area = getLocalBounds().withTrimmedTop (barH);
        area = area.reduced (10);
        const bool showA = ! tapeView() && (! two || view != 1), showB = ! tapeView() && two && view != 0;
        tapePanel.setVisible (tapeView());
        editor[0]->setVisible (showA);
        editor[1]->setVisible (showB);
        const double ds = juce::jmax (1.0, (double) juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->scale);
        const int W = FM1Editor::baseW, H = FM1Editor::baseH;

        auto fit = [&] (juce::Rectangle<int> r) -> float
        {
            const double fmax = juce::jmin ((double) r.getWidth() / W, (double) r.getHeight() / H);
            const int m = (int) std::floor (fmax * ds);    // device pixels per screen pixel
            return m >= 1 ? (float) (m / ds) : (float) juce::jmax (0.1, fmax);
        };
        auto place = [&] (juce::Component& ed, juce::Rectangle<int> r)
        {
            const float f = fit (r);
            const float x = std::round ((float) r.getX() + ((float) r.getWidth() - W * f) * 0.5f);
            const float y = std::round ((float) r.getY() + ((float) r.getHeight() - H * f) * 0.5f);
            ed.setTopLeftPosition (0, 0);
            ed.setTransform (juce::AffineTransform::scale (f).translated (x, y));
        };
        static_assert (TapePanel::baseW == FM1Editor::baseW && TapePanel::baseH == FM1Editor::baseH, "the 4-track is drawn at the FM-1's size");
        if (tapeView())
        {
            // no pixel screen to keep sharp: the deck fills the window
            const float f = (float) juce::jmin ((double) area.getWidth() / W, (double) area.getHeight() / H);
            tapePanel.setTopLeftPosition (0, 0);
            tapePanel.setTransform (juce::AffineTransform::scale (f).translated (std::round ((float) area.getX() + ((float) area.getWidth() - W * f) * 0.5f),
                                                                                 std::round ((float) area.getY() + ((float) area.getHeight() - H * f) * 0.5f)));
        }
        else if (showA && showB)
        {
            // side by side or stacked, whichever shows them bigger
            auto sideA = area.withWidth (area.getWidth() / 2), sideB = area.withTrimmedLeft (area.getWidth() / 2);
            auto topA = area.withHeight (area.getHeight() / 2).withTrimmedTop (18), topB = area.withTrimmedTop (area.getHeight() / 2).withTrimmedTop (18);
            sideA = sideA.withTrimmedTop (18); sideB = sideB.withTrimmedTop (18);
            if (fit (sideA) >= fit (topA)) { place (*editor[0], sideA.reduced (4, 0)); place (*editor[1], sideB.reduced (4, 0)); }
            else { place (*editor[0], topA); place (*editor[1], topB); }
        }
        else if (showA || showB)
        {
            place (*editor[showA ? 0 : 1], area);
        }
        repaint();
    }

    juce::File recordFolder() const
    {
        auto f = juce::File (settings->getValue ("recordFolder"));
        if (settings->getValue ("recordFolder").isEmpty() || ! f.isDirectory())
            f = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FM-1 Native");
        return f;
    }

    void showSettingsMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, "Audio device...");
        m.addSeparator();
        m.addSectionHeader ("4-TRACK BOUNCES GO TO");
        m.addItem (2, recordFolder().getFullPathName(), false);
       #if ! JUCE_ANDROID   // Android hands out folders as content links, not paths: the app's own Music folder is used
        m.addItem (3, "Choose recordings folder...");
       #endif
        m.addItem (4, "Show recordings folder");
        m.addSeparator();
        for (int i = 0; i < 2; ++i)
        {
            juce::PopupMenu sk;
            for (int k = 0; k < (int) stockSkins().size(); ++k)
                sk.addItem (100 + i * 10 + k, stockSkins()[(size_t) k].name, true, engine.fm[i]->getSkin() == k);
            m.addSubMenu (i == 0 ? "Skin: FM-1 A" : "Skin: FM-1 B", sk);
        }
        juce::Component::SafePointer<AppContent> self (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (audioArea())), [self] (int r)
        {
            if (self == nullptr || r == 0) return;
            if (r == 1) self->showAudioSettings();
            else if (r == 3) self->chooseRecordFolder();
            else if (r == 4) { auto f = self->recordFolder(); f.createDirectory(); f.startAsProcess(); }
            else if (r >= 100)
            {
                const int i = (r - 100) / 10;
                self->engine.fm[i]->setSkin ((r - 100) % 10);
                if (auto* ed = self->editor[i].get()) ed->repaint();
                self->save();
            }
        });
    }

    void showFx (int i, juce::Rectangle<int> target)
    {
        auto panel = std::make_unique<FxPanel> (engine.fx[i], two ? (i == 0 ? "FM-1 A: DAC AND FX" : "FM-1 B: DAC AND FX") : "FM-1: DAC AND FX", [] {});
        juce::CallOutBox::launchAsynchronously (std::move (panel), target, this);
    }

    void chooseRecordFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Where 4-track bounces go", recordFolder());
        juce::Component::SafePointer<AppContent> self (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [self] (const juce::FileChooser& fc)
        {
            if (self == nullptr) return;
            auto f = fc.getResult();
            if (f.isDirectory()) { self->settings->setValue ("recordFolder", f.getFullPathName()); self->settings->saveIfNeeded(); }
        });
    }

    void showAudioSettings()
    {
        auto* sel = new juce::AudioDeviceSelectorComponent (engine.devices, 0, 0, 2, 2, false, false, true, false);
        sel->setSize (500, 360);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (sel);
        o.dialogTitle = "Audio settings";
        o.dialogBackgroundColour = Theme::paper;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }

    void timerCallback() override { save(); }

    Engine engine;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<FM1Editor> editor[2];
    TapePanel tapePanel { engine.tape };
    std::unique_ptr<juce::FileChooser> chooser;
    bool two = true;
    int view = 2;    // 0 A, 1 B, 2 A + B, 3 the 4-track
};

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow() : juce::DocumentWindow ("FM-1 Native", Theme::paper, juce::DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new AppContent(), true);
        setResizable (true, true);
        setResizeLimits (640, 420, 8000, 6000);
       #if JUCE_ANDROID || JUCE_IOS
        setFullScreen (true);     // a phone or tablet: the whole screen, no title bar
        setTitleBarHeight (0);
       #else
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            auto r = d->userArea.reduced (20);
            setBounds (r.withSizeKeepingCentre (juce::jmin (r.getWidth(), 2560), juce::jmin (r.getHeight(), 860)));
        }
       #endif
        setVisible (true);
    }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    void saveAll() { if (auto* c = dynamic_cast<AppContent*> (getContentComponent())) c->saveAll(); }
};

class FM1App : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "FM-1 Native"; }
    const juce::String getApplicationVersion() override { return "0.2.0"; }
    bool moreThanOneInstanceAllowed() override           { return false; }
    void initialise (const juce::String&) override       { window = std::make_unique<MainWindow>(); }
    void shutdown() override                             { window.reset(); }
    void systemRequestedQuit() override                  { quit(); }
    // a phone can close the app from the background without asking: keep the tape and settings
    void suspended() override                            { if (window != nullptr) window->saveAll(); }

private:
    std::unique_ptr<MainWindow> window;
};
}

juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication() { return new FM1App(); }

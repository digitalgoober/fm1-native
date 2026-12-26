// The FM-1 Native app (the standalone build): one, two or three FM-1s (A, B and C), each with its
// own firmware, controller, MIDI channel and effects, mixed to one audio output. Each FM-1 is a full plugin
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

constexpr int maxFm = 3;
inline juce::String fmName (int i) { return juce::String ("FM-1 ") + juce::String::charToString ((juce::juce_wchar) ('A' + i)); }

// The FM-1s into one stereo output: a processor of its own (with a stereo bus, so the audio player
// gives it the device's outputs) that runs A, B and C and adds them up
class Mixer : public juce::AudioProcessor
{
public:
    Mixer (FM1Processor* const* f, FourTrack& t, FxChain* x)
        : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)), tape (t), fx (x)
    {
        for (int i = 0; i < maxFm; ++i) fm[i] = f[i];
    }

    std::atomic<int> count { 2 };    // how many run

    void prepareToPlay (double rate, int block) override
    {
        for (auto* p : fm)
        {
            p->setPlayConfigDetails (0, 2, rate, block);
            p->prepareToPlay (rate, block);
        }
        for (auto& b : bufs) b.setSize (2, juce::jmax (block, 4096));
        tape.prepare (rate);
        for (int i = 0; i < maxFm; ++i) fx[i].prepare (rate, block);
    }
    void releaseResources() override { for (auto* p : fm) p->releaseResources(); }
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainInputChannelSet().isDisabled() && ! l.getMainOutputChannelSet().isDisabled();
    }
    // each FM-1 live, through its own effects, and each also to the 4-track (which records them and
    // adds its playback)
    void processBlock (juce::AudioBuffer<float>& out, juce::MidiBuffer&) override
    {
        const int n = out.getNumSamples();
        out.clear();
        for (auto& b : bufs) if (b.getNumSamples() < n) b.setSize (2, n, false, false, true);
        const int running = juce::jlimit (1, maxFm, count.load());
        const float* ins[maxFm][2];
        for (int i = 0; i < maxFm; ++i)
        {
            juce::AudioBuffer<float> b (bufs[i].getArrayOfWritePointers(), 2, n);
            b.clear();
            if (i < running)
            {
                juce::MidiBuffer none;
                fm[i]->processBlock (b, none);
                // delays and slicers follow the BeatStep Pro's clock when it runs, else the host's (120)
                const double bsp = fm[i]->beatstep->getBpm();
                fx[i].bpm = bsp > 0.0 ? bsp : fm[i]->getHostBpm();
                fx[i].process (b.getWritePointer (0), b.getWritePointer (1), n);
                for (int ch = 0; ch < out.getNumChannels(); ++ch)
                    out.addFrom (ch, 0, b, juce::jmin (ch, 1), 0, n);
            }
            ins[i][0] = bufs[i].getReadPointer (0);
            ins[i][1] = bufs[i].getReadPointer (1);
        }
        tape.process (ins[0], ins[1], ins[2], out.getArrayOfWritePointers(), out.getNumChannels(), n);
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
    FM1Processor* fm[maxFm];
    FourTrack& tape;
    FxChain* fx;
    juce::AudioBuffer<float> bufs[maxFm];
};

class Engine
{
public:
    Engine()
    {
        for (int i = 0; i < maxFm; ++i)
        {
            own[i].reset (dynamic_cast<FM1Processor*> (createPluginFilter()));
            own[i]->setSide (i);
            fm[i] = own[i].get();
        }
        mixer = std::make_unique<Mixer> (fm, tape, fx);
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

    void setCount (int n) { mixer->count.store (n); }

    juce::AudioDeviceManager devices;
    FM1Processor* fm[maxFm] {};
    FourTrack tape;
    FxChain fx[maxFm];

private:
    std::unique_ptr<FM1Processor> own[maxFm];
    std::unique_ptr<Mixer> mixer;
    juce::AudioProcessorPlayer player;
};

class AppContent : public juce::Component, private juce::Timer
{
public:
    AppContent()
    {
        settings = std::make_unique<juce::PropertiesFile> (settingsOptions());
        for (int i = 0; i < maxFm; ++i)
        {
            const juce::String ab = juce::String::charToString ((juce::juce_wchar) ('A' + i));
            juce::MemoryBlock mb;
            if (mb.fromBase64Encoding (settings->getValue ("state" + ab)) && mb.getSize() > 0)
                engine.fm[i]->setStateInformation (mb.getData(), (int) mb.getSize());
            engine.fm[i]->setSide (i);
            editor[i].reset (dynamic_cast<FM1Editor*> (engine.fm[i]->createEditorIfNeeded()));
            editor[i]->setFixedScale (true);
            addChildComponent (*editor[i]);
            engine.fx[i].fromString (settings->getValue ("fx" + ab));
            // its effects, in a strip above it
            strip[i] = std::make_unique<FxPanel> (engine.fx[i], fmName (i) + " FX", [this] { fxDirty = true; });
            addChildComponent (*strip[i]);
        }
        count = juce::jlimit (1, maxFm, settings->getIntValue ("count", settings->getBoolValue ("two", true) ? 2 : 1));
        view = settings->getIntValue ("view", 2);
        tapePanel.recordingsFolder = [this] { return recordFolder(); };
        tapePanel.externalBpm = [this] { return engine.fm[0]->beatstep->getBpm(); };
        tapePanel.setTitle (settings->getValue ("tapeTitle", "FM-1 native sessions"));
        tapePanel.onTitleChange = [this] (const juce::String& t) { settings->setValue ("tapeTitle", t); };
        tapePanel.onShowFx = [this] (int i, juce::Rectangle<int> r) { showFx (i, getLocalArea (&tapePanel, r)); };
        tapePanel.numInputs = [this] { return count; };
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
        engine.setCount (count);
        layout();
        setSize (1280, 800);
        startTimer (10000);
    }

    ~AppContent() override
    {
        tapePanel.saveIfDirty();
        save();
        for (int i = 0; i < maxFm; ++i)
        {
            strip[i].reset();
            editor[i].reset();
        }
    }

    void saveAll() { tapePanel.saveIfDirty(); save(); settings->saveIfNeeded(); }

    void save()
    {
        for (int i = 0; i < maxFm; ++i)
        {
            const juce::String ab = juce::String::charToString ((juce::juce_wchar) ('A' + i));
            juce::MemoryBlock mb;
            engine.fm[i]->getStateInformation (mb);
            settings->setValue ("state" + ab, mb.toBase64Encoding());
            settings->setValue ("fx" + ab, engine.fx[i].toString());
        }
        settings->setValue ("count", count);
        settings->setValue ("two", count > 1);
        settings->setValue ("view", view);
        settings->setValue ("click", engine.tape.clickOn.load());
        settings->setValue ("countIn", engine.tape.countIn.load());
        settings->setValue ("clickBpm", engine.tape.clickBpm.load());
        if (auto xml = engine.devices.createStateXml())
            settings->setValue ("audio", xml.get());
        settings->saveIfNeeded();
    }

    static constexpr int barH = 40;
    juce::Rectangle<int> countArea (int n) const { return { 16 + (n - 1) * 70, 7, 70, 26 }; }   // ONE, TWO, THREE
    // the view tabs: A, B, (C,) ALL and 4-TRACK with two or three FM-1s; FM-1 and 4-TRACK with one.
    // Views: 0 A, 1 B, 4 C, 2 all of them, 3 the 4-track
    struct Tab { juce::Rectangle<int> r; juce::String name; int view; };
    std::vector<Tab> tabs() const
    {
        std::vector<Tab> t;
        int x = 250;
        auto add = [&] (const juce::String& n, int v, int w) { t.push_back ({ { x, 7, w, 26 }, n, v }); x += w; };
        if (count == 1) { add ("FM-1", 0, 70); add ("4-TRACK", 3, 90); return t; }
        add ("A", 0, 50); add ("B", 1, 50);
        if (count == 3) add ("C", 4, 50);
        add (count == 3 ? "ALL" : "A + B", 2, 70);
        add ("4-TRACK", 3, 90);
        return t;
    }
    bool tapeView() const { return view == 3; }
    // which FM-1s show in this view
    bool shows (int i) const
    {
        if (tapeView() || i >= count) return false;
        if (count == 1) return i == 0;
        return view == 2 || (view == 0 && i == 0) || (view == 1 && i == 1) || (view == 4 && i == 2);
    }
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
        const char* counts[] = { "ONE", "TWO", "THREE" };
        for (int n = 1; n <= maxFm; ++n) seg (countArea (n), counts[n - 1], count == n);
        for (auto& t : tabs())
            seg (t.r, t.name, t.view == 3 ? tapeView() : count > 1 ? view == t.view : ! tapeView());
        seg (audioArea(), "SETTINGS", false);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        auto p = e.getPosition();
        if (countArea (1).contains (p)) setCount (1);
        else if (countArea (2).contains (p)) setCount (2);
        else if (countArea (3).contains (p)) setCount (3);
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

    void setCount (int n)
    {
        if (n == count) return;
        count = n;
        engine.setCount (n);
        // with three, the BeatStep Pro's drum sequencer and pads play C, as a drum machine
        if (n == 3) engine.fm[0]->beatstep->setPadSide (2);
        else if (engine.fm[0]->beatstep->getPadSide() >= n) engine.fm[0]->beatstep->setPadSide (0);
        if (view == 4 && n < 3) view = 2;
        if (n == 1 && view != 3) view = 0;
        save();
    }

private:
    // each FM-1's editor is 1240 x 720; it's scaled so that the 240 x 240 screen lands on whole device
    // pixels when it can be, else just to fit
    void layout()
    {
        if (editor[0] == nullptr) return;
        auto area = getLocalBounds().withTrimmedTop (barH);
        area = area.reduced (10);
        tapePanel.setVisible (tapeView());
        std::vector<int> shown;
        for (int i = 0; i < maxFm; ++i)
        {
            editor[i]->setVisible (shows (i));
            strip[i]->setVisible (shows (i));
            strip[i]->setTitle (count == 1 ? juce::String ("FM-1 FX") : fmName (i) + " FX");
            if (shows (i)) shown.push_back (i);
        }
        const double ds = juce::jmax (1.0, (double) juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->scale);
        const int W = FM1Editor::baseW, H = FM1Editor::baseH;
        // an FM-1 and its effects strip above it, as one unit
        constexpr int gap = 8;
        const int UH = H + FxPanel::stripH + gap;

        auto fit = [&] (juce::Rectangle<int> r) -> float
        {
            const double fmax = juce::jmin ((double) r.getWidth() / W, (double) r.getHeight() / UH);
            const int m = (int) std::floor (fmax * ds);    // device pixels per screen pixel
            return m >= 1 ? (float) (m / ds) : (float) juce::jmax (0.1, fmax);
        };
        auto place = [&] (int i, juce::Rectangle<int> r)
        {
            const float f = fit (r);
            const float x = std::round ((float) r.getX() + ((float) r.getWidth() - W * f) * 0.5f);
            const float y = std::round ((float) r.getY() + ((float) r.getHeight() - UH * f) * 0.5f);
            strip[i]->setTopLeftPosition (0, 0);
            strip[i]->setTransform (juce::AffineTransform::scale (f).translated (x, y));
            editor[i]->setTopLeftPosition (0, 0);
            editor[i]->setTransform (juce::AffineTransform::scale (f).translated (x, std::round (y + (FxPanel::stripH + gap) * f)));
        };
        static_assert (TapePanel::baseW == FM1Editor::baseW && TapePanel::baseH == FM1Editor::baseH, "the 4-track is drawn at the FM-1's size");
        static_assert (FxPanel::stripW == FM1Editor::baseW, "the effects strip is as wide as the FM-1");
        if (tapeView())
        {
            // no pixel screen to keep sharp: the deck fills the window
            const float f = (float) juce::jmin ((double) area.getWidth() / W, (double) area.getHeight() / H);
            tapePanel.setTopLeftPosition (0, 0);
            tapePanel.setTransform (juce::AffineTransform::scale (f).translated (std::round ((float) area.getX() + ((float) area.getWidth() - W * f) * 0.5f),
                                                                                 std::round ((float) area.getY() + ((float) area.getHeight() - H * f) * 0.5f)));
        }
        else if (! shown.empty())
        {
            // in a grid of whichever shape shows them biggest: side by side, stacked, or two over one
            const int n = (int) shown.size();
            int bestCols = 1; float best = -1;
            for (int cols = 1; cols <= n; ++cols)
            {
                const int rows = (n + cols - 1) / cols;
                const float f = fit (juce::Rectangle<int> (0, 0, area.getWidth() / cols, area.getHeight() / rows));
                if (f > best + 1e-4f) { best = f; bestCols = cols; }
            }
            const int rows = (n + bestCols - 1) / bestCols;
            const int cw = area.getWidth() / bestCols, rh = area.getHeight() / rows;
            for (int k = 0; k < n; ++k)
            {
                const int row = k / bestCols, col = k % bestCols;
                const int inRow = juce::jmin (bestCols, n - row * bestCols);
                const int x0 = area.getX() + (area.getWidth() - inRow * cw) / 2;    // a short last row sits centred
                place (shown[(size_t) k], juce::Rectangle<int> (x0 + col * cw, area.getY() + row * rh, cw, rh).reduced (n > 1 ? 4 : 0, 0));
            }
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
        for (int i = 0; i < count; ++i)
        {
            juce::PopupMenu sk;
            for (int k = 0; k < (int) stockSkins().size(); ++k)
                sk.addItem (100 + i * 10 + k, stockSkins()[(size_t) k].name, true, engine.fm[i]->getSkin() == k);
            m.addSubMenu ("Skin: " + (count == 1 ? juce::String ("FM-1") : fmName (i)), sk);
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
        auto panel = std::make_unique<FxPanel> (engine.fx[i], count == 1 ? juce::String ("FM-1 FX") : fmName (i) + " FX", [] {});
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
    std::unique_ptr<FM1Editor> editor[maxFm];
    std::unique_ptr<FxPanel> strip[maxFm];
    bool fxDirty = false;
    TapePanel tapePanel { engine.tape };
    std::unique_ptr<juce::FileChooser> chooser;
    int count = 2;
    int view = 2;    // 0 A, 1 B, 4 C, 2 all of them, 3 the 4-track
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

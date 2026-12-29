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
#include "Generative.h"
#include "GenPanel.h"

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

// One clock for every FM-1: the app's transport (PLAY and a tempo in the top bar) or, while it runs, the
// BeatStep Pro's. The FM-1s see the app's transport as a host's, so each sends its firmware MIDI clock
// from the same beat position: A, B and C stay locked together, and GEN plays on the same beat.
// a polyrhythm: an FM-1's clock runs num beats while the shared clock runs den
struct ClockRatio { int num, den; const char* name; const char* info; };
const ClockRatio clockRatios[] = {
    { 1, 1, "1:1", "WITH THE CLOCK" },
    { 3, 4, "3:4", "3 BEATS TO THE CLOCK'S 4" },
    { 4, 3, "4:3", "4 BEATS TO THE CLOCK'S 3" },
    { 2, 3, "2:3", "2 BEATS TO THE CLOCK'S 3" },
    { 3, 2, "3:2", "3 BEATS TO THE CLOCK'S 2" },
    { 5, 4, "5:4", "5 BEATS TO THE CLOCK'S 4" },
    { 4, 5, "4:5", "4 BEATS TO THE CLOCK'S 5" },
    { 7, 4, "7:4", "7 BEATS TO THE CLOCK'S 4" },
    { 5, 3, "5:3", "5 BEATS TO THE CLOCK'S 3" },
    { 7, 8, "7:8", "7 BEATS TO THE CLOCK'S 8" },
};
constexpr int numClockRatios = (int) (sizeof (clockRatios) / sizeof (clockRatios[0]));

struct Transport : public juce::AudioPlayHead
{
    std::atomic<int> ratio[maxFm] {};          // each FM-1's clockRatios entry
    double ratioOf (int i) const { const auto& r = clockRatios[juce::jlimit (0, numClockRatios - 1, ratio[i].load())]; return (double) r.num / r.den; }
    std::atomic<bool> play { false };          // the app's PLAY (the UI's)
    std::atomic<double> tempo { 120.0 };       // the app's tempo (the UI's)
    // what it's doing, for the UI and the FM-1s
    std::atomic<bool> running { false }, followingBeatstep { false }, hostPlaying { false };
    std::atomic<double> bpm { 120.0 }, beat { 0.0 };

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (hostPlaying.load());
        p.setBpm (bpm.load());
        p.setPpqPosition (beat.load());
        return p;
    }

    // what one FM-1 sees: the shared clock, at its ratio
    struct Fm : public juce::AudioPlayHead
    {
        const Transport* t = nullptr;
        int i = 0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            const double r = t->ratioOf (i);
            p.setIsPlaying (t->hostPlaying.load());
            p.setBpm (t->bpm.load() * r);
            p.setPpqPosition (t->beat.load() * r);
            return p;
        }
    };
    Fm fm[maxFm];
    Transport() { for (int i = 0; i < maxFm; ++i) { fm[i].t = this; fm[i].i = i; } }
};

// the MIDI output GEN's MIDI OUT voices play (and that gets the shared clock)
struct MidiOutPort
{
    juce::SpinLock lock;
    std::unique_ptr<juce::MidiOutput> out;
    juce::String id;
};

// The FM-1s into one stereo output: a processor of its own (with a stereo bus, so the audio player
// gives it the device's outputs) that runs A, B and C and adds them up
class Mixer : public juce::AudioProcessor
{
public:
    Mixer (FM1Processor* const* f, FourTrack& t, FxChain* x, Transport& tr, Generative& g, MidiOutPort& mo)
        : juce::AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                                 .withOutput ("Output", juce::AudioChannelSet::stereo(), true)), tape (t), fx (x),
          transport (tr), gen (g), midiOut (mo)
    {
        for (int i = 0; i < maxFm; ++i) { fm[i] = f[i]; fm[i]->setPlayHead (&transport.fm[i]); midi[i].ensureSize (4096); }
        outMidi.ensureSize (4096);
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
        inBuf.setSize (2, juce::jmax (block, 4096));
        tape.prepare (rate);
        for (int i = 0; i < maxFm; ++i) fx[i].prepare (rate, block);
    }
    void releaseResources() override { for (auto* p : fm) p->releaseResources(); }
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto in = l.getMainInputChannelSet();
        return (in.isDisabled() || in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo()) && ! l.getMainOutputChannelSet().isDisabled();
    }
    // each FM-1 live, through its own effects, and each also to the 4-track (which records them and
    // adds its playback)
    void processBlock (juce::AudioBuffer<float>& out, juce::MidiBuffer&) override
    {
        const int n = out.getNumSamples();
        // the interface's inputs (for the 4-track's channel 5) arrive in the buffer: keep them first
        if (inBuf.getNumSamples() < n) inBuf.setSize (2, n, false, false, true);
        const int numIns = juce::jmin (2, getTotalNumInputChannels(), out.getNumChannels());
        for (int ch = 0; ch < numIns; ++ch) inBuf.copyFrom (ch, 0, out, ch, 0, n);
        out.clear();
        for (auto& b : bufs) if (b.getNumSamples() < n) b.setSize (2, n, false, false, true);
        const int running = juce::jlimit (1, maxFm, count.load());
        runClock (n);
        const float* ins[maxFm][2];
        for (int i = 0; i < maxFm; ++i)
        {
            juce::AudioBuffer<float> b (bufs[i].getArrayOfWritePointers(), 2, n);
            b.clear();
            if (i < running)
            {
                fm[i]->setPlayHead (&transport.fm[i]);
                fm[i]->processBlock (b, midi[i]);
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
        const float* live[2] = { inBuf.getReadPointer (0), inBuf.getReadPointer (1) };
        tape.process (ins[0], ins[1], ins[2], live, numIns, out.getArrayOfWritePointers(), out.getNumChannels(), n);
        tape.limitMaster (out.getArrayOfWritePointers(), out.getNumChannels(), n);
        for (int ch = 0; ch < juce::jmin (2, out.getNumChannels()); ++ch)
            tape.outPeak[ch].store (juce::jmax (tape.outPeak[ch].load(), out.getMagnitude (ch, 0, n)));
    }

    // the shared clock for this block, and GEN's notes for it (into midi[] and outMidi)
    void runClock (int n)
    {
        const double rate = getSampleRate() > 0 ? getSampleRate() : 48000.0;
        auto& bsp = *fm[0]->beatstep;
        const double bspBpm = bsp.getBpm();
        const bool bspRun = bsp.isRunning() && bspBpm > 0.0;
        const bool appRun = transport.play.load() && ! bspRun;
        bool restart = false;
        double bpm = juce::jlimit (20.0, 300.0, transport.tempo.load());
        if (bspRun)
        {
            // its clock leads: follow its tempo, and keep to the beat its ticks have counted
            bpm = bspBpm;
            const double counted = (double) bsp.getClockTicks() / 24.0;
            if (! wasBsp) { beat = counted; restart = true; }
            else if (std::abs (counted - beat) > 0.5) beat = counted;
            else drift = juce::jlimit (-0.5, 0.5, (counted - beat) * 0.5);   // caught up by running a little faster or slower, never backwards
        }
        else if (appRun && ! wasApp) { beat = 0.0; restart = true; }
        const bool runningNow = bspRun || appRun;
        // the FM-1s follow this clock as a host's (the BeatStep's own ticks then go unused), each at its ratio
        transport.hostPlaying = runningNow;
        transport.followingBeatstep = bspRun;
        transport.running = runningNow;
        transport.bpm = bpm;
        transport.beat = beat;

        for (auto& m : midi) m.clear();
        outMidi.clear();
        int chans[maxFm];
        for (int i = 0; i < maxFm; ++i) chans[i] = juce::jmax (1, fm[i]->getChannel());
        double ratios[maxFm];
        for (int i = 0; i < maxFm; ++i) ratios[i] = transport.ratioOf (i);
        const int ne = gen.process (beat, bpm, runningNow, restart, n, rate, chans, events, ratios);
        for (int e = 0; e < ne; ++e)
        {
            const auto& ev = events[e];
            const juce::MidiMessage m (ev.s, ev.a, ev.b);
            if (ev.target < maxFm) midi[ev.target].addEvent (m, ev.pos);
            else outMidi.addEvent (m, ev.pos);
        }
        // the shared clock out of the MIDI port too, so other gear locks to it (the app's transport only)
        if (appRun)
        {
            if (! wasApp) outMidi.addEvent (juce::MidiMessage (0xFA), 0);
            const double perSample = bpm / 60.0 * 24.0 / rate;
            const double start = beat * 24.0;
            for (double t = std::ceil (start - 1e-9); t < start + n * perSample; t += 1.0)
                outMidi.addEvent (juce::MidiMessage (0xF8), juce::jlimit (0, n - 1, (int) ((t - start) / perSample)));
        }
        else if (wasApp) outMidi.addEvent (juce::MidiMessage (0xFC), 0);
        if (! outMidi.isEmpty())
        {
            const juce::SpinLock::ScopedTryLockType l (midiOut.lock);
            if (l.isLocked() && midiOut.out != nullptr)
                midiOut.out->sendBlockOfMessages (outMidi, juce::Time::getMillisecondCounterHiRes(), rate);
        }
        wasBsp = bspRun;
        wasApp = appRun;
        if (runningNow) beat += n * bpm / 60.0 / rate * (1.0 + drift);
        drift = 0.0;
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
    Transport& transport;
    Generative& gen;
    MidiOutPort& midiOut;
    juce::AudioBuffer<float> bufs[maxFm], inBuf;
    juce::MidiBuffer midi[maxFm], outMidi;
    Generative::Event events[Generative::maxEvents];
    double beat = 0.0, drift = 0.0;
    bool wasBsp = false, wasApp = false;
};

class Engine : private juce::ChangeListener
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
        mixer = std::make_unique<Mixer> (fm, tape, fx, transport, gen, midiOut);
        player.setProcessor (mixer.get());
    }

    ~Engine()
    {
        devices.removeChangeListener (this);
        devices.removeAudioCallback (&player);
        player.setProcessor (nullptr);
        openMidiOut ({});
    }

    void start (const juce::XmlElement* saved)
    {
        // outputs only to start with: an input on another device than the output (a laptop's mic, say)
        // makes a combined device, which glitches. The interface's inputs open when channel 5 wants
        // them, or at once when the interface is the output too.
        if (saved != nullptr && saved->getStringAttribute ("audioInputDeviceName").isNotEmpty()) wantedInput = saved->getStringAttribute ("audioInputDeviceName");
        auto open = [this, saved]
        {
            auto err = devices.initialise (0, 2, saved, true);
            if (err.isNotEmpty() || devices.getCurrentAudioDevice() == nullptr)
                devices.initialiseWithDefaultDevices (0, 2);
            auto s = devices.getAudioDeviceSetup();
            if (s.inputDeviceName.isNotEmpty() && s.inputDeviceName != s.outputDeviceName)
            {
                s.inputDeviceName = {};
                s.inputChannels.clear();
                s.useDefaultInputChannels = false;
                devices.setAudioDeviceSetup (s, true);
            }
        };
        devices.addChangeListener (this);
       #if JUCE_ANDROID
        devices.initialise (0, 2, saved, true);
        std::shared_ptr<juce::XmlElement> keep (saved != nullptr ? new juce::XmlElement (*saved) : nullptr);
        juce::RuntimePermissions::request (juce::RuntimePermissions::recordAudio, [this, keep] (bool granted)
        {
            if (granted) devices.initialise (2, 2, keep.get(), true);
        });
        juce::ignoreUnused (open);
       #else
        open();
       #endif
        devices.addAudioCallback (&player);
        changeListenerCallback (nullptr);
    }

    // channel 5 wants the interface: the one picked before, else the output's own inputs, else the default
    void openInputs()
    {
        auto s = devices.getAudioDeviceSetup();
        if (s.inputDeviceName.isNotEmpty() && ! s.inputChannels.isZero()) return;
        auto* type = devices.getCurrentDeviceTypeObject();
        if (type == nullptr) return;
        const auto names = type->getDeviceNames (true);
        if (names.isEmpty()) return;
        s.inputDeviceName = names.contains (wantedInput) ? wantedInput
                          : names.contains (s.outputDeviceName) ? s.outputDeviceName
                          : names[juce::jmax (0, type->getDefaultDeviceIndex (true))];
        s.inputChannels.clear();
        s.inputChannels.setRange (0, 2, true);
        s.useDefaultInputChannels = false;
        devices.setAudioDeviceSetup (s, true);
    }
    juce::String wantedInput;

    // channel 5's recordings are lined up by what the interface delays: in, then out to your ears
    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        if (auto* d = devices.getCurrentAudioDevice())
            tape.inputLatency = d->getInputLatencyInSamples() + d->getOutputLatencyInSamples();
        if (auto in = devices.getAudioDeviceSetup().inputDeviceName; in.isNotEmpty()) wantedInput = in;   // picked in Settings, or opened for channel 5
    }

    void setCount (int n) { mixer->count.store (n); }

    // GEN's MIDI OUT: a port by its identifier ("" none)
    void openMidiOut (const juce::String& id)
    {
        std::unique_ptr<juce::MidiOutput> o;
        if (id.isNotEmpty())
            if ((o = juce::MidiOutput::openDevice (id)) != nullptr) o->startBackgroundThread();
        const juce::SpinLock::ScopedLockType l (midiOut.lock);
        std::swap (midiOut.out, o);
        midiOut.id = midiOut.out != nullptr ? id : juce::String();
    }

    juce::AudioDeviceManager devices;
    FM1Processor* fm[maxFm] {};
    FourTrack tape;
    FxChain fx[maxFm];
    Transport transport;
    Generative gen;
    MidiOutPort midiOut;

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
            // the Firmware Hub needs the room: this FM-1 on its own
            editor[i]->onWantsRoom = [this, i] { view = i == 2 ? 4 : i; if (count == 1) view = 0; layout(); repaint(); };
            addChildComponent (*editor[i]);
            engine.fx[i].fromString (settings->getValue ("fx" + ab));
            // its effects, in a strip above it
            strip[i] = std::make_unique<FxPanel> (engine.fx[i], fmName (i) + " FX", [this] { fxDirty = true; });
            engine.transport.ratio[i] = juce::jlimit (0, numClockRatios - 1, settings->getIntValue ("ratio" + ab, 0));
            strip[i]->clockText = [this, i] { return juce::String (clockRatios[engine.transport.ratio[i].load()].name); };
            strip[i]->onClock = [this, i] { showRatioMenu (i); };
            addChildComponent (*strip[i]);
        }
       #if JUCE_LINUX && defined (__aarch64__)
        const bool firstTwo = false;     // a Raspberry Pi: one FM-1 to start with, so the CPU keeps up
       #else
        const bool firstTwo = true;
       #endif
        count = juce::jlimit (1, maxFm, settings->getIntValue ("count", settings->getBoolValue ("two", firstTwo) ? 2 : 1));
        view = settings->getIntValue ("view", 2);
        tapePanel.recordingsFolder = [this] { return recordFolder(); };
        tapePanel.externalBpm = [this] { return engine.fm[0]->beatstep->getBpm(); };
        tapePanel.setTitle (settings->getValue ("tapeTitle", "FM-1 native sessions"));
        tapePanel.onTitleChange = [this] (const juce::String& t) { settings->setValue ("tapeTitle", t); };
        tapePanel.onShowFx = [this] (int i, juce::Rectangle<int> r) { showFx (i, getLocalArea (&tapePanel, r)); };
        tapePanel.onWantsInput = [this] { engine.openInputs(); };
        tapePanel.numInputs = [this] { return count; };
        tapePanel.onTapeChange = [this] (const juce::File& f) { settings->setValue ("tape", f.getFullPathName()); };
        engine.tape.clickOn = settings->getBoolValue ("click", false);
        engine.tape.countIn = settings->getBoolValue ("countIn", true);
        engine.tape.clickBpm = settings->getDoubleValue ("clickBpm", 120.0);
        addChildComponent (tapePanel);
        // GEN and the shared clock
        engine.gen.fromString (settings->getValue ("gen"));
        engine.transport.tempo = juce::jlimit (20.0, 300.0, settings->getDoubleValue ("tempo", 120.0));
        engine.openMidiOut (settings->getValue ("midiOut"));
        genPanel.onChange = [this] { genDirty = true; };
        genPanel.transportText = [this]
        {
            auto& t = engine.transport;
            if (t.followingBeatstep.load()) return "FOLLOWING THE BEATSTEP PRO  " + juce::String (t.bpm.load(), 1) + " BPM";
            if (t.running.load()) return "PLAYING  " + juce::String (t.bpm.load(), 1) + " BPM";
            return juce::String ("STOPPED: PRESS PLAY IN THE TOP BAR (OR SPACE)");
        };
        addChildComponent (genPanel);
        setWantsKeyboardFocus (true);
        auto audio = settings->getXmlValue ("audio");
        engine.wantedInput = settings->getValue ("audioInput");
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
    // quitting: asks first when the tape has recording that isn't saved
    void requestQuit()
    {
        if (! tapePanel.needsSaving()) { juce::JUCEApplication::quit(); return; }
        if (asking) return;
        asking = true;
        juce::Component::SafePointer<AppContent> self (this);
        tapePanel.whenSafe ([self] { if (self != nullptr) self->tapePanel.discarded = self->tapePanel.needsSaving(); juce::JUCEApplication::quit(); });
        juce::Timer::callAfterDelay (500, [self] { if (self != nullptr) self->asking = juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0; });
    }
    bool asking = false;

    void save()
    {
        for (int i = 0; i < maxFm; ++i)
        {
            const juce::String ab = juce::String::charToString ((juce::juce_wchar) ('A' + i));
            juce::MemoryBlock mb;
            engine.fm[i]->getStateInformation (mb);
            settings->setValue ("state" + ab, mb.toBase64Encoding());
            settings->setValue ("fx" + ab, engine.fx[i].toString());
            settings->setValue ("ratio" + ab, engine.transport.ratio[i].load());
        }
        settings->setValue ("count", count);
        settings->setValue ("two", count > 1);
        settings->setValue ("view", view);
        settings->setValue ("click", engine.tape.clickOn.load());
        settings->setValue ("countIn", engine.tape.countIn.load());
        settings->setValue ("clickBpm", engine.tape.clickBpm.load());
        settings->setValue ("gen", engine.gen.toString());
        settings->setValue ("tempo", engine.transport.tempo.load());
        settings->setValue ("midiOut", engine.midiOut.id);
        if (auto xml = engine.devices.createStateXml())
            settings->setValue ("audio", xml.get());
        settings->setValue ("audioInput", engine.wantedInput);
        settings->saveIfNeeded();
    }

    static constexpr int barH = 40;
    juce::Rectangle<int> countArea (int n) const { return { 16 + (n - 1) * 70, 7, 70, 26 }; }   // ONE, TWO, THREE
    // the view tabs: A, B, (C,) ALL and 4-TRACK with two or three FM-1s; FM-1 and 4-TRACK with one.
    // Views: 0 A, 1 B, 4 C, 2 all of them, 3 the 4-track, 5 GEN
    struct Tab { juce::Rectangle<int> r; juce::String name; int view; };
    std::vector<Tab> tabs() const
    {
        std::vector<Tab> t;
        int x = 250;
        auto add = [&] (const juce::String& n, int v, int w) { t.push_back ({ { x, 7, w, 26 }, n, v }); x += w; };
        if (count == 1) { add ("FM-1", 0, 70); add ("GEN", 5, 60); add ("4-TRACK", 3, 90); return t; }
        add ("A", 0, 50); add ("B", 1, 50);
        if (count == 3) add ("C", 4, 50);
        add (count == 3 ? "ALL" : "A + B", 2, 70);
        add ("GEN", 5, 60);
        add ("4-TRACK", 3, 90);
        return t;
    }
    bool tapeView() const { return view == 3; }
    bool genView() const { return view == 5; }
    // the shared clock: PLAY and the tempo (drag it up and down; double-click for 120)
    juce::Rectangle<int> playArea() const { return { 660, 7, 80, 26 }; }
    juce::Rectangle<int> tempoArea() const { return { 744, 7, 150, 26 }; }
    // which FM-1s show in this view
    bool shows (int i) const
    {
        if (tapeView() || genView() || i >= count) return false;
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
            seg (t.r, t.name, t.view == 3 || t.view == 5 || count > 1 ? view == t.view : ! tapeView() && ! genView());
        // the clock: lit while it runs, the lamp blinking on the beat
        auto& tr = engine.transport;
        const bool bsp = tr.followingBeatstep.load(), runs = tr.running.load() || (tr.play.load() && ! bsp);
        seg (playArea(), runs ? "STOP" : "PLAY", runs);
        if (runs && std::fmod (tr.beat.load(), 1.0) < 0.25)
        {
            g.setColour (Theme::orange);
            g.fillEllipse (playArea().toFloat().withSizeKeepingCentre (8, 8).withX ((float) playArea().getX() + 7));
        }
        seg (tempoArea(), bsp ? "BSP " + juce::String (tr.bpm.load(), 1) + " BPM" : juce::String (tr.tempo.load(), 1) + " BPM", false);
        seg (audioArea(), "SETTINGS", false);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        auto p = e.getPosition();
        if (playArea().contains (p)) { togglePlay(); return; }
        if (tempoArea().contains (p)) return;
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

    void togglePlay()
    {
        auto& tr = engine.transport;
        // while the BeatStep leads, its own PLAY and STOP do this
        if (tr.followingBeatstep.load()) return;
        tr.play = ! tr.play.load();
        repaint (0, 0, getWidth(), barH);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (tempoArea().contains (e.getPosition())) dragTempo = engine.transport.tempo.load();
        else dragTempo = -1.0;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragTempo < 0) return;
        const double t = std::round ((dragTempo - e.getDistanceFromDragStartY() * 0.25 + e.getDistanceFromDragStartX() * 0.05) * 10.0) / 10.0;
        engine.transport.tempo = juce::jlimit (20.0, 300.0, t);
        repaint (0, 0, getWidth(), barH);
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (tempoArea().contains (e.getPosition())) { engine.transport.tempo = 120.0; repaint (0, 0, getWidth(), barH); }
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::spaceKey) { togglePlay(); return true; }
        return false;
    }

    void setCount (int n)
    {
        if (n == count) return;
        count = n;
        engine.setCount (n);
        // with three, the BeatStep Pro's drum sequencer and pads play C, as a drum machine
        if (n == 3) engine.fm[0]->beatstep->setPadSide (2);
        else if (engine.fm[0]->beatstep->getPadSide() >= n) engine.fm[0]->beatstep->setPadSide (0);
        if (view == 4 && n < 3) view = 2;
        if (n == 1 && view != 3 && view != 5) view = 0;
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
        genPanel.setVisible (genView());
        std::vector<int> shown;
        for (int i = 0; i < maxFm; ++i)
        {
            editor[i]->setVisible (shows (i));
            strip[i]->setVisible (shows (i));
            strip[i]->setTitle (count == 1 ? juce::String ("FM-1 FX") : fmName (i) + " FX");
            if (shows (i)) shown.push_back (i);
        }
        // several at once: compact FM-1s (no library sidebar or footer) and narrow strips, so all of it shows bigger
        const bool compact = shown.size() > 1;
        for (int i = 0; i < maxFm; ++i)
        {
            editor[i]->setCompact (compact);
            strip[i]->setNarrow (compact);
        }
        const double ds = juce::jmax (1.0, (double) juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->scale);
        const int W = compact ? FM1Editor::compactW : FM1Editor::baseW, H = compact ? FM1Editor::compactH : FM1Editor::baseH;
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
        static_assert (FxPanel::stripW == FM1Editor::baseW && FxPanel::narrowW == FM1Editor::compactW, "the effects strip is as wide as the FM-1");
        if (genView())
        {
            const float f = (float) juce::jmin ((double) area.getWidth() / GenPanel::baseW, (double) area.getHeight() / GenPanel::baseH);
            genPanel.setTopLeftPosition (0, 0);
            genPanel.setTransform (juce::AffineTransform::scale (f).translated (std::round ((float) area.getX() + ((float) area.getWidth() - GenPanel::baseW * f) * 0.5f),
                                                                                std::round ((float) area.getY() + ((float) area.getHeight() - GenPanel::baseH * f) * 0.5f)));
        }
        else if (tapeView())
        {
            // no pixel screen to keep sharp: the deck fills the window
            const int TW = TapePanel::baseW, TH = TapePanel::baseH;
            const float f = (float) juce::jmin ((double) area.getWidth() / TW, (double) area.getHeight() / TH);
            tapePanel.setTopLeftPosition (0, 0);
            tapePanel.setTransform (juce::AffineTransform::scale (f).translated (std::round ((float) area.getX() + ((float) area.getWidth() - TW * f) * 0.5f),
                                                                                 std::round ((float) area.getY() + ((float) area.getHeight() - TH * f) * 0.5f)));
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
        // GEN's MIDI OUT voices, and the shared clock, go to this port
        const auto outs = juce::MidiOutput::getAvailableDevices();
        {
            juce::PopupMenu mo;
            mo.addItem (50, "None", true, engine.midiOut.id.isEmpty());
            for (int k = 0; k < outs.size() && k < 40; ++k)
                mo.addItem (51 + k, outs[k].name, true, outs[k].identifier == engine.midiOut.id);
            m.addSubMenu ("GEN MIDI out: " + (engine.midiOut.id.isEmpty() ? juce::String ("none") : [&] {
                for (auto& d : outs) if (d.identifier == engine.midiOut.id) return d.name;
                return juce::String ("?"); }()), mo);
        }
        m.addSeparator();
        for (int i = 0; i < count; ++i)
        {
            juce::PopupMenu sk;
            for (int k = 0; k < (int) stockSkins().size(); ++k)
                sk.addItem (100 + i * 10 + k, stockSkins()[(size_t) k].name, true, engine.fm[i]->getSkin() == k);
            m.addSubMenu ("Skin: " + (count == 1 ? juce::String ("FM-1") : fmName (i)), sk);
        }
        juce::Component::SafePointer<AppContent> self (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (audioArea())), [self, outs] (int r)
        {
            if (self == nullptr || r == 0) return;
            if (r >= 50 && r < 100)
            {
                self->engine.openMidiOut (r == 50 || r - 51 >= outs.size() ? juce::String() : outs[r - 51].identifier);
                self->save();
                return;
            }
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

    // an FM-1's polyrhythm against the shared clock
    void showRatioMenu (int i)
    {
        juce::PopupMenu m;
        m.addSectionHeader ((count == 1 ? juce::String ("FM-1") : fmName (i)) + " CLOCK");
        for (int k = 0; k < numClockRatios; ++k)
            m.addItem (k + 1, juce::String (clockRatios[k].name) + "   " + clockRatios[k].info, true, engine.transport.ratio[i].load() == k);
        juce::Component::SafePointer<AppContent> self (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (strip[i].get()), [self, i] (int r)
        {
            if (self == nullptr || r == 0) return;
            self->engine.transport.ratio[i] = r - 1;
            self->strip[i]->repaint();
            self->save();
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
        auto* sel = new juce::AudioDeviceSelectorComponent (engine.devices, 0, 2, 2, 2, false, false, true, false);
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

    // the top bar's clock lamp
    struct BarTicker : juce::Timer
    {
        explicit BarTicker (AppContent& o) : owner (o) { startTimerHz (15); }
        void timerCallback() override { owner.repaint (0, 0, owner.getWidth(), barH); }
        AppContent& owner;
    };

    Engine engine;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<FM1Editor> editor[maxFm];
    std::unique_ptr<FxPanel> strip[maxFm];
    bool fxDirty = false;
    TapePanel tapePanel { engine.tape };
    GenPanel genPanel { engine.gen };
    bool genDirty = false;
    double dragTempo = -1.0;
    BarTicker ticker { *this };
    std::unique_ptr<juce::FileChooser> chooser;
    int count = 2;
    int view = 2;    // 0 A, 1 B, 4 C, 2 all of them, 3 the 4-track, 5 GEN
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
        // FM1_FULLSCREEN (the Pi 400 launcher sets it): the whole screen, no window frame
        if (juce::SystemStats::getEnvironmentVariable ("FM1_FULLSCREEN", {}).isNotEmpty())
        {
            setUsingNativeTitleBar (false);
            setTitleBarHeight (0);
            setFullScreen (true);
        }
        setVisible (true);
    }

    void closeButtonPressed() override { requestQuit(); }
    void saveAll() { if (auto* c = dynamic_cast<AppContent*> (getContentComponent())) c->saveAll(); }
    void requestQuit() { if (auto* c = dynamic_cast<AppContent*> (getContentComponent())) c->requestQuit(); else juce::JUCEApplication::quit(); }
};

class FM1App : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "FM-1 Native"; }
    const juce::String getApplicationVersion() override { return "0.2.0"; }
    bool moreThanOneInstanceAllowed() override           { return false; }
    void initialise (const juce::String&) override       { window = std::make_unique<MainWindow>(); }
    void shutdown() override                             { window.reset(); }
    void systemRequestedQuit() override                  { if (window != nullptr) window->requestQuit(); else quit(); }
    // a phone can close the app from the background without asking: keep the tape and settings
    void suspended() override                            { if (window != nullptr) window->saveAll(); }

private:
    std::unique_ptr<MainWindow> window;
};
}

juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication() { return new FM1App(); }

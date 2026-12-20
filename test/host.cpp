// Headless check of FM-1 Native: loads the plugin's processor, plays notes into the installed test
#include <thread>
// firmware, checks that sound comes out, the screen changes and saves round-trip, and writes PNGs of
// the editor's two pages.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static void pump (int ms) { juce::Thread::sleep (ms); }   // the message loop runs on the main thread meanwhile

template <typename F> static void onUi (F&& f)
{
    juce::WaitableEvent done;
    juce::MessageManager::callAsync ([&] { f(); done.signal(); });
    done.wait();
}

static int runTest (int argc, char** argv);

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    int result = 1;
    std::thread t ([&] { result = runTest (argc, argv); juce::MessageManager::getInstance()->stopDispatchLoop(); });
    juce::MessageManager::getInstance()->runDispatchLoop();
    t.join();
    return result;
}

static int runTest (int argc, char** argv)
{
    auto out = juce::File (argc > 1 ? argv[1] : "/tmp");
    std::unique_ptr<FM1Processor> p;
    onUi ([&] { p.reset (dynamic_cast<FM1Processor*> (createPluginFilter())); });
    int fails = 0;
    auto check = [&] (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what); fails += ok ? 0 : 1; };

    check (p->loadFirmware ("testfw"), "loads the test firmware");
    std::printf ("     firmware rate %u\n", p->getFirmwareRate());
    p->setRateAndBufferSizeDetails (48000.0, 512);
    p->prepareToPlay (48000.0, 512);

    juce::AudioBuffer<float> buf (2, 512);
    double energy = 0;
    uint16_t scr[240 * 240];
    uint32_t serial = 0xFFFFFFFF;
    for (int b = 0; b < 200; ++b)
    {
        juce::MidiBuffer midi;
        if (b == 5) { midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 10); midi.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 10); }
        if (b == 150) { midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0); midi.addEvent (juce::MidiMessage::noteOff (1, 64), 0); }
        p->processBlock (buf, midi);
        if (b > 10 && b < 150) energy += buf.getRMSLevel (0, 0, 512);
        if (b == 100) check (p->getKeysHeld() == ((1u << 7) | (1u << 11)), "MIDI notes light keys C4 and E4");
    }
    std::printf ("     mean rms %.4f\n", energy / 139);
    check (energy / 139 > 0.005, "sound comes out at 48 kHz from a 44.1 kHz firmware");
    check (p->copyScreen (scr, serial), "the screen updates");

    // the BeatStep Pro companion: this is FM-1 A; a second instance becomes FM-1 B
    {
        std::unique_ptr<FM1Processor> pb;
        onUi ([&] { pb.reset (dynamic_cast<FM1Processor*> (createPluginFilter())); });
        check (p->getSide() == 0 && pb->getSide() == 1, "a second instance becomes FM-1 B");
        pb->loadFirmware ("testfw");
        pb->prepareToPlay (48000.0, 512);
        auto& bsp = *p->beatstep;
        auto run = [&] { juce::MidiBuffer m1, m2; p->processBlock (buf, m1); pb->processBlock (buf, m2); };
        bsp.feed (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 100));    // sequencer 1
        bsp.feed (juce::MidiMessage::noteOn (2, 65, (juce::uint8) 100));    // sequencer 2
        run();
        check (((p->getKeysHeld() >> 9) & 1u) && ! ((p->getKeysHeld() >> 12) & 1u), "BeatStep Pro sequencer 1 plays FM-1 A only");
        check (((pb->getKeysHeld() >> 12) & 1u) && ! ((pb->getKeysHeld() >> 9) & 1u), "BeatStep Pro sequencer 2 plays FM-1 B only");
        bsp.feed (juce::MidiMessage::noteOff (1, 62));
        bsp.feed (juce::MidiMessage::noteOff (2, 65));
        run();
        const int a2 = p->getEncoderTurns (FWE_K2), b2 = pb->getEncoderTurns (FWE_K2), bs = pb->getEncoderTurns (FWE_SELECT);
        for (int v : { 40, 50 }) { bsp.feed (juce::MidiMessage::controllerEvent (1, 74, v)); run(); }    // knob 2: A's KNOB2
        for (int v : { 40, 47 }) { bsp.feed (juce::MidiMessage::controllerEvent (1, 17, v)); run(); }    // knob 13: B's SELECT
        check (p->getEncoderTurns (FWE_K2) - a2 == 10 && pb->getEncoderTurns (FWE_K2) == b2, "BeatStep Pro knob 2 turns A's KNOB2");
        check (pb->getEncoderTurns (FWE_SELECT) - bs == 7, "BeatStep Pro knob 13 turns B's SELECT");
        bsp.feed (juce::MidiMessage::controllerEvent (1, 72, 127));     // knob 16: B's MASTER
        run();
        check (pb->params.getRawParameterValue ("master")->load() > 0.99f, "BeatStep Pro knob 16 sets B's MASTER");
        bsp.feed (juce::MidiMessage::noteOn (10, 37, (juce::uint8) 100));   // bottom row, pad 2: D4
        bsp.feed (juce::MidiMessage::noteOn (10, 45, (juce::uint8) 100));   // top row, pad 2: D#4
        {
            juce::uint32 la = 0, lb = 0;
            juce::MidiBuffer m1, m2; p->processBlock (buf, m1); pb->processBlock (buf, m2);
            juce::ignoreUnused (la, lb);
            check (((p->getKeysHeld() >> 9) & 1u) && ((p->getKeysHeld() >> 10) & 1u) && (pb->getKeysHeld() & (3u << 9)) == 0,
                   "BeatStep Pro pads are a keyboard on FM-1 A: bottom row naturals, top row sharps");
        }
        bsp.feed (juce::MidiMessage::noteOff (10, 37));
        bsp.feed (juce::MidiMessage::noteOff (10, 45));
        run();
        // taught: knobs that send CC 1..16, relative (centred on 64)
        bsp.teach();
        for (int k = 0; k < 16; ++k)
            for (int v : { 65, 65, 63 })
                bsp.feed (juce::MidiMessage::controllerEvent (1, k + 1, v));
        check (bsp.getTeachStep() == -1 && bsp.getKnobCc (0) == 1 && bsp.getKnobCc (15) == 16, "teaching the BeatStep Pro's knobs learns all 16 in order");
        {
            run();
            const int t2 = p->getEncoderTurns (FWE_K2);
            for (int i = 0; i < 3; ++i) { bsp.feed (juce::MidiMessage::controllerEvent (1, 2, 66)); run(); }   // knob 2, +2 each
            check (p->getEncoderTurns (FWE_K2) - t2 == 6, "a taught relative knob turns by its steps");
        }
        bsp.resetKnobs();
        check (bsp.getKnobCc (0) == 10, "the BeatStep Pro's knobs go back to the factory CCs");
        pb->setSide (0);
        p->setSide (1);
        bsp.feed (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 100));
        run();
        check (((pb->getKeysHeld() >> 9) & 1u) && ! ((p->getKeysHeld() >> 9) & 1u), "swapping A and B swaps what the BeatStep Pro plays");
        bsp.feed (juce::MidiMessage::noteOff (1, 62));
        run();
        p->setSide (0);
        onUi ([&] { pb.reset(); });
    }

    // the editor turns an encoder: it reaches the firmware and its save
    const int k2 = p->getEncoderTurns (FWE_K2);
    p->turnEncoder (FWE_K2, 5);
    for (int b = 0; b < 120; ++b) { juce::MidiBuffer m; p->processBlock (buf, m); }
    check (p->getEncoderTurns (FWE_K2) - k2 == 5, "encoder turns reach the firmware");
    // a BeatStep knob (CC 10, absolute) turns KNOB1; pushing past 127 keeps turning
    {
        const int before = p->getEncoderTurns (FWE_K1);
        for (int v : { 60, 64, 70, 127, 127 })
        {
            juce::MidiBuffer m;
            m.addEvent (juce::MidiMessage::controllerEvent (1, 10, v), 0);
            p->processBlock (buf, m);
        }
        check (p->getEncoderTurns (FWE_K1) - before == 4 + 6 + 57 + 1, "a mapped CC turns its knob");
        p->learnCc (FWE_SELECT);
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::controllerEvent (1, 21, 5), 0);
        p->processBlock (buf, m);
        check (p->getCc (FWE_SELECT) == 21, "MIDI learn maps a new CC");
    }
    // VIBE FM Link: its CCs work the panel, and the screen mirror decodes to the firmware's screen
    {
        auto& c = *p->controller;
        c.feedAsLink (juce::MidiMessage::controllerEvent (1, 48, 127));            // HOME down
        check ((p->getButtonsHeld() >> FWB_HOME) & 1u, "an FM-1's HOME presses HOME");
        c.feedAsLink (juce::MidiMessage::controllerEvent (1, 48, 0));
        c.feedAsLink (juce::MidiMessage::controllerEvent (1, 62, 127));            // GLO + LFO (F3)
        check (p->getButtonsHeld() == ((1u << FWB_GLO) | (1u << FWB_LFO)), "GLO + LFO from an FM-1");
        c.feedAsLink (juce::MidiMessage::controllerEvent (1, 62, 0));
        const int k3 = p->getEncoderTurns (FWE_K3);
        c.feedAsLink (juce::MidiMessage::controllerEvent (1, 22, 125));           // KNOB3, -3
        check (p->getEncoderTurns (FWE_K3) - k3 == -3, "an FM-1's KNOB3 turns KNOB3 (relative)");
        c.feedAsLink (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100));
        check ((p->getKeysHeld() >> 7) & 1u, "an FM-1's key plays the panel's key");
        c.feedAsLink (juce::MidiMessage::noteOff (1, 60));

        std::vector<uint16_t> frame (240 * 240), shown (240 * 240, 0xFFFF), drawn (240 * 240, 0);
        juce::Random rnd (7);
        for (size_t i = 0; i < frame.size(); ++i)
            frame[i] = (i / 240) % 9 < 5 ? (uint16_t) 0x1F00 : (uint16_t) rnd.nextInt (65536);   // runs and noise
        int msgs = 0; size_t bytes = 0; bool tooBig = false;
        Controller::encodeScreen (frame.data(), shown, [&] (const std::vector<uint8_t>& m)
        {
            ++msgs; bytes += m.size(); tooBig |= m.size() > 520;
            // link.c's m_rx, over the bytes between F0 and F7
            const uint8_t* b = m.data() + 1; const unsigned n = (unsigned) m.size() - 2;
            uint32_t i = (uint32_t) b[4] << 14 | (uint32_t) b[5] << 7 | b[6], k = 7, x = i % 240, y = i / 240;
            while (k < n && y < 240)
            {
                uint32_t t = b[k++], cnt = t < 64 ? t + 1 : t - 63; uint16_t col = 0;
                auto get = [&] { uint32_t v = (uint32_t) (b[k] & 3) << 14 | (uint32_t) b[k + 1] << 7 | b[k + 2]; k += 3; return (uint16_t) (v >> 8 | (v & 255) << 8); };
                if (t < 64) col = get();
                for (; cnt && y < 240; cnt--) { if (t >= 64) col = get(); drawn[y * 240 + x] = col; if (++x == 240) { x = 0; y++; } }
            }
            return true;
        });
        std::printf ("     screen mirror: %d messages, %zu bytes for a full screen\n", msgs, bytes);
        check (drawn == frame && shown == frame && ! tooBig, "the screen mirror decodes to the firmware's screen");
        int again = 0;
        Controller::encodeScreen (frame.data(), shown, [&] (const std::vector<uint8_t>&) { ++again; return true; });
        check (again == 0, "an unchanged screen sends nothing");
    }
    juce::MemoryBlock state;
    p->getStateInformation (state);
    std::unique_ptr<FM1Processor> q;
    onUi ([&] { q.reset (dynamic_cast<FM1Processor*> (createPluginFilter())); q->setStateInformation (state.getData(), (int) state.getSize()); });
    check (q->getFirmwareId() == "testfw", "state restores the firmware");
    check (q->getCc (FWE_SELECT) == 21, "state restores the MIDI mapping");
    onUi ([&] { q.reset(); });

    // the UI, both pages, at 1x
    p->uiScaleStep.store (1);
    std::unique_ptr<juce::AudioProcessorEditor> ed;
    onUi ([&] { ed.reset (p->createEditor()); ed->setVisible (true); });
    // hold a chord on the panel's keys and a button, so the glow shows
    p->setKeys ((1u << 7) | (1u << 11) | (1u << 14));
    p->setButtons (1u << FWB_HOME);
    for (int i = 0; i < 30; ++i) { juce::MidiBuffer m; p->processBlock (buf, m); pump (20); }
    auto shot = [&] (const char* name) { onUi ([&] {
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream os (out.getChildFile (name));
        os.setPosition (0); os.truncate();
        png.writeImageToStream (img, os);
        std::printf ("     wrote %s (%dx%d)\n", name, img.getWidth(), img.getHeight());
    }); };
    // a firmware with no native build runs its FM-1 package on the emulator engine
    if (auto pkg = juce::File (juce::SystemStats::getEnvironmentVariable ("FM1_TEST_PKG", {})); pkg.existsAsFile())
    {
        auto dst = Paths::firmwares().getChildFile ("emutest.fwsc");
        pkg.copyFileTo (dst);
        onUi ([&] { p->library->rescanInstalled(); });
        auto* inst = p->library->findInstalled ("emutest");
        check (inst != nullptr && inst->emulated, "a package installs as an emulated firmware");
        bool loaded = false;
        onUi ([&] { loaded = p->loadFirmware ("emutest"); });
        check (loaded && p->isEmulated(), "an emulated firmware loads");
        if (! loaded) std::printf ("     %s\n", p->getLoadError().toRawUTF8());
        double e = 0;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const int blocks = 48000 * 8 / 512;
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer m;
            if (b == 48000 * 3 / 512) m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
            if (b == 48000 * 5 / 512) m.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
            p->setKeys (b >= 48000 * 3 / 512 && b < 48000 * 5 / 512 ? 1u << 7 : 0u);
            p->processBlock (buf, m);
            if (b > 48000 * 3 / 512) e += buf.getRMSLevel (0, 0, 512);
        }
        const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        std::printf ("     emulated: %.1fx real time, mean rms %.4f, %s\n", 8.0 / secs, e / (blocks - 48000 * 3 / 512), p->getLoadError().toRawUTF8());
        check (e / (blocks - 48000 * 3 / 512) > 0.002, "the emulated firmware makes sound");
        check (p->copyScreen (scr, serial), "the emulated firmware draws its screen");
        shot ("play-emulated.png");
        juce::MemoryBlock st;
        p->getStateInformation (st);
        std::printf ("     state with the emulated flash: %d bytes\n", (int) st.getSize());
        check (st.getSize() < 400000, "an emulated firmware's flash is kept compressed in the state");
        onUi ([&] { p->setStateInformation (st.getData(), (int) st.getSize()); });
        check (p->getFirmwareId() == "emutest" && p->isEmulated(), "state restores the emulated firmware");
        onUi ([&] { p->loadFirmware ("testfw"); });
        dst.deleteFile();
        onUi ([&] { p->library->rescanInstalled(); });
    }
    {
        bool fav = false;
        onUi ([&] { p->library->toggleFavorite ("testfw"); fav = p->library->isFavorite ("testfw") && p->library->getInstalled().getFirst().id == "testfw"; });
        check (fav, "a favorite firmware is starred and listed first");
        onUi ([&] { p->library->toggleFavorite ("testfw"); });
    }
    shot ("play.png");
    onUi ([&] { p->library->refreshHub(); });
    pump (8000);
    if (auto* fe = dynamic_cast<FM1Editor*> (ed.get())) juce::ignoreUnused (fe);
    // switch to the hub by clicking its nav button
    onUi ([&] {
        auto* content = ed->getChildComponent (0);
        juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), { 300, 25 }, {}, 1.0f, 0, 0, 0, 0, content, content,
                            juce::Time::getCurrentTime(), { 300, 25 }, juce::Time::getCurrentTime(), 1, false);
        content->mouseUp (e);
    });
    pump (300);
    shot ("hub.png");
    std::printf ("     hub state %d, catalogue %d, error: %s\n", (int) p->library->getHubState(), p->library->getCatalogue().size(), p->library->getHubError().toRawUTF8());
    // with a builds index in place (the ports-url override), GET ALL installs every available firmware
    int avail = 0, before = 0;
    onUi ([&] { avail = p->library->countDownloadable(); before = p->library->getInstalled().size(); });
    // (only against a local builds index: never a mass download from the real Hub)
    if (avail > 0 && juce::SystemStats::getEnvironmentVariable ("FM1_TEST_GETALL", {}).isNotEmpty())
    {
        onUi ([&] { p->library->downloadAll(); });
        pump (300);
        shot ("hub-getall.png");
        for (int i = 0; i < 100; ++i)
        {
            int left = 0;
            onUi ([&] { left = p->library->countDownloadable(); for (auto& f : p->library->getCatalogue()) left += p->library->getProgress (f.id) >= 0.0f ? 1 : 0; });
            if (left == 0) break;
            pump (100);
        }
        int after = 0;
        onUi ([&] { after = p->library->getInstalled().size(); });
        std::printf ("     %d available, installed %d -> %d\n", avail, before, after);
        check (after - before == avail, "GET ALL installs every available firmware");
        pump (300);
        shot ("hub-after.png");
    }
    onUi ([&] { ed.reset(); p.reset(); });
    std::printf (fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}

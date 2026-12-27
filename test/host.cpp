#include <map>
// Headless check of FM-1 Native: loads the plugin's processor, plays notes into the installed test
#include <thread>
// firmware, checks that sound comes out, the screen changes and saves round-trip, and writes PNGs of
// the editor's two pages.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "../Source/FourTrack.h"
#include "../Source/FxChain.h"
#include "../Source/Generative.h"
#include "../Source/GenPresets.h"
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

    // FM1_TRY=<id>: only boot that installed firmware and play it a little (for checking one from the Hub)
    if (auto tryId = juce::SystemStats::getEnvironmentVariable ("FM1_TRY", {}); tryId.isNotEmpty())
    {
        const bool ok = p->loadFirmware (tryId);
        std::printf ("load %s: %s  emulated %d  rate %u\n", tryId.toRawUTF8(), ok ? "ok" : p->getLoadError().toRawUTF8(), (int) p->isEmulated(), p->getFirmwareRate());
        p->setRateAndBufferSizeDetails (48000.0, 512);
        p->prepareToPlay (48000.0, 512);
        juce::AudioBuffer<float> b (2, 512);
        double e = 0; int screens = 0; uint32_t ser = 0xFFFFFFFF; uint16_t sc[240 * 240];
        const int secs = juce::SystemStats::getEnvironmentVariable ("FM1_TRY_SECS", "10").getIntValue();
        for (int k = 0; k < secs * 94; ++k)    // a chord held from 1 s to 6 s, then every button and knob in turn
        {
            juce::MidiBuffer m;
            if (k > 600)
            {
                const int t = (k - 600) / 40;
                p->setButtons ((k / 20) % 2 ? 1u << (t % 14) : 0u);
                if (k % 7 == 0) p->turnEncoder (t % 7, (k / 300) % 2 ? 1 : -1);
                p->setKeys ((k / 30) % 2 ? 1u << (t % 27) : 0u);
                if (p->getLoadError().isNotEmpty()) { std::printf ("halted at %.1f s (button %d)\n", k / 94.0, t % 14); break; }
            }
            if (k == 94) for (int nn : { 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOn (1, nn, (juce::uint8) 100), 0);
            if (k == 560) for (int nn : { 60, 64, 67 }) m.addEvent (juce::MidiMessage::noteOff (1, nn), 0);
            p->processBlock (b, m);
            e += b.getRMSLevel (0, 0, 512);
            if (p->copyScreen (sc, ser)) ++screens;
        }
        std::printf ("energy %.3f  screens %d  error '%s'\n", e, screens, p->getLoadError().toRawUTF8());
        onUi ([&] { p.reset(); });
        return ok ? 0 : 1;
    }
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
        pb->setSide (1);
        {
            // with an FM-1 C: drums, seq 1 and seq 2 all at once each reach only their own FM-1
            std::unique_ptr<FM1Processor> pc;
            onUi ([&] { pc.reset (dynamic_cast<FM1Processor*> (createPluginFilter())); });
            pc->setSide (2);
            pc->loadFirmware ("testfw");
            pc->prepareToPlay (48000.0, 512);
            auto run3 = [&] { juce::MidiBuffer m1, m2, m3; p->processBlock (buf, m1); pb->processBlock (buf, m2); pc->processBlock (buf, m3); };
            bsp.feed (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100));   // drums: pad 1, C's C4
            bsp.feed (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 100));    // seq 1: A's D4
            bsp.feed (juce::MidiMessage::noteOn (2, 65, (juce::uint8) 100));    // seq 2: B's F4
            run3();
            check (pc->getKeysHeld() == (1u << 7) && p->getKeysHeld() == (1u << 9) && pb->getKeysHeld() == (1u << 12),
                   "drums play only FM-1 C, seq 1 only A, seq 2 only B, all at once");
            bsp.feed (juce::MidiMessage::noteOff (10, 36));
            bsp.feed (juce::MidiMessage::noteOff (1, 62));
            bsp.feed (juce::MidiMessage::noteOff (2, 65));
            run3();
            onUi ([&] { pc.reset(); });
        }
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
        check (st.getSize() < 700000, "an emulated firmware's flash is kept compressed in the state");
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
    if (std::getenv ("FM1_TEST_SKINS") != nullptr)
        for (int k = 0; k < 7; ++k)
        {
            p->setSkin (k);
            pump (100);
            shot (("skin-" + juce::String (k) + ".png").toRawUTF8());
        }
    p->setSkin (2);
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
    {
        // the app's 4-track: record a tone from A on track 1 (after a count-in), overdub B on track 2, bounce
        FourTrack tape;
        const double sr = 48000.0;
        const int blk = 512;
        tape.prepare (sr);
        std::vector<float> al (blk), ar (blk), bl (blk), br (blk), ol (blk), orr (blk);
        const float* a[2] = { al.data(), ar.data() }; const float* b[2] = { bl.data(), br.data() };
        float* o[2] = { ol.data(), orr.data() };
        std::vector<float> zeros ((size_t) blk, 0.0f);
        const float* silent[2] = { zeros.data(), zeros.data() };
        {
            // the master limiter holds a +12 dB signal under -0.3 dBFS, and does nothing when off
            for (int i = 0; i < blk; ++i) ol[(size_t) i] = orr[(size_t) i] = 4.0f * std::sin (0.05f * (float) i);
            tape.limitMaster (o, 2, blk);
            check (std::abs (ol[100]) > 1.0f, "the limiter is out of the way when off");
            tape.limiterOn = true;
            float pk = 0;
            for (int rep = 0; rep < 4; ++rep)
            {
                for (int i = 0; i < blk; ++i) ol[(size_t) i] = orr[(size_t) i] = 4.0f * std::sin (0.05f * (float) i);
                tape.limitMaster (o, 2, blk);
                for (int i = 0; i < blk; ++i) pk = std::max (pk, std::abs (ol[(size_t) i]));
            }
            check (pk <= 0.967f && pk > 0.8f && tape.limiterReduction.load() < -6.0f, "the master limiter holds the peak under -0.3 dBFS");
            tape.limiterOn = false;
        }
        auto run = [&] (int blocks, float freqA, float freqB, double& outEnergy)
        {
            static double ph = 0;
            for (int k = 0; k < blocks; ++k)
            {
                for (int i = 0; i < blk; ++i, ph += 1.0)
                {
                    al[(size_t) i] = ar[(size_t) i] = 0.4f * (float) std::sin (ph * 6.2831853 * freqA / sr);
                    bl[(size_t) i] = br[(size_t) i] = 0.4f * (float) std::sin (ph * 6.2831853 * freqB / sr);
                    ol[(size_t) i] = orr[(size_t) i] = 0;
                }
                tape.maintain();
                tape.process (a, b, silent, nullptr, 0, o, 2, blk);
                for (int i = 0; i < blk; ++i) outEnergy += (double) ol[(size_t) i] * ol[(size_t) i];
            }
        };
        double e = 0;
        tape.motor = false;     // no spin-up or wind-down: the lengths below are exact
        tape.clickOn = true; tape.countIn = true; tape.clickBpm = 120.0;
        tape.setArmed (0, true);
        tape.record();
        run (188, 440, 0, e);  // one bar at 120 is 2 s of count-in
        check (tape.getPosition() == 0 && tape.countInBeat() == 0 && e > 1.0, "the click counts in a bar before the tape rolls");
        run (188, 440, 0, e);  // then 2 s of A
        tape.stop(); tape.rewind(); tape.setArmed (0, false);
        check (std::abs (tape.getLength (0) - 188 * blk) <= blk, "track 1 records A for as long as REC runs");
        tape.clickOn = false;
        tape.setSource (1, FourTrack::fromB); tape.setArmed (1, true);
        e = 0;
        tape.record();
        run (100, 0, 660, e);
        check (e > 10.0, "track 1 plays back while track 2 overdubs B");
        tape.stop(); tape.setArmed (1, false);
        tape.setMuted (0, true); tape.rewind(); tape.play();
        double muted = 0; run (50, 0, 0, muted);
        tape.stop(); tape.setMuted (0, false);
        tape.setSoloed (0, true); tape.rewind(); tape.play();
        double solo = 0; run (50, 0, 0, solo);
        tape.stop(); tape.setSoloed (0, false);
        check (muted > 1.0 && solo > 1.0, "mute and solo leave the other track playing");
        auto dir = juce::File::createTempFile ("bounce"); dir.createDirectory();
        juce::String err;
        auto mix = dir.getChildFile ("mix.wav");
        const bool ok = tape.bounce (mix, true, err);
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> rd (wav.createReaderFor (new juce::FileInputStream (mix), true));
        check (ok && rd != nullptr && std::abs ((double) rd->lengthInSamples - 188.0 * blk) <= blk && rd->bitsPerSample == 24
               && dir.getChildFile ("mix - track 2.wav").existsAsFile(), "the bounce writes a 24-bit WAV and stems");
        {
            // a tape saved as a project folder (Track N.wav beside the .fm1tape) and opened again
            auto tf = dir.getChildFile ("My tape").getChildFile ("My tape.fm1tape");
            const auto l0 = tape.getLength (0), l1 = tape.getLength (1);
            const bool saved = tape.saveTape (tf, "<FM1TAPE title=\"My tape\"/>", err);
            auto tracksDir = tf.getSiblingFile ("Tracks 1-4");
            const bool stems = tracksDir.getChildFile ("Track 1.wav").existsAsFile() && tracksDir.getChildFile ("Track 2.wav").existsAsFile() && ! tracksDir.getChildFile ("Track 3.wav").exists()
                               && tf.getSiblingFile ("Misc. Project Recordings").isDirectory();
            tape.newTape();
            const bool cleared = tape.getLongest() == 0;
            juce::String meta;
            const bool loaded = tape.loadTape (tf, meta, err);
            check (saved && stems && cleared && loaded && tape.getLength (0) == l0 && tape.getLength (1) == l1 && meta.contains ("My tape") && ! tape.isDirty(),
                   "a tape saves as a folder of track WAVs and opens again");
        }
        {
            // SPEED (varispeed): the tape itself runs at x0.5 .. x2, recording too, like a real deck
            tape.newTape();
            std::vector<float> i1 (blk), i2 (blk);
            const float* live[2] = { i1.data(), i2.data() };
            auto roll = [&] (int blocks)
            {
                static double ph = 0;
                for (int k = 0; k < blocks; ++k)
                {
                    for (int i = 0; i < blk; ++i, ph += 1.0)
                    {
                        al[(size_t) i] = ar[(size_t) i] = 0.4f * (float) std::sin (ph * 6.2831853 * 440.0 / sr);
                        i1[(size_t) i] = 0.0f;
                        i2[(size_t) i] = 0.5f * (float) std::sin (ph * 6.2831853 * 220.0 / sr);
                        ol[(size_t) i] = orr[(size_t) i] = 0;
                    }
                    tape.maintain();
                    tape.process (a, b, silent, live, 2, o, 2, blk);
                }
            };
            tape.speed = -12.0f;
            tape.setSource (0, FourTrack::fromA); tape.setArmed (0, true);
            tape.record(); roll (100); tape.stop(); tape.setArmed (0, false);
            const auto slow = tape.getLength (0);
            check (std::abs ((double) slow - 50.0 * blk) <= 2 * blk, "at half speed the tape records half as much tape");
            tape.speed = 0.0f; tape.rewind(); tape.play(); roll (30); tape.stop();
            check (std::abs ((double) tape.getPosition() - 30.0 * blk) <= 2 * blk, "at normal speed it plays back twice as fast (the counter follows the tape)");
            tape.speed = 12.0f; tape.rewind(); tape.play(); roll (40); tape.stop();
            check (std::abs ((double) tape.getPosition() - 80.0 * blk) <= 5 * blk, "at double speed the tape runs twice as far");
            tape.speed = 0.0f;
            // channel 5: the interface, IN 2 in mono, lined up by the latency
            tape.setSource (FourTrack::inputTrack, FourTrack::fromIn2); tape.setMode (FourTrack::inputTrack, FourTrack::mono);
            tape.inputLatency = 64;
            tape.play(); roll (20); tape.stop();     // the motor settles back to normal speed
            tape.setArmed (FourTrack::inputTrack, true);
            tape.rewind(); tape.record(); roll (40); tape.stop(); tape.setArmed (FourTrack::inputTrack, false);
            const auto l5 = tape.getLength (FourTrack::inputTrack);
            check (std::abs ((double) l5 - (40.0 * blk - 64)) <= 16, "channel 5 records the interface's input, moved back by the latency");
            std::vector<float> ov;
            tape.masterOverview (0, tape.getLongest() * 2, 100, ov);
            check (ov[10] > 0.05f && ov[45] > 0.0f && ov[60] == 0.0f && ov[90] == 0.0f, "the master waveform shows what's on the tape");
            // PRINT TO 4: everything onto track 4, the rest freed; undo puts it back
            juce::String perr;
            tape.speed = 12.0f;
            const bool printed = tape.printDown (perr);
            tape.speed = 0.0f;
            const bool moved = tape.getLength (3) > 0 && tape.getLength (0) == 0 && tape.getLength (FourTrack::inputTrack) == 0
                               && std::abs ((double) tape.getLength (3) - slow / 2.0) <= blk;
            check (printed && moved, "PRINT mixes every track onto track 4 at the speed set and frees the others");
            check (tape.undoPrint() && tape.getLength (0) == slow && tape.getLength (FourTrack::inputTrack) == l5 && tape.getLength (3) == 0, "undoing a print puts all the tracks back");
            // side B: the same tape turned over, tracks in reverse order and backwards
            {
                const auto len = tape.getLongest(), l1 = tape.getLength (0);
                tape.locate (len / 4);
                const bool flipped = tape.flipSide();
                const bool ok = flipped && tape.getSide() == 1 && tape.getLength (3) == len && tape.getLength (0) == 0
                                && tape.getLength (FourTrack::inputTrack) == len && tape.getPosition() == len - len / 4;
                tape.flipSide();
                check (ok && tape.getSide() == 0 && tape.getLength (0) == l1 && tape.getPosition() == len / 4,
                       "flipping to side B turns the tape over (4 3 2 1, backwards) and back again");
            }
            {
                // closer to real tape: a hot input saturates, a bounce is a generation down, the motor winds down
                std::vector<float> l (64), r (64);
                for (int i = 0; i < 64; ++i) l[(size_t) i] = r[(size_t) i] = (i % 2 ? 1.5f : -1.5f);
                check (std::abs (FourTrack::speedCutoff (0.5) - 5000.0) < 1.0 && FourTrack::speedCutoff (1.0) > 1.0e8, "slower tape is duller");
                check (std::abs (FourTrack::tapeSat (0.3f) - 0.3f) < 1.0e-6f && FourTrack::tapeSat (1.5f) < 1.0f && FourTrack::tapeSat (1.5f) > 0.95f,
                       "a hot input rounds off softly on the way to tape");
                tape.motor = true;
                tape.rewind(); tape.play(); roll (20);
                const auto before = tape.getPosition();
                tape.stopWithWindDown();
                roll (2);
                const bool still = tape.getPosition() > before && tape.busy();
                roll (60);
                check (still && ! tape.busy(), "STOP lets the motor wind down, then the tape rests");
                tape.motor = false;
            }
            {
                // what goes on tape is exactly what came in, whatever block sizes the device gives
                tape.newTape();
                tape.speed = 0.0f;
                tape.setSource (0, FourTrack::fromA); tape.setMode (0, FourTrack::stereo); tape.setTrim (0, 0.0f); tape.setArmed (0, true);
                tape.record();
                juce::Random rnd (7);
                std::vector<float> want;
                double ph = 0;
                std::vector<float> sl (4096), sr2 (4096), z (4096), o1 (4096), o2 (4096);
                const float* A[2] = { sl.data(), sr2.data() };
                const float* Z[2] = { z.data(), z.data() };
                float* O[2] = { o1.data(), o2.data() };
                for (int k = 0; k < 300; ++k)
                {
                    const int m = 1 + rnd.nextInt (4000);
                    for (int i = 0; i < m; ++i, ph += 1.0) { sl[(size_t) i] = sr2[(size_t) i] = 0.3f * (float) std::sin (ph * 0.0571); want.push_back (sl[(size_t) i]); }
                    tape.maintain();
                    tape.process (A, Z, Z, nullptr, 0, O, 2, m);
                }
                tape.stop(); tape.setArmed (0, false);
                auto wf = juce::File::createTempFile ("exact.wav");
                juce::String e2;
                tape.exportTrack (0, wf, e2);
                juce::WavAudioFormat wv;
                std::unique_ptr<juce::AudioFormatReader> rd2 (wv.createReaderFor (new juce::FileInputStream (wf), true));
                float worst = 1.0f;
                if (rd2 != nullptr && rd2->lengthInSamples == (juce::int64) want.size())
                {
                    juce::AudioBuffer<float> got (2, (int) want.size());
                    rd2->read (&got, 0, (int) want.size(), 0, true, true);
                    worst = 0.0f;
                    for (size_t i = 0; i < want.size(); ++i) worst = juce::jmax (worst, std::abs (got.getSample (0, (int) i) - FourTrack::tapeSat (want[i])));
                }
                wf.deleteFile();
                check (worst < 1.0e-3f, "a recording is sample-exact whatever block sizes the device gives");
            }
            tape.inputLatency = 0;
            tape.newTape();
        }
        dir.deleteRecursively();

        // the DAC models and every effect, stacked in all sorts of ways, run clean and stay finite
        FxChain fx;
        fx.prepare (sr, blk);
        bool finite = true; double wet = 0;
        for (int d = 0; d < FxChain::numDacs * 3; ++d)
        {
            fx.dac = d % FxChain::numDacs;
            for (int s = 0; s < FxChain::numSlots; ++s) fx.on[s] = ((d + s) % 3) != 0;
            fx.on[FxChain::slotDelay] = true;
            fx.type[FxChain::slotMfx] = d % FxChain::numMfx;
            fx.type[FxChain::slotDelay] = d % FxChain::numDelayTypes;
            fx.type[FxChain::slotVerb] = d % FxChain::numVerbTypes;
            for (int s = 0; s < FxChain::numSlots; ++s)
                for (int k = 0; k < 3; ++k) fx.ctrl[s][k] = (float) ((d * 7 + s * 3 + k * 5) % 11) / 10.0f;
            for (int k = 0; k < 40; ++k)
            {
                for (int i = 0; i < blk; ++i) { ol[(size_t) i] = orr[(size_t) i] = k < 10 ? 0.5f * (float) std::sin (i * 0.05) : 0.0f; }
                fx.process (ol.data(), orr.data(), blk);
                for (int i = 0; i < blk; ++i) { finite = finite && std::isfinite (ol[(size_t) i]) && std::abs (ol[(size_t) i]) < 4.0f; if (k > 20) wet += std::abs (orr[(size_t) i]); }
            }
        }
        check (finite, "every DAC model and stack of effects stays finite and in range");
        check (wet > 1.0, "delays and reverbs ring on after the input stops");
        FxChain fx2; fx2.fromString (fx.toString());
        bool same = fx2.dac.load() == fx.dac.load();
        for (int s = 0; s < FxChain::numSlots; ++s)
            same = same && fx2.on[s].load() == fx.on[s].load() && fx2.type[s].load() == fx.type[s].load() && std::abs (fx2.ctrl[s][2].load() - fx.ctrl[s][2].load()) < 1e-4f;
        check (same, "FX settings save and load");
        FxChain old; old.fromString ("dac=2;mod=1;modRate=0.7;delay=2;delayDiv=3;verb=3;verbMix=0.4");
        check (old.dac.load() == 2 && old.on[FxChain::slotMfx].load() && old.type[FxChain::slotMfx].load() == FxChain::mfxChorus
               && old.on[FxChain::slotDelay].load() && old.type[FxChain::slotDelay].load() == FxChain::delayPingPong
               && old.on[FxChain::slotVerb].load() && old.type[FxChain::slotVerb].load() == FxChain::verbPlate, "FX settings from before the stack carry over");
    }
    {
        // GEN: the pure rules, then every kind playing for a while
        int hits = 0; juce::String e38;
        for (int i = 0; i < 8; ++i) { const bool h = Generative::euclid (3, 8, i); hits += h; e38 << (h ? "x" : "."); }
        check (hits == 3 && e38 == "x..x..x.", "EUCLID spreads 3 hits over 8 steps evenly");
        uint8_t blink[Generative::rows][Generative::cols] {};
        blink[3][4] = blink[3][5] = blink[3][6] = 1;
        check (Generative::lifeNext (blink, 2, 5) == 1 && Generative::lifeNext (blink, 4, 5) == 1 && Generative::lifeNext (blink, 3, 4) == 0
               && Generative::lifeNext (blink, 3, 5) == 1, "LIFE follows Conway's rules (a blinker turns)");
        Generative gen;
        check (gen.degreeToNote (0, 3) == 60 && gen.degreeToNote (7, 3) == 72 && gen.degreeToNote (2, 3) == 64, "degrees of C major from C4");

        const double sr = 48000; const int blk = 512;
        const int chans[3] = { 1, 2, 3 };
        Generative::Event ev[Generative::maxEvents];
        for (int v = 0; v < Generative::numVoices; ++v) gen.voice[v].on = true;
        gen.voice[3].target = Generative::toMidi; gen.voice[3].channel = 9;
        int ons[4] {}, offs[4] {}; bool inScale = true, ordered = true, timed = true;
        std::map<int, int> sounding;   // target*256+note -> count
        double beat = 0; bool firstOn = false;
        for (int b = 0; b < 4000; ++b)     // about 43 s at 120
        {
            const int ne = gen.process (beat, 120.0, true, b == 0, blk, sr, chans, ev);
            for (int i = 0; i < ne; ++i)
            {
                const auto& e = ev[i];
                timed = timed && e.pos >= 0 && e.pos < blk;
                const bool on = (e.s & 0xF0) == 0x90;
                const int key = e.target * 256 + e.a;
                if (on) { ++ons[e.target]; ++sounding[key]; if (b == 0 && e.pos == 0) firstOn = true;
                          if (e.target != Generative::toC) inScale = inScale && juce::Array<int> { 0, 2, 4, 5, 7, 9, 11 }.contains (e.a % 12); }
                else { ++offs[e.target]; ordered = ordered && sounding[key] > 0; --sounding[key]; }
                const int ch = (e.s & 0x0F) + 1;
                timed = timed && (e.target == Generative::toMidi ? ch == 9 : ch == chans[e.target]);
            }
            beat += blk * 120.0 / 60.0 / sr;
        }
        const int ne = gen.process (beat, 120.0, false, false, blk, sr, chans, ev);
        for (int i = 0; i < ne; ++i) { ++offs[ev[i].target]; --sounding[ev[i].target * 256 + ev[i].a]; }
        bool balanced = true;
        for (auto& kv : sounding) balanced = balanced && kv.second == 0;
        std::printf ("     GEN notes: C %d, A %d, B %d, MIDI %d\n", ons[2], ons[0], ons[1], ons[3]);
        check (ons[0] > 50 && ons[1] > 50 && ons[2] > 50 && ons[3] > 20, "every GEN voice plays by itself (EUCLID to C, SHIFT to A, ARP to B, LIFE to MIDI out)");
        check (firstOn, "GEN starts on the first beat when the clock starts");
        check (inScale, "the melodic voices stay in the key");
        check (timed, "GEN's notes land inside their block, on the right channels");
        check (ordered && balanced, "every GEN note ends, and stopping the clock ends them all");
        check (gen.voice[3].generation.load() > 5, "LIFE evolves as it plays");

        {
            // a polyrhythm: a voice on an FM-1 running 3:4 plays 3 steps for every 4 of one at 1:1
            Generative poly;
            for (int v = 0; v < Generative::numVoices; ++v) poly.voice[v].on = false;
            for (int v = 0; v < 2; ++v)
            {
                poly.setKind (v, Generative::kindArp);
                for (int c = 0; c < Generative::cols; ++c) poly.voice[v].cell[0][c] = 8;   // every step plays
                poly.voice[v].on = true; poly.voice[v].rate = 3;
            }
            poly.voice[0].target = Generative::toA; poly.voice[1].target = Generative::toB;
            const double ratios[3] = { 1.0, 0.75, 1.0 };
            int count[2] {};
            double pb = 0;
            const int blocks = (int) std::ceil (16.0 * sr * 60.0 / 120.0 / blk);   // 16 beats
            for (int b = 0; b < blocks; ++b)
            {
                const int pn = poly.process (pb, 120.0, true, b == 0, blk, sr, chans, ev, ratios);
                for (int i = 0; i < pn; ++i) if ((ev[i].s & 0xF0) == 0x90) ++count[ev[i].target];
                pb += blk * 120.0 / 60.0 / sr;
            }
            std::printf ("     1:1 %d steps, 3:4 %d steps\n", count[0], count[1]);
            check (std::abs (count[0] - 64) <= 1 && std::abs (count[1] - 48) <= 1, "a 3:4 polyrhythm plays 3 steps to the clock's 4");
        }
        {
            // every ready-made preset plays by itself, and a preset saves and loads by name
            bool allPlay = true;
            for (auto& pr : genPresets())
            {
                Generative pg;
                pr.apply (pg);
                int notes = 0; double pb = 0;
                for (int b = 0; b < 1000; ++b)
                {
                    const int pn = pg.process (pb, 120.0, true, b == 0, blk, sr, chans, ev);
                    for (int i = 0; i < pn; ++i) if ((ev[i].s & 0xF0) == 0x90) ++notes;
                    pb += blk * 120.0 / 60.0 / sr;
                }
                if (notes < 6) { allPlay = false; std::printf ("     %s: %d notes\n", pr.name, notes); }
            }
            check (allPlay && genPresets().size() >= 10, "every GEN preset plays by itself");
            Generative ps; genPresets()[3].apply (ps); ps.voice[1].cell[0][2] = 7;
            Generative pl;
            check (saveGenPreset (ps, "test preset") && loadGenPreset (pl, "test preset") && pl.voice[1].cell[0][2].load() == 7
                   && userGenPresets().contains ("test preset"), "your GEN presets save and load by name");
            deleteGenPreset ("test preset");
        }
        Generative g2; g2.fromString (gen.toString());
        bool same = g2.root.load() == gen.root.load();
        for (int v = 0; v < Generative::numVoices; ++v)
        {
            same = same && g2.voice[v].kind.load() == gen.voice[v].kind.load() && g2.voice[v].target.load() == gen.voice[v].target.load()
                   && g2.voice[v].on.load() == gen.voice[v].on.load() && std::abs (g2.voice[v].param[1].load() - gen.voice[v].param[1].load()) < 1e-4f;
            for (int r = 0; r < Generative::rows; ++r)
                for (int c = 0; c < Generative::cols; ++c) same = same && g2.voice[v].cell[r][c].load() == gen.voice[v].cell[r][c].load();
        }
        check (same, "GEN saves and loads, grids and all");
    }
    onUi ([&] { ed.reset(); p.reset(); });
    std::printf (fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}

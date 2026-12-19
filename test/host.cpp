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

    // the editor turns an encoder: it reaches the firmware and its save
    p->turnEncoder (FWE_K2, 5);
    for (int b = 0; b < 120; ++b) { juce::MidiBuffer m; p->processBlock (buf, m); }
    check (p->getEncoderTurns (FWE_K2) == 5, "encoder turns reach the firmware");
    juce::MemoryBlock state;
    p->getStateInformation (state);
    std::unique_ptr<FM1Processor> q;
    onUi ([&] { q.reset (dynamic_cast<FM1Processor*> (createPluginFilter())); q->setStateInformation (state.getData(), (int) state.getSize()); });
    check (q->getFirmwareId() == "testfw", "state restores the firmware");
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
    onUi ([&] { ed.reset(); p.reset(); });
    std::printf (fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}

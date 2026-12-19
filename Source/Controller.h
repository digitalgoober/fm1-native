#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <array>
#include <atomic>

class FM1Processor;

// A MIDI controller the plugin opens itself, one per instance, so that each instance can have its own
// hardware whatever the host routes. A real FM-1 running the VIBE FM Link firmware (Firmware Hub,
// zvenson/vibe-link) is understood fully: its keys are the panel's keys, its seven encoders and
// MASTER the panel's, every button the panel's button, and the plugin sends the firmware's screen
// back so the FM-1 shows it. Any other controller's MIDI is simply added to the host's.
class Controller : private juce::MidiInputCallback, private juce::Thread
{
public:
    explicit Controller (FM1Processor&);
    ~Controller() override;

    bool open (const juce::String& identifier, const juce::String& name);   // "" closes
    void close();
    juce::String getIdentifier() const { return identifier; }
    juce::String getName() const { return name; }
    bool isOpen() const { return input != nullptr; }
    bool isLink() const { return link; }
    bool isMirroring() const { return mirroring.load(); }

    // pressed on the hardware, for the panel and the audio thread
    std::atomic<uint32_t> buttons { 0 }, keys { 0 };

    // MIDI that goes on to the firmware as MIDI (the audio thread drains it)
    bool popMidi (uint8_t& s, uint8_t& a, uint8_t& b);

    static juce::String displayName (const juce::MidiDeviceInfo&, const juce::Array<juce::MidiDeviceInfo>& all);

    // the screen mirror's encoding: the SysEx messages that bring an FM-1 showing `shown` to `next` (both
    // 240 x 240, high byte first); `shown` is updated row by row as each message is handed to `send`
    static void encodeScreen (const uint16_t* next, std::vector<uint16_t>& shown, const std::function<bool (const std::vector<uint8_t>&)>& send);

    // for tests: as if this came from an FM-1 running VIBE FM Link
    void feedAsLink (const juce::MidiMessage& m) { link = true; handleIncomingMidiMessage (nullptr, m); }

private:
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void run() override;          // the screen, out to the FM-1
    void pushMidi (uint8_t s, uint8_t a, uint8_t b);
    void sendScreenChanges();

    FM1Processor& proc;
    std::unique_ptr<juce::MidiInput> input;
    std::unique_ptr<juce::MidiOutput> output;
    juce::String identifier, name;
    bool link = false;

    juce::AbstractFifo fifo { 512 };
    std::array<std::array<uint8_t, 3>, 512> queue {};
    std::array<uint8_t, 64> gloCombo {};        // F1..F6 held: which buttons they pressed

    // the screen mirror: what the FM-1 shows now, and the handshake (one message at a time)
    std::vector<uint16_t> shown, next;
    uint32_t serial = 0xFFFFFFFFu;
    juce::WaitableEvent acked;
    std::atomic<bool> mirroring { false };
    juce::uint32 lastSent = 0;
};

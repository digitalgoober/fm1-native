#include "Controller.h"
#include "PluginProcessor.h"

namespace
{
    // VIBE FM Link's CCs (firmware/src/link.c)
    constexpr int ccMaster = 7, ccEnc0 = 20, ccBtn0 = 40, ccStop = 54, ccLeft = 56, ccRight = 57, ccF1 = 60;
    // CC 20..26: KNOB1-4, SELECT, ALGORITHM, PRESETS
    const int encRole[7] = { FWE_K1, FWE_K2, FWE_K3, FWE_K4, FWE_SELECT, FWE_ALGO, FWE_PRESET };
    // CC 40 + id: the FM-1's button ids 2..13 (FX SEL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC) are fw.h's 0..11
    // F1..F6 = GLO held + EDIT ENV LFO ARP FX SEQ
    const int fButton[6] = { FWB_EDIT, FWB_ENV, FWB_LFO, FWB_ARP, FWB_FX, FWB_SEQ };
    constexpr int maxMessage = 480;   // bytes of pixel tokens in one SysEx
}

Controller::Controller (FM1Processor& p) : juce::Thread ("FM-1 Link screen"), proc (p)
{
    shown.assign ((size_t) (fwScreenSize * fwScreenSize), 0);
    next = shown;
}

Controller::~Controller() { close(); }

juce::String Controller::displayName (const juce::MidiDeviceInfo& d, const juce::Array<juce::MidiDeviceInfo>& all)
{
    // two FM-1s have the same name: number them in the order the system lists them
    int same = 0, index = 0;
    for (auto& o : all)
    {
        if (o.name == d.name) { ++same; if (o.identifier == d.identifier) index = same; }
    }
    return same > 1 ? d.name + " #" + juce::String (index) : d.name;
}

bool Controller::open (const juce::String& id, const juce::String& nm)
{
    close();
    if (id.isEmpty() && nm.isEmpty()) return true;

    auto ins = juce::MidiInput::getAvailableDevices();
    juce::MidiDeviceInfo found;
    for (auto& d : ins) if (d.identifier == id) found = d;
    if (found.identifier.isEmpty())
        for (auto& d : ins) if (displayName (d, ins) == nm) found = d;
    if (found.identifier.isEmpty()) { identifier = id; name = nm; return false; }

    // the BeatStep Pro is the companion, already routed (seq 1 to A, seq 2 to B, drums to C): as a
    // controller too it would play every FM-1 that picked it
    if (BeatStepPro::isBeatStepPro (found.name)) { identifier = {}; name = {}; return false; }
    input = juce::MidiInput::openDevice (found.identifier, this);
    if (input == nullptr) return false;
    identifier = found.identifier;
    name = displayName (found, ins);
    link = found.name.containsIgnoreCase ("VIBE FM Link");
    buttons = 0;
    keys = 0;

    // its output: the one with the same name, at the same place among same-named ones
    auto findOutput = [&]
    {
        int ordinal = 0;
        for (auto& d : ins) { if (d.identifier == found.identifier) break; if (d.name == found.name) ++ordinal; }
        int seen = 0;
        for (auto& o : juce::MidiOutput::getAvailableDevices())
            if (o.name == found.name && seen++ == ordinal)
                return juce::MidiOutput::openDevice (o.identifier);
        return std::unique_ptr<juce::MidiOutput>();
    };

    if (! link)
    {
        // macOS keeps the USB name a unit had before (say AMB-1, its previous firmware), so a unit now running
        // VIBE FM Link can carry an old name: ask it. Link answers a screen update with 7D 56 4C 03.
        if (auto probe = findOutput())
        {
            input->start();
            acked.reset();
            const uint8_t ping[] = { 0xF0, 0x7D, 0x56, 0x4C, 0x02, 0, 0, 0, 0x40, 0, 0, 0, 0xF7 };   // one black pixel, top left
            probe->sendMessageNow (juce::MidiMessage (ping, (int) sizeof (ping)));
            if (acked.wait (400))
            {
                link = true;
                output = std::move (probe);
            }
            input->stop();
        }
    }
    else
    {
        output = findOutput();
    }

    if (link && output != nullptr)
    {
        std::fill (shown.begin(), shown.end(), (uint16_t) 0xFFFF);   // unknown: send it all
        serial = 0xFFFFFFFFu;
        startThread();
    }
    else
    {
        output.reset();
    }
    input->start();
    return true;
}

void Controller::close()
{
    if (input != nullptr) input->stop();
    stopThread (2000);
    input.reset();
    output.reset();
    mirroring = false;
    buttons = 0;
    keys = 0;
    identifier = {};
    name = {};
    link = false;
}

void Controller::pushMidi (uint8_t s, uint8_t a, uint8_t b)
{
    const auto w = fifo.write (1);
    if (w.blockSize1 > 0) queue[(size_t) w.startIndex1] = { s, a, b };
    else if (w.blockSize2 > 0) queue[(size_t) w.startIndex2] = { s, a, b };
}

bool Controller::popMidi (uint8_t& s, uint8_t& a, uint8_t& b)
{
    const auto r = fifo.read (1);
    int i = r.blockSize1 > 0 ? r.startIndex1 : r.blockSize2 > 0 ? r.startIndex2 : -1;
    if (i < 0) return false;
    s = queue[(size_t) i][0]; a = queue[(size_t) i][1]; b = queue[(size_t) i][2];
    return true;
}

void Controller::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (m.isSysEx())
    {
        auto* d = m.getSysExData();
        if (m.getSysExDataSize() >= 4 && d[0] == 0x7D && d[1] == 0x56 && d[2] == 0x4C && d[3] == 0x03)
            acked.signal();
        return;
    }
    auto* raw = m.getRawData();
    const int n = m.getRawDataSize();
    if (n < 1 || n > 3) return;
    const uint8_t s = raw[0], a = n > 1 ? raw[1] : 0, b = n > 2 ? raw[2] : 0;

    if (! link) { pushMidi (s, a, b); return; }

    const int type = s & 0xF0;
    if (type == 0x90 || type == 0x80)
    {
        // its keys: F3..G5 at the FM-1's own octave are the panel's keys; shifted ones play as MIDI notes
        const int k = a - fwFirstNote;
        const bool on = type == 0x90 && b > 0;
        if (k >= 0 && k < fwNumKeys)
        {
            if (on) keys |= 1u << k; else keys &= ~(1u << k);
        }
        else
        {
            pushMidi (s, a, b);
        }
        return;
    }
    if (type != 0xB0) { pushMidi (s, a, b); return; }

    const bool pressed = b >= 64;
    auto press = [&] (int bit, bool down) { if (down) buttons |= 1u << bit; else buttons &= ~(1u << bit); };
    if (a >= ccEnc0 && a < ccEnc0 + 7)
    {
        const int steps = b < 64 ? (int) b : (int) b - 128;     // two's complement
        proc.turnEncoder (encRole[a - ccEnc0], steps);
    }
    else if (a == ccMaster)
    {
        if (auto* p = proc.params.getParameter ("master")) p->setValueNotifyingHost (b / 127.0f);
    }
    else if (a >= ccBtn0 + 2 && a <= ccBtn0 + 13)
    {
        press (a - ccBtn0 - 2, pressed);
    }
    else if (a == ccStop)   { press (FWB_PLAY, pressed); }                    // SAVE + PLAY (SAVE is already held)
    else if (a == ccLeft)   { press (FWB_OCTDN, pressed); }                   // SAVE + OCT-
    else if (a == ccRight)  { press (FWB_OCTUP, pressed); }                   // SAVE + OCT+
    else if (a >= ccF1 && a < ccF1 + 6)                                       // GLO + one of the six
    {
        press (FWB_GLO, pressed);
        press (fButton[a - ccF1], pressed);
    }
    else
    {
        pushMidi (s, a, b);
    }
}

//==============================================================================
// The screen: F0 7D 56 4C 02 i0 i1 i2 <tokens> F7. i = the first pixel (y * 240 + x) in 3 x 7 bits; a token
// t 0..63 is t + 1 pixels of one colour, t 64..127 is t - 63 pixels each with its colour; a colour is RGB565
// in 3 bytes (2 + 7 + 7 bits). The FM-1 answers F0 7D 56 4C 03 F7 when it has drawn a message.
void Controller::run()
{
    while (! threadShouldExit())
    {
        if (proc.copyScreen (next.data(), serial))
            sendScreenChanges();
        else if (juce::Time::getMillisecondCounter() - lastSent > 2000 && output != nullptr)
        {
            shown[0] = (uint16_t) ~shown[0];    // a pixel again, so the FM-1 keeps showing the mirror (3 s rule)
            sendScreenChanges();
        }
        wait (30);
    }
}

void Controller::sendScreenChanges()
{
    if (output == nullptr) return;
    encodeScreen (next.data(), shown, [this] (const std::vector<uint8_t>& msg)
    {
        if (threadShouldExit()) return false;
        acked.reset();
        output->sendMessageNow (juce::MidiMessage (msg.data(), (int) msg.size()));
        lastSent = juce::Time::getMillisecondCounter();
        mirroring = acked.wait (250);     // no answer: an FM-1 without Link 0.4, or busy; carry on slowly
        return true;
    });
}

void Controller::encodeScreen (const uint16_t* next, std::vector<uint16_t>& shown, const std::function<bool (const std::vector<uint8_t>&)>& send)
{
    const int W = fwScreenSize;
    auto colour = [] (uint16_t raw) { return (uint16_t) ((raw >> 8) | (raw << 8)); };   // high byte first -> RGB565

    for (int y = 0; y < W; ++y)
    {
        const size_t row = (size_t) (y * W);
        int x0 = 0, x1 = W - 1;
        while (x0 < W && next[row + (size_t) x0] == shown[row + (size_t) x0]) ++x0;
        if (x0 == W) continue;
        while (x1 > x0 && next[row + (size_t) x1] == shown[row + (size_t) x1]) --x1;

        int x = x0;
        while (x <= x1)
        {
            std::vector<uint8_t> msg { 0xF0, 0x7D, 0x56, 0x4C, 0x02 };
            const int i = y * W + x;
            msg.push_back ((uint8_t) ((i >> 14) & 127)); msg.push_back ((uint8_t) ((i >> 7) & 127)); msg.push_back ((uint8_t) (i & 127));
            auto putColour = [&] (uint16_t v) { msg.push_back ((uint8_t) ((v >> 14) & 3)); msg.push_back ((uint8_t) ((v >> 7) & 127)); msg.push_back ((uint8_t) (v & 127)); };
            auto at = [&] (int px) { return colour (next[row + (size_t) px]); };
            while (x <= x1 && (int) msg.size() < maxMessage)
            {
                const uint16_t c = at (x);
                int run = 1;
                while (x + run <= x1 && run < 64 && at (x + run) == c) ++run;
                if (run >= 3)
                {
                    msg.push_back ((uint8_t) (run - 1));
                    putColour (c);
                    x += run;
                    continue;
                }
                // literal pixels until a run of 3 starts, at most 64
                const size_t head = msg.size();
                msg.push_back (0);
                int lit = 0;
                while (x <= x1 && lit < 64 && (int) msg.size() < maxMessage)
                {
                    if (lit > 0 && x + 2 <= x1 && at (x + 1) == at (x) && at (x + 2) == at (x)) break;
                    putColour (at (x));
                    ++x; ++lit;
                }
                msg[head] = (uint8_t) (63 + lit);
            }
            msg.push_back (0xF7);
            if (! send (msg)) return;
        }
        std::copy (next + row, next + row + (size_t) W, shown.begin() + (long) row);
    }
}

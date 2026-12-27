#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr int macroSteps = 96;      // encoder steps across a macro's whole range
    struct Ev { int pos; uint8_t s, a, b; };
}

juce::AudioProcessorValueTreeState::ParameterLayout FM1Processor::makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "master", 1 }, "Master", 0.0f, 1.0f, 0.7f));
    for (int k = 1; k <= 4; ++k)
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "knob" + juce::String (k), 1 }, "Knob " + juce::String (k), 0.0f, 1.0f, 0.5f));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "sync", 1 }, "Sync to host", true));
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "channel", 1 }, "MIDI channel", 0, 16, 0,
                                                      juce::AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return v == 0 ? juce::String ("All") : juce::String (v); })));
    return l;
}

FM1Processor::FM1Processor()
    : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "FM1Native", makeLayout())
{
    masterParam = params.getRawParameterValue ("master");
    for (int k = 0; k < 4; ++k)
        macroParam[k] = params.getRawParameterValue ("knob" + juce::String (k + 1));
    syncParam = params.getRawParameterValue ("sync");
    channelParam = params.getRawParameterValue ("channel");
    controller = std::make_unique<Controller> (*this);
    side.store (beatstep->freeSide (this));
    beatstep->add (this);
    resetCcs();
    for (auto& ch : lastCcValue) for (auto& v : ch) v = -1;

    for (auto& s : screens)
        s.assign ((size_t) (fwScreenSize * fwScreenSize), 0);
    inL.assign (16384, 0.0f);
    inR.assign (16384, 0.0f);

    // start with the firmware used last, else the first one installed
    auto last = Paths::root().getChildFile ("last-firmware").loadFileAsString().trim();
    if (last.isEmpty() || library->findInstalled (last) == nullptr)
        last = library->getInstalled().isEmpty() ? juce::String() : library->getInstalled().getFirst().id;
    if (last.isNotEmpty())
        loadFirmware (last);

    startTimerHz (2);
}

FM1Processor::~FM1Processor()
{
    beatstep->remove (this);
    controller.reset();
    stopTimer();
    timerCallback();
}

bool FM1Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void FM1Processor::prepareToPlay (double sampleRate, int)
{
    juce::SpinLock::ScopedLockType sl (moduleLock);
    hostRate = sampleRate > 0 ? sampleRate : 48000.0;
    resetResampler();
}

void FM1Processor::resetResampler()
{
    ratio = (double) fwRate.load() / hostRate;
    inCount = 0;
    interpL.reset();
    interpR.reset();
}

void FM1Processor::setCc (int target, int cc)
{
    if (! juce::isPositiveAndBelow (target, numCcTargets)) return;
    for (auto& m : ccMap)
        if (cc >= 0 && m.load() == cc) m.store (-1);    // one knob per CC
    ccMap[(size_t) target].store (cc);
}

void FM1Processor::resetCcs (int layout)
{
    // the BeatStep's factory knob CCs, eight knobs per FM-1: knobs 1-4 to KNOB1-4, 5-7 to SELECT, ALGORITHM,
    // PRESETS, 8 to MASTER (layout A: knobs 1-8, layout B: knobs 9-16)
    const int a[numCcTargets] = { 77, 93, 73, 10, 74, 71, 76, 75 };
    const int b[numCcTargets] = { 17, 91, 79, 114, 18, 19, 16, 72 };
    for (int t = 0; t < numCcTargets; ++t)
        ccMap[(size_t) t].store (layout == 1 ? b[t] : a[t]);
}

// A mapped CC turns its knob instead of reaching the firmware. Hardware knobs send absolute values
// (0..127): the change is the number of steps, and pushing past either end keeps turning.
bool FM1Processor::handleCc (FwApi& api, uint8_t status, uint8_t cc, uint8_t value)
{
    if ((status & 0xF0) != 0xB0 || cc > 127) return false;
    if (auto t = learnTarget.load(); t >= 0)
    {
        setCc (t, cc);
        learnTarget.store (-1);
        return true;
    }
    int target = -1;
    for (int t = 0; t < numCcTargets; ++t)
        if (ccMap[(size_t) t].load() == cc) { target = t; break; }
    if (target < 0) return false;

    auto& last = lastCcValue[status & 0x0F][cc];
    if (target == ccMaster)
    {
        masterParam->store (value / 127.0f);
        if (auto* p = params.getParameter ("master")) p->setValueNotifyingHost (value / 127.0f);
        last = value;
        return true;
    }
    int steps = last < 0 ? 0 : (int) value - last;
    if (steps == 0 && last >= 0 && value == 127) steps = 1;
    if (steps == 0 && last >= 0 && value == 0) steps = -1;
    last = value;
    if (steps != 0)
    {
        api.enc (target, steps);
        encTurns[(size_t) target] += steps;
    }
    return true;
}

// a BeatStep Pro knob (absolute 0..127): MASTER follows it, an encoder turns by how far it moved,
// and keeps turning at either end of its travel
void FM1Processor::applyKnob (FwApi& api, int target, int value)
{
    if (! juce::isPositiveAndBelow (target, numCcTargets)) return;
    if (target == ccMaster)
    {
        masterParam->store (value / 127.0f);
        if (auto* p = params.getParameter ("master")) p->setValueNotifyingHost (value / 127.0f);
        return;
    }
    auto& last = lastKnobValue[target];
    int steps = last < 0 ? 0 : value - last;
    if (steps == 0 && last >= 0 && value == 127) steps = 1;
    if (steps == 0 && last >= 0 && value == 0) steps = -1;
    last = value;
    if (steps != 0)
    {
        api.enc (target, steps);
        encTurns[(size_t) target] += steps;
    }
}

void FM1Processor::companionMidi (uint8_t s, uint8_t a, uint8_t b)
{
    const auto scope = companionFifo.write (1);
    if (scope.blockSize1 > 0) companionQueue[(size_t) scope.startIndex1] = { s, a, b };
    else if (scope.blockSize2 > 0) companionQueue[(size_t) scope.startIndex2] = { s, a, b };
}

void FM1Processor::companionKnob (int target, uint8_t value)
{
    companionMidi (0, (uint8_t) target, value);
}

void FM1Processor::companionTurn (int target, int delta)
{
    companionMidi (1, (uint8_t) target, (uint8_t) juce::jlimit (0, 127, delta + 64));
}

void FM1Processor::turnEncoder (int role, int steps)
{
    if (role < 0 || role >= FWE_N || steps == 0) return;
    encTurns[(size_t) role] += steps;
    const juce::SpinLock::ScopedLockType sl (encoderWriteLock);
    const auto scope = fifo.write (1);
    if (scope.blockSize1 > 0) cmds[(size_t) scope.startIndex1] = { role, steps };
    else if (scope.blockSize2 > 0) cmds[(size_t) scope.startIndex2] = { role, steps };
}

//==============================================================================
void FM1Processor::renderOut (float* l, float* r, int n)
{
    auto& api = module->api;
    if (std::abs (ratio - 1.0) < 1.0e-9)
    {
        for (int done = 0; done < n;)
        {
            auto c = juce::jmin (1024, n - done);
            api.render ((uint32_t) c, l + done, r + done);
            done += c;
        }
        return;
    }

    const int need = (int) std::ceil (n * ratio) + 4;
    while (inCount < need)
    {
        int chunk = juce::jlimit (1, 1024, juce::jmax (need - inCount, 64));
        chunk = juce::jmin (chunk, (int) inL.size() - inCount);
        if (chunk <= 0) break;
        api.render ((uint32_t) chunk, inL.data() + inCount, inR.data() + inCount);
        inCount += chunk;
    }
    const int used = juce::jmin (inCount, interpL.process (ratio, inL.data(), l, n));
    interpR.process (ratio, inR.data(), r, n);
    inCount -= used;
    if (inCount > 0)
    {
        std::memmove (inL.data(), inL.data() + used, sizeof (float) * (size_t) inCount);
        std::memmove (inR.data(), inR.data() + used, sizeof (float) * (size_t) inCount);
    }
}

void FM1Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto t0 = juce::Time::getHighResolutionTicks();
    const int n = buffer.getNumSamples();
    buffer.clear();

    bool playing = false;
    double bpm = 120.0, ppq = 0.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto p = pos->getPpqPosition()) ppq = *p;
        }
    hostBpm.store (bpm);
    hostPlaying.store (playing);

    // the host's MIDI, on this instance's channel only (when one is set)
    const int channel = juce::roundToInt (channelParam->load());
    if (channel > 0)
    {
        juce::MidiBuffer kept;
        for (const auto m : midi)
        {
            auto msg = m.getMessage();
            if (msg.getChannel() == 0 || msg.getChannel() == channel)
                kept.addEvent (msg, m.samplePosition);
        }
        midi.swapWith (kept);
    }

    // the BeatStep Pro: its notes join the host's MIDI, its knobs and clock are applied below
    std::array<std::array<uint8_t, 3>, 256> bsp;
    int nb = 0;
    {
        const auto scope = companionFifo.read (juce::jmin (companionFifo.getNumReady(), (int) bsp.size()));
        for (int i = 0; i < scope.blockSize1; ++i) bsp[(size_t) nb++] = companionQueue[(size_t) (scope.startIndex1 + i)];
        for (int i = 0; i < scope.blockSize2; ++i) bsp[(size_t) nb++] = companionQueue[(size_t) (scope.startIndex2 + i)];
    }
    for (int i = 0; i < nb; ++i)
        if (auto& e = bsp[(size_t) i]; e[0] >= 0x80 && e[0] < 0xF0)
            midi.addEvent (juce::MidiMessage (e[0], e[1], e[2]), 0);

    // keys held by MIDI, for the panel's glow
    uint32_t held = midiKeys.load();
    for (const auto m : midi)
    {
        auto msg = m.getMessage();
        auto k = msg.getNoteNumber() - fwFirstNote;
        if (msg.isNoteOn() && k >= 0 && k < fwNumKeys) held |= 1u << k;
        else if (msg.isNoteOff() && k >= 0 && k < fwNumKeys) held &= ~(1u << k);
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) held = 0;
        if (msg.isNoteOn()) midiActivity.fetch_add (1);
        if (m.numBytes >= 1 && m.numBytes <= 3 && m.data[0] < 0xF0)
        {
            lastMidi.store ((uint32_t) m.data[0] << 16 | (uint32_t) (m.numBytes > 1 ? m.data[1] : 0) << 8 | (uint32_t) (m.numBytes > 2 ? m.data[2] : 0));
            midiActivity.fetch_add (1);
        }
    }
    midiKeys.store (held);

    juce::SpinLock::ScopedTryLockType lock (moduleLock);
    if (! lock.isLocked() || module == nullptr)
        return;
    auto& api = module->api;

    // the editor's buttons, keys and knobs
    if (auto b = uiButtons.load() | controller->buttons.load(); b != sentButtons) { api.buttons (b); sentButtons = b; }
    if (auto k = uiKeys.load() | controller->keys.load() | bspKeys.load(); k != sentKeys) { api.keys (k); sentKeys = k; }
    {
        const auto scope = fifo.read (fifo.getNumReady());
        for (int i = 0; i < scope.blockSize1; ++i) { auto c = cmds[(size_t) (scope.startIndex1 + i)]; api.enc (c.role, c.steps); }
        for (int i = 0; i < scope.blockSize2; ++i) { auto c = cmds[(size_t) (scope.startIndex2 + i)]; api.enc (c.role, c.steps); }
    }
    if (auto v = masterParam->load(); v != lastMaster)
    {
        api.master ((uint32_t) juce::roundToInt (v * 1023.0f));
        lastMaster = v;
    }
    for (int k = 0; k < 4; ++k)
    {
        auto v = macroParam[k]->load();
        if (lastMacro[k] >= 0.0f)
        {
            auto steps = juce::roundToInt (v * macroSteps) - juce::roundToInt (lastMacro[k] * macroSteps);
            if (steps != 0) { api.enc (FWE_K1 + k, steps); encTurns[(size_t) (FWE_K1 + k)] += steps; }
        }
        lastMacro[k] = v;
    }

    // what the firmware hears during this block: the host's MIDI, and MIDI clock from its transport
    std::array<Ev, 512> evs;
    int ne = 0;
    auto add = [&] (int pos, uint8_t s, uint8_t a, uint8_t b) { if (ne < (int) evs.size()) evs[(size_t) ne++] = { juce::jlimit (0, n, pos), s, a, b }; };
    for (const auto m : midi)
    {
        if (m.numBytes < 1 || m.numBytes > 3 || m.data[0] == 0xF0) continue;
        add (m.samplePosition, m.data[0], m.numBytes > 1 ? m.data[1] : 0, m.numBytes > 2 ? m.data[2] : 0);
    }
    {
        uint8_t s, a, b;
        // a controller's notes too keep to this instance's channel, when one is set
        while (controller->popMidi (s, a, b))
            if (channel == 0 || s >= 0xF0 || (s & 0x0F) + 1 == channel)
                add (0, s, a, b);
    }
    const bool sync = syncParam->load() > 0.5f;
    const bool hostClock = sync && playing && bpm > 0.0;
    for (int i = 0; i < nb; ++i)
    {
        auto& e = bsp[(size_t) i];
        if (e[0] == 0 || e[0] == 1) add (0, e[0], e[1], e[2]);      // a knob (absolute, relative)
        else if (e[0] >= 0xF8 && ! hostClock) add (0, e[0], 0, 0);   // its clock, when the host's isn't running
    }
    if (sync && playing && bpm > 0.0)
    {
        if (! wasPlaying) add (0, 0xFA, 0, 0);
        const double perSample = bpm / 60.0 * 24.0 / hostRate;
        const double start = ppq * 24.0;
        for (double t = std::ceil (start); t < start + n * perSample; t += 1.0)
            add ((int) ((t - start) / perSample), 0xF8, 0, 0);
    }
    else if (sync && ! playing && wasPlaying)
    {
        add (0, 0xFC, 0, 0);
    }
    wasPlaying = playing;
    std::stable_sort (evs.begin(), evs.begin() + ne, [] (const Ev& x, const Ev& y) { return x.pos < y.pos; });

    float* l = buffer.getWritePointer (0);
    float monoR[4096];
    const bool stereo = buffer.getNumChannels() > 1;
    float* r = stereo ? buffer.getWritePointer (1) : monoR;

    auto renderSpan = [&] (int from, int to)
    {
        for (int s = from; s < to;)
        {
            auto c = stereo ? to - s : juce::jmin (to - s, 4096);
            renderOut (l + s, stereo ? r + s : monoR, c);
            if (! stereo)
                for (int i = 0; i < c; ++i) l[s + i] = 0.5f * (l[s + i] + monoR[i]);
            s += c;
        }
    };
    int cur = 0;
    for (int i = 0; i < ne; ++i)
    {
        if (evs[(size_t) i].pos > cur) { renderSpan (cur, evs[(size_t) i].pos); cur = evs[(size_t) i].pos; }
        auto& ev = evs[(size_t) i];
        if (ev.s == 0) { applyKnob (api, ev.a, ev.b); continue; }
        if (ev.s == 1)
        {
            const int t = ev.a, d = (int) ev.b - 64;
            if (t == ccMaster)
            {
                const float v = juce::jlimit (0.0f, 1.0f, masterParam->load() + d / 127.0f);
                masterParam->store (v);
                if (auto* p = params.getParameter ("master")) p->setValueNotifyingHost (v);
            }
            else if (juce::isPositiveAndBelow (t, (int) FWE_N)) { api.enc (t, d); encTurns[(size_t) t] += d; }
            continue;
        }
        if (! handleCc (api, ev.s, ev.a, ev.b))
            api.midi (ev.s, ev.a, ev.b);
    }
    if (cur < n) renderSpan (cur, n);
    midi.clear();

    // to the editor
    float pk = buffer.getMagnitude (0, n);
    if (pk > peak.load()) peak.store (pk);
    samplesToScreen += n;
    if (samplesToScreen >= hostRate / 60.0)
    {
        samplesToScreen = 0;
        const int back = 1 - screenFront.load();
        std::memcpy (screens[(size_t) back].data(), api.screen(), sizeof (uint16_t) * (size_t) (fwScreenSize * fwScreenSize));
        screenFront.store (back);
        screenSerial.fetch_add (1);
        lit.store (api.lit());
        if (api.emuError != nullptr) emuHalted.store (api.emuError()[0] != 0);
    }
    samplesSinceSaveCheck += n;
    if (samplesSinceSaveCheck >= hostRate)
    {
        samplesSinceSaveCheck = 0;
        if (auto w = api.saveWrites(); w != lastSaveWrites)
        {
            const juce::ScopedTryLock sl (saveLock);
            if (sl.isLocked() && saveImage.getSize() == api.saveSize() && saveImage.getSize() > 0)
            {
                api.saveGet (static_cast<uint8_t*> (saveImage.getData()));
                lastSaveWrites = w;
                saveDirty.store (true);
            }
        }
    }

    const double secs = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
    cpu.store ((float) (0.9 * cpu.load() + 0.1 * secs / (n / hostRate)));
}

//==============================================================================
bool FM1Processor::copyScreen (uint16_t* dst, uint32_t& serial) const
{
    auto s = screenSerial.load();
    if (s == serial) return false;
    std::memcpy (dst, screens[(size_t) screenFront.load()].data(), sizeof (uint16_t) * (size_t) (fwScreenSize * fwScreenSize));
    serial = s;
    return true;
}

juce::String FM1Processor::getFirmwareId() const
{
    const juce::ScopedLock sl (idLock);
    return firmwareId;
}

bool FM1Processor::loadFirmware (const juce::String& id, const juce::MemoryBlock* save)
{
    timerCallback();    // the outgoing firmware's saves to disk first

    auto* inst = library->findInstalled (id);
    if (inst == nullptr)
    {
        loadError = library->displayName (id) + " isn't installed on this computer. Get it from the Firmware Hub.";
        const juce::ScopedLock sl (idLock);
        firmwareId = id;
        return false;
    }
    juce::String err;
    auto m = FirmwareModule::load (inst->library, id, err);
    if (m == nullptr)
    {
        loadError = inst->name + ": " + err;
        return false;
    }

    // its saves: from the Live set when there are some, else this computer's copy
    juce::MemoryBlock img;
    const auto size = (size_t) m->api.saveSize();
    bool foreign = false;    // saves made by another build of it: it was updated since
    if (size > 0)
    {
        if (save != nullptr && save->getSize() == size)
            img = *save;
        else if (auto f = saveFile (id, m->emulated); f.getSize() == (juce::int64) size)
        {
            f.loadFileAsData (img);
            // which build made them (saves from before this was kept count as another build's on the
            // emulator, whose saves hold the firmware's code too)
            const auto made = f.getSiblingFile (f.getFileName() + ".build").loadFileAsString().trim();
            foreign = m->emulated ? made != m->build : made.isNotEmpty() && made != m->build;
            if (foreign) f.copyFileTo (f.getSiblingFile (f.getFileName() + ".before-update"));
        }
    }
    const bool haveSave = size > 0 && img.getSize() == size;
    if (haveSave && foreign && m->api.savePutForeign != nullptr)
        m->api.savePutForeign (static_cast<const uint8_t*> (img.getData()));    // keeps its settings, not the old build's code
    else if (haveSave && ! foreign)
        m->api.savePut (static_cast<const uint8_t*> (img.getData()));
    else
    {
        m->api.savePut (nullptr);    // another build's layout: start fresh (the old saves stay beside, .before-update)
        img.reset();
    }
    m->api.master ((uint32_t) juce::roundToInt (masterParam->load() * 1023.0f));
    m->api.boot();
    if (m->emulated && m->api.emuError != nullptr && m->api.emuError()[0] != 0)
    {
        loadError = inst->name + ": " + juce::String::fromUTF8 (m->api.emuError());
        return false;
    }
    const bool emulated = m->emulated;

    {
        const juce::ScopedLock sl (saveLock);
        saveImage.setSize (size, true);
        if (img.getSize() == size && size > 0) saveImage = img;
        lastSaveWrites = m->api.saveWrites();
        saveDirty.store (false);
    }

    std::unique_ptr<FirmwareModule> old;
    {
        juce::SpinLock::ScopedLockType sl (moduleLock);
        old = std::move (module);
        module = std::move (m);
        fwRate.store (module->rate);
        resetResampler();
        sentButtons = sentKeys = 0xFFFFFFFFu;
        lastMaster = -1.0f;
        for (auto& v : lastMacro) v = -1.0f;
        for (auto& e : encTurns) e.store (0);
        for (auto& s : screens) std::fill (s.begin(), s.end(), (uint16_t) 0);
        screenSerial.fetch_add (1);
        lit.store (0);
        emulatedNow.store (emulated);
        emuHalted.store (false);
    }
    old.reset();

    {
        const juce::ScopedLock sl (idLock);
        firmwareId = id;
        firmwareBuild = module->build;
    }
    loadError = {};
    Paths::root().getChildFile ("last-firmware").replaceWithText (id);
    return true;
}

void FM1Processor::timerCallback()
{
    if (! saveDirty.exchange (false)) return;
    juce::MemoryBlock copy;
    {
        const juce::ScopedLock sl (saveLock);
        copy = saveImage;
    }
    auto id = getFirmwareId();
    juce::String build;
    {
        const juce::ScopedLock sl (idLock);
        build = firmwareBuild;
    }
    if (id.isNotEmpty() && copy.getSize() > 0)
    {
        auto f = saveFile (id, emulatedNow.load());
        f.replaceWithData (copy.getData(), copy.getSize());
        f.getSiblingFile (f.getFileName() + ".build").replaceWithText (build);
    }
}

juce::File FM1Processor::saveFile (const juce::String& id, bool emulated) const
{
    return Paths::saves().getChildFile (id + (emulated ? ".flash.bin" : ".bin"));
}

//==============================================================================
void FM1Processor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = params.copyState();
    state.setProperty ("firmware", getFirmwareId(), nullptr);
    state.setProperty ("uiScale", uiScaleStep.load(), nullptr);
    state.setProperty ("side", side.load(), nullptr);
    state.setProperty ("skin", skin.load(), nullptr);
    juce::StringArray ccs;
    for (auto& m : ccMap) ccs.add (juce::String (m.load()));
    state.setProperty ("ccMap", ccs.joinIntoString (","), nullptr);
    state.setProperty ("controllerId", controller->getIdentifier(), nullptr);
    state.setProperty ("controllerName", controller->getName(), nullptr);
    {
        const juce::ScopedLock sl (saveLock);
        if (saveImage.getSize() > 0)
        {
            // compressed: an emulated FM-1's flash is 1 MB, mostly blank
            juce::MemoryOutputStream z;
            {
                juce::GZIPCompressorOutputStream gz (z, 6);
                gz.write (saveImage.getData(), saveImage.getSize());
            }
            state.setProperty ("savez", z.getMemoryBlock().toBase64Encoding(), nullptr);
        }
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void FM1Processor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.isValid()) return;
    auto id = state.getProperty ("firmware").toString();
    juce::MemoryBlock save;
    save.fromBase64Encoding (state.getProperty ("save").toString());
    if (state.hasProperty ("savez"))
    {
        juce::MemoryBlock z;
        z.fromBase64Encoding (state.getProperty ("savez").toString());
        juce::MemoryInputStream zin (z, false);
        juce::GZIPDecompressorInputStream gz (zin);
        save.reset();
        juce::MemoryOutputStream out (save, false);
        out.writeFromInputStream (gz, -1);
    }
    state.removeProperty ("savez", nullptr);
    uiScaleStep.store ((int) state.getProperty ("uiScale", 0));
    if (state.hasProperty ("side")) setSide ((int) state.getProperty ("side"));
    state.removeProperty ("side", nullptr);
    if (state.hasProperty ("skin")) setSkin ((int) state.getProperty ("skin"));
    state.removeProperty ("skin", nullptr);
    if (state.hasProperty ("ccMap"))
    {
        auto ccs = juce::StringArray::fromTokens (state.getProperty ("ccMap").toString(), ",", "");
        for (int t = 0; t < numCcTargets && t < ccs.size(); ++t)
            ccMap[(size_t) t].store (ccs[t].getIntValue());
    }
    state.removeProperty ("ccMap", nullptr);
    {
        auto cid = state.getProperty ("controllerId").toString(), cname = state.getProperty ("controllerName").toString();
        state.removeProperty ("controllerId", nullptr);
        state.removeProperty ("controllerName", nullptr);
        if (cid != controller->getIdentifier() || cname != controller->getName())
        {
            if (juce::MessageManager::existsAndIsCurrentThread())
                controller->open (cid, cname);
            else
                juce::MessageManager::callAsync ([self = juce::WeakReference<FM1Processor> (this), cid, cname]
                {
                    if (auto* p = self.get()) p->controller->open (cid, cname);
                });
        }
    }
    state.removeProperty ("firmware", nullptr);
    state.removeProperty ("save", nullptr);
    state.removeProperty ("uiScale", nullptr);
    params.replaceState (state);
    if (id.isNotEmpty())
        loadFirmware (id, save.getSize() > 0 ? &save : nullptr);
}

juce::AudioProcessorEditor* FM1Processor::createEditor() { return new FM1Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FM1Processor(); }

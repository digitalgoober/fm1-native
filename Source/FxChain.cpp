#include "FxChain.h"

namespace
{
    constexpr int chunk = 2048;
    float quantise (float x, int bits)
    {
        const float q = (float) (1 << (bits - 1));
        return std::round (juce::jlimit (-1.0f, 1.0f, x) * q) / q;
    }
    // what each DAC model does: sample-and-hold rate (0 = the device's), bits, how it quantises,
    // the filter after it, tape saturation, wobble (ms of wow and flutter), hiss and the head bump
    enum Quant { qNone, qLinear, qFloat, qMuLaw };
    struct DacModel { double hold; int bits; Quant q; float lp, lpQ, drive, wow, flutter, hiss, bumpDb, bumpHz; };
    const DacModel models[FxChain::numDacs] = {
        { 0,     0,  qNone,   0,     0.7f, 0,    0,     0,     0,       0,    0   },   // clean
        { 0,     0,  qNone,   18000, 0.6f, 1.4f, 0.12f, 0.03f, 0.0003f, 2.5f, 90  },   // studio tape, 15 ips
        { 0,     0,  qNone,   9500,  0.6f, 2.2f, 0.55f, 0.10f, 0.0025f, 1.5f, 70  },   // cassette
        { 26040, 12, qLinear, 12500, 0.7f, 0,    0,     0,     0,       0,    0   },   // 12-bit, 26 kHz drum sampler
        { 40000, 12, qLinear, 16000, 0.7f, 0,    0,     0,     0,       0,    0   },   // 12-bit, 40 kHz sampler
        { 49096, 10, qFloat,  19000, 0.7f, 0,    0,     0,     0,       0,    0   },   // 80s FM synth's floating DAC
        { 30000, 8,  qMuLaw,  11000, 0.7f, 0,    0,     0,     0,       0,    0   },   // early 8-bit companded sampler
        { 28867, 8,  qLinear, 5000,  0.5f, 0,    0,     0,     0,       0,    0   },   // 8-bit home computer, 28.9 kHz
        { 16384, 4,  qLinear, 7000,  0.6f, 0,    0,     0,     0,       0,    0   },   // 4-bit handheld console
    };
    const double beats[FxChain::numDivisions] = { 0.25, 0.5, 0.75, 1.0, 2.0 / 3.0, 1.5, 2.0 };
}

const char* FxChain::dacName (int i)
{
    static const char* n[] = { "CLEAN", "STUDIO TAPE", "CASSETTE", "12-BIT 26K", "12-BIT 40K", "FM CHIP DAC", "8-BIT COMPANDED", "8-BIT 28K", "4-BIT HANDHELD" };
    return n[juce::jlimit (0, numDacs - 1, i)];
}

const char* FxChain::dacInfo (int i)
{
    static const char* n[] = { "the FM-1 as it is",
                               "15 ips reel: warm saturation, head bump, a little wow",
                               "cassette deck: softer top, wobble and hiss",
                               "late-80s drum sampler: gritty, aliased top end",
                               "classic 12-bit sampler: punchy, a little gritty",
                               "80s FM synth: floating-point 10-bit DAC at 49 kHz",
                               "early digital sampler: 8-bit mu-law, crunchy",
                               "8-bit home computer: dark and grainy",
                               "4-bit handheld game console: very lo-fi" };
    return n[juce::jlimit (0, numDacs - 1, i)];
}

const char* FxChain::modName (int i)   { static const char* n[] = { "OFF", "CHORUS", "FLANGER", "PHASER", "DRIVE", "BITCRUSH" }; return n[juce::jlimit (0, numMods - 1, i)]; }
const char* FxChain::delayName (int i) { static const char* n[] = { "OFF", "STEREO", "PING PONG", "TAPE ECHO" }; return n[juce::jlimit (0, numDelays - 1, i)]; }
const char* FxChain::verbName (int i)  { static const char* n[] = { "OFF", "ROOM", "HALL", "PLATE", "HUGE" }; return n[juce::jlimit (0, numVerbs - 1, i)]; }
const char* FxChain::divisionName (int i) { static const char* n[] = { "1/16", "1/8", "1/8 D", "1/4", "1/4 T", "1/4 D", "1/2" }; return n[juce::jlimit (0, numDivisions - 1, i)]; }

void FxChain::prepare (double rate, int)
{
    sr = rate;
    juce::dsp::ProcessSpec spec { rate, (juce::uint32) chunk, 2 };
    chorus.prepare (spec);
    phaser.prepare (spec);
    for (int c = 0; c < 2; ++c)
    {
        dry[c].assign (chunk, 0.0f);
        wobble[c].assign (8192, 0.0f);
        line[c].assign ((size_t) (rate * 2.5) + 8, 0.0f);
        tapeLp[c].setCoefficients (juce::IIRCoefficients::makeLowPass (rate, 3200.0));
        tapeHp[c].setCoefficients (juce::IIRCoefficients::makeHighPass (rate, 150.0));
    }
    wobbleW = lineW = 0;
    reverb.setSampleRate (rate);
    reverb.reset();
    lastDac = lastVerb = -1;
    smoothedTime = -1;
}

void FxChain::process (float* l, float* r, int n)
{
    for (int off = 0; off < n; off += chunk)
    {
        const int m = juce::jmin (chunk, n - off);
        processDac (l + off, r + off, m, dac.load());
        processMod (l + off, r + off, m, mod.load());
        processDelay (l + off, r + off, m, delay.load());
        processVerb (l + off, r + off, m, verb.load());
    }
}

void FxChain::processDac (float* l, float* r, int n, int which)
{
    which = juce::jlimit (0, numDacs - 1, which);
    if (which == dacClean) { lastDac = which; return; }
    const auto& d = models[which];
    if (which != lastDac)
    {
        for (int c = 0; c < 2; ++c)
        {
            post[c][0].setCoefficients (juce::IIRCoefficients::makeLowPass (sr, juce::jmin ((double) d.lp, sr * 0.45), d.lpQ));
            post[c][1].setCoefficients (juce::IIRCoefficients::makeLowPass (sr, juce::jmin ((double) d.lp * 1.3, sr * 0.45), 0.55));
            post[c][0].reset(); post[c][1].reset();
            if (d.bumpDb > 0) bump[c].setCoefficients (juce::IIRCoefficients::makePeakFilter (sr, d.bumpHz, 0.9, juce::Decibels::decibelsToGain (d.bumpDb)));
            bump[c].reset();
        }
        lastDac = which;
    }
    float* ch[2] = { l, r };
    const bool holds = d.hold > 0 && d.hold < sr;
    const double step = holds ? d.hold / sr : 1.0;
    const bool tape = d.drive > 0;
    const int wsize = (int) wobble[0].size();
    for (int i = 0; i < n; ++i)
    {
        // tape: modulated delay (wow and flutter), then saturation
        if (tape)
        {
            wowPh += 0.55 / sr; flutPh += 7.3 / sr;
            if (wowPh > 1) wowPh -= 1;
            if (flutPh > 1) flutPh -= 1;
            const float ms = 3.0f + d.wow * (float) std::sin (juce::MathConstants<double>::twoPi * wowPh)
                                  + d.flutter * (float) std::sin (juce::MathConstants<double>::twoPi * flutPh);
            const float dly = ms * 0.001f * (float) sr;
            for (int c = 0; c < 2; ++c)
            {
                wobble[c][(size_t) wobbleW] = ch[c][i];
                float pos = (float) wobbleW - dly;
                while (pos < 0) pos += (float) wsize;
                const int i0 = (int) pos, i1 = (i0 + 1) % wsize;
                const float fr = pos - (float) i0;
                float x = wobble[c][(size_t) i0] * (1 - fr) + wobble[c][(size_t) i1] * fr;
                x = std::tanh (x * d.drive) / d.drive * 1.15f;
                x += (rng.nextFloat() * 2 - 1) * d.hiss;
                ch[c][i] = x;
            }
            wobbleW = (wobbleW + 1) % wsize;
        }
        // a converter at its own rate and bits: hold the sample until its next tick
        if (d.q != qNone)
        {
            holdPhase += step;
            const bool tick = ! holds || holdPhase >= 1.0;
            if (holdPhase >= 1.0) holdPhase -= 1.0;
            for (int c = 0; c < 2; ++c)
            {
                if (tick)
                {
                    float x = juce::jlimit (-1.0f, 1.0f, ch[c][i]);
                    if (d.q == qLinear) x = quantise (x, d.bits);
                    else if (d.q == qFloat)
                    {
                        // mantissa of d.bits, exponent of 3 bits: fine detail stays in quiet passages
                        int e = 0; float a = std::abs (x);
                        while (a < 0.5f && e < 7) { a *= 2; ++e; }
                        const float sc = (float) (1 << e);
                        x = quantise (x * sc, d.bits) / sc;
                    }
                    else
                    {
                        constexpr float mu = 255.0f;
                        float y = std::copysign (std::log1p (mu * std::abs (x)) / std::log1p (mu), x);
                        y = quantise (y, d.bits);
                        x = std::copysign ((std::pow (1 + mu, std::abs (y)) - 1) / mu, y);
                    }
                    held[c] = x;
                }
                ch[c][i] = held[c];
            }
        }
    }
    for (int c = 0; c < 2; ++c)
    {
        post[c][0].processSamples (ch[c], n);
        if (d.q != qNone) post[c][1].processSamples (ch[c], n);
        if (d.bumpDb > 0) bump[c].processSamples (ch[c], n);
    }
}

void FxChain::processMod (float* l, float* r, int n, int which)
{
    const float rate = modRate.load(), depth = modDepth.load(), mix = modMix.load();
    float* ch[2] = { l, r };
    juce::dsp::AudioBlock<float> blk (ch, 2, (size_t) n);
    juce::dsp::ProcessContextReplacing<float> ctx (blk);
    switch (which)
    {
        case modChorus:
            chorus.setRate (0.1f + rate * 3.0f); chorus.setDepth (0.15f + depth * 0.6f);
            chorus.setCentreDelay (8.0f); chorus.setFeedback (0.0f); chorus.setMix (mix);
            chorus.process (ctx);
            break;
        case modFlanger:
            chorus.setRate (0.03f + rate * 1.2f); chorus.setDepth (0.2f + depth * 0.8f);
            chorus.setCentreDelay (1.8f); chorus.setFeedback (0.65f); chorus.setMix (mix);
            chorus.process (ctx);
            break;
        case modPhaser:
            phaser.setRate (0.05f + rate * 2.5f); phaser.setDepth (0.3f + depth * 0.7f);
            phaser.setCentreFrequency (900.0f); phaser.setFeedback (0.55f); phaser.setMix (mix);
            phaser.process (ctx);
            break;
        case modDrive:
        {
            const float g = 1.0f + depth * 20.0f, makeup = 1.0f / std::tanh (g * 0.5f) * 0.5f;
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float x = ch[c][i];
                    ch[c][i] = x * (1 - mix) + std::tanh (x * g) * makeup * mix;
                }
            break;
        }
        case modCrush:
        {
            const int bits = juce::jlimit (3, 16, 16 - (int) std::round (depth * 12.0f));
            const double step = juce::jlimit (0.02, 1.0, (1500.0 + (1.0 - rate) * 30000.0) / sr);
            for (int i = 0; i < n; ++i)
            {
                crushPhase += step;
                const bool tick = crushPhase >= 1.0;
                if (tick) crushPhase -= 1.0;
                for (int c = 0; c < 2; ++c)
                {
                    if (tick) crushHold[c] = quantise (ch[c][i], bits);
                    ch[c][i] = ch[c][i] * (1 - mix) + crushHold[c] * mix;
                }
            }
            break;
        }
        default: break;
    }
}

void FxChain::processDelay (float* l, float* r, int n, int which)
{
    const int size = (int) line[0].size();
    if (which == delayOff || size < 16)
    {
        smoothedTime = -1;
        return;
    }
    const double b = juce::jlimit (30.0, 300.0, bpm.load());
    const float target = (float) juce::jlimit (0.01 * sr, 2.4 * sr, 60.0 / b * beats[juce::jlimit (0, numDivisions - 1, delayDiv.load())] * sr);
    if (smoothedTime < 0) smoothedTime = target;
    const float fb = juce::jlimit (0.0f, 0.95f, delayFeedback.load()), mix = delayMix.load();
    auto read = [&] (int c, float dly)
    {
        float pos = (float) lineW - dly;
        while (pos < 0) pos += (float) size;
        const int i0 = (int) pos % size, i1 = (i0 + 1) % size;
        const float fr = pos - std::floor (pos);
        return line[c][(size_t) i0] * (1 - fr) + line[c][(size_t) i1] * fr;
    };
    for (int i = 0; i < n; ++i)
    {
        smoothedTime += (target - smoothedTime) * 0.0005f;
        float t = smoothedTime;
        if (which == delayTape)
        {
            echoPh += 0.4 / sr;
            if (echoPh > 1) echoPh -= 1;
            t *= 1.0f + 0.004f * (float) std::sin (juce::MathConstants<double>::twoPi * echoPh);
        }
        float dl = read (0, t), dr = read (1, t);
        float wl, wr;
        if (which == delayPingPong)
        {
            wl = (l[i] + r[i]) * 0.5f + dr * fb;
            wr = dl * fb;
        }
        else
        {
            wl = l[i] + dl * fb;
            wr = r[i] + dr * fb;
        }
        if (which == delayTape)
        {
            wl = std::tanh (tapeHp[0].processSingleSampleRaw (tapeLp[0].processSingleSampleRaw (wl)));
            wr = std::tanh (tapeHp[1].processSingleSampleRaw (tapeLp[1].processSingleSampleRaw (wr)));
        }
        line[0][(size_t) lineW] = wl;
        line[1][(size_t) lineW] = wr;
        lineW = (lineW + 1) % size;
        l[i] += dl * mix;
        r[i] += dr * mix;
    }
}

void FxChain::processVerb (float* l, float* r, int n, int which)
{
    if (which == verbOff) { lastVerb = which; return; }
    const float size = verbSize.load(), mix = verbMix.load();
    if (which != lastVerb || size != lastSize)
    {
        juce::Reverb::Parameters p;
        switch (which)
        {
            case verbRoom:  p.roomSize = 0.30f + size * 0.30f; p.damping = 0.65f; p.width = 0.7f; break;
            case verbHall:  p.roomSize = 0.70f + size * 0.25f; p.damping = 0.40f; p.width = 1.0f; break;
            case verbPlate: p.roomSize = 0.55f + size * 0.30f; p.damping = 0.12f; p.width = 1.0f; break;
            default:        p.roomSize = 0.92f + size * 0.079f; p.damping = 0.25f; p.width = 1.0f; break;
        }
        p.wetLevel = 1.0f; p.dryLevel = 0.0f;
        reverb.setParameters (p);
        if (which != lastVerb) reverb.reset();
        lastVerb = which; lastSize = size;
    }
    // the reverb fully wet into a copy, then mixed in: the dry signal stays at full level
    for (int i = 0; i < n; ++i) { dry[0][(size_t) i] = l[i]; dry[1][(size_t) i] = r[i]; }
    reverb.processStereo (dry[0].data(), dry[1].data(), n);
    const float g = mix * 0.35f;
    for (int i = 0; i < n; ++i) { l[i] += dry[0][(size_t) i] * g; r[i] += dry[1][(size_t) i] * g; }
}

juce::String FxChain::toString() const
{
    juce::StringArray s;
    s.add ("dac=" + juce::String (dac.load()));
    s.add ("mod=" + juce::String (mod.load()));
    s.add ("modRate=" + juce::String (modRate.load()));
    s.add ("modDepth=" + juce::String (modDepth.load()));
    s.add ("modMix=" + juce::String (modMix.load()));
    s.add ("delay=" + juce::String (delay.load()));
    s.add ("delayDiv=" + juce::String (delayDiv.load()));
    s.add ("delayFeedback=" + juce::String (delayFeedback.load()));
    s.add ("delayMix=" + juce::String (delayMix.load()));
    s.add ("verb=" + juce::String (verb.load()));
    s.add ("verbSize=" + juce::String (verbSize.load()));
    s.add ("verbMix=" + juce::String (verbMix.load()));
    return s.joinIntoString (";");
}

void FxChain::fromString (const juce::String& str)
{
    for (auto& kv : juce::StringArray::fromTokens (str, ";", ""))
    {
        auto k = kv.upToFirstOccurrenceOf ("=", false, false), v = kv.fromFirstOccurrenceOf ("=", false, false);
        if (k == "dac") dac = juce::jlimit (0, numDacs - 1, v.getIntValue());
        else if (k == "mod") mod = juce::jlimit (0, numMods - 1, v.getIntValue());
        else if (k == "modRate") modRate = juce::jlimit (0.0f, 1.0f, v.getFloatValue());
        else if (k == "modDepth") modDepth = juce::jlimit (0.0f, 1.0f, v.getFloatValue());
        else if (k == "modMix") modMix = juce::jlimit (0.0f, 1.0f, v.getFloatValue());
        else if (k == "delay") delay = juce::jlimit (0, numDelays - 1, v.getIntValue());
        else if (k == "delayDiv") delayDiv = juce::jlimit (0, numDivisions - 1, v.getIntValue());
        else if (k == "delayFeedback") delayFeedback = juce::jlimit (0.0f, 0.95f, v.getFloatValue());
        else if (k == "delayMix") delayMix = juce::jlimit (0.0f, 1.0f, v.getFloatValue());
        else if (k == "verb") verb = juce::jlimit (0, numVerbs - 1, v.getIntValue());
        else if (k == "verbSize") verbSize = juce::jlimit (0.0f, 1.0f, v.getFloatValue());
        else if (k == "verbMix") verbMix = juce::jlimit (0.0f, 1.0f, v.getFloatValue());
    }
}

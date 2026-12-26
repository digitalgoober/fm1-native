#include "FxChain.h"
#include <map>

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

const char* FxChain::slotName (int i)
{
    static const char* n[] = { "FILTER", "DRIVE", "CRUSH", "MFX", "DELAY", "VERB" };
    return n[juce::jlimit (0, numSlots - 1, i)];
}

int FxChain::numTypes (int slot)
{
    return slot == slotMfx ? numMfx : slot == slotDelay ? numDelayTypes : slot == slotVerb ? numVerbTypes : 0;
}

const char* FxChain::typeName (int slot, int t)
{
    static const char* mfx[] = { "CHORUS", "FLANGER", "PHASER", "RING MOD", "SLICER", "AUTO PAN", "RESONATOR", "ISOLATOR", "STUTTER" };
    static const char* dl[] = { "STEREO", "PING PONG", "TAPE ECHO" };
    static const char* vb[] = { "ROOM", "HALL", "PLATE", "HUGE" };
    if (slot == slotMfx) return mfx[juce::jlimit (0, numMfx - 1, t)];
    if (slot == slotDelay) return dl[juce::jlimit (0, numDelayTypes - 1, t)];
    if (slot == slotVerb) return vb[juce::jlimit (0, numVerbTypes - 1, t)];
    return "";
}

const char* FxChain::ctrlName (int slot, int t, int k)
{
    k = juce::jlimit (0, 2, k);
    static const char* filter[] = { "CUTOFF", "RESO", "LFO" };
    static const char* drive[] = { "GAIN", "TONE", "MIX" };
    static const char* crush[] = { "BITS", "RATE", "MIX" };
    static const char* delay[] = { "TIME", "FEEDBK", "MIX" };
    static const char* verb[] = { "SIZE", "TONE", "MIX" };
    static const char* mfx[numMfx][3] = {
        { "RATE", "DEPTH", "MIX" },      // chorus
        { "RATE", "DEPTH", "FEEDBK" },   // flanger
        { "RATE", "DEPTH", "MIX" },      // phaser
        { "FREQ", "SPREAD", "MIX" },     // ring mod
        { "RATE", "DEPTH", "SHAPE" },    // slicer
        { "RATE", "DEPTH", "SHAPE" },    // auto pan
        { "PITCH", "DECAY", "MIX" },     // resonator
        { "LOW", "MID", "HIGH" },        // isolator
        { "RATE", "HOLD", "MIX" },       // stutter
    };
    switch (slot)
    {
        case slotFilter: return filter[k];
        case slotDrive:  return drive[k];
        case slotCrush:  return crush[k];
        case slotDelay:  return delay[k];
        case slotVerb:   return verb[k];
        default:         return mfx[juce::jlimit (0, numMfx - 1, t)][k];
    }
}

namespace
{
    const char* stepName (float v) { static const char* n[] = { "1/32", "1/16", "1/8", "1/4" }; return n[juce::jlimit (0, 3, (int) std::round (v * 3))]; }
    const double stepBeats[4] = { 0.125, 0.25, 0.5, 1.0 };
}

juce::String FxChain::ctrlValue (int slot, int t, int k, float v)
{
    if (slot == slotDelay && k == 0) return divisionName ((int) std::round (v * (numDivisions - 1)));
    if (slot == slotFilter && k == 0) return std::abs (v - 0.5f) < 0.02f ? juce::String ("OPEN") : v < 0.5f ? "LOW PASS" : "HIGH PASS";
    if (slot == slotCrush && k == 0) return juce::String (juce::jlimit (3, 16, 16 - (int) std::round (v * 13))) + " BIT";
    if (slot == slotMfx && (t == mfxSlicer || t == mfxStutter) && k == 0) return stepName (v);
    if (slot == slotMfx && t == mfxIsolator) return v < 0.03f ? juce::String ("KILL") : juce::String (juce::Decibels::gainToDecibels (v * 2.0f, -60.0f), 1) + " dB";
    return juce::String (juce::roundToInt (v * 100)) + "%";
}

const char* FxChain::divisionName (int i) { static const char* n[] = { "1/16", "1/8", "1/8 D", "1/4", "1/4 T", "1/4 D", "1/2" }; return n[juce::jlimit (0, numDivisions - 1, i)]; }

float FxChain::defaultCtrl (int slot, int t, int k)
{
    auto pick = [k] (float a, float b, float c) { return k == 0 ? a : k == 1 ? b : c; };
    switch (slot)
    {
        case slotFilter: return pick (0.5f, 0.25f, 0.0f);
        case slotDrive:  return pick (0.4f, 0.6f, 1.0f);
        case slotCrush:  return pick (0.55f, 0.5f, 1.0f);
        case slotDelay:  return pick (2.0f / 6.0f, 0.4f, 0.3f);
        case slotVerb:   return pick (0.6f, 0.5f, 0.25f);
        default: break;
    }
    if (t == mfxIsolator) return 0.5f;                                      // each band at 0 dB
    if (t == mfxFlanger) return pick (0.25f, 0.6f, 0.6f);
    if (t == mfxSlicer || t == mfxStutter) return pick (1.0f / 3.0f, 0.8f, 0.6f);
    if (t == mfxResonator) return pick (0.4f, 0.6f, 0.5f);
    if (t == mfxRing) return pick (0.35f, 0.2f, 0.6f);
    return pick (0.35f, 0.5f, 0.5f);
}

FxChain::FxChain()
{
    for (int s = 0; s < numSlots; ++s) { type[s] = s == slotDelay ? delayPingPong : s == slotVerb ? verbHall : 0; resetSlot (s); }
}

void FxChain::resetSlot (int s)
{
    for (int k = 0; k < 3; ++k) ctrl[s][k] = defaultCtrl (s, type[s].load(), k);
}

void FxChain::prepare (double rate, int)
{
    sr = rate;
    juce::dsp::ProcessSpec spec { rate, (juce::uint32) chunk, 2 };
    chorus.prepare (spec);
    phaser.prepare (spec);
    svf.prepare (spec);
    svfMode = -1;
    for (int c = 0; c < 2; ++c)
    {
        dry[c].assign (chunk, 0.0f);
        wobble[c].assign (8192, 0.0f);
        line[c].assign ((size_t) (rate * 2.5) + 8, 0.0f);
        comb[c].assign ((size_t) (rate / 20.0) + 8, 0.0f);
        loop[c].assign ((size_t) (rate * 2.1) + 8, 0.0f);
        tapeLp[c].setCoefficients (juce::IIRCoefficients::makeLowPass (rate, 3200.0));
        tapeHp[c].setCoefficients (juce::IIRCoefficients::makeHighPass (rate, 150.0));
    }
    wobbleW = lineW = combW = 0;
    loopLen = loopPos = loopFill = 0;
    isoLowCut = -1;
    reverb.setSampleRate (rate);
    reverb.reset();
    lastDac = lastVerb = lastMfx = -1;
    smoothedTime = -1;
}

void FxChain::process (float* l, float* r, int n)
{
    for (int off = 0; off < n; off += chunk)
    {
        const int m = juce::jmin (chunk, n - off);
        float* a = l + off; float* b = r + off;
        processDac (a, b, m, dac.load());
        if (on[slotFilter].load()) processFilter (a, b, m); else svfMode = -1;
        if (on[slotDrive].load())  processDrive (a, b, m);
        if (on[slotCrush].load())  processCrush (a, b, m);
        if (on[slotMfx].load())    processMfx (a, b, m, type[slotMfx].load()); else lastMfx = -1;
        processDelay (a, b, m, on[slotDelay].load() ? type[slotDelay].load() : -1);
        processVerb (a, b, m, on[slotVerb].load() ? type[slotVerb].load() : -1);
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


void FxChain::processFilter (float* l, float* r, int n)
{
    // one knob from low pass (left) through open (middle) to high pass (right), like a DJ mixer's
    const float base = ctrl[slotFilter][0].load(), reso = ctrl[slotFilter][1].load(), lfo = ctrl[slotFilter][2].load();
    svf.setResonance (0.6f + reso * reso * 9.0f);
    float* ch[2] = { l, r };
    constexpr int sub = 32;
    for (int i0 = 0; i0 < n; i0 += sub)
    {
        const int m = juce::jmin (sub, n - i0);
        float x = base;
        if (lfo > 0.01f)
        {
            filterLfo += (0.05 + lfo * lfo * 6.0) * m / sr;
            filterLfo -= std::floor (filterLfo);
            x = juce::jlimit (0.0f, 1.0f, base + 0.22f * (float) std::sin (juce::MathConstants<double>::twoPi * filterLfo));
        }
        if (std::abs (x - 0.5f) < 0.02f) continue;     // open: nothing to do
        const int mode = x < 0.5f ? 0 : 1;
        if (mode != svfMode)
        {
            svf.setType (mode == 0 ? juce::dsp::StateVariableTPTFilterType::lowpass : juce::dsp::StateVariableTPTFilterType::highpass);
            if (svfMode < 0) svf.reset();
            svfMode = mode;
        }
        const double f = mode == 0 ? 20000.0 * std::pow (2.0, -(0.5 - x) * 2.0 * 9.0)    // down to about 40 Hz
                                   : 20.0 * std::pow (2.0, (x - 0.5) * 2.0 * 9.5);       // up to about 14 kHz
        svf.setCutoffFrequency ((float) juce::jlimit (20.0, sr * 0.45, f));
        for (int c = 0; c < 2; ++c)
            for (int i = i0; i < i0 + m; ++i)
                ch[c][i] = svf.processSample (c, ch[c][i]);
    }
}

void FxChain::processDrive (float* l, float* r, int n)
{
    const float gain = ctrl[slotDrive][0].load(), tone = ctrl[slotDrive][1].load(), mix = ctrl[slotDrive][2].load();
    const float g = 1.0f + gain * gain * 30.0f, makeup = 1.0f / std::tanh (g * 0.5f) * 0.5f;
    const float a = (float) std::exp (-juce::MathConstants<double>::twoPi * (800.0 + tone * tone * 15000.0) / sr);
    float* ch[2] = { l, r };
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
        {
            const float x = ch[c][i];
            float y = std::tanh (x * g + 0.08f * gain) * makeup;    // a little asymmetry: even harmonics
            driveTone[c] = driveTone[c] * a + y * (1 - a);          // TONE: a low pass after the clipper
            ch[c][i] = x * (1 - mix) + driveTone[c] * mix;
        }
}

void FxChain::processCrush (float* l, float* r, int n)
{
    const float bitsV = ctrl[slotCrush][0].load(), rate = ctrl[slotCrush][1].load(), mix = ctrl[slotCrush][2].load();
    const int bits = juce::jlimit (3, 16, 16 - (int) std::round (bitsV * 13.0f));
    const double step = juce::jlimit (0.02, 1.0, (1500.0 + (1.0 - rate) * 30000.0) / sr);
    float* ch[2] = { l, r };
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
}

void FxChain::processMfx (float* l, float* r, int n, int which)
{
    const float c0 = ctrl[slotMfx][0].load(), c1 = ctrl[slotMfx][1].load(), c2 = ctrl[slotMfx][2].load();
    float* ch[2] = { l, r };
    const double twoPi = juce::MathConstants<double>::twoPi;
    const double beatsPerSample = juce::jlimit (30.0, 300.0, bpm.load()) / 60.0 / sr;
    if (which != lastMfx)
    {
        chorus.reset(); phaser.reset();
        for (auto& v : comb) std::fill (v.begin(), v.end(), 0.0f);
        loopLen = loopFill = loopPos = 0; lastBeat = -1;
        lastMfx = which;
    }
    juce::dsp::AudioBlock<float> blk (ch, 2, (size_t) n);
    juce::dsp::ProcessContextReplacing<float> ctx (blk);
    switch (which)
    {
        case mfxChorus:
            chorus.setRate (0.1f + c0 * 3.0f); chorus.setDepth (0.15f + c1 * 0.6f);
            chorus.setCentreDelay (8.0f); chorus.setFeedback (0.0f); chorus.setMix (c2);
            chorus.process (ctx);
            break;
        case mfxFlanger:
            chorus.setRate (0.03f + c0 * 1.2f); chorus.setDepth (0.2f + c1 * 0.8f);
            chorus.setCentreDelay (1.8f); chorus.setFeedback (-0.2f + c2 * 0.9f); chorus.setMix (0.5f);
            chorus.process (ctx);
            break;
        case mfxPhaser:
            phaser.setRate (0.05f + c0 * 2.5f); phaser.setDepth (0.3f + c1 * 0.7f);
            phaser.setCentreFrequency (900.0f); phaser.setFeedback (0.55f); phaser.setMix (c2);
            phaser.process (ctx);
            break;
        case mfxRing:
        {
            // a sine at FREQ (30 Hz .. 2 kHz) times the signal; SPREAD detunes the right side
            const double f = 30.0 * std::pow (2.0, c0 * 6.0);
            for (int i = 0; i < n; ++i)
            {
                ringPh += f / sr; ringPh -= std::floor (ringPh);
                const float ml = (float) std::sin (twoPi * ringPh), mr = (float) std::sin (twoPi * ringPh * (1.0 + c1 * 0.5));
                l[i] = l[i] * (1 - c2) + l[i] * ml * c2;
                r[i] = r[i] * (1 - c2) + r[i] * mr * c2;
            }
            break;
        }
        case mfxSlicer:
        case mfxAutoPan:
        {
            const bool slicer = which == mfxSlicer;
            const double inc = slicer ? beatsPerSample / stepBeats[juce::jlimit (0, 3, (int) std::round (c0 * 3))]
                                      : (0.05 + c0 * c0 * 8.0) / sr;
            for (int i = 0; i < n; ++i)
            {
                double& ph = slicer ? slicePh : panPh;
                ph += inc; ph -= std::floor (ph);
                if (slicer)
                {
                    // a gate on each step: SHAPE from hard to soft edges
                    const float soft = 0.02f + c2 * 0.48f;
                    const float p = (float) ph;
                    float gate = p < 0.5f ? 1.0f : 0.0f;
                    if (p < soft) gate = p / soft; else if (p > 0.5f - soft && p < 0.5f) gate = (0.5f - p) / soft;
                    const float g = 1.0f - c1 * (1.0f - gate);
                    l[i] *= g; r[i] *= g;
                }
                else
                {
                    // sine to square as SHAPE turns up
                    float s = (float) std::sin (twoPi * ph);
                    s = std::tanh (s * (1.0f + c2 * 8.0f)) / std::tanh (1.0f + c2 * 8.0f);
                    const float pan = s * c1;
                    l[i] *= juce::jmin (1.0f, 1.0f - pan);
                    r[i] *= juce::jmin (1.0f, 1.0f + pan);
                }
            }
            break;
        }
        case mfxResonator:
        {
            // a comb tuned from C1 up five octaves: plucked, metallic, tuned-drum colours
            const int size = (int) comb[0].size();
            const double hz = 32.7 * std::pow (2.0, c0 * 5.0);
            const float d = (float) juce::jlimit (2.0, (double) size - 2, sr / hz);
            const float fb = 0.5f + c1 * 0.495f;
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < 2; ++c)
                {
                    float pos = (float) combW - d;
                    while (pos < 0) pos += (float) size;
                    const int i0 = (int) pos % size, i1 = (i0 + 1) % size;
                    const float fr = pos - std::floor (pos);
                    const float y = comb[c][(size_t) i0] * (1 - fr) + comb[c][(size_t) i1] * fr;
                    comb[c][(size_t) combW] = std::tanh (ch[c][i] * 0.5f + y * fb);
                    ch[c][i] = ch[c][i] * (1 - c2) + y * c2;
                }
                combW = (combW + 1) % size;
            }
            break;
        }
        case mfxIsolator:
        {
            // three bands, each from silent (KILL) to +6 dB: LOW below 250 Hz, HIGH above 3 kHz
            if (isoLowCut < 0)
            {
                for (int c = 0; c < 2; ++c)
                {
                    isoLow[c].setCoefficients (juce::IIRCoefficients::makeLowPass (sr, 250.0, 0.6));
                    isoHigh[c].setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 3000.0, 0.6));
                    isoLow[c].reset(); isoHigh[c].reset();
                }
                isoLowCut = 250;
            }
            const float gl = c0 * 2.0f, gm = c1 * 2.0f, gh = c2 * 2.0f;
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float x = ch[c][i];
                    const float lo = isoLow[c].processSingleSampleRaw (x), hi = isoHigh[c].processSingleSampleRaw (x);
                    const float mid = x - lo - hi;
                    ch[c][i] = lo * gl * gl + mid * gm * gm + hi * gh * gh;    // squared: finer near the bottom
                }
            break;
        }
        case mfxStutter:
        {
            // catches RATE's worth on the beat and repeats it; HOLD is how much of each beat repeats
            const int size = (int) loop[0].size();
            const double stepB = stepBeats[juce::jlimit (0, 3, (int) std::round (c0 * 3))];
            const int len = juce::jlimit (16, size - 1, (int) (stepB / beatsPerSample));
            for (int i = 0; i < n; ++i)
            {
                slicePh += beatsPerSample;
                const double beat = std::floor (slicePh);
                const double inBeat = slicePh - beat;
                if (beat != lastBeat) { lastBeat = beat; loopFill = 0; loopPos = 0; loopLen = len; }   // a new beat: catch afresh
                const bool repeating = inBeat >= 1.0 - c1 && loopFill >= loopLen;
                for (int c = 0; c < 2; ++c)
                {
                    if (loopFill < loopLen) loop[c][(size_t) loopFill] = ch[c][i];
                    if (repeating)
                    {
                        // short fades at the loop's ends, so it doesn't click
                        const int fade = juce::jmin (64, loopLen / 4);
                        float g = 1.0f;
                        if (loopPos < fade) g = (float) loopPos / (float) fade;
                        else if (loopPos > loopLen - fade) g = (float) (loopLen - loopPos) / (float) fade;
                        ch[c][i] = ch[c][i] * (1 - c2) + loop[c][(size_t) loopPos] * g * c2;
                    }
                }
                if (loopFill < loopLen) ++loopFill;
                if (repeating) loopPos = (loopPos + 1) % juce::jmax (1, loopLen);
            }
            break;
        }
        default: break;
    }
}

void FxChain::processDelay (float* l, float* r, int n, int which)
{
    const int size = (int) line[0].size();
    if (which < 0 || size < 16)
    {
        smoothedTime = -1;
        return;
    }
    const double b = juce::jlimit (30.0, 300.0, bpm.load());
    const float target = (float) juce::jlimit (0.01 * sr, 2.4 * sr, 60.0 / b * beats[juce::jlimit (0, numDivisions - 1, (int) std::round (ctrl[slotDelay][0].load() * (numDivisions - 1)))] * sr);
    if (smoothedTime < 0) smoothedTime = target;
    const float fb = juce::jlimit (0.0f, 0.95f, ctrl[slotDelay][1].load() * 0.95f), mix = ctrl[slotDelay][2].load();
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
    if (which < 0) { lastVerb = which; return; }
    const float size = ctrl[slotVerb][0].load(), tone = ctrl[slotVerb][1].load(), mix = ctrl[slotVerb][2].load();
    if (which != lastVerb || size != lastSize || tone != lastTone)
    {
        juce::Reverb::Parameters p;
        switch (which)
        {
            case verbRoom:  p.roomSize = 0.30f + size * 0.30f; p.damping = 0.65f; p.width = 0.7f; break;
            case verbHall:  p.roomSize = 0.70f + size * 0.25f; p.damping = 0.40f; p.width = 1.0f; break;
            case verbPlate: p.roomSize = 0.55f + size * 0.30f; p.damping = 0.12f; p.width = 1.0f; break;
            default:        p.roomSize = 0.92f + size * 0.079f; p.damping = 0.25f; p.width = 1.0f; break;
        }
        p.damping = juce::jlimit (0.0f, 1.0f, p.damping + (0.5f - tone) * 0.8f);   // TONE: darker or brighter
        p.wetLevel = 1.0f; p.dryLevel = 0.0f;
        reverb.setParameters (p);
        if (which != lastVerb) reverb.reset();
        lastVerb = which; lastSize = size; lastTone = tone;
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
    s.add ("v=2");
    s.add ("dac=" + juce::String (dac.load()));
    for (int sl = 0; sl < numSlots; ++sl)
    {
        s.add ("on" + juce::String (sl) + "=" + juce::String ((int) on[sl].load()));
        s.add ("t" + juce::String (sl) + "=" + juce::String (type[sl].load()));
        for (int k = 0; k < 3; ++k) s.add ("c" + juce::String (sl) + "_" + juce::String (k) + "=" + juce::String (ctrl[sl][k].load()));
    }
    return s.joinIntoString (";");
}

void FxChain::fromString (const juce::String& str)
{
    std::map<juce::String, juce::String> kv;
    for (auto& e : juce::StringArray::fromTokens (str, ";", ""))
        kv[e.upToFirstOccurrenceOf ("=", false, false)] = e.fromFirstOccurrenceOf ("=", false, false);
    auto num = [&] (const char* k, float def) { auto it = kv.find (k); return it == kv.end() ? def : it->second.getFloatValue(); };
    if (kv.count ("dac")) dac = juce::jlimit (0, numDacs - 1, kv["dac"].getIntValue());
    if (kv.count ("v"))
    {
        for (int sl = 0; sl < numSlots; ++sl)
        {
            const juce::String i (sl);
            on[sl] = num (("on" + i).toRawUTF8(), 0) != 0;
            type[sl] = juce::jlimit (0, juce::jmax (0, numTypes (sl) - 1), (int) num (("t" + i).toRawUTF8(), (float) type[sl].load()));
            for (int k = 0; k < 3; ++k) ctrl[sl][k] = juce::jlimit (0.0f, 1.0f, num (("c" + i + "_" + juce::String (k)).toRawUTF8(), ctrl[sl][k].load()));
        }
        return;
    }
    // settings from before the stack: one mod effect, a delay and a reverb with their own knobs
    const int mod = (int) num ("mod", 0), delay = (int) num ("delay", 0), verb = (int) num ("verb", 0);
    const float rate = num ("modRate", 0.35f), depth = num ("modDepth", 0.5f), mix = num ("modMix", 0.5f);
    if (mod >= 1 && mod <= 3)
    {
        on[slotMfx] = true;
        type[slotMfx] = mod == 1 ? mfxChorus : mod == 2 ? mfxFlanger : mfxPhaser;
        ctrl[slotMfx][0] = rate; ctrl[slotMfx][1] = depth; ctrl[slotMfx][2] = mod == 2 ? 0.6f : mix;
    }
    else if (mod == 4) { on[slotDrive] = true; ctrl[slotDrive][0] = depth; ctrl[slotDrive][2] = mix; }
    else if (mod == 5) { on[slotCrush] = true; ctrl[slotCrush][0] = depth; ctrl[slotCrush][1] = rate; ctrl[slotCrush][2] = mix; }
    if (delay > 0)
    {
        on[slotDelay] = true;
        type[slotDelay] = juce::jlimit (0, numDelayTypes - 1, delay - 1);
        ctrl[slotDelay][0] = juce::jlimit (0.0f, 1.0f, num ("delayDiv", 2) / (numDivisions - 1));
        ctrl[slotDelay][1] = juce::jlimit (0.0f, 1.0f, num ("delayFeedback", 0.4f) / 0.95f);
        ctrl[slotDelay][2] = num ("delayMix", 0.3f);
    }
    if (verb > 0)
    {
        on[slotVerb] = true;
        type[slotVerb] = juce::jlimit (0, numVerbTypes - 1, verb - 1);
        ctrl[slotVerb][0] = num ("verbSize", 0.6f);
        ctrl[slotVerb][2] = num ("verbMix", 0.25f);
    }
}

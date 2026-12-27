#include "FourTrack.h"

FourTrack::FourTrack()
{
    for (auto& t : tracks)
    {
        t.chunks.assign ((size_t) maxChunks, nullptr);
        t.view = std::vector<std::atomic<uint8_t>> ((size_t) maxChunks * (chunkFrames / overviewFrames));
    }
    tracks[(size_t) inputTrack].source.store (fromIn1);
    tracks[(size_t) inputTrack].mode.store (mono);
    maintain();
}

FourTrack::~FourTrack()
{
    for (auto* c : allChunks) delete[] c;
}

void FourTrack::prepare (double sampleRate)
{
    if (sampleRate > 0) deviceRate.store (sampleRate);
    if (sampleRate > 0 && getLongest() == 0) rate.store (sampleRate);
    tmpL.assign (16384, 0.0f);
    tmpR.assign (16384, 0.0f);
    mixL.assign (16384, 0.0f);
    mixR.assign (16384, 0.0f);
    recL.assign (16384, 0.0f);
    recR.assign (16384, 0.0f);
    character.prepare (sampleRate > 0 ? sampleRate : 48000.0);
    for (auto& t : tracks) t.eqChanged.store (true);
}

void FourTrack::Strip::set (const Track& t, double sr)
{
    const auto g = [&] (int b) { return juce::Decibels::decibelsToGain (t.eq[(size_t) b].load()); };
    const juce::IIRCoefficients c[3] = { juce::IIRCoefficients::makeLowShelf (sr, 200.0, 0.7, g (0)),
                                         juce::IIRCoefficients::makePeakFilter (sr, 1200.0, 0.8, g (1)),
                                         juce::IIRCoefficients::makeHighShelf (sr, 5000.0, 0.7, g (2)) };
    for (int b = 0; b < 3; ++b)
        for (int ch = 0; ch < 2; ++ch)
            f[b][ch].setCoefficients (c[b]);
}

bool FourTrack::audible (const Track& t) const
{
    bool anySolo = false;
    for (auto& o : tracks) anySolo = anySolo || o.solo.load();
    return anySolo ? t.solo.load() : ! t.muted.load();
}

// a track's frames from..from+n through its strip: EQ (bands left at 0 dB are skipped), then pan
// (equal power) and volume
void FourTrack::renderTrack (const Track& t, Strip& s, double from, double step, int n, float* l, float* r) const
{
    if (step == 1.0 && from == std::floor (from))
        for (int i = 0; i < n; ++i) { l[i] = sample (t, (juce::int64) from + i, 0); r[i] = sample (t, (juce::int64) from + i, 1); }
    else
        for (int i = 0; i < n; ++i) { const double f = from + i * step; l[i] = sampleAt (t, f, 0); r[i] = sampleAt (t, f, 1); }
    for (int b = 0; b < 3; ++b)
        if (std::abs (t.eq[(size_t) b].load()) > 0.05f)
        {
            s.f[b][0].processSamples (l, n);
            s.f[b][1].processSamples (r, n);
        }
    const float p = (juce::jlimit (-1.0f, 1.0f, t.pan.load()) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
    const float gl = std::cos (p) * juce::MathConstants<float>::sqrt2 * t.level.load();
    const float gr = std::sin (p) * juce::MathConstants<float>::sqrt2 * t.level.load();
    for (int i = 0; i < n; ++i) { l[i] *= gl; r[i] *= gr; }
}

void FourTrack::maintain()
{
    // a few chunks ready ahead of the audio thread (each is ~1.4 s of stereo)
    while (poolFifo.getFreeSpace() > 0 && poolFifo.getNumReady() < 16)
    {
        auto* c = new int16_t[(size_t) chunkFrames * 2]();
        {
            const juce::ScopedLock sl (allocLock);
            allChunks.push_back (c);
        }
        const auto w = poolFifo.write (1);
        if (w.blockSize1 > 0) pool[(size_t) w.startIndex1] = c;
        else if (w.blockSize2 > 0) pool[(size_t) w.startIndex2] = c;
    }
}

int16_t* FourTrack::takeChunk()
{
    const auto r = poolFifo.read (1);
    if (r.blockSize1 > 0) return pool[(size_t) r.startIndex1];
    if (r.blockSize2 > 0) return pool[(size_t) r.startIndex2];
    return nullptr;
}

juce::int64 FourTrack::getLongest() const
{
    juce::int64 n = 0;
    for (auto& t : tracks) n = juce::jmax (n, t.length.load());
    return n;
}

float FourTrack::sample (const Track& t, juce::int64 frame, int ch) const
{
    if (frame < 0 || frame >= t.length.load()) return 0.0f;
    const auto c = (int) (frame / chunkFrames);
    if (c >= t.used.load() || t.chunks[(size_t) c] == nullptr) return 0.0f;
    return t.chunks[(size_t) c][(size_t) (frame % chunkFrames) * 2 + (size_t) ch] / 32767.0f;
}

void FourTrack::clickAt (double frame, double fpb, float* const* out, int numOut, int i)
{
    // a beat starts on this frame: a short sine blip, higher on the bar
    const auto beat = (juce::int64) std::floor (frame / fpb);
    if (frame >= 0 && beat != lastClickBeat)
    {
        lastClickBeat = beat;
        clickFreq = (beat % 4 == 0) ? 1760.0 : 1175.0;
        clickEnv = 1.0;
        clickPhase = 0;
    }
    if (clickEnv < 0.001) return;
    const float v = (float) (std::sin (clickPhase) * clickEnv) * clickLevel.load();
    clickPhase += juce::MathConstants<double>::twoPi * clickFreq / rate.load();
    clickEnv *= std::exp (-1.0 / (0.025 * rate.load()));
    for (int ch = 0; ch < numOut; ++ch) out[ch][i] += v;
}

void FourTrack::process (const float* const* a, const float* const* b, const float* const* c3, const float* const* ins, int numIns, float* const* out, int numOut, int n)
{
    const auto inSig = [&] (int k, int i) { return k < numIns && ins != nullptr && ins[k] != nullptr ? ins[k][i] : 0.0f; };
    if (monitorInput.load())
    {
        // channel 5's inputs, live, at its level and pan
        auto& t5 = tracks[(size_t) inputTrack];
        const bool st = t5.mode.load() == stereo;
        const int k = t5.source.load() == fromIn2 ? 1 : 0;
        const float g = t5.level.load() * t5.trim.load();
        const float p = (t5.pan.load() + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        const float gl = std::cos (p) * juce::MathConstants<float>::sqrt2 * g, gr = std::sin (p) * juce::MathConstants<float>::sqrt2 * g;
        for (int i = 0; i < n; ++i)
        {
            const float l = st ? inSig (0, i) : inSig (k, i), r = st ? inSig (1, i) : l;
            if (numOut >= 2) { out[0][i] += l * gl; out[1][i] += r * gr; }
            else if (numOut == 1) out[0][i] += 0.5f * (l * gl + r * gr);
        }
    }
    const bool wind = winding.load() && ! playing.load();
    if (! playing.load() && ! wind) { lastClickBeat = -1; wasMoving = false; return; }
    const double fpb = framesPerBeat();
    if (auto left = countInLeft.load(); left > 0)
    {
        // counting in: clicks only, the tape waits
        const auto total = (juce::int64) std::round (fpb * 4);
        const int m = (int) juce::jmin ((juce::int64) n, left);
        for (int i = 0; i < m; ++i) clickAt ((double) (total - left + i), fpb, out, numOut, i);
        countInLeft.store (left - m);
        if (left - m == 0) lastClickBeat = -1;
        wasMoving = false;
        return;
    }
    // the tape: moved by the panel (rewind, a load) since the last block, and its speed
    if (position.load() != publishedPos) { tapePos = (double) position.load(); lastClickBeat = -1; }
    // the motor: from rest it spins up, on STOP it winds down, and the SPEED knob glides
    const double sr = sampleRateOrDefault();
    const double target = wind ? 0.0 : speedRatio (speed.load());
    if (freshStart.exchange (false)) wasMoving = false;
    if (! wasMoving) speedNow = motor.load() ? 0.0 : target;
    wasMoving = true;
    const double tau = wind ? 0.12 : 0.06;     // about 0.4 s to a stop, 0.15 s up to speed
    speedNow += (target - speedNow) * (1.0 - std::exp (-n / (tau * sr)));
    if (! wind && std::abs (speedNow - target) < 2.0e-3) { speedNow = target; if (target == 1.0) tapePos = std::round (tapePos); }
    if (wind && speedNow < 0.03) { winding.store (false); wasMoving = false; }
    const double r = speedNow;
    if (clickOn.load() && ! wind)
        for (int i = 0; i < n; ++i) clickAt (tapePos + i * r, fpb, out, numOut, i);
    const bool mixing = n <= (int) mixL.size();
    if (mixing) { std::fill (mixL.begin(), mixL.begin() + n, 0.0f); std::fill (mixR.begin(), mixR.begin() + n, 0.0f); }
    const bool rec = recording.load() && ! wind;
    const double pos = tapePos;
    for (int ti = 0; ti < numTracks; ++ti)
    {
        auto& t = tracks[(size_t) ti];
        const bool writing = rec && t.armed.load() && n <= (int) recL.size();
        float pk = t.peak.load();
        if (writing)
        {
            const int src = t.source.load();
            const int mode = t.mode.load();
            const float trimGain = t.trim.load();
            // what goes on the tape, as it comes in
            for (int i = 0; i < n; ++i)
            {
                float in[2];
                if (ti == inputTrack)
                {
                    // the interface: IN 1 or IN 2 in mono, both (1 left, 2 right) in stereo
                    if (mode == stereo) { in[0] = inSig (0, i); in[1] = inSig (1, i); }
                    else in[0] = in[1] = inSig (src == fromIn2 ? 1 : 0, i);
                    in[0] *= trimGain; in[1] *= trimGain;
                }
                else
                    for (int ch = 0; ch < 2; ++ch)
                        in[ch] = (src == fromA ? a[ch][i] : src == fromB ? b[ch][i] : src == fromC ? c3[ch][i] : a[ch][i] + b[ch][i] + c3[ch][i]) * trimGain;
                // mono and paired tracks hold the same signal on both sides, so PAN places them
                if (mode == mono && ti != inputTrack) in[0] = in[1] = 0.5f * (in[0] + in[1]);
                else if (mode == leftOnly) in[1] = in[0];
                else if (mode == rightOnly) in[0] = in[1];
                // a hot input saturates the tape as it goes on
                recL[(size_t) i] = tapeSat (in[0]);
                recR[(size_t) i] = tapeSat (in[1]);
            }
            // slower tape holds fewer highs
            recDull[(size_t) ti].process (recL.data(), recR.data(), n, speedCutoff (r) * 0.8, sr);
            // onto the tape frames that pass the head in this block: n of them at normal speed, more
            // when it runs fast, fewer when slow
            const juce::int64 lat = ti == inputTrack ? (juce::int64) std::round (inputLatency.load() * r) : 0;
            for (auto fh = (juce::int64) std::ceil (pos - 1.0e-9); (double) fh < pos + n * r - 1.0e-9; ++fh)
            {
                const double tt = ((double) fh - pos) / r;
                const auto f = fh - lat;
                const int i0 = juce::jlimit (0, n - 1, (int) std::floor (tt));
                const int i1 = juce::jmin (n - 1, i0 + 1);
                const float fr = (float) juce::jlimit (0.0, 1.0, tt - i0);
                const auto c = (int) (f / chunkFrames);
                if (f < 0) continue;
                if (c >= maxChunks) { full.store (true); break; }
                while (t.used.load() <= c)
                {
                    auto* fresh = takeChunk();
                    if (fresh == nullptr) { full.store (true); break; }
                    std::fill (fresh, fresh + (size_t) chunkFrames * 2, (int16_t) 0);
                    t.chunks[(size_t) t.used.load()] = fresh;
                    t.used.fetch_add (1);
                }
                if (t.used.load() <= c) break;
                auto* dst = t.chunks[(size_t) c] + (size_t) (f % chunkFrames) * 2;
                const float in[2] = { recL[(size_t) i0] + (recL[(size_t) i1] - recL[(size_t) i0]) * fr,
                                      recR[(size_t) i0] + (recR[(size_t) i1] - recR[(size_t) i0]) * fr };
                for (int ch = 0; ch < 2; ++ch)
                {
                    float v = juce::jlimit (-1.0f, 1.0f, in[ch]);
                    dst[ch] = (int16_t) juce::roundToInt (v * 32767.0f);
                    pk = juce::jmax (pk, std::abs (v));
                }
                const auto vi = (size_t) (f / overviewFrames);
                if (vi < t.view.size())
                    t.view[vi].store (juce::jmax (t.view[vi].load(), (uint8_t) juce::jmin (255, (int) (juce::jmax (std::abs (dst[0]), std::abs (dst[1])) / 128))));
                if (f + 1 > t.length.load()) t.length.store (f + 1);
                dirty.store (true);
            }
        }
        else if (audible (t) && n <= (int) tmpL.size())
        {
            auto& s = strips[(size_t) ti];
            if (t.eqChanged.exchange (false)) s.set (t, rate.load());
            renderTrack (t, s, pos, r, n, tmpL.data(), tmpR.data());
            for (int i = 0; i < n; ++i)
            {
                mixL[(size_t) i] += tmpL[(size_t) i];
                mixR[(size_t) i] += tmpR[(size_t) i];
                pk = juce::jmax (pk, std::abs (tmpL[(size_t) i]), std::abs (tmpR[(size_t) i]));
            }
        }
        t.peak.store (pk);
    }
    if (mixing)
    {
        // the heads read less top from slow tape
        playDull.process (mixL.data(), mixR.data(), n, speedCutoff (r), sr);
        // the tape's playback through its transport: wow, flutter, hiss
        character.process (mixL.data(), mixR.data(), n, wow.load(), flutter.load(), hiss.load(), pitch.load(), saturation.load());
        for (int i = 0; i < n; ++i)
        {
            if (numOut >= 2) { out[0][i] += mixL[(size_t) i]; out[1][i] += mixR[(size_t) i]; }
            else if (numOut == 1) out[0][i] += 0.5f * (mixL[(size_t) i] + mixR[(size_t) i]);
        }
    }
    tapePos = pos + n * r;
    publishedPos = (juce::int64) std::floor (tapePos);
    position.store (publishedPos);
}

void FourTrack::play()   { if (! busy()) freshStart.store (true); recording.store (false); winding.store (false); playing.store (true); }
void FourTrack::record()
{
    if (getLongest() == 0) full.store (false);
    if (clickOn.load() && countIn.load() && ! playing.load()) countInLeft.store ((juce::int64) std::round (framesPerBeat() * 4));
    if (! busy()) freshStart.store (true);
    recording.store (true);
    winding.store (false);
    playing.store (true);
}
void FourTrack::stop()   { playing.store (false); recording.store (false); countInLeft.store (0); winding.store (false); }
void FourTrack::stopWithWindDown()
{
    const bool rolling = playing.load() && countInLeft.load() == 0;
    recording.store (false);
    countInLeft.store (0);
    if (rolling && motor.load()) winding.store (true);
    playing.store (false);
}
void FourTrack::rewind() { position.store (0); }

void FourTrack::masterOverview (juce::int64 from, juce::int64 to, int cols, std::vector<float>& out) const
{
    out.assign ((size_t) juce::jmax (0, cols), 0.0f);
    if (cols <= 0 || to <= from) return;
    const double per = (double) (to - from) / cols;
    for (auto& t : tracks)
    {
        if (! audible (t) || t.length.load() == 0) continue;
        const float g = t.level.load() / (128.0f * 2.0f);    // view bytes are |sample| / 128 of 32767; a level of 0.8 is about unity
        const auto nv = (juce::int64) t.view.size();
        for (int c = 0; c < cols; ++c)
        {
            auto v0 = (juce::int64) ((double) from + c * per) / overviewFrames;
            auto v1 = juce::jmax (v0 + 1, (juce::int64) ((double) from + (c + 1) * per) / overviewFrames);
            uint8_t m = 0;
            for (auto v = v0; v < v1 && v < nv; ++v) m = juce::jmax (m, t.view[(size_t) v].load());
            out[(size_t) c] += m * g;
        }
    }
    for (auto& v : out) v = juce::jmin (1.0f, v);
}

bool FourTrack::clearTrack (int ti)
{
    if (busy()) return false;
    auto& t = tracks[(size_t) ti];
    // its chunks go back to the pool where there's room (the rest stay allocated until the end)
    for (int c = 0; c < t.used.load(); ++c)
    {
        if (poolFifo.getFreeSpace() > 0)
        {
            const auto w = poolFifo.write (1);
            if (w.blockSize1 > 0) pool[(size_t) w.startIndex1] = t.chunks[(size_t) c];
            else if (w.blockSize2 > 0) pool[(size_t) w.startIndex2] = t.chunks[(size_t) c];
        }
        t.chunks[(size_t) c] = nullptr;
    }
    t.used.store (0);
    t.length.store (0);
    for (auto& v : t.view) v.store (0);
    full.store (false);
    dirty.store (true);
    return true;
}

bool FourTrack::bounce (const juce::File& mix, bool stems, juce::String& error)
{
    const auto tapeLen = getLongest();
    if (tapeLen == 0) { error = "Nothing recorded yet."; return false; }
    // at the SPEED set, as you hear it: a faster tape makes a shorter bounce
    const double step = speedRatio (speed.load());
    const auto len = (juce::int64) std::ceil ((double) tapeLen / step);
    mix.getParentDirectory().createDirectory();
    juce::WavAudioFormat wav;
    // (fresh filters for each file, so the bounce starts as playback from the top does)
    auto write = [&] (const juce::File& f, auto&& blockAt) -> bool
    {
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
        if (os == nullptr) { error = "Could not write " + f.getFullPathName(); return false; }
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate.load(), 2, 24, {}, 0));
        if (w == nullptr) { error = "Could not make a WAV writer."; return false; }
        os.release();
        juce::AudioBuffer<float> buf (2, 8192);
        for (juce::int64 at = 0; at < len; at += 8192)
        {
            const int n = (int) juce::jmin ((juce::int64) 8192, len - at);
            buf.clear();
            blockAt (at, n, buf.getWritePointer (0), buf.getWritePointer (1));
            w->writeFromAudioSampleBuffer (buf, 0, n);
        }
        return true;
    };
    std::vector<float> tl (8192), tr (8192);
    {
        std::array<Strip, numTracks> fresh;
        for (int ti = 0; ti < numTracks; ++ti) fresh[(size_t) ti].set (tracks[(size_t) ti], rate.load());
        Character ch;
        ch.prepare (rate.load());   // fresh heads for the bounce
        Limiter bounceLimiter;
        if (! write (mix, [&] (juce::int64 at, int n, float* l, float* r)
        {
            for (int ti = 0; ti < numTracks; ++ti)
                if (audible (tracks[(size_t) ti]))
                {
                    renderTrack (tracks[(size_t) ti], fresh[(size_t) ti], (double) at * step, step, n, tl.data(), tr.data());
                    for (int i = 0; i < n; ++i) { l[i] += tl[(size_t) i]; r[i] += tr[(size_t) i]; }
                }
            ch.process (l, r, n, wow.load(), flutter.load(), hiss.load(), pitch.load(), saturation.load());
            if (limiterOn.load()) { float* lr[2] = { l, r }; bounceLimiter.process (lr, 2, n, rate.load(), nullptr); }
        }))
            return false;
    }
    if (stems)
        for (int ti = 0; ti < numTracks; ++ti)
        {
            auto& t = tracks[(size_t) ti];
            if (t.length.load() == 0) continue;
            Strip s;
            s.set (t, rate.load());
            auto f = mix.getSiblingFile (mix.getFileNameWithoutExtension() + " - track " + juce::String (ti + 1) + ".wav");
            if (! write (f, [&] (juce::int64 at, int n, float* l, float* r) { renderTrack (t, s, (double) at * step, step, n, l, r); }))
                return false;
        }
    return true;
}

//==============================================================================
int16_t* FourTrack::newChunk()
{
    auto* c = new int16_t[(size_t) chunkFrames * 2]();
    const juce::ScopedLock sl (allocLock);
    allChunks.push_back (c);
    return c;
}

void FourTrack::newTape()
{
    if (busy()) return;
    for (int t = 0; t < numTracks; ++t) clearTrack (t);
    for (auto& u : undoData) { u.clear(); u.shrink_to_fit(); }
    side.store (0);
    position.store (0);
    rate.store (deviceRate.load());
    dirty.store (false);
}

bool FourTrack::saveTape (const juce::File& file, const juce::String& metaXml, juce::String& error)
{
    // the tape is its folder: the .fm1tape file (the mixer, as XML) and "Track N.wav" for each
    // recorded track, so the four tracks are there as stems for any other program
    if (busy()) { error = "Stop the tape first."; return false; }
    auto dir = file.getParentDirectory();
    if (! dir.createDirectory()) { error = "Could not make " + dir.getFullPathName(); return false; }
    // every tape has both, even before there's anything in them
    dir.getChildFile (tracksFolderName).createDirectory();
    dir.getChildFile (miscFolderName).createDirectory();
    juce::WavAudioFormat wav;
    for (int ti = 0; ti < numTracks; ++ti)
    {
        auto& t = tracks[(size_t) ti];
        const auto len = t.length.load();
        auto wf = dir.getChildFile (tracksFolderName).getChildFile ("Track " + juce::String (ti + 1) + ".wav");
        if (len == 0) { wf.deleteFile(); continue; }
        wf.getParentDirectory().createDirectory();
        juce::TemporaryFile tmp (wf);
        {
            std::unique_ptr<juce::OutputStream> os (tmp.getFile().createOutputStream().release());
            if (os == nullptr) { error = "Could not write " + wf.getFullPathName(); return false; }
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate.load(), 2, 16, {}, 0));
            if (w == nullptr) { error = "Could not make a WAV writer."; return false; }
            os.release();
            juce::AudioBuffer<float> buf (2, 8192);
            for (juce::int64 at = 0; at < len; at += 8192)
            {
                const int n = (int) juce::jmin ((juce::int64) 8192, len - at);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < n; ++i) buf.setSample (ch, i, sample (t, at + i, ch));
                w->writeFromAudioSampleBuffer (buf, 0, n);
            }
        }
        if (! tmp.overwriteTargetFileWithTemporary()) { error = "Could not write " + wf.getFullPathName(); return false; }
    }
    if (! file.replaceWithText (metaXml)) { error = "Could not write " + file.getFullPathName(); return false; }
    dirty.store (false);
    return true;
}

bool FourTrack::loadTape (const juce::File& file, juce::String& metaXml, juce::String& error)
{
    if (busy()) { error = "Stop the tape first."; return false; }
    if (! file.existsAsFile()) { error = file.getFileName() + " isn't there."; return false; }
    newTape();
    metaXml = file.loadFileAsString();
    const double outRate = deviceRate.load();
    juce::WavAudioFormat wav;
    for (int ti = 0; ti < numTracks; ++ti)
    {
        auto wf = file.getSiblingFile (tracksFolderName).getChildFile ("Track " + juce::String (ti + 1) + ".wav");
        if (! wf.existsAsFile()) wf = file.getSiblingFile ("Track " + juce::String (ti + 1) + ".wav");
        if (! wf.existsAsFile()) continue;
        std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (wf.createInputStream().release(), true));
        if (reader == nullptr) continue;
        // at the device's rate (resampled if the tape was made at another)
        juce::AudioFormatReaderSource src (reader.get(), false);
        juce::ResamplingAudioSource rs (&src, false, 2);
        rs.setResamplingRatio (reader->sampleRate / outRate);
        rs.prepareToPlay (8192, outRate);
        const auto outLen = juce::jmin ((juce::int64) maxChunks * chunkFrames, (juce::int64) std::floor ((double) reader->lengthInSamples * outRate / reader->sampleRate));
        auto& t = tracks[(size_t) ti];
        juce::AudioBuffer<float> buf (2, 8192);
        for (juce::int64 at = 0; at < outLen; at += 8192)
        {
            const int n = (int) juce::jmin ((juce::int64) 8192, outLen - at);
            juce::AudioSourceChannelInfo info (&buf, 0, n);
            buf.clear();
            rs.getNextAudioBlock (info);
            if (reader->numChannels == 1) buf.copyFrom (1, 0, buf, 0, 0, n);
            for (int i = 0; i < n; ++i)
            {
                const auto f = at + i;
                const auto c = (int) (f / chunkFrames);
                while (t.used.load() <= c) { t.chunks[(size_t) t.used.load()] = newChunk(); t.used.fetch_add (1); }
                auto* dst = t.chunks[(size_t) c] + (size_t) (f % chunkFrames) * 2;
                int peak = 0;
                for (int ch = 0; ch < 2; ++ch)
                {
                    dst[ch] = (int16_t) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, buf.getSample (ch, i)) * 32767.0f);
                    peak = juce::jmax (peak, std::abs ((int) dst[ch]));
                }
                const auto vi = (size_t) (f / overviewFrames);
                if (vi < t.view.size()) t.view[vi].store (juce::jmax (t.view[vi].load(), (uint8_t) juce::jmin (255, peak / 128)));
            }
        }
        t.length.store (outLen);
    }
    rate.store (outRate);
    position.store (0);
    dirty.store (false);
    return true;
}

bool FourTrack::bounceDown (int target, int sourceMask, bool eraseSources, juce::String& error)
{
    if (busy()) { error = "Stop the tape first."; return false; }
    sourceMask &= ~(1 << target);
    juce::int64 len = 0;
    for (int ti = 0; ti < numTracks; ++ti)
        if ((sourceMask >> ti) & 1) len = juce::jmax (len, tracks[(size_t) ti].length.load());
    if (len == 0) { error = "Nothing on those tracks to bounce."; return false; }
    // render first (the target may be one of nothing it reads), then write
    std::array<Strip, numTracks> fresh;
    for (int ti = 0; ti < numTracks; ++ti) fresh[(size_t) ti].set (tracks[(size_t) ti], rate.load());
    std::vector<int16_t> mix ((size_t) len * 2);
    std::vector<float> l (8192), r (8192), tl (8192), tr (8192);
    const int mode = tracks[(size_t) target].mode.load();
    for (juce::int64 at = 0; at < len; at += 8192)
    {
        const int n = (int) juce::jmin ((juce::int64) 8192, len - at);
        std::fill (l.begin(), l.begin() + n, 0.0f);
        std::fill (r.begin(), r.begin() + n, 0.0f);
        for (int ti = 0; ti < numTracks; ++ti)
            if ((sourceMask >> ti) & 1)
            {
                renderTrack (tracks[(size_t) ti], fresh[(size_t) ti], (double) at, 1.0, n, tl.data(), tr.data());
                for (int i = 0; i < n; ++i) { l[(size_t) i] += tl[(size_t) i]; r[(size_t) i] += tr[(size_t) i]; }
            }
        for (int i = 0; i < n; ++i)
        {
            float a = l[(size_t) i], b = r[(size_t) i];
            if (mode == mono) a = b = 0.5f * (a + b);
            else if (mode == leftOnly) b = a;
            else if (mode == rightOnly) a = b;
            mix[(size_t) (at + i) * 2] = (int16_t) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, a) * 32767.0f);
            mix[(size_t) (at + i) * 2 + 1] = (int16_t) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, b) * 32767.0f);
        }
    }
    generationLoss (mix);
    writeTrack (target, mix);
    if (eraseSources)
        for (int ti = 0; ti < numTracks; ++ti)
            if ((sourceMask >> ti) & 1) clearTrack (ti);
    dirty.store (true);
    return true;
}

void FourTrack::writeTrack (int target, const std::vector<int16_t>& mix)
{
    clearTrack (target);
    auto& t = tracks[(size_t) target];
    const auto len = (juce::int64) mix.size() / 2;
    for (juce::int64 f = 0; f < len; ++f)
    {
        const auto c = (int) (f / chunkFrames);
        if (c >= maxChunks) break;
        while (t.used.load() <= c) { t.chunks[(size_t) t.used.load()] = newChunk(); t.used.fetch_add (1); }
        auto* dst = t.chunks[(size_t) c] + (size_t) (f % chunkFrames) * 2;
        dst[0] = mix[(size_t) f * 2];
        dst[1] = mix[(size_t) f * 2 + 1];
        const auto vi = (size_t) (f / overviewFrames);
        if (vi < t.view.size())
            t.view[vi].store (juce::jmax (t.view[vi].load(), (uint8_t) juce::jmin (255, juce::jmax (std::abs ((int) dst[0]), std::abs ((int) dst[1])) / 128)));
    }
    t.length.store (juce::jmin (len, (juce::int64) maxChunks * chunkFrames));
}

std::vector<int16_t> FourTrack::readTrack (int ti) const
{
    const auto& t = tracks[(size_t) ti];
    const auto len = t.length.load();
    std::vector<int16_t> v ((size_t) len * 2);
    for (juce::int64 f = 0; f < len; ++f)
    {
        const auto* src = t.chunks[(size_t) (f / chunkFrames)] + (size_t) (f % chunkFrames) * 2;
        v[(size_t) f * 2] = src[0];
        v[(size_t) f * 2 + 1] = src[1];
    }
    return v;
}

bool FourTrack::printDown (juce::String& error)
{
    if (busy()) { error = "Stop the tape first."; return false; }
    const auto tapeLen = getLongest();
    bool any = false;
    for (auto& t : tracks) any = any || (audible (t) && t.length.load() > 0);
    if (tapeLen == 0 || ! any) { error = "Nothing audible to print."; return false; }
    const double step = speedRatio (speed.load());
    const auto len = juce::jmin ((juce::int64) maxChunks * chunkFrames, (juce::int64) std::ceil ((double) tapeLen / step));
    std::array<Strip, numTracks> fresh;
    for (int ti = 0; ti < numTracks; ++ti) fresh[(size_t) ti].set (tracks[(size_t) ti], rate.load());
    Character ch;
    ch.prepare (sampleRateOrDefault());
    Dull printDull;
    std::vector<int16_t> mix ((size_t) len * 2);
    std::vector<float> l (8192), r (8192), tl (8192), tr (8192);
    for (juce::int64 at = 0; at < len; at += 8192)
    {
        const int n = (int) juce::jmin ((juce::int64) 8192, len - at);
        std::fill (l.begin(), l.begin() + n, 0.0f);
        std::fill (r.begin(), r.begin() + n, 0.0f);
        for (int ti = 0; ti < numTracks; ++ti)
            if (audible (tracks[(size_t) ti]) && tracks[(size_t) ti].length.load() > 0)
            {
                renderTrack (tracks[(size_t) ti], fresh[(size_t) ti], (double) at * step, step, n, tl.data(), tr.data());
                for (int i = 0; i < n; ++i) { l[(size_t) i] += tl[(size_t) i]; r[(size_t) i] += tr[(size_t) i]; }
            }
        printDull.process (l.data(), r.data(), n, speedCutoff (step), sampleRateOrDefault());
        ch.process (l.data(), r.data(), n, wow.load(), flutter.load(), hiss.load(), pitch.load(), saturation.load());
        for (int i = 0; i < n; ++i)
        {
            mix[(size_t) (at + i) * 2] = (int16_t) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, l[(size_t) i]) * 32767.0f);
            mix[(size_t) (at + i) * 2 + 1] = (int16_t) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, r[(size_t) i]) * 32767.0f);
        }
    }
    generationLoss (mix);
    for (int ti = 0; ti < numTracks; ++ti) undoData[(size_t) ti] = readTrack (ti);
    for (int ti = 0; ti < numTracks; ++ti) if (ti != 3) clearTrack (ti);
    writeTrack (3, mix);
    tracks[3].mode.store (stereo);
    position.store (0);
    dirty.store (true);
    return true;
}

void FourTrack::generationLoss (std::vector<int16_t>& frames)
{
    // about 13 kHz of top left, and hiss near -72 dBFS: one generation of a cassette bounce
    const double sr = sampleRateOrDefault();
    const float a = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 13000.0 / sr));
    float z[2] {};
    juce::Random rng (0x7a9e);
    const auto n = frames.size() / 2;
    for (size_t f = 0; f < n; ++f)
        for (int ch = 0; ch < 2; ++ch)
        {
            const float x = frames[f * 2 + (size_t) ch] / 32767.0f;
            z[ch] += a * (x - z[ch]);
            const float h = (rng.nextFloat() - 0.5f) * 0.0009f;
            frames[f * 2 + (size_t) ch] = (int16_t) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, z[ch] + h) * 32767.0f);
        }
}

bool FourTrack::undoPrint()
{
    if (busy() || ! canUndoPrint()) return false;
    for (int ti = 0; ti < numTracks; ++ti) writeTrack (ti, undoData[(size_t) ti]);
    for (auto& u : undoData) { u.clear(); u.shrink_to_fit(); }
    position.store (0);
    dirty.store (true);
    return true;
}

bool FourTrack::flipSide()
{
    if (busy()) return false;
    // the tape's length is its longest track: every track turns over around it
    const auto len = getLongest();
    std::array<std::vector<int16_t>, numTracks> turned;
    for (int ti = 0; ti < numTracks; ++ti)
    {
        const auto d = readTrack (ti);
        if (d.empty()) continue;
        auto& r = turned[(size_t) ti];
        r.assign ((size_t) len * 2, 0);
        const auto n = (juce::int64) d.size() / 2;
        for (juce::int64 f = 0; f < n; ++f)
        {
            r[(size_t) (len - 1 - f) * 2] = d[(size_t) f * 2];
            r[(size_t) (len - 1 - f) * 2 + 1] = d[(size_t) f * 2 + 1];
        }
    }
    for (int ti = 0; ti < numTracks; ++ti)
    {
        const int from = ti == inputTrack ? ti : 3 - ti;
        writeTrack (ti, turned[(size_t) from]);
    }
    for (auto& u : undoData) { u.clear(); u.shrink_to_fit(); }
    position.store (juce::jmax ((juce::int64) 0, len - position.load()));
    side.store (side.load() ^ 1);
    dirty.store (true);
    return true;
}

bool FourTrack::exportTrack (int ti, const juce::File& file, juce::String& error) const
{
    const auto& t = tracks[(size_t) ti];
    const auto len = t.length.load();
    if (len == 0) return true;
    file.getParentDirectory().createDirectory();
    std::unique_ptr<juce::OutputStream> os (file.createOutputStream().release());
    if (os == nullptr) { error = "Could not write " + file.getFullPathName(); return false; }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate.load(), 2, 16, {}, 0));
    if (w == nullptr) { error = "Could not make a WAV writer."; return false; }
    os.release();
    juce::AudioBuffer<float> buf (2, 8192);
    for (juce::int64 at = 0; at < len; at += 8192)
    {
        const int n = (int) juce::jmin ((juce::int64) 8192, len - at);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i) buf.setSample (ch, i, sample (t, at + i, ch));
        w->writeFromAudioSampleBuffer (buf, 0, n);
    }
    return true;
}

void FourTrack::Character::prepare (double rate)
{
    sr = rate;
    for (auto& b : buf) b.assign (16384, 0.0f);
    w = 0;
}

void FourTrack::Character::process (float* l, float* r, int n, float wowAmt, float flutAmt, float hissAmt, float semis, float sat)
{
    if (buf[0].empty()) return;
    float* ch[2] = { l, r };
    const int size = (int) buf[0].size();
    const double twoPi = juce::MathConstants<double>::twoPi;
    // hiss: white noise through a gentle high-pass and low-pass, up to about -42 dB
    const float hissGain = hissAmt * hissAmt * 0.008f;
    const float hpA = (float) std::exp (-twoPi * 1800.0 / sr), lpA = (float) std::exp (-twoPi * 9000.0 / sr);
    for (int i = 0; i < n; ++i)
    {
        wowPh += (0.45 + 0.1 * drift) / sr;
        flutPh += 7.0 / sr;
        if (wowPh > 1) wowPh -= 1;
        if (flutPh > 1) flutPh -= 1;
        if ((i & 255) == 0) driftTarget = rng.nextDouble() * 2.0 - 1.0;
        drift += (driftTarget - drift) * 0.00002;
        const double ms = 5.0 + wowAmt * 2.2 * (std::sin (twoPi * wowPh) + 0.35 * drift)
                              + flutAmt * 0.22 * std::sin (twoPi * flutPh) + flutAmt * 0.06 * std::sin (twoPi * flutPh * 2.7);
        const float d = (float) (ms * 0.001 * sr);
        // pitch: two read heads sweeping through a 40 ms window, crossfaded, so the speed
        // changes without the tape getting longer or shorter
        const bool shifting = std::abs (semis) > 0.01f;
        const double win = 0.040 * sr;
        if (shifting)
        {
            pitchPh += (1.0 - std::pow (2.0, semis / 12.0)) / win;
            pitchPh -= std::floor (pitchPh);
        }
        auto tap = [&] (int c, float delay)
        {
            float pos = (float) w - delay;
            while (pos < 0) pos += (float) size;
            const int i0 = (int) pos % size, i1 = (i0 + 1) % size;
            const float fr = pos - std::floor (pos);
            return buf[c][(size_t) i0] * (1 - fr) + buf[c][(size_t) i1] * fr;
        };
        const float drive = 1.0f + sat * 6.0f, makeup = (1.0f + sat * 0.8f) / drive;
        for (int c = 0; c < 2; ++c)
        {
            buf[c][(size_t) w] = ch[c][i];
            float y;
            if (shifting)
            {
                const double pa = pitchPh, pb = std::fmod (pitchPh + 0.5, 1.0);
                const float ga = (float) std::sin (juce::MathConstants<double>::pi * pa), gb = (float) std::sin (juce::MathConstants<double>::pi * pb);
                y = tap (c, d + (float) (pa * win)) * ga + tap (c, d + (float) (pb * win)) * gb;
            }
            else
                y = (wowAmt > 0.0f || flutAmt > 0.0f) ? tap (c, d) : ch[c][i];
            if (sat > 0.001f)
                y = std::tanh (y * drive) * makeup;     // tape compression and soft clipping
            if (hissGain > 0.0f)
            {
                const float wn = rng.nextFloat() * 2.0f - 1.0f;
                hp[c] = hpA * (hp[c] + wn - prevIn[c]);
                prevIn[c] = wn;
                lp[c] = lp[c] * lpA + hp[c] * (1 - lpA);
                y += lp[c] * hissGain * 6.0f;
            }
            ch[c][i] = y;
        }
        w = (w + 1) % size;
    }
}

void FourTrack::Limiter::process (float* const* ch, int numCh, int n, double sr, std::atomic<float>* gr)
{
    const float ceiling = 0.966f;                                   // -0.3 dBFS
    const float release = (float) std::exp (-1.0 / (0.12 * sr));   // 120 ms
    float minGain = 1.0f;
    for (int i = 0; i < n; ++i)
    {
        float pk = 0.0f;
        for (int c = 0; c < numCh; ++c) pk = juce::jmax (pk, std::abs (ch[c][i]));
        const float want = pk > ceiling ? ceiling / pk : 1.0f;
        gain = want < gain ? want : want + (gain - want) * release;
        for (int c = 0; c < numCh; ++c)
        {
            float y = ch[c][i] * gain;
            ch[c][i] = juce::jlimit (-ceiling, ceiling, y);
        }
        minGain = juce::jmin (minGain, gain);
    }
    if (gr != nullptr) gr->store (juce::Decibels::gainToDecibels (minGain));
}

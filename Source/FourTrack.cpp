#include "FourTrack.h"

FourTrack::FourTrack()
{
    for (auto& t : tracks)
    {
        t.chunks.assign ((size_t) maxChunks, nullptr);
        t.view = std::vector<std::atomic<uint8_t>> ((size_t) maxChunks * (chunkFrames / overviewFrames));
    }
    maintain();
}

FourTrack::~FourTrack()
{
    for (auto* c : allChunks) delete[] c;
}

void FourTrack::prepare (double sampleRate)
{
    if (sampleRate > 0 && getLongest() == 0) rate.store (sampleRate);
    tmpL.assign (16384, 0.0f);
    tmpR.assign (16384, 0.0f);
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
void FourTrack::renderTrack (const Track& t, Strip& s, juce::int64 from, int n, float* l, float* r) const
{
    for (int i = 0; i < n; ++i) { l[i] = sample (t, from + i, 0); r[i] = sample (t, from + i, 1); }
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

void FourTrack::clickAt (juce::int64 frame, double fpb, float* const* out, int numOut, int i)
{
    // a beat starts on this frame: a short sine blip, higher on the bar
    const auto beat = (juce::int64) std::floor ((double) frame / fpb);
    if (frame >= 0 && (frame == 0 || beat != (juce::int64) std::floor ((double) (frame - 1) / fpb)))
    {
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

void FourTrack::process (const float* const* a, const float* const* b, float* const* out, int numOut, int n)
{
    if (! playing.load()) return;
    const double fpb = framesPerBeat();
    if (auto left = countInLeft.load(); left > 0)
    {
        // counting in: clicks only, the tape waits
        const auto total = (juce::int64) std::round (fpb * 4);
        const int m = (int) juce::jmin ((juce::int64) n, left);
        for (int i = 0; i < m; ++i) clickAt (total - left + i, fpb, out, numOut, i);
        countInLeft.store (left - m);
        return;
    }
    if (clickOn.load())
        for (int i = 0; i < n; ++i) clickAt (position.load() + i, fpb, out, numOut, i);
    const bool rec = recording.load();
    const auto pos = position.load();
    for (int ti = 0; ti < numTracks; ++ti)
    {
        auto& t = tracks[(size_t) ti];
        const bool writing = rec && t.armed.load();
        float pk = t.peak.load();
        if (writing)
        {
            const int src = t.source.load();
            for (int i = 0; i < n; ++i)
            {
                const auto f = pos + i;
                const auto c = (int) (f / chunkFrames);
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
                for (int ch = 0; ch < 2; ++ch)
                {
                    float v = src == fromA ? a[ch][i] : src == fromB ? b[ch][i] : a[ch][i] + b[ch][i];
                    v = juce::jlimit (-1.0f, 1.0f, v);
                    dst[ch] = (int16_t) juce::roundToInt (v * 32767.0f);
                    pk = juce::jmax (pk, std::abs (v));
                }
                const auto vi = (size_t) (f / overviewFrames);
                if (vi < t.view.size())
                    t.view[vi].store (juce::jmax (t.view[vi].load(), (uint8_t) juce::jmin (255, (int) (juce::jmax (std::abs (dst[0]), std::abs (dst[1])) / 128))));
                if (f + 1 > t.length.load()) t.length.store (f + 1);
            }
        }
        else if (audible (t) && n <= (int) tmpL.size())
        {
            auto& s = strips[(size_t) ti];
            if (t.eqChanged.exchange (false)) s.set (t, rate.load());
            renderTrack (t, s, pos, n, tmpL.data(), tmpR.data());
            for (int i = 0; i < n; ++i)
            {
                if (numOut >= 2) { out[0][i] += tmpL[(size_t) i]; out[1][i] += tmpR[(size_t) i]; }
                else if (numOut == 1) out[0][i] += 0.5f * (tmpL[(size_t) i] + tmpR[(size_t) i]);
                pk = juce::jmax (pk, std::abs (tmpL[(size_t) i]), std::abs (tmpR[(size_t) i]));
            }
        }
        t.peak.store (pk);
    }
    position.store (pos + n);
}

void FourTrack::play()   { recording.store (false); playing.store (true); }
void FourTrack::record()
{
    if (getLongest() == 0) full.store (false);
    if (clickOn.load() && countIn.load() && ! playing.load()) countInLeft.store ((juce::int64) std::round (framesPerBeat() * 4));
    recording.store (true);
    playing.store (true);
}
void FourTrack::stop()   { playing.store (false); recording.store (false); countInLeft.store (0); }
void FourTrack::rewind() { position.store (0); }

bool FourTrack::clearTrack (int ti)
{
    if (playing.load()) return false;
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
    return true;
}

bool FourTrack::bounce (const juce::File& mix, bool stems, juce::String& error)
{
    const auto len = getLongest();
    if (len == 0) { error = "Nothing recorded yet."; return false; }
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
        if (! write (mix, [&] (juce::int64 at, int n, float* l, float* r)
        {
            for (int ti = 0; ti < numTracks; ++ti)
                if (audible (tracks[(size_t) ti]))
                {
                    renderTrack (tracks[(size_t) ti], fresh[(size_t) ti], at, n, tl.data(), tr.data());
                    for (int i = 0; i < n; ++i) { l[i] += tl[(size_t) i]; r[i] += tr[(size_t) i]; }
                }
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
            if (! write (f, [&] (juce::int64 at, int n, float* l, float* r) { renderTrack (t, s, at, n, l, r); }))
                return false;
        }
    return true;
}

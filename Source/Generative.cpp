#include "Generative.h"
#include <cstring>
#include <map>

namespace
{
// scales as semitones from the root
struct Scale { const char* name; int n; int steps[12]; };
const Scale scales[Generative::numScales] = {
    { "MAJOR",       7, { 0, 2, 4, 5, 7, 9, 11 } },
    { "MINOR",       7, { 0, 2, 3, 5, 7, 8, 10 } },
    { "DORIAN",      7, { 0, 2, 3, 5, 7, 9, 10 } },
    { "PHRYGIAN",    7, { 0, 1, 3, 5, 7, 8, 10 } },
    { "LYDIAN",      7, { 0, 2, 4, 6, 7, 9, 11 } },
    { "MIXOLYDIAN",  7, { 0, 2, 4, 5, 7, 9, 10 } },
    { "HARM MINOR",  7, { 0, 2, 3, 5, 7, 8, 11 } },
    { "MAJ PENTA",   5, { 0, 2, 4, 7, 9 } },
    { "MIN PENTA",   5, { 0, 3, 5, 7, 10 } },
    { "WHOLE TONE",  6, { 0, 2, 4, 6, 8, 10 } },
    { "CHROMATIC",  12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
};

// ARP chords, as scale degrees above the root
struct Chord { const char* name; int n; int deg[5]; };
const Chord chords[] = {
    { "TRIAD",   3, { 0, 2, 4 } },
    { "7TH",     4, { 0, 2, 4, 6 } },
    { "9TH",     5, { 0, 2, 4, 6, 8 } },
    { "SUS4",    3, { 0, 3, 4 } },
    { "ADD6",    4, { 0, 2, 4, 5 } },
    { "CLUSTER", 4, { 0, 1, 2, 3 } },
    { "FIFTHS",  3, { 0, 4, 8 } },
};
constexpr int numChords = (int) (sizeof (chords) / sizeof (chords[0]));
const char* arpDirs[] = { "UP", "DOWN", "UP-DOWN", "RANDOM" };
const int lifeEvery[] = { 16, 8, 4, 2, 1 };

inline int pickIndex (float v, int n) { return juce::jlimit (0, n - 1, (int) (v * (float) n)); }
inline int pickRange (float v, int lo, int hi) { return lo + juce::roundToInt (juce::jlimit (0.0f, 1.0f, v) * (float) (hi - lo)); }

int mod (long long a, int n) { return (int) (((a % n) + n) % n); }
}

const char* Generative::kindName (int k)
{
    static const char* n[] = { "EUCLID", "SHIFT", "LIFE", "ARP" };
    return n[juce::jlimit (0, numKinds - 1, k)];
}
const char* Generative::targetName (int t)
{
    static const char* n[] = { "FM-1 A", "FM-1 B", "FM-1 C", "MIDI OUT" };
    return n[juce::jlimit (0, numTargets - 1, t)];
}
const char* Generative::rateName (int r)
{
    static const char* n[] = { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
    return n[juce::jlimit (0, numRates - 1, r)];
}
double Generative::stepsPerBeat (int r)
{
    static const double s[] = { 1, 2, 3, 4, 6, 8 };
    return s[juce::jlimit (0, numRates - 1, r)];
}
const char* Generative::scaleName (int s) { return scales[juce::jlimit (0, numScales - 1, s)].name; }
const char* Generative::noteName (int n)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[mod (n, 12)];
}

const char* Generative::paramName (int kind, int k)
{
    static const char* n[numKinds][numParams] = {
        { "LENGTH", "ROTATE", "SPREAD", "MUTATE" },
        { "CHANGE", "LENGTH", "RANGE", "RESTS" },
        { "EVOLVE", "NOTES", "SPREAD", "SEED" },
        { "CHORD", "DIRECTION", "OCTAVES", "DRIFT" },
    };
    return n[juce::jlimit (0, numKinds - 1, kind)][juce::jlimit (0, numParams - 1, k)];
}

juce::String Generative::paramValue (int kind, int k, float v)
{
    auto pct = [v] { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
    switch (kind)
    {
        case kindEuclid:
            if (k == 0) return juce::String (pickRange (v, 4, 16)) + " STEPS";
            if (k == 1) return juce::String (pickRange (v, 0, 15));
            if (k == 2) return juce::String (pickRange (v, 0, 7)) + " / LANE";
            return pct();
        case kindShift:
            if (k == 0) return v < 0.005f ? juce::String ("LOCKED") : pct();
            if (k == 1) return juce::String (pickRange (v, 2, 16)) + " STEPS";
            if (k == 2) return juce::String (pickRange (v, 1, 3)) + " OCT";
            return pct();
        case kindLife:
            if (k == 0) return "EVERY " + juce::String (lifeEvery[pickIndex (v, 5)]);
            if (k == 1) return juce::String (pickRange (v, 1, 4)) + " MAX";
            if (k == 2) return juce::String (pickRange (v, 1, 3)) + " DEG";
            return pct();
        case kindArp:
            if (k == 0) return chords[pickIndex (v, numChords)].name;
            if (k == 1) return arpDirs[pickIndex (v, 4)];
            if (k == 2) return juce::String (pickRange (v, 1, 3)) + " OCT";
            return pct();
        default: return {};
    }
}

float Generative::defaultParam (int kind, int k)
{
    static const float d[numKinds][numParams] = {
        { 1.0f, 0.0f, 0.2857f, 0.15f },   // 16 steps, no rotation, 2 per lane, a little mutation
        { 0.2f, 1.0f, 0.0f, 0.2f },       // changes now and then, 16 steps, one octave
        { 0.0f, 0.34f, 0.0f, 0.3f },      // a generation per sweep, 2 notes at most
        { 0.15f, 0.4f, 0.5f, 0.35f },     // a 7th, up-down, two octaves, drifting
    };
    return d[juce::jlimit (0, numKinds - 1, kind)][juce::jlimit (0, numParams - 1, k)];
}

Generative::Generative()
{
    for (auto& v : voice)
    {
        for (auto& p : v.param) p = 0.0f;
        for (auto& r : v.cell) for (auto& c : r) c = 0;
    }
    rng.setSeedRandomly();
    // C plays the drums, A a slowly changing melody, B arpeggios; the fourth waits
    setKind (0, kindEuclid); voice[0].target = toC; voice[0].on = true; voice[0].octave = 3;
    setKind (1, kindShift);  voice[1].target = toA; voice[1].on = true; voice[1].rate = 1;
    setKind (2, kindArp);    voice[2].target = toB; voice[2].on = true;
    setKind (3, kindLife);   voice[3].target = toMidi; voice[3].on = false; voice[3].rate = 1;
}

int Generative::drumNote (int lane) { return 60 + juce::jlimit (0, 15, lane); }   // the FM-1's keys from C4

int Generative::degreeToNote (int degree, int octave) const
{
    const auto& sc = scales[juce::jlimit (0, numScales - 1, scale.load())];
    const int oct = (int) std::floor ((double) degree / sc.n);
    const int idx = degree - oct * sc.n;
    return juce::jlimit (0, 127, 12 * (octave + 2) + root.load() + 12 * oct + sc.steps[idx]);
}

bool Generative::euclid (int pulses, int steps, int step)
{
    if (steps <= 0 || pulses <= 0) return false;
    pulses = juce::jmin (pulses, steps);
    return ((step % steps) * pulses) % steps < pulses;
}

uint8_t Generative::lifeNext (const uint8_t (&g)[rows][cols], int r, int c)
{
    int n = 0;
    for (int dr = -1; dr <= 1; ++dr)
        for (int dc = -1; dc <= 1; ++dc)
            if (dr != 0 || dc != 0)
                n += g[mod (r + dr, rows)][mod (c + dc, cols)] ? 1 : 0;
    return (uint8_t) (n == 3 || (n == 2 && g[r][c]) ? 1 : 0);
}

int Generative::length (int v) const
{
    const auto& vc = voice[v];
    switch (vc.kind.load())
    {
        case kindEuclid: return pickRange (vc.param[0].load(), 4, 16);
        case kindShift:  return pickRange (vc.param[1].load(), 2, 16);
        default:         return cols;
    }
}

int Generative::euclidHit (int v, int lane, int step) const
{
    const auto& vc = voice[v];
    const int n = length (v);
    const int offset = pickRange (vc.param[1].load(), 0, 15) + lane * pickRange (vc.param[2].load(), 0, 7);
    return euclid (vc.cell[lane][0].load(), n, mod (step - offset, n)) ? 1 : 0;
}

void Generative::clear (int v)
{
    for (auto& r : voice[v].cell) for (auto& c : r) c = 0;
}

void Generative::setKind (int v, int kind)
{
    auto& vc = voice[v];
    vc.kind = juce::jlimit (0, numKinds - 1, kind);
    for (int k = 0; k < numParams; ++k) vc.param[k] = defaultParam (kind, k);
    clear (v);
    switch (kind)
    {
        case kindEuclid:
        {
            const uint8_t hits[rows] = { 4, 2, 5, 3, 0, 0, 0, 0 };
            for (int r = 0; r < rows; ++r) vc.cell[r][0] = hits[r];
            break;
        }
        case kindShift:
        {
            const uint8_t mel[cols] = { 1, 3, 5, 0, 4, 0, 6, 5, 1, 0, 3, 8, 7, 0, 5, 3 };
            for (int c = 0; c < cols; ++c) vc.cell[0][c] = mel[c];
            break;
        }
        case kindLife:
        {
            // a glider and a blinker, to start it moving
            const int cells[][2] = { { 6, 1 }, { 5, 2 }, { 4, 0 }, { 4, 1 }, { 4, 2 }, { 1, 9 }, { 1, 10 }, { 1, 11 } };
            for (auto& p : cells) vc.cell[p[0]][p[1]] = 1;
            break;
        }
        case kindArp:
        {
            const uint8_t ch[cols] = { 8, 3, 6, 3, 8, 2, 6, 4, 8, 3, 6, 2, 8, 5, 4, 6 };
            for (int c = 0; c < cols; ++c) vc.cell[0][c] = ch[c];
            break;
        }
        default: break;
    }
    vc.generation = 0;
}

void Generative::randomise (int v)
{
    auto& vc = voice[v];
    juce::Random r;
    r.setSeedRandomly();
    switch (vc.kind.load())
    {
        case kindEuclid: for (int l = 0; l < rows; ++l) vc.cell[l][0] = (uint8_t) (l < 4 ? r.nextInt (7) : (r.nextInt (3) == 0 ? r.nextInt (5) : 0)); break;
        case kindShift:  for (int c = 0; c < cols; ++c) vc.cell[0][c] = (uint8_t) (r.nextInt (4) == 0 ? 0 : 1 + r.nextInt (rows)); break;
        case kindLife:   for (auto& row : vc.cell) for (auto& c : row) c = (uint8_t) (r.nextInt (4) == 0 ? 1 : 0); break;
        case kindArp:    for (int c = 0; c < cols; ++c) vc.cell[0][c] = (uint8_t) r.nextInt (9); break;
        default: break;
    }
}

void Generative::cellClicked (int v, int row, int col)
{
    if (! juce::isPositiveAndBelow (v, numVoices) || ! juce::isPositiveAndBelow (row, rows) || ! juce::isPositiveAndBelow (col, cols)) return;
    auto& vc = voice[v];
    switch (vc.kind.load())
    {
        case kindEuclid: { auto& k = vc.cell[row][0]; k = (uint8_t) (k.load() == col + 1 ? 0 : col + 1); break; }
        case kindShift:  { auto& s = vc.cell[0][col]; s = (uint8_t) (s.load() == row + 1 ? 0 : row + 1); break; }
        case kindLife:   { auto& c = vc.cell[row][col]; c = (uint8_t) (c.load() ? 0 : 1); break; }
        case kindArp:    { auto& s = vc.cell[0][col]; s = (uint8_t) (s.load() == row + 1 ? 0 : row + 1); break; }
        default: break;
    }
}

void Generative::note (int v, int noteNum, int vel, int pos, double len, const int* channelOf, Event* out, int& ne)
{
    const auto& vc = voice[v];
    const int target = vc.target.load();
    const int ch = target == toMidi ? juce::jlimit (1, 16, vc.channel.load()) : juce::jlimit (1, 16, channelOf[target]);
    auto emit = [&] (int p, uint8_t s, uint8_t a, uint8_t b) { if (ne < maxEvents) out[ne++] = { target, ch, p, s, a, b }; };
    // the same note again: end the one sounding first
    for (int i = 0; i < numHeld[v]; ++i)
        if (held[v][i].note == noteNum && held[v][i].target == target && held[v][i].channel == ch)
        {
            emit (pos, (uint8_t) (0x80 | (ch - 1)), (uint8_t) noteNum, 0);
            held[v][i] = held[v][--numHeld[v]];
            break;
        }
    emit (pos, (uint8_t) (0x90 | (ch - 1)), (uint8_t) noteNum, (uint8_t) juce::jlimit (1, 127, vel));
    if (numHeld[v] == maxHeld)   // too many at once: the oldest ends
    {
        const auto& o = held[v][0];
        if (ne < maxEvents) out[ne++] = { o.target, o.channel, pos, (uint8_t) (0x80 | (o.channel - 1)), (uint8_t) o.note, 0 };
        held[v][0] = held[v][--numHeld[v]];
    }
    held[v][numHeld[v]++] = { target, ch, noteNum, (double) pos + juce::jmax (1.0, len) };
}

void Generative::lifeGenerate (Voice& vc)
{
    uint8_t g[rows][cols], nx[rows][cols];
    for (int r = 0; r < rows; ++r) for (int c = 0; c < cols; ++c) g[r][c] = vc.cell[r][c].load() ? 1 : 0;
    uint32_t hash = 2166136261u;
    int alive = 0;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c)
        {
            nx[r][c] = lifeNext (g, r, c);
            alive += nx[r][c];
            hash = (hash ^ nx[r][c]) * 16777619u;
        }
    // still or dead (or flipping between two shapes) for a while: start it again
    vc.stale = (hash == vc.lastLife) ? vc.stale + 1 : 0;
    const bool same = std::memcmp (g, nx, sizeof g) == 0;
    if (same) vc.stale += 2;
    vc.lastLife = hash;
    if (alive == 0 || vc.stale >= 4)
    {
        for (auto& r : nx) for (auto& c : r) c = (uint8_t) (rng.nextInt (5) == 0 ? 1 : 0);
        vc.stale = 0;
    }
    else if (rng.nextFloat() < vc.param[3].load())
    {
        // SEED: a few new cells now and then, so it keeps changing
        for (int i = 0; i < 3; ++i) nx[rng.nextInt (rows)][rng.nextInt (cols)] = 1;
    }
    for (int r = 0; r < rows; ++r) for (int c = 0; c < cols; ++c) vc.cell[r][c] = nx[r][c];
    vc.generation = vc.generation.load() + 1;
}

void Generative::stepVoice (int v, long long step, int pos, double stepSamples, const int* channelOf, Event* out, int& ne)
{
    auto& vc = voice[v];
    const int len = length (v);
    const int col = mod (step, len);
    const double noteLen = stepSamples * juce::jlimit (0.05, 1.0, (double) vc.gate.load());
    auto vel = [&] (float accent) { return juce::roundToInt ((vc.velocity.load() * accent * 0.92f + rng.nextFloat() * 0.08f) * 127.0f); };
    const int octave = juce::jlimit (0, numOctaves - 1, vc.octave.load());
    uint32_t sounded = 0;

    switch (vc.kind.load())
    {
        case kindEuclid:
        {
            if (col == 0 && step > 0 && rng.nextFloat() < vc.param[3].load())
            {
                // MUTATE: a lane gains or loses a hit
                const int lane = rng.nextInt (4 + (rng.nextBool() ? 4 : 0));
                const int k = vc.cell[lane][0].load() + (rng.nextBool() ? 1 : -1);
                vc.cell[lane][0] = (uint8_t) juce::jlimit (0, len, k);
            }
            for (int lane = 0; lane < rows; ++lane)
                if (euclidHit (v, lane, col))
                {
                    const int n = vc.target.load() == toC ? drumNote (lane) : degreeToNote (lane, octave);
                    note (v, n, vel (col % 4 == 0 ? 1.0f : 0.8f), pos, noteLen, channelOf, out, ne);
                    sounded |= 1u << lane;
                }
            break;
        }
        case kindShift:
        {
            if (rng.nextFloat() < vc.param[0].load() * vc.param[0].load())
                vc.cell[0][col] = (uint8_t) (rng.nextFloat() < vc.param[3].load() ? 0 : 1 + rng.nextInt (rows));
            if (const int s = vc.cell[0][col].load(); s > 0)
            {
                const auto& sc = scales[juce::jlimit (0, numScales - 1, scale.load())];
                const int span = sc.n * pickRange (vc.param[2].load(), 1, 3);
                const int degree = juce::roundToInt ((double) (s - 1) * span / (rows - 1));
                note (v, degreeToNote (degree, octave), vel (col % 4 == 0 ? 1.0f : 0.85f), pos, noteLen, channelOf, out, ne);
                sounded = 1u << (s - 1);
            }
            break;
        }
        case kindLife:
        {
            const int every = lifeEvery[pickIndex (vc.param[0].load(), 5)];
            if (step > 0 && step % every == 0) lifeGenerate (vc);
            int live[rows], nl = 0;
            for (int r = 0; r < rows; ++r) if (vc.cell[r][col].load()) live[nl++] = r;
            const int maxNotes = pickRange (vc.param[1].load(), 1, 4);
            while (nl > maxNotes) { const int i = rng.nextInt (nl); live[i] = live[--nl]; }
            const int spread = pickRange (vc.param[2].load(), 1, 3);
            for (int i = 0; i < nl; ++i)
            {
                note (v, degreeToNote (live[i] * spread, octave), vel (0.9f), pos, noteLen, channelOf, out, ne);
                sounded |= 1u << live[i];
            }
            break;
        }
        case kindArp:
        {
            if (col == 0 && step > 0 && rng.nextFloat() < vc.param[3].load())
            {
                // DRIFT: the chord's root moves through the key, and leans back home
                static const int moves[] = { -3, -2, -1, 1, 2, 3, 4, -4 };
                int r = vc.arpRoot + moves[rng.nextInt (8)];
                if (std::abs (r) > 5) r = vc.arpRoot / 2;
                vc.arpRoot = r;
            }
            const float chance = vc.cell[0][col].load() / 8.0f;
            if (chance > 0.0f && rng.nextFloat() < chance)
            {
                const auto& sc = scales[juce::jlimit (0, numScales - 1, scale.load())];
                const auto& ch = chords[pickIndex (vc.param[0].load(), numChords)];
                const int octs = pickRange (vc.param[2].load(), 1, 3);
                const int total = ch.n * octs;
                const int dir = pickIndex (vc.param[1].load(), 4);
                int& i = vc.arpIndex;
                if (dir == 0) i = (i + 1) % total;
                else if (dir == 1) i = (i - 1 + total) % total;
                else if (dir == 2)
                {
                    if (total > 1)
                    {
                        if (i + vc.arpDir >= total || i + vc.arpDir < 0) vc.arpDir = -vc.arpDir;
                        i = juce::jlimit (0, total - 1, i + vc.arpDir);
                    }
                    else i = 0;
                }
                else i = rng.nextInt (total);
                i = juce::jlimit (0, total - 1, i);
                const int degree = vc.arpRoot + ch.deg[i % ch.n] + (i / ch.n) * sc.n;
                note (v, degreeToNote (degree, octave), vel (col % 4 == 0 ? 1.0f : 0.8f), pos, noteLen, channelOf, out, ne);
                sounded = 1u << (i % rows);
            }
            break;
        }
        default: break;
    }
    vc.shownStep = col;
    vc.shownRows = sounded;
}

int Generative::allOff (Event* out)
{
    int ne = 0;
    for (int v = 0; v < numVoices; ++v)
    {
        for (int i = 0; i < numHeld[v]; ++i)
            if (ne < maxEvents)
                out[ne++] = { held[v][i].target, held[v][i].channel, 0, (uint8_t) (0x80 | (held[v][i].channel - 1)), (uint8_t) held[v][i].note, 0 };
        numHeld[v] = 0;
    }
    return ne;
}

int Generative::process (double sharedBeat, double sharedBpm, bool running, bool restart, int n, double rate, const int* channelOf, Event* out,
                         const double* ratioOf)
{
    int ne = 0;
    if (! running || sharedBpm <= 0.0 || rate <= 0.0)
    {
        if (wasRunning) ne = allOff (out);
        wasRunning = false;
        for (auto& v : voice) { v.lastStep = -1; v.shownStep = -1; v.shownRows = 0; }
        return ne;
    }
    if (restart || ! wasRunning)
        for (auto& v : voice) { v.lastStep = -1; v.arpIndex = 0; v.arpRoot = 0; }
    wasRunning = true;

    for (int v = 0; v < numVoices; ++v)
    {
        auto& vc = voice[v];
        if (! vc.on.load()) { vc.shownStep = -1; vc.lastStep = -1; continue; }
        // its target's clock: the shared one, or a polyrhythm against it
        const int tg = vc.target.load();
        const double ratio = ratioOf != nullptr && tg < toMidi ? ratioOf[tg] : 1.0;
        const double beat = sharedBeat * ratio, bpm = sharedBpm * ratio;
        const double samplesPerBeat = rate * 60.0 / bpm;
        const double endBeat = beat + n / samplesPerBeat;
        const int r = vc.rate.load();
        const double spb = stepsPerBeat (r);
        if (r != vc.lastRate || ratio != vc.lastRatio)
        {
            vc.lastStep = (long long) std::ceil (beat * spb - 1e-9) - 1;
            vc.lastRate = r; vc.lastRatio = ratio;
        }
        long long s = juce::jmax ((long long) std::ceil (beat * spb - 1e-9), vc.lastStep + 1);
        for (; (double) s / spb < endBeat - 1e-12; ++s)
        {
            const int pos = juce::jlimit (0, n - 1, (int) (((double) s / spb - beat) * samplesPerBeat));
            stepVoice (v, s, pos, samplesPerBeat / spb, channelOf, out, ne);
            vc.lastStep = s;
        }
    }
    // notes that end in this block end; the rest carry on, counted from the next block's start
    for (int v = 0; v < numVoices; ++v)
        for (int i = 0; i < numHeld[v];)
        {
            auto& h = held[v][i];
            if (h.left < n)
            {
                if (ne < maxEvents) out[ne++] = { h.target, h.channel, juce::jmax (0, (int) h.left), (uint8_t) (0x80 | (h.channel - 1)), (uint8_t) h.note, 0 };
                h = held[v][--numHeld[v]];
            }
            else { h.left -= n; ++i; }
        }
    return ne;
}

juce::String Generative::toString() const
{
    juce::StringArray s;
    s.add ("v=1");
    s.add ("root=" + juce::String (root.load()));
    s.add ("scale=" + juce::String (scale.load()));
    s.add ("preset=" + presetName.removeCharacters (";="));
    for (int v = 0; v < numVoices; ++v)
    {
        const auto& vc = voice[v];
        const juce::String p = "v" + juce::String (v) + "_";
        s.add (p + "on=" + juce::String ((int) vc.on.load()));
        s.add (p + "kind=" + juce::String (vc.kind.load()));
        s.add (p + "target=" + juce::String (vc.target.load()));
        s.add (p + "ch=" + juce::String (vc.channel.load()));
        s.add (p + "rate=" + juce::String (vc.rate.load()));
        s.add (p + "oct=" + juce::String (vc.octave.load()));
        s.add (p + "gate=" + juce::String (vc.gate.load()));
        s.add (p + "vel=" + juce::String (vc.velocity.load()));
        for (int k = 0; k < numParams; ++k) s.add (p + "p" + juce::String (k) + "=" + juce::String (vc.param[k].load()));
        juce::String cells;
        for (auto& r : vc.cell) for (auto& c : r) cells << juce::String::toHexString ((int) juce::jmin<uint8_t> (15, c.load()));
        s.add (p + "cells=" + cells);
    }
    return s.joinIntoString (";");
}

void Generative::fromString (const juce::String& str)
{
    std::map<juce::String, juce::String> kv;
    for (auto& e : juce::StringArray::fromTokens (str, ";", ""))
        kv[e.upToFirstOccurrenceOf ("=", false, false)] = e.fromFirstOccurrenceOf ("=", false, false);
    if (! kv.count ("v")) return;
    auto num = [&] (const juce::String& k, double def) { auto it = kv.find (k); return it == kv.end() ? def : it->second.getDoubleValue(); };
    root = juce::jlimit (0, 11, (int) num ("root", 0));
    scale = juce::jlimit (0, numScales - 1, (int) num ("scale", 0));
    presetName = kv.count ("preset") ? kv["preset"] : juce::String();
    for (int v = 0; v < numVoices; ++v)
    {
        auto& vc = voice[v];
        const juce::String p = "v" + juce::String (v) + "_";
        if (! kv.count (p + "kind")) continue;
        vc.on = num (p + "on", 0) != 0;
        vc.kind = juce::jlimit (0, numKinds - 1, (int) num (p + "kind", 0));
        vc.target = juce::jlimit (0, numTargets - 1, (int) num (p + "target", 0));
        vc.channel = juce::jlimit (1, 16, (int) num (p + "ch", 1));
        vc.rate = juce::jlimit (0, numRates - 1, (int) num (p + "rate", 3));
        vc.octave = juce::jlimit (0, numOctaves - 1, (int) num (p + "oct", 3));
        vc.gate = (float) juce::jlimit (0.05, 1.0, num (p + "gate", 0.5));
        vc.velocity = (float) juce::jlimit (0.0, 1.0, num (p + "vel", 0.8));
        for (int k = 0; k < numParams; ++k) vc.param[k] = (float) juce::jlimit (0.0, 1.0, num (p + "p" + juce::String (k), defaultParam (vc.kind.load(), k)));
        const auto cells = kv[p + "cells"];
        if (cells.length() == rows * cols)
            for (int r = 0; r < rows; ++r)
                for (int c = 0; c < cols; ++c)
                    vc.cell[r][c] = (uint8_t) juce::jlimit (0, 8, cells.substring (r * cols + c, r * cols + c + 1).getHexValue32());
    }
}

#include "GenPresets.h"
#include "Library.h"
#include <initializer_list>

namespace
{
using G = Generative;

// settings as GEN shows them, back to its 0..1 knobs
float range (int x, int lo, int hi) { return (float) (x - lo) / (float) (hi - lo); }
float index (int i, int n) { return ((float) i + 0.5f) / (float) n; }

void reset (G& g, int root, int scale)
{
    g.root = root;
    g.scale = scale;
    for (int v = 0; v < G::numVoices; ++v) { g.setKind (v, G::kindEuclid); g.voice[v].on = false; g.voice[v].gate = 0.5f; g.voice[v].velocity = 0.8f; }
}

G::Voice& voice (G& g, int v, int kind, int target, int rate, int octave = 3)
{
    g.setKind (v, kind);
    auto& vc = g.voice[v];
    vc.target = target; vc.rate = rate; vc.octave = octave; vc.on = true; vc.channel = 1;
    return vc;
}

void lanes (G& g, int v, std::initializer_list<int> hits)
{
    int r = 0;
    for (auto& row : g.voice[v].cell) for (auto& c : row) c = 0;
    for (int h : hits) if (r < G::rows) g.voice[v].cell[r++][0] = (uint8_t) h;
}

void steps (G& g, int v, std::initializer_list<int> s)
{
    int c = 0;
    for (auto& row : g.voice[v].cell) for (auto& x : row) x = 0;
    for (int x : s) if (c < G::cols) g.voice[v].cell[0][c++] = (uint8_t) x;
}

void cells (G& g, int v, std::initializer_list<const char*> rowsTopDown)
{
    for (auto& row : g.voice[v].cell) for (auto& x : row) x = 0;
    int r = G::rows - 1;
    for (auto* line : rowsTopDown)
    {
        for (int c = 0; c < G::cols && line[c] != 0; ++c) g.voice[v].cell[r][c] = line[c] == 'x' ? 1 : 0;
        if (--r < 0) break;
    }
}

void params (G::Voice& vc, float a, float b, float c, float d) { vc.param[0] = a; vc.param[1] = b; vc.param[2] = c; vc.param[3] = d; }

const char* toussaint = "Rhythms from Godfried Toussaint's paper \"The Euclidean Algorithm Generates Traditional Musical Rhythms\" (2005)";
}

const std::vector<GenPreset>& genPresets()
{
    static const std::vector<GenPreset> list = {
        { "TRESILLO + CINQUILLO", toussaint, [] (G& g)
          {
              reset (g, 9, 1);   // A minor
              auto& d = voice (g, 0, G::kindEuclid, G::toC, 3);
              params (d, range (8, 4, 16), 0, 0, 0.05f);
              lanes (g, 0, { 3, 5, 2, 0, 1 });
              auto& m = voice (g, 1, G::kindShift, G::toA, 1);
              params (m, 0.0f, range (8, 2, 16), range (1, 1, 3), 0.0f);
              steps (g, 1, { 1, 0, 3, 0, 5, 4, 0, 3 });
          } },
        { "BOSSA + SAMBA", toussaint, [] (G& g)
          {
              reset (g, 2, 2);   // D dorian
              auto& d = voice (g, 0, G::kindEuclid, G::toC, 3);
              params (d, range (16, 4, 16), 0, range (2, 0, 7), 0.08f);
              lanes (g, 0, { 5, 7, 4, 3 });
              auto& a = voice (g, 2, G::kindArp, G::toB, 3);
              params (a, index (1, 7), index (2, 4), range (2, 1, 3), 0.3f);
              steps (g, 2, { 8, 2, 5, 3, 7, 2, 6, 3, 8, 2, 5, 4, 7, 3, 6, 2 });
              a.gate = 0.35f;
          } },
        { "WEST AFRICAN BELL (12/8)", toussaint, [] (G& g)
          {
              reset (g, 7, 5);   // G mixolydian
              auto& d = voice (g, 0, G::kindEuclid, G::toC, 2);    // 1/8T: twelve steps a bar
              params (d, range (12, 4, 16), 0, range (3, 0, 7), 0.05f);
              lanes (g, 0, { 7, 5, 4, 3 });
              auto& m = voice (g, 1, G::kindShift, G::toA, 2);
              params (m, 0.25f, range (12, 2, 16), range (2, 1, 3), 0.3f);
              steps (g, 1, { 1, 0, 0, 4, 0, 5, 0, 0, 6, 0, 5, 0 });
          } },
        { "BULGARIAN 7", toussaint, [] (G& g)
          {
              reset (g, 4, 3);   // E phrygian
              auto& d = voice (g, 0, G::kindEuclid, G::toC, 1);
              params (d, range (7, 4, 16), 0, range (1, 0, 7), 0.05f);
              lanes (g, 0, { 3, 4, 2 });
              auto& m = voice (g, 1, G::kindShift, G::toA, 1);
              params (m, 0.3f, range (7, 2, 16), range (1, 1, 3), 0.15f);
              steps (g, 1, { 1, 2, 4, 0, 5, 3, 2 });
          } },
        { "TURING MACHINE", "After Tom Whitwell's Turing Machine (Music Thing Modular): a looping random melody you lock or let drift", [] (G& g)
          {
              reset (g, 0, 8);   // C minor pentatonic
              auto& m = voice (g, 1, G::kindShift, G::toA, 3);
              params (m, 0.35f, range (8, 2, 16), range (2, 1, 3), 0.1f);
              g.randomise (1);
              auto& d = voice (g, 0, G::kindEuclid, G::toC, 3);
              params (d, 1.0f, 0, range (4, 0, 7), 0.0f);
              lanes (g, 0, { 4, 2, 8 });
          } },
        { "TWO LOOPS (AWAKE-ISH)", "After awake by tehn (monome norns): two loops of different lengths that drift against each other", [] (G& g)
          {
              reset (g, 5, 4);   // F lydian
              auto& a = voice (g, 1, G::kindShift, G::toA, 1);
              params (a, 0.12f, range (8, 2, 16), range (1, 1, 3), 0.25f);
              steps (g, 1, { 1, 3, 0, 5, 4, 0, 6, 0 });
              auto& b = voice (g, 3, G::kindShift, G::toA, 1, 4);
              params (b, 0.2f, range (5, 2, 16), range (1, 1, 3), 0.4f);
              steps (g, 3, { 5, 0, 3, 0, 8 });
              b.velocity = 0.6f;
          } },
        { "AIRPORT LOOPS", "After Brian Eno's tape-loop phasing (Music for Airports): slow loops of 11, 13 and 15 steps that line up differently every time", [] (G& g)
          {
              reset (g, 1, 7);   // C# major pentatonic
              const int lens[3] = { 11, 13, 15 };
              const int targets[3] = { G::toA, G::toB, G::toC };
              for (int i = 0; i < 3; ++i)
              {
                  auto& v = voice (g, i, G::kindShift, targets[i], 0, 2 + i % 2);
                  params (v, 0.0f, range (lens[i], 2, 16), range (2, 1, 3), 0.0f);
                  v.gate = 1.0f; v.velocity = 0.55f;
              }
              steps (g, 0, { 3, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0 });
              steps (g, 1, { 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 4, 0, 0 });
              steps (g, 2, { 0, 0, 7, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 0, 0 });
          } },
        { "FOUR ON THE FLOOR", "Kick on every beat, snare on 2 and 4, hats between, with a bassline that rewrites itself", [] (G& g)
          {
              reset (g, 0, 1);   // C minor
              auto& d = voice (g, 0, G::kindEuclid, G::toC, 3);
              params (d, 1.0f, 0, range (4, 0, 7), 0.1f);
              lanes (g, 0, { 4, 2, 8, 3, 5 });
              auto& b = voice (g, 1, G::kindShift, G::toA, 3, 1);
              params (b, 0.3f, range (16, 2, 16), range (1, 1, 3), 0.45f);
              steps (g, 1, { 1, 0, 1, 0, 0, 3, 0, 1, 0, 0, 5, 0, 1, 0, 4, 0 });
              b.gate = 0.3f;
              auto& a = voice (g, 2, G::kindArp, G::toB, 3);
              params (a, index (1, 7), index (3, 4), range (2, 1, 3), 0.25f);
              steps (g, 2, { 0, 0, 6, 0, 0, 0, 6, 0, 0, 0, 6, 0, 0, 3, 6, 0 });
          } },
        { "LIFE GARDEN", "John Conway's Game of Life on the grid, in the spirit of less concepts by dan derks (norns), which grows melodies from cellular automata", [] (G& g)
          {
              reset (g, 2, 4);   // D lydian
              auto& a = voice (g, 0, G::kindLife, G::toA, 1);
              params (a, index (2, 5), range (2, 1, 4), range (2, 1, 3), 0.35f);
              cells (g, 0, { "................", ".x..............", "..x.......xxx...", "xxx.............", "................", "......xx........", "......xx........", "................" });
              auto& b = voice (g, 3, G::kindLife, G::toB, 3, 4);
              params (b, index (3, 5), range (1, 1, 4), range (1, 1, 3), 0.2f);
              g.randomise (3);
              b.velocity = 0.6f;
          } },
        { "DRIFTING CHORDS", "Arpeggios whose chord root wanders through the key, one slow and one fast", [] (G& g)
          {
              reset (g, 10, 2);   // A# dorian
              auto& a = voice (g, 2, G::kindArp, G::toB, 3);
              params (a, index (2, 7), index (2, 4), range (2, 1, 3), 0.6f);
              steps (g, 2, { 8, 4, 6, 4, 8, 4, 6, 4, 8, 4, 6, 4, 8, 5, 7, 6 });
              auto& p = voice (g, 1, G::kindArp, G::toA, 0, 2);
              params (p, index (6, 7), index (3, 4), range (1, 1, 3), 0.6f);
              steps (g, 1, { 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8 });
              p.gate = 1.0f; p.velocity = 0.55f;
          } },
        { "POLYMETER", "Patterns of 16, 7 and 5 steps over the same clock: they meet again only every 560 steps", [] (G& g)
          {
              reset (g, 9, 0);   // A major
              auto& d = voice (g, 0, G::kindEuclid, G::toC, 3);
              params (d, 1.0f, 0, range (3, 0, 7), 0.0f);
              lanes (g, 0, { 4, 3, 6 });
              auto& m = voice (g, 1, G::kindShift, G::toA, 3);
              params (m, 0.0f, range (7, 2, 16), range (1, 1, 3), 0.0f);
              steps (g, 1, { 1, 3, 5, 0, 6, 5, 3 });
              auto& n = voice (g, 3, G::kindShift, G::toB, 3, 4);
              params (n, 0.0f, range (5, 2, 16), range (1, 1, 3), 0.0f);
              steps (g, 3, { 8, 0, 6, 0, 5 });
          } },
        { "WHOLE-TONE DREAM", "Whole-tone harmony with no home note: Life and a drifting arp floating over it", [] (G& g)
          {
              reset (g, 0, 9);
              auto& a = voice (g, 0, G::kindLife, G::toA, 1);
              params (a, index (1, 5), range (3, 1, 4), range (1, 1, 3), 0.4f);
              g.randomise (0);
              a.gate = 0.9f;
              auto& b = voice (g, 2, G::kindArp, G::toB, 4);
              params (b, index (0, 7), index (3, 4), range (3, 1, 3), 0.5f);
              steps (g, 2, { 6, 0, 3, 0, 6, 0, 3, 2, 6, 0, 3, 0, 6, 0, 4, 2 });
          } },
    };
    return list;
}

juce::File genPresetFolder() { auto f = Paths::root().getChildFile ("gen presets"); f.createDirectory(); return f; }

juce::StringArray userGenPresets()
{
    juce::StringArray names;
    for (auto& f : genPresetFolder().findChildFiles (juce::File::findFiles, false, "*.gen"))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

bool saveGenPreset (const Generative& g, const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    return clean.isNotEmpty() && genPresetFolder().getChildFile (clean + ".gen").replaceWithText (g.toString());
}

bool loadGenPreset (Generative& g, const juce::String& name)
{
    auto f = genPresetFolder().getChildFile (name + ".gen");
    if (! f.existsAsFile()) return false;
    g.fromString (f.loadFileAsString());
    return true;
}

bool deleteGenPreset (const juce::String& name) { return genPresetFolder().getChildFile (name + ".gen").deleteFile(); }

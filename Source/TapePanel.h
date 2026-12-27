#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "FourTrack.h"

// The 4-track, its own view in the app, drawn like a cassette portastudio: the tape deck on top
// (cassette window with turning reels, the counter, the transport keys, the click and the bounce),
// then four vertical channel strips (input, REC arm, HI / MID / LOW, PAN, a fader beside an LED meter,
// MUTE and SOLO) and a stereo master meter. Drawn at 1240 x 720 and scaled by the app like the FM-1s.
class TapePanel : public juce::Component, private juce::Timer
{
public:
    explicit TapePanel (FourTrack&);
    ~TapePanel() override;
    static constexpr int baseW = 1470, baseH = 720;

    std::function<juce::File()> recordingsFolder;    // where bounces go (Settings)
    std::function<double()> externalBpm;              // the BeatStep Pro's tempo when its clock runs, else 0
    std::function<void (const juce::String&)> onTitleChange;
    std::function<void (int fm, juce::Rectangle<int> area)> onShowFx;   // DAC and multi-FX of an input, printed onto the tape
    std::function<int()> numInputs;     // how many FM-1s run (1-3)
    std::function<void()> onMasterChange;
    std::function<void()> onWantsInput;     // channel 5 armed or monitored: open the interface's inputs
    void setTitle (const juce::String& t) { title = t; repaint(); }
    // tapes: each saved in its own folder under the recordings folder's "Tapes"
    std::function<void (const juce::File&)> onTapeChange;    // the tape now loaded (or none), for reopening at launch
    bool openTape (const juce::File& fm1tape);
    juce::File getTapeFile() const { return tapeFile; }
    // on quit without an answer (a system shutdown): nothing recorded is lost, unless "Don't Save" was chosen
    void saveIfDirty() { if (! discarded && tape.isDirty() && tape.getLongest() > 0) saveTape (tapeFile); }
    bool needsSaving() const { return tape.isDirty() && tape.getLongest() > 0; }
    // asks Save / Don't Save / Cancel when the tape has recording that isn't saved (a name too, for a
    // new tape), then does `then` unless cancelled
    void whenSafe (std::function<void()> then);
    bool discarded = false;
    juce::String getTitle() const { return title; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void bounce (bool stems);
    void drawDeck (juce::Graphics&);
    void drawReel (juce::Graphics&, juce::Point<float> c, float mm, float packR, float angle);
    void drawStrip (juce::Graphics&, int t);
    void drawMeter (juce::Graphics&, juce::Rectangle<float>, float level);
    void drawKey (juce::Graphics&, juce::Rectangle<int>, const juce::String&, bool down, juce::Colour led);

    // the deck
    juce::Rectangle<int> deckArea() const      { return { 20, 16, 1430, 234 }; }
    juce::Rectangle<int> cassette() const       { return { 40, 28, 372, 214 }; }                // the well with its door
    juce::Rectangle<int> counterArea() const    { return { 440, 36, 694, 90 }; }
    juce::Rectangle<int> flipArea() const       { return { 912, 140, 110, 80 }; }               // turn the cassette over
    juce::Rectangle<int> waveArea() const       { return { 664, 44, 462, 56 }; }                // the master's waveform, right of the time
    juce::Rectangle<int> key (int i) const      { return { 440 + i * 118, 140, 110, 80 }; }     // return, stop, play, rec
    juce::Rectangle<int> clickArea() const      { return { 1166, 40, 116, 28 }; }
    juce::Rectangle<int> bpmArea() const        { return { 1288, 40, 140, 28 }; }
    juce::Rectangle<int> bounceArea() const     { return { 1166, 74, 100, 28 }; }
    juce::Rectangle<int> printArea() const      { return { 1270, 74, 88, 28 }; }
    juce::Rectangle<int> tapeMenuArea() const   { return { 1362, 74, 66, 28 }; }
    juce::Rectangle<int> limiterArea() const    { return { 1220, 680, 84, 22 }; }
    juce::Rectangle<int> fxArea (int i) const
    {
        const int n = inputs(), w = (262 - (n - 1) * 6) / n;
        return { 1166 + i * (w + 6), 108, w, 28 };
    }

    // the strips, laid out like a portastudio's channel: TRIM, the INPUT and MODE switches, EQ, PAN,
    // REC / MUTE / SOLO and the fader in its well beside the meter
    juce::Rectangle<int> strip (int t) const    { return { 20 + t * 230, 262, 222, 446 }; }
    juce::Rectangle<int> masterArea() const     { return { 1180, 262, 270, 446 }; }
    juce::Rectangle<int> srcSlot (int t) const  { auto r = strip (t); return { r.getX() + 76, r.getY() + 100, 126, 18 }; }
    juce::Rectangle<int> modeSlot (int t) const { auto r = strip (t); return { r.getX() + 76, r.getY() + 146, 126, 18 }; }
    int inputs() const { return numInputs ? juce::jlimit (1, 3, numInputs()) : 2; }
    // the INPUT switch's positions: A B A+B, or A B C ALL with three FM-1s
    std::vector<int> srcPositions() const { return inputs() == 3 ? std::vector<int> { 0, 1, 3, 2 } : std::vector<int> { 0, 1, 2 }; }
    // channel 5 takes the interface: IN 1 / IN 2, and MONO / STEREO (1 left, 2 right)
    std::vector<int> srcPositionsFor (int t) const { return t == FourTrack::inputTrack ? std::vector<int> { FourTrack::fromIn1, FourTrack::fromIn2 } : srcPositions(); }
    int modeCount (int t) const { return t == FourTrack::inputTrack ? 2 : 3; }
    juce::Rectangle<int> srcButton (int t, int s) const  { auto r = srcSlot (t); const int w = r.getWidth() / (int) srcPositionsFor (t).size(); return { r.getX() + s * w, r.getY() - 18, w, 38 }; }
    juce::Rectangle<int> modeButton (int t, int s) const { auto r = modeSlot (t); const int w = r.getWidth() / modeCount (t); return { r.getX() + s * w, r.getY() - 18, w, 38 }; }
    juce::Rectangle<int> monitorArea() const   { auto r = strip (FourTrack::inputTrack); return { r.getX() + 80, r.getY() + 46, 100, 22 }; }
    juce::Rectangle<int> armArea (int t) const  { auto r = strip (t); return { r.getX() + 112, r.getY() + 184, 98, 22 }; }
    juce::Rectangle<int> muteArea (int t) const { auto r = strip (t); return { r.getX() + 112, r.getY() + 210, 47, 22 }; }
    juce::Rectangle<int> soloArea (int t) const { auto r = strip (t); return { r.getX() + 163, r.getY() + 210, 47, 22 }; }
    juce::Rectangle<int> faderWell (int t) const { auto r = strip (t); return { r.getX() + 108, r.getY() + 240, 106, 198 }; }
    juce::Rectangle<int> meterArea (int t) const { auto r = strip (t); return { r.getX() + 192, r.getY() + 254, 12, 170 }; }
    void setMode (int t, int which);    // 0 stereo, 1 mono, 2 the L / R pair with its neighbour
    void setSource (int t, int s);
    void drawSwitch (juce::Graphics&, juce::Rectangle<int> slot, const char* const* names, int count, int pos);
    void drawButton (juce::Graphics&, juce::Rectangle<int>, const juce::String&, bool on, juce::Colour led);

    FourTrack& tape;
    struct Strip { juce::Slider trim, hi, mid, low, pan, vol; };
    std::array<Strip, FourTrack::numTracks> strips;
    juce::Slider wowKnob, flutterKnob, hissKnob, pitchKnob, satKnob, speedKnob;      // the transport's character, in the master section
    std::unique_ptr<juce::LookAndFeel_V4> knobLook, faderLook;
    float meter[FourTrack::numTracks] {}, master[2] {};
    float reelAngle = 0;
    juce::Image cassetteImage;
    juce::Typeface::Ptr marker;
    juce::String title { "FM-1 native sessions" };
    juce::TextEditor titleEditor;
    juce::Rectangle<float> casRect() const;
    juce::Rectangle<float> titleArea() const;     // the label's writing lines
    void editTitle();
    void commitTitle();
    juce::File tapesFolder() const;
    juce::String metaXml() const;
    void applyMeta (const juce::String&);
    void showTapeMenu();
    void saveTape (juce::File target);
    juce::File tapeFile;
    // the takes library: every pass recorded, and whatever is erased or bounced over, as WAVs in the
    // tape folder's "Misc. Project Recordings"
    void archive (int t, const juce::String& what);
    bool wasRecording = false;
    int recordedMask = 0;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String status;
    std::atomic<bool> bouncing { false };
    juce::File lastBounce;
    double bpmAtDrag = 0;
    bool followBsp = true;
    int keyHeld = -1;
    // the knob or fader that Up / Down turn: click one to pick it
    juce::Slider* selected = nullptr;
    std::vector<juce::Slider*> allSliders();
    std::vector<float> wave;
    bool scrubbing = false;
    void scrubTo (int x);
    void print();
    void undoPrint();
    juce::String metaBeforePrint;
};

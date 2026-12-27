#include "GenPanel.h"
#include "GenPresets.h"

namespace
{
const juce::Colour body { 0xff2b2a28 }, unlit { 0xff3a3936 }, lit { 0xffffb347 };

void styleCombo (juce::ComboBox& b)
{
    b.setColour (juce::ComboBox::backgroundColourId, Theme::paper);
    b.setColour (juce::ComboBox::textColourId, Theme::ink);
    b.setColour (juce::ComboBox::outlineColourId, Theme::ink);
    b.setColour (juce::ComboBox::arrowColourId, Theme::ink);
}
void styleButton (juce::TextButton& b)
{
    b.setColour (juce::TextButton::buttonColourId, Theme::paper);
    b.setColour (juce::TextButton::textColourOffId, Theme::ink);
    b.setColour (juce::ComboBox::outlineColourId, Theme::ink);
}
}

GenPanel::GenPanel (Generative& g) : gen (g)
{
    for (int n = 0; n < 12; ++n) key.addItem (Generative::noteName (n), n + 1);
    for (int s = 0; s < Generative::numScales; ++s) scale.addItem (Generative::scaleName (s), s + 1);
    for (int k = 0; k < Generative::numKinds; ++k) kind.addItem (Generative::kindName (k), k + 1);
    for (int t = 0; t < Generative::numTargets; ++t) target.addItem (Generative::targetName (t), t + 1);
    for (int c = 1; c <= 16; ++c) channel.addItem ("CH " + juce::String (c), c);
    for (int r = 0; r < Generative::numRates; ++r) rate.addItem (Generative::rateName (r), r + 1);
    for (int o = 0; o < Generative::numOctaves; ++o) octave.addItem ("C" + juce::String (o + 1), o + 1);
    for (auto* b : { &key, &scale, &kind, &target, &channel, &rate, &octave }) { styleCombo (*b); addAndMakeVisible (*b); }
    key.onChange = [this] { gen.root = key.getSelectedId() - 1; changed(); };
    scale.onChange = [this] { gen.scale = scale.getSelectedId() - 1; changed(); };
    kind.onChange = [this]
    {
        const int k = kind.getSelectedId() - 1;
        if (k < 0 || k == gen.voice[selected].kind.load()) return;
        gen.setKind (selected, k);
        showVoice();
        changed();
    };
    target.onChange = [this] { gen.voice[selected].target = target.getSelectedId() - 1; showVoice(); changed(); };
    channel.onChange = [this] { gen.voice[selected].channel = channel.getSelectedId(); changed(); };
    rate.onChange = [this] { gen.voice[selected].rate = rate.getSelectedId() - 1; changed(); };
    octave.onChange = [this] { gen.voice[selected].octave = octave.getSelectedId() - 1; changed(); };

    for (auto* b : { &randomBtn, &clearBtn }) { styleButton (*b); addAndMakeVisible (*b); }
    randomBtn.onClick = [this] { gen.randomise (selected); changed(); repaint(); };
    clearBtn.onClick = [this] { gen.clear (selected); changed(); repaint(); };

    for (int k = 0; k < Generative::numParams + 2; ++k)
    {
        auto& s = knob[k];
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setRange (k == Generative::numParams ? 0.05 : 0.0, 1.0, 0.0);
        s.setLookAndFeel (&look);
        s.onValueChange = [this, k]
        {
            auto& vc = gen.voice[selected];
            const float v = (float) knob[k].getValue();
            if (k < Generative::numParams) vc.param[k] = v;
            else if (k == Generative::numParams) vc.gate = v;
            else vc.velocity = v;
            repaint();
            changed();
        };
        addAndMakeVisible (s);
    }
    setWantsKeyboardFocus (true);
    setSize (baseW, baseH);
    select (0);
    startTimerHz (30);
}

GenPanel::~GenPanel()
{
    for (auto& k : knob) k.setLookAndFeel (nullptr);
}

void GenPanel::select (int v)
{
    selected = juce::jlimit (0, Generative::numVoices - 1, v);
    showVoice();
}

void GenPanel::showVoice()
{
    const auto& vc = gen.voice[selected];
    const auto n = juce::dontSendNotification;
    key.setSelectedId (gen.root.load() + 1, n);
    scale.setSelectedId (gen.scale.load() + 1, n);
    kind.setSelectedId (vc.kind.load() + 1, n);
    target.setSelectedId (vc.target.load() + 1, n);
    channel.setSelectedId (vc.channel.load(), n);
    channel.setVisible (vc.target.load() == Generative::toMidi);
    rate.setSelectedId (vc.rate.load() + 1, n);
    octave.setSelectedId (vc.octave.load() + 1, n);
    // EUCLID on C plays the drum keys, so its octave doesn't matter there
    octave.setEnabled (! (vc.kind.load() == Generative::kindEuclid && vc.target.load() == Generative::toC));
    for (int k = 0; k < Generative::numParams; ++k)
    {
        knob[k].setValue (vc.param[k].load(), n);
        knob[k].setDoubleClickReturnValue (true, Generative::defaultParam (vc.kind.load(), k));
    }
    knob[Generative::numParams].setValue (vc.gate.load(), n);
    knob[Generative::numParams].setDoubleClickReturnValue (true, 0.5);
    knob[Generative::numParams + 1].setValue (vc.velocity.load(), n);
    knob[Generative::numParams + 1].setDoubleClickReturnValue (true, 0.8);
    repaint();
}

void GenPanel::resized()
{
    key.setBounds (gx + 470, 34, 70, 26);
    scale.setBounds (gx + 548, 34, 150, 26);
    const int y = gy + Generative::rows * pitch + 22;   // the settings row, under the grid
    kind.setBounds (gx - 14, y + 18, 110, 26);
    target.setBounds (gx + 104, y + 18, 110, 26);
    rate.setBounds (gx + 222, y + 18, 80, 26);
    octave.setBounds (gx + 310, y + 18, 70, 26);
    channel.setBounds (gx + 104, y + 52, 110, 26);
    randomBtn.setBounds (gx + 222, y + 52, 80, 26);
    clearBtn.setBounds (gx + 310, y + 52, 70, 26);
    for (int k = 0; k < Generative::numParams + 2; ++k)
        knob[k].setBounds (gx + 410 + k * 82 + (k >= Generative::numParams ? 24 : 0), y + 10, 50, 50);
}

bool GenPanel::cellAt (juce::Point<int> p, int& row, int& col) const
{
    const int c = (p.x - gx) / pitch, r = (p.y - gy) / pitch;
    if (p.x < gx || p.y < gy || c >= Generative::cols || r >= Generative::rows) return false;
    col = c;
    row = Generative::rows - 1 - r;   // row 0 at the bottom
    return true;
}

void GenPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    grabKeyboardFocus();
    if (presetBox().contains (p)) { showPresetMenu(); return; }
    if (prevBox().contains (p)) { stepPreset (-1); return; }
    if (nextBox().contains (p)) { stepPreset (1); return; }
    if (saveBox().contains (p)) { savePreset(); return; }
    for (int v = 0; v < Generative::numVoices; ++v)
    {
        if (lamp (v).expanded (6).contains (p))
        {
            gen.voice[v].on = ! gen.voice[v].on.load();
            select (v);
            changed();
            return;
        }
        if (card (v).contains (p)) { select (v); return; }
    }
    int r, c;
    if (cellAt (p, r, c))
    {
        gen.cellClicked (selected, r, c);
        dragRow = r; dragCol = c;
        changed();
        repaint();
    }
}

void GenPanel::mouseDrag (const juce::MouseEvent& e)
{
    // drawing across the grid: LIFE cells and the step kinds' columns, one cell at a time
    int r, c;
    if (! cellAt (e.getPosition(), r, c) || (r == dragRow && c == dragCol)) return;
    const int k = gen.voice[selected].kind.load();
    if (k == Generative::kindEuclid) return;
    if (k != Generative::kindLife && c == dragCol) return;
    gen.cellClicked (selected, r, c);
    dragRow = r; dragCol = c;
    changed();
    repaint();
}

bool GenPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::upKey)   { stepPreset (-1); return true; }
    if (k == juce::KeyPress::downKey) { stepPreset (1); return true; }
    return false;
}

void GenPanel::loadPreset (int index)
{
    const auto& built = genPresets();
    const auto user = userGenPresets();
    if (index < (int) built.size())
    {
        built[(size_t) index].apply (gen);
        gen.presetName = built[(size_t) index].name;
    }
    else if (index - (int) built.size() < user.size())
    {
        const auto name = user[index - (int) built.size()];
        loadGenPreset (gen, name);
        gen.presetName = name;
    }
    else return;
    select (selected);
    changed();
    repaint();
}

void GenPanel::stepPreset (int dir)
{
    const auto& built = genPresets();
    const auto user = userGenPresets();
    const int total = (int) built.size() + user.size();
    int at = -1;
    for (int i = 0; i < (int) built.size(); ++i) if (gen.presetName == built[(size_t) i].name) at = i;
    if (at < 0 && user.contains (gen.presetName)) at = (int) built.size() + user.indexOf (gen.presetName);
    loadPreset (juce::jlimit (0, total - 1, at < 0 ? 0 : at + dir));
}

juce::String GenPanel::presetCredit() const
{
    for (auto& p : genPresets()) if (gen.presetName == p.name) return p.credit;
    return userGenPresets().contains (gen.presetName) ? juce::String ("YOUR PRESET") : juce::String();
}

void GenPanel::showPresetMenu()
{
    juce::PopupMenu m;
    const auto& built = genPresets();
    const auto user = userGenPresets();
    m.addSectionHeader ("READY-MADE");
    for (int i = 0; i < (int) built.size(); ++i) m.addItem (1 + i, built[(size_t) i].name, true, gen.presetName == built[(size_t) i].name);
    m.addSectionHeader ("YOURS");
    if (user.isEmpty()) m.addItem (-1, "(SAVE ONE WITH SAVE)", false);
    for (int i = 0; i < user.size(); ++i) m.addItem (1 + (int) built.size() + i, user[i], true, gen.presetName == user[i]);
    if (user.contains (gen.presetName))
    {
        m.addSeparator();
        m.addItem (9000, "Delete \"" + gen.presetName + "\"");
    }
    m.addItem (9001, "Show the presets folder");
    juce::Component::SafePointer<GenPanel> self (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (presetBox())), [self] (int r)
    {
        if (self == nullptr || r == 0) return;
        if (r == 9000) { deleteGenPreset (self->gen.presetName); self->gen.presetName = {}; self->changed(); self->repaint(); }
        else if (r == 9001) genPresetFolder().startAsProcess();
        else self->loadPreset (r - 1);
    });
}

void GenPanel::savePreset()
{
    saveWindow = std::make_unique<juce::AlertWindow> ("Save GEN preset", "A name for it (the key, the scale and all four voices are saved):", juce::MessageBoxIconType::NoIcon);
    const bool mine = userGenPresets().contains (gen.presetName);
    saveWindow->addTextEditor ("name", mine ? gen.presetName : juce::String ("My preset"));
    saveWindow->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<GenPanel> self (this);
    saveWindow->enterModalState (true, juce::ModalCallbackFunction::create ([self] (int r)
    {
        if (self == nullptr || self->saveWindow == nullptr) return;
        const auto name = juce::File::createLegalFileName (self->saveWindow->getTextEditorContents ("name").trim());
        if (r == 1 && name.isNotEmpty() && saveGenPreset (self->gen, name))
        {
            self->gen.presetName = name;
            self->changed();
        }
        self->saveWindow.reset();
        self->repaint();
    }), false);
}

void GenPanel::timerCallback()
{
    // follow changes made by the voices themselves (LIFE, MUTATE) and settings loaded elsewhere
    const auto& vc = gen.voice[selected];
    if (! kind.isPopupActive() && kind.getSelectedId() != vc.kind.load() + 1) showVoice();
    repaint();
}

void GenPanel::paint (juce::Graphics& g)
{
    g.fillAll (Theme::paper);
    g.setColour (Theme::ink);
    g.drawRect (getLocalBounds().toFloat(), 1.5f);

    // header: the preset, and the key
    g.setFont (Theme::mono (28.0f, true));
    g.drawText ("GEN", 20, 24, 80, 40, juce::Justification::left);
    {
        auto b = presetBox();
        g.setColour (Theme::ink);
        g.drawRect (b.toFloat(), 1.5f);
        g.setFont (Theme::mono (14.0f, true));
        g.drawText (gen.presetName.isEmpty() ? juce::String ("PRESETS") : gen.presetName.toUpperCase(), b.reduced (10, 0).withTrimmedRight (16), juce::Justification::centredLeft, true);
        juce::Path tri;
        const float x = (float) b.getRight() - 16, y = (float) b.getCentreY();
        tri.addTriangle (x - 5, y - 3, x + 5, y - 3, x, y + 3);
        g.fillPath (tri);
        auto arrow = [&] (juce::Rectangle<int> r, bool left)
        {
            g.drawRect (r.toFloat(), 1.5f);
            juce::Path p;
            const float cx = (float) r.getCentreX(), cy = (float) r.getCentreY();
            if (left) p.addTriangle (cx + 4, cy - 6, cx + 4, cy + 6, cx - 5, cy);
            else      p.addTriangle (cx - 4, cy - 6, cx - 4, cy + 6, cx + 5, cy);
            g.fillPath (p);
        };
        arrow (prevBox(), true);
        arrow (nextBox(), false);
        g.drawRect (saveBox().toFloat(), 1.5f);
        g.drawText ("SAVE", saveBox(), juce::Justification::centred);
        g.setFont (Theme::mono (10.5f));
        g.setColour (Theme::ink.withAlpha (0.8f));
        const auto credit = presetCredit();
        g.drawFittedText (credit.isNotEmpty() ? credit.toUpperCase() : juce::String ("PICK A PRESET, OR CLICK THE GRID. UP AND DOWN STEP THROUGH THE PRESETS."),
                          100, 60, 700, 26, juce::Justification::topLeft, 2);
    }
    g.setFont (Theme::mono (11.0f));
    g.setColour (Theme::ink.withAlpha (0.8f));
    g.drawText ("KEY", gx + 470, 18, 60, 14, juce::Justification::left);
    g.drawText ("SCALE", gx + 548, 18, 80, 14, juce::Justification::left);
    if (transportText)
    {
        g.setColour (Theme::ink);
        g.setFont (Theme::mono (12.0f, true));
        g.drawText (transportText(), 700, baseH - 36, 526, 20, juce::Justification::right);
    }

    // the voices
    for (int v = 0; v < Generative::numVoices; ++v)
    {
        const auto& vc = gen.voice[v];
        auto r = card (v).toFloat();
        const bool sel = v == selected, on = vc.on.load();
        g.setColour (sel ? juce::Colour (0xffe9e6df) : Theme::paper);
        g.fillRoundedRectangle (r, 8);
        g.setColour (Theme::ink);
        g.drawRoundedRectangle (r, 8, sel ? 3.0f : 1.2f);
        g.setFont (Theme::mono (11.0f));
        g.setColour (Theme::ink.withAlpha (0.8f));
        g.drawText ("VOICE " + juce::String (v + 1), (int) r.getX() + 14, (int) r.getY() + 10, 120, 14, juce::Justification::left);
        g.setColour (Theme::ink);
        g.setFont (Theme::mono (22.0f, true));
        g.drawText (Generative::kindName (vc.kind.load()), (int) r.getX() + 14, (int) r.getY() + 26, 200, 28, juce::Justification::left);
        g.setFont (Theme::mono (12.0f));
        juce::String to = juce::String ("TO ") + Generative::targetName (vc.target.load());
        if (vc.target.load() == Generative::toMidi) to << " CH " << vc.channel.load();
        g.drawText (to, (int) r.getX() + 14, (int) r.getY() + 60, 260, 16, juce::Justification::left);
        g.setColour (Theme::ink.withAlpha (0.8f));
        g.drawText (juce::String (Generative::rateName (vc.rate.load())) + "  " + Generative::scaleName (gen.scale.load()),
                    (int) r.getX() + 14, (int) r.getY() + 78, 260, 16, juce::Justification::left);
        // its ON lamp
        auto l = lamp (v).toFloat();
        g.setColour (on ? Theme::orange : juce::Colour (0xffe9e6df));
        g.fillRoundedRectangle (l, 6);
        g.setColour (Theme::ink);
        g.drawRoundedRectangle (l, 6, 1.2f);
        g.setColour (on ? juce::Colours::white : Theme::ink);
        g.setFont (Theme::mono (10.0f, true));
        g.drawText (on ? "ON" : "OFF", l.toNearestInt(), juce::Justification::centred);
        // its steps, and where it is
        const int len = gen.length (v), step = vc.shownStep.load();
        for (int c = 0; c < Generative::cols; ++c)
        {
            auto d = juce::Rectangle<float> (r.getX() + 14 + c * 16.0f, r.getBottom() - 28, 11, 11);
            g.setColour (c >= len ? Theme::ink.withAlpha (0.06f) : c == step && on ? Theme::orange : Theme::ink.withAlpha (0.18f));
            g.fillRoundedRectangle (d, 2);
        }
    }

    // the grid, in its box
    {
        auto box = gridArea().toFloat();
        g.setColour (Theme::ink.withAlpha (0.25f));
        g.fillRoundedRectangle (box.translated (0, 4), 14);
        g.setColour (body);
        g.fillRoundedRectangle (box, 14);
        const auto& vc = gen.voice[selected];
        const int k = vc.kind.load(), len = gen.length (selected);
        const int step = vc.on.load() ? vc.shownStep.load() : -1;
        const uint32_t sounded = vc.shownRows.load();
        for (int c = 0; c < Generative::cols; ++c)
            for (int row = 0; row < Generative::rows; ++row)
            {
                float level = 0.0f;     // 0 dark .. 1 brightest
                bool marker = false;
                const bool inLoop = c < len;
                switch (k)
                {
                    case Generative::kindEuclid:
                    {
                        const int pulses = vc.cell[row][0].load();
                        if (inLoop) level = gen.euclidHit (selected, row, c) ? 0.5f : 0.06f;
                        marker = pulses > 0 && c == pulses - 1;
                        break;
                    }
                    case Generative::kindShift:
                    {
                        const int s = vc.cell[0][c].load();
                        if (inLoop) level = s > 0 && row == s - 1 ? 0.6f : s > 0 && row < s - 1 ? 0.12f : 0.03f;
                        break;
                    }
                    case Generative::kindLife:
                        level = vc.cell[row][c].load() ? 0.5f : 0.03f;
                        break;
                    case Generative::kindArp:
                    {
                        const int h = vc.cell[0][c].load();
                        level = row < h ? 0.1f + 0.05f * row : 0.03f;
                        break;
                    }
                    default: break;
                }
                if (c == step)
                {
                    level += 0.12f;
                    const bool hit = (sounded >> row) & 1u;
                    if (hit && (k != Generative::kindArp)) level = 1.0f;
                    if (k == Generative::kindArp && sounded != 0 && row == vc.cell[0][c].load() - 1) level = 1.0f;
                }
                auto cr = juce::Rectangle<float> ((float) (gx + c * pitch), (float) (gy + (Generative::rows - 1 - row) * pitch), (float) cell, (float) cell);
                g.setColour (unlit);
                g.fillRoundedRectangle (cr, 6);
                if (level > 0.0f)
                {
                    g.setColour (lit.withAlpha (juce::jlimit (0.0f, 1.0f, level)));
                    g.fillRoundedRectangle (cr, 6);
                }
                if (level >= 1.0f)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.35f));
                    g.fillRoundedRectangle (cr.reduced (10), 4);
                }
                if (marker)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.8f));
                    g.drawRoundedRectangle (cr.reduced (2), 5, 2.0f);
                }
            }
    }

    // what clicking does, for this kind
    const int y = gy + Generative::rows * pitch + 22;
    g.setColour (Theme::ink.withAlpha (0.8f));
    g.setFont (Theme::mono (10.0f));
    g.drawText ("KIND", gx - 14, y + 2, 100, 14, juce::Justification::left);
    g.drawText ("PLAYS", gx + 104, y + 2, 100, 14, juce::Justification::left);
    g.drawText ("RATE", gx + 222, y + 2, 80, 14, juce::Justification::left);
    g.drawText ("OCTAVE", gx + 310, y + 2, 80, 14, juce::Justification::left);
    static const char* help[] = {
        "EACH ROW IS A LANE: CLICK A COLUMN TO SET ITS HITS (THE OUTLINED CELL). ON FM-1 C THE LANES ARE ITS DRUM KEYS.",
        "CLICK A COLUMN TO SET THAT STEP'S NOTE, OR THE LIT CELL AGAIN FOR A REST. CHANGE REWRITES STEPS AS IT PLAYS.",
        "CLICK OR DRAG TO PLANT CELLS. EACH STEP PLAYS THE LIVE CELLS IN ITS COLUMN; THE GRID EVOLVES AS IT GOES.",
        "EACH COLUMN'S HEIGHT IS THE CHANCE THAT STEP PLAYS THE NEXT NOTE OF THE CHORD. DRIFT MOVES THE CHORD.",
    };
    g.setFont (Theme::mono (10.5f));
    g.drawFittedText (help[juce::jlimit (0, 3, gen.voice[selected].kind.load())], 20, baseH - 40, 670, 28, juce::Justification::centredLeft, 2);

    const int kd = gen.voice[selected].kind.load();
    for (int k = 0; k < Generative::numParams + 2; ++k)
    {
        auto b = knob[k].getBounds();
        const float v = (float) knob[k].getValue();
        const juce::String name = k < Generative::numParams ? Generative::paramName (kd, k) : k == Generative::numParams ? "GATE" : "VEL";
        const juce::String val = k < Generative::numParams ? Generative::paramValue (kd, k, v) : juce::String (juce::roundToInt (v * 100.0f)) + "%";
        g.setColour (Theme::ink);
        g.setFont (Theme::mono (10.0f, true));
        g.drawText (name, b.getX() - 18, b.getBottom() + 2, b.getWidth() + 36, 13, juce::Justification::centred);
        g.setFont (Theme::mono (9.0f));
        g.setColour (Theme::ink.withAlpha (knob[k].isMouseOverOrDragging() ? 1.0f : 0.55f));
        g.drawText (val, b.getX() - 22, b.getBottom() + 15, b.getWidth() + 44, 12, juce::Justification::centred);
    }
    if (kd == Generative::kindLife)
    {
        g.setColour (Theme::ink.withAlpha (0.8f));
        g.setFont (Theme::mono (10.0f));
        g.drawText ("GENERATION " + juce::String (gen.voice[selected].generation.load()), 900, 68, 326, 14, juce::Justification::right);
    }
}

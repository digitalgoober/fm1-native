#include "PanelComponent.h"
#include "Theme.h"
#include "Skins.h"

namespace
{
    // the computer keyboard as a piano, two rows like most DAWs: A W S E D F T G Y H U J K O L P ; '
    const char* typingRow = "awsedftgyhujkolp;'";
    constexpr int typingFirst = 7;   // 'a' plays C4, key 7 from F3
    int ccTargetFor (int role) { return role < 0 ? FM1Processor::ccMaster : role; }
}

PanelComponent::PanelComponent (FM1Processor& p) : proc (p)
{
    setSize (width, height);
    setWantsKeyboardFocus (true);
    pixels.assign ((size_t) (fwScreenSize * fwScreenSize), 0);

    knobs = { { { 75, 85 }, "MASTER", -1 }, { { 170, 85 }, "SELECT", FWE_SELECT },
              { { 73, 180 }, "PRESETS", FWE_PRESET }, { { 168, 180 }, "ALGORITHM", FWE_ALGO } };
    const char* kl[] = { "KNOB1", "KNOB2", "KNOB3", "KNOB4" };
    for (int i = 0; i < 4; ++i)
        knobs.push_back ({ { 552.0f + i * 94.0f, 85.0f }, kl[i], FWE_K1 + i });

    buttons.push_back ({ { 58, 236, 62, 30 }, "OCT-", FWB_OCTDN });
    buttons.push_back ({ { 126, 236, 62, 30 }, "OCT+", FWB_OCTUP });
    const char* bl[] = { "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY\nSTOP", "REC" };
    for (int i = 0; i < 12; ++i)
        buttons.push_back ({ { 528.0f + (float) (i % 6) * 55.0f, 161.0f + (float) (i / 6) * 56.0f, 46, 44 }, bl[i], i });

    // the keybed: 16 white keys and 11 black ones, F3 .. G5; the black keys carry the shift labels
    const int whites[] = { 0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26 };
    for (int i = 0; i < 16; ++i)
        keys.push_back ({ { 48.0f + (float) i * 50.2f, 408, 44, 88 }, whites[i], nullptr });
    const int blacks[] = { 1, 3, 5, 8, 10, 13, 15, 17, 20, 22 };
    const float bx[] = { 95, 145, 195, 295, 345, 445, 495, 545, 645, 695 };
    const char* bt[] = { "OP1", "OP2", "OP3", "OP4", "OP5", "OP6", "PIT", "GLO", "MONO", "POLY" };
    for (int i = 0; i < 10; ++i)
        keys.push_back ({ { bx[i] - 22.0f, 318, 44, 86 }, blacks[i], bt[i] });
    keys.push_back ({ { 773, 318, 44, 76 }, 25, nullptr });

    startTimerHz (60);
}

PanelComponent::~PanelComponent()
{
    proc.setButtons (0);
    proc.setKeys (0);
}

//==============================================================================
void PanelComponent::timerCallback()
{
    bool dirty = false;
    if (proc.copyScreen (pixels.data(), serial))
    {
        // RGB565, high byte first, as the FM-1's panel takes it
        juce::Image::BitmapData bd (screen, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < fwScreenSize; ++y)
            for (int x = 0; x < fwScreenSize; ++x)
            {
                auto v = pixels[(size_t) (y * fwScreenSize + x)];
                v = (uint16_t) ((v >> 8) | (v << 8));
                auto r = (uint8_t) (((v >> 11) & 31) * 255 / 31), g = (uint8_t) (((v >> 5) & 63) * 255 / 63), b = (uint8_t) ((v & 31) * 255 / 31);
                bd.setPixelColour (x, y, juce::Colour (r, g, b));
            }
        repaint (screenX, screenY, fwScreenSize, fwScreenSize);
    }
    if (auto l = proc.getLit(); l != shownLit) { shownLit = l; dirty = true; }
    if (auto k = proc.getKeysHeld(); k != shownKeys) { shownKeys = k; dirty = true; }
    if (auto m = proc.params.getRawParameterValue ("master")->load(); m != masterShown) { masterShown = m; dirty = true; }
    if (auto l = proc.getLearnTarget(); l != learnShown || l >= 0) { learnShown = l; dirty = true; }
    for (int r = 0; r < FWE_N; ++r)
        if (auto t = proc.getEncoderTurns (r); t != turnsShown[(size_t) r]) { turnsShown[(size_t) r] = t; dirty = true; }
    if (dirty)
        repaint();
}

//==============================================================================
void PanelComponent::drawKnob (juce::Graphics& g, const Knob& k, float angle)
{
    if (learnShown == ccTargetFor (k.role))
    {
        // waiting for a controller knob: a pulsing white ring
        const float a = 0.45f + 0.35f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.008f);
        g.setColour (juce::Colours::white.withAlpha (a));
        g.drawEllipse (juce::Rectangle<float> (50, 50).withCentre (k.c), 2.5f);
    }
    g.setColour (pal.bodyInk);
    g.setFont (Theme::mono (12.0f));
    g.drawText (k.label, juce::Rectangle<float> (k.c.x - 50, k.c.y - 42, 100, 16), juce::Justification::centred);

    if (learnMode)
    {
        // which CC turns this knob
        const int cc = proc.getCc (ccTargetFor (k.role));
        auto tag = juce::Rectangle<float> (k.c.x - 28, k.c.y + 24, 56, 16);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (tag, 4.0f);
        g.setColour (juce::Colours::white);
        g.setFont (Theme::mono (10.0f, true));
        g.drawText (cc >= 0 ? "CC " + juce::String (cc) : juce::String ("--"), tag, juce::Justification::centred);
    }
    auto r = juce::Rectangle<float> (38, 38).withCentre (k.c);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (r.translated (0, 3));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3c), r.getX() + 13, r.getY() + 11, juce::Colour (0xff0d0d0e), r.getRight(), r.getBottom(), true));
    g.fillEllipse (r);
    juce::Path line;
    line.addRoundedRectangle (-1.0f, -15.0f, 2.0f, 9.0f, 1.0f);
    g.setColour (juce::Colours::white);
    g.fillPath (line, juce::AffineTransform::rotation (angle).translated (k.c));
}

void PanelComponent::drawButton (juce::Graphics& g, const Button& b, bool down, bool lit, bool green)
{
    // up: the face sits 3 px above its side; pushed: it sinks flush, darker, with a shadow inside its top edge
    auto r = b.r.translated (0, down ? 3.0f : 0.0f);
    g.setColour (pal.faceShadow);
    g.fillRoundedRectangle (b.r.translated (0, 3), 9.0f);
    if (! down)
    {
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.fillRoundedRectangle (b.r.translated (0, 5), 9.0f);
    }
    auto top = lit ? pal.faceLit : pal.face;
    g.setColour (down ? top.darker (0.18f) : top);
    g.fillRoundedRectangle (r, 9.0f);
    if (down)
    {
        juce::ColourGradient inner (juce::Colours::black.withAlpha (0.22f), 0, r.getY(), juce::Colours::transparentBlack, 0, r.getY() + 9, false);
        g.setGradientFill (inner);
        g.fillRoundedRectangle (r, 9.0f);
    }
    else
    {
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.drawLine (r.getX() + 8, r.getY() + 1.0f, r.getRight() - 8, r.getY() + 1.0f, 1.0f);
    }
    g.setColour (green ? juce::Colour (0xff2fa84f) : (b.bit == FWB_HOME || lit) ? pal.accent : pal.faceInk);
    g.setFont (Theme::mono (12.0f, true));
    g.drawFittedText (b.label, r.toNearestInt(), juce::Justification::centred, 2, 1.0f);
}

void PanelComponent::drawKey (juce::Graphics& g, const Key& k, bool on)
{
    // held keys sink into the keybed too
    g.setColour (pal.keyShadow);
    g.fillRoundedRectangle (k.r.translated (0, 4), 20.0f);
    auto r = k.r.translated (0, on ? 3.0f : 0.0f);
    if (on)
    {
        // a faint white glow while held
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillRoundedRectangle (r.expanded (4), 24.0f);
    }
    juce::ColourGradient grad (on ? pal.keyOn1 : pal.key1, r.getX(), 0, on ? pal.keyOn1 : pal.key1, r.getRight(), 0, false);
    grad.addColour (0.5, on ? pal.keyOn2 : pal.key2);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, 20.0f);

    const bool tall = k.semitone == 25;
    auto s = juce::Rectangle<float> (r.getCentreX() - 2.5f, r.getY() + (tall ? 16.0f : 22.0f), 5.0f, tall ? 48.0f : 36.0f);
    g.setColour (on ? pal.slitOn : pal.slit);
    g.fillRoundedRectangle (s, 2.5f);
    if (k.label != nullptr)
    {
        g.setColour (pal.keyInk);
        g.setFont (Theme::mono (10.0f));
        g.drawText (k.label, juce::Rectangle<float> (r.getX(), r.getBottom() - 24, r.getWidth(), 14), juce::Justification::centred);
    }
}

void PanelComponent::Palette::set (const Skin& s)
{
    body2 = s.body; body1 = s.body.brighter (0.12f); tray = s.body.darker (0.12f); bed = s.body.darker (0.06f);
    key1 = s.keys; key2 = s.keys.brighter (0.15f); keyShadow = s.keys.darker (0.45f);
    keyOn1 = s.keys.brighter (0.05f); keyOn2 = s.keys.brighter (0.3f);
    const bool lightKeys = s.keys.getPerceivedBrightness() > 0.35f;
    slit = lightKeys ? s.keys.darker (2.2f) : s.keys.brighter (0.9f);
    slitOn = juce::Colour (0xfffbe9e0);
    bodyInk = s.body.getPerceivedBrightness() > 0.6f ? s.ink : juce::Colours::white;
    if (s.body.getPerceivedBrightness() > 0.6f && s.ink.getPerceivedBrightness() > 0.6f) bodyInk = juce::Colour (0xff2a2a2a);
    keyInk = s.keys.getPerceivedBrightness() > 0.6f ? s.ink : juce::Colours::white;
    face = s.buttons; faceShadow = s.buttons.darker (0.35f); faceLit = s.buttons.brighter (0.3f); faceInk = s.ink;
    screw = s.body.getPerceivedBrightness() > 0.35f ? s.body.darker (2.5f) : s.body.brighter (0.6f);
    // the lit and HOME labels: orange on neutral buttons, else white or the ink, whichever reads
    accent = s.buttons.getSaturation() < 0.25f ? Theme::orange
           : s.buttons.getPerceivedBrightness() > 0.62f ? s.ink : juce::Colours::white;
}

void PanelComponent::paint (juce::Graphics& g)
{
    if (skinShown != proc.getSkin()) { skinShown = proc.getSkin(); pal.set (skinAt (skinShown)); }
    auto all = getLocalBounds().toFloat();

    // body
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.fillRoundedRectangle (all.reduced (6).translated (0, 8), 34.0f);
    g.setGradientFill (juce::ColourGradient (pal.body1, 0, 0, pal.body2, 0, (float) height, false));
    g.fillRoundedRectangle (all, 34.0f);
    g.setColour (juce::Colour (0x40ffffff));
    g.drawRoundedRectangle (all.reduced (1.0f), 33.0f, 1.0f);

    // knobs: encoders turn by steps, MASTER is a pot
    for (auto& k : knobs)
    {
        float angle = k.role < 0 ? juce::jmap (masterShown, -2.4f, 2.4f)
                                 : (float) turnsShown[(size_t) k.role] * juce::MathConstants<float>::pi / 12.0f;
        drawKnob (g, k, angle);
    }

    // trays, buttons
    g.setColour (pal.tray);
    g.fillRoundedRectangle (52, 230, 140, 44, 12.0f);
    g.fillRoundedRectangle (516, 150, 350, 124, 12.0f);
    const uint32_t held = mouseButtons | proc.getButtonsHeld();
    for (auto& b : buttons)
        drawButton (g, b, (held >> b.bit) & 1u, (shownLit >> b.bit) & 1u, b.bit == FWB_PLAY && ((shownLit >> 14) & 1u));
    g.setColour (pal.screw);
    g.fillEllipse (689, 211, 4, 4);

    // screen: the firmware's 240 x 240, one screen pixel per pixel, scaled only by whole numbers
    g.setColour (pal.bezel);
    g.fillRoundedRectangle (216, 26, 276, 272, 22.0f);
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImageAt (screen, screenX, screenY);

    // keybed
    g.setColour (pal.bed);
    g.fillRoundedRectangle (35, 308, 822, 214, 28.0f);
    for (auto& k : keys)
        drawKey (g, k, (shownKeys >> k.semitone) & 1u);
    g.setColour (pal.screw);
    for (auto x : { 244.0f, 396.0f, 596.0f, 744.0f })
        g.fillEllipse (x, 404, 4, 4);
}

//==============================================================================
int PanelComponent::knobAt (juce::Point<float> p) const
{
    for (size_t i = 0; i < knobs.size(); ++i)
        if (p.getDistanceFrom (knobs[i].c) < 24.0f) return (int) i;
    return -1;
}

int PanelComponent::buttonAt (juce::Point<float> p) const
{
    for (size_t i = 0; i < buttons.size(); ++i)
        if (buttons[i].r.expanded (2).contains (p)) return (int) i;
    return -1;
}

int PanelComponent::keyAt (juce::Point<float> p) const
{
    for (size_t i = 0; i < keys.size(); ++i)
        if (keys[i].r.contains (p)) return keys[i].semitone;
    return -1;
}

void PanelComponent::mouseMove (const juce::MouseEvent& e)
{
    auto p = e.position;
    setMouseCursor (knobAt (p) >= 0 ? juce::MouseCursor::UpDownResizeCursor
                    : (buttonAt (p) >= 0 || keyAt (p) >= 0) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void PanelComponent::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    auto p = e.position;
    if (learnMode)
    {
        if (auto i = knobAt (p); i >= 0)
        {
            const int target = ccTargetFor (knobs[(size_t) i].role);
            proc.learnCc (proc.getLearnTarget() == target ? -1 : target);
            repaint();
        }
        return;
    }
    if (e.mods.isPopupMenu())
    {
        if (auto i = knobAt (p); i >= 0) showKnobMenu (i);
        else if (buttonAt (p) < 0 && keyAt (p) < 0) showSkinMenu();
        return;
    }
    dragKnob = knobAt (p);
    dragAccum = 0;
    if (dragKnob >= 0) return;
    if (auto b = buttonAt (p); b >= 0)
    {
        mouseButton = b;
        mouseButtons |= 1u << buttons[(size_t) b].bit;
        proc.setButtons (mouseButtons);
        repaint();
        return;
    }
    if (auto k = keyAt (p); k >= 0)
    {
        mouseKey = k;
        mouseKeys = 1u << k;
        proc.setKeys (mouseKeys | typingKeys);
    }
}

void PanelComponent::showSkinMenu()
{
    // right-click the body: M-VAVE's stock finishes
    juce::PopupMenu m;
    m.addSectionHeader ("SKIN");
    for (int i = 0; i < (int) stockSkins().size(); ++i)
        m.addItem (i + 1, juce::String (stockSkins()[(size_t) i].name).toUpperCase(), true, proc.getSkin() == i);
    juce::Component::SafePointer<PanelComponent> self (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [self] (int r)
    {
        if (self != nullptr && r > 0) { self->proc.setSkin (r - 1); self->repaint(); }
    });
}

void PanelComponent::mouseDrag (const juce::MouseEvent& e)
{
    if (dragKnob >= 0)
    {
        auto& k = knobs[(size_t) dragKnob];
        float dy = (float) -e.getDistanceFromDragStartY() - dragAccum;
        if (k.role < 0)
        {
            auto* p = proc.params.getParameter ("master");
            p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->getValue() + dy / 200.0f));
            dragAccum += dy;
        }
        else
        {
            int steps = (int) (dy / 8.0f);
            if (steps != 0) { proc.turnEncoder (k.role, steps); dragAccum += (float) steps * 8.0f; }
        }
        return;
    }
    if (mouseKey >= 0)
    {
        // a glissando: the key under the mouse
        auto k = keyAt (e.position);
        if (k >= 0 && k != mouseKey) { mouseKey = k; mouseKeys = 1u << k; proc.setKeys (mouseKeys | typingKeys); }
    }
}

void PanelComponent::mouseUp (const juce::MouseEvent& e)
{
    auto* p = dragKnob >= 0 && knobs[(size_t) dragKnob].role < 0 ? proc.params.getParameter ("master") : nullptr;
    if (p != nullptr && e.mouseWasClicked()) {}
    dragKnob = -1;
    if (mouseButton >= 0) { mouseButtons = 0; mouseButton = -1; proc.setButtons (0); repaint(); }
    if (mouseKey >= 0) { mouseKey = -1; mouseKeys = 0; proc.setKeys (typingKeys); }
}

void PanelComponent::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    auto i = knobAt (e.position);
    if (i < 0) return;
    auto& k = knobs[(size_t) i];
    if (k.role < 0)
    {
        auto* p = proc.params.getParameter ("master");
        p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->getValue() + w.deltaY * 0.2f));
    }
    else
    {
        proc.turnEncoder (k.role, w.deltaY > 0 ? 1 : -1);
    }
}

bool PanelComponent::keyPressed (const juce::KeyPress&) { return false; }


void PanelComponent::showKnobMenu (int index)
{
    const int target = ccTargetFor (knobs[(size_t) index].role);
    const int cc = proc.getCc (target);
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (knobs[(size_t) index].label) + (cc >= 0 ? " - MIDI CC " + juce::String (cc) : " - no MIDI CC"));
    m.addItem (1, "Learn: move a knob on your controller");
    m.addItem (2, "Clear", cc >= 0);
    m.addSeparator();
    m.addItem (3, "All knobs: BeatStep knobs 1-8 (FM-1 A)");
    m.addItem (4, "All knobs: BeatStep knobs 9-16 (FM-1 B)");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, target] (int r)
    {
        if (r == 1) proc.learnCc (target);
        if (r == 2) proc.setCc (target, -1);
        if (r == 3) proc.resetCcs (0);
        if (r == 4) proc.resetCcs (1);
        repaint();
    });
}

bool PanelComponent::keyStateChanged (bool)
{
    uint32_t m = 0;
    for (int i = 0; typingRow[i] != 0; ++i)
        if (juce::KeyPress::isKeyCurrentlyDown (typingRow[i]) && typingFirst + i < fwNumKeys)
            m |= 1u << (typingFirst + i);
    if (m != typingKeys)
    {
        typingKeys = m;
        proc.setKeys (mouseKeys | typingKeys);
        return true;
    }
    return false;
}

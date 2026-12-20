#include "HubComponent.h"
#include "Theme.h"

namespace
{
    struct FlatButtonLook : public juce::LookAndFeel_V4
    {
        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.75f);
            bool filled = b.getToggleState();
            g.setColour (filled ? Theme::ink : (down ? Theme::paper2 : over ? juce::Colour (0xffecebe6) : Theme::paper));
            g.fillRect (r);
            g.setColour (Theme::ink);
            g.drawRect (r, 1.5f);
        }
        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setColour (b.getToggleState() ? Theme::paper : Theme::ink);
            g.setFont (Theme::mono (11.0f));
            g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
        }
    };
    FlatButtonLook& flatLook() { static FlatButtonLook l; return l; }
}

HubComponent::HubComponent (FM1Processor& p) : proc (p)
{
    addAndMakeVisible (list);
    list.setRowHeight (49);
    list.setColour (juce::ListBox::backgroundColourId, Theme::paper);
    list.setOutlineThickness (0);

    addAndMakeVisible (search);
    search.setTextToShowWhenEmpty ("search_", Theme::grey);
    search.setFont (Theme::mono (12.0f));
    search.setColour (juce::TextEditor::backgroundColourId, Theme::paper);
    search.setColour (juce::TextEditor::outlineColourId, Theme::ink);
    search.setColour (juce::TextEditor::focusedOutlineColourId, Theme::orange);
    search.setColour (juce::TextEditor::textColourId, Theme::ink);
    search.onTextChange = [this] { rebuild(); };

    for (auto* b : { &refresh, &fromFile, &updateAll, &getAll, &availableOnly })
    {
        addAndMakeVisible (*b);
        b->setLookAndFeel (&flatLook());
    }
    updateAll.setToggleState (true, juce::dontSendNotification);
    getAll.setToggleState (true, juce::dontSendNotification);
    getAll.onClick = [this] { proc.library->downloadAll(); };
    // shows only firmwares that run here (natively or on the emulator); on by default
    availableOnly.setClickingTogglesState (true);
    availableOnly.setToggleState (true, juce::dontSendNotification);
    availableOnly.onClick = [this] { rebuild(); if (onFiltersChanged) onFiltersChanged(); };
    refresh.onClick = [this] { proc.library->refreshHub(); };
    updateAll.onClick = [this]
    {
        for (auto& i : proc.library->getInstalled())
            if (proc.library->hasUpdate (i.id))
                proc.library->download (i.id);
    };
    fromFile.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Install an FM-1 Native firmware", juce::File(), "*" + Paths::libraryExtension() + ";*.fwsc");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            juce::String err;
            if (proc.library->installFromFile (f, err) && onLoad)
                onLoad (f.getFileNameWithoutExtension().toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789-_"));
            else if (err.isNotEmpty())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "FM-1 Native", err);
        });
    };

    proc.library->addChangeListener (this);
    if (proc.library->getHubState() == Library::HubState::idle)
        proc.library->refreshHub();
    rebuild();
    startTimerHz (10);
}

HubComponent::~HubComponent()
{
    proc.library->removeChangeListener (this);
    for (auto* b : { &refresh, &fromFile, &updateAll, &getAll, &availableOnly })
        b->setLookAndFeel (nullptr);
}

bool HubComponent::matches (const HubFirmware& f, Filter which) const
{
    auto& lib = *proc.library;
    if (availableOnly.getToggleState() && ! lib.canGet (f.id) && lib.findInstalled (f.id) == nullptr)
        return false;
    switch (which)
    {
        case Filter::all:       return true;
        case Filter::synth:     return f.kind == "synth";
        case Filter::drums:     return f.kind == "drums";
        case Filter::groove:    return f.kind == "groove";
        case Filter::other:     return f.kind != "synth" && f.kind != "drums" && f.kind != "groove";
        case Filter::installed: return lib.findInstalled (f.id) != nullptr;
        case Filter::updates:   return lib.hasUpdate (f.id);
        case Filter::favorites: return lib.isFavorite (f.id);
    }
    return true;
}

int HubComponent::countFor (Filter which) const
{
    int n = 0;
    for (auto& f : proc.library->getCatalogue())
        n += matches (f, which) ? 1 : 0;
    return n;
}

void HubComponent::rebuild()
{
    rows.clearQuick();
    auto q = search.getText().trim();
    for (auto& f : proc.library->getCatalogue())
        if (matches (f, filter) && (q.isEmpty() || f.name.containsIgnoreCase (q) || f.author.containsIgnoreCase (q) || f.what.containsIgnoreCase (q)))
            rows.add (f);
    if (sort == Sort::stars) std::stable_sort (rows.begin(), rows.end(), [] (auto& a, auto& b) { return a.stars > b.stars; });
    if (sort == Sort::name)  std::stable_sort (rows.begin(), rows.end(), [] (auto& a, auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    auto n = proc.library->countUpdates();
    updateAll.setButtonText ("UPDATE ALL (" + juce::String (n) + ")");
    updateAll.setVisible (n > 0);
    auto m = proc.library->countDownloadable();
    getAll.setButtonText ("GET ALL (" + juce::String (m) + ")");
    getAll.setVisible (m > 0);
    resized();
    list.updateContent();
    list.repaint();
    repaint();
    if (auto* parent = getParentComponent()) parent->repaint();
}

void HubComponent::timerCallback()
{
    // download progress bars
    for (auto& f : rows)
        if (proc.library->getProgress (f.id) >= 0.0f) { list.repaint(); break; }
}

void HubComponent::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (60).reduced (22, 16);
    if (updateAll.isVisible()) { updateAll.setBounds (bar.removeFromRight (140)); bar.removeFromRight (8); }
    if (getAll.isVisible())    { getAll.setBounds (bar.removeFromRight (120)); bar.removeFromRight (8); }
    fromFile.setBounds (bar.removeFromRight (110));
    bar.removeFromRight (8);
    availableOnly.setBounds (bar.removeFromRight (130));
    bar.removeFromRight (8);
    refresh.setBounds (bar.removeFromRight (80));
    bar.removeFromRight (8);
    search.setBounds (bar.removeFromRight (180));
    r.removeFromTop (30);
    list.setBounds (r);
}

void HubComponent::paint (juce::Graphics& g)
{
    g.fillAll (Theme::paper);
    g.setColour (Theme::ink);
    g.setFont (Theme::sans (22.0f, true));
    g.drawText ("firmware hub", 22, 14, 180, 32, juce::Justification::centredLeft);

    auto& lib = *proc.library;
    juce::String status;
    switch (lib.getHubState())
    {
        case Library::HubState::loading: status = "fetching the catalogue..."; break;
        case Library::HubState::failed:  status = lib.getHubError(); break;
        case Library::HubState::ready:   status = juce::String::fromUTF8 ("thefirmwarehub.com · synced ") + lib.getHubSynced().formatted ("%H:%M"); break;
        case Library::HubState::idle:    break;
    }
    if (lib.getHubState() == Library::HubState::ready && lib.getHubError().isNotEmpty())
        status = lib.getHubError();
    if (lib.lastDownloadError.isNotEmpty())
        status = lib.lastDownloadError;
    g.setFont (Theme::mono (11.0f));
    g.setColour (Theme::grey);
    g.drawText (status, 205, 14, search.getX() - 215, 32, juce::Justification::centredLeft, true);

    g.setColour (Theme::ink);
    g.fillRect (0, 59, getWidth(), 2);
    g.setColour (Theme::grey);
    g.setFont (Theme::mono (10.0f));
    const int y = 61, h = 30;
    g.drawText ("FIRMWARE", 72, y, 200, h, juce::Justification::centredLeft);
    g.drawText ("ABOUT", 296, y, 200, h, juce::Justification::centredLeft);
    g.drawText ("RUNS AS", getWidth() - 400, y, 100, h, juce::Justification::centredLeft);
    g.drawText ("BUILT", getWidth() - 280, y, 100, h, juce::Justification::centredLeft);
    g.setColour (Theme::rule);
    g.drawHorizontalLine (y + h - 1, 0, (float) getWidth());

    if (rows.isEmpty() && lib.getHubState() != Library::HubState::loading)
    {
        g.setColour (Theme::grey);
        g.setFont (Theme::mono (12.0f));
        g.drawText (filter == Filter::installed ? "nothing installed yet" : "no firmwares here", list.getBounds(), juce::Justification::centred);
    }
}

void HubComponent::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, rows.size())) return;
    auto& f = rows.getReference (row);
    auto& lib = *proc.library;
    auto* build = lib.findBuild (f.id);
    auto* inst = lib.findInstalled (f.id);
    const auto pkg = build == nullptr ? lib.findPackage (f.id) : PortBuild();
    const bool emu = build == nullptr && pkg.file.isNotEmpty();
    const bool current = proc.getFirmwareId() == f.id;

    g.fillAll (current ? juce::Colour (0xfffbe3d8) : Theme::paper);
    g.setColour (Theme::rule);
    g.drawHorizontalLine (h - 1, 0, (float) w);

    // kind
    auto ic = juce::Rectangle<float> (22, (float) h / 2 - 11, 22, 22);
    auto kind = f.kind.isEmpty() ? juce::String ("?") : f.kind.substring (0, 1).toUpperCase();
    if (f.kind == "synth")      { g.setColour (Theme::orange); g.fillEllipse (ic); g.setColour (juce::Colours::white); }
    else if (f.kind == "drums") { g.setColour (Theme::ink); g.fillEllipse (ic); g.setColour (juce::Colours::white); }
    else                        { g.setColour (Theme::ink); g.drawEllipse (ic.reduced (0.75f), 1.5f); }
    g.setFont (Theme::mono (9.0f));
    g.drawText (kind, ic, juce::Justification::centred);

    g.setColour (Theme::ink);
    g.setFont (Theme::sans (14.0f, true));
    g.drawText ((lib.isFavorite (f.id) ? juce::String::fromUTF8 ("\xe2\x98\x85 ") : juce::String()) + f.name, 72, 7, 210, 18, juce::Justification::centredLeft, true);
    g.setColour (Theme::grey);
    g.setFont (Theme::mono (10.0f));
    g.drawText (f.author + (f.version.isNotEmpty() ? juce::String::fromUTF8 (" · v") + f.version : juce::String()), 72, 26, 215, 14, juce::Justification::centredLeft, true);

    g.setColour (juce::Colour (0xff444444));
    g.setFont (Theme::mono (11.0f));
    g.drawFittedText (f.what, juce::Rectangle<int> (296, 6, w - 400 - 296 - 16, h - 12), juce::Justification::centredLeft, 2, 1.0f);

    g.setFont (Theme::mono (10.0f));
    // how it runs here: natively (its own build for this computer), else on the FM-1 emulator
    g.setColour (build ? Theme::orange : emu ? Theme::ink : Theme::grey);
    g.drawText (build ? juce::String::fromUTF8 ("\xe2\x97\x8f NATIVE") : emu ? juce::String::fromUTF8 ("\xe2\x97\x90 EMULATED") : juce::String::fromUTF8 ("\xe2\x97\x8b NOT YET"),
                w - 400, 0, 110, h, juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xff555555));
    g.drawText (build ? build->built : emu ? pkg.built : juce::String ("-"), w - 280, 0, 100, h, juce::Justification::centredLeft);

    // the action
    auto a = actionArea (w, h).toFloat();
    auto prog = lib.getProgress (f.id);
    juce::String label;
    if (prog >= 0.0f)
    {
        g.setColour (Theme::orangeSoft);
        g.fillRect (a.withWidth (a.getWidth() * prog));
        g.setColour (Theme::ink);
        g.drawRect (a, 1.5f);
        g.setFont (Theme::mono (11.0f));
        g.drawText (juce::String (juce::roundToInt (prog * 100)) + "%", a, juce::Justification::centred);
        return;
    }
    if (inst != nullptr && lib.hasUpdate (f.id)) { g.setColour (Theme::ink); g.fillRect (a); g.setColour (juce::Colours::white); label = inst->emulated && build != nullptr ? "GET NATIVE" : "UPDATE"; }
    else if (inst != nullptr) { g.setColour (current ? Theme::grey : Theme::ink); g.drawRect (a, 1.5f); label = current ? "PLAYING" : "PLAY"; }
    else if (build != nullptr || emu) { g.setColour (Theme::orange); g.fillRect (a); g.setColour (juce::Colours::white); label = juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x93 GET")); }
    else { g.setColour (juce::Colour (0xffbbbbbb)); g.drawRect (a, 1.5f); label = "NOT PORTED"; }
    g.setFont (Theme::mono (11.0f));
    g.drawText (label, a, juce::Justification::centred);
}

void HubComponent::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, rows.size())) return;
    auto& f = rows.getReference (row);
    if (e.mods.isPopupMenu())
    {
        const auto id = f.id;
        juce::PopupMenu m;
        m.addItem (1, proc.library->isFavorite (id) ? "Remove from favorites" : "Add to favorites");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&list), [this, id] (int r)
        {
            if (r == 1) { proc.library->toggleFavorite (id); rebuild(); if (onFiltersChanged) onFiltersChanged(); }
        });
        return;
    }
    if (! actionArea (list.getVisibleRowWidth(), list.getRowHeight()).contains (e.getPosition())) return;
    auto& lib = *proc.library;
    if (lib.getProgress (f.id) >= 0.0f) return;
    if (lib.findInstalled (f.id) != nullptr && ! lib.hasUpdate (f.id)) { if (onLoad) onLoad (f.id); return; }
    if (lib.canGet (f.id)) lib.download (f.id);
}

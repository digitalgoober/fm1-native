#pragma once
#include <juce_events/juce_events.h>
#include <juce_core/juce_core.h>
#include <map>

// The firmwares on this computer, and the Firmware Hub: the Hub's catalogue (names, authors, what
// each one is) and the index of builds of them made for this kind of computer, which the plugin
// downloads and installs. Shared by every plugin instance in the host.
namespace Paths
{
    juce::File root();          // .../FM-1 Native
    juce::File firmwares();     // installed firmware libraries, <id>.<ext> + <id>.json
    juce::File saves();         // each firmware's own saves, <id>.bin
    juce::String libraryExtension();
    inline juce::String packageExtension() { return ".fwsc"; }   // an FM-1 update package, run on the emulator
    juce::String platformTag(); // macos-arm64, macos-x64, windows-x64, linux-x64
    juce::String portsBaseUrl();
}

struct HubFirmware
{
    juce::String id, name, author, kind, what, version, date, repo;
    juce::String pkg, pkgSha256;      // its FM-1 update package on the Hub (relative URL), for the emulator
    juce::int64 pkgSize = 0;
    int stars = 0;
    bool ambient = false, generative = false;
};

struct PortBuild
{
    juce::String file, sha256, commit, built;   // file: relative to the builds' base URL, or a whole URL
    juce::int64 size = 0;
    bool emulated = false;                      // an FM-1 package for the emulator, not a native build
};

struct InstalledFirmware
{
    juce::String id, name, author, kind, version, commit;
    juce::File library;
    bool emulated = false;    // a package (.fwsc) that runs on the emulator
};

class Library : public juce::ChangeBroadcaster
{
public:
    Library();
    ~Library() override;

    // installed
    const juce::Array<InstalledFirmware>& getInstalled() const { return installed; }
    const InstalledFirmware* findInstalled (const juce::String& id) const;
    void rescanInstalled();
    bool installFromFile (const juce::File& lib, juce::String& error);
    bool uninstall (const juce::String& id);

    // favorites (right-click a firmware): listed first, kept on this computer
    bool isFavorite (const juce::String& id) const { return favorites.contains (id); }
    void toggleFavorite (const juce::String& id);

    // the Hub
    enum class HubState { idle, loading, ready, failed };
    HubState getHubState() const { return hubState; }
    juce::String getHubError() const { return hubError; }
    juce::Time getHubSynced() const { return hubSynced; }
    void refreshHub();
    const juce::Array<HubFirmware>& getCatalogue() const { return catalogue; }
    const PortBuild* findBuild (const juce::String& id) const;    // a native build
    PortBuild findPackage (const juce::String& id) const;         // the Hub's package, for the emulator (file empty: none)
    bool canGet (const juce::String& id) const { return findBuild (id) != nullptr || findPackage (id).file.isNotEmpty(); }
    bool runsNatively (const juce::String& id) const { return findBuild (id) != nullptr; }
    const HubFirmware* findHub (const juce::String& id) const;
    bool hasUpdate (const juce::String& id) const;
    int countUpdates() const;

    // downloads
    void download (const juce::String& id);              // queued: at most a few download at once
    int downloadAll();                                   // every firmware with a build that isn't installed; returns how many
    int countDownloadable() const;
    float getProgress (const juce::String& id) const;     // 0..1 while downloading, else -1
    juce::String lastDownloadError;

    juce::String displayName (const juce::String& id) const;

private:
    struct Fetcher;
    struct Download;
    void hubFetched (juce::Array<HubFirmware> cat, std::map<juce::String, PortBuild> builds, juce::String error);
    void downloadFinished (const juce::String& id, bool ok, juce::String error);

    juce::Array<InstalledFirmware> installed;
    juce::StringArray favorites;
    void sortInstalled();
    juce::Array<HubFirmware> catalogue;
    std::map<juce::String, PortBuild> builds;
    std::map<juce::String, int> hubIndex;     // id -> its place in catalogue
    HubState hubState = HubState::idle;
    juce::String hubError;
    juce::Time hubSynced;
    std::unique_ptr<Fetcher> fetcher;
    std::map<juce::String, std::unique_ptr<Download>> downloads;
    juce::StringArray queued;
    void startQueued();

    JUCE_DECLARE_WEAK_REFERENCEABLE (Library)
};

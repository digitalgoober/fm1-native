#include "Library.h"
#include <juce_cryptography/juce_cryptography.h>

#ifndef FM1_PORTS_REPO   // CMake sets it; the Android project takes this default
 #define FM1_PORTS_REPO "digitalgoober/fm1-native-builds"
#endif

namespace Paths
{
    juce::File root()
    {
        auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
       #if JUCE_MAC
                   .getChildFile ("Application Support")
       #endif
                   .getChildFile ("FM-1 Native");
        f.createDirectory();
        return f;
    }
    juce::File firmwares() { auto f = root().getChildFile ("firmwares"); f.createDirectory(); return f; }
    juce::File saves()     { auto f = root().getChildFile ("saves");     f.createDirectory(); return f; }

    juce::String libraryExtension()
    {
       #if JUCE_MAC
        return ".dylib";
       #elif JUCE_WINDOWS
        return ".dll";
       #else
        return ".so";
       #endif
    }

    juce::String platformTag()
    {
       #if JUCE_MAC
        #if JUCE_ARM
        return "macos-arm64";
        #else
        return "macos-x64";
        #endif
       #elif JUCE_WINDOWS
        return "windows-x64";
       #elif JUCE_ANDROID
        return "android-arm64";
       #else
        return "linux-x64";
       #endif
    }

    // the builds are a GitHub release per platform, "ports-<platform>"; a file named ports-url in the
    // root folder can point somewhere else (its URL ends in /)
    juce::String portsBaseUrl()
    {
        auto custom = root().getChildFile ("ports-url").loadFileAsString().trim();
        if (custom.isNotEmpty())
            return custom.endsWithChar ('/') ? custom : custom + "/";
        return "https://github.com/" FM1_PORTS_REPO "/releases/download/ports-" + platformTag() + "/";
    }
}

static const char* catalogueUrl = "https://thefirmwarehub.com/catalog.json";

//==============================================================================
struct Library::Fetcher : public juce::Thread
{
    explicit Fetcher (Library& l) : juce::Thread ("FM-1 Hub"), owner (&l) {}
    ~Fetcher() override { stopThread (20000); }

    static juce::var getJson (const juce::String& url, juce::String& error)
    {
        int status = 0;
        auto stream = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                            .withConnectionTimeoutMs (15000)
                                                            .withStatusCode (&status)
                                                            .withNumRedirectsToFollow (8)
                                                            .withExtraHeaders ("User-Agent: FM-1-Native/0.1\r\nCache-Control: no-cache"));
        if (stream == nullptr || status >= 400)
        {
            error = "Could not reach " + juce::URL (url).getDomain() + (status ? " (HTTP " + juce::String (status) + ")" : juce::String());
            return {};
        }
        auto v = juce::JSON::parse (stream->readEntireStreamAsString());
        if (v.isVoid())
            error = "Could not read the list from " + juce::URL (url).getDomain();
        return v;
    }

    void run() override
    {
        juce::String error;
        juce::Array<HubFirmware> cat;
        std::map<juce::String, PortBuild> found;

        auto c = getJson (juce::String (catalogueUrl) + "?" + juce::Time::getCurrentTime().formatted ("%Y-%m-%d"), error);
        if (auto* arr = c["firmwares"].getArray())
        {
            for (auto& f : *arr)
            {
                bool fm1 = true;
                if (auto* d = f["devices"].getArray())
                    fm1 = d->contains ("m-vave-fm-1");
                if (! fm1) continue;
                HubFirmware h;
                h.id = f["id"].toString();
                h.name = f["name"].toString();
                h.author = f["author"].toString();
                h.kind = f["kind"].toString();
                h.what = f["what"].toString();
                h.version = f["version"].toString();
                h.date = f["date"].toString();
                h.repo = f["repo"].toString();
                h.pkg = f["pkg"].toString();
                h.pkgSha256 = f["sha256"].toString().toLowerCase();
                h.pkgSize = (juce::int64) f["size"];
                h.stars = (int) f["stars"];
                h.ambient = (bool) f["ambient"];
                h.generative = (bool) f["generative"];
                if (h.id.isNotEmpty())
                    cat.add (h);
            }
        }

        juce::String portsError;
        auto p = getJson (Paths::portsBaseUrl() + "ports.json", portsError);
        if (auto* obj = p["ports"].getDynamicObject())
        {
            for (auto& prop : obj->getProperties())
            {
                PortBuild b;
                b.file = prop.value["file"].toString();
                b.sha256 = prop.value["sha256"].toString();
                b.commit = prop.value["commit"].toString();
                b.built = prop.value["built"].toString();
                b.size = (juce::int64) prop.value["size"];
                found[prop.name.toString()] = b;
            }
        }
        else if (error.isEmpty())
        {
            error = "No firmware builds for this computer yet (" + portsError + ").";
        }

        if (threadShouldExit()) return;
        juce::WeakReference<Library> ref (owner);
        juce::MessageManager::callAsync ([ref, cat, found, error]() mutable
        {
            if (auto* l = ref.get())
                l->hubFetched (std::move (cat), std::move (found), error);
        });
    }

    Library* owner;
};

//==============================================================================
struct Library::Download : public juce::URL::DownloadTaskListener
{
    Download (Library& l, juce::String i, PortBuild b) : owner (&l), id (std::move (i)), build (std::move (b))
    {
        temp = Paths::firmwares().getChildFile (id + ".download");
        temp.deleteFile();
        task = juce::URL (build.file.startsWith ("https://") ? build.file : Paths::portsBaseUrl() + build.file)
                   .downloadToFile (temp, juce::URL::DownloadTaskOptions().withListener (this)
                                                                          .withExtraHeaders ("User-Agent: FM-1-Native/0.1"));
        if (task == nullptr)
            post (false, "Could not start the download.");
    }

    void finished (juce::URL::DownloadTask* t, bool success) override
    {
        if (! success || t->hadError() || t->statusCode() >= 400)
        {
            post (false, "The download failed" + (t->statusCode() ? " (HTTP " + juce::String (t->statusCode()) + ")." : juce::String (".")));
            return;
        }
        juce::FileInputStream in (temp);
        auto hash = juce::SHA256 (in).toHexString();
        if (build.sha256.isNotEmpty() && hash != build.sha256)
        {
            temp.deleteFile();
            post (false, "The download was damaged (its checksum did not match). Try again.");
            return;
        }
        post (true, {});
    }

    void progress (juce::URL::DownloadTask*, juce::int64 downloaded, juce::int64 total) override
    {
        auto t = total > 0 ? total : build.size;
        fraction = t > 0 ? juce::jlimit (0.0f, 1.0f, (float) downloaded / (float) t) : 0.5f;
    }

    void post (bool ok, juce::String error)
    {
        juce::WeakReference<Library> ref (owner);
        auto i = id;
        juce::MessageManager::callAsync ([ref, i, ok, error]
        {
            if (auto* l = ref.get())
                l->downloadFinished (i, ok, error);
        });
    }

    Library* owner;
    juce::String id;
    PortBuild build;
    juce::File temp;
    std::unique_ptr<juce::URL::DownloadTask> task;
    std::atomic<float> fraction { 0.0f };
};

//==============================================================================
Library::Library()
{
    favorites.addLines (Paths::root().getChildFile ("favorites.txt").loadFileAsString());
    favorites.removeEmptyStrings();
    rescanInstalled();
}

void Library::toggleFavorite (const juce::String& id)
{
    if (favorites.contains (id)) favorites.removeString (id); else favorites.add (id);
    Paths::root().getChildFile ("favorites.txt").replaceWithText (favorites.joinIntoString ("\n"));
    sortInstalled();
    sendChangeMessage();
}

void Library::sortInstalled()
{
    std::sort (installed.begin(), installed.end(), [this] (auto& a, auto& b)
    {
        const bool fa = isFavorite (a.id), fb = isFavorite (b.id);
        return fa != fb ? fa : a.name.compareIgnoreCase (b.name) < 0;
    });
}
Library::~Library() { fetcher.reset(); queued.clear(); downloads.clear(); }

void Library::rescanInstalled()
{
    installed.clear();
    auto files = Paths::firmwares().findChildFiles (juce::File::findFiles, false, "*" + Paths::libraryExtension());
    for (auto& f : Paths::firmwares().findChildFiles (juce::File::findFiles, false, "*" + Paths::packageExtension()))
        if (! f.withFileExtension (Paths::libraryExtension()).existsAsFile())    // a native build wins
            files.add (f);
    for (auto& f : files)
    {
        InstalledFirmware i;
        i.id = f.getFileNameWithoutExtension();
        i.library = f;
        i.emulated = f.hasFileExtension (Paths::packageExtension());
        auto meta = juce::JSON::parse (f.withFileExtension (".json"));
        i.name = meta["name"].toString();
        if (i.name.isEmpty()) i.name = i.id;
        i.author = meta["author"].toString();
        i.kind = meta["kind"].toString();
        i.version = meta["version"].toString();
        i.commit = meta["commit"].toString();
        installed.add (i);
    }
    sortInstalled();
    sendChangeMessage();
}

const InstalledFirmware* Library::findInstalled (const juce::String& id) const
{
    for (auto& i : installed)
        if (i.id == id)
            return &i;
    return nullptr;
}

bool Library::installFromFile (const juce::File& lib, juce::String& error)
{
    auto id = lib.getFileNameWithoutExtension().toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789-_");
    if (id.isEmpty()) { error = "That file name has no usable firmware id."; return false; }
    auto dst = Paths::firmwares().getChildFile (id + (lib.hasFileExtension (Paths::packageExtension()) ? Paths::packageExtension() : Paths::libraryExtension()));
    if (! lib.copyFileTo (dst)) { error = "Could not copy the file into " + Paths::firmwares().getFullPathName(); return false; }
    auto* obj = new juce::DynamicObject();
    auto* h = findHub (id);
    obj->setProperty ("name", h ? h->name : lib.getFileNameWithoutExtension());
    obj->setProperty ("author", h ? h->author : juce::String ("local file"));
    obj->setProperty ("kind", h ? h->kind : juce::String());
    obj->setProperty ("version", h ? h->version : juce::String());
    dst.withFileExtension (".json").replaceWithText (juce::JSON::toString (juce::var (obj)));
    rescanInstalled();
    return true;
}

bool Library::uninstall (const juce::String& id)
{
    auto lib = Paths::firmwares().getChildFile (id + Paths::libraryExtension());
    bool ok = lib.deleteFile();
    ok = lib.withFileExtension (Paths::packageExtension()).deleteFile() || ok;
    lib.withFileExtension (".json").deleteFile();
    rescanInstalled();
    return ok;
}

void Library::refreshHub()
{
    if (hubState == HubState::loading) return;
    hubState = HubState::loading;
    hubError = {};
    fetcher = std::make_unique<Fetcher> (*this);
    fetcher->startThread();
    sendChangeMessage();
}

void Library::hubFetched (juce::Array<HubFirmware> cat, std::map<juce::String, PortBuild> b, juce::String error)
{
    if (! cat.isEmpty()) catalogue = std::move (cat);
    builds = std::move (b);
    hubError = error;
    hubState = catalogue.isEmpty() ? HubState::failed : HubState::ready;
    hubSynced = juce::Time::getCurrentTime();
    std::sort (catalogue.begin(), catalogue.end(), [] (auto& x, auto& y) { return x.date > y.date; });
    hubIndex.clear();
    for (int i = 0; i < catalogue.size(); ++i)
        hubIndex[catalogue.getReference (i).id] = i;
    sendChangeMessage();
}

const PortBuild* Library::findBuild (const juce::String& id) const
{
    auto it = builds.find (id);
    return it == builds.end() ? nullptr : &it->second;
}

const HubFirmware* Library::findHub (const juce::String& id) const
{
    auto it = hubIndex.find (id);
    return it == hubIndex.end() || ! juce::isPositiveAndBelow (it->second, catalogue.size()) ? nullptr : &catalogue.getReference (it->second);
}

PortBuild Library::findPackage (const juce::String& id) const
{
    PortBuild b;
    if (auto* h = findHub (id); h != nullptr && h->pkg.isNotEmpty())
    {
        b.file = "https://thefirmwarehub.com/" + h->pkg.trimCharactersAtStart ("/");
        b.sha256 = h->pkgSha256;
        b.size = h->pkgSize;
        b.commit = "pkg:" + h->pkgSha256.substring (0, 16);
        b.built = h->date;
        b.emulated = true;
    }
    return b;
}

// An update: a newer native build; a native build for one that runs on the emulator (native first);
// or, with no native build, a newer package
bool Library::hasUpdate (const juce::String& id) const
{
    auto* i = findInstalled (id);
    if (i == nullptr) return false;
    if (auto* b = findBuild (id))
        return i->emulated || (i->commit.isNotEmpty() && b->commit.isNotEmpty() && i->commit != b->commit);
    if (! i->emulated) return false;
    auto p = findPackage (id);
    return p.file.isNotEmpty() && i->commit.startsWith ("pkg:") && p.commit != i->commit;
}

int Library::countUpdates() const
{
    int n = 0;
    for (auto& i : installed)
        n += hasUpdate (i.id) ? 1 : 0;
    return n;
}

void Library::download (const juce::String& id)
{
    if (! canGet (id) || downloads.count (id) || queued.contains (id)) return;
    if (downloads.empty() && queued.isEmpty()) lastDownloadError = {};
    queued.add (id);
    startQueued();
    sendChangeMessage();
}

void Library::startQueued()
{
    constexpr size_t maxAtOnce = 4;
    while (downloads.size() < maxAtOnce && ! queued.isEmpty())
    {
        auto id = queued[0];
        queued.remove (0);
        if (auto* b = findBuild (id))
            downloads[id] = std::make_unique<Download> (*this, id, *b);      // native first
        else if (auto p = findPackage (id); p.file.isNotEmpty())
            downloads[id] = std::make_unique<Download> (*this, id, p);       // else the emulator
    }
}

int Library::countDownloadable() const
{
    int n = 0;
    for (auto& h : catalogue)
        if (canGet (h.id) && findInstalled (h.id) == nullptr && ! downloads.count (h.id) && ! queued.contains (h.id))
            ++n;
    return n;
}

int Library::downloadAll()
{
    juce::StringArray ids;
    for (auto& h : catalogue)
        if (canGet (h.id) && findInstalled (h.id) == nullptr && ! downloads.count (h.id) && ! queued.contains (h.id))
            ids.add (h.id);
    for (auto& id : ids)
        download (id);
    return ids.size();
}

float Library::getProgress (const juce::String& id) const
{
    auto it = downloads.find (id);
    if (it != downloads.end()) return it->second->fraction.load();
    return queued.contains (id) ? 0.0f : -1.0f;
}

void Library::downloadFinished (const juce::String& id, bool ok, juce::String error)
{
    auto it = downloads.find (id);
    if (it == downloads.end()) return;
    auto d = std::move (it->second);
    downloads.erase (it);

    if (ok)
    {
        auto dst = Paths::firmwares().getChildFile (id + (d->build.emulated ? Paths::packageExtension() : Paths::libraryExtension()));
        dst.deleteFile();
        if (! d->build.emulated)    // a native build replaces the emulator's package
            dst.withFileExtension (Paths::packageExtension()).deleteFile();
        if (d->temp.moveFileTo (dst))
        {
           #if ! JUCE_WINDOWS
            dst.setExecutePermission (true);
           #endif
            auto* obj = new juce::DynamicObject();
            auto* h = findHub (id);
            obj->setProperty ("name", h ? h->name : id);
            obj->setProperty ("author", h ? h->author : juce::String());
            obj->setProperty ("kind", h ? h->kind : juce::String());
            obj->setProperty ("version", h ? h->version : juce::String());
            obj->setProperty ("commit", d->build.commit);
            obj->setProperty ("sha256", d->build.sha256);
            obj->setProperty ("engine", d->build.emulated ? "emulator" : "native");
            dst.withFileExtension (".json").replaceWithText (juce::JSON::toString (juce::var (obj)));
        }
        else
        {
            lastDownloadError = "Could not install " + displayName (id) + ".";
        }
    }
    else
    {
        d->temp.deleteFile();
        lastDownloadError = displayName (id) + ": " + error;
    }
    startQueued();
    rescanInstalled();
}

juce::String Library::displayName (const juce::String& id) const
{
    if (auto* i = findInstalled (id)) return i->name;
    if (auto* h = findHub (id)) return h->name;
    return id;
}

#include "FirmwareModule.h"
#if JUCE_MAC
 #include <sys/xattr.h>
#endif

std::unique_ptr<FirmwareModule> FirmwareModule::load (const juce::File& library, const juce::String& id, juce::String& error)
{
    if (! library.existsAsFile())
    {
        error = "The firmware file is missing: " + library.getFullPathName();
        return {};
    }

    std::unique_ptr<FirmwareModule> m (new FirmwareModule());
    m->id = id;

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("FM-1 Native");
    dir.createDirectory();
    m->privateCopy = dir.getNonexistentChildFile (id + "-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt()),
                                                  library.getFileExtension(), false);
    if (! library.copyFileTo (m->privateCopy))
    {
        error = "Could not copy the firmware to " + m->privateCopy.getFullPathName();
        return {};
    }

   #if JUCE_MAC
    // a downloaded file can carry the quarantine flag, and macOS then refuses to load it
    removexattr (m->privateCopy.getFullPathName().toRawUTF8(), "com.apple.quarantine", 0);
   #endif
    if (! m->lib.open (m->privateCopy.getFullPathName()))
    {
        error = "The firmware library would not load (it may be built for another computer).";
        m->privateCopy.deleteFile();
        return {};
    }

    auto get = [&] (auto& fn, const char* name)
    {
        fn = reinterpret_cast<std::remove_reference_t<decltype (fn)>> (m->lib.getFunction (name));
        return fn != nullptr;
    };

    bool ok = get (m->api.rate, "fw_rate") && get (m->api.saveSize, "fw_save_size") && get (m->api.saveGet, "fw_save_get")
           && get (m->api.savePut, "fw_save_put") && get (m->api.saveWrites, "fw_save_writes") && get (m->api.boot, "fw_boot")
           && get (m->api.render, "fw_render") && get (m->api.screen, "fw_screen") && get (m->api.buttons, "fw_buttons")
           && get (m->api.keys, "fw_keys") && get (m->api.enc, "fw_enc") && get (m->api.master, "fw_master")
           && get (m->api.midi, "fw_midi") && get (m->api.lit, "fw_lit");
    if (! ok)
    {
        error = "This file is not an FM-1 Native firmware (it lacks the fw_* functions).";
        return {};
    }

    m->rate = m->api.rate();
    if (m->rate < 8000 || m->rate > 192000)
        m->rate = 44100;
    return m;
}

FirmwareModule::~FirmwareModule()
{
    lib.close();
    privateCopy.deleteFile();
}

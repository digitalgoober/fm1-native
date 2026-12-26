#include "FirmwareModule.h"
#include <juce_cryptography/juce_cryptography.h>
#if JUCE_MAC
 #include <sys/xattr.h>
#endif
#if JUCE_ANDROID
 #include <dlfcn.h>
#endif

juce::File FirmwareModule::emulatorEngine()
{
   #if JUCE_MAC
    const char* name = "libfm1emu.dylib";
   #elif JUCE_WINDOWS
    const char* name = "fm1emu.dll";
   #else
    const char* name = "libfm1emu.so";
   #endif
    if (auto custom = juce::SystemStats::getEnvironmentVariable ("FM1_EMU_LIB", {}); custom.isNotEmpty())
        return juce::File (custom);
   #if JUCE_ANDROID
    // the engine ships in the APK's native library folder, next to this app's own library
    Dl_info info {};
    if (dladdr ((const void*) &FirmwareModule::emulatorEngine, &info) != 0 && info.dli_fname != nullptr)
        return juce::File (juce::String::fromUTF8 (info.dli_fname)).getSiblingFile (name);
   #endif
    // this binary: .../Contents/MacOS/FM-1 Native in a bundle (the engine is in Contents/Resources)
    auto self = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    for (juce::File f : { self.getParentDirectory().getSiblingFile ("Resources").getChildFile (name),
                    self.getSiblingFile (name),
                    self.getParentDirectory().getSiblingFile (name) })
        if (f.existsAsFile())
            return f;
    return self.getParentDirectory().getSiblingFile ("Resources").getChildFile (name);
}

std::unique_ptr<FirmwareModule> FirmwareModule::load (const juce::File& file, const juce::String& id, juce::String& error)
{
    if (! file.existsAsFile())
    {
        error = "The firmware file is missing: " + file.getFullPathName();
        return {};
    }

    std::unique_ptr<FirmwareModule> m (new FirmwareModule());
    m->id = id;
    m->build = juce::MD5 (file).toHexString();
    // an FM-1 package runs on the emulator engine, which is a library of the same interface
    m->emulated = file.hasFileExtension (".fwsc");
    const auto library = m->emulated ? emulatorEngine() : file;
    if (m->emulated && ! library.existsAsFile())
    {
        error = "The FM-1 emulator is missing from this install (" + library.getFullPathName() + "). Reinstall FM-1 Native.";
        return {};
    }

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

    if (m->emulated)
    {
        int (*emuLoad) (const uint8_t*, size_t) = nullptr;
        get (emuLoad, "fw_emu_load");
        get (m->api.emuError, "fw_emu_error");
        get (m->api.savePutForeign, "fw_save_put_foreign");
        juce::MemoryBlock pkg;
        if (emuLoad == nullptr || ! file.loadFileAsData (pkg) || emuLoad (static_cast<const uint8_t*> (pkg.getData()), pkg.getSize()) != 0)
        {
            error = "The emulator could not read this firmware package"
                  + (m->api.emuError != nullptr ? juce::String (" (") + juce::String::fromUTF8 (m->api.emuError()) + ")." : juce::String ("."));
            return {};
        }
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

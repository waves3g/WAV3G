#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include <algorithm>

// Presets of WAV3G. A preset is just the sensitivity value (LISTEN and BYPASS are not part of a preset).
// Factory presets are built in; user presets are small XML files in the user's application-data folder.
namespace w3g
{
    #ifdef W3G_VERSION
    constexpr const char* kVersion = W3G_VERSION;     // set from project(... VERSION x.y.z) in CMakeLists.txt
#else
    constexpr const char* kVersion = "1.0.8";
#endif

    struct Preset
    {
        juce::String name;
        double sensitivity = 50.0;
        bool factory = true;
    };

    inline juce::File presetFolder()
    {
        const auto over = juce::SystemStats::getEnvironmentVariable ("WAV3G_PRESET_DIR", {});   // used by the tests
        if (over.isNotEmpty()) return juce::File (over);
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("WAV3G").getChildFile ("Presets");
    }

    inline std::vector<Preset> factoryPresets()
    {
        return { { "Default", 50.0, true }, { "Light", 30.0, true }, { "Strong", 75.0, true }, { "Maximum", 100.0, true } };
    }

    inline juce::File presetFile (const juce::String& name)
    {
        return presetFolder().getChildFile (juce::File::createLegalFileName (name) + ".wav3gpreset");
    }

    // factory presets first, then the user's presets sorted by name
    inline std::vector<Preset> allPresets()
    {
        auto list = factoryPresets();
        std::vector<Preset> user;
        const auto dir = presetFolder();
        if (dir.isDirectory())
        {
            for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.wav3gpreset"))
            {
                if (auto xml = juce::XmlDocument::parse (f))
                {
                    if (! xml->hasTagName ("WAV3GPreset")) continue;
                    Preset p;
                    p.name = xml->getStringAttribute ("name", f.getFileNameWithoutExtension()).trim();
                    p.sensitivity = juce::jlimit (0.0, 100.0, xml->getDoubleAttribute ("sensitivity", 50.0));
                    p.factory = false;
                    if (p.name.isNotEmpty()) user.push_back (p);
                }
            }
            std::sort (user.begin(), user.end(), [] (const Preset& a, const Preset& b) { return a.name.compareIgnoreCase (b.name) < 0; });
        }
        list.insert (list.end(), user.begin(), user.end());
        return list;
    }

    inline bool isFactoryName (const juce::String& name)
    {
        for (const auto& p : factoryPresets())
            if (p.name.equalsIgnoreCase (name)) return true;
        return false;
    }

    // a name that is free: "My preset", "My preset 2", ...
    inline juce::String suggestName()
    {
        const auto taken = allPresets();
        auto isTaken = [&] (const juce::String& n)
        {
            for (const auto& p : taken) if (p.name.equalsIgnoreCase (n)) return true;
            return false;
        };
        juce::String n = "My preset";
        for (int i = 2; isTaken (n) && i < 1000; ++i) n = "My preset " + juce::String (i);
        return n;
    }

    // returns an empty string on success, otherwise a short message for the user
    inline juce::String saveUserPreset (const juce::String& rawName, double sensitivity)
    {
        const auto name = rawName.trim().substring (0, 40);
        if (name.isEmpty()) return "Type a name for the preset.";
        if (isFactoryName (name)) return "This name is used by a factory preset.";
        const auto dir = presetFolder();
        if (! dir.createDirectory().wasOk()) return "Cannot create the presets folder.";
        juce::XmlElement xml ("WAV3GPreset");
        xml.setAttribute ("name", name);
        xml.setAttribute ("sensitivity", juce::String (sensitivity, 1));
        if (! xml.writeTo (presetFile (name))) return "Cannot write the preset file.";
        return {};
    }

    inline bool deleteUserPreset (const juce::String& name)
    {
        if (isFactoryName (name)) return false;
        const auto f = presetFile (name);
        return f.existsAsFile() && f.deleteFile();
    }
}

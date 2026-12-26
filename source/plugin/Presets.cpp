#include "Presets.h"
#include "BinaryData.h"
#include "PluginProcessor.h"
#include "engine/LfoShapes.h"

namespace gs2
{
    namespace
    {
        constexpr const char* kFormat = "gesture-synth-2-preset";
        constexpr int kFormatVersion = 1;

        // Order of categories in the browser
        const juce::StringArray kCategoryOrder { "templates", "pads", "keys", "bass", "leads", "plucks", "arps", "fx", "user" };

        int categoryRank (const juce::String& c)
        {
            const auto i = kCategoryOrder.indexOf (c.toLowerCase());
            return i < 0 ? kCategoryOrder.size() : i;
        }

        juce::var shapeToVar (const LfoShape& shape)
        {
            juce::Array<juce::var> points;
            for (const auto& p : shape)
                points.add (juce::Array<juce::var> { p.x, p.y, p.curve });
            return points;
        }

        LfoShape shapeFromVar (const juce::var& v)
        {
            LfoShape shape;
            if (const auto* points = v.getArray())
                for (const auto& pt : *points)
                    if (const auto* xyc = pt.getArray(); xyc != nullptr && xyc->size() >= 3)
                        shape.push_back ({ static_cast<float> ((*xyc)[0]), static_cast<float> ((*xyc)[1]), static_cast<float> ((*xyc)[2]) });
            // Validate through the same parser the plugin state uses
            return shapeFromString (shapeToString (shape));
        }
    } // namespace

    PresetManager::PresetManager (PluginProcessor& p) : processor (p)
    {
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        {
            if (! juce::String (BinaryData::originalFilenames[i]).endsWith (kExtension))
                continue;
            int size = 0;
            const auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
            if (data == nullptr)
                continue;
            auto parsed = juce::JSON::parse (juce::String::fromUTF8 (data, size));
            if (! parsed.isObject())
            {
                jassertfalse; // a factory preset that doesn't parse
                continue;
            }
            Factory f;
            f.info.name = parsed["name"].toString();
            f.info.category = parsed["category"].toString().toLowerCase();
            f.info.id = "factory/" + f.info.name;
            f.info.factory = true;
            f.data = parsed;
            factory.push_back (std::move (f));
        }
        std::sort (factory.begin(), factory.end(), [] (const Factory& a, const Factory& b) {
            const auto ra = categoryRank (a.info.category);
            const auto rb = categoryRank (b.info.category);
            return ra != rb ? ra < rb : a.info.name.compareNatural (b.info.name) < 0;
        });
    }

    juce::File PresetManager::userFolder()
    {
        // Override for tests (and anyone who keeps presets elsewhere)
        if (const auto custom = juce::SystemStats::getEnvironmentVariable ("GS2_PRESET_DIR", {}); juce::File::isAbsolutePath (custom))
            return juce::File (custom);
#if JUCE_MAC
        const auto base = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
#else
        const auto base = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
#endif
        return base.getChildFile ("Gesture Synth 2").getChildFile ("Presets");
    }

    std::vector<PresetInfo> PresetManager::list() const
    {
        std::vector<PresetInfo> out;
        for (const auto& f : factory)
            out.push_back (f.info);

        std::vector<PresetInfo> user;
        for (const auto& file : userFolder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + kExtension))
            user.push_back ({ "user/" + file.getFileName(), file.getFileNameWithoutExtension(), "user", false });
        std::sort (user.begin(), user.end(), [] (const PresetInfo& a, const PresetInfo& b) { return a.name.compareNatural (b.name) < 0; });
        out.insert (out.end(), user.begin(), user.end());
        return out;
    }

    bool PresetManager::load (const juce::String& id)
    {
        juce::var data;
        juce::String name;
        if (id.startsWith ("factory/"))
        {
            for (const auto& f : factory)
                if (f.info.id == id)
                {
                    data = f.data;
                    name = f.info.name;
                }
        }
        else if (id.startsWith ("user/"))
        {
            const auto file = userFolder().getChildFile (id.fromFirstOccurrenceOf ("user/", false, false));
            // Only plain files directly inside the preset folder
            if (file.getParentDirectory() == userFolder() && file.existsAsFile())
            {
                data = juce::JSON::parse (file.loadFileAsString());
                name = file.getFileNameWithoutExtension();
            }
        }
        if (! data.isObject() || ! apply (data))
            return false;
        setCurrent (id, name);
        return true;
    }

    void PresetManager::loadInit()
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("format", kFormat);
        o->setProperty ("version", kFormatVersion);
        o->setProperty ("name", "init");
        apply (juce::var (o));
        setCurrent ({}, "init");
    }

    juce::String PresetManager::saveUser (const juce::String& rawName)
    {
        const auto name = juce::File::createLegalFileName (rawName.trim()).trim();
        if (name.isEmpty())
            return {};
        const auto folder = userFolder();
        if (! folder.createDirectory())
            return {};
        const auto file = folder.getChildFile (name + kExtension);
        if (! file.replaceWithText (juce::JSON::toString (capture (name, "user"), false)))
            return {};
        const auto id = "user/" + file.getFileName();
        setCurrent (id, name);
        return id;
    }

    bool PresetManager::remove (const juce::String& id)
    {
        if (! id.startsWith ("user/"))
            return false;
        const auto file = userFolder().getChildFile (id.fromFirstOccurrenceOf ("user/", false, false));
        if (file.getParentDirectory() != userFolder() || ! file.deleteFile())
            return false;
        if (currentId == id)
            currentId = {};
        ++version;
        return true;
    }

    juce::var PresetManager::capture (const juce::String& name, const juce::String& category) const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("format", kFormat);
        o->setProperty ("version", kFormatVersion);
        o->setProperty ("name", name);
        o->setProperty ("category", category);

        // Every parameter is written, so the preset doesn't depend on today's defaults
        auto* params = new juce::DynamicObject();
        for (const auto& s : paramSpecs())
            params->setProperty (s.key, s.toPlain (processor.param (s.id)->getValue()));
        o->setProperty ("params", juce::var (params));
        o->setProperty ("mods", processor.modulation.routingsAsVar());

        juce::Array<juce::var> lfos;
        for (int l = 0; l < kNumLfos; ++l)
            lfos.add (shapeToVar (processor.modulation.getLfoShape (l)));
        o->setProperty ("lfos", lfos);
        return o;
    }

    bool PresetManager::apply (const juce::var& preset)
    {
        if (! preset.isObject() || (preset.hasProperty ("format") && preset["format"].toString() != kFormat))
            return false;

        processor.undoManager.beginNewTransaction ("Load preset");

        const auto* params = preset["params"].getDynamicObject();
        for (const auto& s : paramSpecs())
        {
            float plain = s.def;
            if (params != nullptr && params->hasProperty (s.key))
            {
                const auto& v = params->getProperty (s.key);
                if (v.isDouble() || v.isInt() || v.isInt64() || v.isBool())
                    plain = static_cast<float> (v);
            }
            const float norm = s.toNorm (s.snap (std::clamp (plain, s.min, s.max)));
            auto* p = processor.param (s.id);
            if (std::abs (p->getValue() - norm) > 1.0e-7f)
                p->setValueNotifyingHost (norm);
        }

        auto& mod = processor.modulation;
        mod.clearAll();
        if (const auto* mods = preset["mods"].getArray())
        {
            for (const auto& m : *mods)
            {
                const auto src = sourceFromKey (m["src"].toString().toStdString());
                const auto dst = paramFromKey (m["dst"].toString().toStdString());
                if (src == Src::Count || dst == P::Count)
                    continue;
                if (! mod.setDepth (src, dst, std::clamp (static_cast<float> (m["depth"]), -1.0f, 1.0f)))
                    continue;
                if (m.hasProperty ("bipolar"))
                    mod.setBipolar (src, dst, static_cast<bool> (m["bipolar"]));
                if (m.hasProperty ("bypass"))
                    mod.setBypassed (src, dst, static_cast<bool> (m["bypass"]));
            }
        }

        const auto* lfos = preset["lfos"].getArray();
        for (int l = 0; l < kNumLfos; ++l)
        {
            auto shape = lfos != nullptr && l < lfos->size() ? shapeFromVar ((*lfos)[l]) : LfoShape {};
            mod.setLfoShape (l, shape.empty() ? lfoshapes::defaultFor (l) : shape);
        }
        return true;
    }

    void PresetManager::setCurrent (const juce::String& id, const juce::String& name)
    {
        currentId = id;
        currentName = name.isEmpty() ? juce::String ("init") : name;
        ++version;
    }

    juce::var PresetManager::asVar() const
    {
        juce::Array<juce::var> items;
        for (const auto& p : list())
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("id", p.id);
            o->setProperty ("name", p.name);
            o->setProperty ("category", p.category);
            o->setProperty ("factory", p.factory);
            items.add (o);
        }
        auto* current = new juce::DynamicObject();
        current->setProperty ("id", currentId);
        current->setProperty ("name", currentName);

        auto* o = new juce::DynamicObject();
        o->setProperty ("list", items);
        o->setProperty ("current", juce::var (current));
        return o;
    }
} // namespace gs2

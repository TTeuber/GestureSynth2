#include "ModulationState.h"

namespace gs2
{
    const juce::Identifier ModulationState::modsType { "MODS" };
    const juce::Identifier ModulationState::modType { "MOD" };
    const juce::Identifier ModulationState::lfosType { "LFOS" };
    const juce::Identifier ModulationState::lfoType { "LFO" };

    namespace ids
    {
        static const juce::Identifier src { "src" };
        static const juce::Identifier dst { "dst" };
        static const juce::Identifier depth { "depth" };
        static const juce::Identifier bipolar { "bipolar" };
        static const juce::Identifier bypass { "bypass" };
        static const juce::Identifier index { "index" };
        static const juce::Identifier points { "points" };
    } // namespace ids

    ModulationState::ModulationState (juce::AudioProcessorValueTreeState& state, juce::UndoManager& undo, Engine& e)
        : apvts (state), undoManager (undo), engine (e)
    {
    }

    ModulationState::~ModulationState()
    {
        mods.removeListener (this);
        lfos.removeListener (this);
    }

    void ModulationState::attach()
    {
        mods.removeListener (this);
        lfos.removeListener (this);

        auto root = apvts.state;
        mods = root.getChildWithName (modsType);
        if (! mods.isValid())
        {
            mods = juce::ValueTree (modsType);
            root.appendChild (mods, nullptr);
        }
        lfos = root.getChildWithName (lfosType);
        if (! lfos.isValid())
        {
            lfos = juce::ValueTree (lfosType);
            root.appendChild (lfos, nullptr);
        }

        for (int i = 0; i < kNumLfos; ++i)
        {
            auto child = lfos.getChildWithProperty (ids::index, i);
            if (! child.isValid())
            {
                child = juce::ValueTree (lfoType);
                child.setProperty (ids::index, i, nullptr);
                lfos.appendChild (child, nullptr);
            }
            if (shapeFromString (child.getProperty (ids::points).toString().toStdString()).empty())
                child.setProperty (ids::points, juce::String (shapeToString (lfoshapes::defaultFor (i))), nullptr);
        }

        mods.addListener (this);
        lfos.addListener (this);
        publishRoutings();
        publishLfoTables();
    }

    juce::ValueTree ModulationState::findRouting (Src source, P dest) const
    {
        const juce::String srcKey (sourceInfo (source).key);
        const juce::String dstKey (spec (dest).key);
        for (const auto& child : mods)
            if (child.getProperty (ids::src).toString() == srcKey && child.getProperty (ids::dst).toString() == dstKey)
                return child;
        return {};
    }

    bool ModulationState::setDepth (Src source, P dest, float depth)
    {
        if (source == Src::Count || dest == P::Count || ! spec (dest).isModulatable())
            return false;

        depth = juce::jlimit (-1.0f, 1.0f, depth);
        auto routing = findRouting (source, dest);
        if (routing.isValid())
        {
            routing.setProperty (ids::depth, depth, &undoManager);
            return true;
        }

        if (mods.getNumChildren() >= kMaxRoutings)
            return false;

        juce::ValueTree child (modType);
        child.setProperty (ids::src, juce::String (sourceInfo (source).key), nullptr);
        child.setProperty (ids::dst, juce::String (spec (dest).key), nullptr);
        child.setProperty (ids::depth, depth, nullptr);
        child.setProperty (ids::bipolar, sourceInfo (source).bipolar, nullptr);
        child.setProperty (ids::bypass, false, nullptr);
        mods.appendChild (child, &undoManager);
        return true;
    }

    void ModulationState::remove (Src source, P dest)
    {
        auto routing = findRouting (source, dest);
        if (routing.isValid())
            mods.removeChild (routing, &undoManager);
    }

    void ModulationState::setBipolar (Src source, P dest, bool bipolar)
    {
        auto routing = findRouting (source, dest);
        if (routing.isValid())
            routing.setProperty (ids::bipolar, bipolar, &undoManager);
    }

    void ModulationState::setBypassed (Src source, P dest, bool bypassed)
    {
        auto routing = findRouting (source, dest);
        if (routing.isValid())
            routing.setProperty (ids::bypass, bypassed, &undoManager);
    }

    void ModulationState::clearAll()
    {
        mods.removeAllChildren (&undoManager);
    }

    juce::var ModulationState::routingsAsVar() const
    {
        juce::Array<juce::var> list;
        for (const auto& child : mods)
        {
            auto* obj = new juce::DynamicObject();
            obj->setProperty ("src", child.getProperty (ids::src));
            obj->setProperty ("dst", child.getProperty (ids::dst));
            obj->setProperty ("depth", child.getProperty (ids::depth));
            obj->setProperty ("bipolar", child.getProperty (ids::bipolar));
            obj->setProperty ("bypass", child.getProperty (ids::bypass));
            list.add (juce::var (obj));
        }
        return list;
    }

    void ModulationState::setLfoShape (int lfo, const LfoShape& shape)
    {
        if (lfo < 0 || lfo >= kNumLfos || shape.size() < 2)
            return;
        auto child = lfos.getChildWithProperty (ids::index, lfo);
        if (child.isValid())
            child.setProperty (ids::points, juce::String (shapeToString (shape)), &undoManager);
    }

    LfoShape ModulationState::getLfoShape (int lfo) const
    {
        auto child = lfos.getChildWithProperty (ids::index, lfo);
        auto shape = shapeFromString (child.getProperty (ids::points).toString().toStdString());
        return shape.empty() ? lfoshapes::defaultFor (lfo) : shape;
    }

    juce::var ModulationState::lfoShapesAsVar() const
    {
        juce::Array<juce::var> list;
        for (int i = 0; i < kNumLfos; ++i)
        {
            juce::Array<juce::var> points;
            for (const auto& p : getLfoShape (i))
                points.add (juce::Array<juce::var> { p.x, p.y, p.curve });
            list.add (points);
        }
        return list;
    }

    void ModulationState::publishRoutings()
    {
        std::lock_guard<std::mutex> lock (publishLock);
        auto& table = engine.routingInput().writeBuffer();
        table.count = 0;
        for (const auto& child : mods)
        {
            if (table.count >= kMaxRoutings)
                break;
            const auto source = sourceFromKey (child.getProperty (ids::src).toString().toStdString());
            const auto dest = paramFromKey (child.getProperty (ids::dst).toString().toStdString());
            if (source == Src::Count || dest == P::Count || ! spec (dest).isModulatable())
                continue;
            auto& r = table.routings[static_cast<size_t> (table.count++)];
            r.source = source;
            r.dest = dest;
            r.depth = juce::jlimit (-1.0f, 1.0f, static_cast<float> (child.getProperty (ids::depth)));
            r.bipolar = static_cast<bool> (child.getProperty (ids::bipolar));
            r.bypassed = static_cast<bool> (child.getProperty (ids::bypass));
        }
        table.rebuildIndex();
        engine.routingInput().publish();
        ++routingsVersion;
    }

    void ModulationState::publishLfoTables()
    {
        std::lock_guard<std::mutex> lock (publishLock);
        auto& tables = engine.lfoTableInput().writeBuffer();
        for (int i = 0; i < kNumLfos; ++i)
            renderShape (getLfoShape (i), tables.tables[static_cast<size_t> (i)]);
        engine.lfoTableInput().publish();
        ++lfoShapesVersion;
    }

    void ModulationState::onTreeChanged (const juce::ValueTree& tree)
    {
        if (tree == mods || tree.getParent() == mods)
            publishRoutings();
        else if (tree == lfos || tree.getParent() == lfos)
            publishLfoTables();
    }

    void ModulationState::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier&) { onTreeChanged (tree); }
    void ModulationState::valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree&) { onTreeChanged (parent); }
    void ModulationState::valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree&, int) { onTreeChanged (parent); }
    void ModulationState::valueTreeRedirected (juce::ValueTree&) {}
} // namespace gs2

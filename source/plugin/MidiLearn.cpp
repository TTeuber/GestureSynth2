#include "MidiLearn.h"

namespace gs2
{
    namespace
    {
        constexpr int kNone = static_cast<int> (P::Count);
        const juce::Identifier kEntryType { "cc" };
        const juce::Identifier kNumber { "number" };
        const juce::Identifier kParam { "param" };
    } // namespace

    const juce::Identifier MidiLearn::treeType { "midiLearn" };

    MidiLearn::MidiLearn()
    {
        for (auto& p : ccToParam)
            p.store (kNone, std::memory_order_relaxed);
    }

    void MidiLearn::handleController (int cc, int value) noexcept
    {
        if (cc < 0 || cc >= kNumCcs)
            return;
        if (learningParam.load (std::memory_order_relaxed) == kNone && ccToParam[static_cast<size_t> (cc)].load (std::memory_order_relaxed) == kNone)
            return;
        const auto scope = queue.write (1);
        if (scope.blockSize1 + scope.blockSize2 == 0)
            return; // full: drop, a newer value follows
        auto& e = events[static_cast<size_t> (scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)];
        e.cc = static_cast<uint8_t> (cc);
        e.value = static_cast<uint8_t> (std::clamp (value, 0, 127));
    }

    void MidiLearn::learn (P param)
    {
        if (param == P::Count)
            return;
        learningParam.store (static_cast<int> (param));
        ++version;
    }

    void MidiLearn::cancel()
    {
        if (learningParam.exchange (kNone) != kNone)
            ++version;
    }

    void MidiLearn::forget (P param)
    {
        bool changed = false;
        for (auto& p : ccToParam)
        {
            int expected = static_cast<int> (param);
            changed |= p.compare_exchange_strong (expected, kNone);
        }
        if (changed)
            ++version;
    }

    void MidiLearn::assign (int cc, P param)
    {
        forget (param); // one controller per parameter
        ccToParam[static_cast<size_t> (cc)].store (static_cast<int> (param));
        ++version;
    }

    void MidiLearn::drain (const std::function<void (P, float)>& setNormalised)
    {
        // Only the latest value per controller matters
        std::array<int, kNumCcs> latest;
        latest.fill (-1);
        std::array<int, kNumCcs> order {};
        int count = 0;
        const auto scope = queue.read (queue.getNumReady());
        auto take = [&] (int start, int size) {
            for (int i = start; i < start + size; ++i)
            {
                const auto& e = events[static_cast<size_t> (i)];
                if (latest[e.cc] < 0)
                    order[static_cast<size_t> (count++)] = e.cc;
                latest[e.cc] = e.value;
            }
        };
        take (scope.startIndex1, scope.blockSize1);
        take (scope.startIndex2, scope.blockSize2);

        for (int k = 0; k < count; ++k)
        {
            const int cc = order[static_cast<size_t> (k)];
            if (const int learning = learningParam.exchange (kNone); learning != kNone)
                assign (cc, static_cast<P> (learning));
            const int param = ccToParam[static_cast<size_t> (cc)].load();
            if (param != kNone)
                setNormalised (static_cast<P> (param), static_cast<float> (latest[static_cast<size_t> (cc)]) / 127.0f);
        }
    }

    int MidiLearn::ccFor (P param) const noexcept
    {
        for (int cc = 0; cc < kNumCcs; ++cc)
            if (ccToParam[static_cast<size_t> (cc)].load (std::memory_order_relaxed) == static_cast<int> (param))
                return cc;
        return -1;
    }

    juce::var MidiLearn::asVar() const
    {
        auto* map = new juce::DynamicObject();
        for (int cc = 0; cc < kNumCcs; ++cc)
            if (const int p = ccToParam[static_cast<size_t> (cc)].load(); p != kNone)
                map->setProperty (juce::String (cc), spec (static_cast<P> (p)).key);
        auto* o = new juce::DynamicObject();
        const int learning = learningParam.load();
        o->setProperty ("learning", learning == kNone ? juce::var() : juce::var (spec (static_cast<P> (learning)).key));
        o->setProperty ("map", juce::var (map));
        return o;
    }

    juce::ValueTree MidiLearn::toTree() const
    {
        juce::ValueTree tree (treeType);
        for (int cc = 0; cc < kNumCcs; ++cc)
            if (const int p = ccToParam[static_cast<size_t> (cc)].load(); p != kNone)
                tree.appendChild (juce::ValueTree (kEntryType, { { kNumber, cc }, { kParam, juce::String (spec (static_cast<P> (p)).key) } }), nullptr);
        return tree;
    }

    void MidiLearn::fromTree (const juce::ValueTree& tree)
    {
        for (auto& p : ccToParam)
            p.store (kNone);
        for (const auto& entry : tree)
        {
            const int cc = entry.getProperty (kNumber, -1);
            const auto param = paramFromKey (entry.getProperty (kParam).toString().toStdString());
            if (cc >= 0 && cc < kNumCcs && param != P::Count)
                ccToParam[static_cast<size_t> (cc)].store (static_cast<int> (param));
        }
        learningParam.store (kNone);
        ++version;
    }
} // namespace gs2

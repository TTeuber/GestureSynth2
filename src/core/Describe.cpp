#include "Describe.h"

#include "Lfo.h"
#include "Modulation.h"

#include <cstdio>

namespace gs
{
namespace
{
    std::string number (float v)
    {
        char text[32];
        std::snprintf (text, sizeof (text), "%.5g", double (v));
        return text;
    }
    std::string quoted (std::string_view s) { return '"' + std::string (s) + '"'; } // ids and labels contain nothing to escape

    const char* kindName (Kind k)
    {
        switch (k)
        {
            case Kind::linear: return "linear";
            case Kind::log: return "log";
            case Kind::power: return "power";
            case Kind::integer: return "integer";
            case Kind::choice: return "choice";
            case Kind::toggle: return "toggle";
        }
        return "";
    }
    const char* unitName (Unit u)
    {
        switch (u)
        {
            case Unit::none: return "none";
            case Unit::percent: return "percent";
            case Unit::bipolar: return "bipolar";
            case Unit::hertz: return "hertz";
            case Unit::seconds: return "seconds";
            case Unit::semitones: return "semitones";
            case Unit::beats: return "beats";
        }
        return "";
    }
} // namespace

std::string describeParams()
{
    std::string out = "[\n";
    for (const auto& p : kParams)
    {
        out += "  {\"id\":" + quoted (p.id) + ",\"label\":" + quoted (p.label) + ",\"name\":" + quoted (p.name)
             + ",\"kind\":" + quoted (kindName (p.kind)) + ",\"unit\":" + quoted (unitName (p.unit))
             + ",\"min\":" + number (p.min) + ",\"max\":" + number (p.max) + ",\"def\":" + number (p.def);
        if (p.kind == Kind::power)
            out += ",\"shape\":" + number (p.shape);
        if (p.dest != Dest::none)
            out += ",\"mod\":true";
        if (p.squaredDepth)
            out += ",\"squared\":true";
        if (p.kind == Kind::choice)
        {
            out += ",\"choices\":[";
            for (int i = 0; i < p.choices.count; ++i)
                out += (i ? "," : "") + quoted (p.choices.names[size_t (i)]);
            out += "]";
        }
        out += &p == &kParams.back() ? "}\n" : "},\n";
    }
    return out + "]\n";
}

std::string describeMaths()
{
    std::string out = "{\n\"values\":{\n";
    for (const auto& p : kParams)
    {
        out += quoted (p.id) + ":[";
        for (int i = 0; i <= 8; ++i)
            out += (i ? "," : "") + number (p.fromNorm (float (i) / 8.0f));
        out += &p == &kParams.back() ? "]\n" : "],\n";
    }
    out += "},\n\"curve\":[\n"; // [t, c, result]
    for (int c = -2; c <= 2; ++c)
        for (int t = 0; t <= 4; ++t)
            out += "[" + number (float (t) / 4.0f) + "," + number (float (c) / 2.0f) + "," + number (curve (float (t) / 4.0f, float (c) / 2.0f)) + (c == 2 && t == 4 ? "]\n" : "],\n");
    out += "],\n\"sine\":[";
    const auto shape = LfoShape::sine();
    for (int i = 0; i <= 16; ++i)
        out += (i ? "," : "") + number (shape.at (float (i) / 16.0f));
    out += "],\n\"sources\":[";
    for (const auto& s : kSources)
        out += (&s == &kSources.front() ? "" : ",") + std::string ("[") + quoted (s.id) + "," + (s.bipolar ? "true" : "false") + "]";
    out += "],\n\"routes\":[\n"; // [source, dest, depth, bipolar, value, offset]
    bool first = true;
    for (const auto source : { Src::lfo1, Src::velocity })
        for (const auto dest : { P::lp_cut, P::osc_tune })
            for (const bool bipolar : { false, true })
                for (const float value : { 0.25f, 0.9f })
                {
                    const Route r { int (source), idx (dest), -0.6f, bipolar, false };
                    out += (first ? "[" : ",\n[") + quoted (kSources[size_t (source)].id) + "," + quoted (def (dest).id) + ",-0.6,"
                         + (bipolar ? "true" : "false") + "," + number (value) + "," + number (routeOffset (r, value)) + "]";
                    first = false;
                }
    out += "\n],\n\"divisions\":[";
    for (size_t i = 0; i < kDivisionBeats.size(); ++i)
        out += (i ? "," : "") + number (kDivisionBeats[i]);
    return out + "]\n}\n";
}
} // namespace gs

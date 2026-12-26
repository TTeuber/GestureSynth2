#include "Patch.h"

namespace gs
{
namespace
{
    constexpr auto kFormat = "gesture-synth-2";
    constexpr int kVersion = 1;

    double toDigits (double v, int digits)
    {
        if (v == 0.0 || ! std::isfinite (v))
            return 0.0;
        const double scale = std::pow (10.0, digits - 1 - std::floor (std::log10 (std::abs (v))));
        return std::round (v * scale) / scale;
    }

    // Short, stable numbers: 0.35 rather than 0.3499999940395355.
    double tidy (float v) { return toDigits (double (v), 6); }

    // A parameter in its own units, with no more digits than it takes to come back
    // exactly, or when that does not matter, near enough.
    double readable (const ParamDef& p, float norm, bool exactly)
    {
        const double exact = p.fromNorm (double (norm));
        for (int digits = 2; digits < 17; ++digits)
        {
            const double v = toDigits (exact, digits), back = p.toNorm (v);
            if (exactly ? juce::exactlyEqual (float (back), norm) : std::abs (back - double (norm)) < 5.0e-5)
                return v;
        }
        return exact;
    }

    double number (const juce::var& v, double fallback)
    {
        if (! (v.isDouble() || v.isInt() || v.isInt64() || v.isBool()))
            return fallback;
        const auto d = double (v);
        return std::isfinite (d) ? d : fallback;
    }
} // namespace

juce::String toJuce (std::string_view s) { return juce::String::fromUTF8 (s.data(), int (s.size())); }

Patch::Patch()
{
    for (int i = 0; i < kNumParams; ++i)
        params[size_t (i)] = kParams[size_t (i)].toNorm (kParams[size_t (i)].def);
    for (auto& s : shapes)
        s = LfoShape::sine();
    // The mod wheel does what everyone expects until told otherwise.
    routes[0] = { int (Src::wheel), idx (P::vib_depth), 0.55f, false, false };
}

bool Patch::soundsLike (const Patch& other) const
{
    for (size_t i = 0; i < params.size(); ++i)
        if (std::abs (params[i] - other.params[i]) > 1.0e-4f)
            return false;
    for (size_t i = 0; i < routes.size(); ++i)
    {
        const auto &a = routes[i], &b = other.routes[i];
        if (a.source != b.source || a.dest != b.dest || a.bipolar != b.bipolar || a.bypassed != b.bypassed || std::abs (a.depth - b.depth) > 1.0e-4f)
            return false;
    }
    for (size_t i = 0; i < shapes.size(); ++i)
    {
        if (shapes[i].count != other.shapes[i].count)
            return false;
        for (size_t p = 0; p < size_t (shapes[i].count); ++p)
        {
            const auto &a = shapes[i].points[p], &b = other.shapes[i].points[p];
            if (std::abs (a.x - b.x) > 1.0e-4f || std::abs (a.y - b.y) > 1.0e-4f || std::abs (a.c - b.c) > 1.0e-4f)
                return false;
        }
    }
    return macroNames == other.macroNames;
}

//==============================================================================

juce::var Patch::routesToJson (const Routes& routes)
{
    juce::Array<juce::var> list;
    for (const auto& r : routes)
    {
        if (r.source < 0 || r.dest < 0)
            continue;
        auto* o = new juce::DynamicObject();
        o->setProperty ("from", toJuce (kSources[size_t (r.source)].id));
        o->setProperty ("to", toJuce (kParams[size_t (r.dest)].id));
        o->setProperty ("depth", tidy (r.depth));
        o->setProperty ("bipolar", r.bipolar);
        if (r.bypassed)
            o->setProperty ("bypassed", true);
        list.add (juce::var (o));
    }
    return list;
}

Routes Patch::routesFromJson (const juce::var& json)
{
    Routes routes {};
    size_t used = 0;
    if (const auto* list = json.getArray())
        for (const auto& item : *list)
        {
            if (used == routes.size())
                break;
            Route r;
            r.source = findSource (item["from"].toString().toStdString());
            r.dest = findParam (item["to"].toString().toStdString());
            if (r.source < 0 || r.dest < 0 || kParams[size_t (r.dest)].dest == Dest::none)
                continue;
            r.depth = float (juce::jlimit (-1.0, 1.0, number (item["depth"], 0.0)));
            r.bipolar = item.hasProperty ("bipolar") ? bool (item["bipolar"]) : kSources[size_t (r.source)].bipolar;
            r.bypassed = bool (item["bypassed"]);
            routes[used++] = r;
        }
    return routes;
}

juce::var Patch::shapeToJson (const LfoShape& shape)
{
    juce::Array<juce::var> list;
    for (int i = 0; i < shape.count; ++i)
    {
        const auto& p = shape.points[size_t (i)];
        list.add (juce::Array<juce::var> { tidy (p.x), tidy (p.y), tidy (p.c) });
    }
    return list;
}

LfoShape Patch::shapeFromJson (const juce::var& json)
{
    LfoShape shape;
    if (const auto* list = json.getArray())
        for (const auto& item : *list)
            if (const auto* p = item.getArray(); p != nullptr && p->size() >= 2 && shape.count < LfoShape::kMaxPoints)
                shape.points[size_t (shape.count++)] = { float (number (p->getReference (0), 0.0)), float (number (p->getReference (1), 0.5)),
                                                         p->size() > 2 ? float (number (p->getReference (2), 0.0)) : 0.0f };
    shape.sanitise();
    return shape;
}

juce::var Patch::toJson (bool sparse) const
{
    const Patch defaults;
    auto* root = new juce::DynamicObject();
    root->setProperty ("format", kFormat);
    root->setProperty ("version", kVersion);
    root->setProperty ("name", name);
    root->setProperty ("category", category);

    auto* values = new juce::DynamicObject();
    for (int i = 0; i < kNumParams; ++i)
    {
        const auto& p = kParams[size_t (i)];
        const float n = params[size_t (i)];
        if (sparse && std::abs (n - defaults.params[size_t (i)]) < 1.0e-6f)
            continue;
        const float v = p.fromNorm (n);
        const auto id = juce::Identifier (toJuce (p.id));
        if (p.kind == Kind::choice)
            values->setProperty (id, toJuce (p.choices.names[size_t (v)]));
        else if (p.kind == Kind::toggle)
            values->setProperty (id, v > 0.5f);
        else if (p.kind == Kind::integer)
            values->setProperty (id, int (v));
        else
            values->setProperty (id, readable (p, n, ! sparse));
    }
    root->setProperty ("params", juce::var (values));
    root->setProperty ("routes", routesToJson (routes));

    auto* lfos = new juce::DynamicObject();
    for (size_t i = 0; i < shapes.size(); ++i)
        if (! sparse || ! (shapes[i] == defaults.shapes[i]))
            lfos->setProperty ("lfo" + juce::String (i + 1), shapeToJson (shapes[i]));
    if (lfos->getProperties().size() > 0)
        root->setProperty ("shapes", juce::var (lfos));
    else
        delete lfos;

    if (! sparse || macroNames != defaults.macroNames)
    {
        juce::Array<juce::var> names;
        for (const auto& n : macroNames)
            names.add (n);
        root->setProperty ("macros", names);
    }
    return juce::var (root);
}

juce::String Patch::toString (bool sparse) const { return juce::JSON::toString (toJson (sparse)); }

bool Patch::fromString (const juce::String& text, Patch& result, juce::String* error)
{
    juce::var json;
    if (const auto parsed = juce::JSON::parse (text, json); parsed.failed())
    {
        if (error != nullptr)
            *error = parsed.getErrorMessage();
        return false;
    }
    return fromJson (json, result, error);
}

bool Patch::fromJson (const juce::var& json, Patch& result, juce::String* error)
{
    if (! json.isObject() || json["format"].toString() != kFormat)
    {
        if (error != nullptr)
            *error = "Not a Gesture Synth 2 patch";
        return false;
    }

    Patch patch;
    patch.name = json["name"].toString().substring (0, 64);
    patch.category = json["category"].toString().substring (0, 32);

    if (const auto* values = json["params"].getDynamicObject())
        for (const auto& property : values->getProperties())
        {
            const int i = findParam (property.name.toString().toStdString());
            if (i < 0)
                continue;
            const auto& p = kParams[size_t (i)];
            const auto current = p.fromNorm (double (patch.params[size_t (i)]));
            double v = current;
            if (p.kind == Kind::choice && property.value.isString())
            {
                const auto text = property.value.toString();
                for (int c = 0; c < p.choices.count; ++c)
                    if (toJuce (p.choices.names[size_t (c)]) == text)
                        v = double (c);
            }
            else
            {
                v = number (property.value, current);
            }
            patch.params[size_t (i)] = float (p.toNorm (v));
        }

    patch.routes = routesFromJson (json["routes"]);

    const auto shapes = json["shapes"];
    for (size_t i = 0; i < patch.shapes.size(); ++i)
        if (const auto s = shapes[juce::Identifier ("lfo" + juce::String (i + 1))]; s.isArray())
            patch.shapes[i] = shapeFromJson (s);

    if (const auto* names = json["macros"].getArray())
        for (int i = 0; i < juce::jmin (names->size(), int (kNumMacros)); ++i)
            patch.macroNames[size_t (i)] = names->getReference (i).toString().substring (0, 12);

    result = patch;
    return true;
}

//==============================================================================

juce::String formatValue (const ParamDef& p, float v)
{
    if (p.kind == Kind::choice)
        return toJuce (p.choices.names[size_t (juce::jlimit (0, p.choices.count - 1, juce::roundToInt (v)))]);
    if (p.kind == Kind::toggle)
        return v > 0.5f ? "on" : "off";
    if (p.kind == Kind::integer)
        return juce::String (juce::roundToInt (v)) + (p.unit == Unit::semitones ? " st" : (p.unit == Unit::beats ? " bpm" : ""));

    switch (p.unit)
    {
        case Unit::percent:
        case Unit::bipolar: return juce::String (juce::roundToInt (v * 100.0f)) + " %";
        case Unit::hertz:
            if (v >= 1000.0f)
                return juce::String (v / 1000.0f, 2) + " kHz";
            return juce::String (v, v < 10.0f ? 2 : (v < 100.0f ? 1 : 0)) + " Hz";
        case Unit::seconds:
            if (v >= 1.0f)
                return juce::String (v, 2) + " s";
            return juce::String (v * 1000.0f, v < 0.01f ? 1 : 0) + " ms";
        case Unit::semitones: return juce::String (v, 2) + " st";
        case Unit::none:
        case Unit::beats: break;
    }
    return juce::String (v, 2);
}

float parseValue (const ParamDef& p, const juce::String& text)
{
    const auto t = text.trim().toLowerCase();
    if (p.kind == Kind::choice)
    {
        for (int i = 0; i < p.choices.count; ++i)
            if (toJuce (p.choices.names[size_t (i)]) == t)
                return float (i);
        return juce::jlimit (0.0f, p.max, t.getFloatValue());
    }
    if (p.kind == Kind::toggle)
        return t == "on" || t == "true" || t.getFloatValue() > 0.5f ? 1.0f : 0.0f;

    float v = t.getFloatValue();
    if (p.unit == Unit::percent || p.unit == Unit::bipolar)
        v *= 0.01f;
    else if (p.unit == Unit::hertz && t.containsChar ('k'))
        v *= 1000.0f;
    else if (p.unit == Unit::seconds && t.contains ("ms"))
        v *= 0.001f;
    return juce::jlimit (p.min, p.max, v);
}
} // namespace gs

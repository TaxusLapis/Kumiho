#include "Dice.h"
#include <regex>

std::vector<int> pickEffects (std::vector<int> used, int n, int maxRepeats, juce::Random& random)
{
    std::vector<int> free, result;
    for (int i = 0; i < (int) used.size(); ++i)
        if (used[(size_t) i] < maxRepeats)
            free.push_back (i);

    while ((int) result.size() < n && ! free.empty())   // Pool erschöpft: Kette wird kürzer
    {
        const auto at = random.nextInt ((int) free.size());
        const auto effect = free[(size_t) at];
        result.push_back (effect);
        if (++used[(size_t) effect] >= maxRepeats)
            free.erase (free.begin() + at);
    }
    return result;
}

std::vector<int> planLayout (const std::vector<Lock>& old, int newEffects)
{
    std::vector<int> starts, places, ends;
    for (int i = 0; i < (int) old.size(); ++i)
        if (const auto lock = old[(size_t) i]; lock != unlocked)
            (lock == atStart ? starts : lock == atEnd ? ends : places).push_back (i);

    // „Ort“ hält den alten Platz, soweit die neue Länge es zulässt, und wahrt die Reihenfolge.
    std::vector<int> middle (places.size() + (size_t) newEffects, -1);
    int previous = -1;
    for (int i = 0; i < (int) places.size(); ++i)
    {
        auto at = juce::jmax (places[(size_t) i] - (int) starts.size(), previous + 1);
        at = juce::jmin (at, (int) middle.size() - ((int) places.size() - i));
        middle[(size_t) at] = places[(size_t) i];
        previous = at;
    }

    auto result = starts;
    result.insert (result.end(), middle.begin(), middle.end());
    result.insert (result.end(), ends.begin(), ends.end());
    return result;
}

static bool matches (const juce::String& name, const std::regex& pattern)
{
    return std::regex_search (name.toStdString(), pattern);
}

static std::regex words (const char* pattern) { return std::regex (pattern, std::regex::icase | std::regex::optimize); }

bool isSoundParameter (const juce::String& name)
{
    static const auto excluded = words (
        R"(^midi\b|pitch ?bend|aftertouch)"                                                   // MIDI-Controller
        R"(|^(global|smooth|main|master)? ?bypass( on/off| off/on)?$|^power( on)?$|^(plugin )?active$)"   // Hauptschalter
        R"(|preset|\bprogram\b|^bank$|^setting$)"                                             // Presets, A/B-Speicher
        R"(|theme|\bhelp\b|\bgui\b|uisize|tooltip|scroll wheel|knob|\bupdate\b|\bmeter|\bmonitor|selected$)"   // Oberfläche
        R"(|dirty flag|ignore|reserved|unused|over-?sampl)"
        R"(|^start time sync$)");                                                             // lässt Crystalline (BABY Audio) abstürzen
    return name.trim().isNotEmpty() && ! matches (name.trim(), excluded);
}

float rollValue (const Knob& knob, float strength, Stage stage, juce::Random& random)
{
    // loud: in Leise nie über dem Standardwert. level: in Leise und Wild nicht zu weit darunter, sonst Stille.
    static const auto loud  = words (R"(gain|volume|\bvol\b|output|\bout\b|drive|feedback|level|lvl|trim|boost|makeup)");
    static const auto level = words (R"(gain|volume|\bvol\b|output|\bout\b|level|lvl|trim|makeup)");
    static const auto mute  = words (R"(\b(mute|solo|kill)\b)");

    if (stage < chaos && matches (knob.name, mute))
        return knob.standard;

    auto low = 0.0f, high = 1.0f;
    if (stage < chaos && matches (knob.name, level))
        low = knob.standard * 0.75f;
    if (stage == quiet && matches (knob.name, loud))
        high = knob.standard;

    auto result = juce::jlimit (low, high, knob.value + (low + random.nextFloat() * (high - low) - knob.value) * strength);

    if (knob.steps > 1)
    {
        const auto last = (float) (knob.steps - 1);
        result = std::round (result * last);
        if (result > high * last + 0.001f)  --result;   // Runden darf die Grenzen nicht überschreiten
        if (result < low * last - 0.001f)   ++result;
        result = juce::jlimit (0.0f, 1.0f, result / last);
    }
    return result;
}

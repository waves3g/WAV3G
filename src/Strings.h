#pragma once
#include <juce_core/juce_core.h>

// All visible texts in one place: English / Russian.
namespace w3g
{
enum class Lang { English = 0, Russian = 1 };

enum class Str
{
    Subtitle, Sensitivity, Listen, Bypass,
    HintSensitivity, HintListen, HintBypass
};

inline juce::String tr (Str s, Lang l)
{
    const bool ru = (l == Lang::Russian);
    switch (s)
    {
        case Str::Subtitle:    return ru ? juce::String::fromUTF8 (u8"УДАЛЕНИЕ КЛИКОВ РТА") : "MOUTH DE-CLICK";
        case Str::Sensitivity: return ru ? juce::String::fromUTF8 (u8"ЧУВСТВИТЕЛЬНОСТЬ")     : "SENSITIVITY";
        case Str::Listen:      return ru ? juce::String::fromUTF8 (u8"СЛУШАТЬ")              : "LISTEN";
        case Str::Bypass:      return ru ? juce::String::fromUTF8 (u8"ОБХОД")                : "BYPASS";
        case Str::HintSensitivity:
            return ru ? juce::String::fromUTF8 (u8"Насколько агрессивно плагин ищет клики рта и слюну. Выше — больше кликов находится. 100% — безопасный максимум, который не должен съедать «т», «к», «п». Начни с середины.")
                      : "How aggressively clicks and saliva are found. Higher finds more. 100% is a safe maximum that should leave consonants like T, K and P alone. Start around the middle.";
        case Str::HintListen:
            return ru ? juce::String::fromUTF8 (u8"Включи, чтобы услышать только то, что плагин удаляет. Если слышны куски слов — убавь чувствительность.")
                      : "Plays only what the plugin removes. If you hear pieces of words, lower the sensitivity.";
        case Str::HintBypass:
            return ru ? juce::String::fromUTF8 (u8"Выключает обработку, чтобы сравнить с оригиналом. Громкость и задержка не меняются.")
                      : "Turns processing off so you can compare with the original. Level and timing stay the same.";
    }
    return {};
}
} // namespace w3g

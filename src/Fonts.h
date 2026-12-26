#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

// Montserrat (SIL Open Font License 1.1, see assets/fonts/OFL.txt) is built into the plugin,
// so the look does not depend on the fonts installed on the computer.
namespace w3g
{
    enum class Weight { regular, medium, semibold, bold };

    inline juce::Typeface::Ptr typeface (Weight w)
    {
        static const juce::Typeface::Ptr faces[4] = {
            juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratRegular_ttf,  (size_t) BinaryData::MontserratRegular_ttfSize),
            juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratMedium_ttf,   (size_t) BinaryData::MontserratMedium_ttfSize),
            juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratSemiBold_ttf, (size_t) BinaryData::MontserratSemiBold_ttfSize),
            juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratBold_ttf,     (size_t) BinaryData::MontserratBold_ttfSize) };
        return faces[(int) w];
    }

    // height h is given like for a normal UI font; Montserrat is wide and tall, so it is scaled down a little
    inline juce::Font font (float h, Weight w)
    {
        return juce::Font (juce::FontOptions (typeface (w))).withHeight (h * 0.86f);
    }
}

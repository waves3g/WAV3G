#pragma once
#include <vector>

// Author line and links shown in the About window. Edit here: one entry per link,
// {"text shown", "https://address opened in the browser"}.
namespace w3g
{
    constexpr const char* kAuthor = "Waves 3G";

    struct Link { const char* label; const char* url; };

    inline std::vector<Link> links()
    {
        return {
            { "Instagram: @waves_3g", "https://www.instagram.com/waves_3g/" },
        };
    }
}

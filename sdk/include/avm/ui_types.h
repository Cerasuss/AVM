#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace avm {

struct UiLine {
    float x0 = 0.0f;
    float y0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
    float thickness = 1.0f;
    std::uint32_t color = 0xFFFFFFFFu;
};

struct UiText {
    float x = 0.0f;
    float y = 0.0f;
    std::string text;
    std::uint32_t color = 0xFFFFFFFFu;
};

struct UiIcon {
    float x = 0.0f;
    float y = 0.0f;
    std::string icon_id;
};

// Abstract drawing commands produced by the UI module and executed by the renderer.
struct UiDrawList {
    std::vector<UiLine> lines;
    std::vector<UiText> texts;
    std::vector<UiIcon> icons;
    bool visible = true;
};

} // namespace avm

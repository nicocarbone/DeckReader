#include "settings.h"

#include "util.h"

#include <algorithm>
#include <cmath>

namespace dr {

const ThemeDef THEMES[4] = {
    {"oled-black", "OLED Black", 0x000000, 0xC8C8C8, true},
    {"oled-dark", "OLED Dark", 0x0E0E10, 0xD4D4D4, true},
    {"sepia", "Sepia", 0xE8D6AE, 0x3A2816, false},
    {"day", "Day", 0xFAFAFA, 0x1A1A1A, false},
};

const FontDef FONTS[6] = {
    {"literata", "Literata", "Literata", 0.20f},
    {"inter", "Inter", "Inter", 0.28f},
    {"atkinson", "Atkinson Hyperlegible", "Atkinson Hyperlegible", 0.28f},
    {"lexend", "Lexend", "Lexend", 0.28f},
    {"opendyslexic", "OpenDyslexic", "OpenDyslexic", 0.85f},
    {"book", "", "Book's fonts", 0.25f},
};

const TextColorDef TEXT_COLORS[5] = {
    {"theme", "Theme's own", 0, 0},
    {"stronger", "Stronger", 0xFFFFFF, 0x000000},
    {"softer", "Softer", 0, 0}, // the theme's own, a quarter of the way to the page
    {"amber", "Amber", 0xE0A050, 0x6E3A00},
    {"green", "Green", 0x86C894, 0x1C4A2A},
};

void ReaderSettings::clamp() {
    theme = std::clamp(theme, 0, THEME_COUNT - 1);
    text_color = std::clamp(text_color, 0, TEXT_COLOR_COUNT - 1);
    if (font_index() < 0)
        font = FONTS[0].id;
    font_size = std::clamp(font_size, 14, 36);
    letter_spacing = std::clamp(letter_spacing, 0, 20) / 4 * 4;
    if (line_spacing != 0)
        line_spacing = std::clamp(line_spacing, 11, 18);
    para_spacing = std::clamp(para_spacing, 0, 3);
    side_margin = std::clamp(side_margin, 0, 120);
    vert_margin = std::clamp(vert_margin, 0, 96);
    align = std::clamp(align, 0, 2);
    pages = pages == 1 ? 1 : 2;
    text_aa = std::clamp(text_aa, 0, TEXT_AA_COUNT - 1);
}

int ReaderSettings::font_index() const {
    for (int i = 0; i < FONT_COUNT; i++)
        if (font == FONTS[i].id)
            return i;
    return -1;
}

int ReaderSettings::word_space_percent() const {
    const float own = FONTS[std::max(0, font_index())].space;
    const float wanted = std::min(own, 0.6f) + 0.015f * static_cast<float>(letter_spacing);
    return static_cast<int>(std::lround(100.0f * wanted / own));
}

uint32_t ReaderSettings::background() const {
    return THEMES[theme].bg;
}

uint32_t ReaderSettings::ink() const {
    const ThemeDef& t = THEMES[theme];
    if (text_color == 0)
        return t.text;
    const TextColorDef& c = TEXT_COLORS[text_color];
    if (c.on_dark != c.on_light)
        return t.dark ? c.on_dark : c.on_light;
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8)
        out |= (((t.text >> sh & 0xFF) * 3 + (t.bg >> sh & 0xFF)) / 4) << sh;
    return out;
}

bool ReaderSettings::layout_differs(const ReaderSettings& o) const {
    return font != o.font || font_size != o.font_size || letter_spacing != o.letter_spacing || line_spacing != o.line_spacing ||
           para_spacing != o.para_spacing || side_margin != o.side_margin || vert_margin != o.vert_margin ||
           align != o.align || pages != o.pages || hyphenation != o.hyphenation || text_aa != o.text_aa ||
           book_styles != o.book_styles || progress_line != o.progress_line;
}

std::string letter_spacing_label(int v) {
    return v == 0 ? std::string("Normal") : strf("+%d%%", v);
}

std::string line_spacing_label(int v) {
    if (v == 0)
        return "Book";
    return strf("%d.%d\xC3\x97", v / 10, v % 10); // "1.4×"
}

std::string para_spacing_label(int v) {
    static const char* names[] = {"Book", "None", "Half line", "One line"};
    return names[std::clamp(v, 0, 3)];
}

std::string align_label(int v) {
    static const char* names[] = {"Book", "Justified", "Left"};
    return names[std::clamp(v, 0, 2)];
}

std::string text_aa_label(int v) {
    static const char* names[] = {"Grayscale", "RGB subpixels", "BGR subpixels", "Vertical RGB", "Vertical BGR"};
    return names[std::clamp(v, 0, TEXT_AA_COUNT - 1)];
}

} // namespace dr

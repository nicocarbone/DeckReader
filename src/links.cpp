#include "links.h"

#include "util.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dr {

namespace {

// The character at i and its length in bytes (1 for anything malformed).
std::string char_at(const std::string& s, size_t i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    return s.substr(i, std::min(n, s.size() - i));
}

std::vector<std::string> chars(const std::string& s) {
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size(); i += out.back().size())
        out.push_back(char_at(s, i));
    return out;
}

bool one_of(const std::string& s, std::initializer_list<const char*> list) {
    return std::any_of(list.begin(), list.end(), [&](const char* x) { return s == x; });
}

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

bool is_letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// i .. cccxcix, in one case: longer numerals spell words ("mix", "dim").
bool is_roman(const std::string& s) {
    const std::string l = to_lower(s);
    if (s != l && s != to_upper(s))
        return false;
    size_t i = 0;
    auto up_to_3 = [&](char c) {
        for (int n = 0; n < 3 && i < l.size() && l[i] == c; n++)
            i++;
    };
    auto pair = [&](const char* two) {
        if (l.compare(i, 2, two) != 0)
            return false;
        i += 2;
        return true;
    };
    auto digit = [&](char one, char five, const char* nine, const char* four) {
        if (pair(nine) || pair(four))
            return;
        if (i < l.size() && l[i] == five)
            i++;
        up_to_3(one);
    };
    up_to_3('c');
    digit('x', 'l', "xc", "xl");
    digit('i', 'v', "ix", "iv");
    return !l.empty() && i == l.size();
}

// "12", "12a", "a", "iv", "*", "¹²": a marker without brackets.
bool is_core(const std::string& s) {
    if (s.empty())
        return false;
    size_t d = 0;
    while (d < s.size() && is_digit(s[d]))
        d++;
    if (d > 0)
        return d <= 4 && (d == s.size() || (d + 1 == s.size() && is_letter(s[d])));
    if (s.size() == 1 && is_letter(s[0]))
        return true;
    if (is_roman(s))
        return true;
    const std::vector<std::string> cs = chars(s);
    if (cs.size() > 4)
        return false;
    auto all = [&](std::initializer_list<const char*> set) {
        return std::all_of(cs.begin(), cs.end(), [&](const std::string& c) { return one_of(c, set); });
    };
    return all({"*", "†", "‡", "§", "¶", "‖", "#", "∗"}) ||
           all({"⁰", "¹", "²", "³", "⁴", "⁵", "⁶", "⁷", "⁸", "⁹"});
}

} // namespace

std::string tidy_text(const std::string& text) {
    std::string out;
    bool space = false;
    for (size_t i = 0; i < text.size();) {
        const std::string c = char_at(text, i);
        i += c.size();
        if (one_of(c, {" ", "\t", "\n", "\r", "\f", "\xC2\xA0"})) {
            space = true;
            continue;
        }
        if (c == "\xC2\xAD" || c == "\xEF\xB8\x8E" || c == "\xEF\xB8\x8F" || c == "\xE2\x80\x8B")
            continue; // soft hyphen, variation selectors, zero-width space
        if (space && !out.empty())
            out += ' ';
        space = false;
        out += c;
    }
    return out;
}

std::string note_marker_core(const std::string& text) {
    std::string s = tidy_text(text);
    if (s.size() > 24)
        return "";
    auto strip_tail = [&] {
        while (!s.empty() && std::strchr(".:,", s.back()))
            s.pop_back();
    };
    strip_tail();
    // One pair of brackets, or a closing one alone ("3)").
    if (s.size() >= 3 && std::strchr("[({<", s.front()) && std::strchr("])}>", s.back()))
        s = trim(s.substr(1, s.size() - 2));
    else if (s.size() >= 2 && std::strchr(")]", s.back()))
        s.pop_back();
    strip_tail();
    // "note 1", "nota 3", "n. 2"
    const size_t sp = s.find(' ');
    if (sp != std::string::npos) {
        std::string word = to_lower(s.substr(0, sp));
        if (!word.empty() && word.back() == '.')
            word.pop_back();
        if (!one_of(word, {"note", "nota", "n", "fn", "footnote"}))
            return "";
        s = trim(s.substr(sp + 1));
    }
    return is_core(s) ? s : "";
}

bool is_note_marker(const std::string& text) {
    return !note_marker_core(text).empty();
}

bool is_back_link(const std::string& text) {
    std::string s = to_lower(tidy_text(text));
    while (s.size() >= 3 && std::strchr("[(", s.front()) && std::strchr("])", s.back()))
        s = trim(s.substr(1, s.size() - 2));
    return one_of(s, {"↩", "↑", "←", "⏎", "↵", "↖", "⤴", "⮐", "^", "«", "‹", "<", "<<", "back", "return", "volver", "regresar"});
}

std::string strip_note_marker(const std::string& text, const std::string& marker, bool linked) {
    std::string s = text;
    size_t i = 0;
    if (!linked) {
        const std::string core = note_marker_core(marker);
        if (core.empty())
            return s;
        const bool open = !s.empty() && std::strchr("[({", s[0]);
        if (open)
            i++;
        if (s.compare(i, core.size(), core) != 0)
            return s;
        i += core.size();
        const bool punct = i < s.size() && std::strchr("])}.:", s[i]);
        if (open && !punct)
            return s;
        // "a book": a letter alone is a word, not the note's letter.
        if (!punct && (is_letter(core[0]) || (i < s.size() && s[i] != ' ')))
            return s;
    }
    while (i < s.size() && std::strchr("])}.: ", s[i]))
        i++;
    return s.substr(i);
}

int step_link(const std::vector<PageLink>& links, int current, int dir, bool notes_only) {
    const int n = static_cast<int>(links.size());
    auto fits = [&](int i) { return !notes_only || links[static_cast<size_t>(i)].kind == PageLink::Note; };
    int i = current < 0 ? (dir > 0 ? 0 : n - 1) : current + dir;
    for (; i >= 0 && i < n; i += dir)
        if (fits(i))
            return i;
    return current >= 0 && current < n ? current : -1;
}

int link_at(const std::vector<PageLink>& links, float x, float y, float min_size) {
    int best = -1;
    float best_d = 0;
    for (size_t i = 0; i < links.size(); i++)
        for (const LinkRect& r : links[i].rects) {
            // How far outside the link itself the point is (0 = on it).
            const float dx = std::max({r.x - x, 0.0f, x - (r.x + r.w)});
            const float dy = std::max({r.y - y, 0.0f, y - (r.y + r.h)});
            if (dx > std::max(0.0f, (min_size - r.w) / 2) || dy > std::max(0.0f, (min_size - r.h) / 2))
                continue;
            const float d = dx * dx + dy * dy;
            if (best < 0 || d < best_d) {
                best = static_cast<int>(i);
                best_d = d;
            }
        }
    return best;
}

void Places::push(const std::string& xpointer) {
    if (xpointer.empty())
        return;
    places_.push_back(xpointer);
    if (places_.size() > MAX)
        places_.erase(places_.begin());
}

std::string Places::pop() {
    if (places_.empty())
        return {};
    std::string p = places_.back();
    places_.pop_back();
    return p;
}

const std::string& Places::top() const {
    static const std::string none;
    return places_.empty() ? none : places_.back();
}

} // namespace dr

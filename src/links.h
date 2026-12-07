// Links and notes in a book's text (D35): what a link on the screen is, and
// the rules that need no book engine (unit-tested). Finding the links and
// the notes in a book is in book_links.cpp; the controller side, the note
// panel and going back are in reader_screen.cpp.
#pragma once

#include <string>
#include <vector>

namespace dr {

// In pixels, on the screen.
struct LinkRect {
    int x = 0, y = 0, w = 0, h = 0;
};

struct PageLink {
    enum Kind {
        Note, // opens in the note panel
        Jump, // leads to another place in the book
        Web,  // an address: shown, never opened (no browser in game mode, D31)
    } kind = Jump;
    std::string target; // an id in the book, or the address ("https:", "mailto:")
    std::string text;   // "12", "[a]", "Chapter 3"
    std::vector<LinkRect> rects; // one for each line it is on
};

// A note as plain text.
struct NoteText {
    std::vector<std::string> paragraphs;
    bool more = false; // cut at NOTE_MAX_CHARS: the rest is in the book
};
constexpr int NOTE_MAX_CHARS = 2000;

// The text of a link that could be a note's number: "12", "[3]", "(a)",
// "iv", "*", "††", "¹²", "12a", "[note 1]". (Whether it is one depends on
// where it is and leads to as well: book_links.cpp.)
bool is_note_marker(const std::string& text);
// What identifies the note in such a text: "[12]." -> "12", "note 1" -> "1".
// "" if it isn't a marker.
std::string note_marker_core(const std::string& text);
// A link in a note that only leads back to the text: "↩", "^", "Back".
bool is_back_link(const std::string& text);
// A note's text without its own number at the start ("12. Text" -> "Text"),
// which the panel's title has. `linked`: the number was a link and is
// already gone; what may be left is its punctuation.
std::string strip_note_marker(const std::string& text, const std::string& marker, bool linked);
// Runs of white space as one space, none at the ends; soft hyphens and
// variation selectors (invisible) removed.
std::string tidy_text(const std::string& text);

// The link to highlight after `current` (-1 = none) going `dir` (+1 or -1).
// With none highlighted, the first (or, going back, the last). At the ends
// it stays. `notes_only` skips the others. -1 if there is none.
int step_link(const std::vector<PageLink>& links, int current, int dir, bool notes_only = false);
// The link at a point (pixels), or the nearest one whose tap area, at least
// `min_size` square, holds it: note numbers are tiny. -1 if none.
int link_at(const std::vector<PageLink>& links, float x, float y, float min_size);

// The places jumped from, to go back to: XPointers, never pages. The oldest
// is forgotten past MAX.
class Places {
public:
    static constexpr size_t MAX = 20;
    void push(const std::string& xpointer);
    // The last one, removed. "" if there is none.
    std::string pop();
    const std::string& top() const;
    bool empty() const { return places_.empty(); }
    size_t size() const { return places_.size(); }
    void clear() { places_.clear(); }

private:
    std::vector<std::string> places_;
};

} // namespace dr

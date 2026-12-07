// The links on a screen and the notes they lead to (D35), read from
// crengine's document. crengine merges an EPUB's files into one document
// and rewrites "file.xhtml#id" to "#id", so a target is found by its id.
// Books are untrusted: only those are followed, here; crengine's own goLink
// (which opens other files from the archive or the disk) is never called,
// and every walk over the document has a limit.
#include "book.h"

#include "util.h"

#include <algorithm>

#include <crengine.h>
#include <fb2def.h>
#include <ldomdocument.h>
#include <ldomnode.h>
#include <ldomxpointerex.h>
#include <ldomxrange.h>
#include <lvdocview.h>

namespace dr {

namespace {

constexpr size_t MAX_LINKS = 200; // on a screen
// Finding a screen's links takes a few ms; but crengine looks through the
// whole paragraph to measure a character, so huge ones would take seconds.
constexpr uint64_t MAX_MS = 300;
constexpr int MAX_DEPTH = 100;    // nested elements looked into
constexpr int MAX_NODES = 3000;   // looked at for one note or one paragraph

std::string utf8(const lString32& s) {
    return UnicodeToUtf8(s).c_str();
}

// The start of an element's text, `max` characters at most (crengine's own
// limit doesn't hold: it counts whole text nodes).
void add_text(ldomNode* n, int depth, int max, int& budget, lString32& out) {
    if (!n || depth > MAX_DEPTH || out.length() >= max || budget-- <= 0)
        return;
    if (n->isText()) {
        out += n->getText().substr(0, max - out.length());
        return;
    }
    for (int i = 0; i < n->getChildCount() && out.length() < max && budget > 0; i++)
        add_text(n->getChildNode(static_cast<lUInt32>(i)), depth + 1, max, budget, out);
}

std::string text_of(ldomNode* n, int max) {
    lString32 out;
    int budget = 200;
    add_text(n, 0, max, budget, out);
    return tidy_text(utf8(out));
}

bool is_heading(lUInt16 id) {
    return id == el_h1 || id == el_h2 || id == el_h3 || id == el_h4 || id == el_h5 || id == el_h6;
}

bool is_inline(ldomNode* n) {
    return n->getRendMethod() == erm_inline;
}

// An attribute's words (epub:type="noteref", role="doc-noteref").
bool has_word(const lString32& value, std::initializer_list<const char*> words) {
    for (const std::string& v : split(to_lower(utf8(value)), ' '))
        for (const char* w : words)
            if (v == w)
                return true;
    return false;
}

bool marked(ldomNode* n, std::initializer_list<const char*> types, std::initializer_list<const char*> roles) {
    return has_word(n->getAttributeValue(attr_type), types) || has_word(n->getAttributeValue(attr_role), roles);
}

// A note, or inside one or inside the notes, as the book marks it up.
bool in_marked_note(ldomNode* n) {
    for (int i = 0; n && i < MAX_DEPTH && n->getNodeId() != el_DocFragment; i++, n = n->getParentNode())
        if (n->getNodeId() == el_aside ||
            marked(n, {"footnote", "endnote", "rearnote", "note", "footnotes", "endnotes", "rearnotes"},
                   {"doc-footnote", "doc-endnote", "doc-endnotes"}))
            return true;
    return false;
}

// The paragraph (the block laid out as lines) that holds a node.
ldomNode* paragraph_of(ldomNode* n) {
    for (int i = 0; n && i < MAX_DEPTH; i++, n = n->getParentNode())
        if (n->isElement() && n->getRendMethod() == erm_final)
            return n;
    return nullptr;
}

bool is_file(ldomNode* n) {
    return n->getNodeId() == el_DocFragment || n->getNodeId() == el_body;
}

// A heading, the start of a file or a section that begins with a heading: a
// chapter, whatever its link's text looks like ("III").
bool leads_to_heading(ldomNode* n) {
    ldomNode* up = n;
    for (int i = 0; up && i < 4; i++, up = up->getParentNode())
        if (is_heading(up->getNodeId()))
            return true;
    for (int i = 0; n && n->isElement() && i < 12; i++) {
        if (is_heading(n->getNodeId()) || is_file(n))
            return true;
        n = is_inline(n) ? nullptr : n->getFirstChild();
    }
    return false;
}

// Whether a paragraph has words besides its links: a note's number is in
// running text; a number alone in its paragraph is an entry in a list of
// chapters or pages.
bool has_running_text(ldomNode* n, int depth, int& letters, int& budget) {
    if (!n || depth > MAX_DEPTH || budget-- <= 0)
        return false;
    if (n->isText()) {
        const lString32 t = n->getText();
        for (int i = 0; i < t.length() && letters < 3; i++) {
            const lChar32 c = t[i];
            letters += (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c < 0x2000) || c >= 0x3040;
        }
        return letters >= 3;
    }
    if (n->getNodeId() == el_a && n->hasAttribute(attr_href))
        return false;
    for (int i = 0; i < n->getChildCount(); i++)
        if (has_running_text(n->getChildNode(static_cast<lUInt32>(i)), depth + 1, letters, budget))
            return true;
    return false;
}

// Every <a> with an address in a range of the document, in order.
std::vector<ldomNode*> find_links(ldomXRange& range, uint64_t deadline) {
    std::vector<ldomNode*> out;
    auto add = [&](ldomNode* n) {
        if (n->isElement() && n->getNodeId() == el_a && n->hasAttribute(attr_href) && n->getChildCount() > 0 &&
            std::find(out.begin(), out.end(), n) == out.end())
            out.push_back(n);
    };
    ldomXPointerEx pos(range.getStart());
    const ldomXPointerEx end(range.getEnd());
    if (pos.isNull())
        return out;
    for (ldomNode* n = pos.getNode(); n; n = n->getParentNode())
        add(n); // one that began on the page before
    for (unsigned i = 0; pos.compare(end) < 0 && out.size() < MAX_LINKS; i++) {
        if (i % 256 == 0 && mono_ms() > deadline)
            break;
        add(pos.getNode());
        if (!pos.getNode()->isElement() || !pos.child(0))
            while (!pos.nextSibling())
                if (!pos.parent())
                    return out;
    }
    return out;
}

// Where a range's text is, a rectangle for each line: crengine's
// getSegmentRects, which measures the characters one by one until the line
// ends (16 s on a screen of a huge paragraph), with fewer steps and a limit.
void line_rects(ldomXRange& range, uint64_t deadline, std::vector<lvRect>& out) {
    ldomXPointerEx pos(range.getStart());
    const ldomXPointerEx end(range.getEnd());
    ldomNode* block = nullptr; // the paragraph of the last one
    if (pos.isNull() || (!pos.isText() && !pos.nextText()))
        return;
    do {
        if (pos.compare(end) >= 0)
            return;
        ldomNode* node = pos.getNode();
        const lString32 text = node->getText();
        int from = pos.getOffset(), to = text.length();
        if (node == end.getNode())
            to = std::min(to, end.getOffset());
        while (to > from && text[to - 1] == ' ')
            to--;
        auto measure = [&](int at, lvRect& r) { return ldomXPointer(node, at).getRectEx(r, true); };
        while (from < to) {
            if (mono_ms() > deadline)
                return;
            lvRect line, r;
            if (text[from] == ' ' || !measure(from, line)) {
                from++; // between lines, or hidden
                continue;
            }
            // The last character on the same line, between lo and hi: most
            // often the very last one. Some can't be measured.
            const int top = line.top;
            int lo = from, hi = to - 1;
            lvRect last = line;
            for (int mid = hi; lo < hi; mid = (lo + hi + 1) / 2) {
                int at = mid;
                while (at > lo && (text[at] == ' ' || (r = lvRect(), !measure(at, r))))
                    at--;
                if (at == lo || r.top == top) {
                    if (at > lo)
                        last = r;
                    lo = mid;
                } else {
                    hi = at - 1;
                }
            }
            line.extend(last);
            ldomNode* b = paragraph_of(node->getParentNode());
            if (!out.empty() && b == block && out.back().top == top)
                out.back().extend(line);
            else
                out.push_back(line);
            block = b;
            from = lo + 1;
        }
    } while (pos.nextText());
}

ldomNode* first_image(ldomNode* n, int depth) {
    if (!n || !n->isElement() || depth > 8)
        return nullptr;
    if (n->getNodeId() == el_img || n->getNodeId() == el_image)
        return n;
    for (int i = 0; i < std::min(n->getChildCount(), 50); i++)
        if (ldomNode* found = first_image(n->getChildNode(static_cast<lUInt32>(i)), depth + 1))
            return found;
    return nullptr;
}

// The element with an id, without adding the id to the document's table.
ldomNode* element_by_id(ldomDocument* doc, const lString32& id) {
    const lUInt32 index = doc->findAttrValueIndex(id.c_str());
    return index == 0xFFFFFFFFu ? nullptr : doc->getNodeById(index);
}

ldomNode* find_target(ldomDocument* doc, const std::string& target) {
    if (!doc || target.empty())
        return nullptr;
    const lString32 id = Utf8ToUnicode(target.c_str());
    if (ldomNode* n = element_by_id(doc, id))
        return n;
    return element_by_id(doc, DecodeHTMLUrlString(id)); // "nota%201"
}

// The address of a link that leads out of the book, to the web or to an
// e-mail address ("mailto:" stays). "" if it is something else.
std::string outside_address(const std::string& href) {
    const std::string address = trim(href), lower = to_lower(address);
    if (starts_with(lower, "http://") || starts_with(lower, "https://"))
        return address;
    // crengine puts the file's folder before "mailto:".
    const size_t mail = lower.find("mailto:");
    if (mail != std::string::npos && (mail == 0 || lower[mail - 1] == '/') && lower.find(':') == mail + 6)
        return address.substr(mail);
    return {};
}

// --- a note's text ------------------------------------------------------------

struct NoteWalk {
    NoteText note;
    std::string cur;
    int chars = 0, nodes = 0;
    bool number_linked = false; // the note's own number was a link, left out
    bool hidden = false;        // the note isn't shown in the text ("display: none")

    bool empty() const { return note.paragraphs.empty() && tidy_text(cur).empty(); }
    bool full() const { return note.more; }
    bool in_line(ldomNode* n) const {
        // What is hidden isn't laid out: only its style tells.
        return hidden ? !n->getStyle().isNull() && n->getStyle()->display == css_d_inline : is_inline(n);
    }
    void end_paragraph() {
        std::string t = tidy_text(cur);
        cur.clear();
        if (!t.empty())
            note.paragraphs.push_back(std::move(t));
    }
    void add(ldomNode* n, int depth, bool boxed) {
        if (!n || depth > MAX_DEPTH || full())
            return;
        if (++nodes > MAX_NODES) {
            note.more = true;
            return;
        }
        if (n->isText()) {
            lString32 t = n->getText();
            if (chars + t.length() > NOTE_MAX_CHARS) {
                t = t.substr(0, std::max(0, NOTE_MAX_CHARS - chars));
                note.more = true;
            }
            chars += t.length();
            cur += utf8(t);
            return;
        }
        const lUInt16 id = n->getNodeId();
        if (id == el_br) {
            cur += ' ';
            return;
        }
        if (id == el_script || id == el_style || (n->getRendMethod() == erm_invisible && !hidden))
            return;
        if (id == el_a && n->hasAttribute(attr_href) && n->getAttributeValue(attr_href).startsWith("#")) {
            // Links back to the text, and the note's own number.
            const std::string text = text_of(n, 32);
            if (is_back_link(text) || marked(n, {"backlink"}, {"doc-backlink"}))
                return;
            if (empty() && is_note_marker(text)) {
                number_linked = true;
                return;
            }
        }
        // Inline boxes (formulas) have blocks inside, but stay in the line.
        const bool box = boxed || id == el_inlineBox;
        const bool block = !box && !in_line(n);
        if (block)
            end_paragraph();
        for (int i = 0; i < n->getChildCount() && !full(); i++)
            add(n->getChildNode(static_cast<lUInt32>(i)), depth + 1, box);
        if (block)
            end_paragraph();
    }
};

bool has_id(ldomNode* n) {
    return n->hasAttribute(attr_id) || n->hasAttribute(attr_name);
}

// What a paragraph begins with.
struct Start {
    bool id = false, link = false, number = false, text = false;
};

void look_at_start(ldomNode* n, int depth, Start& s) {
    if (!n || depth > 12 || s.text)
        return;
    if (n->isText()) {
        const std::string t = tidy_text(utf8(n->getText()));
        if (!t.empty()) {
            s.text = true;
            s.number = is_note_marker(t.substr(0, t.find(' ')));
        }
        return;
    }
    s.id = s.id || has_id(n);
    if (n->getNodeId() == el_a && n->hasAttribute(attr_href))
        s.link = true;
    for (int i = 0; i < std::min(n->getChildCount(), 20) && !s.text; i++)
        look_at_start(n->getChildNode(static_cast<lUInt32>(i)), depth + 1, s);
}

bool is_inside(ldomNode* n, ldomNode* outer) {
    for (; n; n = n->getParentNode())
        if (n == outer)
            return true;
    return false;
}

// Adds the paragraphs after `from` that are still the same note: up to the
// next note, a heading, the next list item or the end of the file. The next
// note's first paragraph begins with a link (back to the text), or with a
// number and something to link to: in it, around it or just before it.
void add_following(ldomNode* from, NoteWalk& w) {
    ldomNode* n = from;
    bool id_before = false; // since the last paragraph
    for (int budget = 400; budget > 0 && !w.full(); budget--) {
        ldomNode* next = nullptr;
        for (ldomNode* s = n; s && s->getNodeId() != el_DocFragment; s = s->getParentNode())
            if ((next = s->getNextSibling()))
                break;
        if (!next)
            return;
        n = next;
        // Down to its first paragraph; what is beside it comes next round.
        for (int depth = 0; n->isElement() && depth < MAX_DEPTH; depth++) {
            const lUInt16 id = n->getNodeId();
            const lvdom_element_render_method method = n->getRendMethod();
            id_before = id_before || has_id(n);
            if (method == erm_invisible)
                break;
            if (is_heading(id) || id == el_hr)
                return;
            if (!w.empty() && (id == el_aside || id == el_dt || id == el_tr || id == el_section))
                return;
            // A list in this note is part of it.
            if (!w.empty() && id == el_li && (has_id(n) || is_inside(from, n->getParentNode())))
                return;
            if (method == erm_final) {
                Start s;
                s.id = id_before;
                look_at_start(n, 0, s);
                if (!w.empty() && (s.link || (s.id && s.number)))
                    return;
                w.add(n, 0, false);
                id_before = s.id && !s.text;
                break;
            }
            ldomNode* child = n->getFirstChild();
            if (!child)
                break;
            n = child;
        }
    }
}

} // namespace

std::vector<PageLink> Book::links() {
    std::vector<PageLink> out;
    ldomDocument* doc = view_ ? view_->getDocument() : nullptr;
    if (!doc || !configured_)
        return out;
    const uint64_t deadline = mono_ms() + MAX_MS;
    // Both pages of the screen at once: a link may go on from one to the
    // other.
    const int first = current_page(), last = std::min(page_count(), first + pages_per_screen()) - 1;
    ldomXRange screen;
    for (int page = first; page <= last; page++) {
        LVRef<ldomXRange> range = view_->getPageDocumentRange(page);
        if (range.isNull())
            continue;
        if (screen.isNull())
            screen = *range;
        else
            screen = ldomXRange(screen.getStart(), range->getEnd());
    }
    if (screen.isNull())
        return out;
    for (ldomNode* a : find_links(screen, deadline)) {
        if (mono_ms() > deadline)
            break;
        PageLink link;
        link.text = text_of(a, 64);
        const lString32 href = a->getAttributeValue(attr_href);
        if (href.startsWith("#")) {
            link.target = utf8(href.substr(1));
            ldomNode* target = find_target(doc, link.target);
            if (!target)
                continue; // it leads nowhere
            const bool ref = marked(a, {"noteref"}, {"doc-noteref"});
            // Back to the text: from the notes, which come after it.
            const bool back = marked(a, {"backlink"}, {"doc-backlink"}) ||
                              (!ref && ldomXPointerEx(target, 0).compare(ldomXPointerEx(a, 0)) <= 0);
            int letters = 0, budget = MAX_NODES;
            const bool note = ref ? !is_file(target)
                                  : !leads_to_heading(target) &&
                                        (in_marked_note(target) ||
                                         (is_note_marker(link.text) &&
                                          has_running_text(paragraph_of(a), 0, letters, budget)));
            if (note && !back)
                link.kind = PageLink::Note;
        } else {
            link.target = outside_address(utf8(href));
            if (link.target.empty())
                continue; // a file that isn't in the book
            link.kind = PageLink::Web;
        }
        // Where it is: only the part on the screen, as a link may wrap the
        // whole book.
        const ldomXRange whole(a, true);
        ldomXRange part(whole, screen);
        std::vector<lvRect> rects;
        if (!part.isNull())
            line_rects(part, deadline, rects);
        lvRect image;
        if (rects.empty())
            if (ldomNode* img = first_image(a, 0))
                if (ldomXPointer(img, 0).getRectEx(image))
                    rects.push_back(image);
        for (const lvRect& r : rects) {
            lvPoint p0 = r.topLeft(), p1 = r.bottomRight();
            if (view_->docToWindowPoint(p0) && view_->docToWindowPoint(p1, true) && p1.x > p0.x && p1.y > p0.y)
                link.rects.push_back({p0.x, p0.y, p1.x - p0.x, p1.y - p0.y});
        }
        if (!link.rects.empty())
            out.push_back(std::move(link));
    }
    return out;
}

NoteText Book::note(const std::string& target, const std::string& marker) {
    ldomNode* n = find_target(view_ ? view_->getDocument() : nullptr, target);
    if (!n)
        return {};
    NoteWalk w;
    // The note's own number goes: the panel's title has it. It may be all
    // there is in the first paragraph ("1" in a cell of its own).
    auto strip_number = [&] {
        if (w.note.paragraphs.empty())
            return;
        std::string& p = w.note.paragraphs.front();
        p = strip_note_marker(p, marker, w.number_linked);
        if (p.empty() || (is_note_marker(p) && note_marker_core(p) == note_marker_core(marker)))
            w.note.paragraphs.erase(w.note.paragraphs.begin());
    };
    // Hidden, for readers that show notes in panels: the text in it (or
    // around it) is the note, not what comes after it in the book.
    ldomNode* hidden = n;
    while (hidden && hidden->getRendMethod() == erm_invisible && text_of(hidden, 8).empty())
        hidden = hidden->getParentNode();
    if (hidden && hidden->getRendMethod() == erm_invisible) {
        w.hidden = true;
        w.add(hidden, 0, false);
        w.end_paragraph();
        strip_number();
        if (!w.empty())
            return std::move(w.note);
        w = NoteWalk{};
    }
    // A block of its own (a list item, an aside, a div) is the whole note.
    // An anchor in a paragraph, a paragraph or a heading is where the note
    // begins.
    const bool in_line = is_inline(n) || n->getRendMethod() == erm_invisible;
    ldomNode* block = in_line ? paragraph_of(n) : n;
    if (!block)
        block = n;
    w.add(block, 0, false);
    w.end_paragraph();
    strip_number();
    const bool nothing_yet = w.empty();
    if (in_line || block->getNodeId() == el_p || is_heading(block->getNodeId()) || nothing_yet) {
        add_following(block, w);
        w.end_paragraph();
        if (nothing_yet)
            strip_number();
    }
    return std::move(w.note);
}

std::string Book::target_position(const std::string& target) {
    ldomNode* n = find_target(view_ ? view_->getDocument() : nullptr, target);
    if (!n)
        return {};
    ldomXPointerEx p(n, 0);
    // An empty anchor has no place of its own: the text after it has.
    if (is_inline(n) || n->getRendMethod() == erm_invisible)
        if (!first_image(n, 0))
            p.nextVisibleText();
    return utf8(p.isNull() ? ldomXPointer(n, 0).toString() : p.toString());
}

} // namespace dr

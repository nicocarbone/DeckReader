#!/usr/bin/env python3
"""Write deliberately malformed EPUBs for the archive-hardening tests (D5, D22).

    tests/make-hostile-epubs.py DIR

  nested.epub        a ZIP (no EPUB mimetype) holding another .epub
  size-mismatch.epub central directory says 1000 bytes, local header says
                     2 GB; the entry really inflates to 20 MB
  many-small.epub    40 entries just under 1 MB each, ~1000:1 compressed
  bad-zip64.epub     a ZIP64 extra field whose Size runs past the data

And small, well-formed books for rendering tests (D26):

  vs-with.epub       back-links written "↩︎" (U+21A9 U+FE0E), as Standard
                     Ebooks does, and "↩️" (U+FE0F)
  vs-without.epub    the same text without the variation selectors
  code.epub, kbd.epub the same sentences, with words in <code> or <kbd> (D40)
  line-art.epub      one page holding a black-on-transparent PNG
  background-art.epub the same PNG as a CSS background image (D36)

And books for the links and notes (D35):

  notes.epub         notes marked up in every way met in real books, and
                     links that look like notes but aren't
  links-hostile.epub links that lead nowhere, to themselves, out of the
                     book; a link around the whole book; a huge note; deep
                     nesting; far too many links on a page
"""

import base64
import os
import random
import struct
import sys
import zipfile
import zlib

CONTAINER = (b'<?xml version="1.0"?><container version="1.0" '
             b'xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles>'
             b'<rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/>'
             b'</rootfiles></container>')


def epub(path, extra):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr(zipfile.ZipInfo("mimetype"), "application/epub+zip")
        z.writestr("META-INF/container.xml", CONTAINER)
        for name, data in extra:
            z.writestr(name, data)


OPF = """<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="id">
<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>Test</dc:title>
<dc:language>en</dc:language><dc:identifier id="id">deckreader-test</dc:identifier></metadata>
<manifest><item id="c" href="c.xhtml" media-type="application/xhtml+xml"/>
<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>%s</manifest>
<spine toc="ncx"><itemref idref="c"/></spine></package>"""

NCX = """<?xml version="1.0" encoding="utf-8"?>
<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1"><head/>
<docTitle><text>Test</text></docTitle><navMap><navPoint id="p" playOrder="1">
<navLabel><text>Notes</text></navLabel><content src="c.xhtml"/></navPoint></navMap></ncx>"""


def text_epub(path, paragraphs, images=()):
    """A one-chapter book; `images` are (name, PNG bytes) next to it."""
    body = "".join("<p>%s</p>" % p for p in paragraphs)
    chapter = ('<?xml version="1.0" encoding="utf-8"?><html xmlns="http://www.w3.org/1999/xhtml">'
               "<head><title>Notes</title></head><body>%s</body></html>" % body)
    items = "".join('<item id="i%d" href="%s" media-type="image/png"/>' % (i, n) for i, (n, _) in enumerate(images))
    epub(path, [("OEBPS/content.opf", OPF % items), ("OEBPS/toc.ncx", NCX), ("OEBPS/c.xhtml", chapter.encode())]
         + [("OEBPS/" + n, data) for n, data in images])


def book_epub(path, chapters):
    """A book of several files; `chapters` are (name, body HTML)."""
    items = "".join('<item id="f%d" href="%s" media-type="application/xhtml+xml"/>' % (i, n)
                    for i, (n, _) in enumerate(chapters))
    spine = "".join('<itemref idref="f%d"/>' % i for i in range(len(chapters)))
    opf = ('<?xml version="1.0" encoding="utf-8"?><package xmlns="http://www.idpf.org/2007/opf" version="2.0" '
           'unique-identifier="id"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>Links</dc:title>'
           '<dc:language>en</dc:language><dc:identifier id="id">deckreader-links</dc:identifier></metadata>'
           '<manifest>%s</manifest><spine>%s</spine></package>' % (items, spine))
    page = ('<?xml version="1.0" encoding="utf-8"?><html xmlns="http://www.w3.org/1999/xhtml" '
            'xmlns:epub="http://www.idpf.org/2007/ops"><head><title>T</title></head><body>%s</body></html>')
    epub(path, [("OEBPS/content.opf", opf)] + [("OEBPS/" + n, (page % b).encode()) for n, b in chapters])


# Each paragraph has one link; its text says what the link is for.
NOTES_TEXT = """<h1>One</h1>
<p>A marked reference<a epub:type="noteref" href="notes.xhtml#marked">1</a> in a sentence.</p>
<p id="r2">A plain number<a href="notes.xhtml#plain"><sup>2</sup></a> in a sentence.</p>
<p id="r3">A number in brackets<sup><a href="notes.xhtml#after">[3]</a></sup> in a sentence.</p>
<p>An anchor in the note<a href="notes.xhtml#anchor">*</a> in a sentence.</p>
<p id="r5">A list in the same file<a href="#item">(a)</a> in a sentence.</p>
<p>A table of notes<a href="#cell">7</a> in a sentence.</p>
<p>A word for a reference <a role="doc-noteref" href="notes.xhtml#aside">see below</a> in a sentence.</p>
<p>A marked note <a href="notes.xhtml#aside">without a number</a> in a sentence.</p>
<p>Words that lead <a href="two.xhtml#middle">to another chapter</a> in a sentence.</p>
<p>A numeral that leads to a chapter <a href="two.xhtml">II</a> in a sentence.</p>
<p><a href="two.xhtml#middle">12</a></p>
<p>A place on the web, <a href="https://example.org/a?b=c">a site</a>, in a sentence.</p>
<p>A letter to <a href="mailto:someone@example.org">someone</a> in a sentence.</p>
<ol><li id="item"><p>The list's note.</p><p>It goes on.</p><p><a href="#r5">\u21a9</a></p></li>
<li id="item2"><p>Not this one.</p></li></ol>
<table><tr><td id="cell">7</td><td>The table's note.</td></tr><tr><td>8</td><td>Nor this one.</td></tr></table>
"""
NOTES_TWO = "<h1>Two</h1>" + "<p>%s</p>" % ("Some words to fill the page. " * 20) * 12 + \
    '<p id="middle">The middle of the second chapter.</p>' + "<p>%s</p>" % ("And some more words. " * 20) * 6
NOTES_NOTES = """<h1>Notes</h1>
<aside epub:type="footnote" id="marked"><p>1. The marked note.</p></aside>
<p id="plain"><a href="one.xhtml#r2">2</a>. The plain note.</p><p>Its second para\u00adgraph.</p>
<p id="after"><a href="one.xhtml#r3">[3]</a> The note after it. <a href="one.xhtml#r3">Back</a></p>
<p><a id="anchor"></a>* The anchor's note, <i>in italics</i>.</p>
<h2>More</h2><p>Not a note.</p>
<aside epub:type="footnote" id="aside"><p>The aside's note.</p></aside>
"""

# The fourth audit (D39): more ways to write notes. Each paragraph has one
# link, as above.
NOTES2_TEXT = """<h1>One</h1>
<p>An anchor before the note<a href="notes.xhtml#before1">1</a> in a sentence.</p>
<p>The one after it<a href="notes.xhtml#before2">2</a> in a sentence.</p>
<p>A note with a list<a href="notes.xhtml#list">3</a> in a sentence.</p>
<p>A hidden note<a epub:type="noteref" href="#hidden">4</a> in a sentence.</p>
<p>A note with a heading<a epub:type="noteref" href="notes.xhtml#headed">5</a> in a sentence.</p>
<p>A paragraph before a wrapped one<a href="notes.xhtml#wrap1">6</a> in a sentence.</p>
<p>A heading for a note<a epub:type="noteref" href="notes.xhtml#heading">7</a> in a sentence.</p>
<p>A hidden anchor<a href="notes.xhtml#nothing">8</a> in a sentence.</p>
<p>A place on the web, <a href=" https://example.org ">spaces</a>, in a sentence.</p>
<p>A letter <a href="mailto:a@example.org?body=https://example.org">with a body</a> in a sentence.</p>
<p>Not a letter <a href="javascript:mailto:alert(1)">at all</a> in a sentence.</p>
<aside epub:type="footnote" id="hidden" style="display: none"><p>The <i>hidden</i> note.</p><p>All of it.</p></aside>
<p>Not a note, but the text after it.</p>
"""
NOTES2_NOTES = """<h1>Notes</h1>
<div><a id="before1"></a><p>1. The first.</p><p>It goes on.</p><a id="before2"></a><p>2. The second.</p></div>
<hr/><p id="list">3. A list:</p><ul><li>Item A</li><li>Item B</li></ul><p>And the end.</p>
<hr/><aside epub:type="footnote" id="headed"><h3>Note 5</h3><p>The headed note.</p></aside>
<hr/><p id="wrap1">6. The sixth.</p><div id="wrap2"><p>7. The seventh.</p></div>
<h4 id="heading">Seven</h4><p>The note under its heading.</p>
<h4>Eight</h4><div><span id="nothing" style="display: none"></span><p>8. The eighth.</p></div>
"""


def png_rgba(w, h, pixel):
    """A PNG from pixel(x, y) -> (r, g, b, a)."""
    raw = b"".join(b"\0" + b"".join(bytes(pixel(x, y)) for x in range(w)) for y in range(h))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def patch_sizes(path, entry, central_size, local_size):
    """Rewrite the uncompressed size of `entry` in the central directory and
    in its local header to different values."""
    data = bytearray(open(path, "rb").read())
    name = entry.encode()
    # Central directory header: signature, ..., uncompressed size at +24,
    # name length at +28, name at +46, local header offset at +42.
    c = 0
    while True:
        c = data.find(b"PK\x01\x02", c)
        assert c >= 0, "entry not found"
        nlen = struct.unpack_from("<H", data, c + 28)[0]
        if data[c + 46:c + 46 + nlen] == name:
            break
        c += 4
    local = struct.unpack_from("<I", data, c + 42)[0]
    struct.pack_into("<I", data, c + 24, central_size)
    struct.pack_into("<I", data, local + 22, local_size)
    open(path, "wb").write(bytes(data))


def bad_zip64(path):
    """A stored entry whose local header claims ZIP64 sizes, with an extra
    field whose Size (28) runs past the 8 bytes actually present."""
    name = b"OEBPS/x.xhtml"
    body = b"<html/>"
    extra = struct.pack("<HH", 0x0001, 28) + b"\x01" * 8
    local = struct.pack("<IHHHHHIIIHH", 0x04034B50, 45, 0, 0, 0, 0, 0, 0xFFFFFFFF, 0xFFFFFFFF, len(name), len(extra))
    entry = local + name + extra + body
    central = struct.pack("<IHHHHHHIIIHHHHHII", 0x02014B50, 45, 45, 0, 0, 0, 0, 0, len(body), len(body),
                          len(name), 0, 0, 0, 0, 0, 0) + name
    end = struct.pack("<IHHHHIIH", 0x06054B50, 0, 0, 1, 1, len(central), len(entry), 0)
    open(path, "wb").write(entry + central + end)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    with zipfile.ZipFile(os.path.join(out, "nested.epub"), "w") as z:
        z.writestr("readme.txt", "hi")
        z.writestr("inner.epub", b"PK\x05\x06" + b"\0" * 18)
    epub(os.path.join(out, "size-mismatch.epub"), [("OEBPS/ch1.xhtml", b"a" * (20 << 20))])
    patch_sizes(os.path.join(out, "size-mismatch.epub"), "OEBPS/ch1.xhtml", 1000, 0x7FFFFFFF)
    epub(os.path.join(out, "many-small.epub"), [("OEBPS/c%02d.xhtml" % i, b"\0" * 900000) for i in range(40)])
    bad_zip64(os.path.join(out, "bad-zip64.epub"))
    notes = ["%d. A note about chapter %d, as in an endnotes section. <a href=\"#\">\u21a9%s</a>" % (i, i, vs)
             for i in range(1, 13) for vs in ("\ufe0e", "\ufe0f")]
    text_epub(os.path.join(out, "vs-with.epub"), notes)
    text_epub(os.path.join(out, "vs-without.epub"), [n.replace("\ufe0e", "").replace("\ufe0f", "") for n in notes])
    for tag in ("code", "kbd"):
        text_epub(os.path.join(out, tag + ".epub"),
                  ["Sentence %d has <%s>some code</%s> in the middle." % (i, tag, tag) for i in range(1, 9)])
    # Black ink (a frame and a cross) on a transparent background, like an
    # engraving in a Standard Ebooks book.
    ink = lambda x, y: (0, 0, 0, 255) if min(x, y, 299 - x, 299 - y) < 8 or abs(x - y) < 5 else (0, 0, 0, 0)
    text_epub(os.path.join(out, "line-art.epub"), ['<img src="art.png" alt="Line art"/>'],
              [("art.png", png_rgba(300, 300, ink))])
    # The same picture as a background: decoration (and MathML's radical
    # sign), never on a plate.
    # (A data: URL, as the radical's: a relative url() in a style attribute
    # isn't resolved against the book.)
    art = base64.b64encode(png_rgba(300, 300, ink)).decode()
    chapter = ('<?xml version="1.0" encoding="utf-8"?><html xmlns="http://www.w3.org/1999/xhtml">'
               '<head><title>Background</title></head><body><div style="width: 300px; height: 300px; '
               'background-image: url(data:image/png;base64,%s); background-repeat: no-repeat">'
               '\u00a0</div></body></html>' % art)
    epub(os.path.join(out, "background-art.epub"),
         [("OEBPS/content.opf", OPF % ""), ("OEBPS/toc.ncx", NCX), ("OEBPS/c.xhtml", chapter.encode())])
    book_epub(os.path.join(out, "notes.epub"),
              [("one.xhtml", NOTES_TEXT), ("two.xhtml", NOTES_TWO), ("notes.xhtml", NOTES_NOTES)])
    book_epub(os.path.join(out, "notes2.epub"), [("one.xhtml", NOTES2_TEXT), ("notes.xhtml", NOTES2_NOTES)])
    # Links that begin on one page and end on the next.
    book_epub(os.path.join(out, "links-spread.epub"), [
        ("one.xhtml", "".join('<p>%s <a href="two.xhtml">%s</a></p>' % ("w" * (i % 7), "Link %d is long. " % i * 12)
                              for i in range(200))),
        ("two.xhtml", "<p>Two.</p>")])
    # What could take long on one screen (words that don't compress so well
    # that the book is refused).
    rnd = random.Random(1)
    word = lambda: "".join(rnd.choice("abcdefghijklmnopqrstuvwxyz") for _ in range(rnd.randint(2, 9)))
    book_epub(os.path.join(out, "links-slow.epub"), [
        ("hidden.xhtml", "<p>Words.</p>" + "".join('<a id="%s" href="#x"></a><b></b>' % word() for _ in range(30000)) +
         '<p id="x">Words.</p>'),
        ("long.xhtml", '<p><a href="end.xhtml#e">%s</a></p>' % " ".join(word() for _ in range(30000))),
        ("spans.xhtml", '<p><a href="end.xhtml#e">%s</a></p>' % " ".join("<i>%s</i> %s" % (word(), word())
                                                                   for _ in range(15000))),
        ("end.xhtml", '<p id="e">The end.</p>'),
    ])
    book_epub(os.path.join(out, "links-hostile.epub"), [
        ("nowhere.xhtml", "".join("<p>A sentence with a link<a %s>9</a> in it.</p>" % a for a in (
            'href="#nowhere"', 'href="gone.xhtml#x"', 'href="../../../../etc/passwd"', 'href="file:///etc/passwd"',
            'href="javascript:alert(1)"', 'href=""', 'href="#"', 'href="res://x"', 'id="here" href="#here"'))),
        ("wrapped.xhtml", '<a href="deep.xhtml#deep">%s</a>' % ("<p>%s</p>" % ("All of it is a link. " * 30) * 300)),
        ("many.xhtml", "<p>Words %s words.</p>" % ('<a href="deep.xhtml#huge">1</a> ' * 4000)),
        ("deep.xhtml", '<p>Words<a href="#deep">1</a> and<a href="#huge">2</a> and<a href="#empty">3</a> words.</p>'
                       '<div id="deep">%sDeep.%s</div><div id="huge"><p>%s</p></div><div id="empty"></div>'
                       % ("<span>" * 400, "</span>" * 400, "A very long note. " * 20000)),
    ])
    return 0


if __name__ == "__main__":
    sys.exit(main())

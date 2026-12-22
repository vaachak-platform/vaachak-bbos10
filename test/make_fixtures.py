#!/usr/bin/env python3
"""Fixtures for test/engine-extras.sh: an EPUB with notes, one with a cover, a
comic, text files and a tiny StarDict dictionary. Usage: make_fixtures.py <sd_root> <work_dir>"""
import os
import struct
import sys
import zipfile
import zlib

sd, work = sys.argv[1], sys.argv[2]
os.makedirs(os.path.join(sd, "books"), exist_ok=True)

with zipfile.ZipFile(os.path.join(sd, "books", "notes.epub"), "w") as z:
    z.writestr("mimetype", "application/epub+zip", compress_type=zipfile.ZIP_STORED)
    z.writestr("META-INF/container.xml",
               '<?xml version="1.0"?><container version="1.0" '
               'xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles>'
               '<rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/>'
               "</rootfiles></container>")
    z.writestr("OEBPS/content.opf",
               '<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0" '
               'unique-identifier="i"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/">'
               '<dc:identifier id="i">x</dc:identifier><dc:title>Notes test</dc:title>'
               "<dc:language>en</dc:language></metadata><manifest>"
               '<item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>'
               '<item id="c" href="text/ch.xhtml" media-type="application/xhtml+xml"/>'
               '<item id="n" href="text/endnotes.xhtml" media-type="application/xhtml+xml"/>'
               '</manifest><spine><itemref idref="c"/><itemref idref="n"/></spine></package>')
    z.writestr("OEBPS/nav.xhtml",
               '<?xml version="1.0"?><html xmlns="http://www.w3.org/1999/xhtml" '
               'xmlns:epub="http://www.idpf.org/2007/ops"><head><title>t</title></head><body>'
               '<nav epub:type="toc"><ol><li><a href="text/ch.xhtml">One</a></li>'
               '<li><a href="text/endnotes.xhtml">Notes</a></li></ol></nav></body></html>')
    z.writestr("OEBPS/text/ch.xhtml",
               '<?xml version="1.0"?><html xmlns="http://www.w3.org/1999/xhtml" '
               'xmlns:epub="http://www.idpf.org/2007/ops"><head><title>t</title></head><body>\n'
               '<p>The first claim of the chapter needs a source<a href="endnotes.xhtml#note-1" '
               'id="noteref-1" epub:type="noteref">1</a> and then the story goes on for a while.</p>\n'
               '<p>A second remark with a same page note<a href="#fn2" epub:type="noteref">2</a> here.</p>\n'
               '<aside epub:type="footnote" id="fn2"><p>This is the same-file footnote, with <i>some</i> '
               "emphasis &amp; an entity.</p></aside>\n"
               "<p>That is the history\u2019s end.</p>\n</body></html>")
    z.writestr("OEBPS/text/endnotes.xhtml",
               '<?xml version="1.0"?><html xmlns="http://www.w3.org/1999/xhtml" '
               'xmlns:epub="http://www.idpf.org/2007/ops"><head><title>t</title></head><body>'
               '<section epub:type="endnotes"><ol><li id="note-1" epub:type="endnote"><p>Smith, '
               "<i>A History of Things</i>, 1901, p. 42. "
               '<a href="ch.xhtml#noteref-1" epub:type="backlink">&#x21A9;</a></p></li></ol></section>'
               "</body></html>")



def png(width, height, colour):
    """A plain picture."""
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    rows = (b"\0" + bytes(colour) * width) * height
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


# A cover named only in the EPUB 2 way, and a page with a picture on it.
cover = png(60, 90, (0, 168, 223))
with open(os.path.join(work, "cover.png"), "wb") as f:
    f.write(cover)
with zipfile.ZipFile(os.path.join(sd, "books", "covered.epub"), "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("mimetype", "application/epub+zip", compress_type=zipfile.ZIP_STORED)
    z.writestr("META-INF/container.xml",
               '<?xml version="1.0"?><container version="1.0" '
               'xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles>'
               '<rootfile full-path="content.opf" media-type="application/oebps-package+xml"/>'
               "</rootfiles></container>")
    z.writestr("content.opf",
               '<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="2.0" '
               'unique-identifier="i"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/">'
               '<dc:identifier id="i">c</dc:identifier><dc:title>Covered</dc:title><dc:language>en</dc:language>'
               '<meta name="cover" content="pic"/></metadata><manifest>'
               '<item id="pic" href="art/front.png" media-type="image/png"/>'
               '<item id="c" href="c.xhtml" media-type="application/xhtml+xml"/>'
               '</manifest><spine><itemref idref="c"/></spine></package>')
    z.writestr("art/front.png", cover)
    z.writestr("c.xhtml",
               '<?xml version="1.0"?><html xmlns="http://www.w3.org/1999/xhtml"><head><title>t</title></head><body>'
               '<p><img src="art/front.png" alt="front"/></p>'
               + "".join("<p>Paragraph %d has a few words of its own to find again.</p>" % i for i in range(60))
               + "</body></html>")

with zipfile.ZipFile(os.path.join(sd, "books", "comic.cbz"), "w") as z:
    for number in (1, 2, 10):
        z.writestr("Pages/page %d.png" % number, png(8, 12, (number * 20, 0, 0)))

english = ("Title page line\n\nCHAPTER I.\n\nIt was a \u201cdark\u201d and stormy night.\n"
           "This line continues the paragraph.\n\nCHAPTER II.\n\n"
           + "\n\n".join("Paragraph %d of the second chapter." % i for i in range(50)))
with open(os.path.join(work, "en.txt"), "wb") as f:
    f.write(english.replace("\n", "\r\n").encode("cp1252"))
with open(os.path.join(work, "hi.txt"), "wb") as f:
    f.write("\u0905\u0927\u094d\u092f\u093e\u092f \u0967\n\n"
            "\u092f\u0939 \u090f\u0915 \u092a\u0930\u0940\u0915\u094d\u0937\u0923 \u0939\u0948\u0964\n".encode())

folder = os.path.join(sd, "dict", "test")
os.makedirs(folder, exist_ok=True)
words = {"run": "to move swiftly on foot", "turtle": "a reptile with a shell", "wonder": "amazement"}
data, index = b"", b""
for word, meaning in sorted(words.items()):
    body = meaning.encode()
    index += word.encode() + b"\0" + struct.pack(">II", len(data), len(body))
    data += body
with open(os.path.join(folder, "test.dict"), "wb") as f:
    f.write(data)
with open(os.path.join(folder, "test.idx"), "wb") as f:
    f.write(index)
with open(os.path.join(folder, "test.ifo"), "w") as f:
    f.write("StarDict's dict ifo file\nversion=2.4.2\nwordcount=%d\nidxfilesize=%d\n"
            "bookname=Tiny Test Dictionary\nsametypesequence=m\n" % (len(words), len(index)))


# A harder one: words out of order, one with two entries, another form in a
# .syn, 64-bit offsets, HTML, a picture between the texts, and definitions in
# a dictzip file with chunks small enough that they span several.
def dictzip(raw, size):
    packer = zlib.compressobj(9, zlib.DEFLATED, -15)
    chunks = [packer.compress(raw[at:at + size]) + packer.flush(zlib.Z_FULL_FLUSH) for at in range(0, len(raw), size)]
    table = struct.pack("<HHH", 1, size, len(chunks)) + b"".join(struct.pack("<H", len(c)) for c in chunks)
    extra = b"RA" + struct.pack("<H", len(table)) + table
    return (b"\x1f\x8b\x08\x0c" + bytes(6) + struct.pack("<H", len(extra)) + extra + b"hard.dict\0" + b"".join(chunks) +
            packer.flush() + struct.pack("<II", zlib.crc32(raw), len(raw)))


folder = os.path.join(sd, "dict", "hard")
os.makedirs(folder, exist_ok=True)
long_text = " ".join("part%d" % i for i in range(400))
entries = [("zeal", "keenness"), ("Bank", "a family name"), ("bank", "the side of a river"),
           ("bank", "a place for money"), ("go", "to move along"), ("long", long_text)]
data, index = b"", b""
for word, meaning in entries:
    body = b"P" + struct.pack(">I", 3) + b"\0\1\2" + b"h<b>" + meaning.encode() + b"</b>\0"
    index += word.encode() + b"\0" + struct.pack(">QI", len(data), len(body))
    data += body
with open(os.path.join(folder, "hard.dict.dz"), "wb") as f:
    f.write(dictzip(data, 100))
with open(os.path.join(folder, "hard.idx"), "wb") as f:
    f.write(index)
with open(os.path.join(folder, "hard.syn"), "wb") as f:
    f.write(b"went\0" + struct.pack(">I", 4))
with open(os.path.join(folder, "hard.ifo"), "w") as f:
    f.write("StarDict's dict ifo file\nversion=3.0.0\nwordcount=%d\nidxfilesize=%d\nidxoffsetbits=64\n"
            "bookname=Hard Test Dictionary\n" % (len(entries), len(index)))

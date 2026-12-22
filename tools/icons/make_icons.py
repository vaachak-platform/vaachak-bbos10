#!/usr/bin/env python3
"""Draw Vaachak Leisure's action-bar and tab icons (81x81 white strokes, transparent).

BB10 tints action-bar icons itself, so they are plain white on transparent.
Run after changing a shape:  python3 tools/icons/make_icons.py
Writes app/assets/images/ic_*.png, the tab_*.png below and the text selection handles select_*.png.
"""
from pathlib import Path

from PIL import Image, ImageDraw

SIZE = 81
SCALE = 4  # draw large, then downsample for smooth edges
OUT = Path(__file__).resolve().parents[2] / "app" / "assets" / "images"
W = 6 * SCALE  # stroke width


def canvas():
    img = Image.new("RGBA", (SIZE * SCALE, SIZE * SCALE), (0, 0, 0, 0))
    return img, ImageDraw.Draw(img)


def p(*xy):
    """Scale 0-24 design units (like the mockup's SVG viewBox) to pixels."""
    k = SIZE * SCALE / 24.0
    return [v * k for v in xy]


def line(d, pts):
    d.line(p(*[c for pt in pts for c in pt]), fill="white", width=W, joint="curve")
    for x, y in (pts[0], pts[-1]):
        r = W / 2
        cx, cy = p(x, y)
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill="white")


def save(img, name):
    img.resize((SIZE, SIZE), Image.LANCZOS).save(OUT / name)


def book(d):
    line(d, [(4, 5.5), (8, 4.6), (12, 6.3), (16, 4.6), (20, 5.5), (20, 18.5), (16, 17.6), (12, 19.3), (8, 17.6),
             (4, 18.5), (4, 5.5)])
    line(d, [(12, 6.3), (12, 19.3)])


def icons():
    img, d = canvas()
    d.ellipse(p(4.5, 4.5, 17.5, 17.5), outline="white", width=W)
    line(d, [(16, 16), (20.5, 20.5)])
    save(img, "ic_search.png")

    img, d = canvas()
    line(d, [(7, 4), (7, 20)]); line(d, [(3.5, 16.5), (7, 20), (10.5, 16.5)])
    line(d, [(17, 20), (17, 4)]); line(d, [(13.5, 7.5), (17, 4), (20.5, 7.5)])
    save(img, "ic_sort.png")

    img, d = canvas(); book(d); save(img, "ic_continue.png")
    img, d = canvas(); book(d); save(img, "tab_books.png")

    img, d = canvas()
    for y in (6, 12, 18):
        line(d, [(8, y), (20, y)])
        cx, cy = p(4.2, y); r = W * 0.7
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill="white")
    save(img, "ic_contents.png")

    img, d = canvas()
    line(d, [(6, 3.5), (18, 3.5), (18, 20.5), (12, 16), (6, 20.5), (6, 3.5)])
    save(img, "ic_bookmark.png")

    img, d = canvas()
    d.polygon(p(6, 3.5, 18, 3.5, 18, 20.5, 12, 16, 6, 20.5), fill="white")
    save(img, "ic_bookmarked.png")

    img, d = canvas()
    line(d, [(3, 19), (8, 5), (13, 19)]); line(d, [(5, 14), (11, 14)])
    line(d, [(15, 12), (20, 12), (20, 19)]); d.ellipse(p(14.5, 14.5, 20, 19.5), outline="white", width=W)
    save(img, "ic_text.png")

    img, d = canvas()
    d.ellipse(p(3, 3, 21, 21), outline="white", width=W)
    line(d, [(12, 11), (12, 17)])
    cx, cy = p(12, 7.5); r = W * 0.7
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill="white")
    save(img, "ic_info.png")

    img, d = canvas(); line(d, [(5, 12.5), (9.5, 17), (19, 7.5)]); save(img, "ic_finished.png")

    img, d = canvas()
    line(d, [(4, 7), (20, 7)]); line(d, [(9, 7), (9, 4), (15, 4), (15, 7)])
    line(d, [(6, 7), (7, 20), (17, 20), (18, 7)])
    save(img, "ic_delete.png")

    img, d = canvas()
    d.arc(p(4, 4, 20, 20), start=40, end=330, fill="white", width=W)
    line(d, [(20, 4), (20, 9), (15, 9)])
    save(img, "ic_rescan.png")

    img, d = canvas()
    line(d, [(5, 4), (10, 4), (10, 20), (5, 20), (5, 4)])
    line(d, [(10, 4), (14, 4), (14, 20), (10, 20)])
    line(d, [(15.5, 4.5), (19.3, 3.6), (22, 19), (18.4, 19.8), (15.5, 4.5)])
    save(img, "tab_collections.png")

    img, d = canvas()
    d.ellipse(p(3, 3, 21, 21), outline="white", width=W)
    d.ellipse(p(8, 3, 16, 21), outline="white", width=W)
    line(d, [(3.5, 12), (20.5, 12)])
    save(img, "tab_catalog.png")

    img, d = canvas(); line(d, [(12, 4), (12, 20)]); line(d, [(4, 12), (20, 12)]); save(img, "ic_add.png")

    img, d = canvas(); line(d, [(6, 6), (18, 18)]); line(d, [(18, 6), (6, 18)]); save(img, "ic_cancel.png")

    img, d = canvas()
    line(d, [(12, 3.5), (12, 15)]); line(d, [(7, 10.5), (12, 15.5), (17, 10.5)])
    line(d, [(4, 15), (4, 20), (20, 20), (20, 15)])
    save(img, "ic_download.png")

    img, d = canvas()
    line(d, [(3, 6), (3, 19), (21, 19), (21, 8), (11, 8), (9, 5.5), (3, 5.5), (3, 6)])
    save(img, "ic_folder.png")

    audio_icons()
    note_icons()
    comic_icons()
    selection_handles()


def poly(d, pts):
    d.polygon(p(*[c for pt in pts for c in pt]), fill="white")


def audio_icons():
    """Audiobook player: transport, chapters, speed and sleep."""
    img, d = canvas(); poly(d, [(7, 4.5), (19.5, 12), (7, 19.5)]); save(img, "ic_play.png")
    img, d = canvas()
    d.rectangle(p(6.5, 5, 10, 19), fill="white"); d.rectangle(p(14, 5, 17.5, 19), fill="white")
    save(img, "ic_pause.png")
    img, d = canvas()
    poly(d, [(19, 5.5), (9, 12), (19, 18.5)]); d.rectangle(p(5, 5.5, 7.5, 18.5), fill="white")
    save(img, "ic_prev_chapter.png")
    img, d = canvas()
    poly(d, [(5, 5.5), (15, 12), (5, 18.5)]); d.rectangle(p(16.5, 5.5, 19, 18.5), fill="white")
    save(img, "ic_next_chapter.png")
    img, d = canvas()  # skip back: a ring opening at the top with the arrow head on the left
    d.arc(p(4, 4, 20, 20), start=-60, end=210, fill="white", width=W)
    poly(d, [(2.5, 6), (8.5, 3.5), (7.5, 9.5)])
    save(img, "ic_skip_back.png")
    img, d = canvas()
    d.arc(p(4, 4, 20, 20), start=-30, end=240, fill="white", width=W)
    poly(d, [(21.5, 6), (15.5, 3.5), (16.5, 9.5)])
    save(img, "ic_skip_forward.png")
    img, d = canvas()
    for y in (6, 12, 18):
        line(d, [(9, y), (20, y)])
        cx, cy = p(4.5, y); r = W * 0.8
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill="white")
    save(img, "ic_chapters.png")
    img, d = canvas()  # sleep: a crescent moon
    d.ellipse(p(4, 4, 20, 20), fill="white"); d.ellipse(p(9, 1.5, 23, 15.5), fill=(0, 0, 0, 0))
    save(img, "ic_sleep.png")
    img, d = canvas()  # speed: a gauge with its needle
    d.arc(p(3, 5, 21, 23), start=180, end=360, fill="white", width=W)
    line(d, [(12, 14), (17, 8.5)])
    save(img, "ic_speed.png")
    img, d = canvas()  # tab: headphones
    d.arc(p(4, 4, 20, 20), start=180, end=360, fill="white", width=W)
    d.rectangle(p(3, 12, 7.5, 20), fill="white"); d.rectangle(p(16.5, 12, 21, 20), fill="white")
    save(img, "tab_audio.png")


def note_icons():
    """Highlights, notes and Ask AI."""
    for name in ("ic_highlight.png", "tab_highlights.png"):  # a marker over its stroke
        img, d = canvas()
        line(d, [(9, 11.5), (16, 4), (20, 8), (12.5, 15), (9, 15), (9, 11.5)])
        line(d, [(4, 20), (20, 20)])
        save(img, name)
    img, d = canvas()  # a book with a letter: the dictionary
    line(d, [(5, 4), (19, 4), (19, 20), (5, 20), (5, 4)])
    line(d, [(8.5, 4), (8.5, 20)])
    line(d, [(11, 15.5), (13.7, 8.5), (16.4, 15.5)]); line(d, [(12, 13.2), (15.4, 13.2)])
    save(img, "ic_define.png")
    img, d = canvas()  # a page with writing
    line(d, [(5, 3.5), (15, 3.5), (19, 7.5), (19, 20.5), (5, 20.5), (5, 3.5)])
    line(d, [(9, 11), (15, 11)]); line(d, [(9, 15.5), (15, 15.5)])
    save(img, "ic_note.png")
    img, d = canvas()  # a sparkle
    poly(d, [(10, 4), (12, 11), (19, 13), (12, 15), (10, 22), (8, 15), (1, 13), (8, 11)])
    poly(d, [(19, 1.5), (20, 5), (23.5, 6), (20, 7), (19, 10.5), (18, 7), (14.5, 6), (18, 5)])
    save(img, "ic_ai.png")
    img, d = canvas()
    line(d, [(9, 9), (20, 9), (20, 20.5), (9, 20.5), (9, 9)])
    line(d, [(5.5, 15), (4, 15), (4, 3.5), (15, 3.5), (15, 5.5)])
    save(img, "ic_copy.png")
    img, d = canvas()  # a person
    d.ellipse(p(8, 3.5, 16, 11.5), outline="white", width=W)
    d.arc(p(4, 14, 20, 28), start=180, end=360, fill="white", width=W)
    line(d, [(4.8, 20.5), (19.2, 20.5)])
    save(img, "ic_who.png")
    img, d = canvas()  # a picture
    line(d, [(3.5, 5), (20.5, 5), (20.5, 19), (3.5, 19), (3.5, 5)])
    line(d, [(6.5, 16), (10.5, 11), (13.5, 14.5), (15.5, 12.5), (18, 16)])
    d.ellipse(p(14.5, 7, 17.5, 10), fill="white")
    save(img, "ic_visualize.png")


def comic_icons():
    """The comic reader's three ways to show a page, and its direction."""
    img, d = canvas()
    line(d, [(6, 3.5), (18, 3.5), (18, 20.5), (6, 20.5), (6, 3.5)])
    line(d, [(6, 11), (18, 11)]); line(d, [(12, 11), (12, 20.5)])
    save(img, "ic_fit_page.png")
    img, d = canvas()
    line(d, [(3.5, 5), (3.5, 19)]); line(d, [(20.5, 5), (20.5, 19)]); line(d, [(7, 12), (17, 12)])
    line(d, [(9.5, 9), (6.8, 12), (9.5, 15)]); line(d, [(14.5, 9), (17.2, 12), (14.5, 15)])
    save(img, "ic_fit_width.png")
    img, d = canvas()
    for y in (2.5, 9.5, 16.5):
        line(d, [(7, y), (17, y), (17, y + 5), (7, y + 5), (7, y)])
    save(img, "ic_strip.png")
    img, d = canvas()
    line(d, [(4, 8), (20, 8)]); line(d, [(16.5, 4.5), (20, 8), (16.5, 11.5)])
    line(d, [(20, 16), (4, 16)]); line(d, [(7.5, 12.5), (4, 16), (7.5, 19.5)])
    save(img, "ic_direction.png")


def selection_handles():
    """The drops at the ends of selected text, 48x48, in the app's blue.

    The start handle's point is its top right corner and the end handle's its
    top left, which SelectionLayer puts at the edge of the text.
    """
    size = 48
    for name, corner in (("select_start.png", size / 2), ("select_end.png", 0)):
        img = Image.new("RGBA", (size * SCALE, size * SCALE), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        d.ellipse([0, 0, size * SCALE - 1, size * SCALE - 1], fill="#00A8DF")
        x = corner * SCALE
        d.rectangle([x, 0, x + size / 2 * SCALE - 1, size / 2 * SCALE], fill="#00A8DF")
        img.resize((size, size), Image.LANCZOS).save(OUT / name)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    icons()
    print("icons written to", OUT)

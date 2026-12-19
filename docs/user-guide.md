# Vaachak Leisure user guide

Vaachak Leisure is an offline-first reader and audiobook player for
BlackBerry 10. It runs on rooted phones only (see [Install](../README.md#install)).
Screenshots of each screen can be captured with
[`scripts/bb10-screenshots.py`](screenshots/README.md).

## Getting your files onto the phone

Connect the phone over USB or Wi-Fi file sharing and copy files in, then tap
**Rescan** in Books or Audiobooks.

| What | Where |
| --- | --- |
| Books (EPUB, TXT) | Books, Documents or Downloads, or the media card |
| Audiobooks | An `Audiobooks` folder in shared storage or on the card: one folder per book, or single M4B files |
| Fonts (TTF, OTF) | Documents/Fonts |
| Dictionaries (StarDict) | Documents/Dictionaries, one folder per dictionary (`.ifo`, `.idx`, `.dict` or `.dict.dz`) |

If something will not open, the reason is written to
`documents/vaachak-leisure-log.txt`.

## The tabs

The app opens on a tab menu: **Books**, **Catalogs**, **Comics** (coming in
the next release), **Audiobooks**, **Collections** (coming) and **Settings**.

## Books

- **Recent** lists the newest added or downloaded books first. **All** is
  sorted by progress, with Title, Author and Added a tap away. **Continue
  Reading** at the top reopens your current book.
- Tap **Search** to filter by title or author.
- Touch and hold a book for its menu: open, book info, mark finished or
  unread, delete.
- Indian-language books (Hindi, Marathi, Gujarati, Bengali, Tamil and more)
  open like any other.

## Reading

- Tap the left 30% of the screen to go back a page and the right 30% to go
  forward; swiping also turns pages. Tap the middle to show or hide the
  controls and the progress slider. On a phone with a keyboard, Space or N
  is next page, P previous, T contents, B bookmark and S search.
- **Contents** jumps between chapters. **Bookmarks** lists your bookmarks
  and notes; **Search** looks inside the book.
- Tap a note marker to read the footnote in a pop-up.
- Touch and hold a word to look it up in your StarDict dictionaries.
- **Text** opens the reader settings with a live preview: page colour
  (Paper, Sepia, Night), font, eleven text sizes, alignment, line height,
  letter and word spacing, margins, paragraph gap and indent, hyphenation,
  and the book's own styles on or off.

## Catalogs

Browse Project Gutenberg, Standard Ebooks, ManyBooks and Wikisource in 12
Indian languages. Tap a book to download it; it appears in Books at once.
Use **Add catalog** to add your own OPDS catalog, and **Remove catalog** to
drop one. Catalogs use modern HTTPS, so they work even though the phone's
own certificates are out of date; they need a network connection, but
everything else works offline.

## Audiobooks

- The shelf shows covers and progress, with **Recent**, **All**, **Continue**
  and **Finished** views, plus search and sort.
- Open a book to play. Chapters come from the file's own chapter marks, or
  one per file. Use **Speed** (0.5x to 3x, remembered per book), **Sleep**
  (a timer, or end of chapter), and **Skip back / Skip forward**.
- Audio keeps playing with the screen locked or the app minimized, with
  lock-screen and headset controls. A mini player shows while you browse.
- Skip lengths are set in Settings.

## Settings

Reader defaults (the same options as the Text panel in a book), the
audiobook skip-back and skip-forward lengths, and **About** with the
version. Fonts and dictionaries are picked up from the folders above.

## Active Frame

Minimize the app to see the current book on the home screen; tap it to
continue.

## Troubleshooting

| Problem | Try |
| --- | --- |
| A book is missing | Check the folder in the table above, then tap Rescan |
| A book will not open | Read `documents/vaachak-leisure-log.txt` |
| The phone refuses the install with `failure 881` | It is not rooted; see the README |
| Catalog downloads fail | Check Wi-Fi; the log file names the cause |

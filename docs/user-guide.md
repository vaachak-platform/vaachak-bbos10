# Vaachak Leisure user guide

Vaachak Leisure is an offline-first book and comic reader and audiobook
player for BlackBerry 10. It runs on rooted phones only (see [Install](../README.md#install)).
Screenshots in this guide were captured with
[`scripts/bb10-screenshots.py`](screenshots/README.md).

## Getting your files onto the phone

Connect the phone over USB or Wi-Fi file sharing and copy files in, then tap
**Rescan** in Books or Audiobooks.

| What | Where |
| --- | --- |
| Books (EPUB, TXT) | Books, Documents or Downloads, or the media card |
| Comics (CBZ) | The same folders as books |
| Audiobooks | An `Audiobooks` folder in shared storage or on the card: one folder per book, or single M4B files |
| Fonts (TTF, OTF) | Documents/Fonts |
| Dictionaries (StarDict) | Documents/Dictionaries, one folder per dictionary (`.ifo`, `.idx`, `.dict` or `.dict.dz`) |

If something will not open, the reason is written to
`documents/vaachak-leisure-log.txt`.

### Adding a dictionary

Vaachak reads StarDict dictionaries. Make a `Dictionaries` folder in
Documents, and give each dictionary a folder of its own:

```
Documents/Dictionaries/gcide/
    gcide.ifo
    gcide.idx
    gcide.dict.dz     (or gcide.dict)
    gcide.syn         (only some have one)
```

The files keep the names they came with, but all of one dictionary's must
start with the same name. If yours came as a `.zip` or `.tar` archive, unpack
it first. A `Dictionaries` folder at the top of the media card works too. Open
a book, touch and hold a word and tap **Define**. If you add a dictionary when
you already had one, close and reopen the app.

### Files copied over SSH

Files downloaded on the phone, or copied over USB or Wi-Fi file sharing, need
no setup. Files copied with `scp` as `root` belong to root, and the app and the
phone's audio player may not be able to read them. Hand them over to the
phone's shared user and group, `nowplaying` and `1000_shared`: files with mode
660, folders with 770.

`bb10` below is the phone's name in your `~/.ssh/config`. For a dictionary:

```bash
ssh bb10 'mkdir -p /accounts/1000/shared/documents/Dictionaries'
scp -r gcide bb10:/accounts/1000/shared/documents/Dictionaries/
ssh bb10 'cd /accounts/1000/shared/documents && chown -R nowplaying:1000_shared Dictionaries && find Dictionaries -type d -exec chmod 770 {} \; && find Dictionaries -type f -exec chmod 660 {} \;'
```

For a book, comic or audiobook in Downloads:

```bash
ssh bb10 'cd /accounts/1000/shared/downloads && chown nowplaying:1000_shared *.m4b && chmod 660 *.m4b'
```

The folders on the phone, as SSH sees them:

| Folder | Path |
| --- | --- |
| Books | `/accounts/1000/shared/books` |
| Documents | `/accounts/1000/shared/documents` |
| Downloads | `/accounts/1000/shared/downloads` |
| Audiobooks | `/accounts/1000/shared/audiobooks` |
| Media card | `/accounts/1000/removable/sdcard` |

## The tabs

The app opens on a tab menu: **Books**, **Catalogs**, **Comics**,
**Audiobooks**, **Highlights & notes**, **Collections** (coming) and
**Settings**.

## Books

<table>
<tr>
  <td align="center"><img src="screenshots/books-recent.png" width="180" alt="Recent, with Continue Reading"><br><sub>Recent, with Continue Reading</sub></td>
  <td align="center"><img src="screenshots/books-all.png" width="180" alt="All"><br><sub>All</sub></td>
  <td align="center"><img src="screenshots/books-menu.png" width="180" alt="Touch and hold a book"><br><sub>Touch and hold a book</sub></td>
  <td align="center"><img src="screenshots/books-search.png" width="180" alt="Search"><br><sub>Search</sub></td>
</tr>
</table>

- **Recent** lists the newest added or downloaded books first. **All** is
  sorted by progress, with Title, Author and Added a tap away. **Continue
  Reading** at the top reopens your current book.
- Tap **Search** to filter by title or author.
- Touch and hold a book for its menu: open, book info, mark finished or
  unread, delete.
- Indian-language books (Hindi, Marathi, Gujarati, Bengali, Tamil and more)
  open like any other.

## Reading

<table>
<tr>
  <td align="center"><img src="screenshots/reader-page.png" width="180" alt="A page"><br><sub>A page</sub></td>
  <td align="center"><img src="screenshots/reader-controls.png" width="180" alt="Controls and progress slider"><br><sub>Controls and progress slider</sub></td>
  <td align="center"><img src="screenshots/reader-indic.png" width="180" alt="Hindi or Tamil"><br><sub>Hindi or Tamil</sub></td>
  <td align="center"><img src="screenshots/reader-night.png" width="180" alt="Night page colour"><br><sub>Night page colour</sub></td>
</tr>
</table>

- Tap the left 30% of the screen to go back a page and the right 30% to go
  forward; swiping also turns pages. Tap the middle to show or hide the
  controls and the progress slider. On a phone with a keyboard, Space or N
  is next page, P previous, T contents, B bookmark and S search.
- **Contents** jumps between chapters. **Bookmarks** lists your bookmarks
  and notes; **Search** looks inside the book.
- Tap a note marker to read the footnote in a pop-up.
- Touch and hold a word to select it. Buttons appear to look it up in your
  StarDict dictionaries, highlight it, add a note, ask AI or copy it.
  See [Selecting text](#selecting-text).
- **Text** opens the reader settings with a live preview: page colour
  (Paper, Sepia, Night), font, eleven text sizes, alignment, line height,
  letter and word spacing, margins, paragraph gap and indent, hyphenation,
  and the book's own styles on or off.

<table>
<tr>
  <td align="center"><img src="screenshots/reader-contents.png" width="180" alt="Contents"><br><sub>Contents</sub></td>
  <td align="center"><img src="screenshots/reader-bookmarks.png" width="180" alt="Bookmarks"><br><sub>Bookmarks</sub></td>
  <td align="center"><img src="screenshots/reader-search.png" width="180" alt="Search in the book"><br><sub>Search in the book</sub></td>
  <td align="center"><img src="screenshots/reader-text.png" width="180" alt="Text panel"><br><sub>Text panel</sub></td>
  <td align="center"><img src="screenshots/reader-dictionary.png" width="180" alt="Define"><br><sub>Define</sub></td>
</tr>
</table>

## Selecting text

Touch and hold a word. Keep your finger down and move it to select more, or
lift it and drag either blue handle. Tap elsewhere on the page to let go.

- **Define** looks a single word up in your dictionaries and shows its
  meaning above the buttons. Nothing is looked up until you tap it. Tap the
  cross to close the card.
- **Highlight** asks for a category (General, Research, Quotes, Characters or
  Recap) and marks the text.
- **Note** marks the text too, with a category and a note you write. Text
  with a note is underlined.
- Tap a highlight in the middle of the page to change its category or note,
  or to delete it.
- **Highlights & notes** in the reader's menu lists the ones in this book;
  the **Highlights & notes** tab has every book's, by category, with search. Tap
  one to go to it.
- **Copy** puts the text on the clipboard.

<table>
<tr>
  <td align="center"><img src="screenshots/reader-selection.png" width="180" alt="Selected text"><br><sub>Selected text</sub></td>
  <td align="center"><img src="screenshots/reader-category.png" width="180" alt="Choosing a category"><br><sub>Choosing a category</sub></td>
  <td align="center"><img src="screenshots/reader-note.png" width="180" alt="Writing a note"><br><sub>Writing a note</sub></td>
  <td align="center"><img src="screenshots/reader-highlights.png" width="180" alt="In this book"><br><sub>In this book</sub></td>
  <td align="center"><img src="screenshots/highlights.png" width="180" alt="From every book"><br><sub>From every book</sub></td>
</tr>
</table>

Highlights are kept on the phone, inside the app. Deleting the app deletes
them.

## Ask AI

Ask AI is optional and needs a network connection. Everything else works
without it.

1. Get a Gemini key from [Google AI Studio](https://aistudio.google.com/).
2. In **Settings**, **Ask AI**, type it in and tap **Save key**, choose a
   model from the list, and tap **Test**.

Then select some text, tap **Ask AI**, and choose:

- **Explain**: what it means.
- **Who?**: who a character is, without spoilers.
- **Visualize**: a picture of it. This needs your own Cloudflare Workers AI
  image endpoint, set in the same place.

**Recap with AI** in the reader's menu tells the story so far from your
highlights and the page you are on. An answer can be saved to your
highlights.

<table>
<tr>
  <td align="center"><img src="screenshots/reader-ask-ai.png" width="180" alt="An explanation"><br><sub>An explanation</sub></td>
  <td align="center"><img src="screenshots/settings-ai.png" width="180" alt="Ask AI settings"><br><sub>Ask AI settings</sub></td>
</tr>
</table>

The text you ask about, and for a recap your recent highlights in that book
and the text of the page, goes to Google (or, for Visualize, to your
endpoint), and only when you tap one of these. Answers can be wrong.
**Offline mode** in Settings stops all of it. Your keys are kept on the phone
without encryption, where someone with root access to it could read them.

## Comics

Copy CBZ files to the same folders as books, then tap **Rescan**. (CBR files
have to be converted to CBZ first.)

- Tap the right side for the next page and the left side for the previous
  one, or swipe. Tap the middle for the controls and the page slider.
- Pinch to zoom and drag to look around.
- **Whole page** fits a page to the screen, **Full width** makes it as wide
  as the screen, and **Long strip** joins the pages for webtoons.
- **Read right to left**, in the menu, swaps the sides for manga. It is
  remembered for each comic.

## Catalogs

<table>
<tr>
  <td align="center"><img src="screenshots/catalogs.png" width="180" alt="Catalogs"><br><sub>Catalogs</sub></td>
  <td align="center"><img src="screenshots/catalog-feed.png" width="180" alt="A catalog feed"><br><sub>A catalog feed</sub></td>
  <td align="center"><img src="screenshots/catalog-add.png" width="180" alt="Add catalog"><br><sub>Add catalog</sub></td>
</tr>
</table>

Browse Project Gutenberg, Standard Ebooks, ManyBooks and Wikisource in 12
Indian languages. Tap a book to download it; it appears in Books at once.
Use **Add catalog** to add your own OPDS catalog, and **Remove catalog** to
drop one. Catalogs use modern HTTPS, so they work even though the phone's
own certificates are out of date; they need a network connection, but
everything else works offline.

## Audiobooks

<table>
<tr>
  <td align="center"><img src="screenshots/audio-shelf.png" width="180" alt="Continue"><br><sub>Continue</sub></td>
  <td align="center"><img src="screenshots/audio-all.png" width="180" alt="All"><br><sub>All</sub></td>
  <td align="center"><img src="screenshots/audio-player.png" width="180" alt="Player"><br><sub>Player</sub></td>
  <td align="center"><img src="screenshots/audio-chapters.png" width="180" alt="Chapters"><br><sub>Chapters</sub></td>
  <td align="center"><img src="screenshots/audio-speed-sleep.png" width="180" alt="Speed and sleep timer"><br><sub>Speed and sleep timer</sub></td>
</tr>
</table>

- The shelf shows covers and progress, with **Recent**, **All**, **Continue**
  and **Finished** views, plus search and sort.
- Open a book to play. Chapters come from the file's own chapter marks, or
  one per file. Use **Speed** (0.5x to 3x, remembered per book), **Sleep**
  (a timer, or end of chapter), and **Skip back / Skip forward**.
- Audio keeps playing with the screen locked or the app minimized, with
  lock-screen and headset controls. A mini player shows while you browse.
- Skip lengths are set in Settings.

## Settings

<table>
<tr>
  <td align="center"><img src="screenshots/settings.png" width="180" alt="Settings"><br><sub>Settings</sub></td>
  <td align="center"><img src="screenshots/settings-audio.png" width="180" alt="Skip lengths"><br><sub>Skip lengths</sub></td>
  <td align="center"><img src="screenshots/settings-about.png" width="180" alt="About"><br><sub>About</sub></td>
</tr>
</table>

Reader defaults (the same options as the Text panel in a book), the
[Ask AI](#ask-ai), the audiobook skip-back and skip-forward lengths, and **About** with the
version. Fonts and dictionaries are picked up from the folders above.

## Active Frame

<table>
<tr>
  <td align="center"><img src="screenshots/active-frame.png" width="180" alt="The Active Frame on the home screen"><br><sub>The Active Frame on the home screen</sub></td>
</tr>
</table>

Minimize the app to see the current book on the home screen; tap it to
continue.

## Troubleshooting

| Problem | Try |
| --- | --- |
| A book is missing | Check the folder in the table above, then tap Rescan |
| A book will not open | Read `documents/vaachak-leisure-log.txt` |
| The phone refuses the install with `failure 881` | It is not rooted; see the README |
| A comic says no pages could be read | It may be a CBR renamed to CBZ; convert it to a real CBZ (ZIP) file |
| Ask AI is refused | Check the key and model in Settings, and that Offline mode is off |
| Catalog downloads fail | Check Wi-Fi; the log file names the cause |

# Changelog

All notable changes to Vaachak Leisure for BlackBerry 10 are listed here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/)
and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [1.1.1] - 2026-12-22

### Added

- Highlight asks for a category (General, Research, Quotes, Characters or
  Recap) before it marks the text. Notes had them already.

### Changed

- Selecting a word no longer searches the dictionary. **Define** is now one of
  the buttons, beside Highlight, Note, Ask AI and Copy, and only it searches.
- Dictionary search is much quicker. The word list is kept in the phone's
  memory and searched there, and a search no longer waits for pages being
  prepared. Dictionaries are made ready when a book opens.
- `.dict.dz` dictionaries are read as they are, without being unpacked, so
  they need no extra space. (A plain gzip file renamed to `.dict.dz` is still
  unpacked once.)
- A word with several entries, such as a noun and a verb, shows all of them.

### Fixed

- The dictionary card filled the whole screen, with no way to leave it. It is
  now a small card with a close button, and a long definition scrolls inside
  it.

## [1.1.0] - 2026-12-22

### Added

- Book covers in Books, on the Continue Reading card and in the Active Frame.
  They are taken from the EPUB in the background; a book without one keeps
  its coloured card.
- Selecting text: touch and hold a word, then drag, or drag the two handles.
  The selection is shown on the page, with the dictionary's definition for a
  single word and buttons to highlight, add a note, ask AI or copy. It also
  works in books in Indian languages.
- Highlights and notes, with the same tags as Vaachak Leisure for Android
  (General, Research, Quotes, Characters, Recap). They stay on their words
  when the font or its size changes. A new tab lists them from every book,
  with search, and each book has its own list in the reader's menu.
- Ask AI, as in the Android app: Explain, Who?, Visualize and Recap. It uses
  your own Google Gemini key and model, and your own Cloudflare image
  endpoint for Visualize, set up in Settings. Nothing is sent until you tap
  one of them, and an offline switch turns it all off.
- Comics: a colour reader for CBZ files with covers, whole page, full width
  and long strip (webtoon) views, pinch to zoom, right-to-left reading for
  manga, and the page remembered for each comic.

### Changed

- The reader makes use of the phone rather than keeping to what an e-ink
  reader can do: pictures in books are in colour and full resolution, text
  edges are smoother, and the next and previous pages are drawn ahead so
  that turning a page is immediate.
- "Laying out" and "Looking up" are shown on a dark card with a matching
  progress ring, and only when there is a wait.

### Fixed

- Stray characters such as "â€¦" in the reader's loading message and page
  labels: the app's own text was read in the wrong encoding.

## [1.0.2] - 2026-12-19

### Added

- A user guide (`docs/user-guide.md`) and screenshots of the library, reader,
  catalogs, audiobooks and settings in the README and the guide.
- `scripts/bb10-screenshots.py`, a guided tool that collects documentation
  screenshots from the phone over SSH, with its shot list in
  `docs/screenshots/`. `--only` takes chosen shots and `--from` resumes.

### Changed

- Releases are built, signed and uploaded locally with
  `scripts/release-local.sh`; the GitHub release workflow and
  `sign-release.sh` are removed.

### Fixed

- Dictionaries in `.dict.dz` form now work: the first lookup unpacks them
  into a `.dict` beside them (it needs free space on the card). Before, the
  lookup failed with "Cannot create temporary definition directory", because
  the engine tried to write scratch files to the phone's read-only root.
- Audiobooks: a file that could not be read when first scanned (for example
  copied with the wrong owner) was remembered as 0:00 long and stayed that
  way after the permissions were fixed. Failed scans are no longer
  remembered.
- `scripts/bb10-screenshots.py` works with the phone's shell (no `head`, no
  `find -iname`), prints errors instead of tracebacks, and has an `ls`
  command and `--user ''` to use `~/.ssh/config`.

## [1.0.1] - 2026-12-18

### Changed

- Books and Audiobooks: All is sorted by progress (books under way first,
  furthest along first, then unread, then finished), with Title, Author
  (Books) and Added still a tap away. Recent lists the newest added or
  downloaded files first.
- Audiobooks gain a Recent view next to All, Continue and Finished.
- README and release notes say plainly that the packages install on rooted
  phones only.

### Added

- `scripts/make-keystore.sh` creates a signing keystore locally.

### Fixed

- `scripts/sign-bar.sh` (and so `sign-release.sh`) stopped at the NDK
  environment script ("$1: unbound variable") before signing.

## [1.0.0] - 2026-12-18

The first stable release: Books, Catalogs and Audiobooks are complete.

### Added

- Audiobooks tab. M4B files, or a folder of audio files per book (MP3, M4A,
  AAC, FLAC, Ogg Vorbis, Opus, WAV), in an Audiobooks folder on the phone or
  the media card, or in Books, Documents or Downloads.
- Audiobook shelf with covers, author, length and progress; All, Continue and
  Finished views; search; sort by recent, title or progress; Rescan.
- Player: one timeline over all of a book's files, chapters from M4B (Nero)
  and MP3 (ID3 CHAP) chapter marks or one per file, previous/next chapter,
  skip back and forward, speeds from 0.5x to 3x remembered per book, and a
  sleep timer (5 minutes to an hour, or the end of the chapter).
- Listening carries on with the screen locked or the app minimized; the lock
  screen and headset buttons play, pause and change chapter. Playback pauses
  when headphones are unplugged or a call comes in.
- The listening position is saved every few seconds and on pause, so a book
  resumes where it stopped.
- Audiobook skip lengths in Settings.
- The engine reads audiobook lengths, tags, chapters and cover pictures
  itself (ID3v2, MP4/M4B, FLAC, Ogg, WAV, ADTS AAC), with fuzz-style checks
  in CI.
- README badges, this changelog and a LICENSE file.

## [0.5.0] - 2026-12-18

### Added

- Reader settings inside the book, as in the Android app: a live preview,
  Display (page colour, font, eleven text sizes) and Layout (alignment, line
  height, letter and word spacing, margins, paragraph gap and indent,
  hyphenation, reset), and the book's own styles on or off.
- A new app icon taken from the Android app.

### Fixed

- Project Gutenberg and ManyBooks failed with "secure connection failed"
  because their servers send a cross-signed certificate chain.

## [0.4.0] - 2026-12-18

### Added

- Anti-aliased text in the phone's own fonts or TTF/OTF files from
  Documents/Fonts.
- Books in Indian languages, shaped by the web view.
- Pictures in books, search inside a book, footnote pop-ups, StarDict
  dictionary lookup and plain-text books.
- Catalogs: Project Gutenberg, Standard Ebooks, ManyBooks, Wikisource in 12
  Indian languages (most read works, then A to Z) and personal OPDS catalogs.
- A preview of reading settings in the Settings tab.

### Fixed

- HTTPS to sites with RSA-4096 root certificates failed on the phone.
- Clearer messages when a secure connection fails.

## [0.3.3] - 2026-12-18

### Fixed

- Unreadable book files are explained instead of showing error -2.

## [0.3.2] - 2026-12-18

### Fixed

- The reason a book failed to open is shown, not only that it failed.

## [0.3.1] - 2026-12-18

### Fixed

- Engine logging is compiled in, so open errors reach the device log.

## [0.3.0] - 2026-12-18

### Added

- The approved library and reader UI: tab menu, Recent/All library with
  Continue Reading, cover grid, search, sort and a long-press menu; reader
  with tap, swipe and keyboard page turns, progress slider, contents,
  bookmarks and a text panel; Settings tab; Active Frame.
- Qt and QML warnings are written to documents/vaachak-leisure-log.txt.

## [0.2.1] - 2026-12-17

### Fixed

- A right swipe in the reader turns back a page instead of leaving the book.

## [0.1.0] - 2026-12-17

### Added

- First build: the vaachak-sticky reading engine cross-compiled for BB10 and
  EPUBs opening on the BlackBerry Leap.

[Unreleased]: https://github.com/vaachak-platform/vaachak-bbos10/compare/v1.1.1...HEAD
[1.1.1]: https://github.com/vaachak-platform/vaachak-bbos10/compare/v1.1.0...v1.1.1
[1.1.0]: https://github.com/vaachak-platform/vaachak-bbos10/compare/v1.0.2...v1.1.0
[1.0.2]: https://github.com/vaachak-platform/vaachak-bbos10/compare/v1.0.1...v1.0.2
[1.0.1]: https://github.com/vaachak-platform/vaachak-bbos10/compare/v1.0.0...v1.0.1
[1.0.0]: https://github.com/vaachak-platform/vaachak-bbos10/releases/tag/v1.0.0
[0.5.0]: https://github.com/vaachak-platform/vaachak-bbos10/compare/0f35a99...670727a
[0.4.0]: https://github.com/vaachak-platform/vaachak-bbos10/compare/8638137...0f35a99
[0.3.3]: https://github.com/vaachak-platform/vaachak-bbos10/commit/8638137
[0.3.2]: https://github.com/vaachak-platform/vaachak-bbos10/commit/65a1a67
[0.3.1]: https://github.com/vaachak-platform/vaachak-bbos10/commit/886bd5c
[0.3.0]: https://github.com/vaachak-platform/vaachak-bbos10/commit/406c980
[0.2.1]: https://github.com/vaachak-platform/vaachak-bbos10/commit/05d9e5e
[0.1.0]: https://github.com/vaachak-platform/vaachak-bbos10/commit/750e11a

#!/usr/bin/env bash
# Checks the engine's search, touch hit-testing, footnote, plain-text,
# dictionary, cover, comic, word position, web request and audiobook APIs through
# vaachak-render. Run from the repository root after building build-san (see .github/workflows/ci.yml):
#   test/engine-extras.sh build-san/tools/vaachak-render/vaachak-render sd
set -euo pipefail
render="$1"
sd="$(cd "$2" && pwd)"
work="$(mktemp -d)"
server=""
trap '[ -z "$server" ] || kill "$server"; rm -rf "$work"' EXIT

expect() {  # expect <pattern> <file>
  if ! grep -q -- "$1" "$2"; then
    echo "expected '$1' in:" >&2
    cat "$2" >&2
    exit 1
  fi
}

python3 "$(dirname "$0")/make_fixtures.py" "$sd" "$work"

# Footnotes: a note in another file and one in the same file. Touch a grid
# over the top of the page, since where the markers fall depends on the font.
points="$(python3 -c 'print(";".join("%d,%d" % (x, y) for y in range(40, 400, 12) for x in range(40, 700, 12)))')"
VAACHAK_HITS="$points" "$render" "$sd" /books/notes.epub 0 0 "$work/n.pgm" >"$work/notes.log"
expect "link to note 1: Smith, A History of Things, 1901, p. 42.$" "$work/notes.log"
expect "link to note 2: This is the same-file footnote" "$work/notes.log"

# Search: case-insensitive, curly quotes match straight ones.
VAACHAK_SEARCH="history's END" "$render" "$sd" /books/notes.epub 0 0 "$work/n.pgm" >"$work/search.log"
expect "search history's END: spine 0 page 0 \[history’s end\]" "$work/search.log"

# Plain text: Windows-1252 with chapters, and Hindi detected from its script.
"$render" --txt "$work/en.txt" "$sd/books/en-txt.epub" "English text" >/dev/null
"$render" "$sd" /books/en-txt.epub 1 0 "$work/t.pgm" >"$work/en.log"
expect "toc entries: 3" "$work/en.log"
expect "spine 1: CHAPTER I." "$work/en.log"
"$render" --txt "$work/hi.txt" "$sd/books/hi-txt.epub" "Hindi text" >/dev/null
"$render" "$sd" /books/hi-txt.epub 0 0 "$work/t.pgm" >"$work/hi.log"
expect "language: hi" "$work/hi.log"

# StarDict: stems, possessives with a curly apostrophe, and a miss.
"$render" --dict "$sd" /dict/test/test Running >"$work/d1.log"
expect "headword run" "$work/d1.log"
"$render" --dict "$sd" /dict/test/test "Turtle’s" >"$work/d2.log"
expect "headword turtle" "$work/d2.log"
if "$render" --dict "$sd" /dict/test/test zebra >"$work/d3.log"; then
  echo "zebra should not be found" >&2
  exit 1
fi
# Plain gzip has no table of chunks to read it by, so it is unpacked beside
# itself on the first lookup.
mkdir -p "$sd/dict/testz"
for ext in idx ifo; do cp "$sd/dict/test/test.$ext" "$sd/dict/testz/test.$ext"; done
gzip -c "$sd/dict/test/test.dict" >"$sd/dict/testz/test.dict.dz"
"$render" --dict "$sd" /dict/testz/test Running >"$work/d4.log"
expect "headword run" "$work/d4.log"
cmp "$sd/dict/test/test.dict" "$sd/dict/testz/test.dict"
# dictzip is read where it is; see make_fixtures.py for what else is in here.
"$render" --dict "$sd" /dict/hard/hard bank >"$work/d5.log"
expect "headword bank" "$work/d5.log"
expect "the side of a river" "$work/d5.log"
expect "a place for money" "$work/d5.log"
expect "a family name" "$work/d5.log"
"$render" --dict "$sd" /dict/hard/hard Went >"$work/d6.log"
expect "headword go" "$work/d6.log"
"$render" --dict "$sd" /dict/hard/hard long >"$work/d7.log"
expect "lookup long: 3096 (html 1)" "$work/d7.log"
"$render" --dict "$sd" /dict/hard/hard ZEAL >"$work/d8.log"
expect "keenness" "$work/d8.log"
test ! -e "$sd/dict/hard/hard.dict"

# Covers and comics: files straight out of the archives, onto the storage.
mkdir -p "$sd/out"
"$render" --cover "$sd" /books/covered.epub /out/front.png >"$work/c1.log"
cmp "$work/cover.png" "$sd/out/front.png"
if "$render" --cover "$sd" /books/notes.epub /out/none.png >"$work/c2.log"; then
  echo "notes.epub has no cover" >&2
  exit 1
fi
"$render" --zip "$sd" /books/comic.cbz >"$work/z1.log"
expect "entry Pages/page 10.png" "$work/z1.log"
"$render" --zip "$sd" /books/comic.cbz "Pages/page 2.png" /out/page2.png >"$work/z2.log"
head -c 8 "$sd/out/page2.png" | cmp - <(printf '\211PNG\r\n\032\n')

# Selecting text: every word is found again from its offset, and that offset
# stays the same when the font size moves the word to another page.
VAACHAK_WORDS=1 VAACHAK_IMAGES=1 "$render" "$sd" /books/covered.epub 0 0 "$work/w.pgm" >"$work/w1.log"
expect "word 9+1 at .*: 0$" "$work/w1.log"
expect "images: 1$" "$work/w1.log"
VAACHAK_LAYOUT="20" VAACHAK_WORDS=1 "$render" "$sd" /books/covered.epub 0 0 "$work/w.pgm" >"$work/w2.log"
expect "word 9+1 at .*: 0$" "$work/w2.log"

# Ask AI's web requests: headers and body arrive, errors keep their body, a
# redirect is not followed, and neither http nor an unknown server is trusted.
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=localhost" -addext "subjectAltName=DNS:localhost" \
  -keyout "$work/key.pem" -out "$work/ca.pem" 2>/dev/null
python3 "$(dirname "$0")/request_server.py" "$work" &
server=$!
for _ in $(seq 50); do [ -s "$work/port" ] && break; sleep 0.1; done
url="https://localhost:$(cat "$work/port")"
"$render" --request "$url/echo" "$work/ca.pem" '{"q":"é"}' >"$work/r1" 2>"$work/r1.log"
expect "request: 200" "$work/r1"
expect 'POST key-1 {"q":"é"}' "$work/r1"
"$render" --request "$url/refused" "$work/ca.pem" x >"$work/r2" 2>"$work/r2.log"
expect "request: 403" "$work/r2"
expect "no such key" "$work/r2"
"$render" --request "$url/moved" "$work/ca.pem" x >"$work/r3" 2>"$work/r3.log"
expect "request: 302" "$work/r3"
"$render" --request "$url/large" "$work/ca.pem" x >"$work/r4" 2>"$work/r4.log"
expect "request: -" "$work/r4"
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=other" -keyout /dev/null -out "$work/other.pem" 2>/dev/null
"$render" --request "$url/echo" "$work/other.pem" x >"$work/r5" 2>"$work/r5.log"
expect "request: -" "$work/r5"
"$render" --request "http://localhost:1/echo" "$work/ca.pem" x >"$work/r6" 2>"$work/r6.log"
expect "request: -" "$work/r6"
if grep -q "key-1" "$work"/r?.log; then echo "a key was logged" >&2; exit 1; fi

# Audiobooks: length, tags, chapters and covers straight from the containers.
mkdir -p "$work/audio"
python3 "$(dirname "$0")/make_audio_fixtures.py" "$work/audio"
"$render" --audio "$work/audio/tagged.mp3" "$work/cover1.jpg" >"$work/a1.log"
expect "duration_ms 9981 title \[Tagged Book\] artist \[Ada Writer\] album \[Collected Tales\] cover 1 chapters 2" "$work/a1.log"
expect "chapter 4000 Ending" "$work/a1.log"
expect "cover: 0" "$work/a1.log"
"$render" --audio "$work/audio/plain.mp3" >"$work/a2.log"
expect "duration_ms 9981 title \[\]" "$work/a2.log"
"$render" --audio "$work/audio/boxed.m4b" "$work/cover2.jpg" >"$work/a3.log"
expect "duration_ms 90500 title \[Boxed Book\] artist \[Bo Author\] album \[Boxed Series\] cover 1 chapters 3" "$work/a3.log"
expect "chapter 61250 Part Three" "$work/a3.log"
cmp -s "$work/cover1.jpg" "$work/cover2.jpg" || { echo "covers differ" >&2; exit 1; }
"$render" --audio "$work/audio/lossless.flac" >"$work/a4.log"
expect "duration_ms 50000 title \[Flac Book\] artist \[Fay Narrator\]" "$work/a4.log"
"$render" --audio "$work/audio/short.wav" >"$work/a5.log"
expect "duration_ms 2500" "$work/a5.log"

echo "engine extras: all checks passed"

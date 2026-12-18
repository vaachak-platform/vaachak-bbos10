#!/usr/bin/env bash
# Checks the engine's search, touch hit-testing, footnote, plain-text and
# dictionary APIs through vaachak-render. Run from the repository root after
# building build-san (see .github/workflows/ci.yml):
#   test/engine-extras.sh build-san/tools/vaachak-render/vaachak-render sd
set -euo pipefail
render="$1"
sd="$(cd "$2" && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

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
echo "engine extras: all checks passed"

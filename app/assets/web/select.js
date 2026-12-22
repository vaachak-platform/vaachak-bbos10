// Selecting text and drawing highlights in web mode (books in Indian
// scripts). ReaderPage.qml runs this in every chapter, after laying it out.
//
// A place in the chapter is counted in characters that are not spaces, from
// its start, as the page engine does; it survives a change of font or size.
// Points and boxes cross to QML in screen pixels. Old WebKit: ES5 only.
(function () {
  "use strict";
  var ratio = window.devicePixelRatio || 1;
  var texts = null; // [{node, start, length}]
  var first = null; // the first and last selected words, {start, end}
  var last = null;
  var marks = [];
  var shown = null; // see onPage()

  function count(text) {
    return text.replace(/\s+/g, "").length;
  }

  function post(message) {
    navigator.cascades.postMessage(JSON.stringify(message));
  }

  function load() {
    if (texts) return texts;
    texts = [];
    var walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT, null, false);
    var total = 0;
    while (walker.nextNode()) {
      var node = walker.currentNode;
      if (/^(script|style)$/i.test(node.parentNode.nodeName)) continue;
      var length = count(node.data);
      if (length > 0) texts.push({ node: node, start: total, length: length });
      total += length;
    }
    return texts;
  }

  // The text node holding a character, and the index in it.
  function locate(offset) {
    var list = load();
    var low = 0;
    var high = list.length - 1;
    while (low < high) {
      var middle = (low + high + 1) >> 1;
      if (list[middle].start <= offset) low = middle;
      else high = middle - 1;
    }
    var entry = list[low];
    if (!entry || offset < entry.start || offset >= entry.start + entry.length) return null;
    var left = offset - entry.start;
    for (var i = 0; i < entry.node.data.length; ++i) {
      if (/\s/.test(entry.node.data.charAt(i))) continue;
      if (left-- === 0) return { node: entry.node, index: i };
    }
    return null;
  }

  function rangeOf(start, end) {
    var from = locate(start);
    var to = locate(end - 1);
    if (!from || !to) return null;
    var range = document.createRange();
    range.setStart(from.node, from.index);
    range.setEnd(to.node, to.index + 1);
    return range;
  }

  // One box per line of a range, in CSS pixels, on the page being shown.
  function linesOf(range) {
    var rects = range.getClientRects();
    var lines = [];
    for (var i = 0; i < rects.length; ++i) {
      var r = rects[i];
      if (r.width < 1 || r.height < 1 || r.right <= 0 || r.left >= window.innerWidth) continue;
      var line = lines[lines.length - 1];
      var overlap = line ? Math.min(line.bottom, r.bottom) - Math.max(line.top, r.top) : 0;
      if (line && overlap * 2 > Math.min(line.bottom - line.top, r.height)) {
        line.left = Math.min(line.left, r.left);
        line.right = Math.max(line.right, r.right);
        line.top = Math.min(line.top, r.top);
        line.bottom = Math.max(line.bottom, r.bottom);
      } else {
        lines.push({ left: r.left, right: r.right, top: r.top, bottom: r.bottom });
      }
    }
    return lines;
  }

  // The text nodes with something on the page being shown.
  function onPage() {
    if (shown) return shown;
    shown = [];
    var list = load();
    var range = document.createRange();
    for (var i = 0; i < list.length; ++i) {
      range.selectNodeContents(list[i].node);
      if (linesOf(range).length > 0) shown.push(list[i]);
    }
    return shown;
  }

  // How far a point is from a range on its line; Infinity when it is on none.
  function distance(range, x, y) {
    var lines = linesOf(range);
    var best = Infinity;
    for (var i = 0; i < lines.length; ++i) {
      var l = lines[i];
      if (y >= l.top && y <= l.bottom) best = Math.min(best, Math.max(l.left - x, x - l.right, 0));
    }
    return best;
  }

  // The word at a point, or beside it on the same line, as {start, end}; null
  // away from the text. caretRangeFromPoint is no use here: between two
  // paragraphs it answers with text from another page.
  function wordAt(screenX, screenY) {
    var x = screenX / ratio;
    var y = screenY / ratio;
    var list = onPage();
    var range = document.createRange();
    var best = 40;
    var word = null;
    for (var i = 0; i < list.length && best > 0; ++i) {
      var data = list[i].node.data;
      range.selectNodeContents(list[i].node);
      if (distance(range, x, y) >= best) continue;
      var words = /\S+/g;
      var match;
      while (best > 0 && (match = words.exec(data))) {
        range.setStart(list[i].node, match.index);
        range.setEnd(list[i].node, match.index + match[0].length);
        var away = distance(range, x, y);
        if (away >= best) continue;
        best = away;
        var start = list[i].start + count(data.substring(0, match.index));
        word = { start: start, end: start + match[0].length };
      }
    }
    return word;
  }

  function report(end) {
    var range = rangeOf(first.start, last.end);
    if (!range) return;
    var boxes = [];
    var lines = linesOf(range);
    for (var i = 0; i < lines.length; ++i) {
      var l = lines[i];
      boxes.push([
        Math.round(l.left * ratio),
        Math.round(l.top * ratio),
        Math.round((l.right - l.left) * ratio),
        Math.round((l.bottom - l.top) * ratio)
      ]);
    }
    post({ selection: { text: range.toString(), start: first.start, end: last.end, rects: boxes }, end: end });
  }

  function drawMarks() {
    var layer = document.getElementById("vaachak-marks");
    if (layer) layer.parentNode.removeChild(layer);
    layer = document.createElement("div");
    layer.id = "vaachak-marks";
    layer.style.cssText = "position:absolute;left:0;top:0;width:0;height:0;pointer-events:none";
    for (var i = 0; i < marks.length; ++i) {
      if (marks[i].end <= marks[i].start) continue;
      var range = rangeOf(marks[i].start, marks[i].end);
      var lines = range ? linesOf(range) : [];
      for (var j = 0; j < lines.length; ++j) {
        var box = document.createElement("div");
        box.style.cssText =
          "position:absolute;background:rgba(255,196,0,0.35);left:" + lines[j].left + "px;top:" + lines[j].top +
          "px;width:" + (lines[j].right - lines[j].left) + "px;height:" + (lines[j].bottom - lines[j].top) + "px" +
          (marks[i].note ? ";border-bottom:1px solid #c77700" : "");
        layer.appendChild(box);
      }
    }
    // Beside the body, which moves sideways to turn pages.
    document.documentElement.appendChild(layer);
  }

  window.vaachakText = {
    // Touch and hold: selects the word there.
    selectAt: function (x, y) {
      var word = wordAt(x, y);
      if (!word) return;
      first = word;
      last = word;
      report(1);
    },
    // Moves the first (-1) or last (1) end of the selection.
    drag: function (end, x, y) {
      var word = first && wordAt(x, y);
      if (!word) return;
      var fixed = end < 0 ? last : first;
      first = word.start < fixed.start ? word : fixed;
      last = word.start < fixed.start ? fixed : word;
      report(word.start < fixed.start ? -1 : 1);
    },
    setMarks: function (list) {
      marks = list;
      drawMarks();
    },
    // After a page turn: the boxes belong to the page before.
    redraw: function () {
      shown = null;
      drawMarks();
    },
    // A tap: answers with the highlight there, or "".
    tap: function (x, y) {
      var word = wordAt(x, y);
      var id = "";
      for (var i = 0; word && i < marks.length; ++i) {
        if (word.start >= marks[i].start && word.start < marks[i].end) id = marks[i].id;
      }
      post({ tapped: id });
    },
    // The page holding a character, before any page has been turned.
    pageOf: function (offset) {
      var range = rangeOf(offset, offset + 1);
      return range ? Math.max(0, Math.floor(range.getBoundingClientRect().left / window.innerWidth)) : -1;
    },
    // The text on the page being shown, for a recap.
    readPage: function () {
      var out = "";
      var list = onPage();
      for (var i = 0; i < list.length && out.length < 6000; ++i) out += list[i].node.data + " ";
      post({ pageText: out.replace(/\s+/g, " ") });
    }
  };
})();

#include "catalog.hpp"

#include <string.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegExp>
#include <QSettings>
#include <QUrl>
#include <QXmlStreamReader>
#include <QtConcurrentRun>
#include <bb/data/JsonDataAccess>

#include "vaachak_engine.h"

namespace {

const char kBooksDir[] = "/accounts/1000/shared/books";
const char kGutendex[] = "https://gutendex.com/books";
const char kStandardEbooks[] = "https://standardebooks.org/ebooks";
const char kManyBooks[] = "https://manybooks.net/opds";
const int kWikisourcePageSize = 20;

struct Language {
  const char* code;
  const char* name;
  const char* native;
};

// As in the Android app: every Indian language with a Wikisource of its own.
const Language kWikisourceLanguages[] = {
    {"hi", "Hindi", "\xe0\xa4\xb9\xe0\xa4\xbf\xe0\xa4\xa8\xe0\xa5\x8d\xe0\xa4\xa6\xe0\xa5\x80"},
    {"mr", "Marathi", "\xe0\xa4\xae\xe0\xa4\xb0\xe0\xa4\xbe\xe0\xa4\xa0\xe0\xa5\x80"},
    {"sa", "Sanskrit",
     "\xe0\xa4\xb8\xe0\xa4\x82\xe0\xa4\xb8\xe0\xa5\x8d\xe0\xa4\x95\xe0\xa5\x83\xe0\xa4\xa4\xe0\xa4\xae\xe0\xa5\x8d"},
    {"gu", "Gujarati", "\xe0\xaa\x97\xe0\xab\x81\xe0\xaa\x9c\xe0\xaa\xb0\xe0\xaa\xbe\xe0\xaa\xa4\xe0\xab\x80"},
    {"bn", "Bengali", "\xe0\xa6\xac\xe0\xa6\xbe\xe0\xa6\x82\xe0\xa6\xb2\xe0\xa6\xbe"},
    {"ta", "Tamil", "\xe0\xae\xa4\xe0\xae\xae\xe0\xae\xbf\xe0\xae\xb4\xe0\xaf\x8d"},
    {"te", "Telugu", "\xe0\xb0\xa4\xe0\xb1\x86\xe0\xb0\xb2\xe0\xb1\x81\xe0\xb0\x97\xe0\xb1\x81"},
    {"kn", "Kannada", "\xe0\xb2\x95\xe0\xb2\xa8\xe0\xb3\x8d\xe0\xb2\xa8\xe0\xb2\xa1"},
    {"ml", "Malayalam", "\xe0\xb4\xae\xe0\xb4\xb2\xe0\xb4\xaf\xe0\xb4\xbe\xe0\xb4\xb3\xe0\xb4\x82"},
    {"pa", "Punjabi", "\xe0\xa8\xaa\xe0\xa9\xb0\xe0\xa8\x9c\xe0\xa8\xbe\xe0\xa8\xac\xe0\xa9\x80"},
    {"or", "Odia", "\xe0\xac\x93\xe0\xac\xa1\xe0\xac\xbc\xe0\xac\xbf\xe0\xac\x86"},
    {"as", "Assamese", "\xe0\xa6\x85\xe0\xa6\xb8\xe0\xa6\xae\xe0\xa7\x80\xe0\xa6\xaf\xe0\xa6\xbc\xe0\xa6\xbe"},
};
const int kWikisourceLanguageCount = sizeof(kWikisourceLanguages) / sizeof(kWikisourceLanguages[0]);

QString languageName(const QString& code) {
  for (int i = 0; i < kWikisourceLanguageCount; ++i) {
    if (code == QLatin1String(kWikisourceLanguages[i].code)) {
      return QString::fromUtf8(kWikisourceLanguages[i].native);
    }
  }
  return code;
}

// Percent-encodes UTF-8 for a query string (QUrl in Qt 4 leaves too much).
QString encode(const QString& value) {
  static const char kUnreserved[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~";
  static const char kHex[] = "0123456789ABCDEF";
  const QByteArray utf8 = value.toUtf8();
  QString out;
  for (int i = 0; i < utf8.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(utf8.at(i));
    if (c < 0x80 && strchr(kUnreserved, c) && c != 0) {
      out += QLatin1Char(c);
    } else {
      out += QLatin1Char('%');
      out += QLatin1Char(kHex[c >> 4]);
      out += QLatin1Char(kHex[c & 15]);
    }
  }
  return out;
}

QString decodeEntities(const QString& in) {
  if (!in.contains(QLatin1Char('&'))) return in;
  QString out;
  for (int i = 0; i < in.size(); ++i) {
    if (in.at(i) != QLatin1Char('&')) {
      out += in.at(i);
      continue;
    }
    const int semi = in.indexOf(QLatin1Char(';'), i);
    if (semi < 0 || semi - i > 10) {
      out += in.at(i);
      continue;
    }
    const QString name = in.mid(i + 1, semi - i - 1);
    bool ok = false;
    uint code = 0;
    if (name.startsWith(QLatin1String("#x")) || name.startsWith(QLatin1String("#X"))) {
      code = name.mid(2).toUInt(&ok, 16);
    } else if (name.startsWith(QLatin1Char('#'))) {
      code = name.mid(1).toUInt(&ok, 10);
    } else if (name == QLatin1String("amp")) {
      code = '&', ok = true;
    } else if (name == QLatin1String("lt")) {
      code = '<', ok = true;
    } else if (name == QLatin1String("gt")) {
      code = '>', ok = true;
    } else if (name == QLatin1String("quot")) {
      code = '"', ok = true;
    } else if (name == QLatin1String("apos")) {
      code = '\'', ok = true;
    } else if (name == QLatin1String("nbsp")) {
      code = ' ', ok = true;
    }
    if (!ok || code == 0) {
      out += in.at(i);
      continue;
    }
    out += QString::fromUcs4(&code, 1);
    i = semi;
  }
  return out;
}

QString plainText(const QString& html, int limit) {
  QString text = html;
  text.remove(QRegExp(QLatin1String("<[^>]*>")));
  text = decodeEntities(text).simplified();
  if (text.size() > limit) text = text.left(limit - 1).trimmed() + QChar(0x2026);
  return text;
}

// "Carroll, Lewis" reads better as "Lewis Carroll".
QString personName(const QString& name) {
  const QStringList parts = name.split(QLatin1String(", "));
  if (parts.size() == 2) return parts.at(1).trimmed() + QLatin1Char(' ') + parts.at(0).trimmed();
  return name.trimmed();
}

QVariantMap entry(const QString& kind, const QString& title, const QString& author, const QString& summary,
                  const QString& url, const QString& feedKind) {
  QVariantMap e;
  e.insert(QLatin1String("kind"), kind);
  e.insert(QLatin1String("title"), title);
  e.insert(QLatin1String("author"), author);
  e.insert(QLatin1String("summary"), summary);
  e.insert(QLatin1String("url"), url);
  e.insert(QLatin1String("feedKind"), feedKind);
  return e;
}

QString httpMessage(int status) {
  switch (status) {
    case VAACHAK_HTTP_ERR_DNS:
      return Catalog::tr("No internet connection, or the site could not be found.");
    case VAACHAK_HTTP_ERR_CONNECT:
      return Catalog::tr("Could not reach the site. Check the connection and try again.");
    case VAACHAK_HTTP_ERR_TLS: {
      char detail[256];
      const int code = vaachak_http_tls_error(detail, sizeof(detail));
      // wolfSSL's ASN_BEFORE_DATE_E (-150) and ASN_AFTER_DATE_E (-151): a
      // certificate outside its dates, which is almost always the phone's clock.
      if (code == -150 || code == -151) {
        return Catalog::tr("The secure connection failed. Check that the phone's date and time are right.");
      }
      return Catalog::tr("The secure connection failed (%1).").arg(QString::fromUtf8(detail));
    }
    case VAACHAK_HTTP_ERR_WRITE:
      return Catalog::tr("Could not save the file. Check that the phone has free space.");
    case VAACHAK_HTTP_ERR_CANCELLED:
      return Catalog::tr("Cancelled.");
    case 401:
    case 403:
      return Catalog::tr("The catalog asked for a sign-in. Check the user name and password.");
    case 404:
    case 410:
      return Catalog::tr("The catalog no longer has this page.");
    case 429:
    case 503:
      return Catalog::tr("The site is busy. Try again in a minute.");
    default:
      break;
  }
  if (status < 0) return Catalog::tr("The connection broke off. Try again.");
  return Catalog::tr("The site answered with error %1.").arg(status);
}

// Downloads url into work and returns the HTTP status (negative on failure).
// A personal catalog's sign-in goes only to that catalog's host.
int get(const Catalog::Request& req, const QString& url, const QString& work) {
  QString address = url;
  const int scheme = address.indexOf(QLatin1String("://"));
  if (!req.userinfo.isEmpty() && scheme > 0 && QUrl(url).host().compare(req.authHost, Qt::CaseInsensitive) == 0) {
    address.insert(scheme + 3, req.userinfo + QLatin1Char('@'));
  }
  const QByteArray u = address.toUtf8();
  const QByteArray dest = QFile::encodeName(work);
  const QByteArray ca = QFile::encodeName(req.caFile);
  return vaachak_http_get(u.constData(), dest.constData(), ca.constData(), req.cancel, req.received, req.total);
}

QByteArray readAndRemove(const QString& path) {
  QFile file(path);
  QByteArray data;
  if (file.open(QIODevice::ReadOnly)) {
    data = file.readAll();
    file.close();
  }
  QFile::remove(path);
  return data;
}

// --- Parsers ----------------------------------------------------------------

bool parseGutendex(const QByteArray& data, const QString& url, QVariantMap& feed) {
  bb::data::JsonDataAccess json;
  const QVariantMap root = json.loadFromBuffer(data).toMap();
  if (json.hasError() || !root.contains(QLatin1String("results"))) return false;
  QVariantList entries;
  const QVariantList results = root.value(QLatin1String("results")).toList();
  for (int i = 0; i < results.size(); ++i) {
    const QVariantMap book = results.at(i).toMap();
    const QVariantMap formats = book.value(QLatin1String("formats")).toMap();
    QString epub = formats.value(QLatin1String("application/epub+zip")).toString();
    if (epub.isEmpty()) continue;
    const QVariantList authors = book.value(QLatin1String("authors")).toList();
    const QString author =
        authors.isEmpty() ? QString() : personName(authors.at(0).toMap().value(QLatin1String("name")).toString());
    const QVariantList summaries = book.value(QLatin1String("summaries")).toList();
    const QString summary = summaries.isEmpty() ? QString() : plainText(summaries.at(0).toString(), 200);
    entries.append(
        entry(QLatin1String("book"), book.value(QLatin1String("title")).toString(), author, summary, epub, QString()));
  }
  feed.insert(QLatin1String("entries"), entries);
  feed.insert(QLatin1String("next"), root.value(QLatin1String("next")).toString());
  feed.insert(QLatin1String("search"), QLatin1String(kGutendex));
  Q_UNUSED(url);
  return true;
}

// The ebook grid of standardebooks.org/ebooks. Its public OPDS feed needs a
// Patrons Circle login, so the catalog reads the same pages a browser does.
bool parseStandardEbooks(const QString& html, const QString& url, QVariantMap& feed) {
  const QUrl base(url);
  QVariantList entries;
  const QString marker = QLatin1String("typeof=\"schema:Book\"");
  QRegExp aboutRe(QLatin1String("about=\"(/ebooks/[a-z0-9_/-]+)\""));
  QRegExp nameRe(QLatin1String("property=\"schema:name\">([^<]*)<"));
  int at = html.indexOf(marker);
  while (at >= 0) {
    const int nextAt = html.indexOf(marker, at + marker.size());
    const QString item = html.mid(at, nextAt < 0 ? -1 : nextAt - at);
    at = nextAt;
    if (aboutRe.indexIn(item) < 0) continue;
    const QString path = aboutRe.cap(1);
    const int nameAt = nameRe.indexIn(item);
    if (nameAt < 0) continue;
    const QString title = decodeEntities(nameRe.cap(1)).trimmed();
    QString author;
    const int authorAt = item.indexOf(QLatin1String("class=\"author\""), nameAt);
    if (authorAt >= 0 && nameRe.indexIn(item, authorAt) >= 0) author = decodeEntities(nameRe.cap(1)).trimmed();
    // The site names each EPUB after the book's path: /ebooks/a/b ->
    // /ebooks/a/b/downloads/a_b.epub
    QString id = path.mid(8);
    id.replace(QLatin1Char('/'), QLatin1Char('_'));
    const QString epub =
        base.resolved(QUrl(path + QLatin1String("/downloads/") + id + QLatin1String(".epub"))).toString();
    entries.append(entry(QLatin1String("book"), title, author, QString(), epub, QString()));
  }
  QString next;
  QRegExp nextRe(QLatin1String("<a[^>]*rel=\"next\"[^>]*>"));
  if (nextRe.indexIn(html) >= 0) {
    QRegExp hrefRe(QLatin1String("href=\"([^\"]+)\""));
    if (hrefRe.indexIn(nextRe.cap(0)) >= 0) next = base.resolved(QUrl(decodeEntities(hrefRe.cap(1)))).toString();
  }
  feed.insert(QLatin1String("entries"), entries);
  feed.insert(QLatin1String("next"), next);
  feed.insert(QLatin1String("search"), QLatin1String(kStandardEbooks));
  return !entries.isEmpty() || html.contains(QLatin1String("ebooks-list"));
}

// Resolves a search template against the page it came from. QUrl would
// escape its {braces}, so this joins strings.
QString resolveTemplate(const QString& pageUrl, const QString& tmpl) {
  if (tmpl.startsWith(QLatin1String("http://")) || tmpl.startsWith(QLatin1String("https://"))) return tmpl;
  const QUrl page(pageUrl);
  QString origin = page.scheme() + QLatin1String("://") + page.host();
  if (page.port() > 0) origin += QLatin1Char(':') + QString::number(page.port());
  if (tmpl.startsWith(QLatin1Char('/'))) return origin + tmpl;
  QString dir = page.path();
  dir = dir.left(dir.lastIndexOf(QLatin1Char('/')) + 1);
  if (dir.isEmpty()) dir = QLatin1String("/");
  return origin + dir + tmpl;
}

QString openSearchTemplate(const QByteArray& data, const QString& url) {
  QXmlStreamReader xml(data);
  while (!xml.atEnd()) {
    xml.readNext();
    if (xml.isStartElement() && xml.name() == QLatin1String("Url")) {
      const QString type = xml.attributes().value(QLatin1String("type")).toString();
      const QString tmpl = xml.attributes().value(QLatin1String("template")).toString();
      if (!tmpl.isEmpty() && (type.contains(QLatin1String("atom")) || type.contains(QLatin1String("opds")))) {
        return resolveTemplate(url, tmpl);
      }
    }
  }
  return QString();
}

struct OpdsLink {
  QString rel;
  QString type;
  QString href;
  QString title;
};

bool parseOpds(const QByteArray& data, const Catalog::Request& req, QVariantMap& feed) {
  const QUrl base(req.url);
  QXmlStreamReader xml(data);
  QVariantList entries;
  QString feedTitle;
  QString next;
  QString searchLink;
  QString searchType;
  bool sawFeed = false;
  bool inEntry = false;
  bool inAuthor = false;
  QString title;
  QString author;
  QString summary;
  QList<OpdsLink> links;

  while (!xml.atEnd()) {
    xml.readNext();
    if (xml.isStartElement()) {
      const QStringRef name = xml.name();
      if (name == QLatin1String("feed")) {
        sawFeed = true;
      } else if (name == QLatin1String("entry")) {
        inEntry = true;
        title.clear();
        author.clear();
        summary.clear();
        links.clear();
      } else if (name == QLatin1String("author")) {
        inAuthor = true;
      } else if (name == QLatin1String("name") && inAuthor) {
        const QString who = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
        if (author.isEmpty()) author = who;
      } else if (name == QLatin1String("title")) {
        const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
        if (inEntry) {
          title = text;
        } else if (feedTitle.isEmpty()) {
          feedTitle = text;
        }
      } else if ((name == QLatin1String("summary") || name == QLatin1String("content")) && inEntry) {
        const QString text = plainText(xml.readElementText(QXmlStreamReader::IncludeChildElements), 200);
        if (summary.isEmpty()) summary = text;
      } else if (name == QLatin1String("link")) {
        OpdsLink link;
        link.rel = xml.attributes().value(QLatin1String("rel")).toString();
        link.type = xml.attributes().value(QLatin1String("type")).toString();
        link.title = xml.attributes().value(QLatin1String("title")).toString();
        const QString href = xml.attributes().value(QLatin1String("href")).toString();
        link.href = href.isEmpty() ? QString() : base.resolved(QUrl::fromEncoded(href.toUtf8())).toString();
        if (inEntry) {
          links.append(link);
        } else if (link.rel == QLatin1String("next")) {
          next = link.href;
        } else if (link.rel == QLatin1String("search") && searchLink.isEmpty()) {
          searchLink = link.href;
          searchType = link.type;
          // A raw template keeps its braces; QUrl escaped them.
          if (href.contains(QLatin1String("{searchTerms}"))) searchLink = resolveTemplate(req.url, href);
        }
      }
    } else if (xml.isEndElement()) {
      const QStringRef name = xml.name();
      if (name == QLatin1String("author")) {
        inAuthor = false;
      } else if (name == QLatin1String("entry")) {
        inEntry = false;
        QString epub;
        QString nav;
        bool acquisition = false;
        for (int i = 0; i < links.size(); ++i) {
          const OpdsLink& l = links.at(i);
          if (l.href.isEmpty()) continue;
          if (l.rel.startsWith(QLatin1String("http://opds-spec.org/acquisition"))) {
            acquisition = true;
            if (l.type.startsWith(QLatin1String("application/epub+zip")) && epub.isEmpty()) epub = l.href;
          } else if (l.type.contains(QLatin1String("application/atom+xml")) &&
                     !l.rel.contains(QLatin1String("image")) && l.rel != QLatin1String("alternate") &&
                     l.rel != QLatin1String("self") && nav.isEmpty()) {
            nav = l.href;
          }
        }
        if (!epub.isEmpty()) {
          entries.append(entry(QLatin1String("book"), title, author, summary, epub, QString()));
        } else if (!acquisition && !nav.isEmpty()) {
          entries.append(entry(QLatin1String("nav"), title, QString(), summary, nav, QLatin1String("opds")));
        }
      }
    }
  }
  if (xml.hasError() && !sawFeed) return false;

  QString search;
  if (!searchLink.isEmpty()) {
    if (searchLink.contains(QLatin1String("{searchTerms}"))) {
      search = searchLink;
    } else if (searchType.contains(QLatin1String("opensearchdescription"))) {
      const int status = get(req, searchLink, req.workFile);
      const QByteArray description = readAndRemove(req.workFile);
      if (status == 200) search = openSearchTemplate(description, searchLink);
    }
  }
  feed.insert(QLatin1String("title"), feedTitle);
  feed.insert(QLatin1String("entries"), entries);
  feed.insert(QLatin1String("next"), next);
  feed.insert(QLatin1String("search"), search);
  return true;
}

QString wikisourceApi(const QString& lang) {
  return QString::fromLatin1("https://%1.wikisource.org/w/api.php?action=query&format=json&formatversion=2").arg(lang);
}

QString wikisourceSearchUrl(const QString& lang, const QString& query, int offset) {
  return wikisourceApi(lang) +
         QString::fromLatin1("&list=search&srnamespace=0&srprop=&srlimit=%1&sroffset=%2&srsearch=")
             .arg(QString::number(kWikisourcePageSize), QString::number(offset)) +
         encode(query.trimmed());
}

// A language's book list starts with yesterday's most read works...
QString wikisourcePopularUrl(const QString& lang, int offset) {
  QString url = wikisourceApi(lang) + QLatin1String("&list=mostviewed&pvimlimit=100&meta=siteinfo&siprop=general");
  if (offset > 0) url += QLatin1String("&pvimoffset=") + QString::number(offset);
  return url;
}

// ...then every other work, A to Z.
QString wikisourceAllUrl(const QString& lang, const QString& from) {
  QString url =
      wikisourceApi(lang) + QLatin1String("&list=allpages&apnamespace=0&apfilterredir=nonredirects&aplimit=200");
  if (!from.isEmpty()) url += QLatin1String("&apcontinue=") + encode(from);
  return url;
}

QString wikisourceExportUrl(const QString& lang, const QString& work) {
  QString page = work;
  page.replace(QLatin1Char(' '), QLatin1Char('_'));
  return QString::fromLatin1("https://ws-export.wmcloud.org/?format=epub-3&lang=%1&page=").arg(lang) + encode(page);
}

// Reads a MediaWiki search, most-viewed or all-pages answer as a list of
// works. Chapters are subpages ("Book/Chapter 2" belongs to "Book"), so search
// hits fold into their book, and the book lists keep only whole works.
bool parseWikisource(const QByteArray& data, const QString& url, QVariantMap& feed) {
  bb::data::JsonDataAccess json;
  const QVariantMap root = json.loadFromBuffer(data).toMap();
  if (json.hasError() || !root.contains(QLatin1String("query"))) return false;
  const QUrl parsed = QUrl::fromEncoded(url.toUtf8());
  const QString lang = parsed.host().section(QLatin1Char('.'), 0, 0);
  const QVariantMap query = root.value(QLatin1String("query")).toMap();
  const QVariantMap cont = root.value(QLatin1String("continue")).toMap();
  const bool searching = query.contains(QLatin1String("search"));
  const bool popular = query.contains(QLatin1String("mostviewed"));
  const QString mainPage = query.value(QLatin1String("general")).toMap().value(QLatin1String("mainpage")).toString();
  const QVariantList pages = query
                                 .value(searching ? QLatin1String("search")
                                        : popular ? QLatin1String("mostviewed")
                                                  : QLatin1String("allpages"))
                                 .toList();
  QVariantList entries;
  QStringList seen;
  for (int i = 0; i < pages.size(); ++i) {
    const QVariantMap page = pages.at(i).toMap();
    if (page.contains(QLatin1String("ns")) && page.value(QLatin1String("ns")).toInt() != 0) continue;
    const QString title = page.value(QLatin1String("title")).toString().trimmed();
    if (title.isEmpty() || title == mainPage) continue;
    if (!searching && title.contains(QLatin1Char('/'))) continue;
    const QString work = title.section(QLatin1Char('/'), 0, 0).trimmed();
    if (work.isEmpty() || seen.contains(work)) continue;
    seen.append(work);
    entries.append(
        entry(QLatin1String("book"), work, languageName(lang), QString(), wikisourceExportUrl(lang, work), QString()));
  }
  QString next;
  if (searching) {
    if (cont.contains(QLatin1String("sroffset"))) {
      next = wikisourceSearchUrl(lang, parsed.queryItemValue(QLatin1String("srsearch")),
                                 cont.value(QLatin1String("sroffset")).toInt());
    }
  } else if (popular) {
    next = cont.contains(QLatin1String("pvimoffset"))
               ? wikisourcePopularUrl(lang, cont.value(QLatin1String("pvimoffset")).toInt())
               : wikisourceAllUrl(lang, QString());
  } else if (cont.contains(QLatin1String("apcontinue"))) {
    next = wikisourceAllUrl(lang, cont.value(QLatin1String("apcontinue")).toString());
  }
  feed.insert(QLatin1String("entries"), entries);
  feed.insert(QLatin1String("next"), next);
  feed.insert(QLatin1String("search"), QLatin1String("wikisource:") + lang);
  return true;
}

Catalog::Result fetchJob(const Catalog::Request& req) {
  Catalog::Result result;
  result.id = req.id;
  result.ok = false;
  const int status = get(req, req.url, req.workFile);
  const QByteArray data = readAndRemove(req.workFile);
  if (status != 200) {
    result.message = httpMessage(status);
    return result;
  }
  bool parsed = false;
  if (req.kind == QLatin1String("gutendex")) {
    parsed = parseGutendex(data, req.url, result.feed);
  } else if (req.kind == QLatin1String("standardebooks")) {
    parsed = parseStandardEbooks(QString::fromUtf8(data), req.url, result.feed);
  } else if (req.kind == QLatin1String("wikisource")) {
    parsed = parseWikisource(data, req.url, result.feed);
    // An A-Z batch can hold nothing but chapters: read on until a page has
    // works, so the list never shows an empty page with more behind it.
    Catalog::Request more = req;
    for (int i = 0; parsed && i < 5 && result.feed.value(QLatin1String("entries")).toList().isEmpty(); ++i) {
      more.url = result.feed.value(QLatin1String("next")).toString();
      if (more.url.isEmpty() || (more.cancel && *more.cancel)) break;
      if (get(more, more.url, more.workFile) != 200) break;
      parsed = parseWikisource(readAndRemove(more.workFile), more.url, result.feed);
    }
  } else {
    parsed = parseOpds(data, req, result.feed);
  }
  if (!parsed) {
    result.message = Catalog::tr("This page is not a catalog Vaachak can read.");
    return result;
  }
  result.ok = true;
  return result;
}

QString safeFileName(const QString& title, const QString& author) {
  QString name = author.isEmpty() ? title : author + QLatin1String(" - ") + title;
  name.replace(QRegExp(QLatin1String("[\\\\/:*?\"<>|\\x0000-\\x001f]")), QLatin1String(" "));
  name = name.simplified();
  if (name.size() > 120) name = name.left(120).trimmed();
  if (name.isEmpty() || name.startsWith(QLatin1Char('.'))) name.prepend(QLatin1String("Book "));
  return name;
}

bool isZip(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return false;
  const QByteArray head = file.read(4);
  file.close();
  return head.startsWith("PK\x03\x04");
}

Catalog::Result downloadJob(const Catalog::Request& req) {
  Catalog::Result result;
  result.id = req.id;
  result.ok = false;
  QDir().mkpath(req.destDir);
  int status = get(req, req.url, req.workFile);
  if (status == 200 && !isZip(req.workFile)) {
    // Standard Ebooks first shows a thank-you page whose link carries a
    // one-time download token; follow it once.
    const QString html = QString::fromUtf8(readAndRemove(req.workFile));
    QRegExp tokenRe(QLatin1String("(/ebooks/[^\"'\\s<>?=]+\\.epub\\?download-token=[^\"'&\\s<>]+)"));
    if (tokenRe.indexIn(html) >= 0) {
      const QString next = QUrl(req.url).resolved(QUrl(decodeEntities(tokenRe.cap(1)))).toString();
      status = get(req, next, req.workFile);
    }
  }
  if (status != 200) {
    QFile::remove(req.workFile);
    result.message = httpMessage(status);
    return result;
  }
  if (!isZip(req.workFile)) {
    QFile::remove(req.workFile);
    result.message = Catalog::tr("The catalog sent a web page instead of a book.");
    return result;
  }
  const QString name = safeFileName(req.title, req.author);
  QString path = req.destDir + QLatin1Char('/') + name + QLatin1String(".epub");
  for (int n = 2; QFile::exists(path); ++n) {
    path = req.destDir + QLatin1Char('/') + name + QString::fromLatin1(" (%1).epub").arg(n);
  }
  if (!QFile::rename(req.workFile, path) && !(QFile::copy(req.workFile, path) && QFile::remove(req.workFile))) {
    QFile::remove(req.workFile);
    result.message = httpMessage(VAACHAK_HTTP_ERR_WRITE);
    return result;
  }
  // Other apps (and the library) need to read it.
  QFile::setPermissions(path,
                        QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther);
  result.ok = true;
  result.path = path;
  return result;
}

}  // namespace

Catalog::Catalog(QObject* parent)
    : QObject(parent),
      m_caFile(QDir::currentPath() + QLatin1String("/app/native/assets/certs/cacert.pem")),
      m_workDir(QDir::currentPath() + QLatin1String("/data/catalog")),
      m_nextId(1),
      m_downloading(false),
      m_downloadProgress(0),
      m_cancel(0),
      m_received(0),
      m_total(-1),
      m_downloadWatcher(new QFutureWatcher<Result>(this)) {
  QDir().mkpath(m_workDir);
  QSettings settings;
  m_personal = settings.value(QLatin1String("catalog/personal")).toList();
  connect(m_downloadWatcher, SIGNAL(finished()), this, SLOT(onDownloadFinished()));
  m_progressTimer.setInterval(300);
  connect(&m_progressTimer, SIGNAL(timeout()), this, SLOT(pollProgress()));
}

Catalog::~Catalog() {
  m_cancel = 1;
  m_downloadWatcher->waitForFinished();
}

QVariantList Catalog::sources() const {
  QVariantList list;
  QVariantMap s;
  s.insert(QLatin1String("title"), tr("Project Gutenberg"));
  s.insert(QLatin1String("subtitle"), tr("70,000 free classics"));
  s.insert(QLatin1String("kind"), QLatin1String("gutendex"));
  s.insert(QLatin1String("url"), QLatin1String(kGutendex));
  s.insert(QLatin1String("personal"), false);
  list.append(s);
  s.insert(QLatin1String("title"), tr("Standard Ebooks"));
  s.insert(QLatin1String("subtitle"), tr("Carefully produced public-domain books"));
  s.insert(QLatin1String("kind"), QLatin1String("standardebooks"));
  s.insert(QLatin1String("url"), QLatin1String(kStandardEbooks));
  list.append(s);
  s.insert(QLatin1String("title"), tr("ManyBooks"));
  s.insert(QLatin1String("subtitle"), tr("Free ebooks by genre"));
  s.insert(QLatin1String("kind"), QLatin1String("opds"));
  s.insert(QLatin1String("url"), QLatin1String(kManyBooks));
  list.append(s);
  s.insert(QLatin1String("title"), tr("Wikisource %1 Indian languages").arg(QChar(0x00B7)));
  s.insert(QLatin1String("subtitle"), tr("Hindi, Marathi, Tamil, Bengali and more"));
  s.insert(QLatin1String("kind"), QLatin1String("wikisource-languages"));
  s.insert(QLatin1String("url"), QString());
  list.append(s);
  for (int i = 0; i < m_personal.size(); ++i) {
    const QVariantMap p = m_personal.at(i).toMap();
    QVariantMap mine;
    mine.insert(QLatin1String("title"), p.value(QLatin1String("title")));
    mine.insert(QLatin1String("subtitle"), QUrl(p.value(QLatin1String("url")).toString()).host());
    mine.insert(QLatin1String("kind"), QLatin1String("opds"));
    mine.insert(QLatin1String("url"), p.value(QLatin1String("url")));
    mine.insert(QLatin1String("personal"), true);
    mine.insert(QLatin1String("index"), i);
    list.append(mine);
  }
  return list;
}

QVariantList Catalog::wikisourceLanguages() const {
  QVariantList list;
  for (int i = 0; i < kWikisourceLanguageCount; ++i) {
    QVariantMap e = entry(QLatin1String("nav"), QString::fromUtf8(kWikisourceLanguages[i].native), QString(),
                          tr(kWikisourceLanguages[i].name), QString(), QLatin1String("wikisource"));
    const QString code = QLatin1String(kWikisourceLanguages[i].code);
    e.insert(QLatin1String("search"), QLatin1String("wikisource:") + code);
    e.insert(QLatin1String("url"), wikisourcePopularUrl(code, 0));
    list.append(e);
  }
  return list;
}

void Catalog::addCredentials(Request& req) const {
  const QUrl target(req.url);
  for (int i = 0; i < m_personal.size(); ++i) {
    const QVariantMap p = m_personal.at(i).toMap();
    const QString user = p.value(QLatin1String("user")).toString();
    if (user.isEmpty()) continue;
    if (QUrl(p.value(QLatin1String("url")).toString()).host().compare(target.host(), Qt::CaseInsensitive) != 0) {
      continue;
    }
    req.authHost = target.host();
    req.userinfo = encode(user) + QLatin1Char(':') + encode(p.value(QLatin1String("password")).toString());
    return;
  }
}

int Catalog::fetch(const QString& kind, const QString& url) {
  Request req;
  req.id = m_nextId++;
  req.kind = kind;
  req.url = url;
  addCredentials(req);
  req.caFile = m_caFile;
  req.workFile = m_workDir + QString::fromLatin1("/feed-%1.tmp").arg(req.id);
  req.cancel = 0;
  req.received = 0;
  req.total = 0;
  QFutureWatcher<Result>* watcher = new QFutureWatcher<Result>(this);
  connect(watcher, SIGNAL(finished()), this, SLOT(onFetchFinished()));
  watcher->setFuture(QtConcurrent::run(fetchJob, req));
  return req.id;
}

void Catalog::onFetchFinished() {
  QFutureWatcher<Result>* watcher = static_cast<QFutureWatcher<Result>*>(sender());
  const Result result = watcher->result();
  watcher->deleteLater();
  if (result.ok) {
    emit feedLoaded(result.id, result.feed);
  } else {
    emit feedFailed(result.id, result.message);
  }
}

QString Catalog::searchUrl(const QString& kind, const QString& search, const QString& query) const {
  const QString q = query.trimmed();
  if (q.isEmpty() || search.isEmpty()) return QString();
  if (search.startsWith(QLatin1String("wikisource:"))) return wikisourceSearchUrl(search.mid(11), q, 0);
  if (kind == QLatin1String("gutendex")) return search + QLatin1String("?search=") + encode(q);
  if (kind == QLatin1String("standardebooks")) return search + QLatin1String("?query=") + encode(q);
  // OpenSearch template: fill searchTerms, drop optional parameters.
  QString url = search;
  url.replace(QLatin1String("{searchTerms}"), encode(q));
  url.remove(QRegExp(QLatin1String("\\{[^}]*\\?\\}")));
  return url;
}

bool Catalog::addSource(const QString& title, const QString& url, const QString& user, const QString& password) {
  QString address = url.trimmed();
  if (!address.contains(QLatin1String("://"))) address.prepend(QLatin1String("https://"));
  if (!address.startsWith(QLatin1String("http://")) && !address.startsWith(QLatin1String("https://"))) return false;
  if (QUrl(address).host().isEmpty()) return false;
  QVariantMap p;
  p.insert(QLatin1String("title"), title.trimmed().isEmpty() ? QUrl(address).host() : title.trimmed());
  p.insert(QLatin1String("url"), address);
  p.insert(QLatin1String("user"), user);
  p.insert(QLatin1String("password"), password);
  m_personal.append(p);
  saveSources();
  return true;
}

void Catalog::removeSource(int index) {
  if (index < 0 || index >= m_personal.size()) return;
  m_personal.removeAt(index);
  saveSources();
}

void Catalog::saveSources() {
  QSettings settings;
  settings.setValue(QLatin1String("catalog/personal"), m_personal);
  emit sourcesChanged();
}

void Catalog::download(const QVariantMap& item) {
  if (m_downloading) return;
  Request req;
  req.id = m_nextId++;
  req.kind = QLatin1String("download");
  req.url = item.value(QLatin1String("url")).toString();
  addCredentials(req);
  req.caFile = m_caFile;
  req.workFile = m_workDir + QString::fromLatin1("/download-%1.tmp").arg(req.id);
  req.destDir = QLatin1String(kBooksDir);
  req.title = item.value(QLatin1String("title")).toString();
  req.author = item.value(QLatin1String("author")).toString();
  m_cancel = 0;
  m_received = 0;
  m_total = -1;
  req.cancel = &m_cancel;
  req.received = &m_received;
  req.total = &m_total;
  m_downloading = true;
  m_downloadTitle = req.title;
  m_downloadProgress = 0;
  emit downloadChanged();
  m_progressTimer.start();
  m_downloadWatcher->setFuture(QtConcurrent::run(downloadJob, req));
}

void Catalog::cancelDownload() {
  if (m_downloading) m_cancel = 1;
}

void Catalog::pollProgress() {
  const long long total = m_total;
  const long long received = m_received;
  // Unknown size (Wikisource builds the EPUB on the fly): show -1 so the
  // page can switch to an indeterminate bar.
  const double progress = total > 0 ? qMin(1.0, double(received) / double(total)) : -1.0;
  if (progress != m_downloadProgress) {
    m_downloadProgress = progress;
    emit downloadChanged();
  }
}

void Catalog::onDownloadFinished() {
  m_progressTimer.stop();
  const Result result = m_downloadWatcher->result();
  const QString title = m_downloadTitle;
  // A cancel the reader asked for needs no message.
  const QString message = m_cancel ? QString() : result.message;
  m_downloading = false;
  m_downloadTitle.clear();
  m_downloadProgress = 0;
  emit downloadChanged();
  emit downloadFinished(result.ok, result.path, title, message);
}

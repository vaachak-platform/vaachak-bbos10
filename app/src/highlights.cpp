#include "highlights.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QUuid>
#include <QtAlgorithms>
#include <bb/data/JsonDataAccess>
#include <cstdio>

namespace {

bool inReadingOrder(const QVariant& a, const QVariant& b) {
  const QVariantMap x = a.toMap();
  const QVariantMap y = b.toMap();
  const int sx = x.value("spine").toInt();
  const int sy = y.value("spine").toInt();
  if (sx != sy) return sx < sy;
  return x.value("start").toInt() < y.value("start").toInt();
}

}  // namespace

HighlightStore::HighlightStore(QObject* parent)
    : QObject(parent), m_file(QDir::currentPath() + "/data/highlights.json"), m_readable(true) {
  load();
}

QStringList HighlightStore::tags() const {
  return QStringList() << "General" << "Research" << "Quotes" << "Characters" << "Recap";
}

void HighlightStore::load() {
  if (!QFile::exists(m_file)) return;
  bb::data::JsonDataAccess json;
  const QVariant data = json.load(m_file);
  if (json.hasError() || data.type() != QVariant::List) {
    std::fprintf(stderr, "[ERR] [APP] Could not read the saved highlights\n");
    m_readable = false;
    return;
  }
  m_items = data.toList();
}

void HighlightStore::save() {
  if (!m_readable) {
    // Keep a file this version cannot read rather than write over it.
    QFile::rename(m_file, m_file + "." + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".bad");
    m_readable = true;
  }
  // Written beside the real file first, so a full disk or a crash halfway
  // cannot lose what was there.
  const QString temp = m_file + ".new";
  bb::data::JsonDataAccess json;
  json.save(QVariant(m_items), temp);
  bool ok = !json.hasError();
  if (ok) {
    const QByteArray from = QFile::encodeName(temp);
    const QByteArray to = QFile::encodeName(m_file);
    ok = std::rename(from.constData(), to.constData()) == 0;
  }
  if (!ok) {
    std::fprintf(stderr, "[ERR] [APP] Could not save the highlights\n");
    emit saveFailed();
  }
}

int HighlightStore::indexOf(const QString& id) const {
  for (int i = 0; i < m_items.size(); ++i) {
    if (m_items.at(i).toMap().value("id").toString() == id) return i;
  }
  return -1;
}

QVariantList HighlightStore::list(const QString& tag, const QString& query) const {
  QVariantList out;
  const QString needle = query.trimmed();
  for (int i = m_items.size() - 1; i >= 0; --i) {
    const QVariantMap m = m_items.at(i).toMap();
    if (!tag.isEmpty() && m.value("tag").toString() != tag) continue;
    if (!needle.isEmpty() && !m.value("text").toString().contains(needle, Qt::CaseInsensitive) &&
        !m.value("note").toString().contains(needle, Qt::CaseInsensitive) &&
        !m.value("title").toString().contains(needle, Qt::CaseInsensitive)) {
      continue;
    }
    out << m;
  }
  return out;
}

QVariantList HighlightStore::forBook(const QString& path) const {
  QVariantList out;
  for (int i = 0; i < m_items.size(); ++i) {
    if (m_items.at(i).toMap().value("path").toString() == path) out << m_items.at(i);
  }
  qStableSort(out.begin(), out.end(), inReadingOrder);
  return out;
}

QVariantMap HighlightStore::get(const QString& id) const {
  const int index = indexOf(id);
  return index < 0 ? QVariantMap() : m_items.at(index).toMap();
}

QString HighlightStore::add(const QVariantMap& highlight) {
  QVariantMap m = highlight;
  const QString id = QUuid::createUuid().toString();
  m["id"] = id;
  // As text: JSON numbers may lose precision on the way back.
  m["created"] = QString::number(QDateTime::currentMSecsSinceEpoch());
  if (!tags().contains(m.value("tag").toString())) m["tag"] = tags().first();
  m_items << m;
  save();
  emit changed();
  return id;
}

void HighlightStore::update(const QString& id, const QString& tag, const QString& note) {
  const int index = indexOf(id);
  if (index < 0) return;
  QVariantMap m = m_items.at(index).toMap();
  if (tags().contains(tag)) m["tag"] = tag;
  m["note"] = note.trimmed();
  m_items[index] = m;
  save();
  emit changed();
}

void HighlightStore::remove(const QString& id) {
  const int index = indexOf(id);
  if (index < 0) return;
  m_items.removeAt(index);
  save();
  emit changed();
}

QString HighlightStore::recent(const QString& path, int limit) const {
  QStringList texts;
  for (int i = m_items.size() - 1; i >= 0 && texts.size() < limit; --i) {
    const QVariantMap m = m_items.at(i).toMap();
    if (m.value("path").toString() != path || m.value("tag").toString() == "Recap") continue;
    texts.prepend(m.value("text").toString());
  }
  return texts.join("\n");
}

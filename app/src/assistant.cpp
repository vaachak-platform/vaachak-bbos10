#include "assistant.hpp"

#include <QDir>
#include <QFile>
#include <QRegExp>
#include <QSettings>
#include <QUrl>
#include <QtConcurrentRun>
#include <bb/data/JsonDataAccess>
#include <cstdio>

#include "pictures.hpp"
#include "vaachak_engine.h"

namespace {

const char kGemini[] = "https://generativelanguage.googleapis.com/v1beta/";
// The same limits as the Android app.
const int kMaxPrompt = 48000;
const int kMaxAnswer = 32000;
const long long kMaxTextBytes = 1024 * 1024;
const long long kMaxImageBytes = 12 * 1024 * 1024;
const int kMaxModelPages = 8;

QString workDir() { return QDir::currentPath() + "/data/ai"; }

QByteArray jsonString(const QString& text) {
  QByteArray out = "\"";
  const QByteArray in = text.toUtf8();
  for (int i = 0; i < in.size(); ++i) {
    const char c = in.at(i);
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) {
      out += ' ';
    } else {
      out += c;
    }
  }
  return out + "\"";
}

QByteArray promptBody(const QString& prompt) {
  return "{\"contents\":[{\"parts\":[{\"text\":" + jsonString(prompt) + "}]}]}";
}

// Printable ASCII without spaces: anything else would break the header.
bool isToken(const QString& text) {
  for (int i = 0; i < text.size(); ++i) {
    if (text.at(i).unicode() <= 0x20 || text.at(i).unicode() >= 0x7F) return false;
  }
  return !text.isEmpty() && text.size() <= 4096;
}

// Gemini models that answer text with text, by name.
bool isTextModel(const QString& id) {
  if (!QRegExp("gemini-[a-z0-9][a-z0-9.\\-]{0,100}").exactMatch(id)) return false;
  static const char* const kOther[] = {"image",      "tts",  "audio",       "live", "robotics", "computer",
                                       "transcribe", "omni", "customtools", "nano", "banana",   "embedding"};
  for (unsigned i = 0; i < sizeof(kOther) / sizeof(kOther[0]); ++i) {
    if (id.contains(QLatin1String(kOther[i]))) return false;
  }
  return true;
}

QString transportError(int rc) {
  switch (rc) {
    case VAACHAK_HTTP_ERR_DNS:
      return Assistant::tr("The AI service could not be found. Check your connection.");
    case VAACHAK_HTTP_ERR_TLS:
      return Assistant::tr("A secure connection could not be made. Check the phone's date and time.");
    case VAACHAK_HTTP_ERR_WRITE:
      return Assistant::tr("The answer was too large, or the phone's storage is full.");
    case VAACHAK_HTTP_ERR_URL:
      return Assistant::tr("The address must start with https://.");
    default:
      return Assistant::tr("The AI service did not answer. Check your connection and try again.");
  }
}

QString statusError(int status, bool image) {
  if (status == 400 && !image) return Assistant::tr("Gemini refused the request. Check your key and model.");
  if (status == 401 || status == 403) {
    return image ? Assistant::tr("The image service refused your token.")
                 : Assistant::tr("Gemini refused your key. Check it in Settings.");
  }
  if (status == 402) return Assistant::tr("The provider asks for payment. Check your account there.");
  if (status == 404) {
    return image ? Assistant::tr("There is no image service at that address.")
                 : Assistant::tr("That model is no longer offered. Choose another in Settings.");
  }
  if (status == 429) return Assistant::tr("You have reached the provider's limit. Try again later.");
  if (status >= 300 && status < 400) return Assistant::tr("The address redirects. Enter the final https address.");
  if (status >= 500) return Assistant::tr("The AI service is unavailable. Try again later.");
  return Assistant::tr("The AI service answered with error %1.").arg(status);
}

int send(const Assistant::Request& req, const QByteArray& url, long long limit, QByteArray* answer) {
  QDir().mkpath(workDir());
  const QByteArray file = QFile::encodeName(req.workFile);
  const QByteArray ca = QFile::encodeName(req.caFile);
  const int status = vaachak_http_request(req.body.isEmpty() ? "GET" : "POST", url.constData(),
                                          req.headers.constData(), req.body.constData(),
                                          static_cast<size_t>(req.body.size()), file.constData(), ca.constData(),
                                          limit, req.cancel);
  QFile in(req.workFile);
  if (status > 0 && in.open(QIODevice::ReadOnly)) *answer = in.readAll();
  in.close();
  QFile::remove(req.workFile);
  return status;
}

QVariantMap parseObject(const QByteArray& json) {
  bb::data::JsonDataAccess access;
  const QVariant value = access.loadFromBuffer(json);
  return access.hasError() ? QVariantMap() : value.toMap();
}

// The text of a complete answer, or "" when it was cut short or blocked.
QString answerText(const QVariantMap& result) {
  const QVariantList candidates = result.value("candidates").toList();
  if (candidates.isEmpty()) return QString();
  const QVariantMap candidate = candidates.first().toMap();
  if (candidate.value("finishReason").toString() != "STOP") return QString();
  const QVariantList parts = candidate.value("content").toMap().value("parts").toList();
  QStringList texts;
  for (int i = 0; i < parts.size(); ++i) {
    const QVariantMap part = parts.at(i).toMap();
    if (!part.value("thought").toBool() && part.contains("text")) texts << part.value("text").toString();
  }
  // Gemini marks bold text with ** whatever it is asked.
  const QString text = texts.join("\n").remove("**").trimmed();
  return text.size() > kMaxAnswer ? QString() : text;
}

Assistant::Answer findModelsJob(const Assistant::Request& req) {
  Assistant::Answer answer;
  answer.kind = req.kind;
  answer.ok = false;
  QByteArray token;
  for (int page = 0; page < kMaxModelPages; ++page) {
    QByteArray url = req.url;
    if (!token.isEmpty()) url += "&pageToken=" + QUrl::toPercentEncoding(QString::fromUtf8(token));
    QByteArray json;
    const int status = send(req, url, kMaxTextBytes, &json);
    if (status != 200) {
      answer.text = status < 0 ? transportError(status) : statusError(status, false);
      return answer;
    }
    const QVariantMap result = parseObject(json);
    const QVariantList models = result.value("models").toList();
    for (int i = 0; i < models.size(); ++i) {
      const QVariantMap model = models.at(i).toMap();
      QString id = model.value("name").toString();
      if (id.startsWith("models/")) id.remove(0, 7);
      if (isTextModel(id) && model.value("supportedGenerationMethods").toStringList().contains("generateContent") &&
          !answer.models.contains(id)) {
        answer.models << id;
      }
    }
    const QByteArray next = result.value("nextPageToken").toByteArray();
    if (next.isEmpty() || next == token || next.size() > 4096) break;
    token = next;
  }
  answer.models.sort();
  answer.ok = !answer.models.isEmpty();
  answer.text = answer.ok ? Assistant::tr("%1 models found. Choose one.").arg(answer.models.size())
                          : Assistant::tr("Gemini listed no text models for this key.");
  return answer;
}

// The picture itself, or JSON holding it as base64 ({"image": ...} or
// Cloudflare's {"success": true, "result": {"image": ...}}).
Assistant::Answer drawJob(const Assistant::Request& req) {
  Assistant::Answer answer;
  answer.kind = req.kind;
  answer.ok = false;
  QByteArray data;
  const int status = send(req, req.url, kMaxImageBytes, &data);
  if (status != 200) {
    answer.text = status < 0 ? transportError(status) : statusError(status, true);
    return answer;
  }
  if (data.trimmed().startsWith('{')) {
    const QVariantMap result = parseObject(data);
    QByteArray encoded = result.value("image").toByteArray();
    if (encoded.isEmpty()) encoded = result.value("result").toMap().value("image").toByteArray();
    data = QByteArray::fromBase64(encoded);
  }
  const QString file = req.workFile + ".jpg";
  QFile out(file);
  bool ok = !data.isEmpty() && out.open(QIODevice::WriteOnly) && out.write(data) == data.size();
  out.close();
  // Shown only once it has really decoded, at a size that fits the screen.
  if (ok) {
    const QImage image = loadPicture(file, QSize(1024, 1024), false);
    ok = !image.isNull() && savePicture(image, file);
  }
  if (!ok) {
    QFile::remove(file);
    answer.text = Assistant::tr("The image service did not send a picture.");
    return answer;
  }
  answer.ok = true;
  answer.text = QUrl::fromLocalFile(file).toString();
  return answer;
}

// Runs on a worker thread.
Assistant::Answer askJob(const Assistant::Request& req) {
  if (req.kind == "models") return findModelsJob(req);
  if (req.kind == "visualize") return drawJob(req);
  Assistant::Answer answer;
  answer.kind = req.kind;
  QByteArray json;
  const int status = send(req, req.url, kMaxTextBytes, &json);
  if (status != 200) {
    answer.ok = false;
    answer.text = status < 0 ? transportError(status) : statusError(status, false);
    return answer;
  }
  answer.text = answerText(parseObject(json));
  answer.ok = !answer.text.isEmpty();
  if (!answer.ok) answer.text = Assistant::tr("Gemini sent no complete answer. Try again, or select less text.");
  return answer;
}

}  // namespace

Assistant::Assistant(QObject* parent)
    : QObject(parent),
      m_offline(false),
      m_busy(false),
      m_cancelled(false),
      m_cancel(0),
      m_drawings(0),
      m_watcher(new QFutureWatcher<Answer>(this)) {
  QSettings settings;
  m_key = settings.value("ai/key").toString();
  m_model = settings.value("ai/model").toString();
  m_models = settings.value("ai/models").toStringList();
  m_imageUrl = settings.value("ai/imageUrl").toString();
  m_imageToken = settings.value("ai/imageToken").toString();
  m_offline = settings.value("ai/offline", false).toBool();
  // Drawings from earlier sessions.
  QDir dir(workDir());
  const QStringList files = dir.entryList(QDir::Files);
  for (int i = 0; i < files.size(); ++i) dir.remove(files.at(i));
  connect(m_watcher, SIGNAL(finished()), this, SLOT(onFinished()));
}

Assistant::~Assistant() {
  m_cancel = 1;
  m_watcher->waitForFinished();
}

void Assistant::setOffline(bool on) {
  if (on == m_offline) return;
  m_offline = on;
  QSettings().setValue("ai/offline", on);
  if (on) cancel();
  emit settingsChanged();
}

bool Assistant::saveKey(const QString& typed) {
  const QString key = typed.trimmed();
  if (!key.isEmpty() && !isToken(key)) return false;
  m_key = key;
  QSettings settings;
  if (key.isEmpty()) {
    settings.remove("ai/key");
  } else {
    settings.setValue("ai/key", key);
  }
  emit settingsChanged();
  return true;
}

void Assistant::setModel(const QString& model) {
  if (model == m_model || !isTextModel(model)) return;
  m_model = model;
  QSettings().setValue("ai/model", model);
  emit settingsChanged();
}

bool Assistant::saveImageEndpoint(const QString& typedUrl, const QString& typedToken) {
  const QString url = typedUrl.trimmed();
  const QString token = typedToken.trimmed();
  if (!token.isEmpty() && !isToken(token)) return false;
  if (!url.isEmpty()) {
    const QUrl parsed(url, QUrl::StrictMode);
    if (!isToken(url) || !parsed.isValid() || parsed.scheme().toLower() != "https" || parsed.host().isEmpty() ||
        !parsed.userInfo().isEmpty()) {
      return false;
    }
  }
  // A saved token belongs to the address it was saved with.
  if (url != m_imageUrl || !token.isEmpty()) m_imageToken = token;
  m_imageUrl = url;
  QSettings settings;
  settings.setValue("ai/imageUrl", m_imageUrl);
  settings.setValue("ai/imageToken", m_imageToken);
  emit settingsChanged();
  return true;
}

QByteArray Assistant::keyHeader() const {
  return "x-goog-api-key: " + m_key.toLatin1() + "\r\nContent-Type: application/json\r\n";
}

void Assistant::refuse(const QString& kind, const QString& why) { emit answered(kind, false, why); }

void Assistant::run(const Request& request) {
  if (m_offline) {
    refuse(request.kind, tr("Offline mode is on, so nothing was sent. Turn it off in Settings."));
    return;
  }
  if (m_watcher->isRunning()) {
    refuse(request.kind, tr("Still finishing the last question. Try again in a moment."));
    return;
  }
  Request req = request;
  m_cancel = 0;
  m_cancelled = false;
  req.cancel = &m_cancel;
  req.workFile = workDir() + "/answer-" + QString::number(++m_drawings);
  req.caFile = QDir::currentPath() + "/app/native/assets/certs/cacert.pem";
  m_busy = true;
  emit busyChanged();
  m_watcher->setFuture(QtConcurrent::run(askJob, req));
}

void Assistant::ask(const QString& kind, const QString& prompt) {
  // run() refuses in offline mode; asking for a key or a model first would mislead.
  if (!m_offline && !hasKey()) {
    refuse(kind, tr("Add your Gemini key in Settings first."));
    return;
  }
  if (!m_offline && m_model.isEmpty()) {
    refuse(kind, tr("Choose a Gemini model in Settings first."));
    return;
  }
  Request req;
  req.kind = kind;
  req.url = QByteArray(kGemini) + "models/" + m_model.toLatin1() + ":generateContent";
  req.headers = keyHeader();
  req.body = promptBody(prompt.left(kMaxPrompt));
  run(req);
}

void Assistant::findModels() {
  if (!hasKey()) {
    refuse("models", tr("Save your Gemini key first."));
    return;
  }
  Request req;
  req.kind = "models";
  req.url = QByteArray(kGemini) + "models?pageSize=100";
  req.headers = keyHeader();
  run(req);
}

void Assistant::test() { ask("test", "Explain the phrase The silence was deafening in two sentences."); }

void Assistant::explain(const QString& text) {
  ask("explain", "Provide a simple, 2-sentence explanation for: " + text);
}

void Assistant::who(const QString& text, const QString& title, const QString& author) {
  // Multi-argument arg(): a "%1" in a title must not be filled in as well.
  ask("who", QString("Reading '%1' by %2. Identify character '%3' without spoilers.").arg(title, author, text));
}

void Assistant::recap(const QString& title, const QString& highlights, const QString& page) {
  ask("recap", QString("I am returning to read '%1'.\nBased on my previous highlights: \"%2\"\nAnd current page: "
                       "\"%3\"\nProvide a quick 3-sentence recap and 'Who's Who' for this scene. Avoid future spoilers.")
                   .arg(title, highlights.left(24000), page.left(16000)));
}

void Assistant::visualize(const QString& text) {
  if (m_imageUrl.isEmpty() || !hasImageToken()) {
    refuse("visualize", tr("Add your Cloudflare image address and token in Settings first."));
    return;
  }
  Request req;
  req.kind = "visualize";
  req.url = m_imageUrl.toLatin1();
  req.headers = "Authorization: Bearer " + m_imageToken.toLatin1() + "\r\nContent-Type: application/json\r\n";
  req.body = "{\"prompt\":" + jsonString(text.left(2000)) + "}";
  run(req);
}

void Assistant::cancel() {
  if (!m_busy) return;
  m_cancel = 1;
  m_cancelled = true;
  m_busy = false;
  emit busyChanged();
}

void Assistant::onFinished() {
  const Answer answer = m_watcher->result();
  if (m_cancelled) return;
  m_busy = false;
  if (answer.kind == "models" && answer.ok) {
    m_models = answer.models;
    QSettings().setValue("ai/models", m_models);
    if (!m_models.contains(m_model)) {
      m_model.clear();
      QSettings().remove("ai/model");
    }
    emit settingsChanged();
  }
  emit busyChanged();
  emit answered(answer.kind, answer.ok, answer.text);
}

#ifndef VAACHAK_ASSISTANT_HPP
#define VAACHAK_ASSISTANT_HPP

#include <QFutureWatcher>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

// Ask AI, as in Vaachak Leisure for Android: Explain, Who and Recap through
// Google Gemini with the reader's own key and chosen model, and Visualize
// through their own Cloudflare image endpoint. Nothing is sent until the
// reader taps one of these, and offline mode refuses them all.
//
// Keys are kept in the app's private settings and never logged.
class Assistant : public QObject {
  Q_OBJECT
  // Ready to answer: a key and a model are saved and offline mode is off.
  Q_PROPERTY(bool ready READ ready NOTIFY settingsChanged)
  Q_PROPERTY(bool canDraw READ canDraw NOTIFY settingsChanged)
  Q_PROPERTY(bool offline READ offline WRITE setOffline NOTIFY settingsChanged)
  Q_PROPERTY(bool hasKey READ hasKey NOTIFY settingsChanged)
  Q_PROPERTY(QString model READ model WRITE setModel NOTIFY settingsChanged)
  Q_PROPERTY(QStringList models READ models NOTIFY settingsChanged)
  Q_PROPERTY(QString imageUrl READ imageUrl NOTIFY settingsChanged)
  Q_PROPERTY(bool hasImageToken READ hasImageToken NOTIFY settingsChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

 public:
  explicit Assistant(QObject* parent = 0);
  virtual ~Assistant();

  bool ready() const { return !m_offline && hasKey() && !m_model.isEmpty(); }
  bool canDraw() const { return !m_offline && !m_imageUrl.isEmpty() && hasImageToken(); }
  bool offline() const { return m_offline; }
  void setOffline(bool on);
  bool hasKey() const { return !m_key.isEmpty(); }
  QString model() const { return m_model; }
  void setModel(const QString& model);
  QStringList models() const { return m_models; }
  QString imageUrl() const { return m_imageUrl; }
  bool hasImageToken() const { return !m_imageToken.isEmpty(); }
  bool busy() const { return m_busy; }

  // An empty key removes the saved one. False when it cannot be a key.
  Q_INVOKABLE bool saveKey(const QString& key);
  // An empty token keeps the saved one, unless the address is empty too.
  Q_INVOKABLE bool saveImageEndpoint(const QString& url, const QString& token);

  // Each answers with answered(kind, ok, text). kind is "models", "test",
  // "explain", "who", "recap" or "visualize", whose text is a file:// URL.
  Q_INVOKABLE void findModels();
  Q_INVOKABLE void test();
  Q_INVOKABLE void explain(const QString& text);
  Q_INVOKABLE void who(const QString& text, const QString& title, const QString& author);
  Q_INVOKABLE void visualize(const QString& text);
  Q_INVOKABLE void recap(const QString& title, const QString& highlights, const QString& page);
  // Stops waiting for the answer; none follows.
  Q_INVOKABLE void cancel();

  // Worker-thread types, public for QtConcurrent.
  struct Request {
    QString kind;
    QByteArray url;
    QByteArray headers;
    QByteArray body;
    QString workFile;
    QString caFile;
    volatile int* cancel;
  };
  struct Answer {
    QString kind;
    bool ok;
    QString text;
    QStringList models;
  };

 signals:
  void settingsChanged();
  void busyChanged();
  void answered(const QString& kind, bool ok, const QString& text);

 private slots:
  void onFinished();

 private:
  void ask(const QString& kind, const QString& prompt);
  void run(const Request& request);
  void refuse(const QString& kind, const QString& why);
  QByteArray keyHeader() const;

  QString m_key;
  QString m_model;
  QStringList m_models;
  QString m_imageUrl;
  QString m_imageToken;
  bool m_offline;
  bool m_busy;
  bool m_cancelled;
  volatile int m_cancel;
  int m_drawings;
  QFutureWatcher<Answer>* m_watcher;
};

#endif

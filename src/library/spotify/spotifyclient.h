#pragma once

#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTcpServer>
#include <functional>

#include "preferences/usersettings.h"

// Curadoria DJ App: cliente da Web API do Spotify (playlists + controle do player
// do Spotify via Spotify Connect; o áudio sai do app do Spotify, nada é baixado).
// Login OAuth com PKCE (sem client secret), retorno em http://127.0.0.1:8888/callback.
// Usa os endpoints atuais (GET /playlists/{id}/items, mudança de fev/2026).

struct SpotifyPlaylist {
    QString id;
    QString name;
    QString owner;
    int count = -1;
};

struct SpotifyTrack {
    QString uid;
    QString id;
    QString name;
    QStringList artists;
    QString album;
    int durationMs = 0;
    QString url;
};

class SpotifyClient : public QObject {
    Q_OBJECT
  public:
    explicit SpotifyClient(UserSettingsPointer pConfig, QObject* pParent = nullptr);
    ~SpotifyClient() override;

    static QString redirectUri();

    QString clientId() const;
    void setClientId(const QString& clientId);
    QString youtubeApiKey() const;
    void setYoutubeApiKey(const QString& key);
    bool isConnected() const;

    void login();
    void logout();
    void fetchPlaylists();
    void fetchTracks(const QString& playlistId);
    bool hasPlaybackScope() const;
    // Toca a faixa no app do Spotify aberto (Spotify Connect, exige Premium).
    // Sem app aberto/sem permissão, emite playbackFallback com o link da faixa.
    void playTrack(const QString& trackId, const QString& webUrl);
    void pausePlayback();

  signals:
    void loginFinished(bool ok, const QString& message);
    void playlistsReady(const QList<SpotifyPlaylist>& playlists);
    void tracksReady(const QString& playlistId, const QList<SpotifyTrack>& tracks);
    void errorOccurred(const QString& message);
    void playbackMessage(const QString& message);
    void playbackFallback(const QString& webUrl, const QString& message);

  private slots:
    void slotNewConnection();

  private:
    using JsonCallback = std::function<void(const QJsonObject&)>;

    void exchangeCode(const QString& code);
    void requestToken(const QList<QPair<QString, QString>>& params,
            std::function<void(bool)> done);
    void withToken(std::function<void()> then);
    void getJson(const QString& pathOrUrl, JsonCallback onOk, int attempt = 0);
    using StatusCallback = std::function<void(int status, const QJsonObject& json)>;
    void sendApi(const QByteArray& verb,
            const QString& path,
            const QByteArray& body,
            StatusCallback done,
            int attempt = 0);
    void stopServer();

    void fetchPlaylistsPage(const QString& url, QList<SpotifyPlaylist> acc);
    void fetchTracksPage(const QString& playlistId,
            const QString& url,
            int position,
            QList<SpotifyTrack> acc);

    QString configValue(const QString& key) const;
    void setConfigValue(const QString& key, const QString& value);

    UserSettingsPointer m_pConfig;
    QNetworkAccessManager m_network;
    QPointer<QTcpServer> m_pServer;
    QString m_verifier;
    QString m_state;
};

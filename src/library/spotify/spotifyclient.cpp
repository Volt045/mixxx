#include "library/spotify/spotifyclient.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include "moc_spotifyclient.cpp"

namespace {

const QString kConfigGroup = QStringLiteral("[DJAppSpotify]");
const QString kApiBase = QStringLiteral("https://api.spotify.com/v1");
const QString kAuthUrl = QStringLiteral("https://accounts.spotify.com/authorize");
const QString kTokenUrl = QStringLiteral("https://accounts.spotify.com/api/token");
const QString kScopes = QStringLiteral(
        "playlist-read-private playlist-read-collaborative "
        "user-read-playback-state user-modify-playback-state");
constexpr quint16 kRedirectPort = 8888;
// Client ID do app "DJ App" no painel do Spotify (PKCE: não é segredo)
const QString kDefaultClientId = QStringLiteral("de721f644fc14acab6f21a22905a8b26");

QString base64Url(const QByteArray& data) {
    return QString::fromLatin1(data.toBase64(
            QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QByteArray randomBytes(int count) {
    QByteArray bytes(count, Qt::Uninitialized);
    for (int i = 0; i < count; ++i) {
        bytes[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
    }
    return bytes;
}

QString htmlPage(const QString& message) {
    return QStringLiteral(
            "<html><head><meta charset=\"utf-8\"></head>"
            "<body style=\"font-family:Segoe UI,sans-serif;background:#0e0f13;"
            "color:#e8e8ea;padding:48px\"><h2>%1</h2>"
            "<p>Pode fechar esta aba e voltar ao app.</p></body></html>")
            .arg(message);
}

} // namespace

SpotifyClient::SpotifyClient(UserSettingsPointer pConfig, QObject* pParent)
        : QObject(pParent),
          m_pConfig(pConfig) {
}

SpotifyClient::~SpotifyClient() {
    stopServer();
}

QString SpotifyClient::redirectUri() {
    return QStringLiteral("http://127.0.0.1:%1/callback").arg(kRedirectPort);
}

QString SpotifyClient::configValue(const QString& key) const {
    return m_pConfig->getValueString(ConfigKey(kConfigGroup, key));
}

void SpotifyClient::setConfigValue(const QString& key, const QString& value) {
    m_pConfig->setValue(ConfigKey(kConfigGroup, key), value);
}

QString SpotifyClient::clientId() const {
    const QString id = configValue(QStringLiteral("ClientId"));
    return id.isEmpty() ? kDefaultClientId : id;
}

void SpotifyClient::setClientId(const QString& clientId) {
    setConfigValue(QStringLiteral("ClientId"), clientId.trimmed());
}

QString SpotifyClient::youtubeApiKey() const {
    return configValue(QStringLiteral("YoutubeApiKey"));
}

void SpotifyClient::setYoutubeApiKey(const QString& key) {
    setConfigValue(QStringLiteral("YoutubeApiKey"), key.trimmed());
}

bool SpotifyClient::isConnected() const {
    return !configValue(QStringLiteral("RefreshToken")).isEmpty();
}

bool SpotifyClient::hasPlaybackScope() const {
    return configValue(QStringLiteral("Scope")).contains(QStringLiteral("user-modify-playback-state"));
}

void SpotifyClient::logout() {
    setConfigValue(QStringLiteral("Scope"), QString());
    setConfigValue(QStringLiteral("AccessToken"), QString());
    setConfigValue(QStringLiteral("RefreshToken"), QString());
    setConfigValue(QStringLiteral("ExpiresAt"), QString());
}

void SpotifyClient::stopServer() {
    if (m_pServer) {
        m_pServer->close();
        m_pServer->deleteLater();
        m_pServer = nullptr;
    }
}

// ---------- login (PKCE) ----------

void SpotifyClient::login() {
    if (clientId().isEmpty()) {
        emit loginFinished(false, tr("Informe o Client ID do Spotify primeiro."));
        return;
    }
    stopServer();
    m_pServer = new QTcpServer(this);
    if (!m_pServer->listen(QHostAddress::LocalHost, kRedirectPort)) {
        const QString msg = tr("A porta %1 está em uso por outro programa.").arg(kRedirectPort);
        stopServer();
        emit loginFinished(false, msg);
        return;
    }
    connect(m_pServer, &QTcpServer::newConnection, this, &SpotifyClient::slotNewConnection);

    m_verifier = base64Url(randomBytes(64));
    m_state = base64Url(randomBytes(16));
    const QString challenge = base64Url(
            QCryptographicHash::hash(m_verifier.toLatin1(), QCryptographicHash::Sha256));

    QUrlQuery query;
    query.addQueryItem(QStringLiteral("client_id"), clientId());
    query.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    query.addQueryItem(QStringLiteral("redirect_uri"), redirectUri());
    query.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    query.addQueryItem(QStringLiteral("code_challenge"), challenge);
    query.addQueryItem(QStringLiteral("scope"), kScopes);
    query.addQueryItem(QStringLiteral("state"), m_state);
    QUrl url(kAuthUrl);
    url.setQuery(query);
    QDesktopServices::openUrl(url);

    // desiste depois de 5 minutos sem resposta
    QPointer<QTcpServer> pServer = m_pServer;
    QTimer::singleShot(5 * 60 * 1000, this, [this, pServer]() {
        if (pServer && pServer == m_pServer) {
            stopServer();
            emit loginFinished(false, tr("Tempo esgotado esperando o login do Spotify."));
        }
    });
}

void SpotifyClient::slotNewConnection() {
    if (!m_pServer) {
        return;
    }
    QTcpSocket* pSocket = m_pServer->nextPendingConnection();
    if (!pSocket) {
        return;
    }
    connect(pSocket, &QTcpSocket::readyRead, this, [this, pSocket]() {
        const QByteArray request = pSocket->readAll();
        const QString firstLine = QString::fromUtf8(request.left(request.indexOf('\n'))).trimmed();
        // "GET /callback?code=...&state=... HTTP/1.1"
        const QStringList parts = firstLine.split(QChar(' '));
        const QUrl url(QStringLiteral("http://127.0.0.1") + (parts.size() > 1 ? parts.at(1) : QString()));
        if (url.path() != QStringLiteral("/callback")) {
            pSocket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            pSocket->disconnectFromHost();
            return;
        }
        const QUrlQuery query(url);
        const QString error = query.queryItemValue(QStringLiteral("error"));
        const QString code = query.queryItemValue(QStringLiteral("code"));
        const QString state = query.queryItemValue(QStringLiteral("state"));

        // Resposta de uma aba de login antiga (state diferente): avisa e continua
        // esperando a aba mais recente, sem desligar a escuta.
        if (state != m_state) {
            const QByteArray stale = htmlPage(tr("Esta aba é de um login antigo. "
                                                 "Use a aba de login mais recente."))
                                             .toUtf8();
            pSocket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                           "Connection: close\r\nContent-Length: " +
                    QByteArray::number(stale.size()) + "\r\n\r\n" + stale);
            pSocket->disconnectFromHost();
            return;
        }

        const QByteArray body = htmlPage(error.isEmpty() ? tr("Spotify conectado.")
                                                         : tr("Login cancelado."))
                                        .toUtf8();
        pSocket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                       "Connection: close\r\nContent-Length: " +
                QByteArray::number(body.size()) + "\r\n\r\n" + body);
        pSocket->disconnectFromHost();
        stopServer();

        if (!error.isEmpty()) {
            emit loginFinished(false, tr("Login recusado: %1").arg(error));
        } else if (code.isEmpty()) {
            emit loginFinished(false, tr("Retorno inválido do Spotify."));
        } else {
            exchangeCode(code);
        }
    });
    connect(pSocket, &QTcpSocket::disconnected, pSocket, &QObject::deleteLater);
}

void SpotifyClient::exchangeCode(const QString& code) {
    requestToken({{QStringLiteral("client_id"), clientId()},
                         {QStringLiteral("grant_type"), QStringLiteral("authorization_code")},
                         {QStringLiteral("code"), code},
                         {QStringLiteral("redirect_uri"), redirectUri()},
                         {QStringLiteral("code_verifier"), m_verifier}},
            [this](bool ok) {
                emit loginFinished(ok,
                        ok ? tr("Spotify conectado.")
                           : tr("Não foi possível obter o token do Spotify."));
            });
}

void SpotifyClient::requestToken(const QList<QPair<QString, QString>>& params,
        std::function<void(bool)> done) {
    QUrlQuery form;
    for (const auto& p : params) {
        form.addQueryItem(p.first, p.second);
    }
    QNetworkRequest request{QUrl(kTokenUrl)};
    request.setHeader(QNetworkRequest::ContentTypeHeader,
            QStringLiteral("application/x-www-form-urlencoded"));
    QNetworkReply* pReply = m_network.post(request,
            form.toString(QUrl::FullyEncoded).toUtf8());
    connect(pReply, &QNetworkReply::finished, this, [this, pReply, done]() {
        pReply->deleteLater();
        const QJsonObject json = QJsonDocument::fromJson(pReply->readAll()).object();
        const QString access = json.value(QStringLiteral("access_token")).toString();
        if (pReply->error() != QNetworkReply::NoError || access.isEmpty()) {
            const QString detail = json.value(QStringLiteral("error_description")).toString();
            if (!detail.isEmpty()) {
                emit errorOccurred(tr("Spotify: %1").arg(detail));
            }
            done(false);
            return;
        }
        setConfigValue(QStringLiteral("AccessToken"), access);
        const QString refresh = json.value(QStringLiteral("refresh_token")).toString();
        if (!refresh.isEmpty()) {
            setConfigValue(QStringLiteral("RefreshToken"), refresh);
        }
        const QString scope = json.value(QStringLiteral("scope")).toString();
        if (!scope.isEmpty()) {
            setConfigValue(QStringLiteral("Scope"), scope);
        }
        const qint64 expiresIn = json.value(QStringLiteral("expires_in")).toInt(3600);
        setConfigValue(QStringLiteral("ExpiresAt"),
                QString::number(QDateTime::currentSecsSinceEpoch() + expiresIn - 60));
        done(true);
    });
}

void SpotifyClient::withToken(std::function<void()> then) {
    if (!isConnected()) {
        emit errorOccurred(tr("Spotify não conectado. Clique em \"Conectar Spotify\"."));
        return;
    }
    const qint64 expiresAt = configValue(QStringLiteral("ExpiresAt")).toLongLong();
    if (!configValue(QStringLiteral("AccessToken")).isEmpty() &&
            QDateTime::currentSecsSinceEpoch() < expiresAt) {
        then();
        return;
    }
    requestToken({{QStringLiteral("client_id"), clientId()},
                         {QStringLiteral("grant_type"), QStringLiteral("refresh_token")},
                         {QStringLiteral("refresh_token"), configValue(QStringLiteral("RefreshToken"))}},
            [this, then](bool ok) {
                if (ok) {
                    then();
                } else {
                    emit errorOccurred(tr("A sessão do Spotify expirou. Conecte de novo."));
                }
            });
}

void SpotifyClient::getJson(const QString& pathOrUrl, JsonCallback onOk, int attempt) {
    withToken([this, pathOrUrl, onOk, attempt]() {
        const QUrl url(pathOrUrl.startsWith(QStringLiteral("http")) ? pathOrUrl : kApiBase + pathOrUrl);
        QNetworkRequest request(url);
        request.setRawHeader("Authorization",
                "Bearer " + configValue(QStringLiteral("AccessToken")).toUtf8());
        QNetworkReply* pReply = m_network.get(request);
        connect(pReply, &QNetworkReply::finished, this, [this, pReply, pathOrUrl, onOk, attempt]() {
            pReply->deleteLater();
            const int status = pReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QJsonObject json = QJsonDocument::fromJson(pReply->readAll()).object();
            if (status == 429 && attempt < 5) {
                const int wait = pReply->rawHeader("Retry-After").toInt() + 1;
                QTimer::singleShot(wait * 1000, this, [this, pathOrUrl, onOk, attempt]() {
                    getJson(pathOrUrl, onOk, attempt + 1);
                });
                return;
            }
            if (status == 401 && attempt == 0) {
                setConfigValue(QStringLiteral("ExpiresAt"), QStringLiteral("0"));
                getJson(pathOrUrl, onOk, 1);
                return;
            }
            if (status < 200 || status >= 300) {
                QString msg = json.value(QStringLiteral("error")).toObject()
                                      .value(QStringLiteral("message"))
                                      .toString();
                if (msg.isEmpty()) {
                    msg = pReply->errorString();
                }
                if (status == 403) {
                    emit errorOccurred(tr("O Spotify recusou o acesso (403). Playlists editoriais "
                                          "do Spotify não são liberadas para apps em modo de "
                                          "desenvolvimento; use playlists suas. Detalhe: %1")
                                    .arg(msg));
                } else {
                    emit errorOccurred(tr("Spotify: %1").arg(msg));
                }
                return;
            }
            onOk(json);
        });
    });
}

// ---------- playlists ----------

void SpotifyClient::fetchPlaylists() {
    fetchPlaylistsPage(QStringLiteral("/me/playlists?limit=50"), {});
}

void SpotifyClient::fetchPlaylistsPage(const QString& url, QList<SpotifyPlaylist> acc) {
    getJson(url, [this, acc](const QJsonObject& json) mutable {
        const QJsonArray items = json.value(QStringLiteral("items")).toArray();
        for (const QJsonValue& value : items) {
            const QJsonObject p = value.toObject();
            if (p.isEmpty()) {
                continue;
            }
            SpotifyPlaylist playlist;
            playlist.id = p.value(QStringLiteral("id")).toString();
            playlist.name = p.value(QStringLiteral("name")).toString();
            const QJsonObject owner = p.value(QStringLiteral("owner")).toObject();
            playlist.owner = owner.value(QStringLiteral("display_name")).toString();
            // o campo mudou de "tracks" para "items" em 2026; aceita os dois
            QJsonObject counter = p.value(QStringLiteral("items")).toObject();
            if (counter.isEmpty()) {
                counter = p.value(QStringLiteral("tracks")).toObject();
            }
            playlist.count = counter.value(QStringLiteral("total")).toInt(-1);
            acc.append(playlist);
        }
        const QString next = json.value(QStringLiteral("next")).toString();
        if (!next.isEmpty()) {
            fetchPlaylistsPage(next, acc);
        } else {
            emit playlistsReady(acc);
        }
    });
}

// ---------- faixas ----------

void SpotifyClient::fetchTracks(const QString& playlistId) {
    fetchTracksPage(playlistId,
            QStringLiteral("/playlists/%1/items?limit=50")
                    .arg(QString::fromLatin1(QUrl::toPercentEncoding(playlistId))),
            0,
            {});
}

void SpotifyClient::fetchTracksPage(const QString& playlistId,
        const QString& url,
        int position,
        QList<SpotifyTrack> acc) {
    getJson(url, [this, playlistId, position, acc](const QJsonObject& json) mutable {
        const QJsonArray items = json.value(QStringLiteral("items")).toArray();
        for (const QJsonValue& value : items) {
            ++position;
            const QJsonObject entry = value.toObject();
            QJsonObject t = entry.value(QStringLiteral("item")).toObject();
            if (t.isEmpty()) {
                t = entry.value(QStringLiteral("track")).toObject();
            }
            const QString type = t.value(QStringLiteral("type")).toString();
            if (t.isEmpty() || (!type.isEmpty() && type != QStringLiteral("track"))) {
                continue;
            }
            SpotifyTrack track;
            track.id = t.value(QStringLiteral("id")).toString();
            track.name = t.value(QStringLiteral("name")).toString();
            track.uid = QStringLiteral("%1:%2").arg(position).arg(track.id.isEmpty() ? track.name : track.id);
            for (const QJsonValue& a : t.value(QStringLiteral("artists")).toArray()) {
                track.artists.append(a.toObject().value(QStringLiteral("name")).toString());
            }
            track.album = t.value(QStringLiteral("album")).toObject()
                                  .value(QStringLiteral("name"))
                                  .toString();
            track.durationMs = t.value(QStringLiteral("duration_ms")).toInt();
            track.url = t.value(QStringLiteral("external_urls")).toObject()
                                .value(QStringLiteral("spotify"))
                                .toString();
            acc.append(track);
        }
        const QString next = json.value(QStringLiteral("next")).toString();
        if (!next.isEmpty()) {
            fetchTracksPage(playlistId, next, position, acc);
        } else {
            emit tracksReady(playlistId, acc);
        }
    });
}

// ---------- player (Spotify Connect) ----------

void SpotifyClient::sendApi(const QByteArray& verb,
        const QString& path,
        const QByteArray& body,
        StatusCallback done,
        int attempt) {
    withToken([this, verb, path, body, done, attempt]() {
        QNetworkRequest request(QUrl(kApiBase + path));
        request.setRawHeader("Authorization",
                "Bearer " + configValue(QStringLiteral("AccessToken")).toUtf8());
        if (!body.isEmpty()) {
            request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        }
        QNetworkReply* pReply = m_network.sendCustomRequest(request, verb, body);
        connect(pReply, &QNetworkReply::finished, this, [this, pReply, verb, path, body, done, attempt]() {
            pReply->deleteLater();
            const int status = pReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QJsonObject json = QJsonDocument::fromJson(pReply->readAll()).object();
            if (status == 401 && attempt == 0) {
                setConfigValue(QStringLiteral("ExpiresAt"), QStringLiteral("0"));
                sendApi(verb, path, body, done, 1);
                return;
            }
            done(status, json);
        });
    });
}

namespace {
QString apiErrorMessage(const QJsonObject& json, int status) {
    QString msg = json.value(QStringLiteral("error")).toObject()
                          .value(QStringLiteral("message"))
                          .toString();
    if (msg.isEmpty()) {
        msg = QStringLiteral("HTTP %1").arg(status);
    }
    return msg;
}
} // namespace

void SpotifyClient::playTrack(const QString& trackId, const QString& webUrl) {
    if (trackId.isEmpty()) {
        emit playbackFallback(webUrl, tr("Esta faixa não tem ID no Spotify."));
        return;
    }
    if (!hasPlaybackScope()) {
        emit playbackFallback(webUrl,
                tr("Para tocar pelo app do Spotify, clique em \"Reconectar Spotify\" "
                   "e aceite a nova permissão (controle do player). Abrindo no player do DJ App."));
        return;
    }
    sendApi("GET", QStringLiteral("/me/player/devices"), {},
            [this, trackId, webUrl](int status, const QJsonObject& json) {
                if (status < 200 || status >= 300) {
                    emit playbackFallback(webUrl,
                            tr("Spotify: %1. Abrindo no player do DJ App.")
                                    .arg(apiErrorMessage(json, status)));
                    return;
                }
                QJsonObject chosen;
                const QJsonArray devices = json.value(QStringLiteral("devices")).toArray();
                for (const QJsonValue& v : devices) {
                    const QJsonObject d = v.toObject();
                    if (d.value(QStringLiteral("is_restricted")).toBool()) {
                        continue;
                    }
                    if (d.value(QStringLiteral("is_active")).toBool()) {
                        chosen = d;
                        break;
                    }
                    if (chosen.isEmpty() ||
                            (d.value(QStringLiteral("type")).toString() == QStringLiteral("Computer") &&
                                    chosen.value(QStringLiteral("type")).toString() !=
                                            QStringLiteral("Computer"))) {
                        chosen = d;
                    }
                }
                if (chosen.isEmpty()) {
                    emit playbackFallback(webUrl,
                            tr("Nenhum app do Spotify aberto foi encontrado. "
                               "Abrindo no player do DJ App."));
                    return;
                }
                const QString deviceId = chosen.value(QStringLiteral("id")).toString();
                const QString deviceName = chosen.value(QStringLiteral("name")).toString();
                QJsonObject body;
                body.insert(QStringLiteral("uris"),
                        QJsonArray{QString(QStringLiteral("spotify:track:") + trackId)});
                sendApi("PUT",
                        QStringLiteral("/me/player/play?device_id=") +
                                QString::fromLatin1(QUrl::toPercentEncoding(deviceId)),
                        QJsonDocument(body).toJson(QJsonDocument::Compact),
                        [this, webUrl, deviceName](int status, const QJsonObject& json) {
                            if (status >= 200 && status < 300) {
                                emit playbackMessage(tr("Tocando no Spotify (%1).").arg(deviceName));
                            } else if (status == 403) {
                                emit playbackFallback(webUrl,
                                        tr("O Spotify só deixa controlar o player com conta "
                                           "Premium (%1). Abrindo no player do DJ App.")
                                                .arg(apiErrorMessage(json, status)));
                            } else {
                                emit playbackFallback(webUrl,
                                        tr("Spotify: %1. Abrindo no player do DJ App.")
                                                .arg(apiErrorMessage(json, status)));
                            }
                        });
            });
}

void SpotifyClient::pausePlayback() {
    if (!hasPlaybackScope()) {
        emit playbackMessage(tr("Clique em \"Reconectar Spotify\" para liberar o controle do player."));
        return;
    }
    sendApi("PUT", QStringLiteral("/me/player/pause"), {}, [this](int status, const QJsonObject& json) {
        if (status >= 200 && status < 300) {
            emit playbackMessage(tr("Spotify pausado."));
        } else {
            emit playbackMessage(tr("Spotify: %1").arg(apiErrorMessage(json, status)));
        }
    });
}

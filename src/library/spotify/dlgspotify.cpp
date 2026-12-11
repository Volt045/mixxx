#include "library/spotify/dlgspotify.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QNetworkReply>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTextStream>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

#include "library/dao/playlistdao.h"
#include "library/library.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "moc_dlgspotify.cpp"
#include "widget/wlibrary.h"

namespace {

enum Column {
    kColTitle = 0,
    kColArtist,
    kColAlbum,
    kColDuration,
    kColStatus,
    kColActions,
    kColCount
};

QString statusLabel(SpotifyMatcher::Status status) {
    switch (status) {
    case SpotifyMatcher::Status::Ok:
        return QObject::tr("Tenho");
    case SpotifyMatcher::Status::Partial:
        return QObject::tr("Parecida");
    case SpotifyMatcher::Status::Missing:
    default:
        return QObject::tr("Faltando");
    }
}

QColor statusColor(SpotifyMatcher::Status status) {
    switch (status) {
    case SpotifyMatcher::Status::Ok:
        return QColor(0x2e, 0xcc, 0x8f);
    case SpotifyMatcher::Status::Partial:
        return QColor(0xf5, 0xb9, 0x42);
    case SpotifyMatcher::Status::Missing:
    default:
        return QColor(0xff, 0x5d, 0x5d);
    }
}

QString formatDuration(int ms) {
    const int s = (ms + 500) / 1000;
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

QPushButton* smallButton(const QString& text, QWidget* pParent) {
    auto* pButton = new QPushButton(text, pParent);
    pButton->setFocusPolicy(Qt::NoFocus);
    pButton->setCursor(Qt::PointingHandCursor);
    return pButton;
}

} // namespace

DlgSpotify::DlgSpotify(WLibrary* pParent,
        UserSettingsPointer pConfig,
        Library* pLibrary,
        SpotifyClient* pClient)
        : QWidget(pParent),
          m_pConfig(pConfig),
          m_pLibrary(pLibrary),
          m_pClient(pClient) {
    // Tema escuro próprio: a tela não recebe os estilos de tabela da skin,
    // e sem isso o texto fica preto no fundo preto e a tabela fica branca.
    setObjectName(QStringLiteral("DlgSpotify"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral(
            "#DlgSpotify { background-color: #0f0f12; }"
            "#DlgSpotify QLabel { color: #d8d4e0; background: transparent; }"
            "#DlgSpotify QLabel#SpotifyTitle { color: #c890ff; }"
            "#DlgSpotify QLabel#SpotifyStatus { color: #f0c060; }"
            "#DlgSpotify QPushButton { color: #e8e4f0; background-color: #23202b;"
            "  border: 1px solid #4a3a66; border-radius: 3px; padding: 3px 9px; }"
            "#DlgSpotify QPushButton:hover { background-color: #33284a; border-color: #8a5cd6; }"
            "#DlgSpotify QPushButton:disabled { color: #6a6675; border-color: #2e2a36; }"
            "#DlgSpotify QComboBox { color: #e8e4f0; background-color: #23202b;"
            "  border: 1px solid #4a3a66; border-radius: 3px; padding: 2px 6px; }"
            "#DlgSpotify QComboBox QAbstractItemView { color: #e8e4f0; background-color: #1a1820;"
            "  selection-background-color: #5a3a8a; }"
            "#DlgSpotify QTableWidget { color: #d8d4e0; background-color: #141318;"
            "  alternate-background-color: #1a1820; gridline-color: #24212b;"
            "  selection-background-color: #3a2a55; selection-color: #ffffff; border: none; }"
            "#DlgSpotify QHeaderView::section { color: #a9a4b5; background-color: #1d1b23;"
            "  border: none; border-right: 1px solid #2b2833; padding: 4px; }"
            "#DlgSpotify QTableWidget QWidget { background: transparent; }"
            "QDialog { background-color: #17151c; color: #e8e4f0; }"
            "QDialog QLabel { color: #e8e4f0; }"
            "QDialog QLineEdit { color: #ffffff; background-color: #23202b;"
            "  border: 1px solid #4a3a66; padding: 4px; min-width: 320px; }"
            "QDialog QListWidget { color: #e8e4f0; background-color: #141318; }"
            "QDialog QPushButton { color: #e8e4f0; background-color: #23202b;"
            "  border: 1px solid #4a3a66; padding: 4px 12px; }"));

    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(6, 6, 6, 6);

    auto* pHeader = new QHBoxLayout();
    m_pTitle = new QLabel(tr("Spotify — curadoria"), this);
    m_pTitle->setObjectName(QStringLiteral("SpotifyTitle"));
    QFont titleFont = m_pTitle->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.2);
    m_pTitle->setFont(titleFont);
    m_pCounters = new QLabel(this);
    pHeader->addWidget(m_pTitle);
    pHeader->addSpacing(12);
    pHeader->addWidget(m_pCounters);
    pHeader->addStretch(1);

    m_pFilter = new QComboBox(this);
    m_pFilter->addItem(tr("Todas"));
    m_pFilter->addItem(tr("Faltando"));
    m_pFilter->addItem(tr("Parecidas"));
    m_pFilter->addItem(tr("Tenho"));
    connect(m_pFilter,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this,
            &DlgSpotify::slotFilterChanged);

    m_pCreatePlaylist = new QPushButton(tr("Criar playlist no Mixxx"), this);
    m_pCreatePlaylist->setToolTip(tr("Cria uma playlist do Mixxx com as músicas desta lista que você já tem"));
    connect(m_pCreatePlaylist, &QPushButton::clicked, this, &DlgSpotify::slotCreateMixxxPlaylist);

    m_pExport = new QPushButton(tr("Exportar faltantes"), this);
    connect(m_pExport, &QPushButton::clicked, this, &DlgSpotify::slotExportCsv);

    m_pConnect = new QPushButton(tr("Conectar Spotify"), this);
    connect(m_pConnect, &QPushButton::clicked, this, &DlgSpotify::connectRequested);

    auto* pReload = new QPushButton(tr("Atualizar playlists"), this);
    connect(pReload, &QPushButton::clicked, this, &DlgSpotify::reloadPlaylistsRequested);

    auto* pPause = new QPushButton(tr("Pausar Spotify"), this);
    pPause->setToolTip(tr("Pausa o app do Spotify que está tocando"));
    connect(pPause, &QPushButton::clicked, this, [this]() { m_pClient->pausePlayback(); });

    auto* pConfigure = new QPushButton(tr("Configurar"), this);
    connect(pConfigure, &QPushButton::clicked, this, &DlgSpotify::slotConfigure);

    pHeader->addWidget(m_pFilter);
    pHeader->addWidget(m_pCreatePlaylist);
    pHeader->addWidget(m_pExport);
    pHeader->addWidget(pPause);
    pHeader->addWidget(pReload);
    pHeader->addWidget(m_pConnect);
    pHeader->addWidget(pConfigure);
    pLayout->addLayout(pHeader);

    m_pStatus = new QLabel(this);
    m_pStatus->setObjectName(QStringLiteral("SpotifyStatus"));
    m_pStatus->setWordWrap(true);
    pLayout->addWidget(m_pStatus);

    m_pTable = new QTableWidget(0, kColCount, this);
    m_pTable->setHorizontalHeaderLabels({tr("Música"),
            tr("Artista"),
            tr("Álbum"),
            tr("Tempo"),
            tr("Status"),
            tr("Ações")});
    m_pTable->verticalHeader()->setVisible(false);
    m_pTable->setAlternatingRowColors(true);
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColTitle, QHeaderView::Stretch);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColArtist, QHeaderView::Stretch);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColAlbum, QHeaderView::Interactive);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColActions, QHeaderView::ResizeToContents);
    m_pTable->setColumnWidth(kColAlbum, 180);
    m_pTable->setColumnWidth(kColDuration, 60);
    m_pTable->setColumnWidth(kColStatus, 90);
    connect(m_pTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        const auto* pItem = m_pTable->item(row, kColTitle);
        if (!pItem) {
            return;
        }
        const int index = pItem->data(Qt::UserRole).toInt();
        if (index >= 0 && index < m_rows.size() && m_rows.at(index).result.trackId.isValid()) {
            loadToDeck(m_rows.at(index).result.trackId, 1);
        }
    });
    pLayout->addWidget(m_pTable, 1);

    connect(m_pClient, &SpotifyClient::playbackMessage, this, &DlgSpotify::showMessage);
    connect(m_pClient,
            &SpotifyClient::playbackFallback,
            this,
            [this](const QString& webUrl, const QString& message) {
                showMessage(message);
                if (!webUrl.isEmpty()) {
                    openPlayerWindow(QUrl(webUrl));
                }
            });

    updateHeader();
    showMessage(tr("Escolha uma playlist do Spotify na barra lateral (clique na setinha ao lado "
                   "de \"Spotify\"). Músicas que você já tem vão direto para os decks; "
                   "\"▶ Spotify\" e \"▶ YouTube\" tocam a música no player, fora dos decks."));
}

void DlgSpotify::updateHeader() {
    const bool connected = m_pClient->isConnected();
    m_pConnect->setText(connected ? tr("Reconectar Spotify") : tr("Conectar Spotify"));
    m_pCreatePlaylist->setEnabled(!m_rows.isEmpty());
    m_pExport->setEnabled(!m_rows.isEmpty());
}

void DlgSpotify::onShow() {
    updateHeader();
}

bool DlgSpotify::hasFocus() const {
    return m_pTable->hasFocus();
}

void DlgSpotify::setFocus() {
    m_pTable->setFocus();
}

void DlgSpotify::onSearch(const QString& text) {
    m_search = SpotifyMatcher::normalize(text);
    render();
}

void DlgSpotify::showMessage(const QString& message) {
    m_pStatus->setText(message);
    m_pStatus->setVisible(!message.isEmpty());
}

void DlgSpotify::showLoading(const QString& playlistName) {
    m_playlistName = playlistName;
    m_pTitle->setText(playlistName);
    m_rows.clear();
    m_pTable->setRowCount(0);
    m_pCounters->clear();
    showMessage(tr("Carregando músicas do Spotify..."));
    updateHeader();
}

QList<SpotifyLibraryEntry> DlgSpotify::loadLibraryEntries() const {
    QList<SpotifyLibraryEntry> entries;
    QSqlQuery query(m_pLibrary->trackCollectionManager()->internalCollection()->database());
    query.prepare(QStringLiteral(
            "SELECT library.id, library.artist, library.title, track_locations.filename "
            "FROM library INNER JOIN track_locations ON library.location = track_locations.id "
            "WHERE library.mixxx_deleted = 0 AND track_locations.fs_deleted = 0"));
    if (!query.exec()) {
        return entries;
    }
    while (query.next()) {
        SpotifyLibraryEntry e;
        e.id = TrackId(query.value(0));
        e.artist = query.value(1).toString();
        e.title = query.value(2).toString();
        QString fileName = query.value(3).toString();
        const int dot = fileName.lastIndexOf(QChar('.'));
        if (dot > 0) {
            fileName = fileName.left(dot);
        }
        e.fileName = fileName;
        entries.append(e);
    }
    return entries;
}

void DlgSpotify::showTracks(const QString& playlistName, const QList<SpotifyTrack>& tracks) {
    m_playlistName = playlistName;
    m_pTitle->setText(playlistName);
    m_rows.clear();
    for (const SpotifyTrack& t : tracks) {
        m_rows.append(Row{t, {}});
    }
    rematch();
    showMessage(QString());
}

void DlgSpotify::rematch() {
    const SpotifyMatcher matcher(loadLibraryEntries());
    for (Row& row : m_rows) {
        row.result = matcher.match(row.track.name, row.track.artists);
    }
    render();
}

void DlgSpotify::slotFilterChanged() {
    render();
}

void DlgSpotify::render() {
    int ok = 0;
    int partial = 0;
    int missing = 0;
    for (const Row& r : std::as_const(m_rows)) {
        switch (r.result.status) {
        case SpotifyMatcher::Status::Ok:
            ++ok;
            break;
        case SpotifyMatcher::Status::Partial:
            ++partial;
            break;
        case SpotifyMatcher::Status::Missing:
            ++missing;
            break;
        }
    }
    m_pCounters->setText(m_rows.isEmpty()
                    ? QString()
                    : tr("%1 tenho · %2 parecidas · %3 faltando").arg(ok).arg(partial).arg(missing));

    const int filter = m_pFilter->currentIndex();
    m_pTable->setUpdatesEnabled(false);
    m_pTable->setRowCount(0);
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row& r = m_rows.at(i);
        const auto status = r.result.status;
        if ((filter == 1 && status != SpotifyMatcher::Status::Missing) ||
                (filter == 2 && status != SpotifyMatcher::Status::Partial) ||
                (filter == 3 && status != SpotifyMatcher::Status::Ok)) {
            continue;
        }
        const QString artists = r.track.artists.join(QStringLiteral(", "));
        if (!m_search.isEmpty() &&
                !SpotifyMatcher::normalize(artists + QChar(' ') + r.track.name)
                         .contains(m_search)) {
            continue;
        }
        const int row = m_pTable->rowCount();
        m_pTable->insertRow(row);

        auto* pTitle = new QTableWidgetItem(r.track.name);
        pTitle->setData(Qt::UserRole, i);
        m_pTable->setItem(row, kColTitle, pTitle);
        m_pTable->setItem(row, kColArtist, new QTableWidgetItem(artists));
        m_pTable->setItem(row, kColAlbum, new QTableWidgetItem(r.track.album));
        m_pTable->setItem(row, kColDuration, new QTableWidgetItem(formatDuration(r.track.durationMs)));
        auto* pStatus = new QTableWidgetItem(statusLabel(status));
        pStatus->setForeground(statusColor(status));
        m_pTable->setItem(row, kColStatus, pStatus);

        auto* pActions = new QWidget(m_pTable);
        auto* pActionsLayout = new QHBoxLayout(pActions);
        pActionsLayout->setContentsMargins(2, 0, 2, 0);
        pActionsLayout->setSpacing(4);
        const SpotifyTrack track = r.track;
        if (r.result.trackId.isValid()) {
            const TrackId id = r.result.trackId;
            auto* pDeck1 = smallButton(tr("Deck 1"), pActions);
            auto* pDeck2 = smallButton(tr("Deck 2"), pActions);
            connect(pDeck1, &QPushButton::clicked, this, [this, id]() { loadToDeck(id, 1); });
            connect(pDeck2, &QPushButton::clicked, this, [this, id]() { loadToDeck(id, 2); });
            pActionsLayout->addWidget(pDeck1);
            pActionsLayout->addWidget(pDeck2);
        }
        if (!track.id.isEmpty()) {
            auto* pSpotify = smallButton(tr("▶ Spotify"), pActions);
            pSpotify->setToolTip(tr("Toca no app do Spotify (fora dos decks)"));
            connect(pSpotify, &QPushButton::clicked, this, [this, track]() { playOnSpotify(track); });
            pActionsLayout->addWidget(pSpotify);
        }
        auto* pYoutube = smallButton(tr("▶ YouTube"), pActions);
        pYoutube->setToolTip(tr("Toca o vídeo no player do DJ App (fora dos decks)"));
        connect(pYoutube, &QPushButton::clicked, this, [this, track]() { previewYoutube(track); });
        pActionsLayout->addWidget(pYoutube);
        if (status != SpotifyMatcher::Status::Ok) {
            const QList<QPair<QString, QString>> stores = {
                    {tr("Beatport"), QStringLiteral("https://www.beatport.com/search?q=")},
                    {tr("Bandcamp"), QStringLiteral("https://bandcamp.com/search?q=")},
                    {tr("Apple"), QStringLiteral("https://music.apple.com/br/search?term=")},
            };
            for (const auto& store : stores) {
                auto* pStore = smallButton(store.first, pActions);
                const QString prefix = store.second;
                connect(pStore, &QPushButton::clicked, this, [this, prefix, track]() {
                    openStore(prefix, track);
                });
                pActionsLayout->addWidget(pStore);
            }
        }
        pActionsLayout->addStretch(1);
        m_pTable->setCellWidget(row, kColActions, pActions);
    }
    m_pTable->setUpdatesEnabled(true);
    updateHeader();
}

QString DlgSpotify::searchQuery(const SpotifyTrack& track) {
    return track.artists.join(QChar(' ')) + QChar(' ') + track.name;
}

void DlgSpotify::openStore(const QString& urlPrefix, const SpotifyTrack& track) {
    QDesktopServices::openUrl(QUrl(urlPrefix + QString::fromLatin1(QUrl::toPercentEncoding(searchQuery(track)))));
}

void DlgSpotify::loadToDeck(TrackId id, int deck) {
    TrackPointer pTrack = m_pLibrary->trackCollectionManager()->getTrackById(id);
    if (!pTrack) {
        showMessage(tr("Não foi possível carregar a música (ela saiu da biblioteca?)."));
        return;
    }
    emit loadTrackToPlayer(pTrack, QStringLiteral("[Channel%1]").arg(deck));
}

void DlgSpotify::openPlayerWindow(const QUrl& url) {
#ifdef Q_OS_WIN
    const QStringList candidates = {
            qEnvironmentVariable("ProgramFiles(x86)") +
                    QStringLiteral("/Microsoft/Edge/Application/msedge.exe"),
            qEnvironmentVariable("ProgramFiles") +
                    QStringLiteral("/Microsoft/Edge/Application/msedge.exe"),
            qEnvironmentVariable("LOCALAPPDATA") +
                    QStringLiteral("/Microsoft/Edge/Application/msedge.exe"),
    };
    const QString profile = QDir(m_pConfig->getSettingsPath())
                                    .filePath(QStringLiteral("djapp-player"));
    for (const QString& exe : candidates) {
        if (!QFileInfo::exists(exe)) {
            continue;
        }
        const QStringList args = {
                QStringLiteral("--app=") + url.toString(QUrl::FullyEncoded),
                QStringLiteral("--window-size=640,420"),
                QStringLiteral("--user-data-dir=") + QDir::toNativeSeparators(profile),
                QStringLiteral("--no-first-run"),
                QStringLiteral("--autoplay-policy=no-user-gesture-required"),
        };
        if (QProcess::startDetached(exe, args)) {
            return;
        }
    }
#endif
    QDesktopServices::openUrl(url);
}

void DlgSpotify::playOnSpotify(const SpotifyTrack& track) {
    showMessage(tr("Mandando \"%1\" para o Spotify...").arg(track.name));
    m_pClient->playTrack(track.id, track.url);
}

// YouTube: toca o vídeo oficial no player do DJ App (página do YouTube, nada é baixado).
void DlgSpotify::previewYoutube(const SpotifyTrack& track) {
    const QString query = searchQuery(track);
    const QUrl searchUrl(QStringLiteral("https://www.youtube.com/results?search_query=") +
            QString::fromLatin1(QUrl::toPercentEncoding(query)));
    const QString key = m_pClient->youtubeApiKey();
    if (key.isEmpty()) {
        openPlayerWindow(searchUrl);
        return;
    }
    QUrlQuery params;
    params.addQueryItem(QStringLiteral("part"), QStringLiteral("snippet"));
    params.addQueryItem(QStringLiteral("type"), QStringLiteral("video"));
    params.addQueryItem(QStringLiteral("maxResults"), QStringLiteral("3"));
    params.addQueryItem(QStringLiteral("videoCategoryId"), QStringLiteral("10"));
    params.addQueryItem(QStringLiteral("q"), query);
    params.addQueryItem(QStringLiteral("key"), key);
    QUrl url(QStringLiteral("https://www.googleapis.com/youtube/v3/search"));
    url.setQuery(params);
    QNetworkReply* pReply = m_network.get(QNetworkRequest(url));
    const QString title = track.artists.join(QStringLiteral(", ")) + QStringLiteral(" — ") + track.name;
    connect(pReply, &QNetworkReply::finished, this, [this, pReply, searchUrl, title]() {
        pReply->deleteLater();
        const QJsonObject json = QJsonDocument::fromJson(pReply->readAll()).object();
        if (pReply->error() != QNetworkReply::NoError) {
            const QString msg = json.value(QStringLiteral("error")).toObject()
                                        .value(QStringLiteral("message"))
                                        .toString();
            showMessage(tr("YouTube: %1").arg(msg.isEmpty() ? pReply->errorString() : msg));
            openPlayerWindow(searchUrl);
            return;
        }
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Prévia: %1").arg(title));
        dialog.resize(560, 260);
        auto* pLayout = new QVBoxLayout(&dialog);
        pLayout->addWidget(new QLabel(tr("Clique em um vídeo para tocar no player do DJ App:"), &dialog));
        auto* pList = new QListWidget(&dialog);
        for (const QJsonValue& v : json.value(QStringLiteral("items")).toArray()) {
            const QJsonObject item = v.toObject();
            const QString videoId = item.value(QStringLiteral("id")).toObject()
                                            .value(QStringLiteral("videoId"))
                                            .toString();
            const QJsonObject snippet = item.value(QStringLiteral("snippet")).toObject();
            // a API devolve títulos com entidades HTML (&amp;, &#39;)
            QString videoTitle = snippet.value(QStringLiteral("title")).toString();
            videoTitle.replace(QStringLiteral("&amp;"), QStringLiteral("&"))
                    .replace(QStringLiteral("&quot;"), QStringLiteral("\""))
                    .replace(QStringLiteral("&#39;"), QStringLiteral("'"));
            const QString channel = snippet.value(QStringLiteral("channelTitle")).toString();
            auto* pItem = new QListWidgetItem(videoTitle + QStringLiteral("\n") + channel, pList);
            pItem->setData(Qt::UserRole, QString(QStringLiteral("https://www.youtube.com/watch?v=") + videoId));
        }
        if (pList->count() == 0) {
            new QListWidgetItem(tr("Nenhum vídeo encontrado."), pList);
        }
        connect(pList, &QListWidget::itemClicked, &dialog, [this, &dialog](QListWidgetItem* pItem) {
            const QString url = pItem->data(Qt::UserRole).toString();
            if (!url.isEmpty()) {
                openPlayerWindow(QUrl(url));
                dialog.accept();
            }
        });
        pLayout->addWidget(pList);
        auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
        auto* pSearch = pButtons->addButton(tr("Abrir busca no YouTube"), QDialogButtonBox::ActionRole);
        connect(pSearch, &QPushButton::clicked, &dialog, [this, searchUrl]() { openPlayerWindow(searchUrl); });
        connect(pButtons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        pLayout->addWidget(pButtons);
        dialog.exec();
    });
}

void DlgSpotify::slotConfigure() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Configurar curadoria Spotify"));
    auto* pForm = new QFormLayout(&dialog);
    auto* pClientId = new QLineEdit(m_pClient->clientId(), &dialog);
    auto* pYtKey = new QLineEdit(m_pClient->youtubeApiKey(), &dialog);
    pYtKey->setPlaceholderText(tr("Opcional: sem chave, a prévia abre a busca no navegador"));
    auto* pRedirect = new QLineEdit(SpotifyClient::redirectUri(), &dialog);
    pRedirect->setReadOnly(true);
    pForm->addRow(tr("Spotify Client ID"), pClientId);
    pForm->addRow(tr("Redirect URI (cadastrar no Spotify)"), pRedirect);
    pForm->addRow(tr("Chave da YouTube Data API"), pYtKey);
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(pButtons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    pForm->addRow(pButtons);
    if (dialog.exec() == QDialog::Accepted) {
        m_pClient->setClientId(pClientId->text());
        m_pClient->setYoutubeApiKey(pYtKey->text());
        showMessage(tr("Configuração salva."));
    }
}

void DlgSpotify::slotCreateMixxxPlaylist() {
    QList<TrackId> ids;
    for (const Row& r : std::as_const(m_rows)) {
        if (r.result.status == SpotifyMatcher::Status::Ok && r.result.trackId.isValid()) {
            ids.append(r.result.trackId);
        }
    }
    if (ids.isEmpty()) {
        showMessage(tr("Nenhuma música desta playlist está na biblioteca ainda."));
        return;
    }
    PlaylistDAO& dao = m_pLibrary->trackCollectionManager()->internalCollection()->getPlaylistDAO();
    QString name = QStringLiteral("Spotify - %1").arg(m_playlistName);
    const int playlistId = dao.createUniquePlaylist(&name);
    if (playlistId < 0 || !dao.appendTracksToPlaylist(ids, playlistId)) {
        showMessage(tr("Não foi possível criar a playlist."));
        return;
    }
    showMessage(tr("Playlist \"%1\" criada com %2 músicas. Ela está em Playlists.").arg(name).arg(ids.size()));
}

void DlgSpotify::slotExportCsv() {
    const QString suggested = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) +
            QStringLiteral("/faltantes - %1.csv").arg(m_playlistName);
    const QString file = QFileDialog::getSaveFileName(this, tr("Exportar faltantes"), suggested, tr("CSV (*.csv)"));
    if (file.isEmpty()) {
        return;
    }
    QFile out(file);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        showMessage(tr("Não foi possível salvar o arquivo."));
        return;
    }
    QTextStream stream(&out);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    stream.setEncoding(QStringConverter::Utf8);
#else
    stream.setCodec("UTF-8");
#endif
    stream.setGenerateByteOrderMark(true);
    auto esc = [](const QString& v) {
        QString s = v;
        s.replace(QChar('"'), QStringLiteral("\"\""));
        return QStringLiteral("\"%1\"").arg(s);
    };
    stream << "Artista;Música;Álbum;Status;Spotify\r\n";
    int count = 0;
    for (const Row& r : std::as_const(m_rows)) {
        if (r.result.status == SpotifyMatcher::Status::Ok) {
            continue;
        }
        stream << esc(r.track.artists.join(QStringLiteral(", "))) << ';' << esc(r.track.name) << ';'
               << esc(r.track.album) << ';' << esc(statusLabel(r.result.status)) << ';'
               << esc(r.track.url) << "\r\n";
        ++count;
    }
    showMessage(tr("%1 músicas exportadas para %2").arg(count).arg(file));
}

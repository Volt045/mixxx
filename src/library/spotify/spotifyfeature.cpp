#include "library/spotify/spotifyfeature.h"

#include "controllers/keyboard/keyboardeventfilter.h"
#include "library/library.h"
#include "library/spotify/dlgspotify.h"
#include "library/treeitem.h"
#include "moc_spotifyfeature.cpp"
#include "widget/wlibrary.h"

namespace {

const QString kViewName = QStringLiteral("DJAPP_SPOTIFY");

} // namespace

SpotifyFeature::SpotifyFeature(Library* pLibrary, UserSettingsPointer pConfig)
        : LibraryFeature(pLibrary, pConfig, QStringLiteral("playlist")),
          m_pClient(new SpotifyClient(pConfig, this)),
          m_pSidebarModel(make_parented<TreeItemModel>(this)),
          m_playlistsLoaded(false) {
    m_pSidebarModel->setRootItem(TreeItem::newRoot(this));

    connect(m_pClient, &SpotifyClient::loginFinished, this, &SpotifyFeature::slotLoginFinished);
    connect(m_pClient, &SpotifyClient::playlistsReady, this, &SpotifyFeature::slotPlaylistsReady);
    connect(m_pClient, &SpotifyClient::tracksReady, this, &SpotifyFeature::slotTracksReady);
    connect(m_pClient, &SpotifyClient::errorOccurred, this, &SpotifyFeature::slotError);
}

QVariant SpotifyFeature::title() {
    return tr("Spotify");
}

TreeItemModel* SpotifyFeature::sidebarModel() const {
    return m_pSidebarModel;
}

void SpotifyFeature::bindLibraryWidget(WLibrary* pLibraryWidget, KeyboardEventFilter* pKeyboard) {
    m_pView = new DlgSpotify(pLibraryWidget, m_pConfig, m_pLibrary, m_pClient);
    m_pView->installEventFilter(pKeyboard);
    connect(m_pView,
            &DlgSpotify::loadTrackToPlayer,
            this,
            [this](TrackPointer pTrack, const QString& group) {
                emit loadTrackToPlayer(pTrack, group, false);
            });
    connect(m_pView, &DlgSpotify::connectRequested, this, &SpotifyFeature::slotConnect);
    connect(m_pView, &DlgSpotify::reloadPlaylistsRequested, this, &SpotifyFeature::slotReloadPlaylists);
    pLibraryWidget->registerView(kViewName, m_pView);
}

void SpotifyFeature::activate() {
    emit switchToView(kViewName);
    emit restoreSearch(QString());
    emit enableCoverArtDisplay(false);
    if (!m_playlistsLoaded && m_pClient->isConnected()) {
        slotReloadPlaylists();
    }
}

void SpotifyFeature::activateChild(const QModelIndex& index) {
    TreeItem* pItem = static_cast<TreeItem*>(index.internalPointer());
    if (!pItem) {
        return;
    }
    const QString playlistId = pItem->getData().toString();
    if (playlistId.isEmpty()) {
        return;
    }
    emit switchToView(kViewName);
    emit restoreSearch(QString());
    m_pendingPlaylistId = playlistId;
    m_pendingPlaylistName = pItem->getLabel();
    if (m_pView) {
        m_pView->showLoading(m_pendingPlaylistName);
    }
    m_pClient->fetchTracks(playlistId);
}

void SpotifyFeature::slotConnect() {
    if (m_pClient->clientId().isEmpty()) {
        slotError(tr("Clique em \"Configurar\" e informe o Client ID do Spotify antes de conectar."));
        return;
    }
    if (m_pView) {
        m_pView->showMessage(tr("Abrindo o login do Spotify no navegador..."));
    }
    m_pClient->login();
}

void SpotifyFeature::slotReloadPlaylists() {
    if (!m_pClient->isConnected()) {
        slotError(tr("Spotify não conectado. Clique em \"Configurar\" e depois em \"Conectar Spotify\"."));
        return;
    }
    if (m_pView) {
        m_pView->showMessage(tr("Carregando suas playlists do Spotify..."));
    }
    m_pClient->fetchPlaylists();
}

void SpotifyFeature::slotLoginFinished(bool ok, const QString& message) {
    if (m_pView) {
        m_pView->showMessage(message);
        m_pView->onShow();
    }
    if (ok) {
        slotReloadPlaylists();
    }
}

void SpotifyFeature::slotPlaylistsReady(const QList<SpotifyPlaylist>& playlists) {
    m_playlistsLoaded = true;
    TreeItem* pRoot = m_pSidebarModel->getRootItem();
    if (pRoot->childRows() > 0) {
        m_pSidebarModel->removeRows(0, pRoot->childRows());
    }
    std::vector<std::unique_ptr<TreeItem>> children;
    children.reserve(playlists.size());
    for (const SpotifyPlaylist& p : playlists) {
        children.push_back(std::make_unique<TreeItem>(p.name, p.id));
    }
    m_pSidebarModel->insertTreeItemRows(std::move(children), 0);
    if (m_pView) {
        m_pView->showMessage(playlists.isEmpty()
                        ? tr("Nenhuma playlist encontrada na sua conta do Spotify.")
                        : tr("%1 playlists carregadas. Escolha uma na barra lateral.")
                                  .arg(playlists.size()));
    }
}

void SpotifyFeature::slotTracksReady(const QString& playlistId, const QList<SpotifyTrack>& tracks) {
    if (playlistId != m_pendingPlaylistId || !m_pView) {
        return;
    }
    m_pView->showTracks(m_pendingPlaylistName, tracks);
}

void SpotifyFeature::slotError(const QString& message) {
    if (m_pView) {
        m_pView->showMessage(message);
    }
}

#pragma once

#include <QPointer>
#include <QString>
#include <QVariant>

#include "library/libraryfeature.h"
#include "library/spotify/spotifyclient.h"
#include "library/treeitemmodel.h"
#include "preferences/usersettings.h"
#include "util/parented_ptr.h"

class DlgSpotify;

// Curadoria DJ App: item "Spotify" na barra lateral da biblioteca.
// Cada playlist do Spotify vira um subitem; ao clicar, a DlgSpotify compara
// as músicas com a biblioteca do Mixxx.
class SpotifyFeature : public LibraryFeature {
    Q_OBJECT
  public:
    SpotifyFeature(Library* pLibrary, UserSettingsPointer pConfig);
    ~SpotifyFeature() override = default;

    QVariant title() override;
    void bindLibraryWidget(WLibrary* pLibraryWidget, KeyboardEventFilter* pKeyboard) override;
    TreeItemModel* sidebarModel() const override;

  public slots:
    void activate() override;
    void activateChild(const QModelIndex& index) override;

  private slots:
    void slotConnect();
    void slotReloadPlaylists();
    void slotLoginFinished(bool ok, const QString& message);
    void slotPlaylistsReady(const QList<SpotifyPlaylist>& playlists);
    void slotTracksReady(const QString& playlistId, const QList<SpotifyTrack>& tracks);
    void slotError(const QString& message);

  private:
    SpotifyClient* m_pClient;
    parented_ptr<TreeItemModel> m_pSidebarModel;
    QPointer<DlgSpotify> m_pView;
    QString m_pendingPlaylistId;
    QString m_pendingPlaylistName;
    bool m_playlistsLoaded;
};

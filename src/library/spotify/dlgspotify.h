#pragma once

#include <QComboBox>
#include <QLabel>
#include <QList>
#include <QNetworkAccessManager>
#include <QPushButton>
#include <QTableWidget>
#include <QWidget>

#include "library/libraryview.h"
#include "library/spotify/spotifyclient.h"
#include "library/spotify/spotifymatcher.h"
#include "preferences/usersettings.h"
#include "track/track_decl.h"

class Library;
class WLibrary;

// Curadoria DJ App: tela que mostra uma playlist do Spotify comparada com a
// biblioteca do Mixxx (Tenho / Parecida / Faltando) e as ações de cada faixa.
class DlgSpotify : public QWidget, public virtual LibraryView {
    Q_OBJECT
  public:
    DlgSpotify(WLibrary* pParent,
            UserSettingsPointer pConfig,
            Library* pLibrary,
            SpotifyClient* pClient);
    ~DlgSpotify() override = default;

    void onShow() override;
    bool hasFocus() const override;
    void setFocus() override;
    void onSearch(const QString& text) override;

    void showLoading(const QString& playlistName);
    void showTracks(const QString& playlistName, const QList<SpotifyTrack>& tracks);
    void showMessage(const QString& message);

  signals:
    void loadTrackToPlayer(TrackPointer pTrack, const QString& group);
    void connectRequested();
    void reloadPlaylistsRequested();

  private slots:
    void slotConfigure();
    void slotFilterChanged();
    void slotCreateMixxxPlaylist();
    void slotExportCsv();

  private:
    struct Row {
        SpotifyTrack track;
        SpotifyMatcher::Result result;
    };

    QList<SpotifyLibraryEntry> loadLibraryEntries() const;
    void rematch();
    void render();
    void previewYoutube(const SpotifyTrack& track);
    void playOnSpotify(const SpotifyTrack& track);
    // Player embutido: janela compacta (Edge em modo app, perfil próprio do DJ App)
    // com a página oficial do YouTube/Spotify. Sem Edge, abre no navegador padrão.
    void openPlayerWindow(const QUrl& url);
    void openStore(const QString& urlPrefix, const SpotifyTrack& track);
    void loadToDeck(TrackId id, int deck);
    static QString searchQuery(const SpotifyTrack& track);
    void updateHeader();

    UserSettingsPointer m_pConfig;
    Library* m_pLibrary;
    SpotifyClient* m_pClient;
    QNetworkAccessManager m_network;

    QLabel* m_pTitle;
    QLabel* m_pCounters;
    QLabel* m_pStatus;
    QComboBox* m_pFilter;
    QPushButton* m_pConnect;
    QPushButton* m_pCreatePlaylist;
    QPushButton* m_pExport;
    QTableWidget* m_pTable;

    QString m_playlistName;
    QString m_search;
    QList<Row> m_rows;
};

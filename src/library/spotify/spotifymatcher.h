#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include "track/trackid.h"

// Curadoria DJ App: compara faixas do Spotify com a biblioteca do Mixxx.
// Mesma regra do DJ App (Electron), portada para C++:
//   Ok      = título + artista + versão (remix/edit) batem
//   Partial = achou o título, mas artista ou versão diferem
//   Missing = não está na biblioteca

struct SpotifyLibraryEntry {
    TrackId id;
    QString artist;
    QString title;
    QString fileName;
};

class SpotifyMatcher {
  public:
    enum class Status {
        Ok,
        Partial,
        Missing,
    };

    struct Result {
        Status status = Status::Missing;
        TrackId trackId;
    };

    explicit SpotifyMatcher(const QList<SpotifyLibraryEntry>& library);

    Result match(const QString& spotifyTitle, const QStringList& spotifyArtists) const;

    static QString normalize(const QString& text);
    static QStringList tokens(const QString& text);

  private:
    struct IndexEntry {
        TrackId id;
        QSet<QString> tokens;
        bool isVariant;
    };

    static QStringList coreTitle(const QString& title);
    static void variantInfo(const QString& title, bool* pIsVariant, QStringList* pWords);
    static bool hasVariantKeyword(const QString& normalized);

    QList<IndexEntry> m_index;
};

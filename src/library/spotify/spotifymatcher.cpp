#include "library/spotify/spotifymatcher.h"

#include <QRegularExpression>

namespace {

const QRegularExpression kVariantRe(QStringLiteral(
        "\\b(remix|vip|bootleg|rework|flip|mashup|acapella|instrumental|live|acoustic|dub|edit)\\b"));
const QRegularExpression kIgnoredVersionRe(QStringLiteral(
        "\\b(radio edit|single edit|remaster|remastered|original mix|extended mix|"
        "album version|single version)\\b"));
const QRegularExpression kRadioEditRe(QStringLiteral("\\b(radio edit|single edit)\\b"));
const QRegularExpression kNonAlnumRe(QStringLiteral("[^a-z0-9]+"));
const QRegularExpression kDashSplitRe(QStringLiteral("\\s[-\\x{2013}\\x{2014}]\\s"));
const QRegularExpression kBracketRe(QStringLiteral("[\\(\\[](.*?)[\\)\\]]"));
const QRegularExpression kDigitsRe(QStringLiteral("^\\d+$"));

const QSet<QString> kGenericWords = {
        QStringLiteral("remix"),
        QStringLiteral("mix"),
        QStringLiteral("edit"),
        QStringLiteral("original"),
        QStringLiteral("extended"),
        QStringLiteral("radio"),
        QStringLiteral("version"),
        QStringLiteral("vip"),
        QStringLiteral("bootleg"),
        QStringLiteral("rework"),
        QStringLiteral("flip"),
        QStringLiteral("mashup"),
        QStringLiteral("remaster"),
        QStringLiteral("remastered"),
        QStringLiteral("feat"),
        QStringLiteral("ft"),
        QStringLiteral("featuring"),
        QStringLiteral("the"),
        QStringLiteral("and"),
        QStringLiteral("with"),
};

bool containsAll(const QSet<QString>& set, const QStringList& words) {
    for (const QString& w : words) {
        if (!set.contains(w)) {
            return false;
        }
    }
    return true;
}

} // namespace

QString SpotifyMatcher::normalize(const QString& text) {
    const QString decomposed = text.normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    for (const QChar c : decomposed) {
        if (c.category() != QChar::Mark_NonSpacing) {
            out.append(c);
        }
    }
    out = out.toLower();
    out.replace(QChar('&'), QStringLiteral(" and "));
    out.replace(kNonAlnumRe, QStringLiteral(" "));
    return out.trimmed();
}

QStringList SpotifyMatcher::tokens(const QString& text) {
    return normalize(text).split(QChar(' '), Qt::SkipEmptyParts);
}

bool SpotifyMatcher::hasVariantKeyword(const QString& normalized) {
    return kVariantRe.match(normalized).hasMatch() && !kRadioEditRe.match(normalized).hasMatch();
}

QStringList SpotifyMatcher::coreTitle(const QString& title) {
    QString s = title;
    const QRegularExpressionMatch dash = kDashSplitRe.match(s);
    if (dash.hasMatch()) {
        s = s.left(dash.capturedStart());
    }
    s.replace(kBracketRe, QStringLiteral(" "));
    const QStringList t = tokens(s);
    return t.isEmpty() ? tokens(title) : t;
}

void SpotifyMatcher::variantInfo(const QString& title, bool* pIsVariant, QStringList* pWords) {
    QStringList parts;
    auto it = kBracketRe.globalMatch(title);
    while (it.hasNext()) {
        parts.append(it.next().captured(1));
    }
    const QStringList dashParts = title.split(kDashSplitRe);
    for (int i = 1; i < dashParts.size(); ++i) {
        parts.append(dashParts.at(i));
    }
    *pIsVariant = false;
    for (const QString& part : std::as_const(parts)) {
        const QString n = normalize(part);
        if (kIgnoredVersionRe.match(n).hasMatch()) {
            continue;
        }
        if (kVariantRe.match(n).hasMatch()) {
            *pIsVariant = true;
            for (const QString& w : n.split(QChar(' '), Qt::SkipEmptyParts)) {
                if (!kGenericWords.contains(w) && !kDigitsRe.match(w).hasMatch()) {
                    pWords->append(w);
                }
            }
        }
    }
}

SpotifyMatcher::SpotifyMatcher(const QList<SpotifyLibraryEntry>& library) {
    m_index.reserve(library.size());
    for (const SpotifyLibraryEntry& e : library) {
        IndexEntry entry;
        entry.id = e.id;
        const QStringList t = tokens(e.artist + QChar(' ') + e.title + QChar(' ') + e.fileName);
        entry.tokens = QSet<QString>(t.begin(), t.end());
        entry.isVariant = hasVariantKeyword(normalize(e.title + QChar(' ') + e.fileName));
        m_index.append(entry);
    }
}

SpotifyMatcher::Result SpotifyMatcher::match(
        const QString& spotifyTitle, const QStringList& spotifyArtists) const {
    const QStringList core = coreTitle(spotifyTitle);
    bool isVariant = false;
    QStringList variantWords;
    variantInfo(spotifyTitle, &isVariant, &variantWords);

    QList<QStringList> artistTokens;
    for (const QString& a : spotifyArtists) {
        const QStringList t = tokens(a);
        if (!t.isEmpty()) {
            artistTokens.append(t);
        }
    }

    Result best;
    for (const IndexEntry& f : m_index) {
        if (!containsAll(f.tokens, core)) {
            continue;
        }
        bool artistOk = artistTokens.isEmpty();
        for (const QStringList& a : std::as_const(artistTokens)) {
            if (containsAll(f.tokens, a)) {
                artistOk = true;
                break;
            }
        }
        bool versionOk;
        if (isVariant) {
            versionOk = f.isVariant;
            if (versionOk && !variantWords.isEmpty()) {
                versionOk = false;
                for (const QString& w : std::as_const(variantWords)) {
                    if (f.tokens.contains(w)) {
                        versionOk = true;
                        break;
                    }
                }
            }
        } else {
            versionOk = !f.isVariant;
        }
        if (artistOk && versionOk) {
            return Result{Status::Ok, f.id};
        }
        if (best.status == Status::Missing && (artistOk || versionOk)) {
            best = Result{Status::Partial, f.id};
        }
    }
    return best;
}

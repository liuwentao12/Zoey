#pragma once
#include <QDir>
#include <QRegularExpression>
#include <QTemporaryFile>
#include <QUrl>

namespace zoey::store {
inline QString fileName(const QUrl &url)
{
    static const QRegularExpression allowed("^[A-Za-z0-9][A-Za-z0-9_.-]{0,180}\\.gguf\\z");
    const auto encoded = url.path(QUrl::FullyEncoded).toLower();
    if (encoded.contains("%2f") || encoded.contains("%5c")) return {};
    const auto name = url.fileName(QUrl::FullyDecoded);
    if (!url.isValid() || url.scheme()!="https" || url.host().isEmpty() ||
        !url.userInfo().isEmpty() || !allowed.match(name).hasMatch() ||
        name.startsWith("mmproj") || name.contains("-of-")) return {};
    return name;
}

inline bool publish(QTemporaryFile &tmp, const QString &path, qint64 expected)
{
    if (!tmp.flush() || tmp.size()<24 || (expected>=0 && tmp.size()!=expected) ||
        !tmp.seek(0) || tmp.read(4)!="GGUF" || QFile::exists(path)) return false;
    tmp.close();
    if (!tmp.rename(path)) return false;
    tmp.setAutoRemove(false);
    return true;
}
}

#pragma once

#include <QByteArray>
#include <QString>

namespace comparito {

class ArchiveSupport {
public:
    static bool isSupportedArchivePath(const QString &path);

    static bool inflateRawDeflate(const QByteArray &compressed,
                                  QByteArray &out,
                                  QString *errorOut = nullptr,
                                  int *consumedBytesOut = nullptr);

    static bool decompressGzip(const QByteArray &gzData,
                               QByteArray &out,
                               QString *errorOut = nullptr);

    static bool extractArchiveToDir(const QString &archivePath,
                                    const QString &destDir,
                                    QString *errorOut = nullptr);

    static QByteArray rawDeflateFromZlib(const QByteArray &qCompressedData);
};

} // namespace comparito

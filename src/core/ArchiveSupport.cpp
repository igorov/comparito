#include "core/ArchiveSupport.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace comparito {

namespace {

uint16_t readLe16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t readLe32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

uint32_t reverseBits(uint32_t code, int len) {
    uint32_t res = 0;
    for (int i = 0; i < len; ++i) {
        res = (res << 1) | (code & 1U);
        code >>= 1;
    }
    return res;
}

class BitReader {
public:
    BitReader(const uint8_t *data, size_t size)
        : m_data(data), m_size(size) {}

    void ensureBits(int n) {
        while (m_bitCount < n && m_pos < m_size) {
            m_bitBuf |= (static_cast<uint64_t>(m_data[m_pos++]) << m_bitCount);
            m_bitCount += 8;
        }
    }

    uint32_t peekBits(int n) {
        ensureBits(n);
        return static_cast<uint32_t>(m_bitBuf & ((1ULL << n) - 1ULL));
    }

    bool dropBits(int n) {
        ensureBits(n);
        if (m_bitCount < n) {
            return false;
        }
        m_bitBuf >>= n;
        m_bitCount -= n;
        return true;
    }

    bool readBits(int n, uint32_t &out) {
        if (n == 0) {
            out = 0;
            return true;
        }
        ensureBits(n);
        if (m_bitCount < n) {
            return false;
        }
        out = static_cast<uint32_t>(m_bitBuf & ((1ULL << n) - 1ULL));
        m_bitBuf >>= n;
        m_bitCount -= n;
        return true;
    }

    void alignToByte() {
        const int rem = m_bitCount & 7;
        if (rem > 0) {
            m_bitBuf >>= rem;
            m_bitCount -= rem;
        }
    }

    bool readAlignedBytes(uint8_t *dst, size_t count) {
        alignToByte();
        while (count > 0 && m_bitCount >= 8) {
            *dst++ = static_cast<uint8_t>(m_bitBuf & 0xFFU);
            m_bitBuf >>= 8;
            m_bitCount -= 8;
            --count;
        }
        if (m_pos + count > m_size) {
            return false;
        }
        if (count > 0) {
            std::memcpy(dst, m_data + m_pos, count);
            m_pos += count;
        }
        return true;
    }

    size_t consumedByteEstimate() const {
        return m_pos - static_cast<size_t>(m_bitCount / 8);
    }

private:
    const uint8_t *m_data = nullptr;
    size_t m_size = 0;
    size_t m_pos = 0;
    uint64_t m_bitBuf = 0;
    int m_bitCount = 0;
};

struct HuffmanTable {
    static constexpr int kMaxBits = 15;
    static constexpr int kTableSize = 1 << kMaxBits;
    std::vector<uint32_t> table; // (bitLen << 16) | symbol; 0 if invalid
    bool empty = true;

    bool build(const int *lengths, int numSymbols) {
        table.assign(kTableSize, 0);
        std::array<int, kMaxBits + 1> blCount{};
        int maxLen = 0;

        for (int i = 0; i < numSymbols; ++i) {
            const int len = lengths[i];
            if (len < 0 || len > kMaxBits) {
                return false;
            }
            if (len > 0) {
                ++blCount[static_cast<size_t>(len)];
                if (len > maxLen) {
                    maxLen = len;
                }
            }
        }

        if (maxLen == 0) {
            empty = true;
            return true;
        }
        empty = false;

        // Check for oversubscribed Huffman tree
        int left = 1;
        for (int bits = 1; bits <= kMaxBits; ++bits) {
            left <<= 1;
            left -= blCount[static_cast<size_t>(bits)];
            if (left < 0) {
                return false;
            }
        }

        std::array<uint32_t, kMaxBits + 1> nextCode{};
        uint32_t code = 0;
        for (int bits = 1; bits <= kMaxBits; ++bits) {
            code = (code + static_cast<uint32_t>(blCount[static_cast<size_t>(bits - 1)])) << 1;
            nextCode[static_cast<size_t>(bits)] = code;
        }

        for (int sym = 0; sym < numSymbols; ++sym) {
            const int len = lengths[sym];
            if (len == 0) {
                continue;
            }
            const uint32_t c = nextCode[static_cast<size_t>(len)]++;
            const uint32_t rev = reverseBits(c, len);
            const uint32_t entry = (static_cast<uint32_t>(len) << 16) | static_cast<uint32_t>(sym);
            const uint32_t step = 1U << len;
            for (uint32_t idx = rev; idx < static_cast<uint32_t>(kTableSize); idx += step) {
                table[idx] = entry;
            }
        }
        return true;
    }

    bool decode(BitReader &br, int &symbolOut) const {
        if (empty) {
            return false;
        }
        const uint32_t idx = br.peekBits(kMaxBits);
        const uint32_t entry = table[idx];
        const int len = static_cast<int>(entry >> 16);
        if (len == 0 || !br.dropBits(len)) {
            return false;
        }
        symbolOut = static_cast<int>(entry & 0xFFFFU);
        return true;
    }
};

bool sanitizeArchiveRelativePath(const QString &rawEntryName, QString &cleanOut) {
    QString p = rawEntryName;
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (p.startsWith(QLatin1String("./"))) {
        p.remove(0, 2);
    }
    if (p.isEmpty() || p.startsWith(QLatin1Char('/')) || p.contains(QLatin1Char(':'))) {
        return false;
    }
    const QStringList parts = p.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return false;
    }
    for (const QString &seg : parts) {
        if (seg == QLatin1String("..") || seg == QLatin1String(".")) {
            return false;
        }
    }
    cleanOut = parts.join(QLatin1Char('/'));
    return true;
}

bool writeExtractedFile(const QString &destRoot,
                        const QString &rawName,
                        const QByteArray &content,
                        bool isDirectory,
                        QString *errorOut) {
    const bool trailingSlash = rawName.endsWith(QLatin1Char('/')) || rawName.endsWith(QLatin1Char('\\'));
    QString cleanRel;
    if (!sanitizeArchiveRelativePath(rawName, cleanRel)) {
        if (rawName.trimmed().isEmpty() || rawName == QLatin1String("./") || rawName == QLatin1String(".")) {
            return true;
        }
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ArchiveSupport",
                                                    "Rejected unsafe archive entry path: %1")
                            .arg(rawName);
        }
        return false;
    }

    const QString absRoot = QDir(destRoot).absolutePath();
    const QString targetPath = QDir(absRoot).absoluteFilePath(cleanRel);
    if (!targetPath.startsWith(absRoot + QLatin1Char('/')) && targetPath != absRoot) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ArchiveSupport",
                                                    "Archive path escapes destination folder: %1")
                            .arg(rawName);
        }
        return false;
    }

    if (isDirectory || trailingSlash) {
        QDir().mkpath(targetPath);
        return true;
    }

    QDir().mkpath(QFileInfo(targetPath).absolutePath());
    QFile out(targetPath);
    if (!out.open(QIODevice::WriteOnly)) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ArchiveSupport",
                                                    "Could not create extracted file '%1': %2")
                            .arg(targetPath, out.errorString());
        }
        return false;
    }
    if (out.write(content) != content.size()) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ArchiveSupport",
                                                    "Failed writing extracted file '%1'.")
                            .arg(targetPath);
        }
        return false;
    }
    return true;
}

bool extractZipBytes(const QByteArray &zipData, const QString &destDir, QString *errorOut) {
    const auto *bytes = reinterpret_cast<const uint8_t *>(zipData.constData());
    const size_t totalSize = static_cast<size_t>(zipData.size());
    if (totalSize < 22) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ArchiveSupport", "Invalid or truncated ZIP archive.");
        }
        return false;
    }

    // Locate End of Central Directory (0x06054b50) searching backwards up to 64 KiB + 22
    const size_t minSearchOffset = (totalSize > 65557) ? (totalSize - 65557) : 0;
    size_t eocdOffset = totalSize;
    for (size_t pos = totalSize - 22;; --pos) {
        if (readLe32(bytes + pos) == 0x06054B50U) {
            eocdOffset = pos;
            break;
        }
        if (pos == minSearchOffset) {
            break;
        }
    }

    if (eocdOffset == totalSize) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ArchiveSupport",
                                                    "Could not locate ZIP End-of-Central-Directory record.");
        }
        return false;
    }

    const uint16_t totalEntries = readLe16(bytes + eocdOffset + 10);
    const uint32_t cdSize = readLe32(bytes + eocdOffset + 12);
    const uint32_t cdOffset = readLe32(bytes + eocdOffset + 16);

    if (static_cast<size_t>(cdOffset) + static_cast<size_t>(cdSize) > totalSize) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ArchiveSupport", "Corrupted ZIP central directory bounds.");
        }
        return false;
    }

    size_t cursor = cdOffset;
    for (uint16_t i = 0; i < totalEntries; ++i) {
        if (cursor + 46 > totalSize || readLe32(bytes + cursor) != 0x02014B50U) {
            if (errorOut) {
                *errorOut = QCoreApplication::translate("ArchiveSupport", "Corrupted ZIP central directory entry.");
            }
            return false;
        }

        const uint16_t method = readLe16(bytes + cursor + 10);
        const uint32_t compSize = readLe32(bytes + cursor + 20);
        const uint32_t uncompSize = readLe32(bytes + cursor + 24);
        const uint16_t nameLen = readLe16(bytes + cursor + 28);
        const uint16_t extraLen = readLe16(bytes + cursor + 30);
        const uint16_t commentLen = readLe16(bytes + cursor + 32);
        const uint32_t localHeaderOffset = readLe32(bytes + cursor + 42);

        if (cursor + 46 + nameLen + extraLen + commentLen > totalSize) {
            if (errorOut) {
                *errorOut = QCoreApplication::translate("ArchiveSupport", "Truncated ZIP entry metadata.");
            }
            return false;
        }

        const QString entryName = QString::fromUtf8(
            reinterpret_cast<const char *>(bytes + cursor + 46), nameLen);
        cursor += 46 + nameLen + extraLen + commentLen;

        if (static_cast<size_t>(localHeaderOffset) + 30 > totalSize ||
            readLe32(bytes + localHeaderOffset) != 0x04034B50U) {
            if (errorOut) {
                *errorOut = QCoreApplication::translate("ArchiveSupport", "Invalid ZIP local file header.");
            }
            return false;
        }

        const uint16_t localNameLen = readLe16(bytes + localHeaderOffset + 26);
        const uint16_t localExtraLen = readLe16(bytes + localHeaderOffset + 28);
        const size_t dataOffset = static_cast<size_t>(localHeaderOffset) + 30 + localNameLen + localExtraLen;
        if (dataOffset + compSize > totalSize) {
            if (errorOut) {
                *errorOut = QCoreApplication::translate("ArchiveSupport", "ZIP entry payload exceeds archive size.");
            }
            return false;
        }

        const bool isDir = entryName.endsWith(QLatin1Char('/')) || entryName.endsWith(QLatin1Char('\\'));
        if (isDir) {
            if (!writeExtractedFile(destDir, entryName, QByteArray{}, true, errorOut)) {
                return false;
            }
            continue;
        }

        QByteArray content;
        if (method == 0) {
            content = QByteArray(reinterpret_cast<const char *>(bytes + dataOffset),
                                 static_cast<int>(compSize));
        } else if (method == 8) {
            const QByteArray rawComp = QByteArray::fromRawData(
                reinterpret_cast<const char *>(bytes + dataOffset),
                static_cast<int>(compSize));
            content.reserve(static_cast<int>(uncompSize));
            if (!ArchiveSupport::inflateRawDeflate(rawComp, content, errorOut)) {
                return false;
            }
        } else {
            if (errorOut) {
                *errorOut = QCoreApplication::translate(
                                "ArchiveSupport",
                                "Unsupported ZIP compression method (%1) in '%2'.")
                                .arg(method)
                                .arg(entryName);
            }
            return false;
        }

        if (!writeExtractedFile(destDir, entryName, content, false, errorOut)) {
            return false;
        }
    }

    return true;
}

uint64_t parseTarOctal(const char *field, size_t len) {
    uint64_t val = 0;
    for (size_t i = 0; i < len && field[i] != '\0'; ++i) {
        if (field[i] >= '0' && field[i] <= '7') {
            val = (val << 3) + static_cast<uint64_t>(field[i] - '0');
        }
    }
    return val;
}

bool extractTarBytes(const QByteArray &tarData, const QString &destDir, QString *errorOut) {
    const char *bytes = tarData.constData();
    const size_t totalSize = static_cast<size_t>(tarData.size());
    size_t offset = 0;
    QString pendingLongName;

    while (offset + 512 <= totalSize) {
        const char *hdr = bytes + offset;
        bool allZero = true;
        for (int i = 0; i < 512; ++i) {
            if (hdr[i] != '\0') {
                allZero = false;
                break;
            }
        }
        if (allZero) {
            break;
        }

        const uint64_t fileSize = parseTarOctal(hdr + 124, 12);
        const char typeFlag = hdr[156];
        QString name = QString::fromUtf8(hdr, static_cast<int>(strnlen(hdr, 100)));

        // POSIX USTAR prefix at offset 345..499
        if (std::memcmp(hdr + 257, "ustar", 5) == 0 && hdr[345] != '\0') {
            int prefixLen = 0;
            while (prefixLen < 155 && hdr[345 + prefixLen] != '\0') {
                ++prefixLen;
            }
            if (prefixLen > 0) {
                const QString prefix = QString::fromUtf8(hdr + 345, prefixLen);
                name = prefix + QLatin1Char('/') + name;
            }
        }

        offset += 512;
        if (offset + fileSize > totalSize) {
            if (errorOut) {
                *errorOut = QCoreApplication::translate("ArchiveSupport", "Truncated TAR entry payload.");
            }
            return false;
        }

        const size_t paddedBlocks = static_cast<size_t>(((fileSize + 511ULL) / 512ULL) * 512ULL);

        if (typeFlag == 'L') {
            // GNU LongLink header
            pendingLongName = QString::fromUtf8(bytes + offset,
                                                static_cast<int>(strnlen(bytes + offset, static_cast<size_t>(fileSize))));
            offset += paddedBlocks;
            continue;
        }

        if (!pendingLongName.isEmpty()) {
            name = pendingLongName;
            pendingLongName.clear();
        }

        if (typeFlag == 'x' || typeFlag == 'g') {
            // PAX extended metadata header
            offset += paddedBlocks;
            continue;
        }

        if (typeFlag == '5') {
            if (!writeExtractedFile(destDir, name, QByteArray{}, true, errorOut)) {
                return false;
            }
        } else if (typeFlag == '0' || typeFlag == '\0') {
            const QByteArray payload = QByteArray::fromRawData(bytes + offset, static_cast<int>(fileSize));
            if (!writeExtractedFile(destDir, name, payload, false, errorOut)) {
                return false;
            }
        }

        offset += paddedBlocks;
    }

    return true;
}

} // namespace

bool ArchiveSupport::isSupportedArchivePath(const QString &path) {
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) {
        return false;
    }
    const QString lower = fi.fileName().toLower();
    return lower.endsWith(QLatin1String(".zip")) ||
           lower.endsWith(QLatin1String(".tar")) ||
           lower.endsWith(QLatin1String(".tar.gz")) ||
           lower.endsWith(QLatin1String(".tgz"));
}

bool ArchiveSupport::inflateRawDeflate(const QByteArray &compressed,
                                       QByteArray &out,
                                       QString *errorOut,
                                       int *consumedBytesOut) {
    static constexpr int kLenBase[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static constexpr int kLenExtra[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static constexpr int kDistBase[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static constexpr int kDistExtra[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    static constexpr int kCodeLenOrder[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    BitReader br(reinterpret_cast<const uint8_t *>(compressed.constData()),
                 static_cast<size_t>(compressed.size()));

    uint32_t bfinal = 0;
    do {
        uint32_t btype = 0;
        if (!br.readBits(1, bfinal) || !br.readBits(2, btype)) {
            if (errorOut) {
                *errorOut = QCoreApplication::translate("ArchiveSupport", "Unexpected end of DEFLATE stream.");
            }
            return false;
        }

        if (btype == 0) {
            uint8_t lenHdr[4] = {};
            if (!br.readAlignedBytes(lenHdr, 4)) {
                if (errorOut) {
                    *errorOut = QCoreApplication::translate("ArchiveSupport", "Truncated stored DEFLATE block.");
                }
                return false;
            }
            const uint16_t len = readLe16(lenHdr);
            const uint16_t nlen = readLe16(lenHdr + 2);
            if ((len ^ 0xFFFFU) != nlen) {
                if (errorOut) {
                    *errorOut = QCoreApplication::translate("ArchiveSupport", "Corrupted stored DEFLATE block length.");
                }
                return false;
            }
            const int oldSize = out.size();
            out.resize(oldSize + len);
            if (!br.readAlignedBytes(reinterpret_cast<uint8_t *>(out.data() + oldSize), len)) {
                if (errorOut) {
                    *errorOut = QCoreApplication::translate("ArchiveSupport", "Truncated stored DEFLATE payload.");
                }
                return false;
            }
            continue;
        }

        HuffmanTable litLenTable;
        HuffmanTable distTable;

        if (btype == 1) {
            int litLengths[288];
            for (int i = 0; i <= 143; ++i) litLengths[i] = 8;
            for (int i = 144; i <= 255; ++i) litLengths[i] = 9;
            for (int i = 256; i <= 279; ++i) litLengths[i] = 7;
            for (int i = 280; i <= 287; ++i) litLengths[i] = 8;
            int distLengths[32];
            for (int i = 0; i < 32; ++i) distLengths[i] = 5;

            if (!litLenTable.build(litLengths, 288) || !distTable.build(distLengths, 32)) {
                return false;
            }
        } else if (btype == 2) {
            uint32_t hlitRaw = 0;
            uint32_t hdistRaw = 0;
            uint32_t hclenRaw = 0;
            if (!br.readBits(5, hlitRaw) || !br.readBits(5, hdistRaw) || !br.readBits(4, hclenRaw)) {
                if (errorOut) {
                    *errorOut = QCoreApplication::translate("ArchiveSupport", "Truncated dynamic Huffman header.");
                }
                return false;
            }
            const int hlit = static_cast<int>(hlitRaw) + 257;
            const int hdist = static_cast<int>(hdistRaw) + 1;
            const int hclen = static_cast<int>(hclenRaw) + 4;

            int codeLenLengths[19] = {};
            for (int i = 0; i < hclen; ++i) {
                uint32_t cl = 0;
                if (!br.readBits(3, cl)) {
                    return false;
                }
                codeLenLengths[kCodeLenOrder[i]] = static_cast<int>(cl);
            }

            HuffmanTable codeLenTable;
            if (!codeLenTable.build(codeLenLengths, 19)) {
                if (errorOut) {
                    *errorOut = QCoreApplication::translate("ArchiveSupport", "Invalid DEFLATE code-length Huffman tree.");
                }
                return false;
            }

            std::vector<int> allLengths(static_cast<size_t>(hlit + hdist), 0);
            int idx = 0;
            const int totalSyms = hlit + hdist;
            while (idx < totalSyms) {
                int sym = 0;
                if (!codeLenTable.decode(br, sym)) {
                    if (errorOut) {
                        *errorOut = QCoreApplication::translate("ArchiveSupport", "Failed decoding DEFLATE dynamic tree.");
                    }
                    return false;
                }
                if (sym <= 15) {
                    allLengths[static_cast<size_t>(idx++)] = sym;
                } else if (sym == 16) {
                    uint32_t extra = 0;
                    if (idx == 0 || !br.readBits(2, extra)) {
                        return false;
                    }
                    const int rep = 3 + static_cast<int>(extra);
                    const int prev = allLengths[static_cast<size_t>(idx - 1)];
                    for (int k = 0; k < rep && idx < totalSyms; ++k) {
                        allLengths[static_cast<size_t>(idx++)] = prev;
                    }
                } else if (sym == 17) {
                    uint32_t extra = 0;
                    if (!br.readBits(3, extra)) {
                        return false;
                    }
                    const int rep = 3 + static_cast<int>(extra);
                    for (int k = 0; k < rep && idx < totalSyms; ++k) {
                        allLengths[static_cast<size_t>(idx++)] = 0;
                    }
                } else if (sym == 18) {
                    uint32_t extra = 0;
                    if (!br.readBits(7, extra)) {
                        return false;
                    }
                    const int rep = 11 + static_cast<int>(extra);
                    for (int k = 0; k < rep && idx < totalSyms; ++k) {
                        allLengths[static_cast<size_t>(idx++)] = 0;
                    }
                } else {
                    return false;
                }
            }

            if (!litLenTable.build(allLengths.data(), hlit) ||
                !distTable.build(allLengths.data() + hlit, hdist)) {
                if (errorOut) {
                    *errorOut = QCoreApplication::translate("ArchiveSupport", "Invalid dynamic DEFLATE Huffman tables.");
                }
                return false;
            }
        } else {
            if (errorOut) {
                *errorOut = QCoreApplication::translate("ArchiveSupport", "Invalid DEFLATE block type (3).");
            }
            return false;
        }

        while (true) {
            int sym = 0;
            if (!litLenTable.decode(br, sym)) {
                if (errorOut) {
                    *errorOut = QCoreApplication::translate("ArchiveSupport", "Corrupted DEFLATE literal/length stream.");
                }
                return false;
            }
            if (sym < 256) {
                out.append(static_cast<char>(sym));
            } else if (sym == 256) {
                break;
            } else if (sym <= 285) {
                const int lenIdx = sym - 257;
                uint32_t lenExtra = 0;
                if (!br.readBits(kLenExtra[lenIdx], lenExtra)) {
                    return false;
                }
                const int copyLen = kLenBase[lenIdx] + static_cast<int>(lenExtra);

                int distSym = 0;
                if (!distTable.decode(br, distSym) || distSym >= 30) {
                    if (errorOut) {
                        *errorOut = QCoreApplication::translate("ArchiveSupport", "Corrupted DEFLATE distance symbol.");
                    }
                    return false;
                }
                uint32_t distExtra = 0;
                if (!br.readBits(kDistExtra[distSym], distExtra)) {
                    return false;
                }
                const int distance = kDistBase[distSym] + static_cast<int>(distExtra);
                if (distance <= 0 || distance > out.size()) {
                    if (errorOut) {
                        *errorOut = QCoreApplication::translate("ArchiveSupport", "DEFLATE back-reference out of bounds.");
                    }
                    return false;
                }

                const int startPos = out.size() - distance;
                out.resize(out.size() + copyLen);
                char *dst = out.data();
                for (int k = 0; k < copyLen; ++k) {
                    dst[startPos + distance + k] = dst[startPos + k];
                }
            } else {
                return false;
            }
        }
    } while (bfinal == 0);

    br.alignToByte();
    if (consumedBytesOut) {
        *consumedBytesOut = static_cast<int>(br.consumedByteEstimate());
    }
    return true;
}

bool ArchiveSupport::decompressGzip(const QByteArray &gzData,
                                    QByteArray &out,
                                    QString *errorOut) {
    const auto *bytes = reinterpret_cast<const uint8_t *>(gzData.constData());
    const size_t total = static_cast<size_t>(gzData.size());
    if (total < 18 || bytes[0] != 0x1F || bytes[1] != 0x8B || bytes[2] != 0x08) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ArchiveSupport", "Not a valid GZIP stream.");
        }
        return false;
    }

    const uint8_t flags = bytes[3];
    size_t pos = 10;

    if (flags & 0x04) { // FEXTRA
        if (pos + 2 > total) return false;
        const uint16_t xlen = readLe16(bytes + pos);
        pos += 2 + xlen;
    }
    if (flags & 0x08) { // FNAME
        while (pos < total && bytes[pos] != 0) ++pos;
        ++pos;
    }
    if (flags & 0x10) { // FCOMMENT
        while (pos < total && bytes[pos] != 0) ++pos;
        ++pos;
    }
    if (flags & 0x02) { // FHCRC
        pos += 2;
    }
    if (pos + 8 > total) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ArchiveSupport", "Truncated GZIP header.");
        }
        return false;
    }

    const QByteArray payload = QByteArray::fromRawData(
        reinterpret_cast<const char *>(bytes + pos),
        static_cast<int>(total - pos - 8));
    return inflateRawDeflate(payload, out, errorOut);
}

bool ArchiveSupport::extractArchiveToDir(const QString &archivePath,
                                         const QString &destDir,
                                         QString *errorOut) {
    QFile f(archivePath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ArchiveSupport",
                                                    "Could not open archive '%1': %2")
                            .arg(archivePath, f.errorString());
        }
        return false;
    }

    QDir().mkpath(destDir);
    const QByteArray raw = f.readAll();
    const QString lower = QFileInfo(archivePath).fileName().toLower();

    if (lower.endsWith(QLatin1String(".zip"))) {
        return extractZipBytes(raw, destDir, errorOut);
    }
    if (lower.endsWith(QLatin1String(".tar.gz")) || lower.endsWith(QLatin1String(".tgz"))) {
        QByteArray tarBytes;
        if (!decompressGzip(raw, tarBytes, errorOut)) {
            return false;
        }
        return extractTarBytes(tarBytes, destDir, errorOut);
    }
    if (lower.endsWith(QLatin1String(".tar"))) {
        return extractTarBytes(raw, destDir, errorOut);
    }

    if (errorOut) {
        *errorOut = QCoreApplication::translate("ArchiveSupport",
                                                "Unsupported archive format: %1")
                        .arg(archivePath);
    }
    return false;
}

QByteArray ArchiveSupport::rawDeflateFromZlib(const QByteArray &qCompressedData) {
    // qCompress prepends 4-byte big-endian uncompressed length + 2-byte zlib header, and appends 4-byte Adler32
    if (qCompressedData.size() <= 10) {
        return {};
    }
    return qCompressedData.mid(6, qCompressedData.size() - 10);
}

} // namespace comparito

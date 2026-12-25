#pragma once

#include <QByteArray>
#include <QString>

#include <cstddef>

namespace dupfind {

// Thin, dependency-free C++ wrapper around the vendored BLAKE3 reference
// implementation (third_party/blake3). All hashes are 32 bytes.
class Blake3 {
public:
    static constexpr int digestSize = 32; // BLAKE3_OUT_LEN

    // Hash an in-memory buffer.
    static QByteArray hash(const char *data, std::size_t len);
    static QByteArray hash(const QByteArray &data) {
        return hash(data.data(), static_cast<std::size_t>(data.size()));
    }

    // Hash the first `prefixBytes` of a file (Fast scan fingerprint).
    // Returns an empty QByteArray on error; sets *errorMsg when provided.
    static QByteArray hashFilePrefix(const QString &path,
                                     std::size_t prefixBytes,
                                     QString *errorMsg = nullptr);

    // Hash an entire file.
    static QByteArray hashFile(const QString &path, QString *errorMsg = nullptr);
};

} // namespace dupfind
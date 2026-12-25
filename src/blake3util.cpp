#include "blake3util.h"

#include "blake3.h"

#include <QFile>

#include <cstdint>

namespace dupfind {

QByteArray Blake3::hash(const char *data, std::size_t len)
{
    blake3_hasher hasher;
    blake3_hasher_init(&hasher);
    blake3_hasher_update(&hasher, data, len);

    QByteArray out(digestSize, '\0');
    blake3_hasher_finalize(&hasher,
                           reinterpret_cast<std::uint8_t *>(out.data()),
                           static_cast<std::size_t>(digestSize));
    return out;
}

QByteArray Blake3::hashFilePrefix(const QString &path,
                                  std::size_t prefixBytes,
                                  QString *errorMsg)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorMsg) *errorMsg = f.errorString();
        return {};
    }

    blake3_hasher hasher;
    blake3_hasher_init(&hasher);

    // Read at most `prefixBytes`, tolerating short reads.
    std::size_t remaining = prefixBytes;
    constexpr std::size_t kBuf = 64 * 1024;
    char buf[kBuf];
    while (remaining > 0) {
        const qint64 want = static_cast<qint64>(
            qMin<std::size_t>(remaining, kBuf));
        const qint64 got = f.read(buf, want);
        if (got <= 0)
            break; // EOF or read error
        blake3_hasher_update(&hasher, buf, static_cast<std::size_t>(got));
        remaining -= static_cast<std::size_t>(got);
    }
    f.close();

    QByteArray out(digestSize, '\0');
    blake3_hasher_finalize(&hasher,
                           reinterpret_cast<std::uint8_t *>(out.data()),
                           static_cast<std::size_t>(digestSize));
    return out;
}

QByteArray Blake3::hashFile(const QString &path, QString *errorMsg)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorMsg) *errorMsg = f.errorString();
        return {};
    }

    blake3_hasher hasher;
    blake3_hasher_init(&hasher);

    // Deliberately modest: hashing runs on worker threads whose default stack
    // on Windows is only 1 MiB, and BLAKE3's portable core works in 1 KiB
    // chunks anyway, so a huge buffer buys nothing.
    constexpr std::size_t kBuf = 256 * 1024; // 256 KiB streaming buffer
    char buf[kBuf];
    qint64 got = 0;
    while ((got = f.read(buf, static_cast<qint64>(sizeof(buf)))) > 0) {
        blake3_hasher_update(&hasher, buf, static_cast<std::size_t>(got));
    }
    if (got < 0) {
        if (errorMsg) *errorMsg = f.errorString();
        return {};
    }
    f.close();

    QByteArray out(digestSize, '\0');
    blake3_hasher_finalize(&hasher,
                           reinterpret_cast<std::uint8_t *>(out.data()),
                           static_cast<std::size_t>(digestSize));
    return out;
}

} // namespace dupfind
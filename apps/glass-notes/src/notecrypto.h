#pragma once
#include <QByteArray>
#include <QString>

// Note-lock cryptography (OpenSSL EVP; libsodium is not in the image).
// Password -> key: PBKDF2-HMAC-SHA256, 600k iterations (OWASP 2023
// guidance for PBKDF2-HMAC-SHA256), 16-byte random salt, 32-byte key.
// Cipher: AES-256-GCM, 12-byte random IV per encryption, 16-byte tag.
// The GCM tag doubles as the password check: a wrong password fails
// authentication and yields no plaintext. There is no recovery path --
// a forgotten password means the note body is gone, by design.
namespace notecrypto {

inline constexpr int kIterations = 600000;
inline constexpr int kSaltBytes = 16;
inline constexpr int kIvBytes = 12;
inline constexpr int kKeyBytes = 32;

QByteArray randomBytes(int n);
// Empty on failure. Password is taken as UTF-8.
QByteArray deriveKey(const QString& password, const QByteArray& salt,
                     int iterations);
// Fills iv/tag with fresh random IV + GCM tag. Empty cipher on failure
// (a legitimately empty plaintext encrypts to empty cipher + valid tag,
// so callers must check `ok`, not cipher emptiness).
QByteArray encrypt(const QByteArray& key, const QByteArray& plaintext,
                   QByteArray& iv, QByteArray& tag, bool& ok);
// Sets ok=false on wrong key / tampered data; returns empty then.
QByteArray decrypt(const QByteArray& key, const QByteArray& iv,
                   const QByteArray& tag, const QByteArray& cipher, bool& ok);
void cleanse(QByteArray& bytes);

} // namespace notecrypto

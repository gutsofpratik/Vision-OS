#include "notecrypto.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <memory>

namespace notecrypto {
namespace {
using Ctx = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;
}

QByteArray randomBytes(int n) {
    QByteArray out(n, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char*>(out.data()), n) != 1)
        return {};
    return out;
}

QByteArray deriveKey(const QString& password, const QByteArray& salt,
                     int iterations) {
    const QByteArray pw = password.toUtf8();
    QByteArray key(kKeyBytes, Qt::Uninitialized);
    const int rc = PKCS5_PBKDF2_HMAC(
        pw.constData(), pw.size(),
        reinterpret_cast<const unsigned char*>(salt.constData()), salt.size(),
        iterations, EVP_sha256(), kKeyBytes,
        reinterpret_cast<unsigned char*>(key.data()));
    if (rc != 1) { cleanse(key); return {}; }
    return key;
}

QByteArray encrypt(const QByteArray& key, const QByteArray& plaintext,
                   QByteArray& iv, QByteArray& tag, bool& ok) {
    ok = false;
    iv = randomBytes(kIvBytes);
    if (key.size() != kKeyBytes || iv.size() != kIvBytes) return {};
    Ctx ctx(EVP_CIPHER_CTX_new(), &EVP_CIPHER_CTX_free);
    if (!ctx) return {};
    if (EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr,
                           nullptr) != 1)
        return {};
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, kIvBytes,
                            nullptr) != 1)
        return {};
    if (EVP_EncryptInit_ex(
            ctx.get(), nullptr, nullptr,
            reinterpret_cast<const unsigned char*>(key.constData()),
            reinterpret_cast<const unsigned char*>(iv.constData())) != 1)
        return {};
    QByteArray cipher(plaintext.size() + 16, Qt::Uninitialized);
    int len = 0;
    if (!plaintext.isEmpty()
        && EVP_EncryptUpdate(
               ctx.get(),
               reinterpret_cast<unsigned char*>(cipher.data()), &len,
               reinterpret_cast<const unsigned char*>(plaintext.constData()),
               plaintext.size()) != 1)
        return {};
    int finalLen = 0;
    if (EVP_EncryptFinal_ex(
            ctx.get(),
            reinterpret_cast<unsigned char*>(cipher.data()) + len,
            &finalLen) != 1)
        return {};
    cipher.resize(len + finalLen);
    tag.resize(16);
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, 16,
                            tag.data()) != 1)
        return {};
    ok = true;
    return cipher;
}

QByteArray decrypt(const QByteArray& key, const QByteArray& iv,
                   const QByteArray& tag, const QByteArray& cipher, bool& ok) {
    ok = false;
    if (key.size() != kKeyBytes || iv.size() != kIvBytes || tag.size() != 16)
        return {};
    Ctx ctx(EVP_CIPHER_CTX_new(), &EVP_CIPHER_CTX_free);
    if (!ctx) return {};
    if (EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr,
                           nullptr) != 1)
        return {};
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, kIvBytes,
                            nullptr) != 1)
        return {};
    if (EVP_DecryptInit_ex(
            ctx.get(), nullptr, nullptr,
            reinterpret_cast<const unsigned char*>(key.constData()),
            reinterpret_cast<const unsigned char*>(iv.constData())) != 1)
        return {};
    QByteArray plain(cipher.size() + 16, Qt::Uninitialized);
    int len = 0;
    if (!cipher.isEmpty()
        && EVP_DecryptUpdate(
               ctx.get(),
               reinterpret_cast<unsigned char*>(plain.data()), &len,
               reinterpret_cast<const unsigned char*>(cipher.constData()),
               cipher.size()) != 1)
        return {};
    // Tag must be set before Final; Final fails on wrong key/tampering.
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, 16,
                            const_cast<char*>(tag.constData())) != 1)
        return {};
    int finalLen = 0;
    if (EVP_DecryptFinal_ex(
            ctx.get(),
            reinterpret_cast<unsigned char*>(plain.data()) + len,
            &finalLen) != 1) {
        cleanse(plain);
        return {};
    }
    plain.resize(len + finalLen);
    ok = true;
    return plain;
}

void cleanse(QByteArray& bytes) {
    if (!bytes.isEmpty())
        OPENSSL_cleanse(bytes.data(), static_cast<size_t>(bytes.size()));
    bytes.clear();
}

} // namespace notecrypto

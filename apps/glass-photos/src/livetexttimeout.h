#pragma once
// Live Text OCR watchdog timeouts (security batch531): 60 s for
// recognition, 10 s for --list-langs. The
// GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS override is a test-harness
// hook only, honoured solely under the same explicit
// GLASS_PHOTOS_TEST_HARNESS=1 opt-in that admits a temp-dir fake
// tesseract (batch46). In production a leaked session env must
// not disable the watchdog (INT_MAX held a hung tesseract, its
// temp PNG and the busy state for ~24 days) or break OCR
// outright (1 ms); production always gets the fallback.
#include <QByteArray>
#include <QtGlobal>

namespace GlassLiveTextTimeout {
inline int timeoutMs(int fallback) {
    if (qEnvironmentVariable("GLASS_PHOTOS_TEST_HARNESS")
        != QStringLiteral("1"))
        return fallback;
    bool ok = false;
    const int v = qEnvironmentVariableIntValue(
        "GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS", &ok);
    return ok && v > 0 ? v : fallback;
}
} // namespace GlassLiveTextTimeout

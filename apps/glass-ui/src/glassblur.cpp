#include "glassblur.h"
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QRegion>
#include <QWindow>
#ifdef GLASS_HAVE_KWINDOWSYSTEM
#include <KWindowEffects>
#endif

GlassBlur::GlassBlur(QObject* parent) : QObject(parent) {}

// Gen736 mouse/input P0: sidebar blur-behind (c151fe66)
// asked KWin to blur behind every app sidebar with no
// VM gate and no dedupe -- GlassWindow re-applies on
// every width/height change, so a window open/resize
// animation re-registered the blur region per frame,
// and on any session where the blur effect was live on
// llvmpipe/vmwgfx (greeter-class kwinrc, user re-enable,
// compat-guard restore racing the VM stand-down) each
// registration repaint-expanded a Kawase blur on KWin's
// main thread: frame callbacks stopped, cursor froze.
// Same driver truth as shell softwareGlass()/session:
// VM/software renderers never request blur-behind (the
// frost fill + veil is the VM material, as before
// c151fe66); real GPUs keep vibrancy. Identical
// re-applies are dropped so resize ticks cost nothing.
static bool vmRenderer()
{
    static const bool v = [] {
        if (qgetenv("QT_QUICK_BACKEND") == "software"
                || qgetenv("LIBGL_ALWAYS_SOFTWARE") == "1")
            return true;
        static const QStringList vmDrivers{
            QStringLiteral("vmwgfx"),
            QStringLiteral("bochs-drm"),
            QStringLiteral("virtio-pci"),
            QStringLiteral("simpledrm"),
            QStringLiteral("vboxvideo"), QStringLiteral("qxl"),
            QStringLiteral("cirrus")};
        const QDir drm(QStringLiteral("/sys/class/drm"));
        for (const QString& card : drm.entryList(
                 {QStringLiteral("card[0-9]*")},
                 QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (card.contains(QLatin1Char('-')))
                continue;
            const QString drv = QFileInfo(drm.filePath(
                card + QStringLiteral("/device/driver")))
                .symLinkTarget();
            if (vmDrivers.contains(QFileInfo(drv).fileName()))
                return true;
        }
        return false;
    }();
    return v;
}

bool GlassBlur::available() const
{
#ifdef GLASS_HAVE_KWINDOWSYSTEM
    return !vmRenderer();
#else
    return false;
#endif
}

void GlassBlur::apply(QObject* window, qreal leftWidth,
                      qreal rightWidth, bool enabled)
{
    auto* win = qobject_cast<QWindow*>(window);
    if (!win)
        return;
#ifdef GLASS_HAVE_KWINDOWSYSTEM
    static QHash<QWindow*, bool> cleared;
    static QHash<QWindow*, QRegion> applied;
    if (vmRenderer() || !enabled
            || (leftWidth <= 1 && rightWidth <= 1)) {
        if (!cleared.value(win, false)) {
            KWindowEffects::enableBlurBehind(win, false);
            cleared.insert(win, true);
            applied.remove(win);
            QObject::connect(win, &QObject::destroyed,
                             [win] { cleared.remove(win); });
        }
        return;
    }
    QRegion region;
    const int h = win->height();
    if (leftWidth > 1)
        region += QRect(0, 0, qRound(leftWidth), h);
    if (rightWidth > 1)
        region += QRect(win->width() - qRound(rightWidth), 0,
                        qRound(rightWidth), h);
    if (applied.value(win) == region)
        return;
    if (!applied.contains(win))
        QObject::connect(win, &QObject::destroyed,
                         [win] { applied.remove(win); });
    applied.insert(win, region);
    cleared.insert(win, false);
    KWindowEffects::enableBlurBehind(win, true, region);
#else
    Q_UNUSED(leftWidth)
    Q_UNUSED(rightWidth)
    Q_UNUSED(enabled)
#endif
}

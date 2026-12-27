#include "glassblur.h"
#include <QRegion>
#include <QWindow>
#ifdef GLASS_HAVE_KWINDOWSYSTEM
#include <KWindowEffects>
#endif

GlassBlur::GlassBlur(QObject* parent) : QObject(parent) {}

void GlassBlur::apply(QObject* window, qreal leftWidth,
                      qreal rightWidth, bool enabled)
{
    auto* win = qobject_cast<QWindow*>(window);
    if (!win)
        return;
#ifdef GLASS_HAVE_KWINDOWSYSTEM
    if (!enabled || (leftWidth <= 1 && rightWidth <= 1)) {
        KWindowEffects::enableBlurBehind(win, false);
        return;
    }
    QRegion region;
    const int h = win->height();
    if (leftWidth > 1)
        region += QRect(0, 0, qRound(leftWidth), h);
    if (rightWidth > 1)
        region += QRect(win->width() - qRound(rightWidth), 0,
                        qRound(rightWidth), h);
    KWindowEffects::enableBlurBehind(win, true, region);
#else
    Q_UNUSED(leftWidth)
    Q_UNUSED(rightWidth)
    Q_UNUSED(enabled)
#endif
}

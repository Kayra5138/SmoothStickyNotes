#include "placement.h"

#include <LayerShellQt/Window>
#include <QGuiApplication>
#include <QRegion>
#include <QScreen>

bool Placement::keepOnTop(QWindow *window, const QString &screenName)
{
    if (!window)
        return false;
    for (QScreen *s : QGuiApplication::screens()) {
        if (s->name() == screenName)
            window->setScreen(s);
    }
    auto *layer = LayerShellQt::Window::get(window);
    if (!layer)
        return false;
    layer->setLayer(LayerShellQt::Window::LayerTop);
    layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom
                                                    | LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorRight));
    layer->setExclusiveZone(-1); // over panels' reserved space too, and reserving none
    layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
    layer->setScope(QStringLiteral("smoothstickynotes"));
    return true;
}

void Placement::setInputArea(QWindow *window, const QVariantList &areas)
{
    if (!window)
        return;
    QRegion region;
    for (const QVariant &v : areas) {
        const QRect r = v.toRectF().toAlignedRect();
        if (!r.isEmpty())
            region += r;
    }
    // never "everywhere" by accident: an empty list takes nothing but a pixel
    window->setMask(region.isEmpty() ? QRegion(0, 0, 1, 1) : region);
}

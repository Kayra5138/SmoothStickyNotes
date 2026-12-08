#pragma once

#include <QObject>
#include <QQuickItem>
#include <QVariantList>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

// Moves and resizes a desktop widget's box (the desktop's ItemContainer)
// while the note is dragged by its strip or its corner. Written from C++ so
// the desktop's move animation doesn't trail behind the mouse.
//
// Also puts a window in front of the other windows (keep on top): a
// transparent window over the whole screen, in the shell's top layer (where
// panels live; full-screen windows still cover it), that takes the mouse only
// where the note is.
class Placement : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    Q_INVOKABLE static void move(QQuickItem *box, qreal x, qreal y)
    {
        if (box)
            box->setPosition(QPointF(x, y));
    }
    Q_INVOKABLE static void resize(QQuickItem *box, qreal width, qreal height)
    {
        if (box)
            box->setSize(QSizeF(width, height));
    }
    // Both at once, for a pull on the left or top edge (the far side stays put)
    Q_INVOKABLE static void setGeometry(QQuickItem *box, qreal x, qreal y, qreal width, qreal height)
    {
        if (!box)
            return;
        box->setPosition(QPointF(x, y));
        box->setSize(QSizeF(width, height));
    }

    // Before the window is shown: over the whole of this screen, in front
    Q_INVOKABLE static bool keepOnTop(QWindow *window, const QString &screenName);
    // Where the window takes the mouse (rectangles in window coordinates: the
    // note, and its popups while open); elsewhere clicks go to the windows below
    Q_INVOKABLE static void setInputArea(QWindow *window, const QVariantList &areas);
};

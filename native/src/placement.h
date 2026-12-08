#pragma once

#include <QObject>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

// Moves and resizes a desktop widget's box (the desktop's ItemContainer)
// while the note is dragged by its strip or its corner. Written from C++ so
// the desktop's move animation doesn't trail behind the mouse.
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
};

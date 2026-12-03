#pragma once

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

#include <QQuickTextDocument>
class MarkdownSyntax;

// Light Markdown coloring for the raw text while editing: markers fade back,
// headings and **bold** get weight, `code` gets a fixed-width font, done
// tasks are struck through. Sizes never change, so the text does not jump.
class MarkdownHighlighter : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QQuickTextDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(QColor ink READ ink WRITE setInk NOTIFY colorsChanged)
    Q_PROPERTY(QColor accent READ accent WRITE setAccent NOTIFY colorsChanged)

public:
    explicit MarkdownHighlighter(QObject *parent = nullptr);
    ~MarkdownHighlighter() override;

    QQuickTextDocument *document() const { return m_document; }
    void setDocument(QQuickTextDocument *document);
    QColor ink() const { return m_ink; }
    void setInk(const QColor &c);
    QColor accent() const { return m_accent; }
    void setAccent(const QColor &c);

Q_SIGNALS:
    void documentChanged();
    void colorsChanged();

private:
    void update();

    QPointer<QQuickTextDocument> m_document;
    QPointer<MarkdownSyntax> m_syntax; // owned by the text document
    QColor m_ink = Qt::black;
    QColor m_accent = Qt::blue;
};

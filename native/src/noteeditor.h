#pragma once

#include "mdline.h"

#include <QAbstractListModel>
#include <QColor>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQuickTextDocument>
#include <QSizeF>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QTextBlock;
class QTextCharFormat;
class QTextCursor;
class QTextDocument;
class Look;
class EmbedHandler;

// Things drawn over the text: checkboxes, bullets, numbers, quote bars,
// code backgrounds, attachments. Rows keep their place while only positions
// change, so an attachment's player is not rebuilt on every keystroke.
class Decorations : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS

public:
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void update(const QList<QVariantMap> &items);
    const QList<QVariantMap> &items() const { return m_items; }

private:
    QList<QVariantMap> m_items;
};

// The note editor: one text document, showing the note as it looks.
//
// The document holds only what is visible, with its looks as properties on
// the characters (bold, link…) and on the lines (task, heading…); markers
// never appear, and typing them makes no format. Every change is written back
// as Markdown: an untouched line as it was read, byte for byte, a changed one
// through Md::serialize. Looks are drawn by a highlighter (no undo entries),
// attachments are single object characters sized to the text width.
class NoteEditor : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QQuickTextDocument *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(QString notesFolder READ notesFolder WRITE setNotesFolder NOTIFY notesFolderChanged)
    Q_PROPERTY(qreal textWidth READ textWidth WRITE setTextWidth NOTIFY textWidthChanged)
    Q_PROPERTY(qreal unit READ unit WRITE setUnit NOTIFY unitChanged)
    Q_PROPERTY(QColor ink READ ink WRITE setInk NOTIFY looksChanged)
    Q_PROPERTY(QColor accent READ accent WRITE setAccent NOTIFY looksChanged)
    Q_PROPERTY(Decorations *decorations READ decorations CONSTANT)
    Q_PROPERTY(Decorations *attachments READ attachments CONSTANT)
    // Bumps on every change, for bindings that ask stateAt()
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)

public:
    explicit NoteEditor(QObject *parent = nullptr);
    ~NoteEditor() override;

    QQuickTextDocument *document() const { return m_quickDocument; }
    void setDocument(QQuickTextDocument *document);
    // For tests: a plain QTextDocument
    void setTextDocument(QTextDocument *document);
    QTextDocument *textDocument() const { return m_doc; }

    QString notesFolder() const { return m_notesFolder; }
    void setNotesFolder(const QString &folder);
    qreal textWidth() const { return m_textWidth; }
    void setTextWidth(qreal w);
    qreal unit() const { return m_unit; }
    void setUnit(qreal u);
    QColor ink() const { return m_ink; }
    void setInk(const QColor &c);
    QColor accent() const { return m_accent; }
    void setAccent(const QColor &c);
    Decorations *decorations() { return &m_decorations; }
    Decorations *attachments() { return &m_attachments; }
    int revision() const { return m_revision; }

    // Replaces everything with this Markdown; no undo past it
    Q_INVOKABLE void load(const QString &body);
    // The note as Markdown, as of the last change
    Q_INVOKABLE QString markdown() const { return m_body; }

    // --- commands (positions are the text edit's) --------------------------
    // Bold, italic… on the selection; with none, for what is typed next
    Q_INVOKABLE void toggleFormat(int start, int end, int format);
    // "paragraph", "h1"…"h3", "bullet", "ordered", "task", "quote"
    Q_INVOKABLE void setBlockType(int start, int end, const QString &type);
    // Ctrl+Enter: lines become tasks, or tasks get ticked
    Q_INVOKABLE void toggleTasks(int start, int end);
    Q_INVOKABLE void toggleCheck(int blockNumber);
    Q_INVOKABLE void indent(int start, int end, int delta);
    // Key handling: the new cursor position, or -1 to let the text edit do it
    Q_INVOKABLE int returnPressed(int start, int end, bool shift);
    Q_INVOKABLE int backspacePressed(int start, int end);
    Q_INVOKABLE int deletePressed(int start, int end);
    // True when typing at pos must go through insertText(): a pending format
    // (Ctrl+B with no selection), or the end of a link, which typing must not
    // stretch
    Q_INVOKABLE bool ownsTyping(int pos) const;
    Q_INVOKABLE int insertText(int start, int end, const QString &text);
    // Attachments ("![[name]]") on lines of their own after the cursor's line
    Q_INVOKABLE int insertEmbeds(int pos, const QStringList &embeds);
    // Removes the lines that hold this attachment
    Q_INVOKABLE void removeEmbeds(const QString &target);
    // Looks again for attachments not found so far (one just arrived)
    Q_INVOKABLE void refreshAttachments();
    // Before typing into an attachment's line: a new line below it
    Q_INVOKABLE int lineAfterEmbed(int pos);
    // Url or note name; empty removes the link
    Q_INVOKABLE int setLink(int start, int end, const QString &target);
    Q_INVOKABLE QVariantMap linkAt(int pos) const;
    // {bold, italic, strike, code, highlight, block, quote, link, embed}
    Q_INVOKABLE QVariantMap stateAt(int pos) const;
    Q_INVOKABLE bool isEmbedLine(int pos) const;

    // Md::Format values for QML
    enum FormatFlag { Bold = Md::Bold, Italic = Md::Italic, Strike = Md::Strike, Code = Md::Code, Highlight = Md::Highlight };
    Q_ENUM(FormatFlag)

    // For the embed handler
    QSizeF embedSize(const QString &target, const QString &size);

    // For tests
    Md::Line lineOf(const QTextBlock &block) const;
    QString rewrite() { return serializeBody(); }

Q_SIGNALS:
    void documentChanged();
    void notesFolderChanged();
    void textWidthChanged();
    void unitChanged();
    void looksChanged();
    void revisionChanged();
    // The user changed the note: here it is as Markdown
    void edited(const QString &body);

private:
    void attach();
    void onContentsChange(int pos, int removed, int added);
    void sync();
    void refreshDecorations();
    void scheduleDecorations();
    QString serializeBody();
    QString resolved(const QString &target);

    void insertLine(QTextCursor &c, const Md::Line &line, bool first);
    void setFrame(const QTextBlock &block, const Md::Line &frame);
    QList<QTextBlock> blocksIn(int start, int end) const;
    int formatsAt(int pos) const;
    QTextCharFormat typingFormat(int pos) const;
    int removeEmbedLine(const QTextBlock &block, bool forward);

    QPointer<QQuickTextDocument> m_quickDocument;
    QPointer<QTextDocument> m_doc;
    Look *m_look = nullptr;
    EmbedHandler *m_embeds = nullptr;

    QString m_notesFolder;
    qreal m_textWidth = 300;
    qreal m_unit = 18;
    QColor m_ink = Qt::black;
    QColor m_accent = Qt::blue;

    QString m_body;
    QString m_pendingLoad;     // load() came before the text document did
    bool m_hasPendingLoad = false;
    bool m_crlf = false;
    QHash<QString, QString> m_rawByCanonical; // an untouched line: its text as read

    int m_pendingPos = -1;
    int m_pendingOn = 0;
    int m_pendingOff = 0;

    QHash<QString, QString> m_paths; // embed target → file ("" = not found)
    QHash<QString, QSizeF> m_imageSizes;
    QTimer m_syncTimer;
    QTimer m_decorationTimer;
    QTimer m_missingTimer;
    Decorations m_decorations;
    Decorations m_attachments;
    int m_revision = 0;
};

#include "markdownhighlighter.h"

#include <QFontDatabase>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextDocument>

class MarkdownSyntax : public QSyntaxHighlighter
{
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

    QColor ink;
    QColor accent;

protected:
    void highlightBlock(const QString &text) override
    {
        enum { Normal = 0, InFence = 1 };
        const QString trimmed = text.trimmed();
        const bool fenceLine = trimmed.startsWith(QLatin1String("```")) || trimmed.startsWith(QLatin1String("~~~"));

        if (previousBlockState() == InFence) {
            add(0, text.size(), code());
            if (fenceLine)
                add(0, text.size(), faint());
            setCurrentBlockState(fenceLine ? Normal : InFence);
            return;
        }
        setCurrentBlockState(Normal);
        if (fenceLine) {
            add(0, text.size(), code());
            add(0, text.size(), faint());
            setCurrentBlockState(InFence);
            return;
        }

        static const QRegularExpression heading(QStringLiteral(R"(^(#{1,6})\s)"));
        static const QRegularExpression quote(QStringLiteral(R"(^\s*>)"));
        static const QRegularExpression list(QStringLiteral(R"(^(\s*)([-*+]|\d+[.)])(\s+)(\[(.)\])?)"));

        QRegularExpressionMatch m = heading.match(text);
        if (m.hasMatch()) {
            QTextCharFormat bold;
            bold.setFontWeight(QFont::Bold);
            add(0, text.size(), bold);
            add(0, m.capturedLength(1), faint());
        } else if ((m = quote.match(text)).hasMatch()) {
            QTextCharFormat italic;
            italic.setFontItalic(true);
            add(0, text.size(), italic);
            add(m.capturedEnd() - 1, 1, faint());
        } else if ((m = list.match(text)).hasMatch()) {
            add(m.capturedStart(2), m.capturedLength(2), faint());
            if (m.capturedLength(4) > 0) {
                add(m.capturedStart(4), m.capturedLength(4), faint());
                if (m.captured(5) != QLatin1String(" ")) {
                    QTextCharFormat done = faint();
                    done.setFontStrikeOut(true);
                    add(m.capturedEnd(4), text.size() - m.capturedEnd(4), done);
                }
            }
        }

        inline_(text);
    }

private:
    QTextCharFormat faint() const
    {
        QTextCharFormat f;
        QColor c = ink;
        c.setAlphaF(0.45f);
        f.setForeground(c);
        return f;
    }
    QTextCharFormat code() const
    {
        QTextCharFormat f;
        f.setFontFamilies({QFontDatabase::systemFont(QFontDatabase::FixedFont).family()});
        return f;
    }

    // Adds a format on top of what the range already has
    void add(qsizetype start, qsizetype length, const QTextCharFormat &extra)
    {
        for (qsizetype i = start; i < start + length; ++i) {
            QTextCharFormat f = format(int(i));
            f.merge(extra);
            setFormat(int(i), 1, f);
        }
    }

    // Marks: outer delimiters fade, content gets the style
    void span(const QString &text, const QRegularExpression &re, int markLength, const QTextCharFormat &style)
    {
        auto it = re.globalMatch(text);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            add(m.capturedStart(), m.capturedLength(), style);
            add(m.capturedStart(), markLength, faint());
            add(m.capturedEnd() - markLength, markLength, faint());
        }
    }

    void inline_(const QString &text)
    {
        static const QRegularExpression codeRe(QStringLiteral(R"(`[^`]+`)"));
        static const QRegularExpression boldRe(QStringLiteral(R"((\*\*|__)(?=\S)(.+?)(?<=\S)\1)"));
        static const QRegularExpression italicRe(QStringLiteral(R"((?<![*\w])([*_])(?=[^\s*_])(.+?)(?<=[^\s*_])\1(?![*\w]))"));
        static const QRegularExpression strikeRe(QStringLiteral(R"(~~(?=\S)(.+?)(?<=\S)~~)"));
        static const QRegularExpression wikiRe(QStringLiteral(R"(!?\[\[[^\]]+\]\])"));
        static const QRegularExpression linkRe(QStringLiteral(R"(\[([^\]]*)\]\(([^)\s]*)\))"));
        static const QRegularExpression urlRe(QStringLiteral(R"(\bhttps?://[^\s)>\]]+)"));

        QTextCharFormat bold;
        bold.setFontWeight(QFont::Bold);
        span(text, boldRe, 2, bold);
        QTextCharFormat italic;
        italic.setFontItalic(true);
        span(text, italicRe, 1, italic);
        QTextCharFormat strike;
        strike.setFontStrikeOut(true);
        span(text, strikeRe, 2, strike);

        QTextCharFormat link;
        link.setForeground(accent);
        auto it = wikiRe.globalMatch(text);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            add(m.capturedStart(), m.capturedLength(), link);
        }
        it = linkRe.globalMatch(text);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            add(m.capturedStart(1), m.capturedLength(1), link);
            add(m.capturedStart(2) - 2, m.capturedLength(2) + 3, faint()); // "](url)"
            add(m.capturedStart(), 1, faint());
        }
        it = urlRe.globalMatch(text);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            add(m.capturedStart(), m.capturedLength(), link);
        }
        // last, so code keeps its own look whatever is inside
        it = codeRe.globalMatch(text);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            for (qsizetype i = m.capturedStart(); i < m.capturedEnd(); ++i)
                setFormat(int(i), 1, code());
            add(m.capturedStart(), 1, faint());
            add(m.capturedEnd() - 1, 1, faint());
        }
    }
};

MarkdownHighlighter::MarkdownHighlighter(QObject *parent)
    : QObject(parent)
{
}

MarkdownHighlighter::~MarkdownHighlighter()
{
    delete m_syntax;
}

void MarkdownHighlighter::setDocument(QQuickTextDocument *document)
{
    if (document == m_document)
        return;
    m_document = document;
    delete m_syntax;
    m_syntax = nullptr;
    if (m_document && m_document->textDocument()) {
        // Owned by the text document: it goes away with it
        m_syntax = new MarkdownSyntax(m_document->textDocument());
        update();
    }
    Q_EMIT documentChanged();
}

void MarkdownHighlighter::setInk(const QColor &c)
{
    if (c == m_ink)
        return;
    m_ink = c;
    update();
    Q_EMIT colorsChanged();
}

void MarkdownHighlighter::setAccent(const QColor &c)
{
    if (c == m_accent)
        return;
    m_accent = c;
    update();
    Q_EMIT colorsChanged();
}

void MarkdownHighlighter::update()
{
    if (!m_syntax)
        return;
    m_syntax->ink = m_ink;
    m_syntax->accent = m_accent;
    m_syntax->rehighlight();
}

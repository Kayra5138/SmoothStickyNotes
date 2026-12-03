#include "markdown.h"
#include "vault.h"

#include <QFileInfo>
#include <QUrl>

#include <QRegularExpression>

namespace {

// "- [ ] text", "1. [x] text": indent, marker, space, state, content
const QRegularExpression &taskRe()
{
    static const QRegularExpression re(QStringLiteral(R"(^(\s*)([-*+]|\d+[.)])(\s+)\[(.)\](?:\s+(.*))?$)"));
    return re;
}

// "- text", "2) text": indent, marker, content
const QRegularExpression &listRe()
{
    static const QRegularExpression re(QStringLiteral(R"(^(\s*)([-*+]|\d+[.)])(?:\s+(.*))?$)"));
    return re;
}

const QRegularExpression &headingRe()
{
    static const QRegularExpression re(QStringLiteral(R"(^(#{1,6})(?:\s+(.*?))?(?:\s+#+)?\s*$)"));
    return re;
}

const QRegularExpression &quoteRe()
{
    static const QRegularExpression re(QStringLiteral(R"(^(\s*>\s?)(.*)$)"));
    return re;
}

// "![[photo.png|300]]" or "![alt|300](photo.png)" alone on a line
const QRegularExpression &wikiEmbedRe()
{
    static const QRegularExpression re(QStringLiteral(R"(^\s*!\[\[([^\]|]+)(?:\|([^\]]*))?\]\]\s*$)"));
    return re;
}

const QRegularExpression &mdEmbedRe()
{
    static const QRegularExpression re(QStringLiteral(R"(^\s*!\[([^\]]*)\]\(<?([^)>]+)>?\)\s*$)"));
    return re;
}

// An attachment block, or an empty map (a note embed, a web image: left as text)
QVariantMap embedBlock(const QString &line)
{
    QString target;
    QString size;
    QRegularExpressionMatch m = wikiEmbedRe().match(line);
    if (m.hasMatch()) {
        target = m.captured(1).section(u'#', 0, 0).trimmed();
        size = m.captured(2).trimmed();
    } else if ((m = mdEmbedRe().match(line)).hasMatch()) {
        target = QUrl::fromPercentEncoding(m.captured(2).trimmed().toUtf8());
        if (target.contains(QLatin1String("://")))
            return {};
        size = m.captured(1).section(u'|', 1).trimmed();
    } else {
        return {};
    }
    const QString suffix = QFileInfo(target).suffix().toLower();
    if (suffix.isEmpty() || suffix == QLatin1String("md"))
        return {};
    QVariantMap b;
    b[QStringLiteral("type")] = Vault::kindOf(target);
    b[QStringLiteral("target")] = target;
    b[QStringLiteral("width")] = size.section(u'x', 0, 0).toInt(); // "300" or "300x200"; 0 = natural
    return b;
}

bool isFence(const QString &line)
{
    const QString t = line.trimmed();
    return t.startsWith(QLatin1String("```")) || t.startsWith(QLatin1String("~~~"));
}

// Nesting level from leading whitespace: a tab or up to 4 spaces is one level
int indentLevel(const QString &ws)
{
    int width = 0;
    for (QChar c : ws)
        width += c == u'\t' ? 4 : 1;
    return (width + 3) / 4;
}

QString nextMarker(const QString &marker)
{
    if (marker.size() > 1 || marker.front().isDigit()) {
        const QChar delimiter = marker.back();
        return QString::number(marker.chopped(1).toInt() + 1) + delimiter;
    }
    return marker;
}

struct Line
{
    QString text; // without "\r"
    qsizetype offset;
};

QList<Line> splitLines(const QString &body)
{
    QList<Line> lines;
    qsizetype start = 0;
    while (true) {
        qsizetype end = body.indexOf(u'\n', start);
        const bool last = end < 0;
        if (last)
            end = body.size();
        QString text = body.mid(start, end - start);
        if (text.endsWith(u'\r'))
            text.chop(1);
        lines.append({text, start});
        if (last)
            break;
        start = end + 1;
    }
    return lines;
}

} // namespace

namespace Markdown {

QVariantList blocks(const QString &body)
{
    const QList<Line> lines = splitLines(body);
    QVariantList out;
    bool gap = false;
    bool inFence = false;
    bool afterListItem = false; // the previous line belongs to out.last()
    bool afterQuote = false;    // likewise, for a quote
    QStringList text;
    int textStart = -1;

    auto lineEnd = [&](int i) { return lines[i].offset + lines[i].text.size(); };
    auto add = [&](QVariantMap m, int first, int last) {
        m[QStringLiteral("line")] = first;
        m[QStringLiteral("endLine")] = last;
        m[QStringLiteral("endOffset")] = lineEnd(last);
        m[QStringLiteral("gap")] = gap && !out.isEmpty();
        gap = false;
        out.append(m);
    };
    auto flushText = [&](int lastLine) {
        if (textStart < 0)
            return;
        QVariantMap m;
        m[QStringLiteral("type")] = QStringLiteral("text");
        // A line break in the note is a line break on screen, as in
        // Obsidian; code blocks stay as they are
        QString md;
        bool fence = false;
        for (int k = 0; k < text.size(); ++k) {
            md += text[k];
            if (isFence(text[k]))
                fence = !fence;
            if (k + 1 < text.size())
                md += fence || isFence(text[k + 1]) ? QLatin1String("\n") : QLatin1String("  \n");
        }
        m[QStringLiteral("markdown")] = simplifyWikiLinks(md);
        add(m, textStart, lastLine);
        text.clear();
        textStart = -1;
    };
    auto addText = [&](int i) {
        if (textStart < 0)
            textStart = i;
        text << lines[i].text;
        afterListItem = false;
    };

    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines[i].text;

        if (inFence) {
            addText(i);
            if (isFence(line))
                inFence = false;
            continue;
        }
        const bool continuesQuote = afterQuote;
        afterQuote = false;
        if (isFence(line)) {
            addText(i);
            inFence = true;
            continue;
        }
        if (line.trimmed().isEmpty()) {
            flushText(i - 1);
            gap = true;
            afterListItem = false;
            continue;
        }

        QVariantMap embed = embedBlock(line);
        if (!embed.isEmpty()) {
            flushText(i - 1);
            add(embed, i, i);
            afterListItem = false;
            continue;
        }

        QRegularExpressionMatch m = headingRe().match(line);
        if (m.hasMatch()) {
            flushText(i - 1);
            QVariantMap b;
            b[QStringLiteral("type")] = QStringLiteral("heading");
            b[QStringLiteral("level")] = m.captured(1).size();
            b[QStringLiteral("markdown")] = simplifyWikiLinks(m.captured(2));
            add(b, i, i);
            afterListItem = false;
            continue;
        }

        m = taskRe().match(line);
        if (m.hasMatch()) {
            flushText(i - 1);
            QVariantMap b;
            b[QStringLiteral("type")] = QStringLiteral("task");
            b[QStringLiteral("indent")] = indentLevel(m.captured(1));
            b[QStringLiteral("checked")] = m.captured(4) != QLatin1String(" ");
            b[QStringLiteral("markdown")] = simplifyWikiLinks(m.captured(5));
            add(b, i, i);
            afterListItem = true;
            continue;
        }

        m = listRe().match(line);
        if (m.hasMatch()) {
            flushText(i - 1);
            const QString marker = m.captured(2);
            QVariantMap b;
            b[QStringLiteral("type")] = QStringLiteral("bullet");
            b[QStringLiteral("indent")] = indentLevel(m.captured(1));
            b[QStringLiteral("marker")] = marker.front().isDigit() ? marker : QStringLiteral("•");
            b[QStringLiteral("markdown")] = simplifyWikiLinks(m.captured(3));
            add(b, i, i);
            afterListItem = true;
            continue;
        }

        m = quoteRe().match(line);
        if (m.hasMatch()) {
            flushText(i - 1);
            const QString quoted = simplifyWikiLinks(m.captured(2));
            if (continuesQuote) {
                QVariantMap b = out.last().toMap();
                b[QStringLiteral("markdown")] = b.value(QStringLiteral("markdown")).toString() + QLatin1String("  \n") + quoted;
                b[QStringLiteral("endLine")] = i;
                b[QStringLiteral("endOffset")] = lineEnd(i);
                out.last() = b;
            } else {
                QVariantMap b;
                b[QStringLiteral("type")] = QStringLiteral("quote");
                b[QStringLiteral("markdown")] = quoted;
                add(b, i, i);
            }
            afterListItem = false;
            afterQuote = true;
            continue;
        }

        // An indented line right under a list item continues that item
        if (afterListItem && line.front().isSpace()) {
            QVariantMap b = out.last().toMap();
            b[QStringLiteral("markdown")] = b.value(QStringLiteral("markdown")).toString() + u' ' + simplifyWikiLinks(line.trimmed());
            b[QStringLiteral("endLine")] = i;
            b[QStringLiteral("endOffset")] = lineEnd(i);
            out.last() = b;
            continue;
        }

        addText(i);
    }
    flushText(lines.size() - 1);
    return out;
}

int taskMarkIndex(const QString &line)
{
    const QRegularExpressionMatch m = taskRe().match(line);
    return m.hasMatch() ? int(m.capturedStart(4)) : -1;
}

QString cycleTask(const QString &line)
{
    const int mark = taskMarkIndex(line);
    if (mark >= 0) {
        QString out = line;
        out[mark] = line.at(mark) == u' ' ? u'x' : u' ';
        return out;
    }
    const QRegularExpressionMatch m = listRe().match(line);
    if (m.hasMatch())
        return m.captured(1) + m.captured(2) + QLatin1String(" [ ] ") + m.captured(3);
    qsizetype ws = 0;
    while (ws < line.size() && line.at(ws).isSpace())
        ++ws;
    return line.left(ws) + QLatin1String("- [ ] ") + line.mid(ws);
}

QString toggleTask(const QString &body, int line, bool *ok)
{
    *ok = false;
    const QList<Line> lines = splitLines(body);
    if (line < 0 || line >= lines.size())
        return body;
    const int mark = taskMarkIndex(lines[line].text);
    if (mark < 0)
        return body;
    QString out = body;
    const qsizetype at = lines[line].offset + mark;
    out[at] = out.at(at) == u' ' ? u'x' : u' ';
    *ok = true;
    return out;
}

QVariantMap continuation(const QString &before)
{
    QVariantMap r;
    QRegularExpressionMatch m = taskRe().match(before);
    if (m.hasMatch()) {
        if (m.captured(5).trimmed().isEmpty())
            r[QStringLiteral("remove")] = before.size();
        else
            r[QStringLiteral("insert")] = u'\n' + m.captured(1) + nextMarker(m.captured(2)) + QLatin1String(" [ ] ");
        return r;
    }
    m = listRe().match(before);
    if (m.hasMatch()) {
        if (m.captured(3).trimmed().isEmpty())
            r[QStringLiteral("remove")] = before.size();
        else
            r[QStringLiteral("insert")] = u'\n' + m.captured(1) + nextMarker(m.captured(2)) + u' ';
        return r;
    }
    m = quoteRe().match(before);
    if (m.hasMatch()) {
        if (m.captured(2).trimmed().isEmpty())
            r[QStringLiteral("remove")] = before.size();
        else
            r[QStringLiteral("insert")] = u'\n' + m.captured(1);
        return r;
    }
    return r;
}

QString simplifyWikiLinks(const QString &markdown)
{
    if (!markdown.contains(QLatin1String("[[")))
        return markdown;
    static const QRegularExpression re(QStringLiteral(R"((?<!!)\[\[([^\]|#]*)(?:#([^\]|]*))?(?:\|([^\]]*))?\]\])"));
    QString out;
    qsizetype last = 0;
    auto it = re.globalMatch(markdown);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += QStringView(markdown).mid(last, m.capturedStart() - last);
        QString shown = m.captured(3);
        if (shown.isEmpty())
            shown = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
        out += shown;
        last = m.capturedEnd();
    }
    out += QStringView(markdown).mid(last);
    return out;
}

} // namespace Markdown

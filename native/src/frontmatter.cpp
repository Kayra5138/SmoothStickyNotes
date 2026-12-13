#include "frontmatter.h"

namespace {

// The key of a top-level "key: value" line, or an empty string
QString lineKey(const QString &line)
{
    if (line.isEmpty() || line.front().isSpace() || line.startsWith(u'#') || line.startsWith(u'-'))
        return {};
    const qsizetype colon = line.indexOf(u':');
    if (colon <= 0)
        return {};
    return line.left(colon).trimmed();
}

QString unquote(QString v)
{
    v = v.trimmed();
    if (v.size() >= 2 && ((v.front() == u'"' && v.back() == u'"') || (v.front() == u'\'' && v.back() == u'\'')))
        v = v.mid(1, v.size() - 2);
    return v;
}

} // namespace

NoteText NoteText::parse(const QString &input)
{
    NoteText n;
    QString text = input;
    if (text.startsWith(QChar(0xFEFF))) {
        n.bom = true;
        text.remove(0, 1);
    }

    QString nl;
    if (text.startsWith(QLatin1String("---\r\n")))
        nl = QStringLiteral("\r\n");
    else if (text.startsWith(QLatin1String("---\n")))
        nl = QStringLiteral("\n");
    if (nl.isEmpty()) {
        n.body = text;
        return n;
    }

    // Find the closing "---" line
    qsizetype pos = 3 + nl.size();
    QStringList lines;
    while (pos <= text.size()) {
        qsizetype end = text.indexOf(u'\n', pos);
        const bool last = end < 0;
        if (last)
            end = text.size();
        QString line = text.mid(pos, end - pos);
        if (line.endsWith(u'\r'))
            line.chop(1);
        if (line == QLatin1String("---")) {
            n.hasFrontmatter = true;
            n.newline = nl;
            n.frontLines = lines;
            n.closingNewline = !last;
            n.body = last ? QString() : text.mid(end + 1);
            return n;
        }
        lines << line;
        if (last)
            break;
        pos = end + 1;
    }

    // No closing marker: it is not frontmatter, just text that starts with ---
    n.body = text;
    return n;
}

QString NoteText::serialize() const
{
    QString out;
    if (bom)
        out += QChar(0xFEFF);
    if (hasFrontmatter) {
        out += QLatin1String("---") + newline;
        for (const QString &l : frontLines)
            out += l + newline;
        out += QLatin1String("---");
        if (closingNewline || !body.isEmpty())
            out += newline;
    }
    out += body;
    return out;
}

QString NoteText::value(const QString &key) const
{
    for (const QString &l : frontLines) {
        if (lineKey(l) == key)
            return unquote(l.mid(l.indexOf(u':') + 1));
    }
    return {};
}

void NoteText::setValue(const QString &key, const QString &value)
{
    const QString line = key + QLatin1String(": ") + value;
    for (QString &l : frontLines) {
        if (lineKey(l) == key) {
            l = line;
            return;
        }
    }
    frontLines << line;
    hasFrontmatter = true;
}

void NoteText::removeValue(const QString &key)
{
    for (qsizetype i = 0; i < frontLines.size(); ++i) {
        if (lineKey(frontLines.at(i)) == key) {
            frontLines.removeAt(i);
            return;
        }
    }
}

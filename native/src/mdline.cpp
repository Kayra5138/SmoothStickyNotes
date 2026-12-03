#include "mdline.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>

namespace Md {

namespace {

// --- characters --------------------------------------------------------------

bool isAsciiPunct(QChar c)
{
    static const QString set = QStringLiteral("!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~");
    return c.unicode() < 128 && set.contains(c);
}

bool isWs(QChar c)
{
    return c.isSpace();
}

// Unicode punctuation, as CommonMark's flanking rules mean it
bool isPunct(QChar c)
{
    return c.isPunct() || c.isSymbol();
}

const QRegularExpression &re(const char *pattern)
{
    // One compiled expression per call site
    thread_local QHash<const char *, QRegularExpression> cache;
    auto it = cache.find(pattern);
    if (it == cache.end())
        it = cache.insert(pattern, QRegularExpression(QString::fromUtf8(pattern)));
    return *it;
}

// --- inline parsing ----------------------------------------------------------

struct Tok {
    bool delim = false;
    QList<Span> spans; // a text token
    QChar ch;          // a delimiter run
    int count = 0;
    int orig = 0;
    bool canOpen = false;
    bool canClose = false;
    bool active = true;
    int litFormats = 0; // formats around it, if it ends up as plain text
};

class InlineParser
{
public:
    explicit InlineParser(const QString &text)
        : t(text)
    {
    }

    QList<Span> run()
    {
        const int n = int(t.size());
        int i = 0;
        while (i < n) {
            const QChar c = t[i];
            if (c == u'\\' && i + 1 < n && isAsciiPunct(t[i + 1])) {
                literal(t[i + 1]);
                i += 2;
                continue;
            }
            if (c == u'`' && codeSpan(i))
                continue;
            if ((c == u'[' && t.mid(i, 2) == QLatin1String("[[")) || (c == u'!' && t.mid(i, 3) == QLatin1String("![[") )) {
                if (wikiLink(i))
                    continue;
            }
            if (c == u'<' && angle(i))
                continue;
            if (c == u'!' && i + 1 < n && t[i + 1] == u'[' && inlineImage(i))
                continue;
            if (c == u'[' && bracket(i))
                continue;
            if (c == u'$' && math(i))
                continue;
            if (c == u'%' && i + 1 < n && t[i + 1] == u'%' && pairedVerbatim(i, QStringLiteral("%%")))
                continue;
            if (c == u'^' && i + 1 < n && t[i + 1] == u'[' && footnote(i))
                continue;
            if (c == u'&' && entity(i))
                continue;
            if (c == u'*' || c == u'_' || c == u'~' || c == u'=') {
                delimiterRun(i);
                continue;
            }
            if ((c == u'h' || c == u'H') && bareUrl(i))
                continue;
            literal(c);
            ++i;
        }
        processEmphasis();
        QList<Span> out;
        for (const Tok &tok : std::as_const(toks)) {
            if (tok.delim) {
                if (tok.count > 0) {
                    Span s;
                    s.text = QString(tok.count, tok.ch);
                    s.formats = tok.litFormats;
                    out << s;
                }
            } else {
                out << tok.spans;
            }
        }
        return normalized(out);
    }

private:
    // Formats from open html tags
    int htmlFormats() const
    {
        int f = 0;
        for (auto it = htmlDepth.cbegin(); it != htmlDepth.cend(); ++it)
            if (it.value() > 0)
                f |= it.key();
        return f;
    }

    void literal(QChar c)
    {
        const int f = htmlFormats();
        if (toks.isEmpty() || toks.last().delim || toks.last().spans.size() != 1 || toks.last().spans.first().link != Link::None
            || toks.last().spans.first().verbatim || toks.last().spans.first().formats != f) {
            Tok tok;
            tok.spans << Span{};
            tok.spans.first().formats = f;
            toks << tok;
        }
        toks.last().spans.first().text += c;
    }

    void push(Span s)
    {
        s.formats |= htmlFormats();
        Tok tok;
        tok.spans << s;
        toks << tok;
    }

    void verbatim(int from, int to)
    {
        Span s;
        s.text = t.mid(from, to - from);
        s.verbatim = true;
        push(s);
    }

    bool codeSpan(int &i)
    {
        int n = 0;
        while (i + n < t.size() && t[i + n] == u'`')
            ++n;
        // the closing run must be exactly as long
        int j = i + n;
        while (j < t.size()) {
            if (t[j] != u'`') {
                ++j;
                continue;
            }
            int m = 0;
            while (j + m < t.size() && t[j + m] == u'`')
                ++m;
            if (m == n) {
                QString content = t.mid(i + n, j - (i + n));
                if (content.size() >= 2 && content.front() == u' ' && content.back() == u' ' && !content.trimmed().isEmpty())
                    content = content.mid(1, content.size() - 2);
                Span s;
                s.text = content;
                s.formats = Code;
                push(s);
                i = j + m;
                return true;
            }
            j += m;
        }
        for (int k = 0; k < n; ++k)
            literal(u'`');
        i += n;
        return true;
    }

    bool wikiLink(int &i)
    {
        const bool embed = t[i] == u'!';
        const int open = i + (embed ? 3 : 2);
        const int close = int(t.indexOf(QLatin1String("]]"), open));
        if (close < 0)
            return false;
        const QString inner = t.mid(open, close - open);
        if (inner.isEmpty() || inner.contains(u'[') || inner.contains(u'\n'))
            return false;
        const qsizetype bar = inner.indexOf(u'|');
        Span s;
        s.href = bar < 0 ? inner : inner.left(bar);
        s.text = bar < 0 ? inner : inner.mid(bar + 1);
        if (s.text.isEmpty())
            s.text = s.href;
        s.link = embed ? Link::Embed : Link::Wiki;
        push(s);
        i = close + 2;
        return true;
    }

    bool angle(int &i)
    {
        const QStringView rest = QStringView(t).mid(i);
        QRegularExpressionMatch m = re(R"(^<([A-Za-z][A-Za-z0-9+.-]{1,31}:[^<>\s]*)>)").matchView(rest);
        if (!m.hasMatch())
            m = re(R"(^<([A-Za-z0-9.!#$%&'*+/=?^_`{|}~-]+@[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?(?:\.[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?)*)>)").matchView(rest);
        if (m.hasMatch()) {
            Span s;
            s.text = m.captured(1);
            s.href = m.captured(1);
            s.link = Link::Auto;
            push(s);
            i += int(m.capturedLength());
            return true;
        }
        // simple formatting tags: what the writer falls back to
        m = re(R"(^<(/?)(b|strong|i|em|s|del|strike|mark)>)").matchView(rest);
        if (m.hasMatch()) {
            const QString tag = m.captured(2);
            const int format = (tag == QLatin1String("b") || tag == QLatin1String("strong")) ? Bold
                : (tag == QLatin1String("i") || tag == QLatin1String("em")) ? Italic
                : tag == QLatin1String("mark")                               ? Highlight
                                                                             : Strike;
            int &depth = htmlDepth[format];
            depth = qMax(0, depth + (m.captured(1).isEmpty() ? 1 : -1));
            i += int(m.capturedLength());
            return true;
        }
        // other inline html, comments: kept as they are
        m = re(R"(^(?:<!--.*?-->|</?[A-Za-z][A-Za-z0-9-]*(?:\s[^<>]*)?/?>))").matchView(rest);
        if (m.hasMatch()) {
            verbatim(i, i + int(m.capturedLength()));
            i += int(m.capturedLength());
            return true;
        }
        return false;
    }

    // The ']' closing the '[' at open, or -1
    int matchingBracket(int open) const
    {
        int depth = 0;
        for (int k = open; k < t.size(); ++k) {
            const QChar c = t[k];
            if (c == u'\\') {
                ++k;
                continue;
            }
            if (c == u'`') {
                // a code span hides brackets
                int n = 0;
                while (k + n < t.size() && t[k + n] == u'`')
                    ++n;
                const qsizetype close = t.indexOf(QString(n, u'`'), k + n);
                if (close > 0)
                    k = int(close) + n - 1;
                else
                    k += n - 1;
                continue;
            }
            if (c == u'[')
                ++depth;
            else if (c == u']' && --depth == 0)
                return k;
        }
        return -1;
    }

    // "(dest "title")" right after a ']': its end (one past ')'), or -1
    int destination(int at, QString *href) const
    {
        if (at >= t.size() || t[at] != u'(')
            return -1;
        int k = at + 1;
        int depth = 1;
        while (k < t.size()) {
            const QChar c = t[k];
            if (c == u'\\') {
                k += 2;
                continue;
            }
            if (c == u'<') {
                const qsizetype close = t.indexOf(u'>', k);
                if (close < 0)
                    return -1;
                k = int(close) + 1;
                continue;
            }
            if (c == u'(')
                ++depth;
            else if (c == u')' && --depth == 0)
                break;
            ++k;
        }
        if (k >= t.size())
            return -1;
        *href = t.mid(at + 1, k - at - 1);
        return k + 1;
    }

    bool inlineImage(int &i)
    {
        const int close = matchingBracket(i + 1);
        if (close < 0)
            return false;
        QString href;
        const int end = destination(close + 1, &href);
        if (end < 0)
            return false;
        verbatim(i, end);
        i = end;
        return true;
    }

    bool bracket(int &i)
    {
        // footnote references, and a callout's "[!type]" at the very start
        if (t.mid(i, 2) == QLatin1String("[^") || (i == 0 && t.mid(i, 2) == QLatin1String("[!"))) {
            const qsizetype close = t.indexOf(u']', i);
            if (close > i + 2) {
                int end = int(close) + 1;
                if (t.mid(i, 2) == QLatin1String("[!") && end < t.size() && (t[end] == u'+' || t[end] == u'-'))
                    ++end;
                verbatim(i, end);
                i = end;
                return true;
            }
        }
        const int close = matchingBracket(i);
        if (close < 0)
            return false;
        QString href;
        const int end = destination(close + 1, &href);
        if (end < 0)
            return false;
        QList<Span> inner = InlineParser(t.mid(i + 1, close - i - 1)).run();
        for (Span &s : inner) {
            s.link = Link::Url;
            s.href = href;
        }
        Tok tok;
        tok.spans = inner;
        for (Span &s : tok.spans)
            s.formats |= htmlFormats();
        toks << tok;
        i = end;
        return true;
    }

    bool math(int &i)
    {
        if (i + 1 < t.size() && t[i + 1] == u'$')
            return pairedVerbatim(i, QStringLiteral("$$"));
        if (i + 1 >= t.size() || isWs(t[i + 1]))
            return false;
        for (int j = i + 2; j < t.size(); ++j) {
            if (t[j] == u'\\') {
                ++j;
                continue;
            }
            if (t[j] == u'$' && !isWs(t[j - 1]) && !(j + 1 < t.size() && t[j + 1].isDigit())) {
                verbatim(i, j + 1);
                i = j + 1;
                return true;
            }
        }
        return false;
    }

    bool pairedVerbatim(int &i, const QString &mark)
    {
        const qsizetype close = t.indexOf(mark, i + mark.size());
        if (close < 0)
            return false;
        verbatim(i, int(close) + int(mark.size()));
        i = int(close) + int(mark.size());
        return true;
    }

    bool footnote(int &i)
    {
        const int close = matchingBracket(i + 1);
        if (close < 0)
            return false;
        verbatim(i, close + 1);
        i = close + 1;
        return true;
    }

    bool entity(int &i)
    {
        const QRegularExpressionMatch m = re(R"(^&(?:#[0-9]{1,7}|#[xX][0-9a-fA-F]{1,6}|[A-Za-z][A-Za-z0-9]{1,31});)").matchView(QStringView(t).mid(i));
        if (!m.hasMatch())
            return false;
        verbatim(i, i + int(m.capturedLength()));
        i += int(m.capturedLength());
        return true;
    }

    bool bareUrl(int &i)
    {
        if (i > 0 && (t[i - 1].isLetterOrNumber() || t[i - 1] == u'/'))
            return false;
        const QRegularExpressionMatch m = re(R"(^https?://[^\s<>]+)").matchView(QStringView(t).mid(i));
        if (!m.hasMatch())
            return false;
        QString url = m.captured(0);
        // trailing punctuation belongs to the sentence
        while (!url.isEmpty()) {
            const QChar last = url.back();
            if (QStringLiteral(".,:;!?'\"*_~").contains(last)) {
                url.chop(1);
            } else if (last == u')' && url.count(u'(') < url.count(u')')) {
                url.chop(1);
            } else {
                break;
            }
        }
        if (url.size() <= 8)
            return false;
        Span s;
        s.text = url;
        s.href = url;
        s.link = Link::Bare;
        push(s);
        i += int(url.size());
        return true;
    }

    void delimiterRun(int &i)
    {
        const QChar c = t[i];
        int n = 0;
        while (i + n < t.size() && t[i + n] == c)
            ++n;
        if ((c == u'~' || c == u'=') && n != 2) {
            for (int k = 0; k < n; ++k)
                literal(c);
            i += n;
            return;
        }
        const QChar prev = i > 0 ? t[i - 1] : QChar(u' ');
        const QChar next = i + n < t.size() ? t[i + n] : QChar(u' ');
        const bool left = !isWs(next) && (!isPunct(next) || isWs(prev) || isPunct(prev));
        const bool right = !isWs(prev) && (!isPunct(prev) || isWs(next) || isPunct(next));
        Tok tok;
        tok.delim = true;
        tok.litFormats = htmlFormats();
        tok.ch = c;
        tok.count = tok.orig = n;
        if (c == u'_') {
            tok.canOpen = left && (!right || isPunct(prev));
            tok.canClose = right && (!left || isPunct(next));
        } else {
            tok.canOpen = left;
            tok.canClose = right;
        }
        toks << tok;
        i += n;
    }

    void processEmphasis()
    {
        for (int c = 0; c < toks.size(); ++c) {
            if (!toks[c].delim || !toks[c].active || !toks[c].canClose)
                continue;
            while (toks[c].count > 0) {
                int o = -1;
                for (int k = c - 1; k >= 0; --k) {
                    const Tok &op = toks[k];
                    if (!op.delim || !op.active || op.count == 0 || op.ch != toks[c].ch || !op.canOpen)
                        continue;
                    const bool star = op.ch == u'*' || op.ch == u'_';
                    if (star && (op.canClose || toks[c].canOpen) && (op.orig + toks[c].orig) % 3 == 0
                        && !(op.orig % 3 == 0 && toks[c].orig % 3 == 0))
                        continue;
                    o = k;
                    break;
                }
                if (o < 0)
                    break;
                int use = 2;
                int format = Bold;
                if (toks[c].ch == u'~') {
                    format = Strike;
                } else if (toks[c].ch == u'=') {
                    format = Highlight;
                } else {
                    use = toks[o].count >= 2 && toks[c].count >= 2 ? 2 : 1;
                    format = use == 2 ? Bold : Italic;
                }
                for (int k = o + 1; k < c; ++k) {
                    Tok &mid = toks[k];
                    if (mid.delim) {
                        mid.active = false; // inside a pair: plain text now
                        mid.litFormats |= format;
                    } else {
                        for (Span &s : mid.spans)
                            s.formats |= format;
                    }
                }
                toks[o].count -= use;
                toks[c].count -= use;
            }
        }
    }

    const QString t;
    QList<Tok> toks;
    QHash<int, int> htmlDepth;
};

// --- line structure ----------------------------------------------------------

QString stripCr(const QString &raw)
{
    return raw.endsWith(u'\r') ? raw.chopped(1) : raw;
}

int indentWidth(const QString &ws)
{
    int w = 0;
    for (QChar c : ws)
        w += c == u'\t' ? 4 - (w % 4) : 1;
    return w;
}

Line rawLine(const QString &raw)
{
    Line l;
    l.kind = Kind::Raw;
    Span s;
    s.text = stripCr(raw);
    s.verbatim = true;
    if (!s.text.isEmpty())
        l.spans << s;
    l.raw = raw;
    return l;
}

bool isRule(const QString &text)
{
    return re(R"(^ {0,3}([-*_])(?:[ \t]*\1){2,}[ \t]*$)").match(text).hasMatch();
}

// "![[photo.png|300]]" or "![x|300](photo.png)" alone on its line
bool embedLine(const QString &text, Line *l)
{
    QRegularExpressionMatch m = re(R"(^\s*!\[\[([^\]|#]+)(?:#[^\]|]*)?(?:\|([^\]]*))?\]\]\s*$)").match(text);
    if (m.hasMatch()) {
        l->embedTarget = m.captured(1).trimmed();
        l->embedSize = m.captured(2).trimmed();
        l->embedWiki = true;
    } else if ((m = re(R"(^\s*!\[([^\]]*)\]\(<?([^)>]+)>?\)\s*$)").match(text)).hasMatch()) {
        if (m.captured(2).contains(QLatin1String("://")))
            return false;
        l->embedTarget = QUrl::fromPercentEncoding(m.captured(2).trimmed().toUtf8());
        l->embedSize = m.captured(1).section(u'|', 1).trimmed();
        l->embedWiki = false;
    } else {
        return false;
    }
    const QString suffix = QFileInfo(l->embedTarget).suffix().toLower();
    return !suffix.isEmpty() && suffix != QLatin1String("md");
}

Line structured(const QString &raw, int indentUnit)
{
    Line l;
    l.raw = raw;
    QString text = stripCr(raw);

    if (embedLine(text, &l)) {
        l.kind = Kind::Embed;
        return l;
    }

    QRegularExpressionMatch m = re(R"(^(?: {0,3}>[ \t]?)+)").match(text);
    if (m.hasMatch()) {
        l.quotePrefix = m.captured(0);
        text = text.mid(m.capturedLength());
    }

    if ((m = re(R"(^(#{1,6})(?:[ \t]+|$)(.*?)(?:[ \t]+#+)?[ \t]*$)").match(text)).hasMatch()) {
        l.kind = Kind::Heading;
        l.level = int(m.captured(1).size());
        l.spans = parseInline(m.captured(2));
        return l;
    }

    auto setIndent = [&](const QString &ws) {
        l.indentText = ws;
        const int w = indentWidth(ws);
        l.indent = w == 0 ? 0 : qMax(1, (w + indentUnit - 1) / indentUnit);
    };

    if ((m = re(R"(^([ \t]*)([-*+]|[0-9]{1,9}[.)])[ \t]+\[(.)\](?:[ \t]+|$)(.*)$)").match(text)).hasMatch()) {
        l.kind = Kind::Task;
        setIndent(m.captured(1));
        l.marker = m.captured(2);
        l.checkChar = m.captured(3).front();
        l.checked = l.checkChar != u' ';
        l.spans = parseInline(m.captured(4));
        return l;
    }
    if ((m = re(R"(^([ \t]*)([-*+])(?:[ \t]+|$)(.*)$)").match(text)).hasMatch() && !isRule(text)) {
        l.kind = Kind::Bullet;
        setIndent(m.captured(1));
        l.marker = m.captured(2);
        l.spans = parseInline(m.captured(3));
        return l;
    }
    if ((m = re(R"(^([ \t]*)([0-9]{1,9}[.)])(?:[ \t]+|$)(.*)$)").match(text)).hasMatch()) {
        l.kind = Kind::Ordered;
        setIndent(m.captured(1));
        l.marker = m.captured(2);
        l.spans = parseInline(m.captured(3));
        return l;
    }

    m = re(R"(^([ \t]*)(.*)$)").match(text);
    setIndent(m.captured(1));
    l.spans = parseInline(m.captured(2));
    return l;
}

} // namespace

// --- public ------------------------------------------------------------------

QString Line::visibleText() const
{
    QString s;
    for (const Span &sp : spans)
        s += sp.text;
    return s;
}

int Line::quoteDepth() const
{
    return int(quotePrefix.count(u'>'));
}

QList<Span> parseInline(const QString &text)
{
    return InlineParser(text).run();
}

QList<Line> parse(const QString &body)
{
    const QStringList raws = body.split(u'\n');

    // List indentation step: the smallest space indent of a list item (2 or 4)
    int unit = 4;
    for (const QString &r : raws) {
        const QRegularExpressionMatch m = re(R"(^( +)(?:[-*+]|[0-9]{1,9}[.)])[ \t])").match(r);
        if (m.hasMatch())
            unit = qMin(unit, qMax(2, int(m.capturedLength(1))));
    }

    QList<Line> out;
    out.reserve(raws.size());
    QString fence;          // the open code fence ("```", "~~~~"), if any
    bool inMath = false;    // inside $$ … $$
    bool inComment = false; // inside %% … %%
    bool inHtml = false;    // an html block, until a blank line
    bool prevBlank = true;
    bool prevList = false;

    for (const QString &raw : raws) {
        const QString text = stripCr(raw);
        const QString trimmed = text.trimmed();

        if (!fence.isEmpty()) {
            out << rawLine(raw);
            const QRegularExpressionMatch m = re(R"(^ {0,3}(`{3,}|~{3,})\s*$)").match(text);
            if (m.hasMatch() && m.captured(1).front() == fence.front() && m.captured(1).size() >= fence.size())
                fence.clear();
            continue;
        }
        if (inMath || inComment) {
            out << rawLine(raw);
            if (trimmed.contains(inMath ? QLatin1String("$$") : QLatin1String("%%")))
                inMath = inComment = false;
            continue;
        }
        if (inHtml) {
            out << rawLine(raw);
            if (trimmed.isEmpty())
                inHtml = false;
            prevBlank = trimmed.isEmpty();
            continue;
        }

        QRegularExpressionMatch m = re(R"(^ {0,3}(`{3,}|~{3,}))").match(text);
        if (m.hasMatch() && !(m.captured(1).front() == u'`' && text.mid(m.capturedEnd()).contains(u'`'))) {
            fence = m.captured(1);
            out << rawLine(raw);
            prevBlank = prevList = false;
            continue;
        }
        if (trimmed.startsWith(QLatin1String("$$"))) {
            inMath = !(trimmed.size() > 2 && trimmed.mid(2).contains(QLatin1String("$$")));
            out << rawLine(raw);
            continue;
        }
        if (trimmed.startsWith(QLatin1String("%%")) && !trimmed.mid(2).contains(QLatin1String("%%"))) {
            inComment = true;
            out << rawLine(raw);
            continue;
        }
        const bool tableOrDef = trimmed.startsWith(u'|') || re(R"(^ {0,3}\[[^\]]+\]:)").match(text).hasMatch();
        const bool setext = re(R"(^ {0,3}=+\s*$)").match(text).hasMatch();
        // An html block: a block-level tag, a comment, or a tag alone on its
        // line (CommonMark); "<b>x</b>" at the start is just a paragraph
        bool htmlStart = re(R"(^ {0,3}<!--)").match(text).hasMatch() || re(R"(^ {0,3}</?[A-Za-z][A-Za-z0-9-]*(?:\s[^<>]*)?/?>\s*$)").match(text).hasMatch();
        if (!htmlStart) {
            const QRegularExpressionMatch tag = re(R"(^ {0,3}</?([A-Za-z][A-Za-z0-9]*)(?:[\s/>]|$))").match(text);
            static const QStringList blockTags = {
                QStringLiteral("address"), QStringLiteral("article"), QStringLiteral("aside"), QStringLiteral("blockquote"), QStringLiteral("center"),
                QStringLiteral("details"), QStringLiteral("div"), QStringLiteral("dl"), QStringLiteral("fieldset"), QStringLiteral("figure"),
                QStringLiteral("footer"), QStringLiteral("form"), QStringLiteral("h1"), QStringLiteral("h2"), QStringLiteral("h3"),
                QStringLiteral("h4"), QStringLiteral("h5"), QStringLiteral("h6"), QStringLiteral("header"), QStringLiteral("hr"),
                QStringLiteral("iframe"), QStringLiteral("li"), QStringLiteral("main"), QStringLiteral("nav"), QStringLiteral("ol"),
                QStringLiteral("p"), QStringLiteral("pre"), QStringLiteral("script"), QStringLiteral("section"), QStringLiteral("style"),
                QStringLiteral("summary"), QStringLiteral("table"), QStringLiteral("ul")};
            htmlStart = tag.hasMatch() && blockTags.contains(tag.captured(1).toLower());
        }
        // four spaces or a tab after a blank line, outside a list: a code block
        const bool indentedCode = prevBlank && !prevList && re(R"(^(?: {4}|\t))").match(text).hasMatch() && !trimmed.isEmpty();
        if (tableOrDef || setext || isRule(text) || indentedCode) {
            out << rawLine(raw);
            prevBlank = false;
            continue;
        }
        if (htmlStart) {
            inHtml = true;
            out << rawLine(raw);
            prevBlank = false;
            continue;
        }

        Line l = structured(raw, unit);
        prevBlank = trimmed.isEmpty();
        if (!prevBlank)
            prevList = l.isList() || (prevList && !l.indentText.isEmpty());
        out << l;
    }
    return out;
}

QList<Span> normalized(const QList<Span> &spans)
{
    QList<Span> out;
    for (const Span &s : spans) {
        if (s.text.isEmpty())
            continue;
        if (!out.isEmpty() && out.last().sameLook(s))
            out.last().text += s.text;
        else
            out << s;
    }
    return out;
}

QString linkUrl(const QString &href)
{
    QString h = href.trimmed();
    if (h.startsWith(u'<')) {
        const qsizetype close = h.indexOf(u'>');
        return close > 0 ? h.mid(1, close - 1) : h.mid(1);
    }
    const qsizetype space = h.indexOf(QRegularExpression(QStringLiteral("\\s")));
    return space > 0 ? h.left(space) : h;
}

// --- comparing ---------------------------------------------------------------

namespace {

struct Ch {
    QChar c;
    int formats;
    Link link;
    QString href;
    bool verbatim;
};

QList<Ch> chars(const QList<Span> &spans)
{
    QList<Ch> out;
    for (const Span &s : spans)
        for (QChar c : s.text)
            out << Ch{c, s.formats, s.link, s.href, s.verbatim};
    return out;
}

} // namespace

bool sameLook(const QList<Span> &a, const QList<Span> &b)
{
    QList<Ch> x = chars(a), y = chars(b);
    auto trim = [](QList<Ch> &v) {
        while (!v.isEmpty() && isWs(v.first().c) && v.first().link == Link::None && !v.first().verbatim)
            v.removeFirst();
        while (!v.isEmpty() && isWs(v.last().c) && v.last().link == Link::None && !v.last().verbatim)
            v.removeLast();
    };
    trim(x);
    trim(y);
    if (x.size() != y.size())
        return false;
    // <url> and a bare url look the same
    auto kind = [](Link l) { return l == Link::Auto ? Link::Bare : l; };
    for (int i = 0; i < x.size(); ++i) {
        if (x[i].c != y[i].c || kind(x[i].link) != kind(y[i].link) || x[i].href != y[i].href)
            return false;
        if (!isWs(x[i].c) && (x[i].formats != y[i].formats || x[i].verbatim != y[i].verbatim))
            return false;
    }
    return true;
}

static bool sameFrame(const Line &a, const Line &b)
{
    if (a.kind != b.kind || a.quoteDepth() != b.quoteDepth())
        return false;
    switch (a.kind) {
    case Kind::Heading:
        return a.level == b.level;
    case Kind::Task:
        return a.indent == b.indent && a.checked == b.checked;
    case Kind::Bullet:
        return a.indent == b.indent;
    case Kind::Ordered:
        return a.indent == b.indent && a.marker == b.marker;
    case Kind::Embed:
        return a.embedTarget == b.embedTarget && a.embedSize == b.embedSize;
    case Kind::Paragraph:
        return a.indent == b.indent;
    case Kind::Raw:
        return true;
    }
    return true;
}

bool sameLook(const Line &a, const Line &b)
{
    return sameFrame(a, b) && (a.kind == Kind::Embed || sameLook(a.spans, b.spans));
}

bool identical(const Line &a, const Line &b)
{
    return sameFrame(a, b) && a.marker == b.marker && a.checkChar == b.checkChar && a.indentText == b.indentText
        && a.quotePrefix == b.quotePrefix && a.embedWiki == b.embedWiki && normalized(a.spans) == normalized(b.spans);
}

// --- writing -----------------------------------------------------------------

namespace {

struct Style {
    QString bold = QStringLiteral("**");
    QString italic = QStringLiteral("*");
    bool html = false; // <b>, <i>, <s>, <mark>: when Markdown can't say it
};

const int emphasisMask = Bold | Italic | Strike | Highlight;

QString marks(int format, const Style &st, bool closing)
{
    if (st.html) {
        const char *tag = format == Bold ? "b" : format == Italic ? "i" : format == Strike ? "s" : "mark";
        return QStringLiteral("<%1%2>").arg(closing ? QStringLiteral("/") : QString(), QString::fromLatin1(tag));
    }
    switch (format) {
    case Bold:
        return st.bold;
    case Italic:
        return st.italic;
    case Strike:
        return QStringLiteral("~~");
    case Highlight:
        return QStringLiteral("==");
    }
    return {};
}

// Plain text, escaped so Markdown leaves it alone. `all`: every punctuation.
QString escapeText(const QList<Ch> &cs, int from, int to, const QString &visible, bool all)
{
    QString out;
    const bool manyDollars = visible.count(u'$') > 1;
    for (int i = from; i < to; ++i) {
        const QChar c = cs[i].c;
        const QChar prev = i > 0 ? cs[i - 1].c : QChar();
        const QChar next = i + 1 < cs.size() ? cs[i + 1].c : QChar();
        bool esc = false;
        if (all) {
            esc = isAsciiPunct(c);
        } else {
            switch (c.unicode()) {
            case '\\':
            case '`':
            case '*':
            case '[':
            case ']':
            case '<':
                esc = true;
                break;
            case '_':
                esc = !(prev.isLetterOrNumber() && next.isLetterOrNumber());
                break;
            case '~':
            case '=':
            case '%':
                esc = prev == c || next == c;
                break;
            case '$':
                esc = manyDollars;
                break;
            case '^':
                esc = next == u'[';
                break;
            case '&':
                esc = true;
                break;
            default:
                break;
            }
        }
        if (esc)
            out += u'\\';
        out += c;
    }
    return out;
}

QString codeSpanOf(const QString &content)
{
    int longest = 0, run = 0;
    for (QChar c : content) {
        run = c == u'`' ? run + 1 : 0;
        longest = qMax(longest, run);
    }
    const QString fence(longest + 1, u'`');
    const bool pad = content.startsWith(u'`') || content.endsWith(u'`') || (content.startsWith(u' ') && content.endsWith(u' ') && !content.trimmed().isEmpty());
    return fence + (pad ? QStringLiteral(" ") : QString()) + content + (pad ? QStringLiteral(" ") : QString()) + fence;
}

QString writeInline(const QList<Span> &spans, const Style &st, bool escapeAll);

// One unit of output: a run of plain text, code, a link, or verbatim text
struct Unit {
    int from, to; // in the char list
    enum { Text, Code, LinkRun, Verbatim } type;
};

QString writeInline(const QList<Span> &spans, const Style &st, bool escapeAll)
{
    QList<Ch> cs = chars(normalized(spans));
    const QString visible = [&] {
        QString v;
        for (const Ch &c : cs)
            v += c.c;
        return v;
    }();

    // Emphasis on whitespace only where both sides share it (markers can't
    // sit next to whitespace)
    QList<int> emph(cs.size());
    for (int i = 0; i < cs.size(); ++i)
        emph[i] = cs[i].formats & emphasisMask;
    for (int i = 0; i < cs.size(); ++i) {
        if (!isWs(cs[i].c) || cs[i].verbatim || cs[i].link != Link::None)
            continue;
        int l = i - 1, r = i + 1;
        while (l >= 0 && isWs(cs[l].c) && !cs[l].verbatim)
            --l;
        while (r < cs.size() && isWs(cs[r].c) && !cs[r].verbatim)
            ++r;
        emph[i] = (l >= 0 && r < cs.size()) ? (emph[l] & emph[r]) : 0;
        if (cs[i].formats & Code && (l < 0 || r >= cs.size() || !(cs[l].formats & Code) || !(cs[r].formats & Code)))
            cs[i].formats &= ~Code;
    }

    // Units
    QList<Unit> units;
    for (int i = 0; i < cs.size();) {
        int j = i + 1;
        if (cs[i].link != Link::None) {
            while (j < cs.size() && cs[j].link == cs[i].link && cs[j].href == cs[i].href)
                ++j;
            units << Unit{i, j, Unit::LinkRun};
        } else if (cs[i].verbatim) {
            while (j < cs.size() && cs[j].verbatim && cs[j].link == Link::None && emph[j] == emph[i])
                ++j;
            units << Unit{i, j, Unit::Verbatim};
        } else if (cs[i].formats & Code) {
            while (j < cs.size() && (cs[j].formats & Code) && !cs[j].verbatim && cs[j].link == Link::None && emph[j] == emph[i])
                ++j;
            units << Unit{i, j, Unit::Code};
        } else {
            while (j < cs.size() && cs[j].link == Link::None && !cs[j].verbatim && !(cs[j].formats & Code) && emph[j] == emph[i])
                ++j;
            units << Unit{i, j, Unit::Text};
        }
        i = j;
    }

    QString out;
    QList<int> stack;
    QList<int> wants;
    for (const Unit &u : std::as_const(units)) {
        int want = emphasisMask;
        for (int k = u.from; k < u.to; ++k)
            want &= emph[k];
        wants << want;
    }
    static const int order[] = {Highlight, Strike, Bold, Italic};
    for (int ui = 0; ui < units.size(); ++ui) {
        const Unit &u = units[ui];
        const int want = wants[ui];
        // close what this unit doesn't have (and everything opened after it)
        int keep = 0;
        while (keep < stack.size() && (want & stack[keep]))
            ++keep;
        while (stack.size() > keep)
            out += marks(stack.takeLast(), st, true);
        // open the rest, the one that lasts longest outermost
        QList<int> opening;
        for (int f : order)
            if ((want & f) && !stack.contains(f))
                opening << f;
        auto reach = [&](int f) {
            int r = ui;
            while (r + 1 < units.size() && (wants[r + 1] & f))
                ++r;
            return r;
        };
        std::stable_sort(opening.begin(), opening.end(), [&](int a, int b) { return reach(a) > reach(b); });
        for (int f : std::as_const(opening)) {
            stack << f;
            out += marks(f, st, false);
        }

        switch (u.type) {
        case Unit::Text:
            out += escapeText(cs, u.from, u.to, visible, escapeAll);
            break;
        case Unit::Verbatim:
            for (int k = u.from; k < u.to; ++k)
                out += cs[k].c;
            break;
        case Unit::Code: {
            QString content;
            for (int k = u.from; k < u.to; ++k)
                content += cs[k].c;
            out += codeSpanOf(content);
            break;
        }
        case Unit::LinkRun: {
            QString text;
            QList<Span> inner;
            for (int k = u.from; k < u.to; ++k) {
                text += cs[k].c;
                Span s;
                s.text = cs[k].c;
                s.formats = cs[k].formats & ~want; // what isn't already around the link
                s.verbatim = cs[k].verbatim;
                inner << s;
            }
            const Ch &c = cs[u.from];
            switch (c.link) {
            case Link::Wiki:
            case Link::Embed:
                out += (c.link == Link::Embed ? QStringLiteral("![[") : QStringLiteral("[["));
                out += c.href;
                if (text != c.href)
                    out += u'|' + text;
                out += QStringLiteral("]]");
                break;
            case Link::Auto:
            case Link::Bare:
                if (text == c.href) {
                    // bare only where it reads back as a link on its own
                    const QChar before = u.from > 0 ? cs[u.from - 1].c : QChar(u' ');
                    const QChar after = u.to < cs.size() ? cs[u.to].c : QChar(u' ');
                    const bool standsAlone = !(before.isLetterOrNumber() || before == u'/') && (isWs(after) || QStringLiteral(".,:;!?").contains(after));
                    out += c.link == Link::Bare && standsAlone ? c.href : u'<' + c.href + u'>';
                    break;
                }
                Q_FALLTHROUGH();
            case Link::Url:
            default:
                out += u'[' + writeInline(inner, st, escapeAll) + QStringLiteral("](")
                    + (c.link == Link::Url ? c.href : QString(c.href).replace(u' ', QLatin1String("%20"))) + u')';
                break;
            }
            break;
        }
        }
    }
    while (!stack.isEmpty())
        out += marks(stack.takeLast(), st, true);
    return out;
}

// Escapes what would make the start of a line something else
QString guardLineStart(QString s)
{
    QRegularExpressionMatch m;
    if (re(R"(^#{1,6}(?:\s|$))").match(s).hasMatch() || re(R"(^[>+\-](?:\s|$))").match(s).hasMatch()
        || re(R"(^=+\s*$)").match(s).hasMatch() || isRule(s) || s.startsWith(QLatin1String("~~~"))) {
        return u'\\' + s;
    }
    if ((m = re(R"(^([0-9]{1,9})([.)])(?:\s|$))").match(s)).hasMatch())
        return m.captured(1) + u'\\' + s.mid(m.capturedLength(1));
    return s;
}

QString prefixOf(const Line &l)
{
    const QString indent = l.indentText.isEmpty() ? QString(l.indent, u'\t') : l.indentText;
    switch (l.kind) {
    case Kind::Heading:
        return l.quotePrefix + QString(qBound(1, l.level, 6), u'#') + u' ';
    case Kind::Bullet:
        return l.quotePrefix + indent + (l.marker.isEmpty() ? QStringLiteral("-") : l.marker) + u' ';
    case Kind::Ordered:
        return l.quotePrefix + indent + (l.marker.isEmpty() ? QStringLiteral("1.") : l.marker) + u' ';
    case Kind::Task: {
        const QChar box = l.checked ? (l.checkChar == u' ' ? QChar(u'x') : l.checkChar) : QChar(u' ');
        return l.quotePrefix + indent + (l.marker.isEmpty() ? QStringLiteral("-") : l.marker) + QStringLiteral(" [") + box + QStringLiteral("] ");
    }
    case Kind::Paragraph:
        return l.quotePrefix + indent;
    default:
        return l.quotePrefix;
    }
}

QString assemble(const Line &l, const Style &st, bool escapeAll)
{
    if (l.kind == Kind::Raw)
        return l.visibleText();
    if (l.kind == Kind::Embed) {
        if (l.embedWiki)
            return QStringLiteral("![[") + l.embedTarget + (l.embedSize.isEmpty() ? QString() : u'|' + l.embedSize) + QStringLiteral("]]");
        return QStringLiteral("![") + (l.embedSize.isEmpty() ? QString() : u'|' + l.embedSize) + QStringLiteral("](")
            + QString(l.embedTarget).replace(u' ', QLatin1String("%20")) + u')';
    }
    QString content = writeInline(l.spans, st, escapeAll).trimmed();
    content = guardLineStart(content);
    QString prefix = prefixOf(l);
    if (content.isEmpty() && l.kind == Kind::Paragraph)
        return l.quotePrefix.trimmed().isEmpty() ? QString() : l.quotePrefix.trimmed();
    if (content.isEmpty())
        return prefix;
    return prefix + content;
}

} // namespace

QString serializeInline(const QList<Span> &spans)
{
    const Style styles[] = {{}, {QStringLiteral("**"), QStringLiteral("_")}, {QStringLiteral("__"), QStringLiteral("*")}, {QStringLiteral("__"), QStringLiteral("_")}, {QString(), QString(), true}};
    for (bool all : {false, true}) {
        for (const Style &st : styles) {
            const QString out = writeInline(spans, st, all);
            if (sameLook(parseInline(out), spans))
                return out;
        }
    }
    return writeInline(spans, Style{}, true);
}

QString serialize(const Line &line)
{
    if (line.kind == Kind::Raw)
        return line.visibleText();
    // Reads a written line back the way it will be read in the note: an
    // indented line (nested item, continued text) sits under a list item there
    auto readsBack = [&](const QString &out) {
        const bool continuation = line.indent > 0 && (line.kind == Kind::Paragraph || line.isList());
        const QList<Line> back = parse(continuation ? QStringLiteral("- x\n") + out : out);
        if (back.size() != (continuation ? 2 : 1))
            return false;
        Line b = back.last();
        b.indent = line.indent; // the step between levels depends on the whole note
        return sameLook(b, line);
    };
    const Style styles[] = {{}, {QStringLiteral("**"), QStringLiteral("_")}, {QStringLiteral("__"), QStringLiteral("*")}, {QStringLiteral("__"), QStringLiteral("_")}, {QString(), QString(), true}};
    for (bool all : {false, true}) {
        for (const Style &st : styles) {
            const QString out = assemble(line, st, all);
            if (readsBack(out))
                return out;
        }
    }
    qWarning("StickyNotes: could not write a line so it reads back the same; writing the closest form");
    return assemble(line, Style{}, true);
}

} // namespace Md

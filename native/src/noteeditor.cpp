#include "noteeditor.h"
#include "vault.h"

#include <QAbstractTextDocumentLayout>
#include <QFontDatabase>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextObjectInterface>

namespace {

// What a character is (stored in the document, so undo covers it)
enum CharProp {
    PBold = QTextFormat::UserProperty + 1,
    PItalic,
    PStrike,
    PCode,
    PHighlight,
    PLink,     // Md::Link
    PHref,
    PVerbatim,
    PEmbedTarget,
    PEmbedSize,
    PEmbedWiki,
};

// What a line is
enum BlockProp {
    BKind = QTextFormat::UserProperty + 40, // Md::Kind
    BLevel,
    BIndent,
    BIndentText,
    BQuote,
    BMarker,
    BChecked,
    BCheckChar,
};

const int EmbedObject = QTextFormat::UserObject + 7;
const QChar ObjectChar = QChar::ObjectReplacementCharacter;

struct FormatProp {
    int format;
    int prop;
};
const FormatProp formatProps[] = {{Md::Bold, PBold}, {Md::Italic, PItalic}, {Md::Strike, PStrike}, {Md::Code, PCode}, {Md::Highlight, PHighlight}};

int propOf(int format)
{
    for (const FormatProp &fp : formatProps)
        if (fp.format == format)
            return fp.prop;
    return 0;
}

int formatsOf(const QTextCharFormat &f)
{
    int out = 0;
    for (const FormatProp &fp : formatProps)
        if (f.boolProperty(fp.prop))
            out |= fp.format;
    return out;
}

QTextCharFormat charFormatOf(const Md::Span &s)
{
    QTextCharFormat f;
    for (const FormatProp &fp : formatProps)
        if (s.formats & fp.format)
            f.setProperty(fp.prop, true);
    if (s.link != Md::Link::None) {
        f.setProperty(PLink, int(s.link));
        f.setProperty(PHref, s.href);
    }
    if (s.verbatim)
        f.setProperty(PVerbatim, true);
    return f;
}

QTextCharFormat embedFormat(const Md::Line &l)
{
    QTextCharFormat f;
    f.setObjectType(EmbedObject);
    f.setProperty(PEmbedTarget, l.embedTarget);
    f.setProperty(PEmbedSize, l.embedSize);
    f.setProperty(PEmbedWiki, l.embedWiki);
    return f;
}

// A plain character's format: no object, nothing from a link
QTextCharFormat plainOf(QTextCharFormat f)
{
    if (f.objectType() != QTextFormat::NoObject) {
        f = QTextCharFormat();
    }
    f.clearProperty(PEmbedTarget);
    f.clearProperty(PEmbedSize);
    f.clearProperty(PEmbedWiki);
    return f;
}

Md::Line frameOf(const QTextBlock &b)
{
    const QTextBlockFormat bf = b.blockFormat();
    Md::Line l;
    l.kind = Md::Kind(bf.intProperty(BKind));
    l.level = bf.intProperty(BLevel);
    l.indent = bf.intProperty(BIndent);
    l.indentText = bf.stringProperty(BIndentText);
    l.quotePrefix = bf.stringProperty(BQuote);
    l.marker = bf.stringProperty(BMarker);
    l.checked = bf.boolProperty(BChecked);
    const int cc = bf.intProperty(BCheckChar);
    l.checkChar = cc ? QChar(cc) : QChar(u' ');
    return l;
}

bool isEmbedBlock(const QTextBlock &b)
{
    return b.isValid() && Md::Kind(b.blockFormat().intProperty(BKind)) == Md::Kind::Embed && b.text() == QString(ObjectChar);
}

QString nextMarker(const QString &marker)
{
    if (marker.isEmpty() || !marker.front().isDigit())
        return marker;
    return QString::number(marker.chopped(1).toInt() + 1) + marker.back();
}

// "> > " → "> "
QString lessQuote(const QString &prefix)
{
    const qsizetype last = prefix.lastIndexOf(u'>');
    return last <= 0 ? QString() : prefix.left(last).trimmed().isEmpty() ? QString() : prefix.left(last);
}

bool hasScheme(const QString &t)
{
    return t.contains(QLatin1String("://")) || t.startsWith(QLatin1String("mailto:"), Qt::CaseInsensitive);
}

// "jukeboxandroid.github.io", "kde.org/plasma": a web address without its https://
bool looksLikeDomain(const QString &t)
{
    static const QRegularExpression domain(QStringLiteral(R"(^(?:www\.)?[A-Za-z0-9](?:[A-Za-z0-9-]*[A-Za-z0-9])?(?:\.[A-Za-z0-9](?:[A-Za-z0-9-]*[A-Za-z0-9])?)*\.[A-Za-z]{2,24}(?::[0-9]{1,5})?(?:[/?#]\S*)?$)"));
    return domain.match(t).hasMatch();
}

} // namespace

// --- looks: drawn, not stored --------------------------------------------------

class Look : public QSyntaxHighlighter
{
public:
    Look(QTextDocument *doc)
        : QSyntaxHighlighter(doc)
    {
    }
    QColor ink = Qt::black;
    QColor accent = Qt::blue;

protected:
    void highlightBlock(const QString &) override
    {
        const QTextBlock b = currentBlock();
        const Md::Line frame = frameOf(b);
        const QFont base = document()->defaultFont();
        const qreal pt = base.pointSizeF() > 0 ? base.pointSizeF() : 10;
        const QString mono = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
        auto alpha = [](QColor c, qreal a) {
            c.setAlphaF(float(a));
            return c;
        };
        const bool lightInk = ink.lightnessF() > 0.5;

        QTextCharFormat line;
        switch (frame.kind) {
        case Md::Kind::Heading: {
            static const qreal sizes[] = {1.55, 1.3, 1.15, 1.05, 1.0, 1.0};
            line.setFontPointSize(pt * sizes[qBound(0, frame.level - 1, 5)]);
            line.setFontWeight(QFont::DemiBold);
            break;
        }
        case Md::Kind::Raw:
            line.setFontFamilies({mono});
            line.setForeground(alpha(ink, 0.8));
            break;
        default:
            break;
        }
        if (frame.kind == Md::Kind::Task && frame.checked) {
            line.setFontStrikeOut(true);
            line.setForeground(alpha(ink, 0.5));
        } else if (frame.isQuote() && frame.kind != Md::Kind::Raw) {
            line.setForeground(alpha(ink, 0.8));
        }

        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            if (!fr.isValid())
                continue;
            const QTextCharFormat cf = fr.charFormat();
            QTextCharFormat v = line;
            if (cf.boolProperty(PBold))
                v.setFontWeight(QFont::Bold);
            if (cf.boolProperty(PItalic))
                v.setFontItalic(true);
            if (cf.boolProperty(PStrike))
                v.setFontStrikeOut(true);
            if (cf.boolProperty(PCode)) {
                v.setFontFamilies({mono});
                v.setBackground(alpha(ink, 0.09));
            }
            if (cf.boolProperty(PHighlight))
                v.setBackground(lightInk ? QColor(255, 200, 0, 90) : QColor(255, 196, 0, 150));
            if (cf.intProperty(PLink))
                v.setForeground(accent);
            if (cf.boolProperty(PVerbatim) && frame.kind != Md::Kind::Raw)
                v.setForeground(alpha(ink, 0.55));
            setFormat(fr.position() - b.position(), fr.length(), v);
        }
    }
};

// --- attachments: one object character, sized to the text width ----------------

class EmbedHandler : public QObject, public QTextObjectInterface
{
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    explicit EmbedHandler(NoteEditor *editor)
        : QObject(editor)
        , m_editor(editor)
    {
    }
    QSizeF intrinsicSize(QTextDocument *, int, const QTextFormat &f) override
    {
        return m_editor->embedSize(f.stringProperty(PEmbedTarget), f.stringProperty(PEmbedSize));
    }
    // Drawn by QML over the text
    void drawObject(QPainter *, const QRectF &, QTextDocument *, int, const QTextFormat &) override
    {
    }

private:
    NoteEditor *m_editor;
};

// --- decorations -------------------------------------------------------------

namespace {
const QList<QByteArray> decorationRoles = {"key", "kind", "x", "y", "width", "height", "checked", "label", "block",
                                           "target", "path", "embedKind", "position"};
}

int Decorations::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant Decorations::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size())
        return {};
    const int r = role - Qt::UserRole;
    if (r < 0 || r >= decorationRoles.size())
        return {};
    return m_items[index.row()].value(QString::fromLatin1(decorationRoles[r]));
}

QHash<int, QByteArray> Decorations::roleNames() const
{
    QHash<int, QByteArray> names;
    for (int i = 0; i < decorationRoles.size(); ++i)
        names.insert(Qt::UserRole + i, decorationRoles[i]);
    return names;
}

void Decorations::update(const QList<QVariantMap> &items)
{
    bool sameRows = items.size() == m_items.size();
    for (int i = 0; sameRows && i < items.size(); ++i)
        sameRows = items[i].value(QStringLiteral("key")) == m_items[i].value(QStringLiteral("key"));
    if (!sameRows) {
        beginResetModel();
        m_items = items;
        endResetModel();
        return;
    }
    for (int i = 0; i < items.size(); ++i) {
        if (items[i] != m_items[i]) {
            m_items[i] = items[i];
            Q_EMIT dataChanged(index(i), index(i));
        }
    }
}

// --- the editor --------------------------------------------------------------

namespace {
// A block's last written form, so unchanged lines aren't written again
struct LineCache : QTextBlockUserData {
    Md::Line line;
    QString canonical;
};
} // namespace

NoteEditor::NoteEditor(QObject *parent)
    : QObject(parent)
{
    m_syncTimer.setSingleShot(true);
    m_syncTimer.setInterval(0);
    connect(&m_syncTimer, &QTimer::timeout, this, &NoteEditor::sync);
    m_decorationTimer.setSingleShot(true);
    m_decorationTimer.setInterval(0);
    connect(&m_decorationTimer, &QTimer::timeout, this, &NoteEditor::refreshDecorations);
    // A note often syncs before its attachments: look for missing ones again
    m_missingTimer.setInterval(3000);
    connect(&m_missingTimer, &QTimer::timeout, this, [this] {
        bool found = false;
        for (auto it = m_paths.begin(); it != m_paths.end(); ++it) {
            if (it.value().isEmpty()) {
                it.value() = Vault::resolve(it.key(), m_notesFolder);
                found = found || !it.value().isEmpty();
            }
        }
        if (found && m_doc)
            m_doc->markContentsDirty(0, m_doc->characterCount());
        bool missing = false;
        for (const QString &p : std::as_const(m_paths))
            missing = missing || p.isEmpty();
        if (!missing)
            m_missingTimer.stop();
    });
}

NoteEditor::~NoteEditor() = default;

void NoteEditor::setDocument(QQuickTextDocument *document)
{
    if (document == m_quickDocument)
        return;
    m_quickDocument = document;
    setTextDocument(document ? document->textDocument() : nullptr);
    Q_EMIT documentChanged();
}

void NoteEditor::setTextDocument(QTextDocument *doc)
{
    if (doc == m_doc)
        return;
    if (m_doc)
        m_doc->disconnect(this);
    m_doc = doc;
    m_look = nullptr;
    if (m_doc) {
        attach();
        if (m_hasPendingLoad)
            load(m_pendingLoad);
    }
}

void NoteEditor::attach()
{
    m_look = new Look(m_doc);
    m_look->ink = m_ink;
    m_look->accent = m_accent;
    if (!m_embeds)
        m_embeds = new EmbedHandler(this);
    m_doc->documentLayout()->registerHandler(EmbedObject, m_embeds);
    m_doc->setUndoRedoEnabled(true);
    connect(m_doc, &QTextDocument::contentsChange, this, &NoteEditor::onContentsChange);
    connect(m_doc->documentLayout(), &QAbstractTextDocumentLayout::update, this, &NoteEditor::scheduleDecorations);
    connect(m_doc->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, &NoteEditor::scheduleDecorations);
}

void NoteEditor::setNotesFolder(const QString &folder)
{
    if (folder == m_notesFolder)
        return;
    m_notesFolder = folder;
    m_paths.clear();
    if (m_doc)
        m_doc->markContentsDirty(0, m_doc->characterCount());
    Q_EMIT notesFolderChanged();
}

void NoteEditor::setTextWidth(qreal w)
{
    if (qFuzzyCompare(w, m_textWidth))
        return;
    m_textWidth = w;
    // attachments follow the width
    if (m_doc)
        m_doc->markContentsDirty(0, m_doc->characterCount());
    Q_EMIT textWidthChanged();
}

void NoteEditor::setUnit(qreal u)
{
    if (qFuzzyCompare(u, m_unit))
        return;
    m_unit = u;
    if (m_doc && !m_body.isNull())
        load(m_body); // margins are measured in it
    Q_EMIT unitChanged();
}

void NoteEditor::setInk(const QColor &c)
{
    if (c == m_ink)
        return;
    m_ink = c;
    if (m_look) {
        m_look->ink = c;
        m_look->rehighlight();
    }
    Q_EMIT looksChanged();
}

void NoteEditor::setAccent(const QColor &c)
{
    if (c == m_accent)
        return;
    m_accent = c;
    if (m_look) {
        m_look->accent = c;
        m_look->rehighlight();
    }
    Q_EMIT looksChanged();
}

// --- line frames ---------------------------------------------------------------

namespace {
struct Metrics {
    qreal quoteStep, indentStep, markerWidth, codePad;
};
Metrics metrics(qreal unit)
{
    return {qRound(unit * 0.9) * 1.0, qRound(unit * 1.2) * 1.0, qRound(unit * 1.3) * 1.0, qRound(unit * 0.4) * 1.0};
}
} // namespace

static QTextBlockFormat frameFormat(const Md::Line &l, qreal unit)
{
    const Metrics m = metrics(unit);
    QTextBlockFormat bf;
    bf.setProperty(BKind, int(l.kind));
    if (l.level)
        bf.setProperty(BLevel, l.level);
    if (l.indent)
        bf.setProperty(BIndent, l.indent);
    if (!l.indentText.isEmpty())
        bf.setProperty(BIndentText, l.indentText);
    if (!l.quotePrefix.isEmpty())
        bf.setProperty(BQuote, l.quotePrefix);
    if (!l.marker.isEmpty())
        bf.setProperty(BMarker, l.marker);
    if (l.checked)
        bf.setProperty(BChecked, true);
    if (l.checkChar != u' ')
        bf.setProperty(BCheckChar, int(l.checkChar.unicode()));

    qreal left = l.quoteDepth() * m.quoteStep + l.indent * m.indentStep;
    if (l.isList())
        left += m.markerWidth;
    if (l.kind == Md::Kind::Raw)
        left += m.codePad;
    bf.setLeftMargin(left);
    if (l.kind == Md::Kind::Heading)
        bf.setTopMargin(qRound(unit * 0.35));
    return bf;
}

void NoteEditor::insertLine(QTextCursor &c, const Md::Line &line, bool first)
{
    const QTextBlockFormat bf = frameFormat(line, m_unit);
    if (first) {
        c.setBlockFormat(bf);
        c.setBlockCharFormat(QTextCharFormat());
    } else {
        c.insertBlock(bf, QTextCharFormat());
    }
    if (line.kind == Md::Kind::Embed) {
        c.insertText(QString(ObjectChar), embedFormat(line));
        return;
    }
    if (line.kind == Md::Kind::Raw) {
        QTextCharFormat v;
        v.setProperty(PVerbatim, true);
        c.insertText(line.visibleText(), v);
        return;
    }
    for (const Md::Span &s : line.spans)
        c.insertText(s.text, charFormatOf(s));
}

void NoteEditor::setFrame(const QTextBlock &block, const Md::Line &frame)
{
    QTextCursor c(block);
    c.setBlockFormat(frameFormat(frame, m_unit));
}

Md::Line NoteEditor::lineOf(const QTextBlock &b) const
{
    Md::Line l = frameOf(b);
    if (l.kind == Md::Kind::Embed) {
        if (b.text() == QString(ObjectChar)) {
            const QTextCharFormat f = b.begin().fragment().charFormat();
            l.embedTarget = f.stringProperty(PEmbedTarget);
            l.embedSize = f.stringProperty(PEmbedSize);
            l.embedWiki = !f.hasProperty(PEmbedWiki) || f.boolProperty(PEmbedWiki);
            return l;
        }
        l.kind = Md::Kind::Paragraph; // text got into it: an ordinary line now
    }
    if (l.kind == Md::Kind::Raw) {
        Md::Span s;
        s.text = b.text();
        s.verbatim = true;
        if (!s.text.isEmpty())
            l.spans << s;
        return l;
    }
    for (auto it = b.begin(); !it.atEnd(); ++it) {
        const QTextFragment fr = it.fragment();
        if (!fr.isValid())
            continue;
        const QTextCharFormat f = fr.charFormat();
        const QString text = fr.text();
        if (f.objectType() == EmbedObject) {
            // an attachment within text: a link to it
            for (qsizetype k = 0; k < text.size(); ++k) {
                Md::Span s;
                s.text = s.href = f.stringProperty(PEmbedTarget);
                s.link = Md::Link::Embed;
                l.spans << s;
            }
            continue;
        }
        Md::Span s;
        s.text = text;
        s.formats = formatsOf(f);
        s.link = Md::Link(f.intProperty(PLink));
        if (s.link != Md::Link::None)
            s.href = f.stringProperty(PHref);
        s.verbatim = f.boolProperty(PVerbatim);
        l.spans << s;
    }
    l.spans = Md::normalized(l.spans);
    return l;
}

// --- loading and writing -----------------------------------------------------

void NoteEditor::load(const QString &body)
{
    if (!m_doc) {
        // the text edit isn't wired up yet: load as soon as it is
        m_pendingLoad = body;
        m_hasPendingLoad = true;
        m_body = body;
        return;
    }
    m_hasPendingLoad = false;
    const QList<Md::Line> lines = Md::parse(body);
    m_rawByCanonical.clear();
    int withCr = 0;
    for (const Md::Line &l : lines) {
        m_rawByCanonical.insert(l.kind == Md::Kind::Raw ? l.visibleText() : Md::serialize(l), l.raw);
        if (l.raw.endsWith(u'\r'))
            ++withCr;
    }
    m_crlf = withCr > 0 && withCr >= lines.size() - 1;

    m_pendingPos = -1;
    m_doc->clear();
    QTextCursor c(m_doc);
    c.beginEditBlock();
    for (int i = 0; i < lines.size(); ++i)
        insertLine(c, lines[i], i == 0);
    c.endEditBlock();
    m_doc->clearUndoRedoStacks();
    m_body = body;
    m_syncTimer.stop();
    ++m_revision;
    Q_EMIT revisionChanged();
    scheduleDecorations();
}

QString NoteEditor::serializeBody()
{
    QStringList out;
    for (QTextBlock b = m_doc->begin(); b.isValid(); b = b.next()) {
        const Md::Line l = lineOf(b);
        auto *cache = static_cast<LineCache *>(b.userData());
        if (!cache || !Md::identical(cache->line, l) || cache->line.kind != l.kind) {
            if (!cache) {
                cache = new LineCache;
                b.setUserData(cache);
            }
            cache->line = l;
            cache->canonical = l.kind == Md::Kind::Raw ? l.visibleText() : Md::serialize(l);
        }
        const auto raw = m_rawByCanonical.constFind(cache->canonical);
        out << (raw != m_rawByCanonical.cend() ? *raw : cache->canonical + (m_crlf ? QStringLiteral("\r") : QString()));
    }
    return out.join(u'\n');
}

void NoteEditor::onContentsChange(int, int, int)
{
    m_syncTimer.start();
}

void NoteEditor::sync()
{
    if (!m_doc)
        return;
    const QString body = serializeBody();
    ++m_revision;
    Q_EMIT revisionChanged();
    if (body != m_body) {
        m_body = body;
        Q_EMIT edited(body);
    }
}

// --- attachments ---------------------------------------------------------------

QString NoteEditor::resolved(const QString &target)
{
    auto it = m_paths.constFind(target);
    if (it != m_paths.cend())
        return *it;
    const QString path = Vault::resolve(target, m_notesFolder);
    m_paths.insert(target, path);
    if (path.isEmpty() && !m_missingTimer.isActive())
        m_missingTimer.start();
    return path;
}

QSizeF NoteEditor::embedSize(const QString &target, const QString &size)
{
    const qreal avail = qMax(60.0, m_textWidth - 2);
    const QString path = resolved(target);
    const QString kind = Vault::kindOf(target);
    const qreal row = qRound(m_unit * 1.6);
    if (path.isEmpty())
        return {avail, qRound(m_unit * 1.3) * 1.0};
    if (kind == QLatin1String("image")) {
        auto it = m_imageSizes.constFind(path);
        if (it == m_imageSizes.cend())
            it = m_imageSizes.insert(path, QSizeF(Vault::imageSize(path)));
        const QSizeF natural = *it;
        if (natural.isEmpty())
            return {avail, qRound(m_unit * 1.3) * 1.0};
        const qreal asked = size.section(u'x', 0, 0).toDouble();
        const qreal w = qMin(avail, asked > 0 ? asked : natural.width());
        return {w, qRound(w * natural.height() / natural.width()) * 1.0};
    }
    if (kind == QLatin1String("audio"))
        return {avail, row};
    return {avail, qRound(m_unit * 1.5) * 1.0};
}

int NoteEditor::insertEmbeds(int pos, const QStringList &embeds)
{
    if (!m_doc || embeds.isEmpty())
        return pos;
    QTextBlock b = m_doc->findBlock(pos);
    const bool replaceEmpty = b.length() <= 1 && frameOf(b).kind == Md::Kind::Paragraph;
    QTextCursor c(m_doc);
    c.setPosition(b.position() + b.length() - 1);
    c.beginEditBlock();
    bool first = true;
    for (const QString &e : embeds) {
        const QList<Md::Line> parsed = Md::parse(e);
        if (parsed.isEmpty())
            continue;
        const Md::Line l = parsed.first();
        if (first && replaceEmpty) {
            c.setBlockFormat(frameFormat(l, m_unit));
            if (l.kind == Md::Kind::Embed)
                c.insertText(QString(ObjectChar), embedFormat(l));
            else
                for (const Md::Span &s : l.spans)
                    c.insertText(s.text, charFormatOf(s));
        } else {
            insertLine(c, l, false);
        }
        first = false;
    }
    c.endEditBlock();
    return c.position();
}

void NoteEditor::removeEmbeds(const QString &target)
{
    if (!m_doc)
        return;
    for (QTextBlock b = m_doc->lastBlock(); b.isValid();) {
        const QTextBlock prev = b.previous();
        if (isEmbedBlock(b) && b.begin().fragment().charFormat().stringProperty(PEmbedTarget) == target)
            removeEmbedLine(b, false);
        b = prev;
    }
}

void NoteEditor::refreshAttachments()
{
    for (auto it = m_paths.begin(); it != m_paths.end();) {
        if (it.value().isEmpty())
            it = m_paths.erase(it);
        else
            ++it;
    }
    if (m_doc)
        m_doc->markContentsDirty(0, m_doc->characterCount());
    scheduleDecorations();
}

int NoteEditor::lineAfterEmbed(int pos)
{
    if (!m_doc)
        return pos;
    const QTextBlock b = m_doc->findBlock(pos);
    if (!isEmbedBlock(b))
        return pos;
    Md::Line next;
    next.quotePrefix = frameOf(b).quotePrefix;
    QTextCursor c(m_doc);
    c.setPosition(b.position() + b.length() - 1);
    c.insertBlock(frameFormat(next, m_unit), QTextCharFormat());
    return c.position();
}

bool NoteEditor::isEmbedLine(int pos) const
{
    return m_doc && isEmbedBlock(m_doc->findBlock(pos));
}

int NoteEditor::removeEmbedLine(const QTextBlock &b, bool forward)
{
    QTextCursor c(m_doc);
    c.beginEditBlock();
    const QTextBlock prev = b.previous();
    const QTextBlock next = b.next();
    int caret;
    if (prev.isValid() && (!forward || !next.isValid())) {
        // take the line with the break before it
        c.setPosition(prev.position() + prev.length() - 1);
        c.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        caret = c.position();
    } else if (next.isValid()) {
        const QTextBlockFormat keep = next.blockFormat();
        const QTextCharFormat keepChar = next.charFormat();
        c.setPosition(b.position());
        c.setPosition(next.position(), QTextCursor::KeepAnchor);
        c.removeSelectedText();
        c.setBlockFormat(keep);
        c.setBlockCharFormat(keepChar);
        caret = c.position();
    } else {
        c.setPosition(b.position());
        c.setPosition(b.position() + 1, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        c.setBlockFormat(frameFormat(Md::Line(), m_unit));
        caret = c.position();
    }
    c.endEditBlock();
    return caret;
}

// --- keys ----------------------------------------------------------------------

int NoteEditor::returnPressed(int start, int end, bool shift)
{
    if (!m_doc)
        return -1;
    QTextCursor c(m_doc);
    c.setPosition(qMin(start, end));
    c.setPosition(qMax(start, end), QTextCursor::KeepAnchor);
    c.beginEditBlock();
    c.removeSelectedText();
    const QTextBlock b = c.block();
    const Md::Line frame = frameOf(b);
    const bool empty = b.length() <= 1;
    const bool atStart = c.position() == b.position();
    const bool atEnd = c.position() == b.position() + b.length() - 1;
    const QTextCharFormat typing = plainOf(c.charFormat());

    if (isEmbedBlock(b)) {
        Md::Line next;
        next.quotePrefix = frame.quotePrefix;
        c.setPosition(b.position() + b.length() - 1);
        c.insertBlock(frameFormat(next, m_unit), QTextCharFormat());
        c.endEditBlock();
        return c.position();
    }
    if (shift) {
        // a new line without a new item: text that continues the item
        Md::Line next;
        next.quotePrefix = frame.quotePrefix;
        next.indent = frame.isList() ? frame.indent + 1 : frame.indent;
        c.insertBlock(frameFormat(next, m_unit), typing);
        c.endEditBlock();
        return c.position();
    }
    if (empty && (frame.isList() || frame.kind == Md::Kind::Heading || frame.isQuote() || frame.indent > 0)) {
        // Enter on an empty item ends it: out one level, then out of the list
        Md::Line f = frame;
        f.indentText.clear();
        if (frame.isList() && frame.indent > 0) {
            f.indent -= 1;
        } else if (frame.isList() || frame.kind == Md::Kind::Heading) {
            f = Md::Line();
            f.quotePrefix = frame.quotePrefix;
        } else if (frame.isQuote()) {
            f.quotePrefix = lessQuote(frame.quotePrefix);
        } else {
            f.indent = 0;
        }
        c.setBlockFormat(frameFormat(f, m_unit));
        c.endEditBlock();
        return c.position();
    }

    Md::Line next = frame;
    next.checked = false;
    next.checkChar = u' ';
    if (frame.kind == Md::Kind::Ordered || (frame.kind == Md::Kind::Task && frame.marker.size() > 1))
        next.marker = nextMarker(frame.marker);
    if (frame.kind == Md::Kind::Heading && atEnd) {
        next = Md::Line();
        next.quotePrefix = frame.quotePrefix;
    }
    if (atStart && !empty) {
        // Enter before the text: an empty item above it; the text keeps its
        // tick, and moves on to the next number
        Md::Line above = frame;
        above.checked = false;
        above.checkChar = u' ';
        Md::Line below = frame;
        if (frame.kind == Md::Kind::Ordered)
            below.marker = nextMarker(frame.marker);
        c.insertBlock(frameFormat(below, m_unit), typing);
        setFrame(b, above);
        c.endEditBlock();
        return c.position();
    }
    c.insertBlock(frameFormat(next, m_unit), typing);
    c.endEditBlock();
    return c.position();
}

int NoteEditor::backspacePressed(int start, int end)
{
    if (!m_doc || start != end)
        return -1;
    const QTextBlock b = m_doc->findBlock(start);
    const Md::Line frame = frameOf(b);
    if (isEmbedBlock(b)) {
        if (start == b.position() + 1)
            return removeEmbedLine(b, false);
        const QTextBlock prev = b.previous();
        return prev.isValid() ? prev.position() + prev.length() - 1 : start;
    }
    if (start != b.position())
        return -1;
    // At the start of a line: first undo what the line is
    if (frame.isList() || frame.kind == Md::Kind::Heading) {
        Md::Line f;
        f.quotePrefix = frame.quotePrefix;
        f.indent = frame.isList() ? frame.indent : 0;
        setFrame(b, f);
        return start;
    }
    if (frame.isQuote()) {
        Md::Line f = frame;
        f.quotePrefix = lessQuote(frame.quotePrefix);
        setFrame(b, f);
        return start;
    }
    if (frame.kind == Md::Kind::Paragraph && frame.indent > 0) {
        Md::Line f = frame;
        f.indent -= 1;
        f.indentText.clear();
        setFrame(b, f);
        return start;
    }
    const QTextBlock prev = b.previous();
    if (isEmbedBlock(prev)) {
        if (b.length() <= 1) {
            // an empty line under an attachment: just the line goes
            QTextCursor c(m_doc);
            c.setPosition(prev.position() + prev.length() - 1);
            c.setPosition(b.position(), QTextCursor::KeepAnchor);
            c.removeSelectedText();
            return prev.position() + 1;
        }
        return prev.position() + 1; // the attachment gets selected first
    }
    return -1;
}

int NoteEditor::deletePressed(int start, int end)
{
    if (!m_doc || start != end)
        return -1;
    const QTextBlock b = m_doc->findBlock(start);
    if (isEmbedBlock(b))
        return removeEmbedLine(b, true);
    if (start == b.position() + b.length() - 1 && isEmbedBlock(b.next()))
        return b.next().position(); // the attachment gets selected first
    return -1;
}

// --- typing ----------------------------------------------------------------------

int NoteEditor::formatsAt(int pos) const
{
    if (!m_doc)
        return 0;
    QTextCursor c(m_doc);
    c.setPosition(qBound(0, pos, m_doc->characterCount() - 1));
    return formatsOf(c.charFormat());
}

// What typing at pos gets: the look on the left, a pending format, and no
// link or verbatim span stretched past its end
QTextCharFormat NoteEditor::typingFormat(int pos) const
{
    QTextCursor c(m_doc);
    c.setPosition(pos);
    QTextCharFormat f = plainOf(c.charFormat());
    const QTextBlock b = c.block();
    if (f.intProperty(PLink) || f.boolProperty(PVerbatim)) {
        bool inside = false;
        if (pos < b.position() + b.length() - 1) {
            QTextCursor after(m_doc);
            after.setPosition(pos + 1);
            const QTextCharFormat a = after.charFormat();
            inside = a.intProperty(PLink) == f.intProperty(PLink) && a.stringProperty(PHref) == f.stringProperty(PHref)
                && a.boolProperty(PVerbatim) == f.boolProperty(PVerbatim);
        }
        if (!inside) {
            f.clearProperty(PLink);
            f.clearProperty(PHref);
            f.clearProperty(PVerbatim);
        }
    }
    if (m_pendingPos == pos) {
        for (const FormatProp &fp : formatProps) {
            if (m_pendingOn & fp.format)
                f.setProperty(fp.prop, true);
            if (m_pendingOff & fp.format)
                f.clearProperty(fp.prop);
        }
    }
    return f;
}

bool NoteEditor::ownsTyping(int pos) const
{
    if (!m_doc)
        return false;
    if (m_pendingPos == pos && (m_pendingOn || m_pendingOff))
        return true;
    QTextCursor c(m_doc);
    c.setPosition(qBound(0, pos, m_doc->characterCount() - 1));
    const QTextCharFormat f = c.charFormat();
    if (f.objectType() != QTextFormat::NoObject)
        return true;
    if (!f.intProperty(PLink) && !f.boolProperty(PVerbatim))
        return false;
    const QTextCharFormat t = typingFormat(pos);
    return t.intProperty(PLink) != f.intProperty(PLink) || t.boolProperty(PVerbatim) != f.boolProperty(PVerbatim);
}

int NoteEditor::insertText(int start, int end, const QString &text)
{
    if (!m_doc)
        return start;
    QTextCursor c(m_doc);
    c.setPosition(qMin(start, end));
    c.setPosition(qMax(start, end), QTextCursor::KeepAnchor);
    c.beginEditBlock();
    c.removeSelectedText();
    const QTextCharFormat f = typingFormat(c.position());
    m_pendingPos = -1;
    QString clean = text;
    clean.replace(QLatin1String("\r\n"), QLatin1String("\n")).replace(u'\r', u'\n');
    const QStringList lines = clean.split(u'\n');
    for (int i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            Md::Line next = frameOf(c.block());
            if (next.kind == Md::Kind::Embed || next.kind == Md::Kind::Heading)
                next = Md::Line();
            next.checked = false;
            next.checkChar = u' ';
            if (next.kind == Md::Kind::Ordered)
                next.marker = nextMarker(next.marker);
            c.insertBlock(frameFormat(next, m_unit), f);
        }
        c.insertText(lines[i], f);
    }
    c.endEditBlock();
    return c.position();
}

// --- formats -------------------------------------------------------------------

QList<QTextBlock> NoteEditor::blocksIn(int start, int end) const
{
    QList<QTextBlock> out;
    if (!m_doc)
        return out;
    const QTextBlock last = m_doc->findBlock(qMax(start, end));
    for (QTextBlock b = m_doc->findBlock(qMin(start, end)); b.isValid(); b = b.next()) {
        out << b;
        if (b == last)
            break;
    }
    return out;
}

void NoteEditor::toggleFormat(int start, int end, int format)
{
    if (!m_doc)
        return;
    const int prop = propOf(format);
    if (!prop)
        return;
    if (start == end) {
        // nothing selected: for what is typed next here
        if (m_pendingPos != start) {
            m_pendingPos = start;
            m_pendingOn = m_pendingOff = 0;
        }
        const bool active = ((formatsAt(start) | m_pendingOn) & ~m_pendingOff) & format;
        if (active) {
            m_pendingOff |= format;
            m_pendingOn &= ~format;
        } else {
            m_pendingOn |= format;
            m_pendingOff &= ~format;
        }
        ++m_revision;
        Q_EMIT revisionChanged();
        return;
    }
    if (start > end)
        std::swap(start, end);

    struct Piece {
        int from, to;
        QTextCharFormat format;
    };
    QList<Piece> pieces;
    bool all = true;
    for (const QTextBlock &b : blocksIn(start, end)) {
        const Md::Kind kind = frameOf(b).kind;
        if (kind == Md::Kind::Raw || kind == Md::Kind::Embed)
            continue;
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            const int from = qMax(start, fr.position());
            const int to = qMin(end, fr.position() + fr.length());
            if (from >= to || fr.charFormat().objectType() != QTextFormat::NoObject)
                continue;
            pieces << Piece{from, to, fr.charFormat()};
            if (!fr.charFormat().boolProperty(prop) && !fr.text().mid(from - fr.position(), to - from).trimmed().isEmpty())
                all = false;
        }
    }
    if (pieces.isEmpty())
        return;
    QTextCursor c(m_doc);
    c.beginEditBlock();
    for (Piece &p : pieces) {
        if (all)
            p.format.clearProperty(prop);
        else
            p.format.setProperty(prop, true);
        c.setPosition(p.from);
        c.setPosition(p.to, QTextCursor::KeepAnchor);
        c.setCharFormat(p.format);
    }
    c.endEditBlock();
}

void NoteEditor::setBlockType(int start, int end, const QString &type)
{
    if (!m_doc)
        return;
    QList<QTextBlock> blocks;
    for (const QTextBlock &b : blocksIn(start, end)) {
        const Md::Kind k = frameOf(b).kind;
        if (k != Md::Kind::Raw && k != Md::Kind::Embed)
            blocks << b;
    }
    if (blocks.isEmpty())
        return;

    auto is = [&](const Md::Line &f) {
        if (type == QLatin1String("quote"))
            return f.isQuote();
        if (type.startsWith(u'h'))
            return f.kind == Md::Kind::Heading && f.level == type.mid(1).toInt();
        if (type == QLatin1String("bullet"))
            return f.kind == Md::Kind::Bullet;
        if (type == QLatin1String("ordered"))
            return f.kind == Md::Kind::Ordered;
        if (type == QLatin1String("task"))
            return f.kind == Md::Kind::Task;
        return f.kind == Md::Kind::Paragraph && !f.isQuote();
    };
    bool all = true;
    for (const QTextBlock &b : std::as_const(blocks))
        all = all && is(frameOf(b));

    QTextCursor c(m_doc);
    c.beginEditBlock();
    int number = 1;
    for (const QTextBlock &b : std::as_const(blocks)) {
        const Md::Line old = frameOf(b);
        Md::Line f = old;
        if (type == QLatin1String("quote")) {
            f.quotePrefix = all ? lessQuote(old.quotePrefix) : (old.isQuote() ? old.quotePrefix : QStringLiteral("> "));
        } else {
            const bool wasList = old.isList();
            f.marker.clear();
            f.level = 0;
            if (all || type == QLatin1String("paragraph")) {
                f.kind = Md::Kind::Paragraph;
                f.indent = 0;
                f.indentText.clear();
                f.checked = false;
                f.checkChar = u' ';
            } else if (type.startsWith(u'h')) {
                f.kind = Md::Kind::Heading;
                f.level = qBound(1, type.mid(1).toInt(), 6);
                f.indent = 0;
                f.indentText.clear();
            } else {
                if (!wasList) {
                    f.indent = 0;
                    f.indentText.clear();
                }
                if (type == QLatin1String("bullet")) {
                    f.kind = Md::Kind::Bullet;
                    f.marker = QStringLiteral("-");
                } else if (type == QLatin1String("ordered")) {
                    f.kind = Md::Kind::Ordered;
                    f.marker = QString::number(number++) + u'.';
                } else {
                    f.kind = Md::Kind::Task;
                    f.marker = QStringLiteral("-");
                    f.checked = old.kind == Md::Kind::Task && old.checked;
                    f.checkChar = old.kind == Md::Kind::Task ? old.checkChar : QChar(u' ');
                }
            }
        }
        setFrame(b, f);
    }
    c.endEditBlock();
}

void NoteEditor::toggleTasks(int start, int end)
{
    if (!m_doc)
        return;
    QList<QTextBlock> blocks;
    for (const QTextBlock &b : blocksIn(start, end)) {
        const Md::Kind k = frameOf(b).kind;
        if (k != Md::Kind::Raw && k != Md::Kind::Embed)
            blocks << b;
    }
    bool allTasks = !blocks.isEmpty();
    bool anyOpen = false;
    for (const QTextBlock &b : std::as_const(blocks)) {
        const Md::Line f = frameOf(b);
        allTasks = allTasks && f.kind == Md::Kind::Task;
        anyOpen = anyOpen || (f.kind == Md::Kind::Task && !f.checked);
    }
    QTextCursor c(m_doc);
    c.beginEditBlock();
    for (const QTextBlock &b : std::as_const(blocks)) {
        Md::Line f = frameOf(b);
        if (allTasks) {
            f.checked = anyOpen;
            f.checkChar = anyOpen ? QChar(u'x') : QChar(u' ');
        } else if (f.kind != Md::Kind::Task) {
            if (!f.isList()) {
                f.indent = 0;
                f.indentText.clear();
            }
            f.kind = Md::Kind::Task;
            f.marker = QStringLiteral("-");
            f.level = 0;
        }
        setFrame(b, f);
    }
    c.endEditBlock();
}

void NoteEditor::toggleCheck(int blockNumber)
{
    if (!m_doc)
        return;
    const QTextBlock b = m_doc->findBlockByNumber(blockNumber);
    Md::Line f = frameOf(b);
    if (f.kind != Md::Kind::Task)
        return;
    f.checked = !f.checked;
    f.checkChar = f.checked ? QChar(u'x') : QChar(u' ');
    setFrame(b, f);
}

void NoteEditor::indent(int start, int end, int delta)
{
    if (!m_doc)
        return;
    QTextCursor c(m_doc);
    c.beginEditBlock();
    for (const QTextBlock &b : blocksIn(start, end)) {
        Md::Line f = frameOf(b);
        if (!f.isList() && !(delta < 0 && f.kind == Md::Kind::Paragraph && f.indent > 0))
            continue;
        f.indent = qBound(0, f.indent + delta, 8);
        f.indentText.clear();
        setFrame(b, f);
    }
    c.endEditBlock();
}

// --- links -----------------------------------------------------------------------

int NoteEditor::setLink(int start, int end, const QString &target)
{
    if (!m_doc)
        return end;
    if (start > end)
        std::swap(start, end);
    const QString t = target.trimmed();
    if (start == end && t.isEmpty()) {
        const QVariantMap l = linkAt(start);
        if (l.isEmpty())
            return end;
        start = l.value(QStringLiteral("start")).toInt();
        end = l.value(QStringLiteral("end")).toInt();
    }
    Md::Link kind = Md::Link::None;
    QString href;
    if (!t.isEmpty()) {
        // a web address, unless a note goes by that name
        const bool isNote = !Vault::resolve(t.endsWith(QLatin1String(".md"), Qt::CaseInsensitive) ? t : t + QLatin1String(".md"), m_notesFolder).isEmpty();
        if (hasScheme(t) || (!isNote && looksLikeDomain(t))) {
            kind = Md::Link::Url;
            href = hasScheme(t) ? t : QStringLiteral("https://") + t;
        } else {
            kind = Md::Link::Wiki;
            href = t.endsWith(QLatin1String(".md"), Qt::CaseInsensitive) ? t.chopped(3) : t;
        }
    }
    QTextCursor c(m_doc);
    c.beginEditBlock();
    if (start == end) {
        // nothing selected: the link's own text goes in
        QTextCharFormat f = typingFormat(start);
        f.setProperty(PLink, int(kind == Md::Link::Url && t == href ? Md::Link::Bare : kind));
        f.setProperty(PHref, href);
        c.setPosition(start);
        c.insertText(t, f);
        c.endEditBlock();
        return c.position();
    }
    for (const QTextBlock &b : blocksIn(start, end)) {
        const Md::Kind k = frameOf(b).kind;
        if (k == Md::Kind::Raw || k == Md::Kind::Embed)
            continue;
        QList<QPair<QPair<int, int>, QTextCharFormat>> pieces;
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            const int from = qMax(start, fr.position());
            const int to = qMin(end, fr.position() + fr.length());
            if (from < to && fr.charFormat().objectType() == QTextFormat::NoObject)
                pieces << qMakePair(qMakePair(from, to), fr.charFormat());
        }
        for (auto &p : pieces) {
            QTextCharFormat f = p.second;
            if (kind == Md::Link::None) {
                f.clearProperty(PLink);
                f.clearProperty(PHref);
            } else {
                f.setProperty(PLink, int(kind));
                f.setProperty(PHref, href);
            }
            c.setPosition(p.first.first);
            c.setPosition(p.first.second, QTextCursor::KeepAnchor);
            c.setCharFormat(f);
        }
    }
    c.endEditBlock();
    return end;
}

QVariantMap NoteEditor::linkAt(int pos) const
{
    if (!m_doc)
        return {};
    const QTextBlock b = m_doc->findBlock(pos);
    auto formatAt = [&](int p) {
        QTextCursor c(m_doc);
        c.setPosition(p + 1); // the character at p
        return c.charFormat();
    };
    int at = -1;
    if (pos < b.position() + b.length() - 1 && formatAt(pos).intProperty(PLink))
        at = pos;
    else if (pos > b.position() && formatAt(pos - 1).intProperty(PLink))
        at = pos - 1;
    if (at < 0)
        return {};
    const QTextCharFormat f = formatAt(at);
    auto same = [&](int p) {
        const QTextCharFormat g = formatAt(p);
        return g.intProperty(PLink) == f.intProperty(PLink) && g.stringProperty(PHref) == f.stringProperty(PHref);
    };
    int s = at, e = at + 1;
    while (s > b.position() && same(s - 1))
        --s;
    while (e < b.position() + b.length() - 1 && same(e))
        ++e;
    const Md::Link kind = Md::Link(f.intProperty(PLink));
    const QString href = f.stringProperty(PHref);
    QString url;
    switch (kind) {
    case Md::Link::Wiki:
    case Md::Link::Embed:
        url = Vault::noteUrl(href, m_notesFolder).toString(QUrl::FullyEncoded);
        break;
    default:
        url = Md::linkUrl(href);
        if (!url.contains(u':') && url.contains(u'@'))
            url.prepend(QLatin1String("mailto:"));
        break;
    }
    QString text = b.text().mid(s - b.position(), e - s);
    return {{QStringLiteral("kind"), kind == Md::Link::Wiki || kind == Md::Link::Embed ? QStringLiteral("note") : QStringLiteral("url")},
            {QStringLiteral("href"), href},
            {QStringLiteral("url"), url},
            {QStringLiteral("start"), s},
            {QStringLiteral("end"), e},
            {QStringLiteral("text"), text}};
}

QVariantMap NoteEditor::stateAt(int pos) const
{
    QVariantMap m;
    if (!m_doc)
        return m;
    int f = formatsAt(pos);
    if (m_pendingPos == pos)
        f = (f | m_pendingOn) & ~m_pendingOff;
    const Md::Line frame = frameOf(m_doc->findBlock(pos));
    QString block;
    switch (frame.kind) {
    case Md::Kind::Heading:
        block = QStringLiteral("h%1").arg(frame.level);
        break;
    case Md::Kind::Bullet:
        block = QStringLiteral("bullet");
        break;
    case Md::Kind::Ordered:
        block = QStringLiteral("ordered");
        break;
    case Md::Kind::Task:
        block = QStringLiteral("task");
        break;
    case Md::Kind::Embed:
        block = QStringLiteral("embed");
        break;
    case Md::Kind::Raw:
        block = QStringLiteral("raw");
        break;
    default:
        block = QStringLiteral("paragraph");
    }
    m[QStringLiteral("bold")] = bool(f & Md::Bold);
    m[QStringLiteral("italic")] = bool(f & Md::Italic);
    m[QStringLiteral("strike")] = bool(f & Md::Strike);
    m[QStringLiteral("code")] = bool(f & Md::Code);
    m[QStringLiteral("highlight")] = bool(f & Md::Highlight);
    m[QStringLiteral("block")] = block;
    m[QStringLiteral("quote")] = frame.isQuote();
    m[QStringLiteral("link")] = !linkAt(pos).isEmpty();
    return m;
}

// --- decorations -------------------------------------------------------------

void NoteEditor::scheduleDecorations()
{
    m_decorationTimer.start();
}

void NoteEditor::refreshDecorations()
{
    if (!m_doc)
        return;
    const Metrics mt = metrics(m_unit);
    QList<QVariantMap> marks;
    QList<QVariantMap> atts;
    QHash<int, int> numbers;   // ordered list: next number per level
    QHash<QString, int> seen;  // attachments: occurrences so far
    static const QString bullets[] = {QStringLiteral("•"), QStringLiteral("◦"), QStringLiteral("▪")};
    QAbstractTextDocumentLayout *docLayout = m_doc->documentLayout();

    for (QTextBlock b = m_doc->begin(); b.isValid(); b = b.next()) {
        const Md::Line f = frameOf(b);
        // numbering runs on through deeper items, and stops at anything else
        if (f.kind == Md::Kind::Ordered || f.kind == Md::Kind::Bullet || f.kind == Md::Kind::Task) {
            for (auto it = numbers.begin(); it != numbers.end();)
                it = it.key() > f.indent ? numbers.erase(it) : std::next(it);
            if (f.kind != Md::Kind::Ordered)
                numbers.remove(f.indent);
        } else if (!(f.kind == Md::Kind::Paragraph && f.indent > 0)) {
            numbers.clear();
        }
        int number = 0;
        if (f.kind == Md::Kind::Ordered) {
            auto it = numbers.find(f.indent);
            if (it == numbers.end())
                it = numbers.insert(f.indent, qMax(0, f.marker.chopped(1).toInt()));
            number = it.value()++;
        }

        QTextLayout *lay = b.layout();
        if (!lay || lay->lineCount() == 0)
            continue;
        const QRectF br = docLayout->blockBoundingRect(b);
        const QTextLine l0 = lay->lineAt(0);
        const QPointF lp = lay->position();
        const qreal textX = lp.x() + l0.x();
        const qreal y0 = lp.y() + l0.y();
        const int n = b.blockNumber();

        if (f.isList()) {
            QVariantMap m;
            m[QStringLiteral("key")] = QStringLiteral("m%1").arg(n);
            m[QStringLiteral("kind")] = f.kind == Md::Kind::Task ? QStringLiteral("task") : QStringLiteral("bullet");
            m[QStringLiteral("x")] = textX - mt.markerWidth;
            m[QStringLiteral("y")] = y0;
            m[QStringLiteral("width")] = mt.markerWidth;
            m[QStringLiteral("height")] = l0.height();
            m[QStringLiteral("checked")] = f.checked;
            m[QStringLiteral("block")] = n;
            m[QStringLiteral("label")] = f.kind == Md::Kind::Ordered ? QString::number(number) + (f.marker.endsWith(u')') ? u')' : u'.')
                                                                     : bullets[f.indent % 3];
            marks << m;
        }
        for (int d = 1; d <= f.quoteDepth(); ++d) {
            QVariantMap m;
            m[QStringLiteral("key")] = QStringLiteral("q%1.%2").arg(n).arg(d);
            m[QStringLiteral("kind")] = QStringLiteral("quote");
            m[QStringLiteral("x")] = lp.x() + (d - 1) * mt.quoteStep + qRound(m_unit * 0.1);
            m[QStringLiteral("y")] = br.y();
            m[QStringLiteral("width")] = qMax(2.0, qRound(m_unit * 0.16) * 1.0);
            m[QStringLiteral("height")] = br.height();
            marks << m;
        }
        if (f.kind == Md::Kind::Raw) {
            QVariantMap m;
            m[QStringLiteral("key")] = QStringLiteral("c%1").arg(n);
            m[QStringLiteral("kind")] = QStringLiteral("code");
            m[QStringLiteral("x")] = lp.x() + f.quoteDepth() * mt.quoteStep;
            m[QStringLiteral("y")] = br.y();
            m[QStringLiteral("width")] = qMax(0.0, m_textWidth - f.quoteDepth() * mt.quoteStep);
            m[QStringLiteral("height")] = br.height();
            marks << m;
        }
        if (isEmbedBlock(b)) {
            const QTextCharFormat cf = b.begin().fragment().charFormat();
            const QString target = cf.stringProperty(PEmbedTarget);
            const QSizeF size = embedSize(target, cf.stringProperty(PEmbedSize));
            QVariantMap m;
            m[QStringLiteral("key")] = QStringLiteral("a:%1:%2").arg(target).arg(seen[target]++);
            m[QStringLiteral("kind")] = QStringLiteral("embed");
            m[QStringLiteral("embedKind")] = Vault::kindOf(target);
            m[QStringLiteral("target")] = target;
            m[QStringLiteral("path")] = resolved(target);
            m[QStringLiteral("x")] = textX;
            m[QStringLiteral("y")] = y0 + l0.ascent() - size.height();
            m[QStringLiteral("width")] = size.width();
            m[QStringLiteral("height")] = size.height();
            m[QStringLiteral("block")] = n;
            m[QStringLiteral("position")] = b.position();
            atts << m;
        }
    }
    m_decorations.update(marks);
    m_attachments.update(atts);
}

#include "noteeditor.moc"

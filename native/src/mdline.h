#pragma once

#include <QList>
#include <QString>

// A note's Markdown, one line at a time, as the editor shows it: what is
// visible and how it looks, with every marker gone. parse() reads lines as
// Obsidian would; serialize() writes a line back, escaping literal characters
// so they stay literal, and checks its own work by reading it again.
//
// Lines the user has not touched are never written by serialize(): the editor
// keeps their original text (Line::raw) and writes that, byte for byte.
namespace Md {

enum Format {
    Bold = 1,
    Italic = 2,
    Strike = 4,
    Code = 8,
    Highlight = 16,
};

enum class Link {
    None,
    Url,   // [text](url)
    Wiki,  // [[target|text]]
    Embed, // ![[target]] in the middle of text
    Auto,  // <https://…>
    Bare,  // https://… as plain text
};

// A stretch of visible text that looks one way
struct Span {
    QString text;
    int formats = 0;
    Link link = Link::None;
    QString href;          // url, or wiki target ("Note#Heading")
    bool verbatim = false; // shown and written exactly as read (math, html, comments…)

    bool sameLook(const Span &o) const
    {
        return formats == o.formats && link == o.link && href == o.href && verbatim == o.verbatim;
    }
    bool operator==(const Span &o) const { return text == o.text && sameLook(o); }
};

enum class Kind {
    Paragraph,
    Heading,
    Bullet,
    Ordered,
    Task,
    Embed, // an attachment alone on its line
    Raw,   // shown and written as read: code blocks, tables, rules…
};

struct Line {
    Kind kind = Kind::Paragraph;
    int level = 0;         // heading 1–6
    int indent = 0;        // nesting level of a list item or indented line
    QString indentText;    // its leading whitespace as written ("" = tabs)
    QString quotePrefix;   // "> " (or "> > ") as written; empty if not a quote
    QString marker;        // "-", "*", "+", "3." or "3)"
    bool checked = false;
    QChar checkChar = u' '; // as written: ' ', 'x', 'X', '/', '-'…
    QString embedTarget;   // Embed: the link target ("photo.png")
    QString embedSize;     // Embed: the "|300" part, without "|"
    bool embedWiki = true; // Embed: ![[…]] (true) or ![](…) (false)
    QList<Span> spans;     // visible content (Raw: one verbatim span)

    QString raw;           // the line as read, without its "\n" ("" for a new line)

    QString visibleText() const;
    bool isQuote() const { return !quotePrefix.isEmpty(); }
    int quoteDepth() const;
    bool isList() const { return kind == Kind::Bullet || kind == Kind::Ordered || kind == Kind::Task; }
};

// Every line of a note body ("\n"-separated; a "\r" before it stays in raw)
QList<Line> parse(const QString &body);
// Inline Markdown into spans (no line-start constructs)
QList<Span> parseInline(const QString &text);

// The line as Markdown (canonical: used only for lines that changed)
QString serialize(const Line &line);
// The spans as inline Markdown, escaped
QString serializeInline(const QList<Span> &spans);

// Same text and look, ignoring what Markdown can't say anyway: formats on
// whitespace and whitespace at the ends of the content
bool sameLook(const Line &a, const Line &b);
bool sameLook(const QList<Span> &a, const QList<Span> &b);

// Exactly the same: what the editor uses to tell an untouched line
bool identical(const Line &a, const Line &b);

// The url of a Url link's href ("url \"title\"" → "url")
QString linkUrl(const QString &href);

// Adjacent spans that look the same, merged; empty ones dropped
QList<Span> normalized(const QList<Span> &spans);

} // namespace Md

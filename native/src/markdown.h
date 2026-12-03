#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// The bits of Markdown the note needs, line based like Obsidian's own list
// handling. Lines are counted from 0 within the note body.
namespace Markdown {

// The note split into blocks for the formatted view. Each block is a map:
//   type      "heading" | "task" | "bullet" | "quote" | "text", or an
//             attachment alone on its line: "image" | "audio" | "file"
//   markdown  the block's content (task/bullet/quote: without the marker)
//   level     heading level 1–6
//   indent    nesting level of a task/bullet (0 = top)
//   marker    a bullet's marker as shown ("•", "1.")
//   checked   task state
//   target    an attachment's link target; width its "|300" size, or 0
//   line      first source line; endLine last source line
//   endOffset character offset of the end of the block's last line
//   gap       a blank line separates it from the block before
QVariantList blocks(const QString &body);

// Index of the state character inside "[ ]" of a task line, or -1
int taskMarkIndex(const QString &line);
// Ctrl+Enter: plain line → "- [ ] line", list item → task, task → toggled
QString cycleTask(const QString &line);
// The body with the task on the given line toggled; *ok false if that line is
// not a task (any more)
QString toggleTask(const QString &body, int line, bool *ok);
// Enter at the end of lineBeforeCursor: {"insert": text} to continue a list or
// quote, {"remove": n} to end it (the line holds only the marker), or {}.
QVariantMap continuation(const QString &lineBeforeCursor);
// [[target|alias]] → alias, [[target]] → target (embeds "![[…]]" untouched)
QString simplifyWikiLinks(const QString &markdown);

} // namespace Markdown

class MarkdownTools : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    Q_INVOKABLE QVariantList blocks(const QString &body) const { return Markdown::blocks(body); }
    Q_INVOKABLE QString cycleTask(const QString &line) const { return Markdown::cycleTask(line); }
    Q_INVOKABLE QVariantMap continuation(const QString &lineBeforeCursor) const { return Markdown::continuation(lineBeforeCursor); }
};

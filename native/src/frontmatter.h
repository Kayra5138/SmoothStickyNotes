#pragma once

#include <QString>
#include <QStringList>

// A note file split into its YAML frontmatter and its Markdown body.
// Only the top-level "key: value" lines we touch are understood; every other
// line (Obsidian's tags, aliases, lists…) is kept verbatim and in order, and
// parse() followed by serialize() gives back the exact same text.
struct NoteText
{
    bool bom = false;            // the file started with a UTF-8 byte order mark
    bool hasFrontmatter = false;
    QString newline = QStringLiteral("\n");
    QStringList frontLines;      // lines between the two "---" markers
    bool closingNewline = true;  // the closing "---" was followed by a newline
    QString body;

    static NoteText parse(const QString &text);
    QString serialize() const;

    QString value(const QString &key) const;
    void setValue(const QString &key, const QString &value);
    void removeValue(const QString &key);
};

#include "notelistmodel.h"
#include "frontmatter.h"

#include <QDir>
#include <QFile>
#include <QLocale>
#include <QRegularExpression>

namespace {

// First lines of the body as plain words: no Markdown marks, and no heading
// that only repeats the title
QString previewOf(const QString &body, const QString &title)
{
    static const QRegularExpression marker(QStringLiteral(R"(^\s*(?:#{1,6}\s+|>\s*|(?:[-*+]|\d+[.)])\s+(?:\[.\]\s+)?))"));
    static const QRegularExpression link(QStringLiteral(R"(!?\[([^\]]*)\]\([^)]*\))"));
    static const QRegularExpression wiki(QStringLiteral(R"(!?\[\[(?:[^\]|]*\|)?([^\]]*)\]\])"));
    static const QRegularExpression emphasis(QStringLiteral(R"((\*\*|__|~~|\*|`|(?<!\w)_|_(?!\w)))"));
    QStringList parts;
    qsizetype length = 0;
    const QStringList lines = body.split(u'\n');
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1String("```")) || line.startsWith(QLatin1String("---")))
            continue;
        line.remove(marker);
        line.replace(link, QStringLiteral("\\1"));
        line.replace(wiki, QStringLiteral("\\1"));
        line.remove(emphasis);
        line = line.trimmed();
        if (line.isEmpty() || (parts.isEmpty() && line.compare(title, Qt::CaseInsensitive) == 0))
            continue;
        parts << line;
        length += line.size();
        if (length > 160)
            break;
    }
    return parts.join(QStringLiteral(" · "));
}

} // namespace

NoteListModel::NoteListModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(200);
    connect(&m_refreshTimer, &QTimer::timeout, this, &NoteListModel::refresh);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_refreshTimer, qOverload<>(&QTimer::start));
}

void NoteListModel::setFolder(const QString &folder)
{
    if (folder == m_folder)
        return;
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    m_folder = folder;
    if (!m_folder.isEmpty() && QFileInfo(m_folder).isDir())
        m_watcher.addPath(m_folder);
    Q_EMIT folderChanged();
    refresh();
}

void NoteListModel::setFilter(const QString &filter)
{
    if (filter == m_filter)
        return;
    m_filter = filter;
    Q_EMIT filterChanged();
    applyFilter();
}

void NoteListModel::refresh()
{
    QList<Entry> all;
    if (!m_folder.isEmpty()) {
        const QFileInfoList files = QDir(m_folder).entryInfoList({QStringLiteral("*.md")}, QDir::Files, QDir::Time);
        for (const QFileInfo &fi : files) {
            // Syncthing's conflict copies are not notes of their own
            if (fi.fileName().contains(QLatin1String(".sync-conflict-")))
                continue;
            QFile f(fi.filePath());
            if (!f.open(QIODevice::ReadOnly))
                continue;
            const NoteText note = NoteText::parse(QString::fromUtf8(f.read(256 * 1024)));
            Entry e;
            e.fileName = fi.fileName();
            e.title = fi.completeBaseName();
            e.preview = previewOf(note.body, e.title);
            e.color = note.value(QStringLiteral("color"));
            e.searchText = (e.title + u'\n' + note.body).toLower();
            e.modified = fi.lastModified();
            all.append(e);
        }
    }
    beginResetModel();
    m_all = all;
    rebuildShown();
    endResetModel();
    Q_EMIT countChanged();
}

void NoteListModel::applyFilter()
{
    beginResetModel();
    rebuildShown();
    endResetModel();
    Q_EMIT countChanged();
}

void NoteListModel::rebuildShown()
{
    m_shown.clear();
    const QString needle = m_filter.trimmed().toLower();
    for (int i = 0; i < m_all.size(); ++i) {
        if (needle.isEmpty() || m_all[i].searchText.contains(needle))
            m_shown.append(i);
    }
}

int NoteListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_shown.size());
}

QVariant NoteListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_shown.size())
        return {};
    const Entry &e = m_all[m_shown[index.row()]];
    switch (role) {
    case Qt::DisplayRole:
    case TitleRole:
        return e.title;
    case FileNameRole:
        return e.fileName;
    case PreviewRole:
        return e.preview;
    case ColorRole:
        return e.color;
    case AgeRole:
        return age(e.modified, QDateTime::currentDateTime());
    }
    return {};
}

QHash<int, QByteArray> NoteListModel::roleNames() const
{
    return {
        {FileNameRole, "fileName"},
        {TitleRole, "title"},
        {PreviewRole, "preview"},
        {ColorRole, "noteColor"},
        {AgeRole, "age"},
    };
}

int NoteListModel::indexOf(const QString &fileName) const
{
    for (int r = 0; r < m_shown.size(); ++r) {
        if (m_all[m_shown[r]].fileName == fileName)
            return r;
    }
    return -1;
}

QString NoteListModel::fileNameAt(int row) const
{
    return row >= 0 && row < m_shown.size() ? m_all[m_shown[row]].fileName : QString();
}

QString NoteListModel::age(const QDateTime &when, const QDateTime &now)
{
    const qint64 secs = when.secsTo(now);
    if (secs < 60)
        return QStringLiteral("now");
    if (secs < 3600)
        return QStringLiteral("%1 min").arg(secs / 60);
    const qint64 days = when.date().daysTo(now.date());
    if (days == 0)
        return QStringLiteral("%1 h").arg(secs / 3600);
    if (days == 1)
        return QStringLiteral("Yesterday");
    const QLocale en(QLocale::English);
    if (days < 7)
        return en.toString(when.date(), QStringLiteral("ddd"));
    if (when.date().year() == now.date().year())
        return en.toString(when.date(), QStringLiteral("d MMM"));
    return en.toString(when.date(), QStringLiteral("d MMM yyyy"));
}

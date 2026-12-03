#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// The notes in a folder, newest first, for the note picker. Follows the folder
// live while it exists (the picker only creates one while it is open).
class NoteListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    // Matches title and text, case-insensitively
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role {
        FileNameRole = Qt::UserRole + 1,
        TitleRole,
        PreviewRole,
        ColorRole,
        AgeRole,
    };

    explicit NoteListModel(QObject *parent = nullptr);

    QString folder() const { return m_folder; }
    void setFolder(const QString &folder);
    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    int count() const { return int(m_shown.size()); }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE int indexOf(const QString &fileName) const;
    Q_INVOKABLE QString fileNameAt(int row) const;
    Q_INVOKABLE void refresh();

    // "now", "5 min", "3 h", "Yesterday", "Mon", "3 Dec", "3 Dec 2025"
    static QString age(const QDateTime &when, const QDateTime &now);

Q_SIGNALS:
    void folderChanged();
    void filterChanged();
    void countChanged();

private:
    struct Entry {
        QString fileName;
        QString title;
        QString preview;
        QString color;
        QString searchText; // lower-cased title + body
        QDateTime modified;
    };
    void applyFilter();
    void rebuildShown();

    QString m_folder;
    QString m_filter;
    QList<Entry> m_all;
    QList<int> m_shown; // indexes into m_all
    QFileSystemWatcher m_watcher;
    QTimer m_refreshTimer;
};

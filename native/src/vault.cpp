#include "vault.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

// Looks for a file by name in the vault, skipping hidden folders (.obsidian,
// .trash, .git, .stversions…). Bounded so a huge folder can't stall the shell.
QString findByName(const QString &dir, const QString &name, int depth, int *budget)
{
    if (depth > 8 || *budget <= 0)
        return {};
    const QString direct = QDir(dir).filePath(name);
    if (QFileInfo(direct).isFile())
        return direct;
    const QStringList subdirs = QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &sub : subdirs) {
        if (sub.startsWith(u'.'))
            continue;
        if (--*budget <= 0)
            return {};
        const QString found = findByName(QDir(dir).filePath(sub), name, depth + 1, budget);
        if (!found.isEmpty())
            return found;
    }
    return {};
}

QString embedFor(const QString &fileName)
{
    return QStringLiteral("![[%1]]").arg(fileName);
}

bool sameContent(const QString &a, const QString &b)
{
    QFile fa(a), fb(b);
    if (fa.size() != fb.size() || !fa.open(QIODevice::ReadOnly) || !fb.open(QIODevice::ReadOnly))
        return false;
    while (!fa.atEnd()) {
        if (fa.read(1 << 16) != fb.read(1 << 16))
            return false;
    }
    return true;
}

} // namespace

QString Vault::rootOf(const QString &notesFolder)
{
    if (notesFolder.isEmpty())
        return {};
    QDir dir(notesFolder);
    for (int i = 0; i < 32; ++i) {
        if (QFileInfo(dir.filePath(QStringLiteral(".obsidian"))).isDir())
            return dir.absolutePath();
        if (!dir.cdUp())
            break;
    }
    return {};
}

QString Vault::attachmentFolder(const QString &notesFolder)
{
    const QString root = rootOf(notesFolder);
    if (root.isEmpty())
        return QDir(notesFolder).filePath(QStringLiteral("attachments"));
    QFile f(QDir(root).filePath(QStringLiteral(".obsidian/app.json")));
    QString setting;
    if (f.open(QIODevice::ReadOnly))
        setting = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("attachmentFolderPath")).toString();
    // Obsidian: "/" or unset = vault root, "./" = next to the note, "./x" = x next to the note
    if (setting.isEmpty() || setting == QLatin1String("/"))
        return root;
    if (setting == QLatin1String("./") || setting == QLatin1String("."))
        return QDir::cleanPath(notesFolder);
    if (setting.startsWith(QLatin1String("./")))
        return QDir::cleanPath(QDir(notesFolder).filePath(setting.mid(2)));
    return QDir::cleanPath(QDir(root).filePath(setting));
}

QString Vault::resolve(const QString &rawTarget, const QString &notesFolder)
{
    QString target = rawTarget.section(u'|', 0, 0).section(u'#', 0, 0).trimmed();
    if (target.isEmpty() || notesFolder.isEmpty())
        return {};
    if (target.startsWith(u'/'))
        return QFileInfo(target).isFile() ? target : QString();

    const QString root = rootOf(notesFolder);
    QStringList candidates;
    candidates << QDir(notesFolder).filePath(target) << QDir(attachmentFolder(notesFolder)).filePath(target);
    if (!root.isEmpty())
        candidates << QDir(root).filePath(target);
    for (const QString &c : std::as_const(candidates)) {
        if (QFileInfo(c).isFile())
            return QDir::cleanPath(c);
    }
    if (root.isEmpty() || target.contains(u'/'))
        return {};

    // Anywhere in the vault, by name; remembered while it stays there
    static QHash<QString, QString> cache;
    const QString key = root + u'\n' + target;
    const QString known = cache.value(key);
    if (!known.isEmpty() && QFileInfo(known).isFile())
        return known;
    int budget = 5000;
    const QString found = findByName(root, target, 0, &budget);
    if (!found.isEmpty())
        cache.insert(key, found);
    return found;
}

QSize Vault::imageSize(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true); // phone photos lie on their side otherwise
    QSize size = reader.size();
    if (size.isValid() && (reader.transformation() & QImageIOHandler::TransformationRotate90))
        size.transpose();
    return size;
}

namespace {
QString &obsidianConfig()
{
    static QString path;
    return path;
}
} // namespace

void Vault::setObsidianConfig(const QString &path)
{
    obsidianConfig() = path;
}

QStringList Vault::obsidianVaults()
{
    QStringList files;
    if (!obsidianConfig().isEmpty()) {
        files << obsidianConfig();
    } else {
        const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        files << config + QLatin1String("/obsidian/obsidian.json")
              << QDir::homePath() + QLatin1String("/.var/app/md.obsidian.Obsidian/config/obsidian/obsidian.json");
    }
    QStringList vaults;
    for (const QString &f : std::as_const(files)) {
        QFile file(f);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QJsonObject all = QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("vaults")).toObject();
        for (auto it = all.begin(); it != all.end(); ++it)
            vaults << QDir::cleanPath(it.value().toObject().value(QStringLiteral("path")).toString());
    }
    return vaults;
}

QUrl Vault::noteUrl(const QString &target, const QString &notesFolder)
{
    QString name = target.section(u'#', 0, 0).section(u'|', 0, 0).trimmed();
    if (name.isEmpty())
        return {};
    if (!name.endsWith(QLatin1String(".md"), Qt::CaseInsensitive))
        name += QLatin1String(".md");
    const QString file = resolve(name, notesFolder);
    if (file.isEmpty())
        return {};
    const QString root = rootOf(notesFolder);
    if (!root.isEmpty() && obsidianVaults().contains(root))
        return QUrl::fromEncoded("obsidian://open?path=" + QUrl::toPercentEncoding(file));
    return QUrl::fromLocalFile(file);
}

QString Vault::kindOf(const QString &name)
{
    static const QStringList images = {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("gif"),
                                       QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("svg"), QStringLiteral("avif")};
    static const QStringList audio = {QStringLiteral("mp3"), QStringLiteral("wav"), QStringLiteral("m4a"), QStringLiteral("ogg"),
                                      QStringLiteral("oga"), QStringLiteral("opus"), QStringLiteral("flac"), QStringLiteral("webm"),
                                      QStringLiteral("3gp"), QStringLiteral("aac")};
    const QString suffix = QFileInfo(name.section(u'|', 0, 0).section(u'#', 0, 0)).suffix().toLower();
    if (images.contains(suffix))
        return QStringLiteral("image");
    if (audio.contains(suffix))
        return QStringLiteral("audio");
    return QStringLiteral("file");
}

QString Vault::freeName(const QString &folder, const QString &fileName)
{
    const QDir dir(folder);
    if (!QFileInfo::exists(dir.filePath(fileName)))
        return fileName;
    const QFileInfo fi(fileName);
    const QString base = fi.completeBaseName();
    const QString suffix = fi.suffix().isEmpty() ? QString() : u'.' + fi.suffix();
    for (int i = 1; i < 10000; ++i) {
        const QString name = QStringLiteral("%1 %2%3").arg(base).arg(i).arg(suffix);
        if (!QFileInfo::exists(dir.filePath(name)))
            return name;
    }
    return {};
}

QVariantMap Vault::importFiles(const QVariantList &urls, const QString &notesFolder)
{
    QStringList embeds;
    QStringList errors;
    const QString root = rootOf(notesFolder);
    const QString target = attachmentFolder(notesFolder);

    for (const QVariant &v : urls) {
        const QUrl url = v.toUrl().isValid() ? v.toUrl() : QUrl(v.toString());
        if (!url.isLocalFile()) {
            errors << tr("Only files on this computer can be attached (%1).").arg(url.toDisplayString());
            continue;
        }
        const QFileInfo src(url.toLocalFile());
        if (!src.isFile()) {
            errors << tr("%1 is not a file.").arg(src.fileName());
            continue;
        }
        // Already in the vault: link to it where it is
        if (!root.isEmpty() && src.absoluteFilePath().startsWith(root + u'/')) {
            const QString found = resolve(src.fileName(), notesFolder);
            embeds << embedFor(found == src.absoluteFilePath() ? src.fileName() : QDir(root).relativeFilePath(src.absoluteFilePath()));
            continue;
        }
        if (!QDir().mkpath(target)) {
            errors << tr("Could not create the folder %1.").arg(target);
            break;
        }
        // The same file attached before: reuse it
        const QString existing = QDir(target).filePath(src.fileName());
        if (QFileInfo(existing).isFile() && sameContent(existing, src.absoluteFilePath())) {
            embeds << embedFor(src.fileName());
            continue;
        }
        const QString name = freeName(target, src.fileName());
        if (name.isEmpty() || !QFile::copy(src.absoluteFilePath(), QDir(target).filePath(name))) {
            errors << tr("Could not copy %1 to %2.").arg(src.fileName(), target);
            continue;
        }
        embeds << embedFor(name);
    }
    return {{QStringLiteral("embeds"), embeds}, {QStringLiteral("error"), errors.join(u' ')}};
}

bool Vault::clipboardHasAttachment()
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (!mime)
        return false;
    if (mime->hasImage())
        return true;
    if (mime->hasUrls()) {
        const QList<QUrl> urls = mime->urls();
        return !urls.isEmpty() && std::all_of(urls.begin(), urls.end(), [](const QUrl &u) { return u.isLocalFile() && QFileInfo(u.toLocalFile()).isFile(); });
    }
    return false;
}

QVariantMap Vault::pasteFromClipboard(const QString &notesFolder)
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (!mime)
        return {{QStringLiteral("embeds"), QStringList()}, {QStringLiteral("error"), tr("The clipboard is empty.")}};

    if (mime->hasUrls() && clipboardHasAttachment() && !mime->urls().isEmpty()) {
        QVariantList urls;
        for (const QUrl &u : mime->urls())
            urls << u;
        return importFiles(urls, notesFolder);
    }

    const QImage image = qvariant_cast<QImage>(mime->imageData());
    if (image.isNull())
        return {{QStringLiteral("embeds"), QStringList()}, {QStringLiteral("error"), tr("The clipboard has no image.")}};
    const QString target = attachmentFolder(notesFolder);
    if (!QDir().mkpath(target))
        return {{QStringLiteral("embeds"), QStringList()}, {QStringLiteral("error"), tr("Could not create the folder %1.").arg(target)}};
    const QString name = freeName(target, QStringLiteral("Pasted image %1.png").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMddHHmmss"))));
    QSaveFile f(QDir(target).filePath(name));
    if (name.isEmpty() || !f.open(QIODevice::WriteOnly) || !image.save(&f, "PNG") || !f.commit())
        return {{QStringLiteral("embeds"), QStringList()}, {QStringLiteral("error"), tr("Could not save the image to %1.").arg(target)}};
    return {{QStringLiteral("embeds"), QStringList{embedFor(name)}}, {QStringLiteral("error"), QString()}};
}

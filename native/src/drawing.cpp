#include "drawing.h"
#include "vault.h"

#include <QCryptographicHash>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QQuickWindow>
#include <QPointingDevice>
#include <QSaveFile>
#include <QTabletEvent>
#include <QXmlStreamReader>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace
{

// how see-through a marker is
constexpr qreal MarkerAlpha = 0.38;
// the selection frame stands off the lines by this much
constexpr qreal FramePad = 4;
constexpr qreal HandleRadius = 4.5;
constexpr int UndoLimit = 100;

bool useTrash = true;

QByteArray sha1(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha1);
}

QString num(qreal v)
{
    QString s = QString::number(std::round(v * 10) / 10, 'f', 1);
    if (s.endsWith(QLatin1String(".0")))
        s.chop(2);
    if (s == QLatin1String("-0"))
        s = QStringLiteral("0");
    return s;
}

qreal distToSegment(QPointF p, QPointF a, QPointF b)
{
    const QPointF ab = b - a;
    const qreal len2 = QPointF::dotProduct(ab, ab);
    if (len2 <= 0)
        return QLineF(p, a).length();
    const qreal t = std::clamp(QPointF::dotProduct(p - a, ab) / len2, 0.0, 1.0);
    return QLineF(p, a + t * ab).length();
}

qreal segmentDistance(QPointF a, QPointF b, QPointF c, QPointF d)
{
    if (a != b && c != d && QLineF(a, b).intersects(QLineF(c, d)) == QLineF::BoundedIntersection)
        return 0;
    return std::min({distToSegment(a, c, d), distToSegment(b, c, d), distToSegment(c, a, b), distToSegment(d, a, b)});
}

QRectF pointBounds(const QList<QPointF> &points)
{
    if (points.isEmpty())
        return {};
    qreal x0 = points.first().x(), x1 = x0, y0 = points.first().y(), y1 = y0;
    for (const QPointF &p : points) {
        x0 = std::min(x0, p.x());
        x1 = std::max(x1, p.x());
        y0 = std::min(y0, p.y());
        y1 = std::max(y1, p.y());
    }
    return QRectF(QPointF(x0, y0), QPointF(x1, y1));
}

void paintStroke(QPainter &painter, const Stroke &s)
{
    QColor c = s.color;
    if (s.kind == Stroke::Marker)
        c.setAlphaF(MarkerAlpha);
    if (s.kind == Stroke::Brush) {
        // short round-ended pieces, each as wide as the brush was there (it is
        // solid, so where they overlap doesn't show)
        const auto samples = s.samples();
        if (samples.size() == 1) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(c);
            painter.drawEllipse(samples.first().at, samples.first().width / 2, samples.first().width / 2);
            return;
        }
        painter.setBrush(Qt::NoBrush);
        for (qsizetype i = 1; i < samples.size(); ++i) {
            painter.setPen(QPen(c, (samples.at(i - 1).width + samples.at(i).width) / 2, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(samples.at(i - 1).at, samples.at(i).at);
        }
        return;
    }
    if (s.points.size() == 1) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(c);
        painter.drawEllipse(s.points.first(), s.width / 2, s.width / 2);
        return;
    }
    // one path, one stroke: a see-through line doesn't darken where it crosses itself
    painter.setPen(QPen(c, s.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(Drawing::pathOf(s));
}

} // namespace

QRectF Stroke::bounds() const
{
    const qreal h = width / 2;
    return pointBounds(points).adjusted(-h, -h, h, h);
}

bool Stroke::operator==(const Stroke &o) const
{
    return kind == o.kind && color == o.color && width == o.width && points == o.points && pressures == o.pressures;
}

QList<Stroke::Sample> Stroke::samples() const
{
    QList<Sample> out;
    const qsizetype n = points.size();
    if (n == 0)
        return out;
    // never thinner than a sixth of the full width
    const auto w = [&](qsizetype i) {
        return width * (pressures.size() == n ? 0.16 + 0.84 * std::clamp(pressures.at(i), 0.0, 1.0) : 1.0);
    };
    out << Sample{points.first(), w(0)};
    if (n == 1)
        return out;
    const auto line = [&](QPointF a, qreal wa, QPointF b, qreal wb) {
        const int steps = std::max(1, int(std::ceil(QLineF(a, b).length() / 1.5)));
        for (int k = 1; k <= steps; ++k) {
            const qreal t = qreal(k) / steps;
            out << Sample{a + (b - a) * t, wa + (wb - wa) * t};
        }
    };
    // the same curve as pathOf(): through the midpoints, bending at the points
    QPointF from = points.first();
    qreal wFrom = w(0);
    for (qsizetype i = 1; i + 1 < n; ++i) {
        const QPointF c = points.at(i);
        const QPointF to = (points.at(i) + points.at(i + 1)) / 2;
        const qreal wc = w(i), wTo = (w(i) + w(i + 1)) / 2;
        const qreal len = QLineF(from, c).length() + QLineF(c, to).length();
        const int steps = std::max(1, int(std::ceil(len / 1.5)));
        for (int k = 1; k <= steps; ++k) {
            const qreal t = qreal(k) / steps, u = 1 - t;
            out << Sample{u * u * from + 2 * u * t * c + t * t * to, u * u * wFrom + 2 * u * t * wc + t * t * wTo};
        }
        from = to;
        wFrom = wTo;
    }
    line(from, wFrom, points.last(), w(n - 1));
    return out;
}

QPainterPath Stroke::outline() const
{
    QPainterPath path;
    const auto s = samples();
    if (s.isEmpty())
        return path;
    if (s.size() == 1) {
        path.addEllipse(s.first().at, s.first().width / 2, s.first().width / 2);
        return path;
    }
    // each side half a width off the centre line, joined by round ends
    const qsizetype n = s.size();
    QList<QPointF> tangents(n), left(n), right(n);
    for (qsizetype j = 0; j < n; ++j) {
        QPointF t = s.at(std::min(j + 1, n - 1)).at - s.at(std::max<qsizetype>(j - 1, 0)).at;
        const qreal len = std::hypot(t.x(), t.y());
        t = len > 0 ? t / len : (j > 0 ? tangents.at(j - 1) : QPointF(1, 0));
        tangents[j] = t;
        const QPointF normal(-t.y(), t.x());
        left[j] = s.at(j).at + normal * s.at(j).width / 2;
        right[j] = s.at(j).at - normal * s.at(j).width / 2;
    }
    const auto cap = [&](qsizetype j, qreal sign) {
        const QPointF t = tangents.at(j) * sign, normal(-tangents.at(j).y() * sign, tangents.at(j).x() * sign);
        const qreal r = s.at(j).width / 2;
        for (int k = 1; k < 8; ++k) {
            const qreal a = M_PI * k / 8;
            path.lineTo(s.at(j).at + (normal * std::cos(a) + t * std::sin(a)) * r);
        }
    };
    path.moveTo(left.first());
    for (qsizetype j = 1; j < n; ++j)
        path.lineTo(left.at(j));
    cap(n - 1, 1);
    for (qsizetype j = n - 1; j >= 0; --j)
        path.lineTo(right.at(j));
    cap(0, -1);
    path.closeSubpath();
    return path;
}

Drawing::Drawing(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::NoButton);
    setAntialiasing(true);
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500);
    connect(&m_saveTimer, &QTimer::timeout, this, &Drawing::save);
    // a file written by replacing it shows up as several changes
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(100);
    connect(&m_reloadTimer, &QTimer::timeout, this, &Drawing::onFileChanged);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_reloadTimer.start(); });
    // made straight into a window: its scene change came before this was a Drawing
    if (window()) {
        m_window = window();
        m_window->installEventFilter(this);
    }
}

Drawing::~Drawing()
{
    save();
}

// --- the file ------------------------------------------------------------------

void Drawing::setTarget(const QString &target)
{
    if (target == m_target)
        return;
    save(); // the last change goes to the drawing it was made on
    m_target = target;
    Q_EMIT targetChanged();
    resolve();
}

void Drawing::setNotesFolder(const QString &folder)
{
    if (folder == m_notesFolder)
        return;
    save();
    m_notesFolder = folder;
    Q_EMIT notesFolderChanged();
    resolve();
}

void Drawing::setNewName(const QString &name)
{
    if (name == m_newName)
        return;
    m_newName = name;
    Q_EMIT newNameChanged();
}

void Drawing::resolve()
{
    QString p;
    if (!m_target.isEmpty() && !m_notesFolder.isEmpty()) {
        p = Vault::resolve(m_target, m_notesFolder);
        if (p.isEmpty()) // not there (yet): where it would go
            p = QDir(Vault::attachmentFolder(m_notesFolder)).filePath(m_target);
    }
    if (p == m_path)
        return;
    m_path = p;
    Q_EMIT pathChanged();
    load();
}

void Drawing::load()
{
    m_saveTimer.stop();
    m_reloadTimer.stop();
    if (!m_watcher.files().isEmpty())
        m_watcher.removePaths(m_watcher.files());
    m_dirty = false;
    m_strokes.clear();
    m_diskHash.clear();
    QString error;
    if (!m_path.isEmpty()) {
        QFile f(m_path);
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray bytes = f.readAll();
            m_strokes = fromSvg(bytes);
            m_diskHash = sha1(bytes);
        } else if (f.exists()) {
            error = f.errorString();
        }
    }
    m_undo.clear();
    m_redo.clear();
    Q_EMIT historyChanged();
    setSelected({});
    setError(error);
    watch();
    changed(false);
}

void Drawing::watch()
{
    if (!m_path.isEmpty() && QFileInfo::exists(m_path) && !m_watcher.files().contains(m_path))
        m_watcher.addPath(m_path);
}

void Drawing::onFileChanged()
{
    watch(); // replaced files drop out of the watcher
    if (m_path.isEmpty() || m_dirty)
        return; // ours is newer: it will be written over it
    QFile f(m_path);
    QByteArray bytes;
    if (f.open(QIODevice::ReadOnly))
        bytes = f.readAll();
    else if (f.exists())
        return;
    if (sha1(bytes) == m_diskHash || (bytes.isEmpty() && m_diskHash.isEmpty()))
        return;
    // drawn elsewhere (another widget with this note): show that
    m_diskHash = bytes.isEmpty() ? QByteArray() : sha1(bytes);
    m_strokes = fromSvg(bytes);
    m_undo.clear();
    m_redo.clear();
    Q_EMIT historyChanged();
    setSelected({});
    changed(false);
}

bool Drawing::save()
{
    m_saveTimer.stop();
    if (!m_dirty)
        return false;

    // Nothing left: the file goes to the trash, the note forgets it
    if (m_strokes.isEmpty()) {
        if (!m_path.isEmpty() && QFileInfo::exists(m_path) && !(useTrash && QFile::moveToTrash(m_path)) && !QFile::remove(m_path)) {
            setError(tr("Could not remove the empty drawing %1").arg(m_path));
            return false;
        }
        m_dirty = false;
        m_diskHash.clear();
        if (!m_target.isEmpty()) {
            m_target.clear();
            m_path.clear();
            Q_EMIT targetChanged();
            Q_EMIT pathChanged();
            Q_EMIT removed();
        }
        setError({});
        return true;
    }

    const bool isNew = m_target.isEmpty();
    QString path = m_path;
    QString name = m_target;
    if (isNew) {
        if (m_notesFolder.isEmpty())
            return false;
        const QString folder = Vault::attachmentFolder(m_notesFolder);
        QDir().mkpath(folder);
        name = Vault::freeName(folder, m_newName.isEmpty() ? QStringLiteral("Drawing.svg") : m_newName);
        if (name.isEmpty()) {
            setError(tr("No free name for a drawing in %1").arg(folder));
            return false;
        }
        path = QDir(folder).filePath(name);
    }

    const QByteArray bytes = toSvg(m_strokes);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
        setError(tr("Could not save the drawing: %1").arg(f.errorString()));
        return false;
    }
    m_diskHash = sha1(bytes);
    m_dirty = false;
    setError({});
    if (isNew) {
        m_target = name;
        m_path = path;
        Q_EMIT targetChanged();
        Q_EMIT pathChanged();
        Q_EMIT created(name);
    }
    watch();
    return true;
}

void Drawing::setSaveDelay(int ms)
{
    if (ms == m_saveTimer.interval())
        return;
    m_saveTimer.setInterval(ms);
    Q_EMIT saveDelayChanged();
}

void Drawing::setError(const QString &e)
{
    if (e == m_error)
        return;
    m_error = e;
    Q_EMIT errorStringChanged();
}

void Drawing::setUseTrash(bool on)
{
    useTrash = on;
}

// --- SVG -----------------------------------------------------------------------

QPainterPath Drawing::pathOf(const Stroke &s)
{
    const auto &p = s.points;
    QPainterPath path;
    if (p.isEmpty())
        return path;
    path.moveTo(p.first());
    if (p.size() == 1) {
        path.lineTo(p.first());
        return path;
    }
    // through the midpoints, bending at the points: smooth, and close to the hand
    for (qsizetype i = 1; i + 1 < p.size(); ++i)
        path.quadTo(p.at(i), (p.at(i) + p.at(i + 1)) / 2);
    path.lineTo(p.last());
    return path;
}

QByteArray Drawing::toSvg(const QList<Stroke> &strokes)
{
    QRectF all;
    for (const Stroke &s : strokes)
        all = all.united(s.bounds());
    const QString w = num(std::max<qreal>(1, std::ceil(all.right() + 1)));
    const QString h = num(std::max<qreal>(1, std::ceil(all.bottom() + 1)));

    QString out;
    out += QLatin1String("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
    out += QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.1\" width=\"%1\" height=\"%2\" viewBox=\"0 0 %1 %2\">\n").arg(w, h);
    out += QLatin1String("<!-- Smooth Sticky Notes drawing: each path keeps the points it was drawn through (data-points) -->\n");
    for (const Stroke &s : strokes) {
        const auto &p = s.points;
        if (p.isEmpty())
            continue;
        QString pts;
        for (const QPointF &q : p) {
            if (!pts.isEmpty())
                pts += u' ';
            pts += num(q.x()) + u',' + num(q.y());
        }
        if (s.kind == Stroke::Brush) {
            // its outline, filled: other programs can't stroke a changing width
            const QPainterPath o = s.outline();
            QString d;
            for (int i = 0; i < o.elementCount(); ++i) {
                const auto e = o.elementAt(i);
                d += (d.isEmpty() ? QString() : QStringLiteral(" ")) + (e.isMoveTo() ? u'M' : u'L') + num(e.x) + u' ' + num(e.y);
            }
            d += QLatin1String(" Z");
            QString pressures;
            for (qreal q : s.pressures) {
                if (!pressures.isEmpty())
                    pressures += u' ';
                pressures += QString::number(std::round(q * 100) / 100);
            }
            out += QStringLiteral("<path data-tool=\"brush\" d=\"%1\" fill=\"%2\" stroke=\"none\" data-width=\"%3\" data-points=\"%4\" data-pressures=\"%5\"/>\n")
                       .arg(d, s.color.name(QColor::HexRgb), num(s.width), pts, pressures);
            continue;
        }
        QString d = u'M' + num(p.first().x()) + u' ' + num(p.first().y());
        if (p.size() == 1) {
            d += QLatin1String(" l 0 0");
        } else {
            for (qsizetype i = 1; i + 1 < p.size(); ++i) {
                const QPointF m = (p.at(i) + p.at(i + 1)) / 2;
                d += QStringLiteral(" Q%1 %2 %3 %4").arg(num(p.at(i).x()), num(p.at(i).y()), num(m.x()), num(m.y()));
            }
            d += QStringLiteral(" L%1 %2").arg(num(p.last().x()), num(p.last().y()));
        }
        const bool marker = s.kind == Stroke::Marker;
        out += QStringLiteral("<path data-tool=\"%1\" d=\"%2\" fill=\"none\" stroke=\"%3\"%4 stroke-width=\"%5\" "
                              "stroke-linecap=\"round\" stroke-linejoin=\"round\" data-points=\"%6\"/>\n")
                   .arg(marker ? QStringLiteral("marker") : QStringLiteral("pen"), d, s.color.name(QColor::HexRgb),
                        marker ? QStringLiteral(" stroke-opacity=\"%1\"").arg(MarkerAlpha) : QString(), num(s.width), pts);
    }
    out += QLatin1String("</svg>\n");
    return out.toUtf8();
}

QList<Stroke> Drawing::fromSvg(const QByteArray &svg, bool *ok)
{
    QList<Stroke> strokes;
    QXmlStreamReader xml(svg);
    bool sawSvg = false;
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (xml.name() == QLatin1String("svg")) {
            sawSvg = true;
            continue;
        }
        if (xml.name() != QLatin1String("path"))
            continue;
        const auto a = xml.attributes();
        const QString pts = a.value(QLatin1String("data-points")).toString();
        if (pts.isEmpty())
            continue;
        Stroke s;
        const auto tool = a.value(QLatin1String("data-tool"));
        s.kind = tool == QLatin1String("marker") ? Stroke::Marker : tool == QLatin1String("brush") ? Stroke::Brush : Stroke::Pen;
        const bool brush = s.kind == Stroke::Brush;
        s.color = QColor(a.value(brush ? QLatin1String("fill") : QLatin1String("stroke")).toString());
        if (!s.color.isValid())
            s.color = Qt::black;
        bool wOk = false;
        s.width = a.value(brush ? QLatin1String("data-width") : QLatin1String("stroke-width")).toDouble(&wOk);
        if (!wOk || s.width <= 0)
            s.width = 3;
        const auto pairs = QStringView(pts).split(u' ', Qt::SkipEmptyParts);
        for (const QStringView pair : pairs) {
            const qsizetype comma = pair.indexOf(u',');
            bool xOk = false, yOk = false;
            const qreal x = comma > 0 ? pair.left(comma).toDouble(&xOk) : 0;
            const qreal y = comma > 0 ? pair.mid(comma + 1).toDouble(&yOk) : 0;
            if (xOk && yOk)
                s.points << QPointF(x, y);
        }
        if (brush) {
            const auto values = a.value(QLatin1String("data-pressures")).split(u' ', Qt::SkipEmptyParts);
            for (const auto v : values)
                s.pressures << std::clamp(v.toDouble(), 0.0, 1.0);
            if (s.pressures.size() != s.points.size())
                s.pressures = QList<qreal>(s.points.size(), 1.0);
        }
        if (!s.points.isEmpty())
            strokes << s;
    }
    if (ok)
        *ok = sawSvg && !xml.hasError();
    return strokes;
}

// --- tools ---------------------------------------------------------------------

void Drawing::setEditing(bool on)
{
    if (on == m_editing)
        return;
    m_editing = on;
    setAcceptedMouseButtons(on ? Qt::LeftButton : Qt::NoButton);
    setAcceptHoverEvents(on);
    if (!on) {
        setSelected({});
        m_hovering = false;
        unsetCursor();
        save();
    } else {
        setCursor(Qt::CrossCursor);
    }
    Q_EMIT editingChanged();
    update();
}

void Drawing::setTool(Tool t)
{
    if (t == m_tool)
        return;
    if (t != Select)
        setSelected({});
    m_tool = t;
    Q_EMIT toolChanged();
    updateCursor(m_hover);
    update();
}

QColor Drawing::color() const
{
    if (m_color[m_tool].isValid())
        return m_color[m_tool];
    return m_tool == Marker ? QColor(0xf5, 0xc4, 0x00) : m_ink;
}

void Drawing::setColor(const QColor &c)
{
    if (c == m_color[m_tool])
        return;
    m_color[m_tool] = c;
    Q_EMIT toolChanged();
}

void Drawing::setThickness(int t)
{
    t = std::clamp(t, 0, 2);
    if (t == m_thickness[m_tool])
        return;
    m_thickness[m_tool] = t;
    Q_EMIT toolChanged();
    update();
}

void Drawing::setInk(const QColor &c)
{
    if (c == m_ink)
        return;
    m_ink = c;
    Q_EMIT inkChanged();
    if (!m_color[Pen].isValid())
        Q_EMIT toolChanged();
}

void Drawing::setAccent(const QColor &c)
{
    if (c == m_accent)
        return;
    m_accent = c;
    Q_EMIT accentChanged();
    update();
}

qreal Drawing::widthFor(Tool t, int size) const
{
    static const qreal pen[] = {1.5, 3, 6};
    static const qreal marker[] = {10, 16, 26};
    static const qreal eraser[] = {5, 11, 22}; // a radius
    static const qreal brush[] = {4, 8, 14};   // at full pressure
    size = std::clamp(size, 0, 2);
    switch (t) {
    case Pen:
        return pen[size];
    case Marker:
        return marker[size];
    case Eraser:
        return eraser[size];
    case Brush:
        return brush[size];
    case Select:
        break;
    }
    return 0;
}

qreal Drawing::extentBottom() const
{
    qreal b = 0;
    for (const Stroke &s : m_strokes)
        b = std::max(b, s.bounds().bottom());
    return b;
}

// --- changes -------------------------------------------------------------------

void Drawing::pushUndo()
{
    m_undo.append(m_strokes);
    if (m_undo.size() > UndoLimit)
        m_undo.removeFirst();
    m_redo.clear();
    Q_EMIT historyChanged();
}

void Drawing::beginChange()
{
    pushUndo();
}

void Drawing::changed(bool save)
{
    m_cacheValid = false;
    if (save) {
        m_dirty = true;
        m_saveTimer.start();
    }
    Q_EMIT strokesChanged();
    update();
}

void Drawing::undo()
{
    if (m_undo.isEmpty())
        return;
    m_redo.append(m_strokes);
    m_strokes = m_undo.takeLast();
    Q_EMIT historyChanged();
    setSelected({});
    changed();
}

void Drawing::redo()
{
    if (m_redo.isEmpty())
        return;
    m_undo.append(m_strokes);
    m_strokes = m_redo.takeLast();
    Q_EMIT historyChanged();
    setSelected({});
    changed();
}

void Drawing::beginStroke(QPointF at, qreal pressure, qint64 time)
{
    pushUndo();
    Stroke s;
    s.kind = m_tool == Marker ? Stroke::Marker : m_tool == Brush ? Stroke::Brush : Stroke::Pen;
    s.color = color();
    s.width = widthFor(m_tool == Marker || m_tool == Brush ? m_tool : Pen, thickness());
    s.points << at;
    if (s.kind == Stroke::Brush) {
        // a mouse starts light and gets heavier as it slows
        m_lastPressure = pressure >= 0 ? pressure : 0.45;
        m_lastTime = time;
        s.pressures << m_lastPressure;
    }
    m_strokes << s;
    m_drag = Drag::Stroke;
    m_cacheValid = false; // the cache without this line
    Q_EMIT strokesChanged();
    update();
}

void Drawing::extendStroke(QPointF to, qreal pressure, qint64 time)
{
    if (m_drag != Drag::Stroke || m_strokes.isEmpty())
        return;
    Stroke &s = m_strokes.last();
    const qreal dist = QLineF(s.points.last(), to).length();
    if (dist < 0.75)
        return;
    if (s.kind == Stroke::Brush) {
        if (pressure < 0) {
            // the mouse's speed (px/ms) stands in for pressure: fast is light
            const qreal dt = time > m_lastTime ? qreal(time - m_lastTime) : 16;
            const qreal target = std::clamp(1.05 - 0.45 * dist / dt, 0.25, 1.0);
            pressure = m_lastPressure * 0.65 + target * 0.35;
        }
        m_lastPressure = pressure;
        m_lastTime = time;
        s.pressures << pressure;
    }
    s.points << to;
    update();
}

void Drawing::endStroke()
{
    if (m_drag != Drag::Stroke)
        return;
    m_drag = Drag::None;
    changed();
}

void Drawing::eraseAlong(QPointF from, QPointF to, qreal radius)
{
    bool any = false;
    QList<Stroke> out;
    out.reserve(m_strokes.size());
    for (const Stroke &s : std::as_const(m_strokes)) {
        const qreal reach = radius + s.width / 2;
        const QRectF swept = QRectF(from, to).normalized().adjusted(-reach, -reach, reach, reach);
        if (!swept.intersects(pointBounds(s.points).adjusted(-1, -1, 1, 1))) {
            out << s;
            continue;
        }
        const bool pressured = s.pressures.size() == s.points.size();
        const auto pressureAt = [&](qsizetype i) { return pressured ? s.pressures.at(i) : 1.0; };
        // points where the eraser passes close enough, then what stays
        QList<QPointF> pts;
        QList<qreal> prs;
        const qreal step = std::max<qreal>(0.75, reach / 3);
        for (qsizetype i = 0; i < s.points.size(); ++i) {
            const QPointF p = s.points.at(i);
            pts << p;
            prs << pressureAt(i);
            if (i + 1 < s.points.size()) {
                const QPointF q = s.points.at(i + 1);
                const qreal len = QLineF(p, q).length();
                if (len > step && segmentDistance(p, q, from, to) < reach) {
                    const int n = int(std::ceil(len / step));
                    for (int k = 1; k < n; ++k) {
                        const qreal t = qreal(k) / n;
                        pts << p + (q - p) * t;
                        prs << pressureAt(i) + (pressureAt(i + 1) - pressureAt(i)) * t;
                    }
                }
            }
        }
        QList<Stroke> pieces;
        Stroke run = s;
        run.points.clear();
        run.pressures.clear();
        bool cut = false;
        const auto finish = [&] {
            if (run.points.size() >= 2) // shorter is a speck
                pieces << run;
            run.points.clear();
            run.pressures.clear();
        };
        for (qsizetype i = 0; i < pts.size(); ++i) {
            if (distToSegment(pts.at(i), from, to) < reach) {
                cut = true;
                finish();
            } else {
                run.points << pts.at(i);
                if (pressured)
                    run.pressures << prs.at(i);
            }
        }
        finish();
        if (!cut) {
            out << s;
            continue;
        }
        any = true;
        out << pieces;
    }
    if (!any)
        return;
    m_strokes = out;
    changed();
}

void Drawing::setSelected(const QList<int> &rows)
{
    if (rows == m_selected)
        return;
    m_selected = rows;
    Q_EMIT selectionChanged();
    update();
}

void Drawing::selectWithin(const QPolygonF &lasso)
{
    QList<int> rows;
    const QRectF r = lasso.boundingRect();
    if (lasso.size() < 3 || (r.width() < 4 && r.height() < 4)) {
        // a click: the topmost line under it
        const QPointF at = lasso.isEmpty() ? QPointF() : lasso.first();
        for (qsizetype i = m_strokes.size() - 1; i >= 0; --i) {
            QPainterPathStroker stroker;
            stroker.setWidth(m_strokes.at(i).width + 8);
            stroker.setCapStyle(Qt::RoundCap);
            QPainterPath path = pathOf(m_strokes.at(i));
            if (m_strokes.at(i).points.size() == 1)
                path.addEllipse(m_strokes.at(i).points.first(), 0.5, 0.5);
            if (stroker.createStroke(path).contains(at)) {
                rows << int(i);
                break;
            }
        }
    } else {
        for (qsizetype i = 0; i < m_strokes.size(); ++i) {
            const auto &pts = m_strokes.at(i).points;
            int inside = 0;
            for (const QPointF &p : pts)
                inside += lasso.containsPoint(p, Qt::OddEvenFill) ? 1 : 0;
            if (inside * 2 >= pts.size())
                rows << int(i);
        }
    }
    setSelected(rows);
}

void Drawing::selectAll()
{
    QList<int> rows;
    for (qsizetype i = 0; i < m_strokes.size(); ++i)
        rows << int(i);
    setSelected(rows);
}

void Drawing::clearSelection()
{
    setSelected({});
}

void Drawing::deleteSelection()
{
    if (m_selected.isEmpty())
        return;
    pushUndo();
    QList<int> rows = m_selected;
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int r : rows) {
        if (r >= 0 && r < m_strokes.size())
            m_strokes.removeAt(r);
    }
    setSelected({});
    changed();
}

void Drawing::clear()
{
    if (m_strokes.isEmpty())
        return;
    pushUndo();
    m_strokes.clear();
    setSelected({});
    changed();
}

QRectF Drawing::selectionFrame() const
{
    QRectF f;
    for (int r : m_selected) {
        if (r >= 0 && r < m_strokes.size())
            f = f.united(m_strokes.at(r).bounds());
    }
    return f;
}

void Drawing::moveSelection(QPointF by)
{
    if (m_selected.isEmpty())
        return;
    for (int r : std::as_const(m_selected)) {
        if (r < 0 || r >= m_strokes.size())
            continue;
        for (QPointF &p : m_strokes[r].points)
            p += by;
    }
    changed();
}

void Drawing::scaleSelection(const QRectF &to)
{
    const QRectF from = selectionFrame();
    if (m_selected.isEmpty() || from.width() <= 0 || from.height() <= 0 || to.width() <= 0 || to.height() <= 0)
        return;
    const qreal sx = to.width() / from.width();
    const qreal sy = to.height() / from.height();
    const qreal sw = std::sqrt(sx * sy);
    for (int r : std::as_const(m_selected)) {
        if (r < 0 || r >= m_strokes.size())
            continue;
        Stroke &s = m_strokes[r];
        for (QPointF &p : s.points)
            p = to.topLeft() + QPointF((p.x() - from.left()) * sx, (p.y() - from.top()) * sy);
        // widths grow with the lines (the frame, which reaches half a width
        // past the points, then lands on to)
        s.width *= sw;
    }
    changed();
}

// --- pointer and keys ----------------------------------------------------------

int Drawing::handleAt(QPointF p) const
{
    if (m_selected.isEmpty())
        return -1;
    const QRectF f = selectionFrame().adjusted(-FramePad, -FramePad, FramePad, FramePad);
    const QPointF corners[] = {f.topLeft(), f.topRight(), f.bottomRight(), f.bottomLeft()};
    for (int i = 0; i < 4; ++i) {
        if (QLineF(p, corners[i]).length() <= HandleRadius + 4)
            return i;
    }
    return -1;
}

void Drawing::updateCursor(QPointF p)
{
    if (!m_editing) {
        unsetCursor();
        return;
    }
    switch (m_tool) {
    case Pen:
    case Marker:
    case Brush:
        setCursor(Qt::CrossCursor);
        break;
    case Eraser:
        setCursor(m_hovering ? Qt::BlankCursor : Qt::CrossCursor); // its ring shows instead
        break;
    case Select: {
        const int h = handleAt(p);
        if (h >= 0)
            setCursor(h % 2 == 0 ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
        else if (m_drag == Drag::Move || (!m_selected.isEmpty() && selectionFrame().adjusted(-FramePad, -FramePad, FramePad, FramePad).contains(p)))
            setCursor(Qt::SizeAllCursor);
        else
            setCursor(Qt::ArrowCursor);
        break;
    }
    }
}

// A stylus's pressure (its mouse events carry it); -1 for a mouse
static qreal stylusPressure(const QPointerEvent *event)
{
    const auto *device = event->pointingDevice();
    if (!device || device->type() != QInputDevice::DeviceType::Stylus || event->points().isEmpty())
        return -1;
    const qreal p = event->points().first().pressure();
    return p > 0 ? p : -1;
}

void Drawing::mousePressEvent(QMouseEvent *event)
{
    if (m_stylusDown) {
        event->accept();
        return;
    }
    if (!m_editing || event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    pointerPress(event->position(), stylusPressure(event), event->timestamp());
    event->accept();
}

void Drawing::mouseMoveEvent(QMouseEvent *event)
{
    if (m_stylusDown) {
        event->accept();
        return;
    }
    pointerMove(event->position(), stylusPressure(event), event->timestamp());
    event->accept();
}

void Drawing::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_stylusDown)
        mouseUngrabEvent();
    event->accept();
}

void Drawing::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickPaintedItem::itemChange(change, value);
    if (change != ItemSceneChange)
        return;
    if (m_window)
        m_window->removeEventFilter(this);
    m_window = value.window;
    if (m_window)
        m_window->installEventFilter(this);
}

QQuickItem *Drawing::mouseItemAt(QQuickItem *item, QPointF scenePos) const
{
    if (!item->isVisible() || !item->isEnabled())
        return nullptr;
    const QPointF local = item->mapFromScene(scenePos);
    const auto children = item->childItems(); // bottom to top
    for (auto it = children.crbegin(); it != children.crend(); ++it) {
        if (QQuickItem *hit = mouseItemAt(*it, scenePos))
            return hit;
    }
    if ((item->acceptedMouseButtons() & Qt::LeftButton) && item->contains(local))
        return item;
    return nullptr;
}

bool Drawing::eventFilter(QObject *watched, QEvent *event)
{
    const auto type = event->type();
    if (type != QEvent::TabletPress && type != QEvent::TabletMove && type != QEvent::TabletRelease)
        return QQuickPaintedItem::eventFilter(watched, event);
    auto *t = static_cast<QTabletEvent *>(event);
    if (type == QEvent::TabletPress) {
        // only where a click would reach this (not a popup over it)
        if (!m_editing || t->button() != Qt::LeftButton || !m_window || mouseItemAt(m_window->contentItem(), t->scenePosition()) != this)
            return false;
        m_stylusDown = true;
        pointerPress(mapFromScene(t->scenePosition()), t->pressure(), t->timestamp());
    } else if (!m_stylusDown) {
        return false;
    } else if (type == QEvent::TabletMove) {
        pointerMove(mapFromScene(t->scenePosition()), t->pressure(), t->timestamp());
    } else {
        m_stylusDown = false;
        mouseUngrabEvent();
    }
    t->accept();
    return true;
}

void Drawing::pointerPress(QPointF p, qreal pressure, qint64 time)
{
    forceActiveFocus(Qt::MouseFocusReason);
    setKeepMouseGrab(true);
    m_pressAt = p;
    m_last = p;
    switch (m_tool) {
    case Pen:
    case Marker:
    case Brush:
        setSelected({});
        beginStroke(p, pressure, time);
        break;
    case Eraser:
        beginChange();
        m_drag = Drag::Erase;
        eraseAlong(p, p, widthFor(Eraser, thickness()));
        break;
    case Select:
        m_handle = handleAt(p);
        if (m_handle >= 0) {
            beginChange();
            m_drag = Drag::Scale;
            m_scaleFrom = selectionFrame();
        } else if (!m_selected.isEmpty() && selectionFrame().adjusted(-FramePad, -FramePad, FramePad, FramePad).contains(p)) {
            beginChange();
            m_drag = Drag::Move;
        } else {
            m_drag = Drag::Lasso;
            m_lasso = QPolygonF() << p;
        }
        break;
    }
}

void Drawing::pointerMove(QPointF p, qreal pressure, qint64 time)
{
    m_hover = p;
    switch (m_drag) {
    case Drag::Stroke:
        extendStroke(p, pressure, time);
        break;
    case Drag::Erase:
        eraseAlong(m_last, p, widthFor(Eraser, thickness()));
        update();
        break;
    case Drag::Lasso:
        m_lasso << p;
        update();
        break;
    case Drag::Move:
        // from where the drag began (the undo step), so it doesn't drift
        m_strokes = m_undo.last();
        moveSelection(p - m_pressAt);
        break;
    case Drag::Scale: {
        // the opposite corner stays; the frame keeps its shape
        const QRectF f = m_scaleFrom;
        const QPointF corners[] = {f.topLeft(), f.topRight(), f.bottomRight(), f.bottomLeft()};
        const QPointF anchor = corners[(m_handle + 2) % 4];
        const QPointF diag = corners[m_handle] - anchor;
        const qreal len2 = QPointF::dotProduct(diag, diag);
        if (len2 <= 0)
            break;
        qreal s = QPointF::dotProduct(p - anchor, diag) / len2;
        s = std::max(s, 8 / std::max(f.width(), f.height()));
        const QPointF corner = anchor + diag * s;
        m_strokes = m_undo.last();
        scaleSelection(QRectF(anchor, corner).normalized());
        break;
    }
    case Drag::None:
        break;
    }
    m_last = p;
}

void Drawing::mouseUngrabEvent()
{
    switch (m_drag) {
    case Drag::Stroke:
        endStroke();
        break;
    case Drag::Lasso:
        m_drag = Drag::None;
        selectWithin(m_lasso);
        m_lasso.clear();
        update();
        break;
    case Drag::Erase:
    case Drag::Move:
    case Drag::Scale:
        m_drag = Drag::None;
        // nothing changed after all: no undo step for it
        if (!m_undo.isEmpty() && m_undo.last() == m_strokes) {
            m_undo.removeLast();
            Q_EMIT historyChanged();
        }
        break;
    case Drag::None:
        break;
    }
    m_drag = Drag::None;
    setKeepMouseGrab(false);
    updateCursor(m_hover);
}

void Drawing::hoverMoveEvent(QHoverEvent *event)
{
    m_hover = event->position();
    m_hovering = true;
    updateCursor(m_hover);
    if (m_tool == Eraser)
        update();
}

void Drawing::hoverLeaveEvent(QHoverEvent *)
{
    m_hovering = false;
    updateCursor(m_hover);
    update();
}

void Drawing::keyPressEvent(QKeyEvent *event)
{
    if (!m_editing) {
        event->ignore();
        return;
    }
    if (event->key() == Qt::Key_Escape) {
        if (!m_selected.isEmpty())
            setSelected({});
        else
            Q_EMIT exitRequested();
    } else if (event->matches(QKeySequence::Undo)) {
        undo();
    } else if (event->matches(QKeySequence::Redo) || (event->modifiers() == Qt::ControlModifier && event->key() == Qt::Key_Y)) {
        redo();
    } else if (event->matches(QKeySequence::SelectAll)) {
        setTool(Select);
        selectAll();
    } else if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
        deleteSelection();
    } else {
        event->ignore();
        return;
    }
    event->accept();
}

void Drawing::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        m_cacheValid = false;
}

// --- painting ------------------------------------------------------------------

void Drawing::paint(QPainter *painter)
{
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1;
    const QSize px = (size() * dpr).toSize();
    if (px.isEmpty())
        return;
    if (!m_cacheValid || m_cache.size() != px) {
        m_cache = QImage(px, QImage::Format_ARGB32_Premultiplied);
        m_cache.setDevicePixelRatio(dpr);
        m_cache.fill(Qt::transparent);
        QPainter cp(&m_cache);
        cp.setRenderHint(QPainter::Antialiasing);
        const qsizetype n = m_strokes.size() - (m_drag == Drag::Stroke ? 1 : 0);
        for (qsizetype i = 0; i < n; ++i)
            paintStroke(cp, m_strokes.at(i));
        m_cacheValid = true;
    }
    painter->drawImage(QPointF(0, 0), m_cache);
    painter->setRenderHint(QPainter::Antialiasing);
    if (m_drag == Drag::Stroke && !m_strokes.isEmpty())
        paintStroke(*painter, m_strokes.last());

    if (!m_editing)
        return;

    if (m_drag == Drag::Lasso && m_lasso.size() > 1) {
        QPen pen(m_accent, 1, Qt::DashLine);
        painter->setPen(pen);
        painter->setBrush(QColor(m_accent.red(), m_accent.green(), m_accent.blue(), 24));
        painter->drawPolygon(m_lasso);
    }
    if (!m_selected.isEmpty()) {
        const QRectF f = selectionFrame().adjusted(-FramePad, -FramePad, FramePad, FramePad);
        painter->setPen(QPen(m_accent, 1, Qt::DashLine));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(f);
        painter->setPen(QPen(m_accent, 1.5));
        painter->setBrush(Qt::white);
        for (const QPointF &c : {f.topLeft(), f.topRight(), f.bottomRight(), f.bottomLeft()})
            painter->drawEllipse(c, HandleRadius, HandleRadius);
    }
    if (m_tool == Eraser && m_hovering) {
        const qreal r = widthFor(Eraser, thickness());
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(QColor(255, 255, 255, 170), 3));
        painter->drawEllipse(m_hover, r, r);
        painter->setPen(QPen(QColor(m_ink.red(), m_ink.green(), m_ink.blue(), 200), 1.2));
        painter->drawEllipse(m_hover, r, r);
    }
}

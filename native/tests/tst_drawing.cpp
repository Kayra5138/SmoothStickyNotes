#include "drawing.h"
#include "notefile.h"

#include <QDir>
#include <QPointingDevice>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTabletEvent>
#include <qpa/qwindowsysteminterface.h>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {

QByteArray readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

Stroke line(QList<QPointF> points, qreal width = 3, Stroke::Kind kind = Stroke::Pen, QColor color = QColor(0x26, 0x26, 0x26))
{
    Stroke s;
    s.kind = kind;
    s.color = color;
    s.width = width;
    s.points = points;
    return s;
}

// A drawing with these lines, as if drawn
void draw(Drawing &d, const QList<QPointF> &points)
{
    d.beginStroke(points.first());
    for (qsizetype i = 1; i < points.size(); ++i)
        d.extendStroke(points.at(i));
    d.endStroke();
}

} // namespace

class TestDrawing : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        Drawing::setUseTrash(false);
    }

    void svgRoundTrip()
    {
        const QList<Stroke> strokes = {
            line({{10, 10}, {20.5, 15}, {30, 12.3}}),
            line({{5, 40}, {90, 41}}, 16, Stroke::Marker, QColor(0xf5, 0xc4, 0x00)),
            line({{50, 50}}, 6, Stroke::Pen, QColor(0xe5, 0x48, 0x4d)), // a dot
        };
        const QByteArray svg = Drawing::toSvg(strokes);
        QVERIFY(svg.startsWith("<?xml"));
        QVERIFY(svg.contains("stroke-opacity=\"0.38\""));
        bool ok = false;
        QCOMPARE(Drawing::fromSvg(svg, &ok), strokes);
        QVERIFY(ok);
    }

    void foreignPathsAreIgnored()
    {
        const QByteArray svg = "<svg xmlns=\"http://www.w3.org/2000/svg\"><path d=\"M0 0 L10 10\"/></svg>";
        bool ok = false;
        QVERIFY(Drawing::fromSvg(svg, &ok).isEmpty());
        QVERIFY(ok);
    }

    void firstLineMakesTheFile()
    {
        QTemporaryDir dir;
        Drawing d;
        d.setNotesFolder(dir.path());
        d.setNewName(QStringLiteral("Groceries drawing.svg"));
        QSignalSpy created(&d, &Drawing::created);
        draw(d, {{10, 10}, {40, 30}, {60, 20}});
        QVERIFY(!d.empty());
        QVERIFY(d.save());
        QCOMPARE(created.count(), 1);
        QCOMPARE(created.first().first().toString(), QStringLiteral("Groceries drawing.svg"));
        QCOMPARE(d.target(), QStringLiteral("Groceries drawing.svg"));
        const QString path = QDir(dir.path()).filePath(QStringLiteral("attachments/Groceries drawing.svg"));
        QCOMPARE(d.path(), path);
        QCOMPARE(Drawing::fromSvg(readAll(path)), d.strokes());

        // a second drawing of the same name takes a free one
        Drawing d2;
        d2.setNotesFolder(dir.path());
        d2.setNewName(QStringLiteral("Groceries drawing.svg"));
        draw(d2, {{1, 1}, {5, 5}});
        QVERIFY(d2.save());
        QCOMPARE(d2.target(), QStringLiteral("Groceries drawing 1.svg"));
    }

    void savesAMomentAfterAChange()
    {
        QTemporaryDir dir;
        Drawing d;
        d.setSaveDelay(20);
        d.setNotesFolder(dir.path());
        d.setNewName(QStringLiteral("x.svg"));
        QSignalSpy created(&d, &Drawing::created);
        draw(d, {{10, 10}, {40, 30}});
        QTRY_COMPARE(created.count(), 1);
    }

    void otherViewsFollowTheFile()
    {
        QTemporaryDir dir;
        Drawing a;
        a.setNotesFolder(dir.path());
        a.setNewName(QStringLiteral("n drawing.svg"));
        draw(a, {{10, 10}, {40, 30}});
        QVERIFY(a.save());

        Drawing b;
        b.setNotesFolder(dir.path());
        b.setTarget(a.target());
        QCOMPARE(b.strokes(), a.strokes());

        draw(a, {{0, 50}, {80, 50}});
        QVERIFY(a.save());
        QTRY_COMPARE(b.strokes().size(), 2);
        QCOMPARE(b.strokes(), a.strokes());
    }

    void eraserSplitsALine()
    {
        Drawing d;
        d.setNotesFolder(QDir::tempPath());
        d.beginChange();
        // a long straight line: two points far apart
        draw(d, {{0, 10}, {100, 10}});
        d.eraseAlong({50, 0}, {50, 20}, 5);
        QCOMPARE(d.strokes().size(), 2);
        const Stroke left = d.strokes().at(0), right = d.strokes().at(1);
        QCOMPARE(left.points.first(), QPointF(0, 10));
        QCOMPARE(right.points.last(), QPointF(100, 10));
        // the gap: the eraser's radius plus half the line's width each side
        QVERIFY(left.points.last().x() <= 50 - 6.5 + 0.01);
        QVERIFY(left.points.last().x() > 40);
        QVERIFY(right.points.first().x() >= 50 + 6.5 - 0.01);
        QVERIFY(right.points.first().x() < 60);
    }

    void eraserLeavesFarLinesAlone()
    {
        Drawing d;
        draw(d, {{0, 10}, {100, 10}});
        const auto before = d.strokes();
        QSignalSpy changed(&d, &Drawing::strokesChanged);
        d.eraseAlong({50, 40}, {60, 40}, 5);
        QCOMPARE(changed.count(), 0);
        QCOMPARE(d.strokes(), before);
    }

    void eraserTakesDots()
    {
        Drawing d;
        draw(d, {{30, 30}});
        QCOMPARE(d.strokes().size(), 1);
        d.eraseAlong({31, 31}, {31, 31}, 5);
        QVERIFY(d.empty());
    }

    void erasingEverythingRemovesTheFile()
    {
        QTemporaryDir dir;
        Drawing d;
        d.setNotesFolder(dir.path());
        d.setNewName(QStringLiteral("gone.svg"));
        draw(d, {{10, 10}, {20, 10}});
        QVERIFY(d.save());
        const QString path = d.path();
        QVERIFY(QFile::exists(path));

        QSignalSpy removed(&d, &Drawing::removed);
        d.beginChange(); // as the eraser does when pressed
        d.eraseAlong({0, 10}, {30, 10}, 5);
        QVERIFY(d.empty());
        QVERIFY(d.save());
        QCOMPARE(removed.count(), 1);
        QVERIFY(!QFile::exists(path));
        QCOMPARE(d.target(), QString());

        // and undo brings it back, in a new file
        QSignalSpy created(&d, &Drawing::created);
        d.undo();
        QVERIFY(d.save());
        QCOMPARE(created.count(), 1);
        QVERIFY(QFile::exists(d.path()));
    }

    void undoAndRedo()
    {
        Drawing d;
        QVERIFY(!d.canUndo());
        draw(d, {{0, 0}, {10, 10}});
        draw(d, {{0, 20}, {10, 30}});
        QCOMPARE(d.strokes().size(), 2);
        QVERIFY(d.canUndo());
        d.undo();
        QCOMPARE(d.strokes().size(), 1);
        QVERIFY(d.canRedo());
        d.redo();
        QCOMPARE(d.strokes().size(), 2);
        d.undo();
        d.undo();
        QVERIFY(d.empty());
        QVERIFY(!d.canUndo());
        // drawing again forgets what could be redone
        draw(d, {{5, 5}, {6, 6}});
        QVERIFY(!d.canRedo());
    }

    void lassoSelectsLinesMostlyInside()
    {
        Drawing d;
        draw(d, {{10, 10}, {20, 10}, {30, 10}});   // inside
        draw(d, {{10, 80}, {20, 80}, {30, 80}});   // outside
        draw(d, {{35, 10}, {60, 10}, {90, 10}, {120, 10}}); // one point of four inside
        const QPolygonF lasso({{0, 0}, {40, 0}, {40, 40}, {0, 40}});
        d.selectWithin(lasso);
        QCOMPARE(d.selection(), QList<int>({0}));
    }

    void clickSelectsTheLineUnderIt()
    {
        Drawing d;
        draw(d, {{10, 10}, {90, 10}});
        draw(d, {{10, 50}, {90, 50}});
        d.selectWithin(QPolygonF({QPointF(50, 52)}));
        QCOMPARE(d.selection(), QList<int>({1}));
        d.selectWithin(QPolygonF({QPointF(50, 30)}));
        QVERIFY(!d.hasSelection());
    }

    void moveAndScaleTheSelection()
    {
        Drawing d;
        draw(d, {{10, 10}, {30, 20}, {50, 10}});
        draw(d, {{10, 80}, {50, 80}});
        d.selectWithin(QPolygonF({QPointF(30, 20)}));
        QCOMPARE(d.selection(), QList<int>({0}));
        const QRectF frame = d.selectionFrame();
        d.moveSelection({5, 7});
        QCOMPARE(d.selectionFrame(), frame.translated(5, 7));
        QCOMPARE(d.strokes().at(1).points.first(), QPointF(10, 80)); // the other stays

        const QRectF f = d.selectionFrame();
        const QRectF twice(f.topLeft(), f.size() * 2);
        d.scaleSelection(twice);
        const QRectF now = d.selectionFrame();
        QVERIFY(qAbs(now.left() - twice.left()) < 1e-6);
        QVERIFY(qAbs(now.top() - twice.top()) < 1e-6);
        QVERIFY(qAbs(now.width() - twice.width()) < 1e-6);
        QVERIFY(qAbs(now.height() - twice.height()) < 1e-6);
        QCOMPARE(d.strokes().at(0).width, 6.0);
    }

    void deleteTheSelection()
    {
        Drawing d;
        draw(d, {{10, 10}, {50, 10}});
        draw(d, {{10, 50}, {50, 50}});
        d.selectAll();
        QCOMPARE(d.selection().size(), 2);
        d.deleteSelection();
        QVERIFY(d.empty());
        QVERIFY(!d.hasSelection());
        d.undo();
        QCOMPARE(d.strokes().size(), 2);
    }

    void toolsKeepTheirOwnLook()
    {
        Drawing d;
        d.setInk(QColor(0x26, 0x26, 0x26));
        QCOMPARE(d.color(), QColor(0x26, 0x26, 0x26)); // the pen starts with the note's ink
        d.setColor(Qt::red);
        d.setThickness(2);
        d.setTool(Drawing::Marker);
        QCOMPARE(d.color(), QColor(0xf5, 0xc4, 0x00));
        QCOMPARE(d.thickness(), 1);
        draw(d, {{0, 0}, {10, 0}});
        QCOMPARE(d.strokes().last().kind, Stroke::Marker);
        QCOMPARE(d.strokes().last().width, d.widthFor(Drawing::Marker, 1));
        d.setTool(Drawing::Pen);
        QCOMPARE(d.color(), QColor(Qt::red));
        QCOMPARE(d.thickness(), 2);
    }

    void extentFollowsTheLowestLine()
    {
        Drawing d;
        QCOMPARE(d.extentBottom(), 0.0);
        draw(d, {{10, 10}, {20, 200}});
        QCOMPARE(d.extentBottom(), 200 + 1.5);
    }

    void brushFollowsTheMousesSpeed()
    {
        Drawing d;
        d.setTool(Drawing::Brush);
        d.beginStroke({0, 0}, -1, 1000);
        // slow: 1 px a millisecond … then fast: 8 px a millisecond
        qint64 t = 1000;
        qreal x = 0;
        for (int i = 0; i < 10; ++i)
            d.extendStroke({x += 2, 0}, -1, t += 10);
        const qreal slow = d.strokes().last().pressures.last();
        for (int i = 0; i < 10; ++i)
            d.extendStroke({x += 40, 0}, -1, t += 5);
        const qreal fast = d.strokes().last().pressures.last();
        d.endStroke();
        QVERIFY2(slow > 0.85, qPrintable(QString::number(slow)));
        QVERIFY2(fast < 0.4, qPrintable(QString::number(fast)));
        const Stroke s = d.strokes().last();
        QCOMPARE(s.kind, Stroke::Brush);
        QCOMPARE(s.pressures.size(), s.points.size());
        QCOMPARE(s.width, d.widthFor(Drawing::Brush, 1));
    }

    void brushTakesAStylussPressure()
    {
        Drawing d;
        d.setTool(Drawing::Brush);
        d.beginStroke({0, 0}, 0.2);
        d.extendStroke({10, 0}, 0.9);
        d.endStroke();
        QCOMPARE(d.strokes().last().pressures, QList<qreal>({0.2, 0.9}));
        // its width follows along the line
        const auto samples = d.strokes().last().samples();
        QVERIFY(samples.size() > 4);
        QVERIFY(samples.first().width < samples.last().width);
    }

    void brushInSvg()
    {
        Stroke b = line({{10, 10}, {30, 20}, {50, 12}}, 8, Stroke::Brush, QColor(0x1c, 0x7e, 0xd6));
        b.pressures = {0.3, 1, 0.55};
        const QByteArray svg = Drawing::toSvg({b});
        QVERIFY(svg.contains("data-tool=\"brush\""));
        QVERIFY(svg.contains("fill=\"#1c7ed6\""));
        QVERIFY(svg.contains("data-pressures=\"0.3 1 0.55\""));
        QCOMPARE(Drawing::fromSvg(svg), QList<Stroke>({b}));
        // its outline, for other programs, goes around the line
        const QPainterPath o = b.outline();
        QVERIFY(o.contains(QPointF(30, 18)));
        QVERIFY(!o.contains(QPointF(30, 40)));
    }

    void eraserKeepsTheBrushsPressures()
    {
        Drawing d;
        d.setTool(Drawing::Brush);
        d.beginStroke({0, 10}, 0.2);
        d.extendStroke({100, 10}, 1.0);
        d.endStroke();
        d.eraseAlong({50, 0}, {50, 20}, 5);
        QCOMPARE(d.strokes().size(), 2);
        for (const Stroke &s : d.strokes())
            QCOMPARE(s.pressures.size(), s.points.size());
        // pressure along the cut line, as it was there
        QVERIFY(d.strokes().at(0).pressures.last() < 0.6);
        QVERIFY(d.strokes().at(1).pressures.first() > 0.6);
    }

    void clearErasesAllAndCanBeUndone()
    {
        Drawing d;
        draw(d, {{0, 0}, {10, 10}});
        draw(d, {{0, 20}, {10, 30}});
        d.clear();
        QVERIFY(d.empty());
        d.undo();
        QCOMPARE(d.strokes().size(), 2);
    }

    void stylusInAWindow()
    {
        QQuickWindow w;
        w.resize(200, 200);
        auto *d = new Drawing(w.contentItem());
        d->setSize(QSizeF(200, 200));
        d->setEditing(true);
        d->setTool(Drawing::Brush);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        // through the platform's event path, as a real tablet's events come
        auto *stylus = new QPointingDevice(QStringLiteral("test stylus"), 4242, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                           QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
        QWindowSystemInterface::registerInputDevice(stylus);
        const auto send = [&](QPointF at, qreal pressure, Qt::MouseButtons buttons) {
            QWindowSystemInterface::handleTabletEvent(&w, stylus, at, w.mapToGlobal(at), buttons, pressure, 0, 0, 0, 0, 0);
            QWindowSystemInterface::flushWindowSystemEvents();
        };
        send({20, 20}, 0.25, Qt::LeftButton);
        send({60, 30}, 0.5, Qt::LeftButton);
        send({100, 40}, 0.95, Qt::LeftButton);
        send({100, 40}, 0, Qt::NoButton);
        QCOMPARE(d->strokes().size(), 1);
        const Stroke s = d->strokes().first();
        QCOMPARE(s.kind, Stroke::Brush);
        QCOMPARE(s.points.first(), QPointF(20, 20));
        QCOMPARE(s.pressures.first(), 0.25);
        QCOMPARE(s.pressures.last(), 0.95);

        // something clickable over the drawing (a popup) keeps the stylus
        auto *over = new QQuickItem(w.contentItem());
        over->setPosition({150, 150});
        over->setSize({50, 50});
        over->setAcceptedMouseButtons(Qt::LeftButton);
        send({170, 170}, 0.5, Qt::LeftButton);
        send({180, 180}, 0.5, Qt::LeftButton);
        send({180, 180}, 0, Qt::NoButton);
        QCOMPARE(d->strokes().size(), 1);
    }

    void noteLinksItsDrawing()
    {
        QTemporaryDir dir;
        const QString file = QDir(dir.path()).filePath(QStringLiteral("n.md"));
        {
            QFile f(file);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("---\ncolor: yellow\n---\nHello\n");
        }
        NoteFile note;
        note.setFolder(dir.path());
        note.setFileName(QStringLiteral("n.md"));
        QTRY_COMPARE(note.status(), NoteFile::Ready);
        QCOMPARE(note.drawing(), QString());
        QSignalSpy changed(&note, &NoteFile::drawingChanged);
        note.setDrawing(QStringLiteral("n drawing.svg"));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(readAll(file), QByteArray("---\ncolor: yellow\ndrawing: \"[[n drawing.svg]]\"\n---\nHello\n"));
        QCOMPARE(note.drawing(), QStringLiteral("n drawing.svg"));
        note.setDrawing(QString());
        QCOMPARE(readAll(file), QByteArray("---\ncolor: yellow\n---\nHello\n"));
    }

    void drawingLinkWrittenElsewhereIsRead()
    {
        QTemporaryDir dir;
        const QString file = QDir(dir.path()).filePath(QStringLiteral("n.md"));
        {
            QFile f(file);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("---\ndrawing: '[[my \"best\" sketch.svg|alias]]'\n---\nHi\n");
        }
        NoteFile note;
        note.setFolder(dir.path());
        note.setFileName(QStringLiteral("n.md"));
        QTRY_COMPARE(note.status(), NoteFile::Ready);
        QCOMPARE(note.drawing(), QStringLiteral("my \"best\" sketch.svg"));
    }
};

QTEST_MAIN(TestDrawing)
#include "tst_drawing.moc"


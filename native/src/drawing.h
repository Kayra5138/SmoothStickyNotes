#pragma once

#include <QByteArray>
#include <QColor>
#include <QFileSystemWatcher>
#include <QImage>
#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QPointer>
#include <QPolygonF>
#include <QQuickPaintedItem>
#include <QRectF>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// One line of a drawing, as drawn: the points the pointer went through. Its
// look comes from the tool; a marker is wide and see-through, a brush swells
// and thins with how hard (or, with a mouse, how slowly) it was drawn.
struct Stroke
{
    enum Kind { Pen, Marker, Brush };
    Kind kind = Pen;
    QColor color;   // the marker's see-through is not in it
    qreal width = 3; // a brush's, at full pressure
    QList<QPointF> points;
    QList<qreal> pressures; // a brush's, one per point (0…1)

    // A brush's centre line, finely: points with the width there
    struct Sample
    {
        QPointF at;
        qreal width;
    };
    QList<Sample> samples() const;
    // A brush's outline, to fill
    QPainterPath outline() const;

    QRectF bounds() const;
    bool operator==(const Stroke &o) const;
};

// The drawing over a note: freehand lines over the text and everything else,
// in the text's coordinates (it scrolls with it, and stays put when the text
// reflows). Kept in an attachment of its own, an SVG file any program can
// show; the note only links it ("drawing:" in its frontmatter).
//
// While editing, the pointer draws with the tool: pen, marker, an eraser that
// takes away only what it passes over (splitting lines), or a lasso that
// selects lines to move, resize or delete. Every change can be undone. The
// file is written a moment after a change, atomically, and watched: another
// widget showing the same note draws what this one wrote.
class Drawing : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    // The attachment's name (from the note); "" until something is drawn
    Q_PROPERTY(QString target READ target WRITE setTarget NOTIFY targetChanged)
    Q_PROPERTY(QString notesFolder READ notesFolder WRITE setNotesFolder NOTIFY notesFolderChanged)
    // The name a new drawing file gets ("<note> drawing.svg")
    Q_PROPERTY(QString newName READ newName WRITE setNewName NOTIFY newNameChanged)
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)

    // Taking the pointer and keys (drawing mode)
    Q_PROPERTY(bool editing READ editing WRITE setEditing NOTIFY editingChanged)
    Q_PROPERTY(Tool tool READ tool WRITE setTool NOTIFY toolChanged)
    // The current tool's color and thickness (0 fine, 1 medium, 2 bold); each tool
    // keeps its own
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY toolChanged)
    Q_PROPERTY(int thickness READ thickness WRITE setThickness NOTIFY toolChanged)
    // The pen's color until one is picked: the note's ink
    Q_PROPERTY(QColor ink READ ink WRITE setInk NOTIFY inkChanged)
    // The selection's frame
    Q_PROPERTY(QColor accent READ accent WRITE setAccent NOTIFY accentChanged)

    Q_PROPERTY(bool empty READ empty NOTIFY strokesChanged)
    Q_PROPERTY(int count READ count NOTIFY strokesChanged)
    // How far down the lines reach, so the note makes room for them
    Q_PROPERTY(qreal extentBottom READ extentBottom NOTIFY strokesChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    Q_PROPERTY(int saveDelay READ saveDelay WRITE setSaveDelay NOTIFY saveDelayChanged)

public:
    enum Tool { Pen, Marker, Eraser, Select, Brush };
    Q_ENUM(Tool)

    explicit Drawing(QQuickItem *parent = nullptr);
    ~Drawing() override;

    QString target() const { return m_target; }
    void setTarget(const QString &target);
    QString notesFolder() const { return m_notesFolder; }
    void setNotesFolder(const QString &folder);
    QString newName() const { return m_newName; }
    void setNewName(const QString &name);
    QString path() const { return m_path; }

    bool editing() const { return m_editing; }
    void setEditing(bool on);
    Tool tool() const { return m_tool; }
    void setTool(Tool t);
    QColor color() const;
    void setColor(const QColor &c);
    int thickness() const { return m_thickness[m_tool]; }
    void setThickness(int t);
    QColor ink() const { return m_ink; }
    void setInk(const QColor &c);
    QColor accent() const { return m_accent; }
    void setAccent(const QColor &c);

    bool empty() const { return m_strokes.isEmpty(); }
    int count() const { return int(m_strokes.size()); }
    qreal extentBottom() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool hasSelection() const { return !m_selected.isEmpty(); }
    QString errorString() const { return m_error; }
    int saveDelay() const { return m_saveTimer.interval(); }
    void setSaveDelay(int ms);

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void deleteSelection();
    // Erases everything (it can be undone)
    Q_INVOKABLE void clear();
    // Writes a pending change now; false if nothing was written
    Q_INVOKABLE bool save();

    // --- what the pointer does (public for tests) ---------------------------
    // pressure: a stylus's; < 0 from a mouse (the brush then follows its speed)
    void beginStroke(QPointF at, qreal pressure = -1, qint64 time = 0);
    void extendStroke(QPointF to, qreal pressure = -1, qint64 time = 0);
    void endStroke();
    // Takes away what lies within radius of the segment
    void eraseAlong(QPointF from, QPointF to, qreal radius);
    // Selects the lines mostly inside the lasso (a click: the line under it)
    void selectWithin(const QPolygonF &lasso);
    void moveSelection(QPointF by);
    // Scales the selection so its frame becomes to (line widths follow)
    void scaleSelection(const QRectF &to);
    QRectF selectionFrame() const;
    // One undo step for the moves and scales of one drag
    void beginChange();

    const QList<Stroke> &strokes() const { return m_strokes; }
    QList<int> selection() const { return m_selected; }
    qreal widthFor(Tool t, int thickness) const;

    static QByteArray toSvg(const QList<Stroke> &strokes);
    // Lines this program wrote; anything else in the file is not ours to show
    static QList<Stroke> fromSvg(const QByteArray &svg, bool *ok = nullptr);
    static QPainterPath pathOf(const Stroke &s);
    // For tests: an emptied drawing's file is deleted, not moved to the trash
    static void setUseTrash(bool on);

    void paint(QPainter *painter) override;

Q_SIGNALS:
    void targetChanged();
    void notesFolderChanged();
    void newNameChanged();
    void pathChanged();
    void editingChanged();
    void toolChanged();
    void inkChanged();
    void accentChanged();
    void strokesChanged();
    void historyChanged();
    void selectionChanged();
    void errorStringChanged();
    void saveDelayChanged();
    // The first line made a new file: the note should link it
    void created(const QString &name);
    // Everything was erased: the file is gone (to the trash), unlink it
    void removed();
    // Esc with nothing selected: leave drawing mode
    void exitRequested();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    // a stylus's own events reach only the window: taken there
    bool eventFilter(QObject *watched, QEvent *event) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    enum class Drag { None, Stroke, Erase, Lasso, Move, Scale };
    // The corner of the selection frame at a point (0…3), or -1
    int handleAt(QPointF p) const;
    void updateCursor(QPointF p);
    // a mouse or a stylus (pressure < 0: a mouse)
    void pointerPress(QPointF p, qreal pressure, qint64 time);
    void pointerMove(QPointF p, qreal pressure, qint64 time);
    // The item a click at this point (the window's) would reach
    QQuickItem *mouseItemAt(QQuickItem *item, QPointF scenePos) const;
    void pushUndo();
    void changed(bool save = true);
    void setSelected(const QList<int> &rows);
    void setError(const QString &e);
    void resolve();
    void load();
    void watch();
    void onFileChanged();

    QString m_target;
    QString m_notesFolder;
    QString m_newName;
    QString m_path;

    bool m_editing = false;
    Tool m_tool = Pen;
    QColor m_color[5];
    int m_thickness[5] = {1, 1, 1, 1, 1};
    // the brush with a mouse: when the last point came, and the pressure it got
    qint64 m_lastTime = 0;
    qreal m_lastPressure = 0.5;
    // a stylus is drawing: the mouse events some platforms add are the same moves
    bool m_stylusDown = false;
    QPointer<QQuickWindow> m_window;
    QColor m_ink = Qt::black;
    QColor m_accent = QColor(0x3d, 0xae, 0xe9);

    QList<Stroke> m_strokes;
    QList<QList<Stroke>> m_undo;
    QList<QList<Stroke>> m_redo;
    QList<int> m_selected;

    Drag m_drag = Drag::None;
    QPointF m_last;
    QPolygonF m_lasso;
    int m_handle = -1;
    QRectF m_scaleFrom;
    QPointF m_pressAt;
    QPointF m_hover;
    bool m_hovering = false;

    // Finished lines, drawn once (the line being drawn goes on top)
    QImage m_cache;
    bool m_cacheValid = false;

    bool m_dirty = false;
    QByteArray m_diskHash;
    QString m_error;
    QTimer m_saveTimer;
    QTimer m_reloadTimer;
    QFileSystemWatcher m_watcher;
};

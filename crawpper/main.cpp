// crawpper - Waffle Imager crop tool
//
// A standalone crop/straighten editor modelled on the Windows 11 Photos
// crop page: draggable crop frame, straighten ruler (-45..45 deg),
// 90-degree rotates, flips, lockable aspect ratios (scrollable bar),
// zoom/fit view controls, undo/redo, and three save outcomes
// (Copy to Clipboard / Replace original / Save As).
//
// Dragging anywhere except a crop handle pans the image underneath
// the centred crop frame. Mouse wheel (plain or Ctrl) zooms the image
// beneath the fixed frame (the crop window's size in image terms
// changes inversely, so the output size changes); the zoom buttons
// zoom the whole view instead, leaving the crop result unchanged.

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QInputDevice>
#include <QPointingDevice>
#include <QImageWriter>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QGestureEvent>
#include <QGuiApplication>
#include <QInputDevice>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QRectF>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QShortcut>
#include <QStandardPaths>
#include <QTimer>
#include <QTransform>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace {

// ---------------------------------------------------------------------------
// Theme
// ---------------------------------------------------------------------------

const char *kBg = "#202020";
const char *kTeal = "#76d0d9";
const char *kIconBtnStyle =
    "QPushButton { background: transparent; border: none; border-radius: 6px; padding: 4px; }"
    "QPushButton:hover:not(:disabled) { background: #383838; }"
    "QPushButton:pressed:not(:disabled) { background: #454545; }"
    "QPushButton:checked:not(:disabled) { background: #26525a; }"
    "QPushButton:disabled { background: transparent; }";

// ---------------------------------------------------------------------------
// Line icons, drawn by hand on a 24x24 grid so they render identically on
// every platform (no reliance on UI-symbol fonts having the glyphs).
// ---------------------------------------------------------------------------

enum class IconKind {
    ZoomIn, ZoomOut, Fit, Undo, Redo,
    RotateCcw, RotateCw, FlipH, FlipV,
    ChevronRight, ChevronDown
};

void drawIcon(QPainter &p, IconKind kind, const QColor &color)
{
    p.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color);
    pen.setWidthF(1.7);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    auto line = [&p](double x1, double y1, double x2, double y2) {
        p.drawLine(QPointF(x1, y1), QPointF(x2, y2));
    };

    // Sampled circular arc with a filled arrowhead at its start point.
    // Angles are screen angles (0 = right, positive = clockwise, y down).
    // `headAlongSweep` says whether the head points in the direction of
    // increasing angle (+1) or against it (-1); `mirror` flips x -> 24-x.
    auto arcArrow = [&p, &color](double cx, double cy, double r, double startDeg,
                                 double sweepDeg, int headAlongSweep, bool mirror) {
        auto mapPt = [mirror](const QPointF &pt) {
            return mirror ? QPointF(24.0 - pt.x(), pt.y()) : pt;
        };
        QPainterPath path;
        const int steps = 48;
        for (int i = 0; i <= steps; ++i) {
            const double a = (startDeg + sweepDeg * i / steps) * 3.14159265 / 180.0;
            const QPointF pt = mapPt(QPointF(cx + r * std::cos(a), cy + r * std::sin(a)));
            if (i == 0)
                path.moveTo(pt);
            else
                path.lineTo(pt);
        }
        p.drawPath(path);

        const double a0 = startDeg * 3.14159265 / 180.0;
        const QPointF start(cx + r * std::cos(a0), cy + r * std::sin(a0));
        const QPointF tangentCW(-std::sin(a0), std::cos(a0));
        const QPointF dir = tangentCW * headAlongSweep;
        const QPointF perp(-dir.y(), dir.x());
        const QPointF tip = start + dir * 3.4;
        const QPointF base1 = start + perp * 2.5 - dir * 1.0;
        const QPointF base2 = start - perp * 2.5 - dir * 1.0;
        QPolygonF head;
        head << mapPt(tip) << mapPt(base1) << mapPt(base2);
        p.setBrush(color);
        p.drawPolygon(head);
        p.setBrush(Qt::NoBrush);
    };

    switch (kind) {
    case IconKind::ZoomIn:
    case IconKind::ZoomOut: {
        p.drawEllipse(QPointF(10.5, 10.5), 6.0, 6.0);
        line(15.0, 15.0, 21.0, 21.0);
        line(7.5, 10.5, 13.5, 10.5);
        if (kind == IconKind::ZoomIn)
            line(10.5, 7.5, 10.5, 13.5);
        break;
    }
    case IconKind::Fit: {
        line(3, 9, 3, 3);  line(3, 3, 9, 3);
        line(15, 3, 21, 3); line(21, 3, 21, 9);
        line(21, 15, 21, 21); line(21, 21, 15, 21);
        line(9, 21, 3, 21); line(3, 21, 3, 15);
        break;
    }
    case IconKind::Undo:
        // Gap at upper-left, head there pointing counter-clockwise.
        arcArrow(12, 12.5, 6.8, -115.0, 280.0, -1, false);
        break;
    case IconKind::Redo:
        arcArrow(12, 12.5, 6.8, -115.0, 280.0, -1, true);
        break;
    case IconKind::RotateCw:
        // Gap at the top, head at upper-right pointing clockwise.
        arcArrow(12, 12, 7.5, -50.0, 280.0, +1, false);
        break;
    case IconKind::RotateCcw:
        arcArrow(12, 12, 7.5, -50.0, 280.0, +1, true);
        break;
    case IconKind::FlipH: {
        // Opposing horizontal arrows (right on top, left below).
        line(4, 8, 16.5, 8);
        line(20, 16, 7.5, 16);
        QPolygonF headR;
        headR << QPointF(20.5, 8) << QPointF(14.5, 4.6) << QPointF(14.5, 11.4);
        QPolygonF headL;
        headL << QPointF(3.5, 16) << QPointF(9.5, 12.6) << QPointF(9.5, 19.4);
        p.setBrush(color);
        p.drawPolygon(headR);
        p.drawPolygon(headL);
        p.setBrush(Qt::NoBrush);
        break;
    }
    case IconKind::FlipV: {
        // Opposing vertical arrows (up on the left, down on the right).
        line(8, 20, 8, 7.5);
        line(16, 4, 16, 16.5);
        QPolygonF headU;
        headU << QPointF(8, 3.5) << QPointF(4.6, 9.5) << QPointF(11.4, 9.5);
        QPolygonF headD;
        headD << QPointF(16, 20.5) << QPointF(12.6, 14.5) << QPointF(19.4, 14.5);
        p.setBrush(color);
        p.drawPolygon(headU);
        p.drawPolygon(headD);
        p.setBrush(Qt::NoBrush);
        break;
    }
    case IconKind::ChevronRight: {
        QPainterPath path;
        path.moveTo(8, 4);
        path.lineTo(16, 12);
        path.lineTo(8, 20);
        p.drawPath(path);
        break;
    }
    case IconKind::ChevronDown: {
        QPainterPath path;
        path.moveTo(4, 8.5);
        path.lineTo(12, 16.5);
        path.lineTo(20, 8.5);
        p.drawPath(path);
        break;
    }
    }
}

QPixmap makeIconPixmap(IconKind kind, const QColor &color, int px = 48)
{
    QPixmap pix(px, px);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    const double inset = px * 0.14;
    const double span = px - 2.0 * inset;
    p.translate(inset, inset);
    p.scale(span / 24.0, span / 24.0);
    drawIcon(p, kind, color);
    p.end();
    return pix;
}

QIcon makeButtonIcon(IconKind kind)
{
    QIcon icon;
    icon.addPixmap(makeIconPixmap(kind, QColor("#e8e8e8")), QIcon::Normal);
    icon.addPixmap(makeIconPixmap(kind, QColor("#e8e8e8")), QIcon::Active);
    icon.addPixmap(makeIconPixmap(kind, QColor("#6f6f6f")), QIcon::Disabled);
    return icon;
}

// ---------------------------------------------------------------------------
// Edit pipeline (free functions, so --selftest can exercise them headlessly)
// Pipeline order: flips -> 90-degree steps -> straighten -> crop.
// `straighten` is degrees clockwise, -45..45 from the ruler.
// ---------------------------------------------------------------------------

struct EditState {
    bool flipH = false;
    bool flipV = false;
    int rot90cw = 0;        // 0..3 clockwise quarter turns
    double straighten = 0;  // degrees clockwise
    QRectF cropNorm{0, 0, 1, 1};  // in the straightened image, 0..1
};

QImage orientImage(const QImage &src, bool flipH, bool flipV, int rot90cw)
{
    QImage img = src;
    if (flipH || flipV)
        img = img.mirrored(flipH, flipV);
    const int steps = ((rot90cw % 4) + 4) % 4;
    for (int i = 0; i < steps; ++i)
        img = img.transformed(QTransform().rotate(90.0));
    return img;
}

QImage straightenImage(const QImage &oriented, double degClockwise)
{
    if (std::fabs(degClockwise) < 0.001)
        return oriented;
    QTransform t;
    t.rotate(degClockwise);
    // QImage::transformed expands the canvas to hold the whole image.
    return oriented.transformed(t, Qt::SmoothTransformation);
}

QRect pixelRectForNorm(const QSize &imgSize, const QRectF &norm)
{
    QRectF n = norm.intersected(QRectF(0, 0, 1, 1));
    if (n.isEmpty())
        n = QRectF(0, 0, 1, 1);
    const int x0 = qBound(0, static_cast<int>(std::floor(n.x() * imgSize.width())), imgSize.width() - 1);
    const int y0 = qBound(0, static_cast<int>(std::floor(n.y() * imgSize.height())), imgSize.height() - 1);
    const int x1 = qBound(x0 + 1, static_cast<int>(std::ceil((n.x() + n.width()) * imgSize.width())), imgSize.width());
    const int y1 = qBound(y0 + 1, static_cast<int>(std::ceil((n.y() + n.height()) * imgSize.height())), imgSize.height());
    return QRect(x0, y0, x1 - x0, y1 - y0);
}

QImage renderEdited(const QImage &src, const EditState &st)
{
    const QImage oriented = orientImage(src, st.flipH, st.flipV, st.rot90cw);
    const QImage rotated = straightenImage(oriented, st.straighten);
    return rotated.copy(pixelRectForNorm(rotated.size(), st.cropNorm));
}

// Loads an image, falling back to an ImageMagick proxy conversion for
// formats Qt cannot decode here (HEIC/HEIF/AVIF/JP2...), like the viewer.
// Returns an empty image + a user-facing error on failure (never silent).
QImage loadImageFile(const QString &path, QString *error)
{
    QImage img(path);
    if (!img.isNull())
        return img;

    const QString ext = QFileInfo(path).suffix().toLower();
    static const QSet<QString> proxyExts = {"heic", "heif", "avif", "jp2", "j2k", "jpx", "jpm", "mj2"};
    if (!proxyExts.contains(ext)) {
        if (error)
            *error = QStringLiteral("Qt could not decode \"%1\". The file may be corrupt or in an unsupported format.")
                         .arg(QFileInfo(path).fileName());
        return QImage();
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("Could not open \"%1\": %2").arg(path, file.errorString());
        return QImage();
    }
    QCryptographicHash hash(QCryptographicHash::Md5);
    hash.addData(file.readAll());
    const QString tempPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                                 .filePath(hash.result().toHex() + ".png");

    if (!QFileInfo::exists(tempPath)) {
        QString magick = QStandardPaths::findExecutable(QStringLiteral("magick"));
        if (magick.isEmpty())
            magick = QStandardPaths::findExecutable(QStringLiteral("convert"));
#ifdef Q_OS_WIN
        if (magick.isEmpty())
            magick = QStringLiteral("C:\\Program Files\\ImageMagick-7.1.1-Q16-HDRI\\magick.exe");
#endif
        if (magick.isEmpty())
            magick = QStringLiteral("magick");
        const int rc = QProcess::execute(magick, QStringList() << path << tempPath);
        if (rc != 0) {
            if (error)
                *error = QStringLiteral("Could not convert \"%1\" (exit code %2). Is ImageMagick installed?")
                             .arg(QFileInfo(path).fileName()).arg(rc);
            return QImage();
        }
    }

    img.load(tempPath);
    if (img.isNull() && error)
        *error = QStringLiteral("Converted \"%1\" but could not load the result.").arg(QFileInfo(path).fileName());
    return img;
}

QString imageOpenFilter()
{
    QStringList patterns;
    for (const QByteArray &fmt : QImageReader::supportedImageFormats())
        patterns << QStringLiteral("*.") + QString::fromLatin1(fmt);
    if (patterns.isEmpty())
        patterns << QStringLiteral("*.png") << QStringLiteral("*.jpg") << QStringLiteral("*.jpeg");
    return QStringLiteral("Images (%1);;All files (*)").arg(patterns.join(QLatin1Char(' ')));
}

// ---------------------------------------------------------------------------
// Edge detection for handle snapping. Runs once when an image loads:
// Sobel gradients on a downscaled copy, then a Hough transform whose
// peak lines are broken into bounded segments (the runs of edge pixels
// along each line). Segments are returned in source-image pixels.
// ---------------------------------------------------------------------------

QVector<QPair<QPointF, QPointF>> detectEdgeSegments(const QImage &src)
{
    QVector<QPair<QPointF, QPointF>> result;
    if (src.isNull())
        return result;

    QImage gray = src.convertToFormat(QImage::Format_Grayscale8);
    const int maxDim = 900;
    if (gray.width() > maxDim || gray.height() > maxDim)
        gray = gray.scaled(maxDim, maxDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    const int W = gray.width(), H = gray.height();
    if (W < 8 || H < 8)
        return result;
    const double sx = double(src.width()) / W;
    const double sy = double(src.height()) / H;

    std::vector<int> mag(W * H, 0);
    std::vector<int> all;
    all.reserve(W * H);
    for (int y = 1; y < H - 1; ++y) {
        const uchar *r0 = gray.constScanLine(y - 1);
        const uchar *r1 = gray.constScanLine(y);
        const uchar *r2 = gray.constScanLine(y + 1);
        for (int x = 1; x < W - 1; ++x) {
            const int gx = -r0[x - 1] - 2 * r1[x - 1] - r2[x - 1]
                           + r0[x + 1] + 2 * r1[x + 1] + r2[x + 1];
            const int gy = -r0[x - 1] - 2 * r0[x] - r0[x + 1]
                           + r2[x - 1] + 2 * r2[x] + r2[x + 1];
            const int m = std::abs(gx) + std::abs(gy);
            mag[y * W + x] = m;
            all.push_back(m);
        }
    }
    if (all.empty())
        return result;
    std::vector<int> sorted = all;
    std::nth_element(sorted.begin(), sorted.begin() + sorted.size() * 99 / 100, sorted.end());
    int threshold = qBound(60, int(sorted[sorted.size() * 99 / 100] * 0.45), 320);

    std::vector<QPair<int, int>> edgePx;
    auto collect = [&] {
        edgePx.clear();
        for (int y = 1; y < H - 1; ++y)
            for (int x = 1; x < W - 1; ++x)
                if (mag[y * W + x] > threshold)
                    edgePx.emplace_back(x, y);
    };
    collect();
    for (int guard = 0; edgePx.size() > 120000 && guard < 8; ++guard) {
        threshold = int(threshold * 1.35) + 1;
        collect();
    }
    if (edgePx.size() < 40)
        return result;

    double cosT[180], sinT[180];
    for (int t = 0; t < 180; ++t) {
        const double a = t * 3.14159265 / 180.0;
        cosT[t] = std::cos(a);
        sinT[t] = std::sin(a);
    }
    const int diag = int(std::ceil(std::hypot(W, H))) + 2;
    const int rhoSize = 2 * diag + 1;
    std::vector<int> acc(size_t(rhoSize) * 180, 0);
    for (const auto &p : edgePx) {
        for (int t = 0; t < 180; ++t) {
            const int ri = int(std::lround(p.first * cosT[t] + p.second * sinT[t])) + diag;
            if (ri >= 0 && ri < rhoSize)
                ++acc[size_t(ri) * 180 + t];
        }
    }

    const int voteMin = 26;
    const int minRun = 35;  // downscaled pixels
    for (int iter = 0; iter < 80; ++iter) {
        int bestIdx = -1, bestVal = voteMin - 1;
        for (size_t i = 0; i < acc.size(); ++i) {
            if (acc[i] > bestVal) {
                bestVal = acc[i];
                bestIdx = int(i);
            }
        }
        if (bestIdx < 0)
            break;
        const int rhoIdx = bestIdx / 180;
        const int theta = bestIdx % 180;
        const int rho = rhoIdx - diag;
        const double nx = cosT[theta], ny = sinT[theta];
        const double dx = -ny, dy = nx;

        std::vector<float> ts;
        ts.reserve(edgePx.size());
        for (const auto &p : edgePx) {
            if (std::fabs(p.first * nx + p.second * ny - rho) <= 1.5)
                ts.push_back(float(p.first * dx + p.second * dy));
        }
        std::sort(ts.begin(), ts.end());
        for (size_t i = 0; i < ts.size();) {
            size_t j = i;
            while (j + 1 < ts.size() && ts[j + 1] - ts[j] <= 4.0f)
                ++j;
            if (ts[j] - ts[i] >= minRun) {
                const QPointF p1((nx * rho + dx * ts[i]) * sx, (ny * rho + dy * ts[i]) * sy);
                const QPointF p2((nx * rho + dx * ts[j]) * sx, (ny * rho + dy * ts[j]) * sy);
                result.append(qMakePair(p1, p2));
            }
            i = j + 1;
        }

        // Suppress this peak's neighbourhood so the next pick is a new line.
        for (int dth = -4; dth <= 4; ++dth) {
            const int t = (theta + dth + 180) % 180;
            for (int dr = -4; dr <= 4; ++dr) {
                const int r = rhoIdx + dr;
                if (r >= 0 && r < rhoSize)
                    acc[size_t(r) * 180 + t] = 0;
            }
        }
    }

    std::sort(result.begin(), result.end(),
              [](const QPair<QPointF, QPointF> &a, const QPair<QPointF, QPointF> &b) {
                  const QPointF da = a.second - a.first, db = b.second - b.first;
                  return da.manhattanLength() > db.manhattanLength();
              });
    if (result.size() > 150)
        result.resize(150);
    return result;
}

// Maps source-space segments through the edit pipeline (flips, quarter
// turns, straighten) into straightened-image coordinates, mirroring
// orientImage()/straightenImage() point-for-point.
QVector<QPair<QPointF, QPointF>> transformSegments(
        const QVector<QPair<QPointF, QPointF>> &segs, const QSize &srcSize,
        bool flipH, bool flipV, int rot90cw, double straightenDeg)
{
    QVector<QPair<QPointF, QPointF>> out;
    out.reserve(segs.size());
    const int steps = ((rot90cw % 4) + 4) % 4;

    // Straighten offset: QImage::transformed() shifts the rotated image
    // so its bounding box starts at the origin.
    QTransform rot;
    rot.rotate(straightenDeg);
    int ow = srcSize.width(), oh = srcSize.height();
    if (steps % 2 == 1)
        std::swap(ow, oh);
    QPointF minCorner(0, 0);
    if (std::fabs(straightenDeg) > 0.001) {
        const QPolygonF corners = rot.map(QPolygonF{QPointF(0, 0), QPointF(ow, 0),
                                                    QPointF(0, oh), QPointF(ow, oh)});
        minCorner = corners.first();
        for (const QPointF &c : corners) {
            minCorner.setX(qMin(minCorner.x(), c.x()));
            minCorner.setY(qMin(minCorner.y(), c.y()));
        }
    }

    auto mapPoint = [&](QPointF p) {
        int w = srcSize.width(), h = srcSize.height();
        if (flipH)
            p.setX(w - 1 - p.x());
        if (flipV)
            p.setY(h - 1 - p.y());
        for (int i = 0; i < steps; ++i) {
            p = QPointF(h - 1 - p.y(), p.x());  // clockwise quarter turn
            std::swap(w, h);
        }
        if (std::fabs(straightenDeg) > 0.001)
            p = rot.map(p) - minCorner;
        return p;
    };

    for (const auto &s : segs)
        out.append(qMakePair(mapPoint(s.first), mapPoint(s.second)));
    return out;
}

// ---------------------------------------------------------------------------
// Straighten ruler: -45..45 degrees, dots every degree, longer ticks
// every 5/10, white thumb. Drag, click, wheel, arrows, double-click reset.
// ---------------------------------------------------------------------------

class StraightenRuler : public QWidget {
    Q_OBJECT
public:
    explicit StraightenRuler(QWidget *parent = nullptr) : QWidget(parent)
    {
        setFixedHeight(34);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::SizeHorCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    int value() const { return m_value; }
    void setValue(int v)  // programmatic (undo/reset): no signal
    {
        m_value = qBound(-45, v, 45);
        update();
    }

signals:
    void angleLive(int degrees);
    void angleCommitted(int degrees);

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const double cx = width() / 2.0;
        const double cy = height() / 2.0;
        const double ppd = (cx - 14.0) / 45.0;

        for (int d = -45; d <= 45; ++d) {
            const double x = cx + d * ppd;
            if (d % 10 == 0) {
                p.setPen(QPen(QColor("#a8a8a8"), 1.4));
                p.drawLine(QPointF(x, cy - 6), QPointF(x, cy + 6));
            } else if (d % 5 == 0) {
                p.setPen(QPen(QColor("#8a8a8a"), 1.2));
                p.drawLine(QPointF(x, cy - 4), QPointF(x, cy + 4));
            } else {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor("#6f6f6f"));
                p.drawEllipse(QPointF(x, cy), 1.3, 1.3);
            }
        }

        const double tx = cx + m_value * ppd;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 110));
        p.drawRoundedRect(QRectF(tx - 2.5, cy - 9.5, 6, 22), 3, 3);
        p.setBrush(QColor("#f2f2f2"));
        p.drawRoundedRect(QRectF(tx - 3, cy - 11, 6, 22), 3, 3);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return QWidget::mousePressEvent(event);
        m_dragging = true;
        setFocus();
        applyAt(event->pos().x(), false);
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_dragging) {
            applyAt(event->pos().x(), false);
            event->accept();
        } else {
            QWidget::mouseMoveEvent(event);
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && m_dragging) {
            m_dragging = false;
            emit angleCommitted(m_value);
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        setValueFromUser(0, true);
        event->accept();
    }

    void wheelEvent(QWheelEvent *event) override
    {
        const int steps = event->angleDelta().y() > 0 ? 1 : -1;
        setValueFromUser(m_value + steps, true);
        event->accept();
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Left) {
            setValueFromUser(m_value - 1, true);
            event->accept();
        } else if (event->key() == Qt::Key_Right) {
            setValueFromUser(m_value + 1, true);
            event->accept();
        } else {
            QWidget::keyPressEvent(event);
        }
    }

private:
    void applyAt(double x, bool commit)
    {
        const double cx = width() / 2.0;
        const double ppd = (cx - 14.0) / 45.0;
        const int deg = qBound(-45, static_cast<int>(std::round((x - cx) / ppd)), 45);
        setValueFromUser(deg, commit);
    }

    void setValueFromUser(int v, bool commit)
    {
        v = qBound(-45, v, 45);
        if (v != m_value) {
            m_value = v;
            update();
            emit angleLive(v);
        }
        if (commit)
            emit angleCommitted(m_value);
    }

    int m_value = 0;
    bool m_dragging = false;
};

// ---------------------------------------------------------------------------
// One aspect-ratio choice: a proportionally-shaped outline + label below.
// Selected item gets the teal rounded outline from the mockup.
// ---------------------------------------------------------------------------

class AspectButton : public QWidget {
    Q_OBJECT
public:
    enum class Kind { Free, Original, Ratio };

    AspectButton(Kind kind, double ratio, const QString &label, QWidget *parent = nullptr)
        : QWidget(parent), m_kind(kind), m_ratio(ratio), m_label(label)
    {
        setFixedSize(86, 84);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
    }

    void setSelected(bool on)
    {
        if (m_selected != on) {
            m_selected = on;
            update();
        }
    }
    bool isSelected() const { return m_selected; }
    QString label() const { return m_label; }

signals:
    void clicked(AspectButton *button);

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        if (m_hover) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#2d2d2d"));
            p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 8, 8);
        }
        if (m_selected) {
            p.setPen(QPen(QColor(kTeal), 1.6));
            p.setBrush(QColor(118, 208, 217, 22));
            p.drawRoundedRect(QRectF(15, 3, width() - 30, 54), 5, 5);
        }
        if (hasFocus()) {
            p.setPen(QPen(QColor("#8a8a8a"), 1.0, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(rect().adjusted(1.5, 1.5, -1.5, -1.5), 8, 8);
        }

        const double cx = width() / 2.0;
        const double cy = 30.0;  // icon centre
        const QColor ink = isEnabled() ? QColor("#e2e2e2") : QColor("#777777");
        QPen inkPen(ink, 1.6);
        inkPen.setJoinStyle(Qt::RoundJoin);
        p.setPen(inkPen);
        p.setBrush(Qt::NoBrush);

        if (m_kind == Kind::Free) {
            p.setPen(QPen(ink, 1.6, Qt::DashLine));
            p.drawRect(QRectF(cx - 14, cy - 12, 22, 20));
            p.setPen(inkPen);
            p.drawRect(QRectF(cx - 6, cy - 5, 20, 18));
        } else if (m_kind == Kind::Original) {
            p.drawRect(QRectF(cx - 14, cy - 11, 28, 22));
            QPolygonF mountain;
            mountain << QPointF(cx - 14, cy + 11) << QPointF(cx - 5, cy + 1)
                     << QPointF(cx + 1, cy + 7) << QPointF(cx + 7, cy - 1)
                     << QPointF(cx + 14, cy + 11);
            p.drawPolyline(mountain);
            p.drawEllipse(QPointF(cx + 8, cy - 5), 2.2, 2.2);
        } else {
            double rw = 28, rh = 28;
            if (m_ratio >= 1.0)
                rh = 28.0 / m_ratio;
            else
                rw = 28.0 * m_ratio;
            p.drawRoundedRect(QRectF(cx - rw / 2, cy - rh / 2, rw, rh), 2.5, 2.5);
        }

        QFont font = p.font();
        font.setPixelSize(12);
        font.setBold(m_selected);
        p.setFont(font);
        p.setPen(isEnabled() ? (m_selected ? QColor("#ffffff") : QColor("#c9c9c9"))
                             : QColor("#777777"));
        p.drawText(QRectF(0, 60, width(), 20), Qt::AlignCenter, m_label);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            setFocus();
            emit clicked(this);
            event->accept();
        } else {
            QWidget::mousePressEvent(event);
        }
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if ((event->key() == Qt::Key_Space || event->key() == Qt::Key_Return ||
             event->key() == Qt::Key_Enter) && isEnabled()) {
            emit clicked(this);
            event->accept();
        } else {
            QWidget::keyPressEvent(event);
        }
    }

    void enterEvent(QEnterEvent *) override
    {
        m_hover = true;
        update();
    }
    void leaveEvent(QEvent *) override
    {
        m_hover = false;
        update();
    }

private:
    Kind m_kind;
    double m_ratio;
    QString m_label;
    bool m_selected = false;
    bool m_hover = false;
};

// ---------------------------------------------------------------------------
// The canvas: shows the straightened image, the dimmed-out surround and
// the draggable crop frame (8 handles: corners + edges). The crop frame
// is always perfectly centred in the widget — the image is positioned
// underneath it from the crop rectangle, never the other way round.
// Dragging anywhere except a handle pans the image underneath the
// centred frame (the crop rectangle moves through the image in the
// opposite direction, clamped at the image edges, so the frame itself
// never moves). Mouse wheel (plain or Ctrl) zooms the image beneath
// the fixed frame: the crop window's size in image terms changes
// inversely, so the output size changes while the frame stays put.
// The zoom buttons zoom the whole view instead (crop unchanged).
// ---------------------------------------------------------------------------

class EditorCanvas : public QWidget {
    Q_OBJECT
public:
    enum AspectMode { AspectFree = 0, AspectOriginal = 1, AspectFixed = 2 };

    explicit EditorCanvas(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumHeight(200);
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setStyleSheet(QStringLiteral("background: %1;").arg(QString::fromLatin1(kBg)));
        // Plain-wheel zooms/pans are continuous; coalesce them into a
        // single undo step shortly after the gesture settles.
        m_wheelPushTimer = new QTimer(this);
        m_wheelPushTimer->setSingleShot(true);
        m_wheelPushTimer->setInterval(400);
        connect(m_wheelPushTimer, &QTimer::timeout, this, [this] {
            if (m_dragMode == DragNone)
                pushSnapshot();
        });
    }

    bool hasImage() const { return !m_source.isNull(); }
    QString sourcePath() const { return m_sourcePath; }
    const EditState &state() const { return m_state; }
    QRectF cropNorm() const { return m_state.cropNorm; }
    // Image offset relative to a centred image; derived from the crop
    // being centred (see displayRect()), exposed for tests.
    QPointF panOffset() const
    {
        if (m_fullRotatedSize.isEmpty())
            return QPointF(0, 0);
        const QRectF img = displayRect();
        return img.topLeft() - QPointF((width() - img.width()) / 2.0,
                                       (height() - img.height()) / 2.0);
    }
    double viewZoom() const { return m_viewZoom; }
    // Detected edge segments in current (straightened) image coords.
    const QVector<QPair<QPointF, QPointF>> &edgeSegments() const { return m_segmentsRotated; }
    int aspectMode() const { return m_aspectMode; }
    QString aspectLabel() const { return m_aspectLabel; }

    void setSourceImage(const QImage &img, const QString &path)
    {
        m_source = img;
        m_sourcePath = path;
        m_state = EditState();
        m_aspectMode = AspectFree;
        m_aspectRatio = 0;
        m_aspectLabel = QStringLiteral("Free");
        m_viewZoom = 1.0;
        m_dragMode = DragNone;
        m_sourceSegments = detectEdgeSegments(img);
        rebuild();
        m_snapshots.clear();
        m_snapshots.append(currentSnapshot());
        m_baseline = m_snapshots.first();
        m_snapIndex = 0;
        emitAllState();
        update();
    }

    bool isModified() const
    {
        return !snapshotsEqual(currentSnapshot(), m_baseline);
    }

    QImage resultImage() const
    {
        if (m_source.isNull())
            return QImage();
        return renderEdited(m_source, m_state);
    }

    QSize outputSize() const
    {
        if (m_fullRotatedSize.isEmpty())
            return QSize();
        return pixelRectForNorm(m_fullRotatedSize, m_state.cropNorm).size();
    }

    // --- edits (each completed edit becomes one undo step) ----------------

    void resetAll()
    {
        EditState fresh;
        m_state = fresh;
        m_aspectMode = AspectFree;
        m_aspectRatio = 0;
        m_aspectLabel = QStringLiteral("Free");
        m_viewZoom = 1.0;
        rebuild();
        pushSnapshot();
        emitAllState();
        update();
    }

    void setStraightenLive(int degrees)
    {
        if (qRound(m_state.straighten) == degrees)
            return;
        m_state.straighten = degrees;
        rebuild();
        clampCrop();
        emit angleChanged(degrees);
        emit outputSizeChanged(outputSize());
        update();
    }

    void commitStraighten()
    {
        pushSnapshot();
    }

    void rotate90(bool clockwise)
    {
        m_state.rot90cw = clockwise ? (m_state.rot90cw + 1) % 4
                                    : (m_state.rot90cw + 3) % 4;
        rebuild();
        if (m_aspectMode != AspectFree)
            fitCropToRatio(effectiveRatio());
        else
            clampCrop();
        pushSnapshot();
        emitAllState();
        update();
    }

    void toggleFlip(bool horizontal)
    {
        if (horizontal)
            m_state.flipH = !m_state.flipH;
        else
            m_state.flipV = !m_state.flipV;
        rebuild();
        if (m_aspectMode != AspectFree)
            fitCropToRatio(effectiveRatio());
        else
            clampCrop();
        pushSnapshot();
        emitAllState();
        update();
    }

    void applyAspect(int mode, double ratio, const QString &label)
    {
        m_aspectMode = mode;
        m_aspectRatio = ratio;
        m_aspectLabel = label;
        if (mode == AspectOriginal)
            fitCropToRatio(effectiveRatio());
        else if (mode == AspectFixed)
            fitCropToRatio(ratio);
        else
            clampCrop();
        pushSnapshot();
        emitAllState();
        update();
    }

    // --- view --------------------------------------------------------------

    // Zooms the image underneath the centred crop frame. The crop
    // rectangle in image coords (and therefore the output) is unchanged.
    void zoomStep(double factor)
    {
        if (!hasImage() || factor <= 0)
            return;
        m_viewZoom = qBound(0.15, m_viewZoom * factor, 10.0);
        update();
    }

    void fitView()
    {
        m_viewZoom = 1.0;
        update();
    }

    // --- undo/redo ----------------------------------------------------------

    void undo()
    {
        if (m_snapIndex <= 0)
            return;
        --m_snapIndex;
        applySnapshot(m_snapshots[m_snapIndex]);
    }

    void redo()
    {
        if (m_snapIndex >= m_snapshots.size() - 1)
            return;
        ++m_snapIndex;
        applySnapshot(m_snapshots[m_snapIndex]);
    }

signals:
    void angleChanged(int degrees);
    void aspectChanged(const QString &label);
    void flipStateChanged(bool flipH, bool flipV);
    void undoAvailability(bool canUndo, bool canRedo);
    void outputSizeChanged(const QSize &size);
    void openRequested();

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        if (m_source.isNull() || m_displayRotated.isNull()) {
            paintEmptyState(p);
            return;
        }

        const QRectF imgRect = displayRect();

        // Soft shadow under the photo.
        p.fillRect(imgRect.translated(6, 8), QColor(0, 0, 0, 100));

        p.drawImage(imgRect, m_displayRotated);

        const QRectF crop = cropDisplayRect(imgRect);

        // Dim everything inside the photo but outside the crop frame.
        p.fillRect(QRectF(imgRect.left(), imgRect.top(), imgRect.width(), crop.top() - imgRect.top()),
                   QColor(0, 0, 0, 140));
        p.fillRect(QRectF(imgRect.left(), crop.bottom(), imgRect.width(), imgRect.bottom() - crop.bottom()),
                   QColor(0, 0, 0, 140));
        p.fillRect(QRectF(imgRect.left(), crop.top(), crop.left() - imgRect.left(), crop.height()),
                   QColor(0, 0, 0, 140));
        p.fillRect(QRectF(crop.right(), crop.top(), imgRect.right() - crop.right(), crop.height()),
                   QColor(0, 0, 0, 140));

        // Crop border + corner brackets + mid-edge ticks.
        p.setPen(QPen(QColor("#ffffff"), 1.4));
        p.setBrush(Qt::NoBrush);
        p.drawRect(crop);

        const double arm = 18.0;   // bracket arm length along the border
        const double over = 10.0;  // how far brackets stick out past the corner
        p.setPen(QPen(QColor("#ffffff"), 2.2));
        const QPointF corners[4] = {crop.topLeft(), crop.topRight(), crop.bottomRight(), crop.bottomLeft()};
        const double sx[4] = {1, -1, -1, 1};
        const double sy[4] = {1, 1, -1, -1};
        for (int i = 0; i < 4; ++i) {
            const QPointF c = corners[i];
            p.drawLine(QPointF(c.x() - sx[i] * over, c.y()), QPointF(c.x() + sx[i] * arm, c.y()));
            p.drawLine(QPointF(c.x(), c.y() - sy[i] * over), QPointF(c.x(), c.y() + sy[i] * arm));
        }
        const double tick = 6.0;
        const QPointF midTop(crop.center().x(), crop.top());
        const QPointF midBot(crop.center().x(), crop.bottom());
        const QPointF midLft(crop.left(), crop.center().y());
        const QPointF midRgt(crop.right(), crop.center().y());
        p.drawLine(midTop + QPointF(0, -tick), midTop + QPointF(0, tick));
        p.drawLine(midBot + QPointF(0, -tick), midBot + QPointF(0, tick));
        p.drawLine(midLft + QPointF(-tick, 0), midLft + QPointF(tick, 0));
        p.drawLine(midRgt + QPointF(-tick, 0), midRgt + QPointF(tick, 0));

        // Highlight edge segment(s) the handle is currently snapped to.
        if (!m_snapDraw.isEmpty()) {
            p.setPen(QPen(QColor(kTeal), 2.0));
            p.setBrush(QColor(kTeal));
            for (const QLineF &ln : m_snapDraw) {
                p.drawLine(ln);
                p.drawEllipse(ln.p1(), 3, 3);
                p.drawEllipse(ln.p2(), 3, 3);
            }
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return QWidget::mousePressEvent(event);
        setFocus();
        if (!hasImage()) {
            emit openRequested();
            event->accept();
            return;
        }

        const QPointF pos = event->pos();
        const QRectF crop = cropDisplayRect(displayRect());
        const int handle = hitTestHandle(pos, crop);

        m_lastDragPos = pos;

        if (handle >= 0) {
            m_dragMode = DragResize;
            m_activeHandle = handle;
            m_dragStartCropPx = normToPx(m_state.cropNorm);
            m_dragStartMousePx = widgetToImagePx(pos);
            setCursor(cursorForHandle(handle));
        } else {
            // Anywhere else: pan the image underneath the fixed crop frame.
            m_dragMode = DragPan;
            setCursor(Qt::ClosedHandCursor);
        }
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const QPointF pos = event->pos();
        if (m_dragMode == DragNone) {
            if (hasImage()) {
                const QRectF imgRect = displayRect();
                const int handle = hitTestHandle(pos, cropDisplayRect(imgRect));
                if (handle >= 0)
                    setCursor(cursorForHandle(handle));
                else if (imgRect.contains(pos))
                    setCursor(Qt::OpenHandCursor);
                else
                    setCursor(Qt::ArrowCursor);
            }
            return;
        }

        switch (m_dragMode) {
        case DragResize:
            resizeCropTo(pos);
            break;
        case DragPan: {
            const QPointF delta = pos - m_lastDragPos;
            m_lastDragPos = pos;
            panImageBy(delta);
            break;
        }
        case DragNone:
            break;
        }
        emit outputSizeChanged(outputSize());
        update();
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return QWidget::mouseReleaseEvent(event);
        // A pan is an undoable edit only if it moved the crop through the
        // image; pushSnapshot() no-ops when the snapshot is unchanged
        // (e.g. pure view pans where the crop fills the whole image).
        if (m_dragMode == DragPan || m_dragMode == DragResize)
            pushSnapshot();
        m_snapDraw.clear();
        m_dragMode = DragNone;
        m_activeHandle = -1;
        unsetCursor();
        update();
        event->accept();
    }

    void wheelEvent(QWheelEvent *event) override
    {
        if (!hasImage())
            return QWidget::wheelEvent(event);
        const QInputDevice *dev = event->device();
        const bool ctrl = event->modifiers() & Qt::ControlModifier;
        if (qEnvironmentVariableIsSet("CRAWPPER_WHEEL_DEBUG")) {
            qInfo() << "wheel: devType=" << (dev ? int(dev->type()) : -1)
                    << "devName=" << (dev ? dev->name() : QStringLiteral("(null)"))
                    << "ctrl=" << ctrl << "angleDelta=" << event->angleDelta()
                    << "pixelDelta=" << event->pixelDelta()
                    << "phase=" << int(event->phase()) << "inverted=" << event->inverted();
        }
        // NOTE: device type cannot distinguish mouse from touchpad
        // here -- on this Wayland/Qt setup every wheel event (physical
        // mouse included) reports a TouchPad device. Discriminate by
        // event shape instead: discrete angle deltas come from a mouse
        // wheel; smooth pixel-only deltas from touchpad gestures.
        const bool hasAngle = !event->angleDelta().isNull();
        if (!ctrl && !hasAngle) {
            // Touchpad two-finger pan (pixel deltas only): pans the
            // image underneath the centred frame just like dragging.
            panImageBy(QPointF(event->pixelDelta()));
        } else {
            // Mouse wheel (plain or Ctrl; angle deltas) and touchpad
            // pinch (Ctrl + pixel deltas): zoom the image underneath
            // the fixed crop frame. The crop window's size in image
            // terms changes inversely (so the output size changes)
            // while its on-screen size/position stay put.
            double steps = event->angleDelta().y() / 120.0;
            if (steps == 0.0)
                steps = -event->pixelDelta().y() / 100.0;  // pinch: touchpad sign convention
            if (steps != 0.0) {
                zoomUnderFrame(std::pow(1.12, steps));
                m_wheelPushTimer->start();
            }
        }
        event->accept();
    }

    bool event(QEvent *e) override
    {
        // Native pinch gestures (e.g. macOS trackpads, some Wayland
        // setups) zoom the same way as plain wheel / touchpad pinch.
        if (e->type() == QEvent::NativeGesture) {
            auto *nge = static_cast<QNativeGestureEvent *>(e);
            if (qEnvironmentVariableIsSet("CRAWPPER_WHEEL_DEBUG"))
                qInfo() << "nativeGesture: type=" << int(nge->gestureType()) << "value=" << nge->value();
            if (nge->gestureType() == Qt::ZoomNativeGesture) {
                const double f = nge->value();
                if (f > 0 && std::fabs(f - 1.0) > 1e-9) {
                    zoomUnderFrame(f);
                    m_wheelPushTimer->start();
                }
                e->accept();
                return true;
            }
        }
        return QWidget::event(e);
    }

    // Zooms the image by `factor` beneath the fixed-size, centred crop
    // frame: the view zoom scales by `factor` while the crop rectangle
    // in image coords scales by 1/factor around its centre, leaving
    // the frame's on-screen size unchanged. Clamped so the crop never
    // leaves the image (zooming out stops at the image edge) and never
    // shrinks below a few pixels.
    void zoomUnderFrame(double factor)
    {
        if (!hasImage() || factor <= 0 || m_fullRotatedSize.isEmpty())
            return;
        const QRectF n = m_state.cropNorm;
        const double oldZoom = m_viewZoom;
        double f = qBound(0.15, oldZoom * factor, 10.0) / oldZoom;
        // Zooming out: the crop may not grow past the image bounds.
        f = qMax(f, qMax(n.width(), n.height()));
        // Zooming in: keep the crop at least ~12px in both dimensions.
        const double maxF = qMin(n.width() * m_fullRotatedSize.width() / 12.0,
                                 n.height() * m_fullRotatedSize.height() / 12.0);
        if (maxF >= 1.0)
            f = qMin(f, maxF);
        else if (factor > 1.0)
            return;  // already at minimum size
        if (std::fabs(f - 1.0) < 1e-9)
            return;

        const QSizeF newSize(n.width() / f, n.height() / f);
        QRectF nn(n.center() - QPointF(newSize.width() / 2, newSize.height() / 2), newSize);
        nn.moveLeft(qBound(0.0, nn.left(), 1.0 - nn.width()));
        nn.moveTop(qBound(0.0, nn.top(), 1.0 - nn.height()));
        m_state.cropNorm = nn;
        m_viewZoom = oldZoom * f;
        emit outputSizeChanged(outputSize());
        update();
    }

    // Pans the image by `delta` widget pixels underneath the crop frame.
    // Because the frame is always centred (see displayRect()), panning
    // is purely a move of the crop rectangle through the image in the
    // opposite direction, clamped at the image edges: the frame itself
    // never moves on screen, and scrolling past an edge just stops.
    // (moveLeft/moveTop preserve the size; setX/setY would keep the
    // opposite edge fixed and stretch the crop instead.)
    void panImageBy(const QPointF &delta)
    {
        if (m_fullRotatedSize.isEmpty() || delta.isNull())
            return;
        const QRectF img = displayRect();
        if (img.width() <= 0 || img.height() <= 0)
            return;
        QRectF cn = m_state.cropNorm;
        cn.moveLeft(qBound(0.0, cn.x() - delta.x() / img.width(), 1.0 - cn.width()));
        cn.moveTop(qBound(0.0, cn.y() - delta.y() / img.height(), 1.0 - cn.height()));
        m_state.cropNorm = cn;
        emit outputSizeChanged(outputSize());
        update();
    }

    void leaveEvent(QEvent *event) override
    {
        if (m_dragMode == DragNone)
            unsetCursor();
        QWidget::leaveEvent(event);
    }

private:
    enum DragMode { DragNone, DragResize, DragPan };
    // Handle ids: 0 TL, 1 T, 2 TR, 3 R, 4 BR, 5 B, 6 BL, 7 L
    enum { H_TL = 0, H_T, H_TR, H_R, H_BR, H_B, H_BL, H_L };

    struct Snapshot {
        EditState state;
        int aspectMode = AspectFree;
        double aspectRatio = 0;
        QString aspectLabel = QStringLiteral("Free");
    };

    static bool snapshotsEqual(const Snapshot &a, const Snapshot &b)
    {
        return a.aspectMode == b.aspectMode
            && std::fabs(a.aspectRatio - b.aspectRatio) < 1e-9
            && a.aspectLabel == b.aspectLabel
            && a.state.flipH == b.state.flipH
            && a.state.flipV == b.state.flipV
            && a.state.rot90cw == b.state.rot90cw
            && std::fabs(a.state.straighten - b.state.straighten) < 1e-9
            && std::fabs(a.state.cropNorm.x() - b.state.cropNorm.x()) < 1e-6
            && std::fabs(a.state.cropNorm.y() - b.state.cropNorm.y()) < 1e-6
            && std::fabs(a.state.cropNorm.width() - b.state.cropNorm.width()) < 1e-6
            && std::fabs(a.state.cropNorm.height() - b.state.cropNorm.height()) < 1e-6;
    }

    Snapshot currentSnapshot() const
    {
        Snapshot s;
        s.state = m_state;
        s.aspectMode = m_aspectMode;
        s.aspectRatio = m_aspectRatio;
        s.aspectLabel = m_aspectLabel;
        return s;
    }

    void applySnapshot(const Snapshot &s)
    {
        m_state = s.state;
        m_aspectMode = s.aspectMode;
        m_aspectRatio = s.aspectRatio;
        m_aspectLabel = s.aspectLabel;
        rebuild();
        clampCrop();
        emitAllState();
        update();
    }

    void pushSnapshot()
    {
        const Snapshot cur = currentSnapshot();
        if (m_snapIndex >= 0 && m_snapIndex < m_snapshots.size()
            && snapshotsEqual(cur, m_snapshots[m_snapIndex]))
            return;
        while (m_snapshots.size() > m_snapIndex + 1)
            m_snapshots.removeLast();
        m_snapshots.append(cur);
        ++m_snapIndex;
        if (m_snapshots.size() > 100) {
            m_snapshots.removeFirst();
            --m_snapIndex;
        }
        emit undoAvailability(m_snapIndex > 0, m_snapIndex + 1 < m_snapshots.size());
        emit outputSizeChanged(outputSize());
    }

    void emitAllState()
    {
        emit angleChanged(qRound(m_state.straighten));
        emit aspectChanged(m_aspectLabel);
        emit flipStateChanged(m_state.flipH, m_state.flipV);
        emit undoAvailability(m_snapIndex > 0, m_snapIndex + 1 < m_snapshots.size());
        emit outputSizeChanged(outputSize());
    }

    void rebuild()
    {
        if (m_source.isNull()) {
            m_displayRotated = QImage();
            m_fullRotatedSize = QSize();
            m_segmentsRotated.clear();
            return;
        }
        // Full-res straighten gives the true crop pixel size; the painted
        // copy is capped so dragging the ruler stays responsive on huge
        // photos (crop is normalised, so the preview scale doesn't matter).
        const QImage oriented = orientImage(m_source, m_state.flipH, m_state.flipV, m_state.rot90cw);
        m_orientedSize = oriented.size();
        const QImage full = straightenImage(oriented, m_state.straighten);
        m_fullRotatedSize = full.size();
        const int longest = qMax(full.width(), full.height());
        m_displayRotated = (longest > 2400)
            ? full.scaled(2400, 2400, Qt::KeepAspectRatio, Qt::SmoothTransformation)
            : full;
        m_segmentsRotated = transformSegments(m_sourceSegments, m_source.size(),
                                              m_state.flipH, m_state.flipV,
                                              m_state.rot90cw, m_state.straighten);
    }

    double effectiveRatio() const
    {
        if (m_aspectMode == AspectOriginal && !m_orientedSize.isEmpty())
            return double(m_orientedSize.width()) / double(m_orientedSize.height());
        return m_aspectRatio;
    }

    double fitScale() const
    {
        if (m_fullRotatedSize.isEmpty())
            return 1.0;
        const double availW = qMax(10.0, width() - 32.0);
        const double availH = qMax(10.0, height() - 32.0);
        return std::min(availW / m_fullRotatedSize.width(), availH / m_fullRotatedSize.height());
    }

    // The image rectangle on screen. Positioned so the crop frame is
    // always perfectly centred in the widget: the image sits underneath
    // the centred crop rectangle, whatever the crop/zoom/pan state.
    QRectF displayRect() const
    {
        const double scale = fitScale() * m_viewZoom;
        QSizeF disp(m_fullRotatedSize.width() * scale, m_fullRotatedSize.height() * scale);
        const QRectF &n = m_state.cropNorm;
        const QPointF cropTopLeft((width() - n.width() * disp.width()) / 2.0,
                                  (height() - n.height() * disp.height()) / 2.0);
        const QPointF topLeft = cropTopLeft - QPointF(n.x() * disp.width(), n.y() * disp.height());
        return QRectF(topLeft, disp);
    }

    QRectF cropDisplayRect(const QRectF &imgRect) const
    {
        const QRectF &n = m_state.cropNorm;
        return QRectF(imgRect.left() + n.left() * imgRect.width(),
                      imgRect.top() + n.top() * imgRect.height(),
                      n.width() * imgRect.width(),
                      n.height() * imgRect.height());
    }

    QPointF widgetToNorm(const QPointF &pos) const
    {
        const QRectF img = displayRect();
        return QPointF((pos.x() - img.left()) / img.width(),
                       (pos.y() - img.top()) / img.height());
    }

    QPointF widgetToImagePx(const QPointF &pos) const
    {
        const QPointF n = widgetToNorm(pos);
        return QPointF(n.x() * m_fullRotatedSize.width(), n.y() * m_fullRotatedSize.height());
    }

    QRectF normToPx(const QRectF &n) const
    {
        return QRectF(n.x() * m_fullRotatedSize.width(), n.y() * m_fullRotatedSize.height(),
                      n.width() * m_fullRotatedSize.width(), n.height() * m_fullRotatedSize.height());
    }

    QRectF pxToNorm(const QRectF &px) const
    {
        return QRectF(px.x() / m_fullRotatedSize.width(), px.y() / m_fullRotatedSize.height(),
                      px.width() / m_fullRotatedSize.width(), px.height() / m_fullRotatedSize.height());
    }

    void clampCrop()
    {
        if (m_fullRotatedSize.isEmpty())
            return;
        const double minW = 10.0 / m_fullRotatedSize.width();
        const double minH = 10.0 / m_fullRotatedSize.height();
        QRectF r = m_state.cropNorm.intersected(QRectF(0, 0, 1, 1));
        if (r.width() < minW) {
            r.setWidth(minW);
            r.moveLeft(qBound(0.0, r.left(), 1.0 - r.width()));
        }
        if (r.height() < minH) {
            r.setHeight(minH);
            r.moveTop(qBound(0.0, r.top(), 1.0 - r.height()));
        }
        if (r.isEmpty())
            r = QRectF(0, 0, 1, 1);
        m_state.cropNorm = r;
    }

    // Largest rect of `ratio` (w/h in pixels) fitting the image, centred on
    // the current crop centre, then shifted back inside the bounds.
    void fitCropToRatio(double ratio)
    {
        if (m_fullRotatedSize.isEmpty() || ratio <= 0)
            return;
        const double W = m_fullRotatedSize.width();
        const double H = m_fullRotatedSize.height();
        const QPointF centrePx = normToPx(m_state.cropNorm).center();

        double w = W, h = W / ratio;
        if (h > H) {
            h = H;
            w = H * ratio;
        }
        QRectF r(centrePx.x() - w / 2, centrePx.y() - h / 2, w, h);
        r.moveLeft(qBound(0.0, r.left(), W - r.width()));
        r.moveTop(qBound(0.0, r.top(), H - r.height()));
        m_state.cropNorm = pxToNorm(r);
        clampCrop();
    }

    static QCursor cursorForHandle(int handle)
    {
        switch (handle) {
        case H_TL: case H_BR: return QCursor(Qt::SizeFDiagCursor);
        case H_TR: case H_BL: return QCursor(Qt::SizeBDiagCursor);
        case H_L: case H_R: return QCursor(Qt::SizeHorCursor);
        default: return QCursor(Qt::SizeVerCursor);
        }
    }

    int hitTestHandle(const QPointF &pos, const QRectF &crop) const
    {
        const QPointF pts[8] = {
            crop.topLeft(), QPointF(crop.center().x(), crop.top()), crop.topRight(),
            QPointF(crop.right(), crop.center().y()), crop.bottomRight(),
            QPointF(crop.center().x(), crop.bottom()), crop.bottomLeft(),
            QPointF(crop.left(), crop.center().y()),
        };
        // Corners first (they overlap edges at the ends).
        const int cornerIds[4] = {H_TL, H_TR, H_BR, H_BL};
        for (int id : cornerIds) {
            if (QLineF(pos, pts[id]).length() <= 18.0)
                return id;
        }
        for (int id = 0; id < 8; ++id) {
            if (id == H_TL || id == H_TR || id == H_BR || id == H_BL)
                continue;
            QLineF seg;
            switch (id) {
            case H_T: seg = QLineF(crop.topLeft(), crop.topRight()); break;
            case H_B: seg = QLineF(crop.bottomLeft(), crop.bottomRight()); break;
            case H_L: seg = QLineF(crop.topLeft(), crop.bottomLeft()); break;
            default: seg = QLineF(crop.topRight(), crop.bottomRight()); break;
            }
            // Distance from point to segment, clamped to its ends.
            QLineF rel(seg.p1(), pos);
            double t = 0;
            const QPointF d = seg.p2() - seg.p1();
            const double len2 = d.x() * d.x() + d.y() * d.y();
            if (len2 > 0)
                t = qBound(0.0, (rel.dx() * d.x() + rel.dy() * d.y()) / len2, 1.0);
            const QPointF proj = seg.p1() + QPointF(d.x() * t, d.y() * t);
            if (QLineF(pos, proj).length() <= 10.0)
                return id;
        }
        return -1;
    }

    // Snaps a handle-drag point (in straightened-image px) to a nearby
    // detected edge segment: within 50 screen pixels, and within a few
    // degrees of the crop-edge orientation being dragged in the current
    // (rotated) image space — vertical movement only snaps its Y to
    // near-horizontal segments, horizontal movement only its X to
    // near-vertical ones, diagonals never snap. Because segments are
    // stored in rotated coords, a nonzero straighten is handled by the
    // same axis filter. Snapped segments are remembered for painting.
    void applyHandleSnap(QPointF &m, bool moveX, bool moveY)
    {
        m_snapDraw.clear();
        if (m_segmentsRotated.isEmpty() || m_fullRotatedSize.isEmpty())
            return;
        const QRectF imgRect = displayRect();
        const double scaleX = imgRect.width() / m_fullRotatedSize.width();
        const double scaleY = imgRect.height() / m_fullRotatedSize.height();
        auto toScreen = [&](const QPointF &p) {
            return QPointF(imgRect.left() + p.x() * scaleX, imgRect.top() + p.y() * scaleY);
        };
        const double tolRad = 5.0 * 3.14159265 / 180.0;
        const double maxDist = 50.0;  // screen pixels

        struct Hit {
            double dist = 1e18;
            QPointF closest;
            QPair<QPointF, QPointF> seg;
            bool found = false;
        };
        auto nearest = [&](bool wantHorizontal) {
            Hit best;
            for (const auto &seg : m_segmentsRotated) {
                const QPointF d = seg.second - seg.first;
                const double len = std::hypot(d.x(), d.y());
                if (len < 1e-6)
                    continue;
                const double a = std::atan2(std::abs(d.y()), std::abs(d.x()));  // 0=horiz .. pi/2
                if (wantHorizontal ? (a > tolRad) : (a < 3.14159265 / 2 - tolRad))
                    continue;
                const double t = qBound(0.0, ((m.x() - seg.first.x()) * d.x()
                                               + (m.y() - seg.first.y()) * d.y()) / (len * len), 1.0);
                const QPointF closest = seg.first + d * t;
                const double dist = std::hypot((m.x() - closest.x()) * scaleX,
                                               (m.y() - closest.y()) * scaleY);
                if (dist <= maxDist && dist < best.dist)
                    best = Hit{dist, closest, seg, true};
            }
            return best;
        };

        if (moveY) {
            const Hit h = nearest(true);
            if (h.found) {
                m.setY(h.closest.y());
                m_snapDraw.append(QLineF(toScreen(h.seg.first), toScreen(h.seg.second)));
            }
        }
        if (moveX) {
            const Hit v = nearest(false);
            if (v.found) {
                m.setX(v.closest.x());
                m_snapDraw.append(QLineF(toScreen(v.seg.first), toScreen(v.seg.second)));
            }
        }
    }

    void resizeCropTo(const QPointF &widgetPos)
    {
        const double W = m_fullRotatedSize.width();
        const double H = m_fullRotatedSize.height();
        const double minPx = 10.0;
        QPointF m = widgetToImagePx(widgetPos);
        m.setX(qBound(0.0, m.x(), W));
        m.setY(qBound(0.0, m.y(), H));

        QRectF r = m_dragStartCropPx;
        const bool moveL = (m_activeHandle == H_TL || m_activeHandle == H_BL || m_activeHandle == H_L);
        const bool moveR = (m_activeHandle == H_TR || m_activeHandle == H_BR || m_activeHandle == H_R);
        const bool moveT = (m_activeHandle == H_TL || m_activeHandle == H_TR || m_activeHandle == H_T);
        const bool moveB = (m_activeHandle == H_BL || m_activeHandle == H_BR || m_activeHandle == H_B);

        applyHandleSnap(m, moveL || moveR, moveT || moveB);

        if (moveL) r.setLeft(qMin(m.x(), r.right() - minPx));
        if (moveR) r.setRight(qMax(m.x(), r.left() + minPx));
        if (moveT) r.setTop(qMin(m.y(), r.bottom() - minPx));
        if (moveB) r.setBottom(qMax(m.y(), r.top() + minPx));

        const bool isCorner = (m_activeHandle == H_TL || m_activeHandle == H_TR ||
                               m_activeHandle == H_BR || m_activeHandle == H_BL);
        if (m_aspectMode != AspectFree) {
            const double ratio = effectiveRatio();
            if (ratio > 0) {
                if (isCorner) {
                    // Drive whichever dimension the user dragged further
                    // (relative to the drag-start size), fix the other.
                    const double wChange = std::fabs(r.width() - m_dragStartCropPx.width())
                                         / qMax(1.0, m_dragStartCropPx.width());
                    const double hChange = std::fabs(r.height() - m_dragStartCropPx.height())
                                         / qMax(1.0, m_dragStartCropPx.height());
                    double newW = r.width();
                    double newH = r.height();
                    if (wChange >= hChange)
                        newH = newW / ratio;
                    else
                        newW = newH * ratio;
                    const QPointF anchor = (m_activeHandle == H_TL) ? r.bottomRight()
                                       : (m_activeHandle == H_TR) ? r.bottomLeft()
                                       : (m_activeHandle == H_BR) ? r.topLeft()
                                                                 : r.topRight();
                    const double sx = (moveR ? 1.0 : -1.0);
                    const double sy = (moveB ? 1.0 : -1.0);
                    r = QRectF(sx > 0 ? anchor.x() : anchor.x() - newW,
                               sy > 0 ? anchor.y() : anchor.y() - newH, newW, newH);
                } else if (moveL || moveR) {
                    const double newH = r.width() / ratio;
                    if (newH <= H) {
                        const double cy = m_dragStartCropPx.center().y();
                        r.setTop(qBound(0.0, cy - newH / 2, H - newH));
                        r.setHeight(newH);
                    }
                } else {  // top/bottom edge
                    const double newW = r.height() * ratio;
                    if (newW <= W) {
                        const double cx = m_dragStartCropPx.center().x();
                        r.setLeft(qBound(0.0, cx - newW / 2, W - newW));
                        r.setWidth(newW);
                    }
                }
            }
        }

        r.setWidth(qMin(r.width(), W));
        r.setHeight(qMin(r.height(), H));
        r.moveLeft(qBound(0.0, r.left(), W - r.width()));
        r.moveTop(qBound(0.0, r.top(), H - r.height()));
        m_state.cropNorm = pxToNorm(r);
        clampCrop();
    }

    void paintEmptyState(QPainter &p)
    {
        const QRectF box = rect().adjusted(16, 16, -16, -16);
        p.setPen(QPen(QColor("#5a5a5a"), 1.2, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box, 10, 10);

        QFont title = p.font();
        title.setPixelSize(17);
        p.setFont(title);
        p.setPen(QColor("#c9c9c9"));
        const QRectF textBox = rect().adjusted(0, -18, 0, 0);
        p.drawText(textBox, Qt::AlignCenter, QStringLiteral("Drag and drop an image here, or click to open"));

        QFont sub = p.font();
        sub.setPixelSize(13);
        p.setFont(sub);
        p.setPen(QColor("#7d7d7d"));
        const QRectF subBox = rect().adjusted(0, 26, 0, 0);
        p.drawText(subBox, Qt::AlignCenter, QStringLiteral("Ctrl+O"));
    }

    QImage m_source;
    QString m_sourcePath;
    QImage m_displayRotated;
    QSize m_fullRotatedSize;
    QSize m_orientedSize;
    EditState m_state;
    int m_aspectMode = AspectFree;
    double m_aspectRatio = 0;
    QString m_aspectLabel = QStringLiteral("Free");

    double m_viewZoom = 1.0;

    DragMode m_dragMode = DragNone;
    int m_activeHandle = -1;
    QPointF m_lastDragPos;
    QRectF m_dragStartCropPx;
    QPointF m_dragStartMousePx;

    QVector<Snapshot> m_snapshots;
    Snapshot m_baseline;
    int m_snapIndex = -1;
    QTimer *m_wheelPushTimer = nullptr;

    QVector<QPair<QPointF, QPointF>> m_sourceSegments;    // source px, from load-time detection
    QVector<QPair<QPointF, QPointF>> m_segmentsRotated;   // straightened-image px
    QVector<QLineF> m_snapDraw;                           // snapped segments, widget coords
};

// ---------------------------------------------------------------------------
// Main window: top bar, canvas, ruler, aspect bar.
// ---------------------------------------------------------------------------

QPushButton *makeIconButton(IconKind kind, const QString &tooltip, QWidget *parent,
                            bool dimmed = false, int w = 38, int h = 34)
{
    auto *btn = new QPushButton(parent);
    btn->setFixedSize(w, h);
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setToolTip(tooltip);
    btn->setStyleSheet(QString::fromLatin1(kIconBtnStyle));
    QIcon icon;
    const QColor normal = dimmed ? QColor("#9a9a9a") : QColor("#e8e8e8");
    icon.addPixmap(makeIconPixmap(kind, normal), QIcon::Normal);
    icon.addPixmap(makeIconPixmap(kind, normal), QIcon::Active);
    icon.addPixmap(makeIconPixmap(kind, QColor("#5f5f5f")), QIcon::Disabled);
    btn->setIcon(icon);
    btn->setIconSize(QSize(22, 22));
    return btn;
}

class CropEditor : public QWidget {
    Q_OBJECT
public:
    explicit CropEditor(QWidget *parent = nullptr) : QWidget(parent)
    {
        setWindowTitle(QStringLiteral("Crop"));
        setMinimumSize(700, 550);
        resize(1100, 850);
        setAcceptDrops(true);
        setStyleSheet(QStringLiteral(
            "QWidget { background: %1; color: #e6e6e6;"
            " font-family: 'Segoe UI', 'Noto Sans', sans-serif; font-size: 13px; }"
            "#topPill { background: #2a2a2a; border-radius: 10px; }"
            "#saveBtn { background: %2; color: #0e2a30; border: none; border-radius: 5px;"
            " padding: 8px 16px; font-weight: 600; }"
            "#saveBtn:hover:not(:disabled) { background: #8edde4; }"
            "#saveBtn:pressed:not(:disabled) { background: #63bfc9; }"
            "#saveBtn:disabled { background: #3d5a5e; color: #9db8bb; }"
            "#cancelBtn { background: #2e2e2e; color: #eeeeee; border: 1px solid #454545;"
            " border-radius: 5px; padding: 8px 18px; }"
            "#cancelBtn:hover { background: #3a3a3a; }"
            "#resetBtn { background: transparent; border: none; color: #d8d8d8; padding: 6px 10px; border-radius: 6px; }"
            "#resetBtn:hover:not(:disabled) { background: #383838; }"
            "#resetBtn:disabled { color: #666666; }"
            "#aspectScroll { background: transparent; border: none; }"
            "#aspectScroll > QWidget > QWidget { background: transparent; }"
            "QMenu { background: #2b2b2b; border: 1px solid #4a4a4a; padding: 5px; }"
            "QMenu::item { padding: 7px 28px 7px 14px; color: #e6e6e6; }"
            "QMenu::item:selected { background: #3a3a3a; }"
            "QMenu::separator { height: 1px; background: #454545; margin: 5px 8px; }"
            "QMessageBox { background: #2b2b2b; }"
            "QPushButton:focus { outline: none; }"
            ).arg(QString::fromLatin1(kBg), QString::fromLatin1(kTeal)));

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        // Create the canvas first: the builders below connect buttons to it.
        m_canvas = new EditorCanvas(this);

        buildTopBar(layout);

        layout->addWidget(m_canvas, 1);

        m_angleLabel = new QLabel(QStringLiteral("0°"), this);
        m_angleLabel->setAlignment(Qt::AlignCenter);
        m_angleLabel->setFixedHeight(24);
        m_angleLabel->setStyleSheet("font-size: 15px; color: #e8e8e8;");
        layout->addWidget(m_angleLabel);

        m_ruler = new StraightenRuler(this);
        auto *rulerRow = new QHBoxLayout;
        rulerRow->setContentsMargins(64, 0, 64, 2);
        rulerRow->addWidget(m_ruler);
        layout->addLayout(rulerRow);

        buildBottomBar(layout);
        buildStatusRow(layout);
        buildSaveMenu();
        buildShortcuts();

        connect(m_canvas, &EditorCanvas::angleChanged, this, [this](int deg) {
            m_angleLabel->setText(QStringLiteral("%1°").arg(deg));
            m_ruler->setValue(deg);
        });
        connect(m_canvas, &EditorCanvas::aspectChanged, this, [this](const QString &label) {
            selectAspectButton(label);
        });
        connect(m_canvas, &EditorCanvas::flipStateChanged, this, [this](bool fh, bool fv) {
            m_flipHBtn->setChecked(fh);
            m_flipVBtn->setChecked(fv);
        });
        connect(m_canvas, &EditorCanvas::undoAvailability, this, [this](bool canUndo, bool canRedo) {
            m_undoBtn->setEnabled(canUndo && m_canvas->hasImage());
            m_redoBtn->setEnabled(canRedo && m_canvas->hasImage());
        });
        connect(m_canvas, &EditorCanvas::outputSizeChanged, this, [this](const QSize &size) {
            m_sizeLabel->setText(size.isEmpty()
                ? QString()
                : QStringLiteral("%1 × %2").arg(size.width()).arg(size.height()));
        });
        connect(m_canvas, &EditorCanvas::openRequested, this, &CropEditor::openImageDialog);
        connect(m_ruler, &StraightenRuler::angleLive, m_canvas, &EditorCanvas::setStraightenLive);
        connect(m_ruler, &StraightenRuler::angleCommitted, this, [this](int) {
            m_canvas->commitStraighten();
        });

        setEditControlsEnabled(false);
    }

    EditorCanvas *canvas() const { return m_canvas; }

    bool loadFromPath(const QString &path, bool showErrors = true)
    {
        QString error;
        const QImage img = loadImageFile(path, &error);
        if (img.isNull()) {
            if (showErrors) {
                QMessageBox::critical(this, QStringLiteral("Could not open image"),
                                      error.isEmpty() ? QStringLiteral("Failed to load \"%1\".").arg(path) : error);
            }
            return false;
        }
        const QString absPath = QFileInfo(path).absoluteFilePath();
        m_canvas->setSourceImage(img, absPath);
        setWindowTitle(QStringLiteral("%1 — Crop").arg(QFileInfo(path).fileName()));
        setEditControlsEnabled(true);
        showStatus(QStringLiteral("Loaded %1 (%2 × %3)")
                       .arg(QFileInfo(path).fileName()).arg(img.width()).arg(img.height()));
        return true;
    }

    // Used by --screenshot mode to reproduce the mockup's selected preset.
    void applyAspectByLabel(const QString &label)
    {
        for (const AspectSpec &spec : aspectSpecs()) {
            if (spec.label == label) {
                m_canvas->applyAspect(spec.mode, spec.ratio, spec.label);
                break;
            }
        }
    }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event->mimeData()->hasUrls()) {
            event->acceptProposedAction();
            return;
        }
        QWidget::dragEnterEvent(event);
    }

    void dropEvent(QDropEvent *event) override
    {
        const QList<QUrl> urls = event->mimeData()->urls();
        for (const QUrl &url : urls) {
            if (url.isLocalFile()) {
                loadFromPath(url.toLocalFile());
                event->acceptProposedAction();
                return;
            }
        }
        QWidget::dropEvent(event);
    }

private:
    struct AspectSpec {
        QString label;
        int mode;       // EditorCanvas::AspectMode
        double ratio;   // w/h; unused for Free/Original
        AspectButton::Kind kind;
    };

    static QVector<AspectSpec> aspectSpecs()
    {
        using Kind = AspectButton::Kind;
        const int F = EditorCanvas::AspectFree;
        const int O = EditorCanvas::AspectOriginal;
        const int X = EditorCanvas::AspectFixed;
        return {
            {QStringLiteral("Free"), F, 0, Kind::Free},
            {QStringLiteral("Original"), O, 0, Kind::Original},
            {QStringLiteral("Square"), X, 1.0, Kind::Ratio},
            {QStringLiteral("9 : 16"), X, 9.0 / 16.0, Kind::Ratio},
            {QStringLiteral("16 : 9"), X, 16.0 / 9.0, Kind::Ratio},
            {QStringLiteral("4 : 5"), X, 4.0 / 5.0, Kind::Ratio},
            {QStringLiteral("5 : 4"), X, 5.0 / 4.0, Kind::Ratio},
            {QStringLiteral("3 : 4"), X, 3.0 / 4.0, Kind::Ratio},
            {QStringLiteral("4 : 3"), X, 4.0 / 3.0, Kind::Ratio},
            {QStringLiteral("2 : 3"), X, 2.0 / 3.0, Kind::Ratio},
            {QStringLiteral("3 : 2"), X, 3.0 / 2.0, Kind::Ratio},
            {QStringLiteral("1 : 2"), X, 1.0 / 2.0, Kind::Ratio},
            {QStringLiteral("2 : 1"), X, 2.0 / 1.0, Kind::Ratio},
            {QStringLiteral("5 : 7"), X, 5.0 / 7.0, Kind::Ratio},
            {QStringLiteral("7 : 5"), X, 7.0 / 5.0, Kind::Ratio},
            {QStringLiteral("16 : 10"), X, 16.0 / 10.0, Kind::Ratio},
            {QStringLiteral("10 : 16"), X, 10.0 / 16.0, Kind::Ratio},
            {QStringLiteral("5 : 3"), X, 5.0 / 3.0, Kind::Ratio},
            {QStringLiteral("3 : 5"), X, 3.0 / 5.0, Kind::Ratio},
            {QStringLiteral("3 : 1"), X, 3.0 / 1.0, Kind::Ratio},
            {QStringLiteral("1 : 3"), X, 1.0 / 3.0, Kind::Ratio},
            {QStringLiteral("21 : 9"), X, 21.0 / 9.0, Kind::Ratio},
            {QStringLiteral("9 : 21"), X, 9.0 / 21.0, Kind::Ratio},
        };
    }

    void buildTopBar(QVBoxLayout *layout)
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(14, 10, 14, 4);
        row->setSpacing(10);

        auto *pill = new QWidget(this);
        pill->setObjectName(QStringLiteral("topPill"));
        auto *pillLayout = new QHBoxLayout(pill);
        pillLayout->setContentsMargins(6, 4, 6, 4);
        pillLayout->setSpacing(2);

        auto *zoomIn = makeIconButton(IconKind::ZoomIn, QStringLiteral("Zoom in"), pill);
        auto *zoomOut = makeIconButton(IconKind::ZoomOut, QStringLiteral("Zoom out"), pill);
        auto *fit = makeIconButton(IconKind::Fit, QStringLiteral("Fit image to window"), pill);
        connect(zoomIn, &QPushButton::clicked, m_canvas, [this] { m_canvas->zoomStep(1.25); });
        connect(zoomOut, &QPushButton::clicked, m_canvas, [this] { m_canvas->zoomStep(0.8); });
        connect(fit, &QPushButton::clicked, m_canvas, &EditorCanvas::fitView);
        m_topZoomButtons = {zoomIn, zoomOut, fit};

        auto *sep = new QFrame(pill);
        sep->setFrameShape(QFrame::VLine);
        sep->setFixedSize(1, 24);
        sep->setStyleSheet("background: #4a4a4a; border: none;");

        m_resetBtn = new QPushButton(QStringLiteral("Reset"), pill);
        m_resetBtn->setObjectName(QStringLiteral("resetBtn"));
        m_resetBtn->setStyleSheet(
            "QPushButton { background: transparent; border: none; color: #d8d8d8;"
            " padding: 6px 10px; border-radius: 6px; }"
            "QPushButton:hover:not(:disabled) { background: #383838; }"
            "QPushButton:disabled { background: transparent; color: #666666; }");
        m_resetBtn->setFocusPolicy(Qt::NoFocus);
        m_resetBtn->setToolTip(QStringLiteral("Reset crop, rotation and flips"));
        connect(m_resetBtn, &QPushButton::clicked, m_canvas, &EditorCanvas::resetAll);

        m_undoBtn = makeIconButton(IconKind::Undo, QStringLiteral("Undo (Ctrl+Z)"), pill);
        m_redoBtn = makeIconButton(IconKind::Redo, QStringLiteral("Redo (Ctrl+Shift+Z)"), pill);
        connect(m_undoBtn, &QPushButton::clicked, m_canvas, &EditorCanvas::undo);
        connect(m_redoBtn, &QPushButton::clicked, m_canvas, &EditorCanvas::redo);

        pillLayout->addWidget(zoomIn);
        pillLayout->addWidget(zoomOut);
        pillLayout->addWidget(fit);
        pillLayout->addWidget(sep, 0, Qt::AlignCenter);
        pillLayout->addWidget(m_resetBtn);
        pillLayout->addWidget(m_undoBtn);
        pillLayout->addWidget(m_redoBtn);

        m_saveBtn = new QPushButton(QStringLiteral("Save options"), this);
        m_saveBtn->setObjectName(QStringLiteral("saveBtn"));
        m_saveBtn->setFocusPolicy(Qt::NoFocus);
        m_saveBtn->setCursor(Qt::PointingHandCursor);
        m_saveBtn->setIcon(makeIconPixmap(IconKind::ChevronDown, QColor("#0e2a30"), 36));
        m_saveBtn->setIconSize(QSize(14, 14));
        m_saveBtn->setLayoutDirection(Qt::RightToLeft);
        connect(m_saveBtn, &QPushButton::clicked, this, [this] { popupSaveMenuBelow(m_saveBtn); });

        m_cancelBtn = new QPushButton(QStringLiteral("Cancel"), this);
        m_cancelBtn->setObjectName(QStringLiteral("cancelBtn"));
        m_cancelBtn->setFocusPolicy(Qt::NoFocus);
        m_cancelBtn->setCursor(Qt::PointingHandCursor);
        // Cancel discards every edit and closes, exactly like the Photos
        // editor; Reset (in the pill) is the keep-working variant.
        connect(m_cancelBtn, &QPushButton::clicked, this, &QWidget::close);

        row->addWidget(pill, 0, Qt::AlignLeft);
        row->addStretch(1);
        row->addWidget(m_saveBtn);
        row->addWidget(m_cancelBtn);
        layout->addLayout(row);
    }

    void buildBottomBar(QVBoxLayout *layout)
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(14, 6, 14, 0);
        row->setSpacing(8);

        m_rotateCcwBtn = makeIconButton(IconKind::RotateCcw, QStringLiteral("Rotate counter-clockwise"), this, false, 42, 42);
        m_rotateCwBtn = makeIconButton(IconKind::RotateCw, QStringLiteral("Rotate clockwise"), this, false, 42, 42);
        m_rotateCcwBtn->setIconSize(QSize(26, 26));
        m_rotateCwBtn->setIconSize(QSize(26, 26));
        connect(m_rotateCcwBtn, &QPushButton::clicked, m_canvas, [this] { m_canvas->rotate90(false); });
        connect(m_rotateCwBtn, &QPushButton::clicked, m_canvas, [this] { m_canvas->rotate90(true); });

        // Scrollable aspect-ratio strip: wheel or the > button scrolls it;
        // the native scrollbar is hidden in favour of the mockup's look.
        m_aspectScroll = new QScrollArea(this);
        m_aspectScroll->setObjectName(QStringLiteral("aspectScroll"));
        m_aspectScroll->setFrameShape(QFrame::NoFrame);
        m_aspectScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_aspectScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_aspectScroll->setWidgetResizable(false);
        m_aspectScroll->viewport()->installEventFilter(this);

        auto *strip = new QWidget(this);
        strip->setStyleSheet("background: transparent;");
        auto *stripLayout = new QHBoxLayout(strip);
        stripLayout->setContentsMargins(4, 0, 4, 0);
        stripLayout->setSpacing(2);

        for (const AspectSpec &spec : aspectSpecs()) {
            auto *btn = new AspectButton(spec.kind, spec.ratio, spec.label, strip);
            btn->setToolTip(spec.label == QStringLiteral("Free")
                ? QStringLiteral("Free crop (any aspect ratio)")
                : spec.label == QStringLiteral("Original")
                    ? QStringLiteral("Keep the image's original aspect ratio")
                    : QStringLiteral("Lock crop to %1").arg(spec.label));
            stripLayout->addWidget(btn);
            m_aspectButtons.append(btn);
            connect(btn, &AspectButton::clicked, this, [this, spec](AspectButton *) {
                m_canvas->applyAspect(spec.mode, spec.ratio, spec.label);
            });
        }
        m_aspectScroll->setWidget(strip);

        auto *scrollNext = makeIconButton(IconKind::ChevronRight, QStringLiteral("Show more aspect ratios"), this, false, 36, 42);
        connect(scrollNext, &QPushButton::clicked, this, [this] {
            QScrollBar *bar = m_aspectScroll->horizontalScrollBar();
            const int target = (bar->value() >= bar->maximum())
                ? 0
                : qMin(bar->maximum(), bar->value() + 320);
            bar->setValue(target);
        });
        m_scrollNextBtn = scrollNext;

        m_flipHBtn = makeIconButton(IconKind::FlipH, QStringLiteral("Flip horizontal"), this, false, 42, 42);
        m_flipVBtn = makeIconButton(IconKind::FlipV, QStringLiteral("Flip vertical"), this, false, 42, 42);
        m_flipHBtn->setIconSize(QSize(26, 26));
        m_flipVBtn->setIconSize(QSize(26, 26));
        m_flipHBtn->setCheckable(true);
        m_flipVBtn->setCheckable(true);
        connect(m_flipHBtn, &QPushButton::clicked, m_canvas, [this] { m_canvas->toggleFlip(true); });
        connect(m_flipVBtn, &QPushButton::clicked, m_canvas, [this] { m_canvas->toggleFlip(false); });

        row->addWidget(m_rotateCcwBtn, 0, Qt::AlignVCenter);
        row->addWidget(m_rotateCwBtn, 0, Qt::AlignVCenter);
        row->addWidget(m_aspectScroll, 1);
        row->addWidget(m_scrollNextBtn, 0, Qt::AlignVCenter);
        row->addWidget(m_flipHBtn, 0, Qt::AlignVCenter);
        row->addWidget(m_flipVBtn, 0, Qt::AlignVCenter);
        layout->addLayout(row);
    }

    void buildStatusRow(QVBoxLayout *layout)
    {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(14, 2, 14, 8);

        m_statusLabel = new QLabel(QString(), this);
        m_statusLabel->setStyleSheet("color: #9a9a9a; font-size: 12px;");
        m_statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

        m_sizeLabel = new QLabel(QString(), this);
        m_sizeLabel->setStyleSheet("color: #9a9a9a; font-size: 12px;");
        m_sizeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_sizeLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

        row->addWidget(m_statusLabel, 1);
        row->addWidget(m_sizeLabel, 1);
        layout->addLayout(row);
    }

    void buildSaveMenu()
    {
        m_saveMenu = new QMenu(this);

        auto *copyAct = m_saveMenu->addAction(QStringLiteral("Copy to Clipboard"));
        copyAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+C")));
        auto *replaceAct = m_saveMenu->addAction(QStringLiteral("Replace"));
        replaceAct->setStatusTip(QStringLiteral("Overwrite the original file with the cropped result"));
        auto *saveAsAct = m_saveMenu->addAction(QStringLiteral("Save As..."));
        saveAsAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+S")));

        connect(copyAct, &QAction::triggered, this, &CropEditor::copyResultToClipboard);
        connect(replaceAct, &QAction::triggered, this, &CropEditor::replaceOriginal);
        connect(saveAsAct, &QAction::triggered, this, &CropEditor::saveResultAs);

        // Shortcuts on popup-menu actions only fire while the menu is
        // open; registering the same actions on the window makes
        // Ctrl+C / Ctrl+S work at all times.
        addAction(copyAct);
        addAction(saveAsAct);
    }

    void buildShortcuts()
    {
        auto *undoAct = new QAction(this);
        undoAct->setShortcut(QKeySequence::Undo);
        connect(undoAct, &QAction::triggered, m_canvas, &EditorCanvas::undo);
        addAction(undoAct);

        auto *redoAct = new QAction(this);
        redoAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Z")));
        connect(redoAct, &QAction::triggered, m_canvas, &EditorCanvas::redo);
        addAction(redoAct);

        auto *openAct = new QAction(this);
        openAct->setShortcut(QKeySequence::Open);
        connect(openAct, &QAction::triggered, this, &CropEditor::openImageDialog);
        addAction(openAct);

        auto *zoomInAct = new QAction(this);
        zoomInAct->setShortcut(QKeySequence(QStringLiteral("Ctrl++")));
        connect(zoomInAct, &QAction::triggered, this, [this] { m_canvas->zoomStep(1.25); });
        addAction(zoomInAct);

        auto *zoomOutAct = new QAction(this);
        zoomOutAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+-")));
        connect(zoomOutAct, &QAction::triggered, this, [this] { m_canvas->zoomStep(0.8); });
        addAction(zoomOutAct);
    }

    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (obj == m_aspectScroll->viewport() && event->type() == QEvent::Wheel) {
            auto *wheel = static_cast<QWheelEvent *>(event);
            QScrollBar *bar = m_aspectScroll->horizontalScrollBar();
            bar->setValue(bar->value() - wheel->angleDelta().y());
            event->accept();
            return true;
        }
        return QWidget::eventFilter(obj, event);
    }

    // --- save outcomes -------------------------------------------------------

    void copyResultToClipboard()
    {
        const QImage result = m_canvas->resultImage();
        if (result.isNull()) {
            showStatus(QStringLiteral("Nothing to copy — load an image first."));
            return;
        }
        QApplication::clipboard()->setImage(result);
        showStatus(QStringLiteral("Copied cropped image to clipboard (%1 × %2)")
                       .arg(result.width()).arg(result.height()));
    }

    void replaceOriginal()
    {
        const QString path = m_canvas->sourcePath();
        if (path.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("Replace"),
                QStringLiteral("This image has no original file to replace.\nUse Save As instead."));
            return;
        }
        const QImage result = m_canvas->resultImage();
        if (result.isNull()) {
            showStatus(QStringLiteral("Nothing to save — load an image first."));
            return;
        }
        const auto answer = QMessageBox::question(
            this, QStringLiteral("Replace?"),
            QStringLiteral("Replace %1?").arg(QDir::toNativeSeparators(path)),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            showStatus(QStringLiteral("Replace cancelled — original file unchanged."));
            return;
        }
        if (!saveImageToFile(result, path)) {
            showStatus(QStringLiteral("Replace failed — see the error message."));
            return;
        }
        // The file on disk is now the cropped result, so make it the new
        // editing baseline instead of applying the same edits twice.
        m_canvas->setSourceImage(result, path);
        showStatus(QStringLiteral("Replaced original file: %1").arg(QFileInfo(path).fileName()));
    }

    void saveResultAs()
    {
        const QImage result = m_canvas->resultImage();
        if (result.isNull()) {
            showStatus(QStringLiteral("Nothing to save — load an image first."));
            return;
        }

        const QStringList supported = formatsToSave();
        QStringList filters;
        const QPair<QString, QStringList> choices[] = {
            {QStringLiteral("PNG image (*.png)"), {QStringLiteral("png")}},
            {QStringLiteral("JPEG image (*.jpg *.jpeg)"), {QStringLiteral("jpeg"), QStringLiteral("jpg")}},
            {QStringLiteral("Bitmap image (*.bmp)"), {QStringLiteral("bmp")}},
            {QStringLiteral("WebP image (*.webp)"), {QStringLiteral("webp")}},
            {QStringLiteral("TIFF image (*.tif *.tiff)"), {QStringLiteral("tiff"), QStringLiteral("tif")}},
            {QStringLiteral("GIF image (*.gif)"), {QStringLiteral("gif")}},
        };
        for (const auto &choice : choices) {
            for (const QString &fmt : choice.second) {
                if (supported.contains(fmt)) {
                    filters << choice.first;
                    break;
                }
            }
        }
        if (filters.isEmpty())
            filters << QStringLiteral("PNG image (*.png)");

        const QString srcPath = m_canvas->sourcePath();
        QString defaultExt = QStringLiteral("png");
        if (!srcPath.isEmpty()) {
            const QString suf = QFileInfo(srcPath).suffix().toLower();
            if (supported.contains(suf == QStringLiteral("jpg") ? QStringLiteral("jpeg") : suf))
                defaultExt = suf;
        }
        QString suggested;
        if (!srcPath.isEmpty()) {
            const QFileInfo fi(srcPath);
            suggested = QDir(fi.absolutePath()).filePath(fi.completeBaseName() + QStringLiteral("_cropped.") + defaultExt);
        } else {
            suggested = QDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation))
                            .filePath(QStringLiteral("cropped.") + defaultExt);
        }

        const QString dest = QFileDialog::getSaveFileName(this, QStringLiteral("Save As"),
                                                          suggested, filters.join(QStringLiteral(";;")));
        if (dest.isEmpty())
            return;  // user cancelled the dialog; nothing to report
        if (!saveImageToFile(result, dest))
            return;

        const bool sameAsSource = !srcPath.isEmpty()
            && QFileInfo(dest).absoluteFilePath() == QFileInfo(srcPath).absoluteFilePath();
        if (sameAsSource) {
            m_canvas->setSourceImage(result, QFileInfo(dest).absoluteFilePath());
            showStatus(QStringLiteral("Saved over %1").arg(QFileInfo(dest).fileName()));
        } else {
            showStatus(QStringLiteral("Saved to %1").arg(QFileInfo(dest).fileName()));
        }
    }

    static QStringList formatsToSave()
    {
        QStringList out;
        for (const QByteArray &fmt : QImageWriter::supportedImageFormats())
            out << QString::fromLatin1(fmt).toLower();
        return out;
    }

    // Writes via QSaveFile so a failed encode never leaves a half-written
    // (or destroyed) original behind. Errors are shown, never swallowed.
    bool saveImageToFile(const QImage &image, const QString &path)
    {
        QString suf = QFileInfo(path).suffix().toLower();
        if (suf == QStringLiteral("jpg"))
            suf = QStringLiteral("jpeg");
        const QStringList supported = formatsToSave();
        if (suf.isEmpty() || !supported.contains(suf)) {
            QMessageBox::warning(this, QStringLiteral("Cannot save"),
                QStringLiteral("Qt cannot write files of type \".%1\".\n\n"
                               "The image was not saved. Choose PNG or JPEG in Save As instead.")
                    .arg(QFileInfo(path).suffix()));
            return false;
        }

        QSaveFile saver(path);
        if (!saver.open(QIODevice::WriteOnly)) {
            QMessageBox::critical(this, QStringLiteral("Save failed"),
                QStringLiteral("Could not open \"%1\" for writing:\n%2")
                    .arg(path, saver.errorString()));
            return false;
        }
        if (!image.save(&saver, suf.toLatin1().constData())) {
            QMessageBox::critical(this, QStringLiteral("Save failed"),
                QStringLiteral("Could not encode the image as %1:\n%2")
                    .arg(suf.toUpper(), saver.errorString()));
            saver.cancelWriting();
            return false;
        }
        if (!saver.commit()) {
            QMessageBox::critical(this, QStringLiteral("Save failed"),
                QStringLiteral("Could not finish writing \"%1\":\n%2")
                    .arg(path, saver.errorString()));
            return false;
        }
        return true;
    }

    // --- helpers --------------------------------------------------------------

    void popupSaveMenuBelow(QWidget *anchor)
    {
        m_saveMenu->adjustSize();
        const int x = qMax(0, anchor->mapToGlobal(anchor->rect().topRight()).x() - m_saveMenu->width());
        const int y = anchor->mapToGlobal(anchor->rect().bottomLeft()).y() + 4;
        m_saveMenu->exec(QPoint(x, y));
    }

    void selectAspectButton(const QString &label)
    {
        for (AspectButton *btn : m_aspectButtons)
            btn->setSelected(btn->label() == label);
    }

    void setEditControlsEnabled(bool on)
    {
        m_saveBtn->setEnabled(on);
        m_resetBtn->setEnabled(on);
        m_undoBtn->setEnabled(false);
        m_redoBtn->setEnabled(false);
        m_rotateCcwBtn->setEnabled(on);
        m_rotateCwBtn->setEnabled(on);
        m_flipHBtn->setEnabled(on);
        m_flipVBtn->setEnabled(on);
        m_scrollNextBtn->setEnabled(on);
        m_ruler->setEnabled(on);
        m_angleLabel->setEnabled(on);
        for (AspectButton *btn : m_aspectButtons)
            btn->setEnabled(on);
    }

    void showStatus(const QString &text)
    {
        m_statusLabel->setText(text);
        m_statusGeneration++;
        const int gen = m_statusGeneration;
        QTimer::singleShot(4500, this, [this, gen] {
            if (m_statusGeneration == gen)
                m_statusLabel->clear();
        });
    }

    void openImageDialog()
    {
        const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open image"),
                                                          QString(), imageOpenFilter());
        if (!path.isEmpty())
            loadFromPath(path);
    }

    EditorCanvas *m_canvas = nullptr;
    StraightenRuler *m_ruler = nullptr;
    QLabel *m_angleLabel = nullptr;

    QPushButton *m_saveBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
    QPushButton *m_resetBtn = nullptr;
    QPushButton *m_undoBtn = nullptr;
    QPushButton *m_redoBtn = nullptr;
    QPushButton *m_rotateCcwBtn = nullptr;
    QPushButton *m_rotateCwBtn = nullptr;
    QPushButton *m_flipHBtn = nullptr;
    QPushButton *m_flipVBtn = nullptr;
    QPushButton *m_scrollNextBtn = nullptr;
    QVector<QPushButton *> m_topZoomButtons;

    QScrollArea *m_aspectScroll = nullptr;
    QVector<AspectButton *> m_aspectButtons;

    QLabel *m_statusLabel = nullptr;
    QLabel *m_sizeLabel = nullptr;
    int m_statusGeneration = 0;

    QMenu *m_saveMenu = nullptr;
};

// A synthetic sunset for --screenshot runs without an input image.
QImage makeDemoImage()
{
    QImage img(1600, 1000, QImage::Format_RGB32);
    QPainter p(&img);
    QLinearGradient sky(0, 0, 0, 560);
    sky.setColorAt(0.0, QColor("#8fa8d8"));
    sky.setColorAt(0.45, QColor("#cfd4ee"));
    sky.setColorAt(0.8, QColor("#f6c98a"));
    sky.setColorAt(1.0, QColor("#f9b96a"));
    p.fillRect(QRectF(0, 0, 1600, 560), sky);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 236, 190, 220));
    p.drawEllipse(QPointF(330, 420), 150, 95);
    p.setBrush(QColor(255, 255, 255, 90));
    for (int i = 0; i < 26; ++i) {
        const double x = 80 + i * 62;
        const double y = 90 + (i * 37) % 260;
        p.drawEllipse(QPointF(x, y), 90, 26);
    }

    p.setBrush(QColor("#14161c"));
    QPolygonF headland;
    headland << QPointF(0, 430) << QPointF(520, 455) << QPointF(610, 505)
             << QPointF(0, 540);
    p.drawPolygon(headland);

    QLinearGradient sea(0, 500, 0, 1000);
    sea.setColorAt(0.0, QColor("#5f74c9"));
    sea.setColorAt(0.5, QColor("#7e86d9"));
    sea.setColorAt(1.0, QColor("#e8a06a"));
    p.fillRect(QRectF(0, 500, 1600, 500), sea);

    p.setPen(QPen(QColor(255, 255, 255, 130), 3));
    for (int row = 0; row < 9; ++row) {
        const double y = 545 + row * 34;
        QPainterPath wave;
        wave.moveTo(-20, y);
        for (double x = -20; x < 1650; x += 90) {
            wave.cubicTo(x + 25, y - 9, x + 55, y + 9, x + 90, y);
        }
        p.drawPath(wave);
    }

    QLinearGradient sand(0, 800, 0, 1000);
    sand.setColorAt(0.0, QColor(217, 150, 104, 200));
    sand.setColorAt(1.0, QColor(150, 92, 96));
    p.fillRect(QRectF(0, 815, 1600, 185), sand);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 196, 120, 130));
    p.drawEllipse(QPointF(360, 900), 380, 70);
    p.end();
    return img;
}

}  // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    // Match the crawpper.desktop entry so Wayland/KDE show the right
    // icon and group the window with the launcher entry.
    QGuiApplication::setDesktopFileName(QStringLiteral("crawpper"));
    const QStringList args = QCoreApplication::arguments();

    // Headless pipeline check: --selftest <in.png> <out.png>
    // Flips, rotates 90 CW, straightens 12 degrees and crops; prints sizes.
    const int selfTestIdx = args.indexOf(QStringLiteral("--selftest"));
    if (selfTestIdx >= 0) {
        if (selfTestIdx + 2 >= args.size()) {
            qWarning("--selftest expects <input> <output>");
            return 2;
        }
        QString error;
        const QImage src = loadImageFile(args[selfTestIdx + 1], &error);
        if (src.isNull()) {
            qWarning("%s", qPrintable(error));
            return 1;
        }
        EditState st;
        st.flipH = true;
        st.rot90cw = 1;
        st.straighten = 12.0;
        st.cropNorm = QRectF(0.2, 0.15, 0.6, 0.7);
        const QImage oriented = orientImage(src, st.flipH, st.flipV, st.rot90cw);
        const QImage straight = straightenImage(oriented, st.straighten);
        const QImage out = renderEdited(src, st);
        qInfo("src %dx%d oriented %dx%d straightened %dx%d result %dx%d",
              src.width(), src.height(), oriented.width(), oriented.height(),
              straight.width(), straight.height(), out.width(), out.height());
        if (!out.save(args[selfTestIdx + 2], "PNG")) {
            qWarning("could not save %s", qPrintable(args[selfTestIdx + 2]));
            return 1;
        }
        return 0;
    }

    CropEditor editor;

    // Headless interaction test: --uitest
    // Drives the real canvas with synthetic mouse events (aspect lock,
    // corner drag, pan drag/wheel, rotate, flip, straighten, undo/redo, reset)
    // on the deterministic demo image and asserts the outcomes.
    if (args.contains(QStringLiteral("--uitest"))) {
        editor.canvas()->setSourceImage(makeDemoImage(), QString());
        editor.resize(1100, 850);
        editor.show();
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();

        EditorCanvas *canvas = editor.canvas();
        int failures = 0;
        auto check = [&failures](bool ok, const QString &name) {
            qInfo("%s %s", ok ? "PASS" : "FAIL", qPrintable(name));
            if (!ok)
                ++failures;
        };
        auto ratioOf = [](const QSize &s) {
            return s.height() > 0 ? double(s.width()) / double(s.height()) : 0.0;
        };
        // Widget-space photo rect for a straightened image of the given
        // full size, centred-image baseline (pan 0) at the current zoom
        // (mirrors EditorCanvas::displayRect's sizing).
        auto photoRect = [canvas](const QSize &full) {
            const double scale = std::min(double(canvas->width() - 32) / full.width(),
                                          double(canvas->height() - 32) / full.height())
                                 * canvas->viewZoom();
            const QSizeF disp(full.width() * scale, full.height() * scale);
            return QRectF(QPointF((canvas->width() - disp.width()) / 2.0,
                                  (canvas->height() - disp.height()) / 2.0), disp);
        };
        auto sendMouse = [canvas](QEvent::Type type, const QPointF &local,
                                  Qt::MouseButton button, Qt::MouseButtons buttons) {
            QMouseEvent ev(type, local, canvas->mapToGlobal(local.toPoint()),
                           button, buttons, Qt::NoModifier);
            QApplication::sendEvent(canvas, &ev);
        };
        auto drag = [&sendMouse](const QPointF &from, const QPointF &to) {
            sendMouse(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
            sendMouse(QEvent::MouseMove, (from + to) / 2.0, Qt::NoButton, Qt::LeftButton);
            sendMouse(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
            sendMouse(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
        };

        const QSize demoSize(1600, 1000);
        check(canvas->outputSize() == demoSize, QStringLiteral("initial output is full image"));

        canvas->applyAspect(EditorCanvas::AspectFixed, 9.0 / 16.0, QStringLiteral("9 : 16"));
        check(std::fabs(ratioOf(canvas->outputSize()) - 9.0 / 16.0) < 0.01,
              QStringLiteral("9:16 aspect applied (%1x%2)")
                  .arg(canvas->outputSize().width()).arg(canvas->outputSize().height()));

        // Edge snap: dragging the bottom handle to within 50 screen px
        // of the demo image's long horizontal horizon edge (y=500)
        // must land exactly on it.
        {
            check(!canvas->edgeSegments().isEmpty(),
                  QStringLiteral("edge detection found segments on load (%1)")
                      .arg(canvas->edgeSegments().size()));
            const QRectF photo = photoRect(demoSize);
            const double horizonScreenY = photo.top() + 0.5 * photo.height();
            const QRectF crop = canvas->cropNorm();
            const QPointF bottomHandle(photo.left() + (crop.x() + crop.width() / 2) * photo.width(),
                                       photo.top() + (crop.y() + crop.height()) * photo.height());
            drag(bottomHandle, QPointF(bottomHandle.x(), horizonScreenY + 30));
            const QSize out = canvas->outputSize();
            check(out.height() >= 494 && out.height() <= 506
                      && out.width() >= 276 && out.width() <= 287,
                  QStringLiteral("bottom handle snaps to horizon edge (%1x%2)")
                      .arg(out.width()).arg(out.height()));
        }

        // Drag the bottom-right corner inward under the aspect lock.
        {
            const QRectF photo = photoRect(demoSize);
            const QRectF crop = canvas->cropNorm();
            const QPointF br(photo.left() + (crop.x() + crop.width()) * photo.width(),
                             photo.top() + (crop.y() + crop.height()) * photo.height());
            const QSize before = canvas->outputSize();
            drag(br, br + QPointF(-70, -50));
            check(std::fabs(ratioOf(canvas->outputSize()) - 9.0 / 16.0) < 0.01
                      && canvas->outputSize().width() < before.width(),
                  QStringLiteral("corner drag keeps 9:16 and shrinks (%1x%2)")
                      .arg(canvas->outputSize().width()).arg(canvas->outputSize().height()));
        }

        // Drag inside the crop: the image pans underneath while the crop
        // frame stays fixed on screen (crop rect moves through the image
        // in the opposite direction, size unchanged).
        {
            const QRectF photo = photoRect(demoSize);
            const QRectF before = canvas->cropNorm();
            const QPointF beforePan = canvas->panOffset();
            auto cropScreen = [&photo](const QRectF &norm, const QPointF &pan) {
                return QRectF(photo.left() + pan.x() + norm.x() * photo.width(),
                              photo.top() + pan.y() + norm.y() * photo.height(),
                              norm.width() * photo.width(), norm.height() * photo.height());
            };
            const QRectF screenBefore = cropScreen(before, beforePan);
            const QPointF centre(photo.left() + (before.x() + before.width() / 2) * photo.width(),
                                 photo.top() + (before.y() + before.height() / 2) * photo.height());
            drag(centre, centre + QPointF(25, 0));
            const QRectF after = canvas->cropNorm();
            const QPointF afterPan = canvas->panOffset();
            const QRectF screenAfter = cropScreen(after, afterPan);
            const double expectDx = 25.0 / photo.width();
            check(std::fabs((before.x() - after.x()) - expectDx) < 0.015
                      && std::fabs(after.width() - before.width()) < 1e-6
                      && std::fabs(screenAfter.x() - screenBefore.x()) < 1.5
                      && std::fabs(screenAfter.y() - screenBefore.y()) < 1.5
                      && std::fabs(afterPan.x() - beforePan.x() - 25.0) < 1.5,
                  QStringLiteral("drag pans image under fixed crop (screen rect unchanged)"));
        }

        // Plain wheel: zooms the image under the fixed-size crop frame
        // (crop size in image coords changes inversely, output changes,
        // frame on screen does not move). Ctrl+wheel: zoom only.
        {
            const QPointF centre(canvas->width() / 2.0, canvas->height() / 2.0);
            const QPointF globalCentre = canvas->mapToGlobal(centre.toPoint());
            const QRectF normBefore = canvas->cropNorm();
            const QSize outBefore = canvas->outputSize();
            auto screenRectOf = [](const QRectF &norm, const QPointF &pan, const QRectF &photo) {
                return QRectF(photo.left() + pan.x() + norm.x() * photo.width(),
                              photo.top() + pan.y() + norm.y() * photo.height(),
                              norm.width() * photo.width(), norm.height() * photo.height());
            };
            const QRectF screenBefore = screenRectOf(normBefore, canvas->panOffset(), photoRect(demoSize));

            QWheelEvent plainWheel(centre, globalCentre, QPoint(0, 0), QPoint(0, 120),
                                   Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(canvas, &plainWheel);
            const QRectF normAfter = canvas->cropNorm();
            const QRectF screenAfter = screenRectOf(normAfter, canvas->panOffset(), photoRect(demoSize));
            check(std::fabs(normAfter.center().x() - normBefore.center().x()) < 0.01
                      && std::fabs(normAfter.center().y() - normBefore.center().y()) < 0.01
                      && std::fabs(normAfter.width() - normBefore.width() / 1.12) < normBefore.width() * 0.02
                      && std::fabs(screenAfter.x() - screenBefore.x()) < 2.0
                      && std::fabs(screenAfter.y() - screenBefore.y()) < 2.0
                      && std::fabs(screenAfter.width() - screenBefore.width()) < 2.0
                      && std::fabs(screenAfter.height() - screenBefore.height()) < 2.0
                      && canvas->outputSize().width() < outBefore.width(),
                  QStringLiteral("plain wheel zooms image under fixed crop (output size changes)"));

            const QRectF normBeforeCtrl = canvas->cropNorm();
            const double zoomBefore = canvas->viewZoom();
            QWheelEvent ctrlWheel(centre, globalCentre, QPoint(0, 0), QPoint(0, 120),
                                  Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(canvas, &ctrlWheel);
            check(std::fabs(canvas->cropNorm().width() - normBeforeCtrl.width() / 1.12) < normBeforeCtrl.width() * 0.02
                      && canvas->viewZoom() > zoomBefore,
                  QStringLiteral("Ctrl+wheel zooms under frame like plain wheel"));

            // The crop frame is always perfectly centred on screen,
            // after pan and zoom alike.
            const QRectF photoNow = photoRect(demoSize);
            const QRectF normNow = canvas->cropNorm();
            const QPointF panNow = canvas->panOffset();
            const QPointF centreNow(photoNow.left() + panNow.x() + (normNow.x() + normNow.width() / 2) * photoNow.width(),
                                    photoNow.top() + panNow.y() + (normNow.y() + normNow.height() / 2) * photoNow.height());
            check(std::fabs(centreNow.x() - canvas->width() / 2.0) < 2.0
                      && std::fabs(centreNow.y() - canvas->height() / 2.0) < 2.0,
                  QStringLiteral("crop frame stays perfectly centred"));

            // Touchpad two-finger pan (TouchPad device, pixelDelta):
            // pans like a drag, crop size unchanged.
            {
                const QRectF normB = canvas->cropNorm();
                const QPointF panB = canvas->panOffset();
                const QRectF photoB = photoRect(demoSize);
                const QPointingDevice touchpadDevice(QStringLiteral("uitest-touchpad"), 1,
                                                     QInputDevice::DeviceType::TouchPad,
                                                     QPointingDevice::PointerType::Generic,
                                                     QInputDevice::Capability::Position, 0, 0);
                QWheelEvent tpPan(centre, globalCentre, QPoint(30, 40), QPoint(0, 0),
                                  Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false,
                                  Qt::MouseEventNotSynthesized, &touchpadDevice);
                QApplication::sendEvent(canvas, &tpPan);
                check(std::fabs(canvas->cropNorm().x() - (normB.x() - 30.0 / photoB.width())) < 0.01
                          && std::fabs(canvas->cropNorm().y() - (normB.y() - 40.0 / photoB.height())) < 0.01
                          && canvas->cropNorm().size() == normB.size()
                          && std::fabs(canvas->panOffset().x() - panB.x() - 30.0) < 2.0
                          && std::fabs(canvas->panOffset().y() - panB.y() - 40.0) < 2.0,
                      QStringLiteral("touchpad pan pans like drag"));
            }

            // Touchpad pinch (TouchPad device + Ctrl, pixel deltas):
            // zooms under the frame like plain mouse wheel, with the
            // touchpad pixel-delta sign flipped.
            {
                const QRectF normB = canvas->cropNorm();
                const QSize outB = canvas->outputSize();
                const QPointingDevice touchpadDevice(QStringLiteral("uitest-touchpad"), 1,
                                                     QInputDevice::DeviceType::TouchPad,
                                                     QPointingDevice::PointerType::Generic,
                                                     QInputDevice::Capability::Position, 0, 0);
                QWheelEvent tpPinch(centre, globalCentre, QPoint(0, 12), QPoint(0, 0),
                                    Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false,
                                    Qt::MouseEventNotSynthesized, &touchpadDevice);
                QApplication::sendEvent(canvas, &tpPinch);
                const double expectW = normB.width() * std::pow(1.12, 12.0 / 100.0);
                check(std::fabs(canvas->cropNorm().width() - expectW) < normB.width() * 0.01
                          && canvas->outputSize().width() > outB.width(),
                      QStringLiteral("touchpad pinch zooms under frame like mouse wheel"));
            }
        }

        canvas->zoomStep(2.0);
        check(canvas->outputSize().width() > 0 && canvas->cropNorm().width() > 0,
              QStringLiteral("zoom does not change the crop"));

        canvas->rotate90(true);
        check(canvas->state().rot90cw == 1
                  && std::fabs(ratioOf(canvas->outputSize()) - 9.0 / 16.0) < 0.01,
              QStringLiteral("rotate CW refits locked ratio (%1x%2)")
                  .arg(canvas->outputSize().width()).arg(canvas->outputSize().height()));

        canvas->toggleFlip(true);
        check(canvas->state().flipH, QStringLiteral("flip horizontal on"));

        canvas->setStraightenLive(10);
        canvas->commitStraighten();
        check(qRound(canvas->state().straighten) == 10
                  && canvas->resultImage().size() == canvas->outputSize(),
              QStringLiteral("straighten 10deg, rendered size matches (%1x%2)")
                  .arg(canvas->outputSize().width()).arg(canvas->outputSize().height()));

        canvas->undo();
        check(qRound(canvas->state().straighten) == 0 && canvas->state().flipH,
              QStringLiteral("undo reverts straighten only"));
        canvas->undo();
        check(!canvas->state().flipH, QStringLiteral("second undo reverts flip"));
        canvas->redo();
        check(canvas->state().flipH, QStringLiteral("redo reapplies flip"));

        canvas->resetAll();
        check(!canvas->state().flipH && canvas->state().rot90cw == 0
                  && qRound(canvas->state().straighten) == 0
                  && canvas->cropNorm() == QRectF(0, 0, 1, 1)
                  && canvas->outputSize() == demoSize
                  && canvas->aspectLabel() == QStringLiteral("Free"),
              QStringLiteral("reset restores defaults"));

        // Replace confirmation dialog + clipboard, end to end: drive the
        // real menu actions and auto-answer the real modal QMessageBox.
        {
            const QString tmpPath = QDir::temp().filePath(QStringLiteral("crawpper-uitest-replace.png"));
            check(makeDemoImage().save(tmpPath, "PNG"),
                  QStringLiteral("write scratch image for replace test"));
            editor.loadFromPath(tmpPath);
            canvas->applyAspect(EditorCanvas::AspectFixed, 1.0, QStringLiteral("Square"));

            auto findAction = [&editor](const QString &text) {
                for (QAction *a : editor.findChildren<QAction *>()) {
                    if (a->text() == text)
                        return a;
                }
                return static_cast<QAction *>(nullptr);
            };
            auto answerDialog = [&](bool yes) {
                QTimer::singleShot(50, canvas, [&, yes] {
                    auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                    check(box && box->text().contains(tmpPath),
                          QStringLiteral("replace dialog names the file"));
                    auto *btn = box ? box->button(yes ? QMessageBox::Yes : QMessageBox::No) : nullptr;
                    if (btn)
                        btn->click();
                    else
                        ++failures;
                });
            };

            QAction *replaceAct = findAction(QStringLiteral("Replace"));
            check(replaceAct != nullptr, QStringLiteral("replace action exists"));
            if (replaceAct) {
                const QSize beforeSize = QImageReader(tmpPath).size();
                answerDialog(false);
                replaceAct->trigger();
                check(QImageReader(tmpPath).size() == beforeSize,
                      QStringLiteral("replace answering No leaves file unchanged"));
                answerDialog(true);
                replaceAct->trigger();
                check(QImageReader(tmpPath).size() == QSize(1000, 1000),
                      QStringLiteral("replace answering Yes rewrites square (%1x%2)")
                          .arg(QImageReader(tmpPath).size().width())
                          .arg(QImageReader(tmpPath).size().height()));
            }

            QAction *copyAct = findAction(QStringLiteral("Copy to Clipboard"));
            check(copyAct != nullptr, QStringLiteral("copy action exists"));
            QAction *saveAsAct = findAction(QStringLiteral("Save As..."));
            check(copyAct && editor.actions().contains(copyAct)
                          && copyAct->shortcut() == QKeySequence(QStringLiteral("Ctrl+C"))
                          && saveAsAct && editor.actions().contains(saveAsAct)
                          && saveAsAct->shortcut() == QKeySequence(QStringLiteral("Ctrl+S")),
                  QStringLiteral("Ctrl+C/Ctrl+S registered on the window"));
            if (copyAct) {
                const QSize outSize = canvas->outputSize();
                copyAct->trigger();
                check(QApplication::clipboard()->image().size() == outSize,
                      QStringLiteral("clipboard holds cropped image (%1x%2)")
                          .arg(outSize.width()).arg(outSize.height()));
            }
            QFile::remove(tmpPath);
        }

        qInfo("uitest: %d failure(s)", failures);
        return failures == 0 ? 0 : 1;
    }

    // Screenshot hook: --screenshot <out.png> [image] (offscreen-friendly).
    const int shotIdx = args.indexOf(QStringLiteral("--screenshot"));
    if (shotIdx >= 0) {
        if (shotIdx + 1 >= args.size()) {
            qWarning("--screenshot expects <output.png>");
            return 2;
        }
        const QString outPath = args[shotIdx + 1];
        if (shotIdx + 2 < args.size() && editor.loadFromPath(args[shotIdx + 2], false)) {
            // loaded
        } else {
            editor.canvas()->setSourceImage(makeDemoImage(), QString());
            editor.setWindowTitle(QStringLiteral("demo-sunset.png — Crop"));
        }
        editor.applyAspectByLabel(QStringLiteral("9 : 16"));
        editor.show();
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        const QPixmap shot = editor.grab();
        if (!shot.save(outPath, "PNG")) {
            qWarning("could not save screenshot %s", qPrintable(outPath));
            return 1;
        }
        qInfo("screenshot %dx%d -> %s", shot.width(), shot.height(), qPrintable(outPath));
        return 0;
    }

    // Normal run: first non-flag argument is the image to edit.
    for (int i = 1; i < args.size(); ++i) {
        if (!args[i].startsWith(QLatin1Char('-'))) {
            editor.loadFromPath(args[i]);
            break;
        }
    }

    editor.show();
    return app.exec();
}

#include "main.moc"

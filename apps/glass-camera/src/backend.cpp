#include "backend.h"
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QStandardPaths>
#include <QUrl>
#include <QFile>
#include <QMetaObject>
#include <QPointer>
#include <thread>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <unistd.h>

namespace {
int xioctl(int fd, unsigned long request, void* arg) {
    int r;
    do { r = ::ioctl(fd, request, arg); } while (r == -1 && errno == EINTR);
    return r;
}
QString fourcc(quint32 f) {
    QString s;
    for (int i = 0; i < 4; i++) {
        char c = char((f >> (i * 8)) & 0xff);
        s += (c >= 32 && c < 127) ? QLatin1Char(c) : QLatin1Char('?');
    }
    return s.trimmed();
}
QVariantMap probeDevice(const QString& path) {
    QVariantMap out{{QStringLiteral("path"), path},
                    {QStringLiteral("name"), path},
                    {QStringLiteral("driver"), QString()},
                    {QStringLiteral("bus"), QString()},
                    {QStringLiteral("formats"), QStringList()},
                    {QStringLiteral("capture"), false},
                    {QStringLiteral("error"), QString()}};
    int fd = ::open(path.toLocal8Bit().constData(), O_RDWR | O_NONBLOCK);
    if (fd < 0) {
        out[QStringLiteral("error")] =
            QStringLiteral("cannot open: %1").arg(QString::fromLocal8Bit(std::strerror(errno)));
        return out;
    }
    v4l2_capability cap{};
    if (xioctl(fd, VIDIOC_QUERYCAP, &cap) == 0) {
        out[QStringLiteral("name")] = QString::fromLocal8Bit(
            reinterpret_cast<const char*>(cap.card));
        out[QStringLiteral("driver")] = QString::fromLocal8Bit(
            reinterpret_cast<const char*>(cap.driver));
        out[QStringLiteral("bus")] = QString::fromLocal8Bit(
            reinterpret_cast<const char*>(cap.bus_info));
        quint32 caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS)
            ? cap.device_caps : cap.capabilities;
        out[QStringLiteral("capture")] =
            bool(caps & V4L2_CAP_VIDEO_CAPTURE) && bool(caps & V4L2_CAP_STREAMING);
    } else {
        out[QStringLiteral("error")] =
            QStringLiteral("not a V4L2 device: %1")
                .arg(QString::fromLocal8Bit(std::strerror(errno)));
    }
    QStringList formats;
    for (quint32 i = 0; i < 32; i++) {
        v4l2_fmtdesc fmt{};
        fmt.index = i;
        fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd, VIDIOC_ENUM_FMT, &fmt) != 0) break;
        formats << fourcc(fmt.pixelformat);
    }
    out[QStringLiteral("formats")] = formats;
    ::close(fd);
    return out;
}
QImage yuyvToImage(const uchar* data, int width, int height,
                   int stride, int bytesUsed) {
    if (stride < width * 2 || bytesUsed < stride * (height - 1) + width * 2)
        return QImage();
    QImage img(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; y++) {
        const uchar* row = data + y * stride;
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < width; x += 2) {
            int y0 = row[x * 2], u = row[x * 2 + 1] - 128;
            // Odd widths: the last pixel has no pair to read.
            int y1 = x + 1 < width ? row[x * 2 + 2] : y0;
            int v = (x + 1 < width ? row[x * 2 + 3] : row[x * 2 + 1]) - 128;
            auto conv = [&](int yy) {
                // V4L2 YUYV is limited-range BT.601 (Y 16..235);
                // expand it or captures look washed out.
                double yv = 1.164 * (yy - 16);
                int r = qBound(0, int(yv + 1.596 * v), 255);
                int g = qBound(0, int(yv - 0.392 * u - 0.813 * v), 255);
                int b = qBound(0, int(yv + 2.017 * u), 255);
                return qRgb(r, g, b);
            };
            line[x] = conv(y0);
            if (x + 1 < width) line[x + 1] = conv(y1);
        }
    }
    return img;
}
} // namespace

CameraBackend::CameraBackend(QObject* parent) : QObject(parent) { refresh(); }
QString CameraBackend::picturesDir() const {
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
}
void CameraBackend::refresh() {
    m_devices.clear();
    m_details.clear();
    QDir dev(QStringLiteral("/dev"));
    for (const QString& name : dev.entryList(
             {QStringLiteral("video*")}, QDir::System | QDir::Files, QDir::Name)) {
        QString path = QStringLiteral("/dev/") + name;
        m_devices << path;
        m_details << probeDevice(path);
    }
    m_photos.clear();
    QDir pics(picturesDir());
    auto infos = pics.entryInfoList(
        {QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"),
         QStringLiteral("*.png"), QStringLiteral("*.webp")},
        QDir::Files, QDir::Time);
    for (const QFileInfo& fi : infos) {
        if (m_photos.size() >= 24) break;
        QImageReader reader(fi.absoluteFilePath());
        QSize size = reader.size();
        m_photos << QVariantMap{
            {QStringLiteral("name"), fi.fileName()},
            {QStringLiteral("path"), fi.absoluteFilePath()},
            {QStringLiteral("width"), size.width()},
            {QStringLiteral("height"), size.height()},
            {QStringLiteral("sizeKb"), qint64(fi.size() / 1024)},
            {QStringLiteral("modified"),
             fi.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))}};
    }
    emit changed();
}
bool CameraBackend::openPictures() {
    return QDesktopServices::openUrl(QUrl::fromLocalFile(picturesDir()));
}
bool CameraBackend::openPhoto(const QString& path) {
    return QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}
bool CameraBackend::moveToTrash(const QString& path) {
    QString trashed;
    if (!QFile::moveToTrash(path, &trashed)) {
        m_status = QStringLiteral("Could not move %1 to the trash — nothing was deleted.")
                       .arg(QFileInfo(path).fileName());
        emit changed(); return false;
    }
    m_status = QStringLiteral("Moved %1 to the trash.").arg(QFileInfo(path).fileName());
    if (m_lastCapture == path) m_lastCapture.clear();
    refresh();
    return true;
}
void CameraBackend::captureStill(const QString& devicePath, int width,
                                 int height, bool mirror,
                                 const QString& format) {
    if (m_capturing) {
        m_status = QStringLiteral("A capture is already running.");
        emit changed(); return;
    }
    m_capturing = true;
    m_status = QStringLiteral("Capturing from %1…").arg(devicePath);
    emit changed();
    // The V4L2 stream waits on the device; run it off the UI thread so
    // the countdown/capsule stay live, then land the result queued.
    // QPointer: quitting mid-capture must not call into a dead backend.
    QPointer<CameraBackend> self(this);
    const QString pics = picturesDir();
    std::thread([self, devicePath, width, height, mirror, format, pics] {
        CaptureResult r = doCapture(devicePath, width, height, mirror, format, pics);
        if (!self) return;
        QMetaObject::invokeMethod(self, [self, r] {
            if (!self) return;
            self->m_capturing = false;
            self->m_status = r.status;
            if (!r.path.isEmpty()) self->m_lastCapture = r.path;
            self->refresh(); // emits changed with the new recent + status
        }, Qt::QueuedConnection);
    }).detach();
}
CameraBackend::CaptureResult CameraBackend::doCapture(
        const QString& devicePath, int reqWidth, int reqHeight,
        bool mirror, const QString& format, const QString& picsDir) {
    auto fail = [](const QString& why) {
        return CaptureResult{QString(), why};
    };

    int fd = ::open(devicePath.toLocal8Bit().constData(), O_RDWR | O_NONBLOCK);
    if (fd < 0)
        return fail(QStringLiteral("Cannot open %1: %2").arg(
            devicePath, QString::fromLocal8Bit(std::strerror(errno))));
    struct FdGuard { int fd; ~FdGuard() { ::close(fd); } } guard{fd};

    // Prefer MJPEG (camera-compressed, decodes straight to an image);
    // fall back to YUYV and convert by hand.
    quint32 chosen = 0;
    for (quint32 i = 0; i < 32 && !chosen; i++) {
        v4l2_fmtdesc fmt{};
        fmt.index = i;
        fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd, VIDIOC_ENUM_FMT, &fmt) != 0) break;
        if (fmt.pixelformat == V4L2_PIX_FMT_MJPEG) chosen = fmt.pixelformat;
    }
    if (!chosen) {
        for (quint32 i = 0; i < 32 && !chosen; i++) {
            v4l2_fmtdesc fmt{};
            fmt.index = i;
            fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            if (xioctl(fd, VIDIOC_ENUM_FMT, &fmt) != 0) break;
            if (fmt.pixelformat == V4L2_PIX_FMT_YUYV) chosen = fmt.pixelformat;
        }
    }
    if (!chosen)
        return fail(QStringLiteral("%1 offers neither MJPEG nor YUYV, so this "
                                   "build cannot capture from it.").arg(devicePath));

    v4l2_format fmt{};
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width = quint32(qBound(160, reqWidth, 7680));
    fmt.fmt.pix.height = quint32(qBound(120, reqHeight, 4320));
    fmt.fmt.pix.pixelformat = chosen;
    fmt.fmt.pix.field = V4L2_FIELD_NONE;
    if (xioctl(fd, VIDIOC_S_FMT, &fmt) != 0)
        return fail(QStringLiteral("Setting %1 format failed: %2").arg(
            fourcc(chosen), QString::fromLocal8Bit(std::strerror(errno))));
    const int width = int(fmt.fmt.pix.width), height = int(fmt.fmt.pix.height);

    v4l2_requestbuffers req{};
    req.count = 4;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    if (xioctl(fd, VIDIOC_REQBUFS, &req) != 0 || req.count == 0)
        return fail(QStringLiteral("Buffer request failed: %1")
                        .arg(QString::fromLocal8Bit(std::strerror(errno))));

    struct Buffer { void* start = nullptr; size_t length = 0; };
    QVector<Buffer> buffers(int(req.count));
    auto unmapAll = [&buffers] {
        for (Buffer& b : buffers)
            if (b.start && b.start != MAP_FAILED) ::munmap(b.start, b.length);
    };
    for (quint32 i = 0; i < req.count; i++) {
        v4l2_buffer buf{};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        if (xioctl(fd, VIDIOC_QUERYBUF, &buf) != 0) {
            unmapAll();
            return fail(QStringLiteral("QUERYBUF failed: %1")
                            .arg(QString::fromLocal8Bit(std::strerror(errno))));
        }
        buffers[int(i)].length = buf.length;
        buffers[int(i)].start = ::mmap(nullptr, buf.length,
            PROT_READ | PROT_WRITE, MAP_SHARED, fd, buf.m.offset);
        if (buffers[int(i)].start == MAP_FAILED) {
            unmapAll();
            return fail(QStringLiteral("mmap failed: %1")
                            .arg(QString::fromLocal8Bit(std::strerror(errno))));
        }
        if (xioctl(fd, VIDIOC_QBUF, &buf) != 0) {
            unmapAll();
            return fail(QStringLiteral("QBUF failed: %1")
                            .arg(QString::fromLocal8Bit(std::strerror(errno))));
        }
    }
    v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (xioctl(fd, VIDIOC_STREAMON, &type) != 0) {
        unmapAll();
        return fail(QStringLiteral("STREAMON failed: %1")
                        .arg(QString::fromLocal8Bit(std::strerror(errno))));
    }

    QImage image;
    // Skip the first frames: auto-exposure is still settling.
    for (int frame = 0; frame < 8 && image.isNull(); frame++) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        timeval tv{2, 0};
        if (::select(fd + 1, &fds, nullptr, nullptr, &tv) <= 0) break;
        v4l2_buffer buf{};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd, VIDIOC_DQBUF, &buf) != 0) break;
        if (frame >= 3) {
            const uchar* data = static_cast<const uchar*>(buffers[int(buf.index)].start);
            if (chosen == V4L2_PIX_FMT_MJPEG)
                image = QImage::fromData(data, int(buf.bytesused), "JPEG");
            else
                image = yuyvToImage(data, width, height,
                                    int(fmt.fmt.pix.bytesperline),
                                    int(buf.bytesused));
        }
        xioctl(fd, VIDIOC_QBUF, &buf);
    }
    xioctl(fd, VIDIOC_STREAMOFF, &type);
    unmapAll();
    if (image.isNull())
        return fail(QStringLiteral("No usable frame arrived from %1 within "
                                   "the wait — nothing was saved.").arg(devicePath));

    if (mirror) image = image.mirrored(true, false);
    QDir().mkpath(picsDir);
    bool png = format.compare(QStringLiteral("png"), Qt::CaseInsensitive) == 0;
    QString stamp = QDateTime::currentDateTime()
                        .toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    QString dest = picsDir + QStringLiteral("/Glass Camera ") + stamp
                 + (png ? QStringLiteral(".png") : QStringLiteral(".jpg"));
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = picsDir + QStringLiteral("/Glass Camera ") + stamp
             + QStringLiteral(" ") + QString::number(n)
             + (png ? QStringLiteral(".png") : QStringLiteral(".jpg"));
    if (!image.save(dest, png ? "PNG" : "JPEG", 92))
        return fail(QStringLiteral("Captured a frame but could not write %1.").arg(dest));
    return {dest, QStringLiteral("Saved %1 (%2×%3).")
                      .arg(QFileInfo(dest).fileName())
                      .arg(image.width()).arg(image.height())};
}

#include "backend.h"
#include <QCamera>
#include <QCameraDevice>
#include <QCameraFormat>
#include <QImageCapture>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QVideoSink>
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
// Shared save rules for both capture routes (QImageCapture frame and
// V4L2 frame): mirror, ~/Pictures, timestamped name that never
// overwrites a same-second capture, real size in the status.
struct SaveResult { QString path; QString status; };
SaveResult saveCapturedImage(QImage image, bool mirror,
                             const QString& format,
                             const QString& picsDir) {
    if (image.isNull())
        return {QString(), QStringLiteral("No usable frame arrived — "
                                          "nothing was saved.")};
    if (mirror) image = image.mirrored(true, false);
    QDir().mkpath(picsDir);
    bool png = format.compare(QStringLiteral("png"),
                              Qt::CaseInsensitive) == 0;
    QString stamp = QDateTime::currentDateTime()
                        .toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    QString dest = picsDir + QStringLiteral("/Glass Camera ") + stamp
                 + (png ? QStringLiteral(".png") : QStringLiteral(".jpg"));
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = picsDir + QStringLiteral("/Glass Camera ") + stamp
             + QStringLiteral(" ") + QString::number(n)
             + (png ? QStringLiteral(".png") : QStringLiteral(".jpg"));
    if (!image.save(dest, png ? "PNG" : "JPEG", 92))
        return {QString(), QStringLiteral("Captured a frame but could "
                                          "not write %1.").arg(dest)};
    return {dest, QStringLiteral("Saved %1 (%2×%3).")
                      .arg(QFileInfo(dest).fileName())
                      .arg(image.width()).arg(image.height())};
}
} // namespace

CameraBackend::CameraBackend(QObject* parent) : QObject(parent) {
    // QtMultimedia session: camera is attached on selectDevice(), the
    // QML VideoOutput sink via attachPreview(); stills land here.
    m_session = new QMediaCaptureSession(this);
    m_imageCapture = new QImageCapture(this);
    m_imageCapture->setQuality(QImageCapture::VeryHighQuality);
    m_session->setImageCapture(m_imageCapture);
    connect(m_imageCapture, &QImageCapture::imageCaptured, this,
            [this](int, const QImage& image) {
        SaveResult saved = saveCapturedImage(image, m_pendingMirror,
                                             m_pendingFormat,
                                             picturesDir());
        m_capturing = false;
        m_status = saved.status;
        if (!saved.path.isEmpty()) m_lastCapture = saved.path;
        refresh(); // emits changed with the new recent + status
    });
    connect(m_imageCapture, &QImageCapture::errorOccurred, this,
            [this](int, QImageCapture::Error, const QString& errorString) {
        m_capturing = false;
        m_status = errorString.isEmpty()
            ? QStringLiteral("Capture failed — nothing was saved.")
            : QStringLiteral("Capture failed: %1").arg(errorString);
        emit changed();
    });
    // Hotplug: re-enumerate when cameras come and go. refresh() stops
    // the preview if the selected camera vanished.
    m_mediaDevices = new QMediaDevices(this);
    connect(m_mediaDevices, &QMediaDevices::videoInputsChanged, this,
            [this] { refresh(); });
    refresh();
}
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
    // Merge QtMultimedia's view: tag each V4L2 node with its matching
    // QCameraDevice id (by id == /dev path, else description vs the
    // kernel name) and append Qt-only devices instead of hiding them.
    for (const QCameraDevice& dev : QMediaDevices::videoInputs()) {
        const QString id = QString::fromUtf8(dev.id());
        bool matched = false;
        for (int i = 0; i < m_details.size(); i++) {
            QVariantMap d = m_details[i].toMap();
            const QString path = d.value(QStringLiteral("path")).toString();
            const QString name = d.value(QStringLiteral("name")).toString();
            if (id == path
                    || (!name.isEmpty()
                        && (dev.description().contains(name,
                                                       Qt::CaseInsensitive)
                            || name.contains(dev.description(),
                                             Qt::CaseInsensitive)))) {
                d[QStringLiteral("qtId")] = id;
                d[QStringLiteral("qtDescription")] = dev.description();
                m_details[i] = d;
                matched = true;
                break;
            }
        }
        if (!matched) {
            QStringList formats;
            for (const QCameraFormat& f : dev.videoFormats()) {
                QString r = QStringLiteral("%1x%2")
                                .arg(f.resolution().width())
                                .arg(f.resolution().height());
                if (!formats.contains(r)) formats << r;
            }
            m_devices << id;
            m_details << QVariantMap{
                {QStringLiteral("path"), QString()},
                {QStringLiteral("name"), dev.description()},
                {QStringLiteral("driver"), QStringLiteral("QtMultimedia")},
                {QStringLiteral("bus"), QString()},
                {QStringLiteral("formats"), formats},
                {QStringLiteral("capture"), true},
                {QStringLiteral("error"), QString()},
                {QStringLiteral("qtId"), id},
                {QStringLiteral("qtDescription"), dev.description()}};
        }
    }
    for (int i = 0; i < m_details.size(); i++) {
        QVariantMap d = m_details[i].toMap();
        if (!d.contains(QStringLiteral("qtId")))
            d[QStringLiteral("qtId")] = QString();
        if (!d.contains(QStringLiteral("qtDescription")))
            d[QStringLiteral("qtDescription")] = QString();
        m_details[i] = d;
    }
    // Selected camera unplugged: stop previewing a ghost.
    if (m_camera) {
        bool stillThere = false;
        for (const QCameraDevice& dev : QMediaDevices::videoInputs())
            if (dev.id() == m_camera->cameraDevice().id())
                stillThere = true;
        if (!stillThere) {
            stopCamera();
            m_previewError = QStringLiteral(
                "The selected camera was disconnected.");
        }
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
    // Live Qt camera: capture through QImageCapture (the device is
    // already open for preview, so the V4L2 route would hit EBUSY).
    if (m_camera && m_previewActive && m_imageCapture) {
        if (!m_imageCapture->isReadyForCapture()) {
            m_status = QStringLiteral("The camera is not ready to "
                                      "capture yet — try again in a "
                                      "moment.");
            emit changed(); return;
        }
        m_capturing = true;
        m_pendingMirror = mirror;
        m_pendingFormat = format;
        m_status = QStringLiteral("Capturing…");
        emit changed();
        m_imageCapture->capture(); // lands in imageCaptured/errorOccurred
        return;
    }
    if (devicePath.isEmpty()) {
        // Qt-only device with no live preview: no V4L2 node to fall
        // back to, so say that instead of failing obscurely.
        m_status = m_previewError.isEmpty()
            ? QStringLiteral("No live camera to capture from.")
            : m_previewError;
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

    SaveResult saved = saveCapturedImage(image, mirror, format, picsDir);
    return {saved.path, saved.status};
}


// ---- QtMultimedia preview + capture ---------------------------------
// QCamera -> QMediaCaptureSession -> QML VideoOutput sink (preview)
// and QImageCapture (shutter). Selection is by the deviceDetails entry
// the user picked; matching to a QCameraDevice happened in refresh()
// (qtId) with id/description fallbacks here.

void CameraBackend::attachPreview(QObject* videoSink) {
    m_sink = qobject_cast<QVideoSink*>(videoSink);
    if (m_session) m_session->setVideoOutput(m_sink.data());
}
void CameraBackend::setRequestedResolution(int width, int height) {
    m_reqWidth = qBound(160, width, 7680);
    m_reqHeight = qBound(120, height, 4320);
    applyCameraFormat();
}
void CameraBackend::applyCameraFormat() {
    if (!m_camera) return;
    const QList<QCameraFormat> formats =
        m_camera->cameraDevice().videoFormats();
    if (formats.isEmpty()) return; // driver decides; size reported later
    QCameraFormat best;
    qint64 bestScore = -1;
    for (const QCameraFormat& f : formats) {
        const QSize r = f.resolution();
        if (!r.isValid()) continue;
        // Closest resolution wins; frame rate breaks ties upward.
        qint64 score = qint64(qAbs(r.width() - m_reqWidth)
                              + qAbs(r.height() - m_reqHeight)) * 1000
                     - qint64(f.maxFrameRate());
        if (bestScore < 0 || score < bestScore) {
            bestScore = score;
            best = f;
        }
    }
    if (!best.isNull() && best != m_camera->cameraFormat())
        m_camera->setCameraFormat(best);
}
void CameraBackend::stopCamera() {
    if (!m_camera) { m_previewActive = false; return; }
    m_camera->stop();
    if (m_session) m_session->setCamera(nullptr);
    m_camera->deleteLater();
    m_camera = nullptr;
    m_previewActive = false;
}
void CameraBackend::selectDevice(const QString& devicePath,
                                 const QString& qtId) {
    m_selectedDevice = devicePath;
    m_selectedQtId = qtId;
    if (devicePath.isEmpty() && qtId.isEmpty()) {
        stopCamera();
        m_previewError.clear();
        emit changed();
        return;
    }
    // Resolve the Qt camera: explicit qtId, the qtId refresh() matched
    // onto this entry, a raw id equal to the /dev path, then a
    // description match against the kernel-reported name.
    QString wantId = qtId;
    QString wantName;
    for (const QVariant& v : m_details) {
        QVariantMap d = v.toMap();
        if (d.value(QStringLiteral("path")).toString() == devicePath
                && (qtId.isEmpty()
                    || d.value(QStringLiteral("qtId")).toString() == qtId)) {
            if (wantId.isEmpty())
                wantId = d.value(QStringLiteral("qtId")).toString();
            wantName = d.value(QStringLiteral("name")).toString();
            break;
        }
    }
    QCameraDevice chosen;
    for (const QCameraDevice& dev : QMediaDevices::videoInputs()) {
        const QString id = QString::fromUtf8(dev.id());
        if ((!wantId.isEmpty() && id == wantId) || id == devicePath) {
            chosen = dev;
            break;
        }
        if (chosen.isNull() && !wantName.isEmpty()
                && (dev.description().contains(wantName,
                                               Qt::CaseInsensitive)
                    || wantName.contains(dev.description(),
                                         Qt::CaseInsensitive)))
            chosen = dev;
    }
    if (chosen.isNull()) {
        stopCamera();
        m_previewError = devicePath.isEmpty()
            ? QStringLiteral("That camera is no longer available.")
            : QStringLiteral("QtMultimedia has no camera matching %1, "
                             "so live preview is unavailable. The "
                             "shutter still captures directly from "
                             "the device.").arg(devicePath);
        emit changed();
        return;
    }
    if (m_camera && m_camera->cameraDevice().id() == chosen.id()
            && m_camera->isActive())
        return; // already previewing this device
    stopCamera();
    m_previewError.clear();
    m_camera = new QCamera(chosen, this);
    connect(m_camera, &QCamera::activeChanged, this, [this](bool active) {
        m_previewActive = active;
        if (active) m_previewError.clear();
        emit changed();
    });
    connect(m_camera, &QCamera::errorOccurred, this,
            [this](QCamera::Error error, const QString& errorString) {
        if (error == QCamera::NoError) return;
        m_previewActive = false;
        m_previewError = errorString.isEmpty()
            ? QStringLiteral("The camera reported an error; live "
                             "preview is unavailable.")
            : errorString;
        emit changed();
    });
    if (m_session) {
        m_session->setCamera(m_camera);
        if (m_sink) m_session->setVideoOutput(m_sink.data());
    }
    applyCameraFormat();
    m_camera->start();
    emit changed();
}

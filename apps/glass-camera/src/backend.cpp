#include "backend.h"
#include "glasswallpaper.h"
#include "burst.h"
#include "poster.h"
#include "recentphotos.h"
#include "trim.h"
#include "videoeffect.h"
#include "effects.h"
#include "videorec.h"
#include "videoplay.h"
#include <QAudioDevice>
#include <QAudioInput>
#include <QCamera>
#include <QCameraDevice>
#include <QCameraFormat>
#include <QImageCapture>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QMediaFormat>
#include <QMediaPlayer>
#include <QMediaRecorder>
#include <QVideoFrame>
#include <QVideoSink>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QStandardPaths>
#include <QUrl>
#include <QFile>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QTimer>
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
// Trusted ffmpeg only (security batch44, mirrors Screenshot
// batch43): ffmpeg was findExecutable (PATH) resolved in
// trimAvailable() and beginExport(), so a ~/.local/bin shadow
// exiting 0 faked a trim/effect export -- and received the
// user's video path either way. Resolve only in trusted system
// directories, run with a fixed trusted PATH (ffmpeg's own
// children cannot be shadowed either) and loader/shell hooks
// stripped, session env kept. Absent from trusted dirs =
// honest unavailable, never a PATH fallback. A temp-dir fake
// is accepted ONLY under explicit GLASS_CAMERA_TEST_HARNESS=1
// (harnesses cannot write /usr/bin); a home shadow never is.
bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
QString trustedFfmpeg() {
    if (qEnvironmentVariable("GLASS_CAMERA_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(
            QStringLiteral("ffmpeg"));
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (exeIsHarnessFake(canon)) return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d)
            + QStringLiteral("/ffmpeg");
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
QProcessEnvironment scrubbedEnvironment() {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
}
// Handler opens (security batch66): openPictures/openPhoto used
// QDesktopServices openUrl, handing the folder/photo to the
// user's chosen handler with the full inherited env
// (LD_PRELOAD/BASH_ENV, shadow-first PATH). Trusted xdg-open
// (xdg-utils declared) resolves the same mimeapps handler and
// spawns it with scrubbedEnvironment(); absent/unstartable is
// the honest false, never an env-inheriting fallback.
bool openUrlTrustedHandler(const QUrl& url) {
    QString exe;
    if (qEnvironmentVariable("GLASS_CAMERA_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(
            QStringLiteral("xdg-open"));
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (exeIsHarnessFake(canon)) exe = canon;
        }
    }
    if (exe.isEmpty())
        for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                              "/usr/sbin", "/usr/bin", "/sbin",
                              "/bin"}) {
            const QString cand = QLatin1String(d)
                + QStringLiteral("/xdg-open");
            if (QFileInfo(cand).isExecutable()) { exe = cand; break; }
        }
    if (exe.isEmpty()) return false;
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({url.toString(QUrl::FullyEncoded)});
    proc.setProcessEnvironment(scrubbedEnvironment());
    return proc.startDetached();
}
// Security batch920: Settings Privacy > Camera master switch.
// Settings enforces OFF only against the flatpak permission
// ledger; native Camera never read the switch, so opening it
// started live preview and the shutter captured via
// QImageCapture / direct V4L2, bypassing the portal. Mirror
// Settings' privacyMasterOn() exactly: shared store first,
// legacy Settings-local copy second, default on.
bool cameraMasterOn() {
    const QString key = QStringLiteral(
        "customize/privacy-cap-allow-apps-to-request-app-camera");
    const QVariant v = GlassWallpaper::sharedGet(key, QVariant());
    if (v.isValid()) return v.toBool();
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    return s.value(QStringLiteral("glass-settings-team1/")
                       + key.mid(10),
                   true)
        .toBool();
}
QString cameraMasterOffNote() {
    return QStringLiteral(
        "Camera is off in Settings, so Camera can't use the "
        "camera. Turn it on in Settings, under Privacy, then "
        "try again.");
}
// Security batch776 consumer contract: name/driver/bus below are
// device-chosen strings (V4L2 cap.card/driver/bus_info, or the
// QtMultimedia description) and status/error carry file names --
// QML must render them Text.PlainText, never AutoText markup
// (a 32-byte card name fits <img src=http://127.0.0.1/x>).
QVariantMap probeDevice(const QString& path) {
    QVariantMap out{{QStringLiteral("path"), path},
                    {QStringLiteral("name"), path},
                    {QStringLiteral("driver"), QString()},
                    {QStringLiteral("bus"), QString()},
                    {QStringLiteral("formats"), QStringList()},
                    {QStringLiteral("captureFormat"), QString()},
                    {QStringLiteral("formatsAreResolutions"), false},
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
    // Dedupe and drop empty fourcc: some drivers repeat a format
    // per size class, and a blank label rendered as an empty pill
    // (Testing batch774 F4). captureFormat is the format the V4L2
    // capture path would actually use (MJPEG preferred, then YUYV,
    // mirroring V4l2Stream::open) and stays empty when this device
    // cannot capture -- capability truth, not a label match (F1).
    QStringList formats;
    for (quint32 i = 0; i < 32; i++) {
        v4l2_fmtdesc fmt{};
        fmt.index = i;
        fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd, VIDIOC_ENUM_FMT, &fmt) != 0) break;
        const QString f = fourcc(fmt.pixelformat);
        if (!f.isEmpty() && !formats.contains(f)) formats << f;
    }
    out[QStringLiteral("formats")] = formats;
    if (out.value(QStringLiteral("capture")).toBool()) {
        if (formats.contains(QStringLiteral("MJPG")))
            out[QStringLiteral("captureFormat")] =
                QStringLiteral("MJPG");
        else if (formats.contains(QStringLiteral("YUYV")))
            out[QStringLiteral("captureFormat")] =
                QStringLiteral("YUYV");
    }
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
                             const QString& picsDir,
                             const QString& suffix = QString(),
                             const QString& effect = QString()) {
    if (image.isNull())
        return {QString(), QStringLiteral("No usable frame arrived — "
                                          "nothing was saved.")};
    if (mirror) image = image.mirrored(true, false);
    const PhotoEffect::Kind kind = PhotoEffect::fromName(effect);
    image = PhotoEffect::apply(image, kind);
    QDir().mkpath(picsDir);
    bool png = format.compare(QStringLiteral("png"),
                              Qt::CaseInsensitive) == 0;
    QString stamp = QDateTime::currentDateTime()
                        .toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    QString dest = picsDir + QStringLiteral("/Glass Camera ") + stamp
                 + suffix
                 + (png ? QStringLiteral(".png") : QStringLiteral(".jpg"));
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = picsDir + QStringLiteral("/Glass Camera ") + stamp
             + suffix + QStringLiteral(" ") + QString::number(n)
             + (png ? QStringLiteral(".png") : QStringLiteral(".jpg"));
    if (!image.save(dest, png ? "PNG" : "JPEG", 92))
        return {QString(), QStringLiteral("Captured a frame but could "
                                          "not write %1.").arg(dest)};
    return {dest, QStringLiteral("Saved %1 (%2×%3%4).")
                      .arg(QFileInfo(dest).fileName())
                      .arg(image.width()).arg(image.height())
                      .arg(kind == PhotoEffect::Kind::None
                               ? QString()
                               : QStringLiteral(", ")
                                     + PhotoEffect::name(kind))};
}
// One V4L2 mmap stream, shared by the single-still capture and the
// burst capture (which saves consecutive frames from one stream
// instead of reopening the device per frame). MJPEG preferred,
// YUYV converted by hand; `error` carries the verbatim reason.
struct V4l2Stream {
    int fd = -1;
    quint32 chosen = 0;
    int width = 0, height = 0, bytesPerLine = 0;
    struct Buffer { void* start = nullptr; size_t length = 0; };
    QVector<Buffer> buffers;
    QString error;
    ~V4l2Stream() { close(); }
    void close() {
        if (fd < 0) return;
        v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        xioctl(fd, VIDIOC_STREAMOFF, &type); // ignored if never on
        for (Buffer& b : buffers)
            if (b.start && b.start != MAP_FAILED) ::munmap(b.start, b.length);
        buffers.clear();
        ::close(fd);
        fd = -1;
    }
    bool open(const QString& devicePath, int reqWidth, int reqHeight) {
        fd = ::open(devicePath.toLocal8Bit().constData(), O_RDWR | O_NONBLOCK);
        if (fd < 0) {
            error = QStringLiteral("Cannot open %1: %2").arg(
                devicePath, QString::fromLocal8Bit(std::strerror(errno)));
            return false;
        }
        for (quint32 want : {quint32(V4L2_PIX_FMT_MJPEG),
                             quint32(V4L2_PIX_FMT_YUYV)}) {
            for (quint32 i = 0; i < 32 && !chosen; i++) {
                v4l2_fmtdesc fmt{};
                fmt.index = i;
                fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
                if (xioctl(fd, VIDIOC_ENUM_FMT, &fmt) != 0) break;
                if (fmt.pixelformat == want) chosen = fmt.pixelformat;
            }
            if (chosen) break;
        }
        if (!chosen) {
            error = QStringLiteral("%1 offers neither MJPEG nor YUYV, so "
                                   "this build cannot capture from it.")
                        .arg(devicePath);
            return false;
        }
        v4l2_format fmt{};
        fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        fmt.fmt.pix.width = quint32(qBound(160, reqWidth, 7680));
        fmt.fmt.pix.height = quint32(qBound(120, reqHeight, 4320));
        fmt.fmt.pix.pixelformat = chosen;
        fmt.fmt.pix.field = V4L2_FIELD_NONE;
        if (xioctl(fd, VIDIOC_S_FMT, &fmt) != 0) {
            error = QStringLiteral("Setting %1 format failed: %2").arg(
                fourcc(chosen), QString::fromLocal8Bit(std::strerror(errno)));
            return false;
        }
        width = int(fmt.fmt.pix.width);
        height = int(fmt.fmt.pix.height);
        bytesPerLine = int(fmt.fmt.pix.bytesperline);
        v4l2_requestbuffers req{};
        req.count = 4;
        req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        req.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd, VIDIOC_REQBUFS, &req) != 0 || req.count == 0) {
            error = QStringLiteral("Buffer request failed: %1")
                        .arg(QString::fromLocal8Bit(std::strerror(errno)));
            return false;
        }
        buffers.resize(int(req.count));
        for (quint32 i = 0; i < req.count; i++) {
            v4l2_buffer buf{};
            buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buf.memory = V4L2_MEMORY_MMAP;
            buf.index = i;
            if (xioctl(fd, VIDIOC_QUERYBUF, &buf) != 0) {
                error = QStringLiteral("QUERYBUF failed: %1")
                            .arg(QString::fromLocal8Bit(std::strerror(errno)));
                return false;
            }
            buffers[int(i)].length = buf.length;
            buffers[int(i)].start = ::mmap(nullptr, buf.length,
                PROT_READ | PROT_WRITE, MAP_SHARED, fd, buf.m.offset);
            if (buffers[int(i)].start == MAP_FAILED) {
                error = QStringLiteral("mmap failed: %1")
                            .arg(QString::fromLocal8Bit(std::strerror(errno)));
                return false;
            }
            if (xioctl(fd, VIDIOC_QBUF, &buf) != 0) {
                error = QStringLiteral("QBUF failed: %1")
                            .arg(QString::fromLocal8Bit(std::strerror(errno)));
                return false;
            }
        }
        v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd, VIDIOC_STREAMON, &type) != 0) {
            error = QStringLiteral("STREAMON failed: %1")
                        .arg(QString::fromLocal8Bit(std::strerror(errno)));
            return false;
        }
        return true;
    }
    enum class Frame { Got, Timeout, Failed };
    // Wait for one frame (2s), decode it when asked. A frame that
    // fails to decode still counts as Got with a null image — the
    // caller decides whether to try the next one.
    Frame nextFrame(bool decode, QImage& out, int timeoutMs = 2000) {
        out = QImage();
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        if (::select(fd + 1, &fds, nullptr, nullptr, &tv) <= 0)
            return Frame::Timeout;
        v4l2_buffer buf{};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd, VIDIOC_DQBUF, &buf) != 0) return Frame::Failed;
        if (decode) {
            const uchar* data =
                static_cast<const uchar*>(buffers[int(buf.index)].start);
            out = chosen == V4L2_PIX_FMT_MJPEG
                ? QImage::fromData(data, int(buf.bytesused), "JPEG")
                : yuyvToImage(data, width, height, bytesPerLine,
                              int(buf.bytesused));
        }
        xioctl(fd, VIDIOC_QBUF, &buf);
        return Frame::Got;
    }
};
} // namespace

CameraBackend::CameraBackend(QObject* parent) : QObject(parent) {
    // QtMultimedia session: camera is attached on selectDevice(), the
    // QML VideoOutput sink via attachPreview(); stills land here.
    m_session = new QMediaCaptureSession(this);
    m_imageCapture = new QImageCapture(this);
    m_imageCapture->setQuality(QImageCapture::VeryHighQuality);
    m_session->setImageCapture(m_imageCapture);
    // Video: QMediaRecorder on the same session; the microphone
    // is attached per recording (default input may come and go).
    m_recorder = new QMediaRecorder(this);
    m_recordingQuality = VideoRec::snapQuality(
        QSettings().value(QStringLiteral("camera/videoQuality"),
                          QStringLiteral("very-high")).toString());
    m_recorder->setQuality(QMediaRecorder::VeryHighQuality);
    // Container choice, intersected with what this system can
    // actually encode: the panel only offers containers that
    // can really record. No encode list at all (no backend)
    // keeps MPEG-4, the old fixed behaviour, and a recording
    // attempt then reports the recorder's own error verbatim.
    {
        const QList<QMediaFormat::FileFormat> encodable =
            QMediaFormat().supportedFileFormats(
                QMediaFormat::Encode);
        auto offered = [&encodable](QMediaFormat::FileFormat f,
                                    const QString& name) {
            return encodable.isEmpty() || encodable.contains(f)
                ? name : QString();
        };
        for (const QString& name : {
                 offered(QMediaFormat::MPEG4,
                         QStringLiteral("mpeg4")),
                 offered(QMediaFormat::QuickTime,
                         QStringLiteral("quicktime")),
                 offered(QMediaFormat::Matroska,
                         QStringLiteral("matroska")),
                 offered(QMediaFormat::WebM,
                         QStringLiteral("webm"))})
            if (!name.isEmpty()) m_supportedFormats << name;
        if (m_supportedFormats.isEmpty())
            m_supportedFormats << QStringLiteral("mpeg4");
        m_recordingFormat = VideoRec::snapFormat(
            QSettings().value(QStringLiteral("camera/videoFormat"),
                              QStringLiteral("mpeg4")).toString());
        if (!m_supportedFormats.contains(m_recordingFormat))
            m_recordingFormat = m_supportedFormats.first();
    }
    // Viewer level/mute survive launches, like the recording
    // quality/container above; stored junk clamps (volume) or
    // reads as unmuted rather than silencing playback.
    m_viewerVolume = VideoPlay::clampVolume(
        QSettings().value(QStringLiteral("camera/viewerVolume"),
                          VideoPlay::kDefaultVolume).toDouble());
    m_viewerMuted = QSettings()
                        .value(QStringLiteral("camera/viewerMuted"),
                               false)
                        .toBool();
    QMediaFormat videoFormat;
    videoFormat.setFileFormat(QMediaFormat::MPEG4);
    m_recorder->setMediaFormat(videoFormat);
    m_session->setRecorder(m_recorder);
    connect(m_recorder, &QMediaRecorder::durationChanged, this,
            [this](qint64 ms) {
        m_recordingMs = ms;
        emit changed();
    });
    connect(m_recorder, &QMediaRecorder::recorderStateChanged, this,
            [this](QMediaRecorder::RecorderState state) {
        if (state == QMediaRecorder::RecordingState) {
            m_recording = true;
            m_recordingPaused = false;
            emit changed();
        } else if (state == QMediaRecorder::PausedState) {
            // Pause landed: same file, duration frozen by the
            // recorder. m_recording stays true, so the shutter
            // still stops and mode/device switches still refuse.
            m_recording = true;
            m_recordingPaused = true;
            m_status = QStringLiteral("Recording paused.");
            emit changed();
        } else if (state == QMediaRecorder::StoppedState
                   && m_recording) {
            finishRecording();
        }
    });
    connect(m_recorder, &QMediaRecorder::errorOccurred, this,
            [this](QMediaRecorder::Error, const QString& errorString) {
        m_recordingFailed = true;
        m_status = errorString.isEmpty()
            ? QStringLiteral("Video recording failed.")
            : QStringLiteral("Video recording failed: %1")
                  .arg(errorString);
        emit changed();
    });
    connect(m_imageCapture, &QImageCapture::imageCaptured, this,
            [this](int, const QImage& image) {
        SaveResult saved = saveCapturedImage(image, m_pendingMirror,
                                             m_pendingFormat,
                                             picturesDir(),
                                             m_pendingSuffix,
                                             m_pendingEffect);
        if (!saved.path.isEmpty()) m_lastCapture = saved.path;
        if (m_burstActive) {
            // One burst frame landed; chain the next or close out.
            // No refresh() per frame — the filmstrip updates once
            // when the burst ends.
            m_burstDone++;
            if (saved.path.isEmpty()) {
                m_burstFailures++;
            } else {
                m_burstPaths << saved.path;
                m_burstFailures = 0;
            }
            burstNextQtFrame();
            return;
        }
        m_capturing = false;
        m_status = saved.status;
        refresh(); // emits changed with the new recent + status
    });
    connect(m_imageCapture, &QImageCapture::errorOccurred, this,
            [this](int, QImageCapture::Error, const QString& errorString) {
        if (m_burstActive) {
            // A dropped frame does not kill the burst; three in a
            // row does (BurstPlan::next decides).
            m_burstDone++;
            m_burstFailures++;
            burstNextQtFrame();
            return;
        }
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
                // Qt-only devices report resolutions, not fourcc,
                // and capture through QtMultimedia -- there is no
                // MJPG/YUYV choice to mark (Testing batch774 F1).
                {QStringLiteral("captureFormat"), QString()},
                {QStringLiteral("formatsAreResolutions"), true},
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
        if (!d.contains(QStringLiteral("captureFormat")))
            d[QStringLiteral("captureFormat")] = QString();
        if (!d.contains(QStringLiteral("formatsAreResolutions")))
            d[QStringLiteral("formatsAreResolutions")] = false;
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
    // Bounded, regular-file-only scan (recentphotos.h): a
    // flooded Pictures must not freeze refresh() on the GUI
    // thread, and a symlink-to-FIFO must never be listed
    // (QImageReader/thumbnail/open would open the FIFO).
    const RecentPhotos::Scan recentScan =
        RecentPhotos::scan(picturesDir());
    m_photosNote = recentScan.truncated
        ? RecentPhotos::kScanNote : QString();
    QSet<QString> posterKeep;
    for (const QFileInfo& fi : recentScan.files) {
        // Videos list beside stills (kind says which) with a
        // real decoded poster frame when one is cached
        // (poster.h); until extraction lands -- or if it
        // fails -- "poster" is empty and the strip shows the
        // plain Video badge. No duration/resolution is
        // claimed for videos here.
        const bool video = VideoRec::isVideoFile(fi.fileName());
        QSize size;
        QString poster;
        if (!video) {
            QImageReader reader(fi.absoluteFilePath());
            size = reader.size();
        } else {
            const qint64 mtimeMs =
                fi.lastModified().toMSecsSinceEpoch();
            posterKeep.insert(Poster::cacheFileName(
                fi.absoluteFilePath(), fi.size(), mtimeMs));
            posterKeep.insert(Poster::failureFileName(
                fi.absoluteFilePath(), fi.size(), mtimeMs));
            poster = posterFor(fi.absoluteFilePath());
            if (poster.isEmpty())
                queuePoster(fi.absoluteFilePath(),
                            Poster::cacheKey(
                                fi.absoluteFilePath(),
                                fi.size(), mtimeMs));
        }
        m_photos << QVariantMap{
            {QStringLiteral("name"), RecentPhotos::cleanName(fi)},
            {QStringLiteral("path"), fi.absoluteFilePath()},
            {QStringLiteral("kind"),
             video ? QStringLiteral("video") : QStringLiteral("photo")},
            {QStringLiteral("poster"), poster},
            {QStringLiteral("width"), size.width()},
            {QStringLiteral("height"), size.height()},
            {QStringLiteral("sizeKb"), qint64(fi.size() / 1024)},
            {QStringLiteral("modified"),
             fi.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))}};
    }
    prunePosterCache(posterKeep);
    emit changed();
}
bool CameraBackend::openPictures() {
    return openUrlTrustedHandler(QUrl::fromLocalFile(picturesDir()));
}
bool CameraBackend::openPhoto(const QString& path) {
    return openUrlTrustedHandler(QUrl::fromLocalFile(path));
}
bool CameraBackend::moveToTrash(const QString& path) {
    // The cached poster/marker belong to these exact bytes;
    // capture their names before the file moves.
    const QFileInfo before(path);
    const QString posterKey = before.isFile()
        ? Poster::cacheKey(before.absoluteFilePath(),
                           before.size(),
                           before.lastModified()
                               .toMSecsSinceEpoch())
        : QString();
    QString trashed;
    if (!QFile::moveToTrash(path, &trashed)) {
        m_status = QStringLiteral("Could not move %1 to the trash — nothing was deleted.")
                       .arg(QFileInfo(path).fileName());
        emit changed(); return false;
    }
    if (!posterKey.isEmpty()) {
        QFile::remove(posterCacheDir() + QLatin1Char('/')
                      + posterKey + QStringLiteral(".jpg"));
        QFile::remove(posterCacheDir() + QLatin1Char('/')
                      + posterKey + QStringLiteral(".fail"));
        m_posterQueue.removeAll(path);
        if (path != m_posterCurrentPath)
            m_posterKeys.remove(posterKey);
    }
    m_status = QStringLiteral("Moved %1 to the trash.").arg(QFileInfo(path).fileName());
    if (m_lastCapture == path) m_lastCapture.clear();
    if (m_lastVideo == path) m_lastVideo.clear();
    refresh();
    return true;
}
void CameraBackend::captureStill(const QString& devicePath, int width,
                                 int height, bool mirror,
                                 const QString& format,
                                 const QString& effect) {
    if (m_recording) {
        m_status = QStringLiteral("Stop the video recording before "
                                  "taking a photo.");
        emit changed(); return;
    }
    if (m_capturing) {
        m_status = QStringLiteral("A capture is already running.");
        emit changed(); return;
    }
    if (!cameraMasterOn()) {
        // Master OFF: no QImageCapture, no V4L2 stream, no file.
        m_status = cameraMasterOffNote();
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
        m_pendingEffect = effect;
        m_pendingSuffix.clear();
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
    std::thread([self, devicePath, width, height, mirror, format, pics,
                 effect] {
        CaptureResult r = doCapture(devicePath, width, height, mirror,
                                    format, pics, effect);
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
void CameraBackend::beginBurstState(int count, int intervalMs) {
    m_burstActive = true;
    m_burstDone = 0;
    m_burstTotal = BurstPlan::clampCount(count);
    m_burstFailures = 0;
    m_burstPaths.clear();
    m_burstCancel = std::make_shared<std::atomic<bool>>(false);
    m_burstReadyRetries = 0;
    m_burstIntervalMs = BurstPlan::snapIntervalMs(intervalMs);
    m_burstWaiting = false;
    ++m_burstGeneration;
    m_burstFrameClock.invalidate();
    m_capturing = true;
    m_status = BurstPlan::progressText(0, m_burstTotal);
}
void CameraBackend::finishBurst(int ended) {
    m_burstActive = false;
    m_capturing = false;
    m_pendingSuffix.clear();
    m_status = BurstPlan::summaryText(
        int(m_burstPaths.size()), m_burstTotal,
        static_cast<BurstPlan::Next>(ended));
    refresh(); // filmstrip + status land together, once
}
void CameraBackend::burstNextQtFrame() {
    const BurstPlan::Next ended = BurstPlan::next(
        m_burstDone, m_burstTotal,
        m_burstCancel && m_burstCancel->load(), m_burstFailures);
    if (ended != BurstPlan::Next::Continue) {
        finishBurst(int(ended));
        return;
    }
    // Spacing gate: hold the next frame until the interval since
    // the previous frame started has elapsed. No frame is in flight
    // during the wait, so cancelBurst() can close out at once; the
    // generation guard drops this timer if a new burst has begun.
    if (m_burstIntervalMs > 0 && m_burstFrameClock.isValid()) {
        const int wait = BurstPlan::waitMs(
            m_burstIntervalMs, m_burstFrameClock.elapsed());
        if (wait > 0) {
            m_burstWaiting = true;
            m_status = BurstPlan::waitingText(
                m_burstDone, m_burstTotal, m_burstIntervalMs);
            emit changed();
            const quint64 generation = m_burstGeneration;
            QTimer::singleShot(wait, this, [this, generation] {
                if (generation != m_burstGeneration) return;
                m_burstWaiting = false;
                if (m_burstActive) burstNextQtFrame();
            });
            return;
        }
    }
    m_status = BurstPlan::progressText(m_burstDone, m_burstTotal);
    emit changed();
    if (!m_imageCapture || !m_previewActive) {
        // Camera went away mid-burst (unplug/error): close out with
        // what saved instead of waiting forever.
        finishBurst(int(BurstPlan::Next::TooManyFailures));
        return;
    }
    if (!m_imageCapture->isReadyForCapture()) {
        // The previous shot is still flushing; poll briefly rather
        // than dropping the frame, then give up honestly.
        if (++m_burstReadyRetries > 40) { // ~2s
            finishBurst(int(BurstPlan::Next::TooManyFailures));
            return;
        }
        const quint64 generation = m_burstGeneration;
        QTimer::singleShot(50, this, [this, generation] {
            if (generation == m_burstGeneration && m_burstActive)
                burstNextQtFrame();
        });
        return;
    }
    m_burstReadyRetries = 0;
    m_pendingSuffix = BurstPlan::frameSuffix(m_burstDone + 1, m_burstTotal);
    m_burstFrameClock.restart();
    m_imageCapture->capture(); // lands in imageCaptured/errorOccurred
}
void CameraBackend::cancelBurst() {
    if (!m_burstActive) return;
    if (m_burstCancel) m_burstCancel->store(true);
    if (m_burstWaiting) {
        // Spacing wait with no frame in flight: close out now
        // instead of after the interval; the pending timer drops
        // itself via the generation guard.
        m_burstWaiting = false;
        finishBurst(int(BurstPlan::Next::Cancelled));
        return;
    }
    m_status = QStringLiteral("Cancelling burst…");
    emit changed();
    // Qt route: the frame in flight lands, then burstNextQtFrame
    // closes out as Cancelled. V4L2 route: the worker polls the
    // flag between frames. Either way saved frames stay saved.
}
void CameraBackend::captureBurst(const QString& devicePath, int count,
                                 int width, int height, bool mirror,
                                 const QString& format,
                                 const QString& effect, int intervalMs) {
    if (m_recording) {
        m_status = QStringLiteral("Stop the video recording before "
                                  "taking photos.");
        emit changed(); return;
    }
    if (m_capturing) {
        m_status = QStringLiteral("A capture is already running.");
        emit changed(); return;
    }
    if (!cameraMasterOn()) {
        m_status = cameraMasterOffNote();
        emit changed(); return;
    }
    if (!BurstPlan::isBurst(count)) { // 1 frame is just a still
        captureStill(devicePath, width, height, mirror, format, effect);
        return;
    }
    // Live Qt camera: chained QImageCapture shots.
    if (m_camera && m_previewActive && m_imageCapture) {
        if (!m_imageCapture->isReadyForCapture()) {
            m_status = QStringLiteral("The camera is not ready to "
                                      "capture yet — try again in a "
                                      "moment.");
            emit changed(); return;
        }
        beginBurstState(count, intervalMs);
        m_pendingMirror = mirror;
        m_pendingFormat = format;
        m_pendingEffect = effect;
        m_pendingSuffix = BurstPlan::frameSuffix(1, m_burstTotal);
        emit changed();
        m_burstFrameClock.restart();
        m_imageCapture->capture();
        return;
    }
    if (devicePath.isEmpty()) {
        m_status = m_previewError.isEmpty()
            ? QStringLiteral("No live camera to capture from.")
            : m_previewError;
        emit changed(); return;
    }
    // V4L2 fallback: one stream on a worker thread, progress queued
    // back per frame, cancel polled between frames.
    beginBurstState(count, intervalMs);
    emit changed();
    QPointer<CameraBackend> self(this);
    const QString pics = picturesDir();
    const int total = m_burstTotal;
    const int interval = m_burstIntervalMs;
    auto cancel = m_burstCancel;
    std::thread([self, devicePath, width, height, mirror, format, pics,
                 total, cancel, effect, interval] {
        BurstResult r = doCaptureBurst(
            devicePath, width, height, mirror, format, pics, total,
            effect, interval, cancel,
            [self](const QString& savedPath, int attempted) {
                if (!self) return;
                QMetaObject::invokeMethod(self, [self, savedPath, attempted] {
                    if (!self || !self->m_burstActive) return;
                    self->m_burstDone = attempted;
                    if (!savedPath.isEmpty()) {
                        self->m_burstPaths << savedPath;
                        self->m_lastCapture = savedPath;
                    }
                    self->m_status = BurstPlan::progressText(
                        attempted, self->m_burstTotal);
                    emit self->changed();
                }, Qt::QueuedConnection);
            });
        if (!self) return;
        QMetaObject::invokeMethod(self, [self, r] {
            if (!self) return;
            self->m_burstActive = false;
            self->m_capturing = false;
            self->m_burstPaths = r.paths;
            self->m_burstDone = qMax(self->m_burstDone,
                                     int(r.paths.size()));
            if (!r.paths.isEmpty()) self->m_lastCapture = r.paths.last();
            self->m_status = r.status;
            self->refresh();
        }, Qt::QueuedConnection);
    }).detach();
}
CameraBackend::CaptureResult CameraBackend::doCapture(
        const QString& devicePath, int reqWidth, int reqHeight,
        bool mirror, const QString& format, const QString& picsDir,
        const QString& effect) {
    V4l2Stream stream;
    if (!stream.open(devicePath, reqWidth, reqHeight))
        return {QString(), stream.error};
    QImage image;
    // Skip the first frames: auto-exposure is still settling.
    for (int frame = 0; frame < 8 && image.isNull(); frame++) {
        if (stream.nextFrame(frame >= 3, image) != V4l2Stream::Frame::Got)
            break;
    }
    stream.close();
    if (image.isNull())
        return {QString(), QStringLiteral("No usable frame arrived from %1 "
                                          "within the wait — nothing was "
                                          "saved.").arg(devicePath)};
    SaveResult saved = saveCapturedImage(image, mirror, format, picsDir,
                                         QString(), effect);
    return {saved.path, saved.status};
}
CameraBackend::BurstResult CameraBackend::doCaptureBurst(
        const QString& devicePath, int reqWidth, int reqHeight,
        bool mirror, const QString& format, const QString& picsDir,
        int count, const QString& effect, int intervalMs,
        const std::shared_ptr<std::atomic<bool>>& cancel,
        const std::function<void(const QString&, int)>& onFrame) {
    const int total = BurstPlan::clampCount(count);
    V4l2Stream stream;
    if (!stream.open(devicePath, reqWidth, reqHeight))
        return {{}, stream.error};
    QStringList paths;
    int attempted = 0, consecutiveFailures = 0;
    // Warm-up frames first (auto-exposure settling), then save
    // consecutive frames from the same stream until the count is
    // met, the user cancels, or frames stop arriving.
    for (int warm = 0; warm < 3; warm++) {
        QImage skip;
        if (stream.nextFrame(false, skip) != V4l2Stream::Frame::Got) break;
    }
    const int interval = BurstPlan::snapIntervalMs(intervalMs);
    BurstPlan::Next ended = BurstPlan::Next::Continue;
    while (ended == BurstPlan::Next::Continue) {
        if (cancel && cancel->load()) {
            ended = BurstPlan::Next::Cancelled;
            break;
        }
        QElapsedTimer frameClock;
        frameClock.start();
        QImage image;
        const auto frame = stream.nextFrame(true, image);
        attempted++;
        if (frame == V4l2Stream::Frame::Got && !image.isNull()) {
            SaveResult saved = saveCapturedImage(
                image, mirror, format, picsDir,
                BurstPlan::frameSuffix(attempted, total), effect);
            if (!saved.path.isEmpty()) {
                paths << saved.path;
                consecutiveFailures = 0;
            } else {
                consecutiveFailures++;
            }
            if (onFrame) onFrame(saved.path, attempted);
        } else {
            consecutiveFailures++;
            if (onFrame) onFrame(QString(), attempted);
            // A timeout means the device stopped delivering; further
            // long interval waits would only stall the burst.
            if (frame == V4l2Stream::Frame::Timeout
                    && consecutiveFailures
                           < BurstPlan::kMaxConsecutiveFailures)
                consecutiveFailures = BurstPlan::kMaxConsecutiveFailures;
        }
        ended = BurstPlan::next(attempted, total,
                                cancel && cancel->load(),
                                consecutiveFailures);
        // Spacing: drain (discard) frames until the interval since
        // this frame started has elapsed, so the next saved frame
        // is fresh rather than a stale buffered one. Cancel is
        // polled between short slices.
        while (ended == BurstPlan::Next::Continue && interval > 0) {
            const int wait = BurstPlan::waitMs(
                interval, frameClock.elapsed());
            if (wait <= 0) break;
            if (cancel && cancel->load()) {
                ended = BurstPlan::Next::Cancelled;
                break;
            }
            QImage skip;
            stream.nextFrame(false, skip, qMin(wait, 100));
        }
    }
    stream.close();
    return {paths, BurstPlan::summaryText(int(paths.size()), total, ended)};
}


// ---- QtMultimedia preview + capture ---------------------------------
// QCamera -> QMediaCaptureSession -> QML VideoOutput sink (preview)
// and QImageCapture (shutter). Selection is by the deviceDetails entry
// the user picked; matching to a QCameraDevice happened in refresh()
// (qtId) with id/description fallbacks here.

QString CameraBackend::recordingDurationText() const {
    return VideoRec::durationText(m_recordingMs);
}
void CameraBackend::startRecording() {
    if (!cameraMasterOn()) {
        // Master OFF: no microphone attach, no file, no record.
        m_status = cameraMasterOffNote();
        emit changed(); return;
    }
    if (m_recording) {
        m_status = QStringLiteral("Already recording — press the "
                                  "shutter to stop.");
        emit changed(); return;
    }
    if (m_capturing || m_burstActive) {
        m_status = QStringLiteral("Wait for the photo capture to "
                                  "finish before recording video.");
        emit changed(); return;
    }
    if (!m_camera || !m_previewActive || !m_recorder) {
        // The V4L2 fallback streams stills only; never pretend
        // it can record. The preview error, when there is one,
        // is the more useful reason.
        m_status = m_previewError.isEmpty()
            ? QStringLiteral("Video recording needs the live camera "
                             "preview, which is not running.")
            : QStringLiteral("Video recording needs the live camera "
                             "preview: %1").arg(m_previewError);
        emit changed(); return;
    }
    // Microphone: default input when one exists, honestly
    // video-only when none does (stated in the saved summary).
    const QAudioDevice mic = QMediaDevices::defaultAudioInput();
    m_recordingWithAudio = !mic.isNull();
    if (m_recordingWithAudio) {
        if (!m_audioInput) m_audioInput = new QAudioInput(this);
        m_audioInput->setDevice(mic);
        m_session->setAudioInput(m_audioInput);
    } else if (m_session) {
        m_session->setAudioInput(nullptr);
    }
    const QString pics = picturesDir();
    QDir().mkpath(pics);
    const QString stamp = QDateTime::currentDateTime()
                              .toString(QStringLiteral(
                                  "yyyy-MM-dd HH.mm.ss"));
    QString dest;
    for (int n = 1;; n++) {
        dest = pics + QLatin1Char('/')
            + VideoRec::fileName(stamp, n, m_recordingFormat);
        if (!QFileInfo::exists(dest)) break;
    }
    m_recordingPath = dest;
    m_recordingMs = 0;
    m_recordingPaused = false;
    m_recordingFailed = false;
    // Apply the chosen quality now (a mid-recording change is
    // stored for the next recording, never applied under a
    // running file) and remember what this recording runs at.
    m_activeQuality = m_recordingQuality;
    m_activeFormat = m_recordingFormat;
    {
        QMediaFormat mediaFormat;
        mediaFormat.setFileFormat(
            m_activeFormat == QStringLiteral("quicktime")
                ? QMediaFormat::QuickTime
            : m_activeFormat == QStringLiteral("matroska")
                ? QMediaFormat::Matroska
            : m_activeFormat == QStringLiteral("webm")
                ? QMediaFormat::WebM
                : QMediaFormat::MPEG4);
        m_recorder->setMediaFormat(mediaFormat);
    }
    m_recorder->setQuality(
        m_activeQuality == QStringLiteral("low")
            ? QMediaRecorder::LowQuality
        : m_activeQuality == QStringLiteral("normal")
            ? QMediaRecorder::NormalQuality
        : m_activeQuality == QStringLiteral("high")
            ? QMediaRecorder::HighQuality
            : QMediaRecorder::VeryHighQuality);
    m_recorder->setOutputLocation(QUrl::fromLocalFile(dest));
    m_status = m_recordingWithAudio
        ? QStringLiteral("Recording video…")
        : QStringLiteral("Recording video (no microphone — "
                         "video only)…");
    emit changed();
    m_recorder->record(); // state/error land in the ctor connects
}
void CameraBackend::stopRecording() {
    if (!m_recording || !m_recorder) return; // idle stop: no-op
    if (m_recorder->recorderState()
            == QMediaRecorder::StoppedState) {
        finishRecording(); // already stopped; report what landed
        return;
    }
    m_status = QStringLiteral("Finishing recording…");
    emit changed();
    m_recorder->stop(); // finishRecording on StoppedState
}
void CameraBackend::toggleRecording() {
    if (m_recording) stopRecording();
    else startRecording();
}
void CameraBackend::pauseRecording() {
    if (!m_recording || m_recordingPaused || !m_recorder) return;
    m_recorder->pause(); // PausedState lands in the ctor connect
    if (m_recorder->recorderState()
            != QMediaRecorder::PausedState) {
        // Qt: on a platform without pause support the state is
        // unchanged. Say so; recordingPaused stays honestly
        // false and the recording keeps running.
        m_status = QStringLiteral(
            "Pausing isn't supported for this camera — "
            "recording continues.");
        emit changed();
    }
}
void CameraBackend::resumeRecording() {
    if (!m_recording || !m_recordingPaused || !m_recorder) return;
    m_status = m_recordingWithAudio
        ? QStringLiteral("Recording video…")
        : QStringLiteral("Recording video (no microphone — "
                         "video only)…");
    emit changed();
    m_recorder->record(); // resumes the same file from PausedState
}
void CameraBackend::togglePauseRecording() {
    if (m_recordingPaused) resumeRecording();
    else pauseRecording();
}
void CameraBackend::setRecordingQuality(const QString& quality) {
    const QString snapped = VideoRec::snapQuality(quality);
    if (snapped == m_recordingQuality) return;
    m_recordingQuality = snapped;
    QSettings().setValue(QStringLiteral("camera/videoQuality"),
                         snapped);
    if (m_recording)
        m_status = QStringLiteral(
            "%1 quality applies to the next recording.")
            .arg(VideoRec::qualityLabel(snapped));
    emit changed();
}
void CameraBackend::setRecordingFormat(const QString& format) {
    const QString snapped = VideoRec::snapFormat(format);
    if (!m_supportedFormats.contains(snapped)) {
        m_status = QStringLiteral(
            "%1 recording is not supported on this system.")
            .arg(VideoRec::formatLabel(snapped));
        emit changed();
        return;
    }
    if (snapped == m_recordingFormat) return;
    m_recordingFormat = snapped;
    QSettings().setValue(QStringLiteral("camera/videoFormat"),
                         snapped);
    if (m_recording)
        m_status = QStringLiteral(
            "%1 applies to the next recording.")
            .arg(VideoRec::formatLabel(snapped));
    emit changed();
}
QString CameraBackend::recordingFormatLabel(
        const QString& format) const {
    return VideoRec::formatLabel(format);
}
QString CameraBackend::formatPlaybackTime(qint64 ms) const {
    return VideoRec::durationText(ms);
}
qint64 CameraBackend::clampPlaybackSeek(qint64 positionMs,
                                        qint64 durationMs) const {
    return VideoPlay::clampSeek(positionMs, durationMs);
}
qint64 CameraBackend::skipPlaybackTarget(qint64 positionMs,
                                         qint64 deltaMs,
                                         qint64 durationMs) const {
    return VideoPlay::skipTarget(positionMs, deltaMs, durationMs);
}
bool CameraBackend::playbackEnded(qint64 positionMs,
                                  qint64 durationMs) const {
    return VideoPlay::isEnded(positionMs, durationMs);
}
double CameraBackend::nextPlaybackRate(double rate) const {
    return VideoPlay::nextRate(rate);
}
void CameraBackend::setViewerVolume(double volume) {
    const double clamped = VideoPlay::clampVolume(volume);
    const bool unmute = clamped > 0.0 && m_viewerMuted;
    if (clamped == m_viewerVolume && !unmute) return;
    m_viewerVolume = clamped;
    QSettings().setValue(QStringLiteral("camera/viewerVolume"),
                         clamped);
    if (unmute) {
        m_viewerMuted = false;
        QSettings().setValue(QStringLiteral("camera/viewerMuted"),
                             false);
    }
    emit changed();
}
void CameraBackend::setViewerMuted(bool muted) {
    if (muted == m_viewerMuted) return;
    m_viewerMuted = muted;
    QSettings().setValue(QStringLiteral("camera/viewerMuted"),
                         muted);
    emit changed();
}
QString CameraBackend::fileUrl(const QString& path) const {
    return QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
}
bool CameraBackend::trimAvailable() const {
    return !trustedFfmpeg().isEmpty();
}
QVariantList CameraBackend::trimWithStart(qint64 startMs,
                                          qint64 endMs,
                                          qint64 pointMs,
                                          qint64 durationMs) const {
    const Trim::Range r =
        Trim::withStart({startMs, endMs}, pointMs, durationMs);
    return {r.startMs, r.endMs};
}
QVariantList CameraBackend::trimWithEnd(qint64 startMs,
                                        qint64 endMs,
                                        qint64 pointMs,
                                        qint64 durationMs) const {
    const Trim::Range r =
        Trim::withEnd({startMs, endMs}, pointMs, durationMs);
    return {r.startMs, r.endMs};
}
QString CameraBackend::trimModeLabel(const QString& mode) const {
    return Trim::modeLabel(mode);
}
void CameraBackend::trimVideo(const QString& path, qint64 startMs,
                              qint64 endMs, qint64 durationMs,
                              const QString& mode) {
    const QString bad = Trim::validate(startMs, endMs, durationMs);
    if (!bad.isEmpty()) {
        m_status = bad;
        emit changed();
        return;
    }
    m_trimMode = Trim::snapMode(mode);
    m_trimStartMs = startMs;
    m_trimEndMs = endMs;
    const QFileInfo fi(path);
    beginExport(
        QStringLiteral("trim"), path, endMs - startMs,
        [&fi](int n) {
            return Trim::outputName(fi.fileName(), n);
        },
        [this, &fi, startMs, endMs](const QString& partial) {
            return Trim::ffmpegArgs(fi.absoluteFilePath(), partial,
                                    startMs, endMs, m_trimMode);
        });
}
void CameraBackend::exportVideoEffect(const QString& path,
                                      const QString& effect,
                                      qint64 durationMs) {
    const QString bad = VideoEffect::validate(effect);
    if (!bad.isEmpty()) {
        m_status = bad;
        emit changed();
        return;
    }
    m_exportEffect = effect.trimmed().toLower();
    const QFileInfo fi(path);
    beginExport(
        QStringLiteral("effect"), path, durationMs,
        [this, &fi](int n) {
            return VideoEffect::outputName(fi.fileName(),
                                           m_exportEffect, n);
        },
        [this, &fi](const QString& partial) {
            return VideoEffect::ffmpegArgs(fi.absoluteFilePath(),
                                           partial,
                                           m_exportEffect);
        });
}
void CameraBackend::beginExport(
    const QString& kind, const QString& path,
    qint64 progressTotalMs,
    const std::function<QString(int)>& outputName,
    const std::function<QStringList(const QString&)>& ffmpegArgs) {
    const bool isTrim = kind == QStringLiteral("trim");
    auto refuse = [this](const QString& why) {
        m_status = why;
        emit changed();
    };
    if (m_trimActive) {
        refuse(QStringLiteral("An export is already running — "
                              "wait for it or cancel it first."));
        return;
    }
    const QFileInfo fi(path);
    if (!fi.isFile() || !VideoRec::isVideoFile(fi.fileName())) {
        refuse(isTrim
            ? QStringLiteral("That file is not a video that can "
                             "be trimmed here.")
            : QStringLiteral("That file is not a video that can "
                             "be exported here."));
        return;
    }
    if (m_recording && !m_recordingPath.isEmpty()
            && fi.absoluteFilePath()
                   == QFileInfo(m_recordingPath).absoluteFilePath()) {
        refuse(isTrim
            ? QStringLiteral("That video is still recording — "
                             "stop the recording before trimming "
                             "it.")
            : QStringLiteral("That video is still recording — "
                             "stop the recording before exporting "
                             "it."));
        return;
    }
    const QString ffmpeg = trustedFfmpeg();
    if (ffmpeg.isEmpty()) {
        refuse(isTrim
            ? QStringLiteral("Trimming needs ffmpeg, which is "
                             "not installed on this system — "
                             "nothing was exported.")
            : QStringLiteral("Exporting an effect needs ffmpeg, "
                             "which is not installed on this "
                             "system — nothing was exported."));
        return;
    }
    // First free export name beside the original; an existing
    // file is never overwritten.
    QString finalPath;
    for (int n = 1; n < 1000; ++n) {
        const QString candidate = fi.absolutePath()
            + QLatin1Char('/') + outputName(n);
        if (!QFileInfo::exists(candidate)) {
            finalPath = candidate;
            break;
        }
    }
    if (finalPath.isEmpty()) {
        refuse(QStringLiteral("Could not find a free name for "
                              "the exported video beside %1.")
                   .arg(fi.fileName()));
        return;
    }
    m_exportKind = kind;
    m_exportTotalMs = progressTotalMs;
    m_trimFinalPath = finalPath;
    m_trimPartialPath = fi.absolutePath() + QLatin1Char('/')
        + (isTrim
               ? Trim::partialName(QFileInfo(finalPath).fileName())
               : VideoEffect::partialName(
                     QFileInfo(finalPath).fileName()));
    // A stale partial from a crashed export is ours by name;
    // removing it lets ffmpeg's -n guard mean "never overwrite"
    // for everything else.
    QFile::remove(m_trimPartialPath);
    m_trimCancelled = false;
    m_trimProgress = 0.0;
    m_trimStderr.clear();
    if (!m_trimProcess) {
        m_trimProcess = new QProcess(this);
        connect(m_trimProcess, &QProcess::readyReadStandardOutput,
                this, [this] {
            const QString text = QString::fromUtf8(
                m_trimProcess->readAllStandardOutput());
            for (const QString& line
                 : text.split(QLatin1Char('\n'))) {
                const double f = Trim::progressFraction(
                    line, m_exportTotalMs);
                if (f >= 0.0 && f != m_trimProgress) {
                    m_trimProgress = f;
                    emit changed();
                }
            }
        });
        connect(m_trimProcess, &QProcess::readyReadStandardError,
                this, [this] {
            m_trimStderr += QString::fromUtf8(
                m_trimProcess->readAllStandardError());
            if (m_trimStderr.size() > 8192)
                m_trimStderr = m_trimStderr.right(8192);
        });
        connect(m_trimProcess, &QProcess::finished, this,
                [this](int code, QProcess::ExitStatus status) {
            finishExport(code,
                         status == QProcess::CrashExit);
        });
        connect(m_trimProcess, &QProcess::errorOccurred, this,
                [this](QProcess::ProcessError error) {
            // FailedToStart never emits finished(); the rest
            // are reported through it.
            if (error == QProcess::FailedToStart && m_trimActive)
                finishExport(-1, false);
        });
    }
    m_trimActive = true;
    m_status = QStringLiteral("Exporting %1…")
                   .arg(QFileInfo(finalPath).fileName());
    emit changed();
    m_trimProcess->setProcessEnvironment(scrubbedEnvironment());
    m_trimProcess->start(ffmpeg, ffmpegArgs(m_trimPartialPath));
}
void CameraBackend::cancelTrim() {
    if (!m_trimActive || !m_trimProcess) return;
    m_trimCancelled = true;
    m_trimProcess->kill(); // finishExport removes the partial
}
void CameraBackend::finishExport(int exitCode, bool crashed) {
    if (!m_trimActive) return;
    m_trimActive = false;
    const bool isTrim = m_exportKind == QStringLiteral("trim");
    const QString what = isTrim ? QStringLiteral("Trim export")
                                : QStringLiteral("Effect export");
    // Drain whatever stderr arrived with the exit.
    if (m_trimProcess)
        m_trimStderr += QString::fromUtf8(
            m_trimProcess->readAllStandardError());
    const QFileInfo partial(m_trimPartialPath);
    if (m_trimCancelled) {
        QFile::remove(m_trimPartialPath);
        m_status = QStringLiteral(
            "%1 cancelled — the original video is "
            "unchanged and no export was kept.").arg(what);
    } else if (!crashed && exitCode == 0 && partial.isFile()
               && partial.size() > 0) {
        if (QFile::rename(m_trimPartialPath, m_trimFinalPath)) {
            m_trimProgress = 1.0;
            m_lastVideo = m_trimFinalPath;
            m_status = isTrim
                ? Trim::summaryText(
                      QFileInfo(m_trimFinalPath).fileName(),
                      m_trimStartMs, m_trimEndMs, m_trimMode)
                : VideoEffect::summaryText(
                      QFileInfo(m_trimFinalPath).fileName(),
                      m_exportEffect);
        } else {
            QFile::remove(m_trimPartialPath);
            m_status = QStringLiteral(
                "The %1 finished but could not be saved as "
                "%2 — nothing was kept.")
                .arg(isTrim ? QStringLiteral("trim")
                            : QStringLiteral("effect export"),
                     QFileInfo(m_trimFinalPath).fileName());
        }
    } else {
        QFile::remove(m_trimPartialPath);
        const QString tail = Trim::errorTail(m_trimStderr);
        m_status = tail.isEmpty()
            ? QStringLiteral("%1 failed (ffmpeg exit "
                             "%2) — the original video is "
                             "unchanged.").arg(what).arg(exitCode)
            : QStringLiteral("%1 failed: %2 — the "
                             "original video is unchanged.")
                  .arg(what, tail);
    }
    m_trimPartialPath.clear();
    m_trimFinalPath.clear();
    m_exportKind.clear();
    refresh(); // filmstrip + status land together
}
void CameraBackend::finishRecording() {
    m_recording = false;
    m_recordingPaused = false;
    // The recorder may have chosen a sibling name/extension;
    // actualLocation is the file that really landed.
    QString landed = m_recorder
        ? m_recorder->actualLocation().toLocalFile() : QString();
    if (landed.isEmpty()) landed = m_recordingPath;
    const QFileInfo fi(landed);
    if (!m_recordingFailed && fi.exists() && fi.size() > 0) {
        m_lastVideo = landed;
        m_status = VideoRec::summaryText(
            fi.fileName(), m_recordingMs, m_recordingWithAudio,
            m_activeQuality, m_activeFormat);
    } else if (!m_recordingFailed) {
        m_status = QStringLiteral(
            "Recording stopped, but no video file was written.");
    }
    // On failure the error text from errorOccurred stays.
    m_recordingPath.clear();
    refresh(); // recent strip + status land together
}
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
    // A recording in flight finalises first; the camera going
    // away under it would corrupt the file.
    if (m_recording && m_recorder
        && m_recorder->recorderState()
               != QMediaRecorder::StoppedState)
        m_recorder->stop();
    if (!m_camera) { m_previewActive = false; return; }
    m_camera->stop();
    if (m_session) m_session->setCamera(nullptr);
    m_camera->deleteLater();
    m_camera = nullptr;
    m_previewActive = false;
}
void CameraBackend::selectDevice(const QString& devicePath,
                                 const QString& qtId) {
    if (m_recording) {
        // Switching cameras mid-recording would kill the file;
        // the user stops the recording first, then switches.
        m_status = QStringLiteral("Stop the video recording before "
                                  "switching cameras.");
        emit changed();
        return;
    }
    if (!cameraMasterOn() && !(devicePath.isEmpty() && qtId.isEmpty())) {
        // Master OFF: stop any preview, never start QCamera.
        stopCamera();
        m_previewError = cameraMasterOffNote();
        m_status = cameraMasterOffNote();
        emit changed();
        return;
    }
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

// ---- filmstrip poster frames (poster.h) ------------------------
// One silent decode at a time: a QMediaPlayer with a video
// sink and deliberately no audio output, so extraction can
// never be heard by a live recording's microphone (it also
// waits out a recording entirely). The frame lands in the app
// cache keyed by path+size+mtime; failures leave a marker so
// a corrupt file is not re-decoded on every refresh.
QString CameraBackend::posterCacheDir() const {
    return QStandardPaths::writableLocation(
               QStandardPaths::CacheLocation)
        + QStringLiteral("/posters");
}
QString CameraBackend::posterFor(const QString& path) const {
    const QFileInfo fi(path);
    if (!fi.isFile() || !VideoRec::isVideoFile(fi.fileName()))
        return {};
    const QString poster = posterCacheDir() + QLatin1Char('/')
        + Poster::cacheFileName(
              fi.absoluteFilePath(), fi.size(),
              fi.lastModified().toMSecsSinceEpoch());
    const QFileInfo posterInfo(poster);
    return posterInfo.isFile() && posterInfo.size() > 0
        ? poster : QString();
}
void CameraBackend::queuePoster(const QString& path,
                                const QString& key) {
    if (m_posterKeys.contains(key)) return;
    // A fresh failure marker suppresses the retry (poster.h);
    // an aged-out one allows exactly one more attempt.
    const QString marker = posterCacheDir() + QLatin1Char('/')
        + Poster::failureFileName(
              path, QFileInfo(path).size(),
              QFileInfo(path).lastModified()
                  .toMSecsSinceEpoch());
    const QFileInfo markerInfo(marker);
    if (markerInfo.isFile()
            && !Poster::failureRetryDue(
                   markerInfo.lastModified()
                       .toMSecsSinceEpoch(),
                   QDateTime::currentMSecsSinceEpoch()))
        return;
    if (m_posterQueue.size() >= 24) return; // strip-sized cap
    m_posterKeys.insert(key);
    m_posterQueue.append(path);
    QTimer::singleShot(0, this, [this] { startNextPoster(); });
}
void CameraBackend::prunePosterCache(
        const QSet<QString>& keepNames) {
    QDir cache(posterCacheDir());
    if (!cache.exists()) return;
    for (const QFileInfo& fi :
         cache.entryInfoList(QDir::Files)) {
        const QString name = fi.fileName();
        if (!Poster::isCacheFileName(name)) continue;
        if (keepNames.contains(name)) continue;
        if (!m_posterCurrentKey.isEmpty()
                && name.startsWith(m_posterCurrentKey))
            continue; // the decode in flight owns its entry
        QFile::remove(fi.absoluteFilePath());
    }
}
void CameraBackend::startNextPoster() {
    if (!m_posterCurrentPath.isEmpty() || m_recording)
        return; // busy, or a recording owns the machine
    while (!m_posterQueue.isEmpty()) {
        const QString path = m_posterQueue.takeFirst();
        const QFileInfo fi(path);
        if (!fi.isFile()) continue; // vanished while queued
        const QString key = Poster::cacheKey(
            fi.absoluteFilePath(), fi.size(),
            fi.lastModified().toMSecsSinceEpoch());
        if (!posterFor(path).isEmpty()) {
            m_posterKeys.remove(key);
            continue; // extracted meanwhile
        }
        m_posterCurrentPath = path;
        m_posterCurrentKey = key;
        m_posterTargetMs = -1;
        m_posterSeekSent = false;
        m_posterLastFrame = QImage();
        if (!m_posterPlayer) {
            m_posterPlayer = new QMediaPlayer(this);
            m_posterSink = new QVideoSink(this);
            m_posterPlayer->setVideoOutput(m_posterSink);
            // No setAudioOutput: silent by construction.
            m_posterTimer = new QTimer(this);
            m_posterTimer->setSingleShot(true);
            connect(m_posterTimer, &QTimer::timeout, this,
                    [this] {
                // A real frame, even if the seek never
                // landed, beats no poster; no frame at all
                // is an honest failure.
                finishPoster(!m_posterLastFrame.isNull(),
                             m_posterLastFrame);
            });
            connect(m_posterSink, &QVideoSink::videoFrameChanged,
                    this, [this](const QVideoFrame& frame) {
                if (m_posterCurrentPath.isEmpty()
                        || !frame.isValid())
                    return;
                const QImage image = frame.toImage();
                if (image.isNull()) return;
                m_posterLastFrame = image;
                qint64 frameMs = frame.startTime() >= 0
                    ? frame.startTime() / 1000
                    : m_posterPlayer->position();
                if (m_posterSeekSent
                        && frameMs >= m_posterTargetMs - 750)
                    finishPoster(true, image);
                else if (!m_posterSeekSent
                         && m_posterPlayer->duration() <= 0
                         && (m_posterPlayer->mediaStatus()
                                 == QMediaPlayer::LoadedMedia
                             || m_posterPlayer->mediaStatus()
                                 == QMediaPlayer::BufferedMedia))
                    // No duration reported: the first real
                    // frame is the poster, no blind seek.
                    finishPoster(true, image);
            });
            connect(m_posterPlayer,
                    &QMediaPlayer::durationChanged, this,
                    [this](qint64 durationMs) {
                if (m_posterCurrentPath.isEmpty()
                        || m_posterSeekSent || durationMs <= 0)
                    return;
                m_posterTargetMs =
                    Poster::seekTargetMs(durationMs);
                m_posterSeekSent = true;
                m_posterPlayer->setPosition(m_posterTargetMs);
            });
            connect(m_posterPlayer,
                    &QMediaPlayer::mediaStatusChanged, this,
                    [this](QMediaPlayer::MediaStatus status) {
                if (m_posterCurrentPath.isEmpty()) return;
                if (status == QMediaPlayer::EndOfMedia)
                    finishPoster(!m_posterLastFrame.isNull(),
                                 m_posterLastFrame);
                else if (status == QMediaPlayer::InvalidMedia)
                    finishPoster(false, QImage());
            });
            connect(m_posterPlayer,
                    &QMediaPlayer::errorOccurred, this,
                    [this](QMediaPlayer::Error,
                           const QString&) {
                if (!m_posterCurrentPath.isEmpty())
                    finishPoster(false, QImage());
            });
        }
        m_posterPlayer->setSource(QUrl::fromLocalFile(path));
        m_posterPlayer->play(); // silent: no audio output
        m_posterTimer->start(10000);
        return;
    }
}
void CameraBackend::finishPoster(bool ok, const QImage& frame) {
    if (m_posterCurrentPath.isEmpty()) return;
    const QString path = m_posterCurrentPath;
    const QString key = m_posterCurrentKey;
    m_posterCurrentPath.clear();
    m_posterCurrentKey.clear();
    m_posterKeys.remove(key);
    if (m_posterTimer) m_posterTimer->stop();
    if (m_posterPlayer) {
        m_posterPlayer->stop();
        m_posterPlayer->setSource(QUrl());
    }
    m_posterLastFrame = QImage();
    // The file may have been trashed/replaced mid-decode:
    // only cache against the exact bytes we decoded.
    const QFileInfo fi(path);
    const bool sameFile = fi.isFile()
        && Poster::cacheKey(fi.absoluteFilePath(), fi.size(),
                            fi.lastModified()
                                .toMSecsSinceEpoch()) == key;
    QString posterPath;
    if (sameFile) {
        QDir().mkpath(posterCacheDir());
        const QString poster = posterCacheDir()
            + QLatin1Char('/') + key
            + QStringLiteral(".jpg");
        const QString marker = posterCacheDir()
            + QLatin1Char('/') + key
            + QStringLiteral(".fail");
        if (ok && !frame.isNull()) {
            const QImage thumb = frame.scaled(
                Poster::thumbnailSize(frame.size()),
                Qt::IgnoreAspectRatio,
                Qt::SmoothTransformation);
            const QString temp = poster + QStringLiteral(".tmp");
            if (thumb.save(temp, "JPEG", 80)) {
                QFile::remove(poster);
                if (QFile::rename(temp, poster))
                    posterPath = poster;
                else
                    QFile::remove(temp);
            }
            if (!posterPath.isEmpty()) QFile::remove(marker);
        }
        if (posterPath.isEmpty()) {
            // Honest failure marker: badge card stays, retry
            // after a day or when the file changes.
            QFile markerFile(marker);
            if (markerFile.open(QIODevice::WriteOnly))
                markerFile.write("no poster frame\n");
        }
    }
    if (!posterPath.isEmpty()) {
        bool updated = false;
        for (int i = 0; i < m_photos.size(); ++i) {
            QVariantMap entry = m_photos[i].toMap();
            if (entry.value(QStringLiteral("path")).toString()
                    == path) {
                entry[QStringLiteral("poster")] = posterPath;
                m_photos[i] = entry;
                updated = true;
            }
        }
        if (updated) emit changed();
    }
    QTimer::singleShot(0, this, [this] { startNextPoster(); });
}

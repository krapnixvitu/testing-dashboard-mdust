#include "SocketCanReader.h"

#include "BmsDecoder.h"
#include "VcuDecoder.h"
#include "VehicleData.h"
#include "WaveSculptorDecoder.h"

#include <QSocketNotifier>

namespace {

// GPS from the logger, about 1 Hz: date and time (0x708), latitude and
// longitude (0x709), HDOP and GPS speed (0x70A). Not decoded yet; the frames
// only drive the footer's GPS dot. Layouts in the canbus repo's messages.json.
constexpr uint32_t kGpsIdRangeFirst = 0x708;
constexpr uint32_t kGpsIdRangeLast  = 0x70F;

} // namespace

#ifdef Q_OS_LINUX
#include <cerrno>
#include <cstring>

#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

SocketCanReader::SocketCanReader(VehicleData *data, QObject *parent)
    : QObject(parent)
    , m_data(data)
{
}

SocketCanReader::~SocketCanReader()
{
    close();
}

bool SocketCanReader::isSupportedOnThisPlatform()
{
#ifdef Q_OS_LINUX
    return true;
#else
    return false;
#endif
}

#ifdef Q_OS_LINUX

bool SocketCanReader::open(const QString &interfaceName)
{
    close();

    // NON-BLOCKING, and it has to be. onReadyRead() drains the socket in a loop
    // and relies on read() failing with EAGAIN to know the queue is empty. On a
    // blocking socket that read never fails -- it waits for the next frame --
    // and the VCU's drive command alone arrives every 10 ms, so the loop would
    // never hand control back to the Qt event loop: the screen would freeze on
    // the first frame and no watchdog would ever fire. It was blocking until
    // 10 Dec 2026, unnoticed because Windows and --simulate never run this code.
    m_fd = ::socket(PF_CAN, SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC, CAN_RAW);
    if (m_fd < 0) {
        m_lastError = QStringLiteral("socket(PF_CAN) failed: %1").arg(QString::fromLocal8Bit(strerror(errno)));
        return false;
    }

    struct ifreq ifr;
    std::memset(&ifr, 0, sizeof(ifr));
    const QByteArray ifname = interfaceName.toLocal8Bit();
    std::strncpy(ifr.ifr_name, ifname.constData(), IFNAMSIZ - 1);

    if (::ioctl(m_fd, SIOCGIFINDEX, &ifr) < 0) {
        m_lastError = QStringLiteral("interface '%1' not found: %2")
                          .arg(interfaceName, QString::fromLocal8Bit(strerror(errno)));
        close();
        return false;
    }

    // Kernel-level filter. Only these wake this process; everything else is
    // dropped by the kernel before it reaches us:
    //
    //   standard 0x400-0x41F  motor controller broadcasts
    //   standard 0x500-0x51F  commands to the motor controller (bus liveness only)
    //   standard 0x600-0x607  VCU block: gear, pedal, VCU health
    //   standard 0x708-0x70F  GPS from the logger (liveness only)
    //   EXTENDED 0x100-0x107  BMS
    //
    // When adding a new message, check its ID falls inside one of these ranges
    // AND that its frame format matches. Outside them the frame never arrives
    // here even though candump still shows it, because candump opens its own
    // unfiltered socket.
    //
    // can_id here is not just the identifier: bit 31 (CAN_EFF_FLAG) says whether
    // the frame is extended. Including that bit in the mask is what makes an
    // entry format-specific -- without it a 29-bit frame sharing the low bits
    // would match a standard entry and be handed to the wrong decoder.
    struct can_filter filters[5];
    filters[0].can_id = ws22::kMotorControllerBase;
    filters[0].can_mask = CAN_EFF_FLAG | (CAN_SFF_MASK & ~0x1Fu);
    filters[1].can_id = ws22::kDriverControlsBase;
    filters[1].can_mask = CAN_EFF_FLAG | (CAN_SFF_MASK & ~0x1Fu);
    // Eight IDs, so masking the low 3 bits is exactly the block.
    filters[2].can_id = vcu::kIdRangeFirst;
    filters[2].can_mask = CAN_EFF_FLAG | (CAN_SFF_MASK & ~0x7u);
    filters[3].can_id = kGpsIdRangeFirst;
    filters[3].can_mask = CAN_EFF_FLAG | (CAN_SFF_MASK & ~0x7u);
    // The BMS identifiers are sequential rather than a device/message split, so
    // masking the low 3 bits is the tightest window covering 0x100-0x107.
    filters[4].can_id = bms::kIdRangeFirst | CAN_EFF_FLAG;
    filters[4].can_mask = CAN_EFF_FLAG | (CAN_EFF_MASK & ~0x7u);
    if (::setsockopt(m_fd, SOL_CAN_RAW, CAN_RAW_FILTER, filters, sizeof(filters)) < 0) {
        m_lastError = QStringLiteral("setsockopt(CAN_RAW_FILTER) failed: %1")
                          .arg(QString::fromLocal8Bit(strerror(errno)));
        close();
        return false;
    }

    struct sockaddr_can addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;

    if (::bind(m_fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) < 0) {
        m_lastError = QStringLiteral("bind to '%1' failed: %2")
                          .arg(interfaceName, QString::fromLocal8Bit(strerror(errno)));
        close();
        return false;
    }

    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &SocketCanReader::onReadyRead);

    m_lastError.clear();
    return true;
}

void SocketCanReader::onReadyRead()
{
    // Drain in a loop: several frames may have arrived together. The socket is
    // non-blocking (see open()), so once the queue is empty read() fails with
    // EAGAIN and control returns to the event loop.
    for (;;) {
        struct can_frame frame;
        const ssize_t n = ::read(m_fd, &frame, sizeof(frame));

        if (n < 0) {
            if (errno == EINTR)
                continue;
            // EAGAIN/EWOULDBLOCK means the queue is drained: the normal exit.
            // Anything else (ENETDOWN when the interface goes down, for one) is
            // worth a line in the log during bring-up, once per change rather
            // than once per notification. The footer dots show the effect.
            if (errno != EAGAIN && errno != EWOULDBLOCK && errno != m_lastReadErrno) {
                m_lastReadErrno = errno;
                qWarning("CAN read error: %s", strerror(errno));
            }
            break;
        }
        m_lastReadErrno = 0;

        if (n != static_cast<ssize_t>(sizeof(frame)))
            continue;

        // Error frames are bus diagnostics, not data; the watchdog handles
        // liveness so they are ignored here. Remote frames carry no data.
        if (frame.can_id & (CAN_ERR_FLAG | CAN_RTR_FLAG))
            continue;

        if (!m_data)
            continue;

        // Short frames are NOT dropped here. The VCU's status frames are DLC 6
        // and 7 by design, so a "< 8" check silently threw away gear and pedal.
        // Each decoder knows its own messages' lengths and refuses a frame
        // that is too short -- but even a short frame still proves its sender
        // is alive, so it is still handed on.
        const uint8_t dlc = frame.can_dlc > 8 ? 8 : frame.can_dlc;

        // Route on frame format, not just on the identifier. The BMS uses
        // extended IDs and big-endian payloads; the motor controller uses
        // standard IDs and little-endian ones, so handing a frame to the wrong
        // decoder produces plausible nonsense rather than an error.
        if (frame.can_id & CAN_EFF_FLAG) {
            const uint32_t id = frame.can_id & CAN_EFF_MASK;
            m_data->applyDecodedBmsFrame(bms::decode(id, frame.data, dlc));
            continue;
        }

        // Then on sender. Only the motor controller's own range may refresh the
        // motor controller's liveness: the VCU's drive command (0x501) arrives
        // every 10 ms whether the motor controller is alive or not.
        const uint32_t id = frame.can_id & CAN_SFF_MASK;
        if (ws22::isMotorControllerFrame(id))
            m_data->applyDecodedFrame(ws22::decode(id, frame.data, dlc));
        else if (vcu::isVcuBlockFrame(id))
            m_data->applyDecodedVcuFrame(vcu::decode(id, frame.data, dlc));
        else if (id >= kGpsIdRangeFirst && id <= kGpsIdRangeLast)
            m_data->noteGpsFrame();
        else
            m_data->noteBusFrame();
    }
}

void SocketCanReader::close()
{
    if (m_notifier) {
        m_notifier->setEnabled(false);
        m_notifier->deleteLater();
        m_notifier = nullptr;
    }
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
}

#else // !Q_OS_LINUX

bool SocketCanReader::open(const QString &interfaceName)
{
    Q_UNUSED(interfaceName)
    m_lastError = QStringLiteral("SocketCAN is only available on Linux");
    return false;
}

void SocketCanReader::onReadyRead()
{
}

void SocketCanReader::close()
{
    m_fd = -1;
}

#endif // Q_OS_LINUX

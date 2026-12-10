#pragma once

#include <QObject>
#include <QString>

class QSocketNotifier;
class VehicleData;

// Reads WaveSculptor22 frames from a SocketCAN interface.
//
// Linux only. isSupportedOnThisPlatform() is false everywhere else, which is
// what lets main.cpp choose the simulator on Windows without a compile-time
// split. On Linux an open() failure is retried, never replaced by simulated data.
//
// Uses QSocketNotifier rather than a reader thread. The filtered bus is a few
// hundred frames/sec at most (the VCU's 0x501 and the pedal node's 0x606 every
// 10 ms are the bulk), which the existing Qt event loop services easily, and it
// avoids cross-thread state entirely. The socket must be non-blocking for this
// to work; see open().
class SocketCanReader : public QObject
{
    Q_OBJECT

public:
    explicit SocketCanReader(VehicleData *data, QObject *parent = nullptr);
    ~SocketCanReader() override;

    // Binds to `interfaceName` (typically "can0"). Returns false and sets
    // lastError() if the interface does not exist. An interface that exists
    // but is DOWN opens fine: frames simply start arriving once it is up.
    bool open(const QString &interfaceName);
    void close();

    bool isOpen() const { return m_fd >= 0; }
    QString lastError() const { return m_lastError; }

    static bool isSupportedOnThisPlatform();

private:
    void onReadyRead();

    VehicleData *m_data = nullptr;
    QSocketNotifier *m_notifier = nullptr;
    int m_fd = -1;
    int m_lastReadErrno = 0;
    QString m_lastError;
};

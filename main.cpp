#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCursor>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTimer>

#include "src/SocketCanReader.h"
#include "src/VehicleData.h"
#include "src/VehicleSimulator.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("SolarDashboard"));
    app.setApplicationVersion(QStringLiteral("1.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("MDU Solar Team race dashboard"));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption simulateOption(
        QStringLiteral("simulate"),
        QStringLiteral("Use the built-in drive-cycle simulator instead of real CAN."));
    parser.addOption(simulateOption);

    QCommandLineOption interfaceOption(
        QStringLiteral("can-interface"),
        QStringLiteral("SocketCAN interface to read from (default: can0)."),
        QStringLiteral("name"),
        QStringLiteral("can0"));
    parser.addOption(interfaceOption);

    QCommandLineOption kioskOption(
        QStringLiteral("kiosk"),
        QStringLiteral("Run borderless and fullscreen, covering any desktop "
                        "taskbar/panel. Intended for the dashboard's in-car display."));
    parser.addOption(kioskOption);

    QCommandLineOption panelOption(
        QStringLiteral("panel"),
        QStringLiteral("Size the window to one of the candidate displays and lock "
                       "it there, so a desktop run matches the Pi exactly: "
                       "'5in' (800x480) or '7in' (1024x600)."),
        QStringLiteral("name"));
    parser.addOption(panelOption);

    parser.process(app);

    // There is no mouse in the car, so a cursor parked on the display is pure
    // noise -- and on the Pi it sits wherever the pointer was last left. Only
    // in kiosk mode: a development run on a desktop still needs its cursor.
    if (parser.isSet(kioskOption))
        app.setOverrideCursor(QCursor(Qt::BlankCursor));

    // Panel preview. The two candidate displays are nearly the same shape
    // (1.667 vs 1.707), so the layout scales between them -- but only if what
    // you look at on a desktop is actually the panel's geometry. A freely
    // resized window is a different aspect ratio and misleads.
    int panelWidth = 800;
    int panelHeight = 480;
    bool panelLocked = false;

    if (parser.isSet(panelOption)) {
        const QString panel = parser.value(panelOption);
        if (panel == QLatin1String("5in")) {
            panelWidth = 800;
            panelHeight = 480;
            panelLocked = true;
        } else if (panel == QLatin1String("7in")) {
            panelWidth = 1024;
            panelHeight = 600;
            panelLocked = true;
        } else {
            qWarning("Unknown --panel '%s'; expected '5in' or '7in'. Using a "
                     "resizable %dx%d window.",
                     qUtf8Printable(panel), panelWidth, panelHeight);
        }
    }

    VehicleData vehicleData;

    // Source selection.
    //
    // The simulator runs only when asked for (--simulate) or on a platform with
    // no SocketCAN at all (Windows). On the Pi, a CAN interface that will not
    // open does NOT fall back to it: the screen shows a dead bus -- red CAN
    // dot, every reading "--" -- and the interface is retried every 2 s, so a
    // HAT whose driver loads after the dashboard starts is picked up on its
    // own. It used to fall back to the simulator, which put a believable moving
    // car with every dot green in front of the driver, and hid a dead HAT
    // during bring-up (decision D30).
    SocketCanReader canReader(&vehicleData);
    VehicleSimulator simulator(&vehicleData);
    QTimer canRetry;

    bool useSimulator = parser.isSet(simulateOption);

    if (!useSimulator && !SocketCanReader::isSupportedOnThisPlatform()) {
        qInfo("SocketCAN unavailable on this platform; using simulator.");
        useSimulator = true;
    }

    if (useSimulator) {
        simulator.start();
    } else {
        const QString interfaceName = parser.value(interfaceOption);
        if (canReader.open(interfaceName)) {
            qInfo("Listening on %s.", qUtf8Printable(interfaceName));
        } else {
            qWarning("Could not open %s (%s). Showing no data and retrying every 2 s.",
                     qUtf8Printable(interfaceName),
                     qUtf8Printable(canReader.lastError()));
            canRetry.setInterval(2000);
            QObject::connect(&canRetry, &QTimer::timeout, &app,
                             [&canReader, &canRetry, interfaceName]() {
                const QString before = canReader.lastError();
                if (canReader.open(interfaceName)) {
                    qInfo("Listening on %s.", qUtf8Printable(interfaceName));
                    canRetry.stop();
                } else if (canReader.lastError() != before) {
                    // Log only when the reason changes, not every 2 s.
                    qWarning("Still cannot open %s (%s).", qUtf8Printable(interfaceName),
                             qUtf8Printable(canReader.lastError()));
                }
            });
            canRetry.start();
        }
    }

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &vehicleData);
    engine.rootContext()->setContextProperty(QStringLiteral("kioskMode"), parser.isSet(kioskOption));
    engine.rootContext()->setContextProperty(QStringLiteral("panelWidth"), panelWidth);
    engine.rootContext()->setContextProperty(QStringLiteral("panelHeight"), panelHeight);
    engine.rootContext()->setContextProperty(QStringLiteral("panelLocked"), panelLocked);

    const QUrl url(QStringLiteral("qrc:/SolarDashboard/qml/Main.qml"));

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);

    engine.load(url);

    return app.exec();
}

#include "RocketLeaguePlugin.h"

#include "App.h"
#include "OpenRGBDevice.h"
#include "ProfileManager.h"
#include "RGBControllerInterface.h"
#include "ResourceManagerCallback.h"
#include "RocketLeagueTab.h"
#include "SettingsManager.h"

#include <QAction>
#include <QCoreApplication>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <atomic>

#ifndef RLRGB_VERSION
#define RLRGB_VERSION "dev"
#endif

namespace {

QImage icon(int size)
{
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    const double s = size;
    QPainterPath key;
    key.addRoundedRect(QRectF(s * 0.06, s * 0.06, s * 0.88, s * 0.88), s * 0.18, s * 0.18);
    p.setClipPath(key);
    p.fillRect(QRectF(0, 0, s / 2, s), QColor(0x00, 0x40, 0xFF));
    p.fillRect(QRectF(s / 2, 0, s / 2, s), QColor(0xFF, 0x50, 0x00));
    p.setClipping(false);
    p.setPen(QPen(QColor(20, 20, 20), s * 0.05));
    p.setBrush(QColor(245, 245, 245));
    p.drawEllipse(QPointF(s / 2, s / 2), s * 0.22, s * 0.22);
    return image;
}

// The plugin's log lines also go to OpenRGB's log file (on Windows the only
// place to find them). LL_INFO etc. in OpenRGB's LogManager.h.
constexpr unsigned int LOG_ERROR = 1, LOG_WARNING = 2, LOG_INFO = 3;
std::atomic<OpenRGBPluginAPIInterface*> logApi{nullptr};
QtMessageHandler previousHandler = nullptr;

void forwardLog(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    OpenRGBPluginAPIInterface* api = logApi.load();
    if (api && message.startsWith("[RocketLeagueRGB]")) {
        const unsigned int level = type == QtCriticalMsg || type == QtFatalMsg ? LOG_ERROR
                                   : type == QtWarningMsg                      ? LOG_WARNING
                                                                               : LOG_INFO;
        api->LogEntry("RocketLeagueRGB", 0, level, "%s", message.toUtf8().constData());
    }
    if (previousHandler)
        previousHandler(type, context, message);
}

constexpr int SETTLE_MS = 500;

}  // namespace

RocketLeaguePlugin::RocketLeaguePlugin()
{
    m_settle.setSingleShot(true);
    m_settle.setInterval(SETTLE_MS);
    connect(&m_settle, &QTimer::timeout, this, [this] {
        std::lock_guard<std::mutex> lock(m_devicesMutex);
        for (auto& device : m_devices)
            device->settle();
    });
}

RocketLeaguePlugin::~RocketLeaguePlugin()
{
    if (m_app)
        Unload();
}

OpenRGBPluginInfo RocketLeaguePlugin::GetPluginInfo()
{
    OpenRGBPluginInfo info;
    info.Name = "Rocket League";
    info.Description = "Your RGB devices react to Rocket League: goals, saves, demolitions, "
                       "crossbar hits, boost and the score.";
    info.Version = RLRGB_VERSION;
    info.Commit = "";
    info.URL = "https://github.com/nedim-j/RocketLeagueRGB";
    info.Icon = icon(64);
    info.Location = OPENRGB_PLUGIN_LOCATION_TOP;
    info.Label = "Rocket League";
    info.TabIconString = "";
    info.TabIcon = icon(16);
    info.ProtocolVersion = 0;  // no SDK commands
    return info;
}

unsigned int RocketLeaguePlugin::GetPluginAPIVersion()
{
    return OPENRGB_PLUGIN_API_VERSION;
}

unsigned char* RocketLeaguePlugin::OnSDKCommand(unsigned int, unsigned char*, unsigned int* size)
{
    if (size)
        *size = 0;
    return nullptr;
}

void RocketLeaguePlugin::Load(OpenRGBPluginAPIInterface* api)
{
    m_api = api;
    logApi = api;
    previousHandler = qInstallMessageHandler(forwardLog);
    const filesystem::path dir = api->GetConfigurationDirectory();
    const QString settings = QString::fromStdString((dir / "plugins" / "settings").generic_u8string()) +
                             "/RocketLeagueRGB.json";
    m_app = std::make_unique<rl::App>(settings);
    connect(m_app.get(), &rl::App::statusChanged, this, &RocketLeaguePlugin::syncMenu);
    connect(m_app.get(), &rl::App::settingsChanged, this, &RocketLeaguePlugin::refreshProfile);
    connect(m_app.get(), &rl::App::displayChanged, this, &RocketLeaguePlugin::refreshProblems);
    // OpenRGB unloads plugins when its window closes; this covers other ways out.
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        if (m_app)
            m_app->shutdown();
    });
    refreshDevices();
    m_app->start();
}

QWidget* RocketLeaguePlugin::GetWidget()
{
    if (!m_tab) {
        m_tab = new RocketLeagueTab(m_app.get());
        m_tab->setOwnColors([this](const QString& id) {
            OpenRGBDevice* device = deviceById(id);
            return device ? device->colors() : std::vector<rl::Rgb>();
        });
        refreshDevices();
    }
    return m_tab;
}

QMenu* RocketLeaguePlugin::GetTrayMenu()
{
    if (!m_menu) {
        m_menu = new QMenu("Rocket League");
        m_toggle = m_menu->addAction("Effects on");
        m_toggle->setCheckable(true);
        connect(m_toggle, &QAction::toggled, this, [this](bool on) {
            if (m_app)
                m_app->setEffectsOn(on);
        });
        syncMenu();
    }
    return m_menu;
}

void RocketLeaguePlugin::Unload()
{
    if (m_app)
        m_app->shutdown();  // the user's own lighting back
    m_settle.stop();
    // OpenRGB still looks at the menu after this, so it stays; but nothing in it
    // may point into this library once it is unloaded.
    if (m_toggle)
        m_toggle->disconnect();
    delete m_tab;  // now, while this library is still loaded
    m_app.reset();
    {
        std::lock_guard<std::mutex> lock(m_devicesMutex);
        m_devices.clear();
    }
    if (logApi.load()) {
        qInstallMessageHandler(previousHandler);
        logApi = nullptr;
    }
    m_api = nullptr;
}

// From OpenRGB, on any thread. A device list update comes before OpenRGB
// deletes a device: the plugin lets go of it right away.
void RocketLeaguePlugin::ResourceManagerUpdated(unsigned int reason)
{
    if (!m_api)
        return;
    if (reason == RESOURCEMANAGER_UPDATE_REASON_DEVICE_LIST_UPDATED) {
        const std::vector<RGBControllerInterface*> list = m_api->GetRGBControllers();
        {
            std::lock_guard<std::mutex> lock(m_devicesMutex);
            for (auto& device : m_devices)
                device->detachIfGone(list);
        }
        QMetaObject::invokeMethod(this, [this] { refreshDevices(); }, Qt::QueuedConnection);
    } else if (reason == RESOURCEMANAGER_UPDATE_REASON_DETECTION_COMPLETE) {
        QMetaObject::invokeMethod(this, [this] { afterDetection(); }, Qt::QueuedConnection);
    }
}

void RocketLeaguePlugin::ProfileManagerUpdated(unsigned int reason)
{
    if (reason == PROFILEMANAGER_UPDATE_REASON_PROFILE_LIST_UPDATED)
        QMetaObject::invokeMethod(this, [this] { refreshProfile(); }, Qt::QueuedConnection);
}

void RocketLeaguePlugin::SettingsManagerUpdated(unsigned int reason)
{
    if (reason == SETTINGSMANAGER_UPDATE_REASON_SETTINGS_UPDATED)  // e.g. the start profile
        QMetaObject::invokeMethod(this, [this] { refreshProfile(); }, Qt::QueuedConnection);
}

// Once all devices are found. Finding a device can reset others (some are
// found twice), and OpenRGB may have loaded a profile: everything again.
void RocketLeaguePlugin::afterDetection()
{
    if (!m_app)
        return;
    refreshDevices();
    {
        std::lock_guard<std::mutex> lock(m_devicesMutex);
        for (auto& device : m_devices)
            device->resend();
    }
    m_app->redraw();
}

void RocketLeaguePlugin::refreshDevices()
{
    if (!m_api || !m_app)
        return;
    // Wait until OpenRGB has found every device (afterDetection).
    if (m_api->GetDetectionPercent() < 100)
        return;
    const std::vector<RGBControllerInterface*> found = OpenRGBDevice::usable(m_api);
    std::vector<rl::AvailableDevice> available;
    {
        std::lock_guard<std::mutex> lock(m_devicesMutex);
        for (RGBControllerInterface* c : found) {
            auto same = std::find_if(m_devices.begin(), m_devices.end(),
                                     [c](const auto& d) { return d->controller() == c; });
            OpenRGBDevice* device = same != m_devices.end() ? same->get() : nullptr;
            if (!device) {
                m_devices.push_back(std::make_unique<OpenRGBDevice>(c));
                device = m_devices.back().get();
                device->onModeChange([this] {
                    QMetaObject::invokeMethod(this, [this] { m_settle.start(); },
                                              Qt::QueuedConnection);
                });
            }
            available.push_back({device, OpenRGBDevice::describe(c)});
        }
    }
    // The app lets go of devices that are gone (and gives them their own
    // lighting back) before their wrappers are deleted.
    m_app->setDevices(available);
    {
        std::lock_guard<std::mutex> lock(m_devicesMutex);
        m_devices.erase(std::remove_if(m_devices.begin(), m_devices.end(),
                                       [&](const auto& d) {
                                           return std::find(found.begin(), found.end(),
                                                            d->controller()) == found.end();
                                       }),
                        m_devices.end());
    }
    refreshProfile();
    refreshProblems();
}

OpenRGBDevice* RocketLeaguePlugin::deviceById(const QString& id) const
{
    std::lock_guard<std::mutex> lock(m_devicesMutex);
    for (const auto& d : m_devices) {
        RGBControllerInterface* c = d->controller();
        if (c && rl::deviceId(OpenRGBDevice::describe(c)) == id)
            return d.get();
    }
    return nullptr;
}

// Which OpenRGB profile gives each device its lighting back after a match.
void RocketLeaguePlugin::refreshProfile()
{
    if (!m_api || !m_app)
        return;
    const QString profilesDir =
        QString::fromStdString((m_api->GetConfigurationDirectory() / "profiles").generic_u8string());
    const std::vector<RGBControllerInterface*> all = m_api->GetRGBControllers();
    const QString start = OpenRGBDevice::startProfile(m_api);
    const QString choice = m_app->settings().afterGame;
    QStringList everything;
    std::lock_guard<std::mutex> lock(m_devicesMutex);
    for (auto& device : m_devices) {
        RGBControllerInterface* c = device->controller();
        if (!c)
            continue;
        const QStringList profiles = OpenRGBDevice::profilesWith(profilesDir, c, all);
        for (const QString& p : profiles)
            if (!everything.contains(p))
                everything << p;
        QString profile = profiles.contains(start) ? start
                          : profiles.isEmpty()     ? QString()
                                                   : profiles.front();
        if (choice == rl::NO_PROFILE)
            profile.clear();
        else if (profiles.contains(choice))
            profile = choice;
        const QString id = rl::deviceId(OpenRGBDevice::describe(c));
        if (!m_profiles.contains(id) || m_profiles.value(id) != profile)
            qInfo("[RocketLeagueRGB] after a match, %s gets %s", c->GetName().c_str(),
                  profile.isEmpty() ? "what OpenRGB showed before"
                                    : qPrintable("the profile \"" + profile + "\""));
        m_profiles[id] = profile;
        device->setProfile(profilesDir, profile, all);
    }
    everything.sort();
    if (m_tab)
        m_tab->setProfiles(everything, start);
}

void RocketLeaguePlugin::refreshProblems()
{
    if (!m_tab || !m_app)
        return;
    QStringList problems;
    std::lock_guard<std::mutex> lock(m_devicesMutex);
    for (auto& device : m_devices) {
        const QString problem = device->problem();
        RGBControllerInterface* c = device->controller();
        if (!problem.isEmpty() && c &&
            m_app->inUse().contains(rl::deviceId(OpenRGBDevice::describe(c))))
            problems << QString::fromStdString(c->GetName()) + ": " + problem;
    }
    m_tab->setDeviceProblem(problems.join(' '));
}

void RocketLeaguePlugin::syncMenu()
{
    if (!m_toggle || !m_app)
        return;
    const QSignalBlocker block(m_toggle);
    m_toggle->setChecked(m_app->effectsOn());
}

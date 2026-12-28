#include "RocketLeaguePlugin.h"

#include "App.h"
#include "OpenRGBDevice.h"
#include "RGBController.h"
#include "ResourceManagerInterface.h"
#include "RocketLeagueTab.h"

#include <QAction>
#include <QCoreApplication>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>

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

}  // namespace

RocketLeaguePlugin::RocketLeaguePlugin() = default;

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
    return info;
}

unsigned int RocketLeaguePlugin::GetPluginAPIVersion()
{
    return OPENRGB_PLUGIN_API_VERSION;
}

void RocketLeaguePlugin::Load(ResourceManagerInterface* resources)
{
    m_resources = resources;
    const filesystem::path dir = resources->GetConfigurationDirectory();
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

    resources->RegisterDetectionStartCallback(&RocketLeaguePlugin::onDetectionStart, this);
    resources->RegisterDeviceListChangeCallback(&RocketLeaguePlugin::onDeviceListChanged, this);
    resources->RegisterDetectionEndCallback(&RocketLeaguePlugin::onDetectionEnd, this);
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
    if (m_resources) {
        m_resources->UnregisterDetectionStartCallback(&RocketLeaguePlugin::onDetectionStart, this);
        m_resources->UnregisterDeviceListChangeCallback(&RocketLeaguePlugin::onDeviceListChanged,
                                                        this);
        m_resources->UnregisterDetectionEndCallback(&RocketLeaguePlugin::onDetectionEnd, this);
    }
    if (m_app)
        m_app->shutdown();  // the user's own lighting back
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
    m_resources = nullptr;
}

// Called by OpenRGB, from any thread, before it deletes its controllers.
void RocketLeaguePlugin::onDetectionStart(void* self)
{
    auto* plugin = static_cast<RocketLeaguePlugin*>(self);
    std::lock_guard<std::mutex> lock(plugin->m_devicesMutex);
    for (auto& device : plugin->m_devices)
        device->detach();
}

// Called by OpenRGB, from any thread, after its device list changed.
void RocketLeaguePlugin::onDeviceListChanged(void* self)
{
    auto* plugin = static_cast<RocketLeaguePlugin*>(self);
    {
        std::lock_guard<std::mutex> lock(plugin->m_devicesMutex);
        for (auto& device : plugin->m_devices)
            device->detachIfGone(plugin->m_resources);
    }
    QMetaObject::invokeMethod(plugin, [plugin] { plugin->refreshDevices(); },
                              Qt::QueuedConnection);
}

// Called by OpenRGB, from its detection thread, once all devices are found.
// Finding a device can reset others (some are found twice), so the devices
// get everything again.
void RocketLeaguePlugin::onDetectionEnd(void* self)
{
    auto* plugin = static_cast<RocketLeaguePlugin*>(self);
    QMetaObject::invokeMethod(
        plugin,
        [plugin] {
            if (!plugin->m_app)
                return;
            plugin->refreshDevices();
            {
                std::lock_guard<std::mutex> lock(plugin->m_devicesMutex);
                for (auto& device : plugin->m_devices)
                    device->resend();
            }
            plugin->m_app->redraw();
        },
        Qt::QueuedConnection);
}

void RocketLeaguePlugin::refreshDevices()
{
    if (!m_resources || !m_app)
        return;
    // Wait until OpenRGB has found every device (onDetectionEnd).
    if (m_resources->GetDetectionPercent() < 100)
        return;
    const std::vector<RGBController*> found = OpenRGBDevice::usable(m_resources);
    std::vector<rl::AvailableDevice> available;
    {
        std::lock_guard<std::mutex> lock(m_devicesMutex);
        for (RGBController* c : found) {
            auto same = std::find_if(m_devices.begin(), m_devices.end(),
                                     [c](const auto& d) { return d->controller() == c; });
            OpenRGBDevice* device = same != m_devices.end() ? same->get() : nullptr;
            if (!device) {
                m_devices.push_back(std::make_unique<OpenRGBDevice>(c));
                device = m_devices.back().get();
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
        RGBController* c = d->controller();
        if (c && rl::deviceId(OpenRGBDevice::describe(c)) == id)
            return d.get();
    }
    return nullptr;
}

// Which OpenRGB profile gives each device its lighting back after a match.
void RocketLeaguePlugin::refreshProfile()
{
    if (!m_resources || !m_app)
        return;
    const QString start = OpenRGBDevice::startProfile(m_resources);
    const QString choice = m_app->settings().afterGame;
    QStringList all;
    std::lock_guard<std::mutex> lock(m_devicesMutex);
    for (auto& device : m_devices) {
        RGBController* c = device->controller();
        if (!c)
            continue;
        const QStringList profiles = OpenRGBDevice::profilesWith(m_resources, c);
        for (const QString& p : profiles)
            if (!all.contains(p))
                all << p;
        QString profile = profiles.contains(start) ? start
                          : profiles.isEmpty()     ? QString()
                                                   : profiles.front();
        if (choice == rl::NO_PROFILE)
            profile.clear();
        else if (profiles.contains(choice))
            profile = choice;
        const QString id = rl::deviceId(OpenRGBDevice::describe(c));
        if (!m_profiles.contains(id) || m_profiles.value(id) != profile)
            qInfo("[RocketLeagueRGB] after a match, %s gets %s", c->name.c_str(),
                  profile.isEmpty() ? "what OpenRGB showed before"
                                    : qPrintable("the profile \"" + profile + "\""));
        m_profiles[id] = profile;
        device->setProfile(m_resources, profile.toStdString());
    }
    if (m_tab)
        m_tab->setProfiles(all, start);
}

void RocketLeaguePlugin::refreshProblems()
{
    if (!m_tab || !m_app)
        return;
    QStringList problems;
    std::lock_guard<std::mutex> lock(m_devicesMutex);
    for (auto& device : m_devices) {
        const QString problem = device->problem();
        RGBController* c = device->controller();
        if (!problem.isEmpty() && c && m_app->inUse().contains(rl::deviceId(OpenRGBDevice::describe(c))))
            problems << QString::fromStdString(c->name) + ": " + problem;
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

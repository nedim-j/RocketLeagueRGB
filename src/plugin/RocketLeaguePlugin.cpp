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
    info.Description = "Your keyboard reacts to Rocket League: goals, saves, demolitions, "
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
    m_device = std::make_unique<OpenRGBDevice>();
    connect(m_app.get(), &rl::App::statusChanged, this, &RocketLeaguePlugin::syncMenu);
    connect(m_app.get(), &rl::App::settingsChanged, this, &RocketLeaguePlugin::refreshProfile);
    connect(m_app.get(), &rl::App::displayChanged, this, [this] {
        if (m_tab && m_device)
            m_tab->setKeyboardProblem(m_device->problem());
    });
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
        m_tab->setOwnColors([this] { return m_device ? m_device->colors() : std::vector<rl::Rgb>(); });
        connect(m_tab, &RocketLeagueTab::keyboardChosen, this, &RocketLeaguePlugin::chooseKeyboard);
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
    m_device.reset();
    m_resources = nullptr;
}

// Called by OpenRGB, from any thread, before it deletes its controllers.
void RocketLeaguePlugin::onDetectionStart(void* self)
{
    auto* plugin = static_cast<RocketLeaguePlugin*>(self);
    if (plugin->m_device)
        plugin->m_device->detach();
}

// Called by OpenRGB, from any thread, after its device list changed.
void RocketLeaguePlugin::onDeviceListChanged(void* self)
{
    auto* plugin = static_cast<RocketLeaguePlugin*>(self);
    if (plugin->m_device)
        plugin->m_device->detachIfGone(plugin->m_resources);
    QMetaObject::invokeMethod(plugin, [plugin] { plugin->refreshDevices(); },
                              Qt::QueuedConnection);
}

// Called by OpenRGB, from its detection thread, once all devices are found.
// Finding a device can reset others (one keyboard can be found twice), so the
// keyboard gets everything again.
void RocketLeaguePlugin::onDetectionEnd(void* self)
{
    auto* plugin = static_cast<RocketLeaguePlugin*>(self);
    QMetaObject::invokeMethod(
        plugin,
        [plugin] {
            if (!plugin->m_app)
                return;
            plugin->refreshDevices();
            plugin->m_device->resend();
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
    m_keyboards = OpenRGBDevice::keyboards(m_resources);
    const rl::Settings& s = m_app->settings();
    RGBController* chosen = nullptr;
    for (RGBController* c : m_keyboards)  // the one picked before
        if (!chosen && OpenRGBDevice::name(c) == s.deviceName &&
            OpenRGBDevice::location(c) == s.deviceLocation)
            chosen = c;
    for (RGBController* c : m_keyboards)  // the same model, somewhere else
        if (!chosen && OpenRGBDevice::name(c) == s.deviceName)
            chosen = c;
    if (!chosen && !m_keyboards.empty())
        chosen = m_keyboards.front();

    if (chosen != m_device->controller() || (chosen && m_app->device() != m_device.get()) ||
        (!chosen && m_app->device()))
        useKeyboard(chosen);

    if (m_tab) {
        QStringList names;
        int current = -1;
        for (size_t i = 0; i < m_keyboards.size(); i++) {
            RGBController* c = m_keyboards[i];
            QString name = OpenRGBDevice::name(c);
            int same = 0;
            for (RGBController* other : m_keyboards)
                same += other->name == c->name;
            if (same > 1)
                name += " – " + OpenRGBDevice::location(c);
            names << name;
            if (c == chosen)
                current = int(i);
        }
        m_tab->setKeyboards(names, current);
    }
    refreshProfile();
}

// Which OpenRGB profile gives the keyboard its lighting back after a match.
void RocketLeaguePlugin::refreshProfile()
{
    if (!m_resources || !m_app || !m_device)
        return;
    RGBController* keyboard = m_device->controller();
    const QStringList profiles = OpenRGBDevice::profilesWith(m_resources, keyboard);
    QString automatic = OpenRGBDevice::startProfile(m_resources);
    if (!profiles.contains(automatic))
        automatic = profiles.isEmpty() ? QString() : profiles.front();
    const QString choice = m_app->settings().afterGame;
    QString profile = automatic;
    if (choice == rl::NO_PROFILE)
        profile.clear();
    else if (profiles.contains(choice))
        profile = choice;
    if (profile != m_profile || !m_profileKnown)
        qInfo("[RocketLeagueRGB] after a match: %s",
              profile.isEmpty() ? "what OpenRGB showed before"
                                : qPrintable("the profile \"" + profile + "\""));
    m_profile = profile;
    m_profileKnown = true;
    m_device->setProfile(m_resources, profile.toStdString());
    if (m_tab)
        m_tab->setProfiles(profiles, automatic);
}

void RocketLeaguePlugin::useKeyboard(RGBController* controller)
{
    m_device->restore();  // the previous keyboard gets its own lighting back
    m_device->attach(controller);
    m_app->setDevice(controller ? m_device.get() : nullptr, OpenRGBDevice::describe(controller));
}

void RocketLeaguePlugin::chooseKeyboard(int index)
{
    if (index < 0 || index >= int(m_keyboards.size()))
        return;
    RGBController* c = m_keyboards[index];
    m_app->changeSettings([c](rl::Settings& s) {
        s.deviceName = OpenRGBDevice::name(c);
        s.deviceLocation = OpenRGBDevice::location(c);
    });
    refreshDevices();
}

void RocketLeaguePlugin::syncMenu()
{
    if (!m_toggle || !m_app)
        return;
    const QSignalBlocker block(m_toggle);
    m_toggle->setChecked(m_app->effectsOn());
}

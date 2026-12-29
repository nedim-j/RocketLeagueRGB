#include "OpenRGBDevice.h"

#include "OpenRGBPluginInterface.h"
#include "RGBControllerInterface.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

constexpr auto SETTLE_WINDOW = std::chrono::seconds(2);

// OpenRGB keeps colours as 0x00BBGGRR. Not with its ToRGBColor macro: it
// doesn't put its arguments in brackets, so "c & 0xFF" inside it goes wrong.
RGBColor toOpenRGB(rl::Rgb c)
{
    return RGBColor(((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF));
}

rl::Rgb fromOpenRGB(RGBColor c)
{
    return rl::Rgb(((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF));
}

const char* text(const std::string& s)
{
    return s.c_str();
}

// Linux shows the lights of some HID devices (a game controller's light bar)
// as LEDs in /sys, with the colour it set. Returns 0xRRGGBB, or -1.
long kernelColor(const std::string& location)
{
#ifdef Q_OS_LINUX
    const QString loc = QString::fromStdString(location);
    if (!loc.startsWith("HID: /dev/hidraw"))
        return -1;
    const QString node = loc.mid(QString("HID: /dev/").size());
    const QDir leds("/sys/class/hidraw/" + node + "/device/leds");
    int channel[3] = {-1, -1, -1};
    const char* names[3] = {":red", ":green", ":blue"};
    for (const QString& led : leds.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        for (int i = 0; i < 3; i++) {
            if (!led.endsWith(names[i]))
                continue;
            QFile value(leds.filePath(led + "/brightness"));
            QFile max(leds.filePath(led + "/max_brightness"));
            if (!value.open(QIODevice::ReadOnly) || !max.open(QIODevice::ReadOnly))
                continue;
            const int v = value.readAll().trimmed().toInt();
            const int m = max.readAll().trimmed().toInt();
            if (m > 0)
                channel[i] = std::clamp(v * 255 / m, 0, 255);
        }
    }
    if (channel[0] < 0 || channel[1] < 0 || channel[2] < 0)
        return -1;
    return (long(channel[0]) << 16) | (long(channel[1]) << 8) | long(channel[2]);
#else
    Q_UNUSED(location);
    return -1;
#endif
}

// --- OpenRGB's profiles ---------------------------------------------------------
//
// OpenRGB 1.1 keeps each profile as a JSON file in <config>/profiles, with
// "profile_name" and "controllers": the description of each device. Plugins
// can only load a whole profile (every device), so the plugin reads the file
// and puts one device's part back itself, the way OpenRGB does it.

unsigned int number(const QJsonValue& v)
{
    return unsigned(v.toDouble());
}

// Like OpenRGB's ProfileManager::LoadControllerFromListWithOptions.
bool sameDevice(const QJsonObject& saved, RGBControllerInterface* c)
{
    const std::string location = c->GetLocation();
    const std::string savedLocation = saved.value("location").toString().toStdString();
    bool locationSame;
    if (location.rfind("HID: ", 0) == 0) {
        locationSame = true;  // changes between runs as devices come and go
    } else if (location.rfind("I2C: ", 0) == 0) {
        const auto comma = location.rfind(", ");  // the bus number changes too
        locationSame = comma != std::string::npos &&
                       savedLocation.find(location.substr(comma + 2)) != std::string::npos;
    } else {
        locationSame = savedLocation == location;
    }
    const bool renamed = (number(saved.value("flags")) & CONTROLLER_FLAG_MANUALLY_CONFIGURED_NAME) ||
                         (c->GetFlags() & CONTROLLER_FLAG_MANUALLY_CONFIGURED_NAME);
    return number(saved.value("type")) == unsigned(c->GetDeviceType()) &&
           (renamed || saved.value("name").toString().toStdString() == c->GetName()) &&
           saved.value("description").toString().toStdString() == c->GetDescription() &&
           saved.value("version").toString().toStdString() == c->GetVersion() &&
           saved.value("serial").toString().toStdString() == c->GetSerial() && locationSame;
}

struct Profile {
    QString name;
    QJsonArray controllers;
};

std::vector<Profile> readProfiles(const QString& dir)
{
    std::vector<Profile> profiles;
    if (dir.isEmpty())
        return profiles;
    const QDir folder(dir);
    for (const QString& file : folder.entryList({"*.json"}, QDir::Files, QDir::Name)) {
        QFile f(folder.filePath(file));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        if (o.value("profile_name").isString())
            profiles.push_back({o.value("profile_name").toString(), o.value("controllers").toArray()});
    }
    return profiles;
}

// How many devices of the same name come before this one in OpenRGB's list.
int twinIndex(RGBControllerInterface* c, const std::vector<RGBControllerInterface*>& all)
{
    int before = 0;
    for (RGBControllerInterface* other : all) {
        if (other == c)
            break;
        before += other->GetName() == c->GetName();
    }
    return before;
}

// The device's entry in a profile, or an empty object. A profile can hold
// the same model twice (OpenRGB lists some keyboards twice, with the same
// location): then the entry at the same place in OpenRGB's list counts.
QJsonObject entryFor(const QJsonArray& controllers, RGBControllerInterface* c, int before)
{
    for (const QJsonValue& v : controllers) {
        const QJsonObject saved = v.toObject();
        if (!sameDevice(saved, c))
            continue;
        if (before-- == 0)
            return saved;
    }
    return {};
}

}  // namespace

OpenRGBDevice::OpenRGBDevice(RGBControllerInterface* controller) : m_controller(controller) {}

RGBControllerInterface* OpenRGBDevice::controller() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_controller;
}

QString OpenRGBDevice::problem() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_problem;
}

void OpenRGBDevice::setProfile(const QString& profilesDir, const QString& profile,
                               const std::vector<RGBControllerInterface*>& all)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_profilesDir = profilesDir;
    m_profile = profile;
    m_twinIndex = m_controller ? twinIndex(m_controller, all) : 0;
}

void OpenRGBDevice::resend()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_resend = true;
}

void OpenRGBDevice::onModeChange(std::function<void()> callback)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_onModeChange = std::move(callback);
}

void OpenRGBDevice::detachIfGone(const std::vector<RGBControllerInterface*>& controllers)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_controller)
        return;
    for (RGBControllerInterface* c : controllers)
        if (c == m_controller)
            return;
    m_controller = nullptr;
    m_taken = false;
}

bool OpenRGBDevice::perLed(int mode) const
{
    return mode >= 0 && mode < int(m_controller->GetModeCount()) &&
           (m_controller->GetModeFlags(unsigned(mode)) & MODE_FLAG_HAS_PER_LED_COLOR) &&
           m_controller->GetModeColorMode(unsigned(mode)) == MODE_COLORS_PER_LED;
}

// A mode that takes a colour per LED: the current one, "Direct", or any.
int OpenRGBDevice::perLedMode() const
{
    const int active = m_controller->GetActiveMode();
    if (perLed(active))
        return active;
    const int count = int(m_controller->GetModeCount());
    for (int i = 0; i < count; i++)
        if (perLed(i) && m_controller->GetModeName(unsigned(i)) == "Direct")
            return i;
    for (int i = 0; i < count; i++)
        if (perLed(i))
            return i;
    return -1;
}

void OpenRGBDevice::setMode(int mode)
{
    m_controller->SetActiveMode(mode);  // and asks OpenRGB to send it
    m_modeChangedAt = std::chrono::steady_clock::now();
    if (m_onModeChange)
        m_onModeChange();
}

void OpenRGBDevice::settle()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_controller || std::chrono::steady_clock::now() - m_modeChangedAt > SETTLE_WINDOW)
        return;
    m_controller->UpdateMode();
    if (perLed(m_controller->GetActiveMode()))
        m_controller->UpdateLEDs();
}

bool OpenRGBDevice::show(const rl::Paint& paint)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_controller) {
        if (m_problem.isEmpty())
            qWarning("[RocketLeagueRGB] device not available");
        m_problem = "The device is not available right now.";
        return false;
    }
    if (m_taken && m_resend) {
        qInfo("[RocketLeagueRGB] sending the mode of %s again", text(m_controller->GetName()));
        setMode(m_mode);
    } else if (m_taken && m_controller->GetActiveMode() != m_mode) {
        // Something else (a profile, the Devices tab) changed the mode: that is
        // the user's lighting now, for later. Take the device back.
        qInfo("[RocketLeagueRGB] mode of %s changed elsewhere, switching back",
              text(m_controller->GetName()));
        m_savedMode = m_controller->GetActiveMode();
        setMode(m_mode);
    }
    const unsigned int count = m_controller->GetLEDCount();
    if (!m_taken) {
        const int mode = perLedMode();
        if (mode < 0) {
            if (m_problem.isEmpty())
                qWarning("[RocketLeagueRGB] %s has no per-LED mode", text(m_controller->GetName()));
            m_problem = "This device can't be set light by light.";
            return false;
        }
        m_savedMode = m_controller->GetActiveMode();
        m_savedColors.clear();
        for (unsigned int i = 0; i < count; i++)
            m_savedColors.push_back(m_controller->GetColor(i));
        m_savedZoneModes.clear();
        for (unsigned int z = 0; z < m_controller->GetZoneCount(); z++)
            m_savedZoneModes.push_back(m_controller->GetZoneActiveMode(z));
        m_kernelColor = kernelColor(m_controller->GetLocation());
        qInfo("[RocketLeagueRGB] taking over %s (%s): mode %d -> %d \"%s\"",
              text(m_controller->GetName()), text(m_controller->GetLocation()), m_savedMode, mode,
              text(m_controller->GetModeName(unsigned(mode))));
        // Zones with a mode of their own would keep it: they follow the
        // device's mode while it is drawn on.
        for (unsigned int z = 0; z < m_savedZoneModes.size(); z++)
            if (m_savedZoneModes[z] >= 0)
                m_controller->SetZoneActiveMode(z, -1);
        // Always: OpenRGB doesn't read the mode from the device, so its idea
        // of the mode can be wrong until a mode was sent once.
        m_mode = mode;
        m_taken = true;
        setMode(mode);
    }
    const std::vector<rl::Rgb> colors = paint.expand(int(count));
    for (unsigned int i = 0; i < count; i++)
        m_controller->SetColor(i, toOpenRGB(colors[i]));
    m_controller->UpdateLEDs();
    m_resend = false;
    m_problem.clear();
    return true;
}

// Like OpenRGB's own "Load Profile", for this device only.
bool OpenRGBDevice::loadProfile()
{
    if (m_profile.isEmpty())
        return false;
    QJsonObject saved;
    for (const Profile& p : readProfiles(m_profilesDir))
        if (p.name == m_profile)
            saved = entryFor(p.controllers, m_controller, m_twinIndex);
    if (saved.isEmpty())
        return false;
    RGBControllerInterface* c = m_controller;

    const QJsonArray modes = saved.value("modes").toArray();
    const bool modesFit = modes.size() == int(c->GetModeCount());
    if (modesFit) {
        for (unsigned int i = 0; i < c->GetModeCount(); i++) {
            const QJsonObject m = modes[int(i)].toObject();
            if (m.value("name").toString().toStdString() != c->GetModeName(i) ||
                number(m.value("flags")) != c->GetModeFlags(i) ||
                number(m.value("speed_min")) != c->GetModeSpeedMin(i) ||
                number(m.value("speed_max")) != c->GetModeSpeedMax(i) ||
                number(m.value("brightness_min")) != c->GetModeBrightnessMin(i) ||
                number(m.value("brightness_max")) != c->GetModeBrightnessMax(i) ||
                number(m.value("colors_min")) != c->GetModeColorsMin(i) ||
                number(m.value("colors_max")) != c->GetModeColorsMax(i))
                continue;
            c->SetModeSpeed(i, number(m.value("speed")));
            c->SetModeBrightness(i, number(m.value("brightness")));
            c->SetModeDirection(i, number(m.value("direction")));
            c->SetModeColorMode(i, number(m.value("color_mode")));
            const QJsonArray colors = m.value("colors").toArray();
            c->SetModeColorsCount(i, unsigned(colors.size()));
            for (int k = 0; k < colors.size(); k++)
                c->SetModeColor(i, unsigned(k), RGBColor(number(colors[k])));
        }
    }
    const QJsonArray colors = saved.value("colors").toArray();
    if (colors.size() == int(c->GetLEDCount()))
        for (int i = 0; i < colors.size(); i++)
            c->SetColor(unsigned(i), RGBColor(number(colors[i])));
    if (modesFit)
        setMode(int(saved.value("active_mode").toDouble()));
    if (perLed(c->GetActiveMode()))
        c->UpdateLEDs();

    const QJsonArray zones = saved.value("zones").toArray();
    if (zones.size() == int(c->GetZoneCount())) {
        for (unsigned int z = 0; z < c->GetZoneCount(); z++) {
            const QJsonObject zone = zones[int(z)].toObject();
            const QJsonArray zoneModes = zone.value("modes").toArray();
            if (zoneModes.isEmpty() || zoneModes.size() != int(c->GetZoneModeCount(z)) ||
                zone.value("name").toString().toStdString() != c->GetZoneName(z))
                continue;
            for (unsigned int i = 0; i < c->GetZoneModeCount(z); i++) {
                const QJsonObject m = zoneModes[int(i)].toObject();
                if (m.value("name").toString().toStdString() != c->GetZoneModeName(z, i))
                    continue;
                c->SetZoneModeSpeed(z, i, number(m.value("speed")));
                c->SetZoneModeBrightness(z, i, number(m.value("brightness")));
                c->SetZoneModeDirection(z, i, number(m.value("direction")));
                c->SetZoneModeColorMode(z, i, number(m.value("color_mode")));
                const QJsonArray zc = m.value("colors").toArray();
                c->SetZoneModeColorsCount(z, i, unsigned(zc.size()));
                for (int k = 0; k < zc.size(); k++)
                    c->SetZoneModeColor(z, i, unsigned(k), RGBColor(number(zc[k])));
            }
            c->SetZoneActiveMode(z, int(zone.value("active_mode").toDouble(-1)));
        }
    }
    return modesFit;
}

bool OpenRGBDevice::restore()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_controller || !m_taken) {
        m_taken = false;
        return true;
    }
    m_resend = false;
    if (loadProfile()) {
        const int mode = m_controller->GetActiveMode();
        qInfo("[RocketLeagueRGB] giving %s back its lighting from the profile \"%s\": "
              "mode %d \"%s\"",
              text(m_controller->GetName()), qPrintable(m_profile), mode,
              mode >= 0 ? text(m_controller->GetModeName(unsigned(mode))) : "");
        m_taken = false;
        return true;
    }
    if (restoreKernelColor()) {
        m_taken = false;
        return true;
    }
    qInfo("[RocketLeagueRGB] giving %s back its own lighting (mode %d)",
          text(m_controller->GetName()), m_savedMode);
    if (m_savedColors.size() == m_controller->GetLEDCount())
        for (unsigned int i = 0; i < m_savedColors.size(); i++)
            m_controller->SetColor(i, m_savedColors[i]);
    if (m_savedMode >= 0 && m_savedMode < int(m_controller->GetModeCount())) {
        setMode(m_savedMode);
        if (m_controller->GetModeFlags(unsigned(m_savedMode)) & MODE_FLAG_HAS_PER_LED_COLOR)
            m_controller->UpdateLEDs();
    }
    for (unsigned int z = 0; z < m_savedZoneModes.size() && z < m_controller->GetZoneCount(); z++)
        if (m_savedZoneModes[z] >= 0)
            m_controller->SetZoneActiveMode(z, m_savedZoneModes[z]);
    m_taken = false;
    return true;
}

// For devices that only have a per-LED mode, OpenRGB doesn't know their own
// colour; Linux may (see kernelColor).
bool OpenRGBDevice::restoreKernelColor()
{
    if (m_kernelColor < 0)
        return false;
    for (unsigned int i = 0; i < m_controller->GetModeCount(); i++)
        if (!(m_controller->GetModeFlags(i) & MODE_FLAG_HAS_PER_LED_COLOR))
            return false;  // it has lighting of its own to go back to
    const int mode = perLedMode();
    if (mode < 0)
        return false;
    qInfo("[RocketLeagueRGB] giving %s back the colour Linux gave it (%06lX)",
          text(m_controller->GetName()), m_kernelColor);
    m_controller->SetAllColors(toOpenRGB(rl::Rgb(m_kernelColor)));
    setMode(mode);
    m_controller->UpdateLEDs();
    return true;
}

std::vector<rl::Rgb> OpenRGBDevice::colors() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<rl::Rgb> out;
    if (!m_controller)
        return out;
    const unsigned int count = m_controller->GetLEDCount();
    for (unsigned int i = 0; i < count; i++)
        out.push_back(fromOpenRGB(m_controller->GetColor(i)));
    return out;
}

rl::DeviceInfo OpenRGBDevice::describe(RGBControllerInterface* c)
{
    rl::DeviceInfo info;
    if (!c)
        return info;
    info.name = QString::fromStdString(c->GetName());
    info.location = QString::fromStdString(c->GetLocation());
    switch (c->GetDeviceType()) {
    case DEVICE_TYPE_KEYBOARD:
    case DEVICE_TYPE_KEYPAD:
    case DEVICE_TYPE_LAPTOP:
        info.kind = rl::DeviceKind::Keyboard;
        break;
    case DEVICE_TYPE_GAMEPAD:
        info.kind = rl::DeviceKind::Gamepad;
        break;
    default:
        info.kind = rl::DeviceKind::Other;
    }
    for (unsigned int i = 0; i < c->GetLEDCount(); i++)
        info.ledNames << QString::fromStdString(c->GetLEDName(i));
    for (unsigned int z = 0; z < c->GetZoneCount(); z++) {
        rl::ZoneInfo zi;
        zi.name = QString::fromStdString(c->GetZoneName(z));
        zi.type = int(c->GetZoneType(z));
        zi.start = int(c->GetZoneStartIndex(z));
        zi.count = int(c->GetZoneLEDsCount(z));
        const unsigned int* map = c->GetZoneMatrixMapData(z);
        const unsigned int width = c->GetZoneMatrixMapWidth(z);
        const unsigned int height = c->GetZoneMatrixMapHeight(z);
        if (zi.type == ZONE_TYPE_MATRIX && map && width && height) {
            zi.matrixWidth = int(width);
            zi.matrixHeight = int(height);
            zi.matrix.assign(map, map + size_t(width) * height);
        }
        info.zones.push_back(zi);
    }
    return info;
}

std::vector<RGBControllerInterface*> OpenRGBDevice::usable(OpenRGBPluginAPIInterface* api)
{
    std::vector<RGBControllerInterface*> found;
    if (!api)
        return found;
    for (RGBControllerInterface* c : api->GetRGBControllers()) {
        if (!c || c->GetHidden() || c->GetLEDCount() == 0)
            continue;
        bool perLed = false;
        for (unsigned int i = 0; i < c->GetModeCount(); i++)
            perLed = perLed || ((c->GetModeFlags(i) & MODE_FLAG_HAS_PER_LED_COLOR) &&
                                c->GetModeColorMode(i) == MODE_COLORS_PER_LED);
        if (!perLed)
            continue;
        bool twice = false;
        for (RGBControllerInterface* other : found)
            twice = twice ||
                    (other->GetName() == c->GetName() && other->GetLocation() == c->GetLocation());
        if (!twice)
            found.push_back(c);
    }
    return found;
}

QStringList OpenRGBDevice::profilesWith(const QString& profilesDir, RGBControllerInterface* c,
                                        const std::vector<RGBControllerInterface*>& all)
{
    QStringList found;
    if (!c)
        return found;
    for (const Profile& p : readProfiles(profilesDir))
        if (!entryFor(p.controllers, c, twinIndex(c, all)).isEmpty())
            found << p.name;
    found.sort();
    return found;
}

QString OpenRGBDevice::startProfile(OpenRGBPluginAPIInterface* api)
{
    if (!api)
        return {};
    const nlohmann::json settings = api->GetSettings("ProfileManager");
    if (!settings.is_object() || !settings.contains("open_profile"))
        return {};
    const nlohmann::json& open = settings["open_profile"];
    if (!open.is_object() || !open.contains("enabled") || !open.contains("name") ||
        !open["enabled"].is_boolean() || !open["enabled"].get<bool>() || !open["name"].is_string())
        return {};
    return QString::fromStdString(open["name"].get<std::string>());
}

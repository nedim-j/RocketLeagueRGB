#include "OpenRGBDevice.h"

#include "ProfileManager.h"
#include "RGBController.h"
#include "ResourceManagerInterface.h"
#include "SettingsManager.h"

#include <QDebug>
#include <QDir>
#include <QFile>

namespace {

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

}  // namespace

OpenRGBDevice::OpenRGBDevice(RGBController* controller) : m_controller(controller) {}

OpenRGBDevice::~OpenRGBDevice()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_controller && m_addedResetFlag)
        m_controller->flags &= ~unsigned(CONTROLLER_FLAG_RESET_BEFORE_UPDATE);
}

// The controller is gone or replaced: touch nothing of it any more.
void OpenRGBDevice::forgetController()
{
    m_controller = nullptr;
    m_taken = false;
    m_addedResetFlag = false;
}

RGBController* OpenRGBDevice::controller() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_controller;
}

QString OpenRGBDevice::problem() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_problem;
}

void OpenRGBDevice::attach(RGBController* controller)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    forgetController();
    m_controller = controller;
    m_problem.clear();
}

void OpenRGBDevice::setProfile(ResourceManagerInterface* resources, const std::string& profile)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_resources = resources;
    m_profile = profile;
}

void OpenRGBDevice::resend()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_resend = true;
}

void OpenRGBDevice::detachIfGone(ResourceManagerInterface* resources)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_controller || !resources)
        return;
    for (RGBController* c : resources->GetRGBControllers())
        if (c == m_controller)
            return;
    forgetController();
}

void OpenRGBDevice::detach()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    forgetController();
}

// A mode that takes a colour per LED: the current one, "Direct", or any.
int OpenRGBDevice::perLedMode() const
{
    const auto& modes = m_controller->modes;
    const int active = m_controller->active_mode;
    auto perLed = [&](int i) {
        return (modes[i].flags & MODE_FLAG_HAS_PER_LED_COLOR) &&
               modes[i].color_mode == MODE_COLORS_PER_LED;
    };
    if (active >= 0 && active < int(modes.size()) && perLed(active))
        return active;
    for (int i = 0; i < int(modes.size()); i++)
        if (perLed(i) && modes[i].name == "Direct")
            return i;
    for (int i = 0; i < int(modes.size()); i++)
        if (perLed(i))
            return i;
    return -1;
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
        qInfo("[RocketLeagueRGB] sending the mode of %s again", m_controller->name.c_str());
        m_controller->SetMode(m_mode);
    } else if (m_taken && std::chrono::steady_clock::now() - m_takenAt < MODE_AGAIN_FOR) {
        m_controller->SetMode(m_mode);
    } else if (m_taken && m_controller->active_mode != m_mode) {
        // Something else (a profile, the Devices tab) changed the mode: that is
        // the user's lighting now, for later. Take the device back.
        qInfo("[RocketLeagueRGB] mode of %s changed elsewhere, switching back",
              m_controller->name.c_str());
        m_savedMode = m_controller->active_mode;
        m_controller->SetMode(m_mode);
    }
    if (!m_taken) {
        const int mode = perLedMode();
        if (mode < 0) {
            if (m_problem.isEmpty())
                qWarning("[RocketLeagueRGB] %s has no per-key mode", m_controller->name.c_str());
            m_problem = "This device can't be set light by light.";
            return false;
        }
        if (!(m_controller->flags & CONTROLLER_FLAG_RESET_BEFORE_UPDATE)) {
            m_controller->flags |= CONTROLLER_FLAG_RESET_BEFORE_UPDATE;
            m_addedResetFlag = true;
        }
        m_savedMode = m_controller->active_mode;
        m_savedColors = m_controller->colors;
        m_kernelColor = kernelColor(m_controller->location);
        qInfo("[RocketLeagueRGB] taking over %s (%s): mode %d -> %d \"%s\"",
              m_controller->name.c_str(), m_controller->location.c_str(), m_savedMode, mode,
              m_controller->modes[mode].name.c_str());
        // Always: OpenRGB doesn't read the mode from the device, so its idea
        // of the mode can be wrong until a mode was sent once.
        m_controller->SetMode(mode);
        m_mode = mode;
        m_taken = true;
        m_takenAt = std::chrono::steady_clock::now();
    }
    const std::vector<rl::Rgb> colors = paint.expand(int(m_controller->colors.size()));
    for (size_t i = 0; i < colors.size(); i++)
        m_controller->colors[i] = toOpenRGB(colors[i]);
    m_controller->UpdateLEDs();
    m_resend = false;
    m_problem.clear();
    return true;
}

// Like OpenRGB's own "Load Profile", for this device only.
bool OpenRGBDevice::loadProfile()
{
    ProfileManager* profiles = m_resources ? m_resources->GetProfileManager() : nullptr;
    if (!profiles || m_profile.empty())
        return false;
    std::vector<RGBController*> saved = profiles->LoadProfileToList(m_profile, false);
    // The profile can hold the same model twice (OpenRGB lists some keyboards
    // twice): take the entry at the same place in the list.
    std::vector<bool> used(saved.size(), false);
    int before = 0;
    for (RGBController* c : m_resources->GetRGBControllers()) {
        if (c == m_controller)
            break;
        before += c->name == m_controller->name;
    }
    for (size_t i = 0; i < saved.size() && before > 0; i++)
        if (saved[i]->name == m_controller->name) {
            used[i] = true;
            before--;
        }
    const bool loaded =
        profiles->LoadDeviceFromListWithOptions(saved, used, m_controller, false, true);
    for (RGBController* c : saved)
        delete c;
    if (!loaded)
        return false;
    const int mode = m_controller->active_mode;
    if (mode < 0 || mode >= int(m_controller->modes.size()))
        return false;
    m_controller->SetMode(mode);
    if (m_controller->modes[mode].flags & MODE_FLAG_HAS_PER_LED_COLOR)
        m_controller->UpdateLEDs();
    return true;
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
        qInfo("[RocketLeagueRGB] giving %s back its lighting from the profile \"%s\": "
              "mode %d \"%s\"",
              m_controller->name.c_str(), m_profile.c_str(), m_controller->active_mode,
              m_controller->modes[m_controller->active_mode].name.c_str());
        m_taken = false;
        return true;
    }
    if (restoreKernelColor()) {
        m_taken = false;
        return true;
    }
    qInfo("[RocketLeagueRGB] giving %s back its own lighting (mode %d)",
          m_controller->name.c_str(), m_savedMode);
    if (m_savedColors.size() == m_controller->colors.size())
        m_controller->colors = m_savedColors;
    const auto& modes = m_controller->modes;
    if (m_savedMode >= 0 && m_savedMode < int(modes.size())) {
        m_controller->SetMode(m_savedMode);
        if (modes[m_savedMode].flags & MODE_FLAG_HAS_PER_LED_COLOR)
            m_controller->UpdateLEDs();
    }
    m_taken = false;
    return true;
}

// For devices that only have a per-LED mode, OpenRGB doesn't know their own
// colour; Linux may (see kernelColor).
bool OpenRGBDevice::restoreKernelColor()
{
    if (m_kernelColor < 0)
        return false;
    for (const mode& m : m_controller->modes)
        if (!(m.flags & MODE_FLAG_HAS_PER_LED_COLOR))
            return false;  // it has lighting of its own to go back to
    const int mode = perLedMode();
    if (mode < 0)
        return false;
    qInfo("[RocketLeagueRGB] giving %s back the colour Linux gave it (%06lX)",
          m_controller->name.c_str(), m_kernelColor);
    for (RGBColor& c : m_controller->colors)
        c = toOpenRGB(rl::Rgb(m_kernelColor));
    m_controller->SetMode(mode);
    m_controller->UpdateLEDs();
    return true;
}

std::vector<rl::Rgb> OpenRGBDevice::colors() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<rl::Rgb> out;
    if (!m_controller)
        return out;
    for (RGBColor c : m_controller->colors)
        out.push_back(fromOpenRGB(c));
    return out;
}

rl::DeviceInfo OpenRGBDevice::describe(RGBController* c)
{
    rl::DeviceInfo info;
    if (!c)
        return info;
    info.name = QString::fromStdString(c->name);
    info.location = QString::fromStdString(c->location);
    switch (c->type) {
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
    for (const led& l : c->leds)
        info.ledNames << QString::fromStdString(l.name);
    for (const zone& z : c->zones) {
        rl::ZoneInfo zi;
        zi.name = QString::fromStdString(z.name);
        zi.type = z.type;
        zi.start = int(z.start_idx);
        zi.count = int(z.leds_count);
        if (z.type == ZONE_TYPE_MATRIX && z.matrix_map && z.matrix_map->map) {
            zi.matrixWidth = int(z.matrix_map->width);
            zi.matrixHeight = int(z.matrix_map->height);
            zi.matrix.assign(z.matrix_map->map,
                             z.matrix_map->map + size_t(zi.matrixWidth) * zi.matrixHeight);
        }
        info.zones.push_back(zi);
    }
    return info;
}

QString OpenRGBDevice::name(RGBController* c)
{
    return QString::fromStdString(c->name);
}

QString OpenRGBDevice::location(RGBController* c)
{
    return QString::fromStdString(c->location);
}

std::vector<RGBController*> OpenRGBDevice::usable(ResourceManagerInterface* resources)
{
    std::vector<RGBController*> found;
    if (!resources)
        return found;
    for (RGBController* c : resources->GetRGBControllers()) {
        bool perLed = false;
        for (const mode& m : c->modes)
            perLed = perLed || ((m.flags & MODE_FLAG_HAS_PER_LED_COLOR) &&
                                m.color_mode == MODE_COLORS_PER_LED);
        if (!perLed || c->colors.empty())
            continue;
        bool twice = false;
        for (RGBController* other : found)
            twice = twice || (other->name == c->name && other->location == c->location);
        if (!twice)
            found.push_back(c);
    }
    return found;
}

QStringList OpenRGBDevice::profilesWith(ResourceManagerInterface* resources,
                                        RGBController* controller)
{
    QStringList found;
    ProfileManager* profiles = resources ? resources->GetProfileManager() : nullptr;
    if (!profiles || !controller)
        return found;
    for (const std::string& name : profiles->profile_list) {
        bool has = false;
        for (RGBController* c : profiles->LoadProfileToList(name, false)) {
            has = has || (c->name == controller->name && c->type == controller->type);
            delete c;
        }
        if (has)
            found << QString::fromStdString(name);
    }
    return found;
}

QString OpenRGBDevice::startProfile(ResourceManagerInterface* resources)
{
    SettingsManager* settings = resources ? resources->GetSettingsManager() : nullptr;
    if (!settings)
        return {};
    const json start = settings->GetSettings("AutoStart");
    if (!start.is_object() || !start.contains("setprofile") || !start.contains("profile"))
        return {};
    if (!start["setprofile"].is_boolean() || !start["setprofile"].get<bool>() ||
        !start["profile"].is_string())
        return {};
    return QString::fromStdString(start["profile"].get<std::string>());
}

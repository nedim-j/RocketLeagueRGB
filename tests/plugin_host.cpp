// Loads the built plugin the way OpenRGB does, with a fake keyboard and a fake
// game, and checks what it does to the keyboard. Also saves pictures of the tab.
//
//   plugin_host <plugin .so> <output directory for pictures>
#include "LogManager.h"
#include "OpenRGBPluginInterface.h"
#include "RGBController.h"
#include "ResourceManagerCallback.h"
#include "StringUtils.h"

#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QPluginLoader>
#include <QPushButton>
#include <QRadioButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <atomic>
#include <cstdio>

// OpenRGB's device class logs through LogManager and trims names with
// StringUtils. Small stand-ins keep the rest of OpenRGB out of the test.
LogManager* LogManager::get()
{
    alignas(LogManager) static unsigned char storage[sizeof(LogManager)];
    return reinterpret_cast<LogManager*>(storage);
}
void LogManager::LogEntry(const char*, int, unsigned int, const char*, ...) {}
const std::string StringUtils::remove_null_terminating_chars(std::string input)
{
    while (!input.empty() && input.back() == '\0')
        input.pop_back();
    return input;
}

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    failures += !ok;
}

const unsigned NA = 0xFFFFFFFF;
unsigned cherryMap[6][21] = {
    {0, NA, 12, 18, 24, 30, 36, 42, 48, 54, 60, 66, 72, 78, 84, 90, 96, 102, 108, 114, 120},
    {1, 7, 13, 19, 25, 31, 37, 43, 49, 55, 61, 67, 73, 79, 85, 91, 97, 103, 109, 115, 121},
    {2, 8, 14, 20, 26, 32, 38, 44, 50, 56, 62, 68, 74, 80, 86, 92, 98, 104, 110, 116, NA},
    {3, 9, 15, 21, 27, 33, 39, 45, 51, 57, 63, 69, 75, 81, NA, NA, NA, 105, 111, 117, 122},
    {4, 10, 16, 22, 28, 34, 40, 46, 52, 58, 64, 70, NA, 82, NA, 94, NA, 106, 112, 118, NA},
    {5, 11, 17, NA, NA, NA, 41, NA, NA, NA, 65, 71, 77, 83, 89, 95, 101, 113, NA, 119, 124},
};

const unsigned CUSTOM_FLAGS = MODE_FLAG_HAS_PER_LED_COLOR | MODE_FLAG_AUTOMATIC_SAVE;
const unsigned WAVE_FLAGS = MODE_FLAG_HAS_SPEED | MODE_FLAG_HAS_MODE_SPECIFIC_COLOR;

// Behaves like OpenRGB's Cherry driver, without a keyboard.
class FakeCherry : public RGBController {
public:
    std::atomic<int> ledWrites{0};
    std::atomic<int> modeWrites{0};

    explicit FakeCherry(int startMode = 1)
    {
        name = "Cherry Keyboard MX BOARD 3.0S FL RGB";
        vendor = "Cherry";
        type = DEVICE_TYPE_KEYBOARD;
        location = "HID: /dev/hidraw9";
        mode custom;
        custom.name = "Custom";
        custom.flags = CUSTOM_FLAGS;
        custom.color_mode = MODE_COLORS_PER_LED;
        modes.push_back(custom);
        mode wave;
        wave.name = "Wave";
        wave.flags = WAVE_FLAGS;
        wave.color_mode = MODE_COLORS_MODE_SPECIFIC;
        wave.colors.resize(1);
        modes.push_back(wave);
        active_mode = startMode;  // 1: the user's own lighting, a wave
        zone z;
        z.name = "Keyboard";
        z.type = ZONE_TYPE_MATRIX;
        z.leds_min = z.leds_max = z.leds_count = 126;
        z.matrix_map.Set(6, 21, &cherryMap[0][0]);
        zones.push_back(z);
        for (int i = 0; i < 126; i++) {
            led l;
            l.name = "Keyboard LED " + std::to_string(i);
            l.value = unsigned(i);
            leds.push_back(l);
        }
        SetupColors();
        for (RGBColor& c : colors)
            c = ToRGBColor(10, 20, 30);
    }
    ~FakeCherry() override { Shutdown(); }

protected:
    void DeviceUpdateLEDs() override { ledWrites++; }
    void DeviceUpdateZoneLEDs(int) override { ledWrites++; }
    void DeviceUpdateSingleLED(int) override { ledWrites++; }
    void DeviceUpdateMode() override { modeWrites++; }
    void DeviceSaveMode() override {}
};

// A device with a few lights and only a per-LED mode, like a game
// controller's light bar or a mainboard.
class FakeLights : public RGBController {
public:
    std::atomic<int> ledWrites{0};

    FakeLights(const std::string& n, device_type t, const std::string& where, int count)
    {
        name = n;
        type = t;
        location = where;
        mode direct;
        direct.name = "Direct";
        direct.flags = MODE_FLAG_HAS_PER_LED_COLOR;
        direct.color_mode = MODE_COLORS_PER_LED;
        modes.push_back(direct);
        zone z;
        z.name = "Lights";
        z.type = ZONE_TYPE_SINGLE;
        z.leds_min = z.leds_max = z.leds_count = unsigned(count);
        zones.push_back(z);
        for (int i = 0; i < count; i++) {
            led l;
            l.name = "Light " + std::to_string(i);
            l.value = unsigned(i);
            leds.push_back(l);
        }
        SetupColors();
    }
    ~FakeLights() override { Shutdown(); }

protected:
    void DeviceUpdateLEDs() override { ledWrites++; }
    void DeviceUpdateZoneLEDs(int) override { ledWrites++; }
    void DeviceUpdateSingleLED(int) override { ledWrites++; }
    void DeviceUpdateMode() override {}
    void DeviceSaveMode() override {}
};

// What OpenRGB 1.1 hands a plugin. Only the parts the plugin uses do anything.
class FakeAPI : public OpenRGBPluginAPIInterface {
public:
    std::vector<RGBControllerInterface*> controllers;
    unsigned int percent = 100;
    filesystem::path config;
    nlohmann::json profileSettings = nlohmann::json::object();
    std::atomic<int> logLines{0};
    OpenRGBPluginInterface* plugin = nullptr;

    void LogEntry(const char*, int, unsigned int, const char* fmt, ...) override
    {
        if (std::string(fmt) == "%s")
            logLines++;
    }
    RGBControllerInterface* CreateVirtualRGBController(RGBController_Setup*) override { return nullptr; }
    void DeleteVirtualRGBController(RGBControllerInterface*) override {}
    void RegisterVirtualRGBController(RGBControllerInterface*) override {}
    void RegisterVirtualRGBControllerInThread(RGBControllerInterface*) override {}
    void UnregisterVirtualRGBController(RGBControllerInterface*) override {}
    void UpdateVirtualRGBController(RGBControllerInterface*, RGBController_Setup*) override {}
    void UnregisterVirtualRGBControllerInThread(RGBControllerInterface*) override {}
    void ClearActiveProfile() override {}
    std::vector<std::string> GetProfileList() override { return {}; }
    bool LoadProfile(std::string) override { return false; }
    bool SaveProfileFromPlugin(std::string, std::string, nlohmann::json) override { return false; }
    filesystem::path GetConfigurationDirectory() override { return config; }
    bool GetDetectionEnabled() override { return true; }
    unsigned int GetDetectionPercent() override { return percent; }
    std::string GetDetectionString() override { return {}; }
    void RescanDevices() override {}
    void WaitForDetection() override {}
    std::vector<RGBControllerInterface*> GetRGBControllers() override { return controllers; }
    nlohmann::json GetDeviceDescriptionJSON(RGBControllerInterface*) override { return {}; }
    nlohmann::json GetLEDDescriptionJSON(led) override { return {}; }
    nlohmann::json GetMatrixMapDescriptionJSON(matrix_map_type) override { return {}; }
    nlohmann::json GetModeDescriptionJSON(mode) override { return {}; }
    nlohmann::json GetSegmentDescriptionJSON(segment) override { return {}; }
    nlohmann::json GetZoneDescriptionJSON(zone) override { return {}; }
    RGBControllerInterface* SetDeviceDescriptionJSON(nlohmann::json) override { return nullptr; }
    led SetLEDDescriptionJSON(nlohmann::json) override { return {}; }
    matrix_map_type SetMatrixMapDescriptionJSON(nlohmann::json) override { return {}; }
    mode SetModeDescriptionJSON(nlohmann::json) override { return {}; }
    segment SetSegmentDescriptionJSON(nlohmann::json) override { return {}; }
    zone SetZoneDescriptionJSON(nlohmann::json) override { return {}; }
    bool CompareControllers(RGBControllerInterface*, RGBControllerInterface*) override { return false; }
    std::string DeviceTypeToString(device_type) override { return {}; }
    bool SetModeValuesFromMode(mode&, mode&) override { return false; }
    nlohmann::json GetSettings(std::string key) override
    {
        return key == "ProfileManager" ? profileSettings : nlohmann::json::object();
    }
    void SaveSettings() override {}
    void SetSettings(std::string, nlohmann::json) override {}

    void EndDetection()
    {
        percent = 100;
        plugin->ResourceManagerUpdated(RESOURCEMANAGER_UPDATE_REASON_DETECTION_COMPLETE);
    }
    // Like OpenRGB: the list is emptied and announced before the old devices
    // are deleted, then the new ones come.
    void Rescan(std::vector<RGBControllerInterface*> next)
    {
        percent = 0;
        plugin->ResourceManagerUpdated(RESOURCEMANAGER_UPDATE_REASON_DETECTION_STARTED);
        std::vector<RGBControllerInterface*> old = std::move(controllers);
        controllers.clear();
        plugin->ResourceManagerUpdated(RESOURCEMANAGER_UPDATE_REASON_DEVICE_LIST_UPDATED);
        for (RGBControllerInterface* c : old)
            delete static_cast<RGBController*>(c);
        controllers = std::move(next);
        plugin->ResourceManagerUpdated(RESOURCEMANAGER_UPDATE_REASON_DEVICE_LIST_UPDATED);
        EndDetection();
    }
};

// An OpenRGB profile with the keyboard in its wave, in a dim colour.
void writeProfile(const QString& dir)
{
    auto modeJson = [](const char* name, unsigned flags, unsigned colorMode, QJsonArray colors) {
        return QJsonObject{{"name", name},        {"flags", double(flags)},
                           {"speed_min", 0},      {"speed_max", 0},
                           {"brightness_min", 0}, {"brightness_max", 0},
                           {"colors_min", 0},     {"colors_max", 0},
                           {"speed", 0},          {"brightness", 0},
                           {"direction", 0},      {"color_mode", double(colorMode)},
                           {"colors", colors}};
    };
    QJsonArray colors;
    for (int i = 0; i < 126; i++)
        colors.append(double(ToRGBColor(1, 2, 3)));
    const QJsonObject keyboard{
        {"name", "Cherry Keyboard MX BOARD 3.0S FL RGB"},
        {"description", ""},
        {"version", ""},
        {"serial", ""},
        {"location", "HID: /dev/hidraw3"},  // another number than now: still the same keyboard
        {"type", double(DEVICE_TYPE_KEYBOARD)},
        {"flags", 0},
        {"active_mode", 1},
        {"colors", colors},
        {"modes", QJsonArray{modeJson("Custom", CUSTOM_FLAGS, MODE_COLORS_PER_LED, {}),
                             modeJson("Wave", WAVE_FLAGS, MODE_COLORS_MODE_SPECIFIC,
                                      {double(ToRGBColor(0, 0, 255))})}},
        {"zones", QJsonArray{QJsonObject{{"name", "Keyboard"}, {"modes", QJsonArray{}}}}},
    };
    QDir().mkpath(dir);
    QFile f(dir + "/Evening.json");
    check(f.open(QIODevice::WriteOnly), "profile written");
    f.write(QJsonDocument(QJsonObject{{"profile_name", "Evening"},
                                      {"controllers", QJsonArray{keyboard}}})
                .toJson());
}

QByteArray frame(const QByteArray& payload)
{
    QByteArray out;
    out.append(char(0x81));
    const int n = payload.size();
    if (n < 126) {
        out.append(char(n));
    } else {
        out.append(char(126));
        out.append(char(n >> 8));
        out.append(char(n & 0xFF));
    }
    return out + payload;
}

// Plays the start of the recorded match over WebSocket, like the game.
class FakeGame : public QTcpServer {
public:
    explicit FakeGame(const QString& recording)
    {
        QFile f(recording);
        if (!f.open(QIODevice::ReadOnly))
            return;
        for (const QByteArray& line : f.readAll().split('\n'))
            if (!line.trimmed().isEmpty())
                m_lines << line;
        listen(QHostAddress::LocalHost, 0);
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket* s = nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [this, s] {
                const QByteArray request = s->readAll();
                QByteArray key;
                for (const QByteArray& line : request.split('\n'))
                    if (line.toLower().startsWith("sec-websocket-key:"))
                        key = line.mid(line.indexOf(':') + 1).trimmed();
                const QByteArray accept =
                    QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11",
                                             QCryptographicHash::Sha1)
                        .toBase64();
                s->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                         "Connection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n\r\n");
                m_socket = s;
            });
        });
    }
    // Sends the lines up to the first one with this event (inclusive).
    void sendUntil(const char* event, int count = 1)
    {
        while (m_socket && m_next < m_lines.size()) {
            const QByteArray line = m_lines[m_next++];
            m_socket->write(frame(line));
            if (line.contains(QByteArray("\"Event\":\"") + event + "\"") && --count == 0)
                break;
        }
    }
    bool connected() const { return m_socket != nullptr; }

private:
    QList<QByteArray> m_lines;
    int m_next = 0;
    QTcpSocket* m_socket = nullptr;
};

// 0xRRGGBB as OpenRGB stores it, 0x00BBGGRR. Spelled out byte by byte on
// purpose: the plugin once got this wrong through OpenRGB's ToRGBColor macro.
RGBColor rgb(unsigned c)
{
    const unsigned char r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    return RGBColor(b) << 16 | RGBColor(g) << 8 | RGBColor(r);
}

void wait(int ms)
{
    QTest::qWait(ms);
}

template <typename F>
void waitFor(F done, int ms)
{
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < ms)
        QTest::qWait(20);
}

void snapshot(QWidget* w, const QString& path)
{
    w->grab().save(path);
    std::printf("picture: %s\n", qPrintable(path));
}

}  // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    if (argc < 3) {
        std::fprintf(stderr, "usage: plugin_host <plugin> <picture directory>\n");
        return 2;
    }
    const QString pictures = argv[2];
    QDir().mkpath(pictures);
    QTemporaryDir config;
    FakeGame game(QStringLiteral(RLRGB_TEST_DATA) + "/bot_match.jsonl");

    QDir().mkpath(config.path() + "/plugins/settings");
    QFile settings(config.path() + "/plugins/settings/RocketLeagueRGB.json");
    check(settings.open(QIODevice::WriteOnly), "settings written");
    settings.write(QString(R"({"player": {"primary_id": "Steam|76561190000000001|0"},
                               "game": {"web_port": %1, "tcp_port": 0}})")
                       .arg(game.serverPort())
                       .toUtf8());
    settings.close();

    writeProfile(config.path() + "/profiles");

    FakeAPI api;
    api.config = config.path().toStdString();
    api.profileSettings = {{"open_profile", {{"enabled", true}, {"name", "Evening"}}}};
    auto* keyboard = new FakeCherry;
    auto* twin = new FakeCherry;  // some OpenRGB versions list this keyboard twice
    auto* pad = new FakeLights("Sony DualShock 4", DEVICE_TYPE_GAMEPAD, "HID: /dev/hidraw98", 1);
    auto* board = new FakeLights("Mainboard", DEVICE_TYPE_MOTHERBOARD, "I2C: 1", 4);
    api.controllers = {keyboard, twin, pad, board};

    QPluginLoader loader(argv[1]);
    {
        // OpenRGB reads these before it loads the plugin, and skips it without them.
        const QJsonObject meta = loader.metaData().value("MetaData").toObject();
        check(meta.value("OpenRGBPluginAPIVersion").toInt() == OPENRGB_PLUGIN_API_VERSION &&
                  meta.contains("Id") && meta.contains("Name") && meta.contains("VersionStr"),
              "metadata OpenRGB reads first");
    }
    QObject* instance = loader.instance();
    check(instance != nullptr, "the plugin loads");
    if (!instance) {
        std::printf("%s\n", qPrintable(loader.errorString()));
        return 1;
    }
    auto* plugin = qobject_cast<OpenRGBPluginInterface*>(instance);
    check(plugin && plugin->GetPluginAPIVersion() == OPENRGB_PLUGIN_API_VERSION,
          "API version 5");
    if (!plugin)
        return 1;
    api.plugin = plugin;
    const OpenRGBPluginInfo info = plugin->GetPluginInfo();
    check(info.Label == "Rocket League" && info.Location == OPENRGB_PLUGIN_LOCATION_TOP,
          "a top-level \"Rocket League\" tab");

    api.percent = 40;  // OpenRGB is still looking for devices
    plugin->Load(&api);
    QWidget* tab = plugin->GetWidget();
    QMenu* menu = plugin->GetTrayMenu();
    check(tab && menu && !menu->actions().isEmpty(), "tab and tray menu");
    tab->resize(1000, 720);
    tab->show();
    wait(300);
    check(keyboard->modeWrites == 0 && keyboard->ledWrites == 0,
          "waits until OpenRGB has found all devices");
    api.EndDetection();
    wait(300);
    check(keyboard->GetActiveMode() == 1 && keyboard->ledWrites == 0,
          "keyboard untouched before a match");
    check(api.logLines > 0, "log lines go to OpenRGB's log");
    snapshot(tab, pictures + "/1-before-match.png");

    waitFor([&] { return game.connected(); }, 5000);
    check(game.connected(), "connects to the game");
    game.sendUntil("UpdateState", 3);
    waitFor([&] { return keyboard->GetActiveMode() == 0; }, 3000);
    wait(300);
    check(keyboard->GetActiveMode() == 0, "switches the keyboard to per-key colours");
    check(keyboard->GetColor(100) == rgb(0xFF5000), "orange team colour");
    check(rgb(0x0040FF) == 0xFF4000 && keyboard->GetColor(100) == 0x0050FF,
          "colours in OpenRGB's byte order");
    check(keyboard->GetColor(12) == rgb(0xFFFF00) && keyboard->GetColor(30) == rgb(0xFFFF00) &&
              keyboard->GetColor(36) == rgb(0x000000) && keyboard->GetColor(78) == rgb(0x000000),
          "boost bar at 33: F1 to F4 of F1 to F12");
    check(keyboard->GetColor(19) == rgb(0x0040FF) && keyboard->GetColor(117) == rgb(0xFF5000),
          "score 3 : 6 on the number row and the numpad");
    check(twin->ledWrites == 0 && twin->GetActiveMode() == 1, "the twin entry is left alone");
    check(pad->ledWrites > 0 && pad->GetColor(0) != 0, "the game controller lights up too");
    check(board->ledWrites == 0, "other devices are left alone until switched on");
    wait(1000);
    check(keyboard->modeWrites >= 2,
          "the mode goes again shortly after a change, in case OpenRGB dropped it");
    {
        int controllers = 0;
        for (QCheckBox* box : tab->findChildren<QCheckBox*>())
            controllers += box->text().endsWith("(game controller)") && box->isChecked();
        check(controllers == 1, "the controller is ticked in the device list");
    }
    {
        // Finding the twin can reset the keyboard: all is sent again after detection.
        const int modes = keyboard->modeWrites, leds = keyboard->ledWrites;
        api.EndDetection();
        wait(500);
        check(keyboard->modeWrites > modes && keyboard->ledWrites > leds,
              "sends mode and colours again after device detection");
    }
    snapshot(tab, pictures + "/2-match.png");

    game.sendUntil("CrossbarHit");
    wait(700);
    snapshot(tab, pictures + "/3-crossbar.png");
    wait(2500);

    // Preview the score from the tab.
    QList<QPushButton*> previews;
    for (QPushButton* b : tab->findChildren<QPushButton*>())
        if (b->text() == "Preview")
            previews << b;
    check(previews.size() == 13, "a preview button per effect");
    if (previews.size() == 13) {
        previews[7]->click();  // crossbar
        wait(1200);
        snapshot(tab, pictures + "/4-preview-crossbar.png");
        previews[7]->click();  // stop
        wait(300);
    }
    check(keyboard->GetColor(100) == rgb(0xFF5000), "back to the match after the preview");
    for (QCheckBox* box : tab->findChildren<QCheckBox*>())
        if (box->text().startsWith("Advanced"))
            box->setChecked(true);
    wait(100);
    snapshot(tab, pictures + "/5-advanced.png");

    // Settings for the controller alone: choose it above its picture.
    for (QRadioButton* radio : tab->findChildren<QRadioButton*>())
        if (radio->text() == "Sony DualShock 4")
            radio->setChecked(true);
    wait(100);
    {
        bool scoreHidden = false, goalsOff = false;
        for (QCheckBox* box : tab->findChildren<QCheckBox*>()) {
            if (box->text() == "Score")
                scoreHidden = !box->isVisibleTo(tab);
            if (box->text() == "Goals") {
                box->setChecked(false);
                goalsOff = true;
            }
        }
        check(scoreHidden, "no score settings for the controller");
        QFile saved(config.path() + "/plugins/settings/RocketLeagueRGB.json");
        check(saved.open(QIODevice::ReadOnly), "settings saved");
        const QJsonObject devices =
            QJsonDocument::fromJson(saved.readAll()).object().value("devices").toObject();
        bool padOff = false, keyboardOff = false;
        for (auto it = devices.begin(); it != devices.end(); ++it) {
            const bool off = it.value().toObject().value("effects").toObject().value("goal") ==
                             QJsonValue(false);
            (it.key().startsWith("Sony") ? padOff : keyboardOff) |= off;
        }
        check(goalsOff && padOff && !keyboardOff, "goals off on the controller only");
    }
    snapshot(tab, pictures + "/6-controller.png");

    // Off in the tray menu: the keyboard gets OpenRGB's start profile, the
    // controller (not in the profile) what it showed before.
    const int writes = keyboard->ledWrites;
    menu->actions()[0]->trigger();
    wait(300);
    check(keyboard->GetActiveMode() == 1 && keyboard->GetColor(100) == ToRGBColor(1, 2, 3) &&
              keyboard->GetModeColor(1, 0) == ToRGBColor(0, 0, 255),
          "tray switch off gives the keyboard its part of the start profile");
    check(pad->GetColor(0) == 0, "and the controller what it showed before");
    game.sendUntil("UpdateState", 5);
    wait(500);
    check(keyboard->GetActiveMode() == 1 && keyboard->ledWrites == writes,
          "nothing is written while off");
    menu->actions()[0]->trigger();
    wait(500);
    check(keyboard->GetActiveMode() == 0, "on again: the match is back");

    // OpenRGB rescans: the old controllers go away, new ones come.
    wait(3000);  // let the goal flashes end
    auto* reborn = new FakeCherry(0);  // OpenRGB's default; the keyboard may run something else
    keyboard = nullptr;
    twin = nullptr;
    pad = nullptr;
    board = nullptr;
    api.Rescan({reborn});
    wait(600);
    check(reborn->GetActiveMode() == 0 && reborn->GetColor(100) == rgb(0xFF5000),
          "follows the keyboard through a rescan");
    check(reborn->modeWrites >= 1, "sends the per-key mode even if OpenRGB thinks it is set");

    plugin->Unload();
    wait(300);
    check(reborn->GetActiveMode() == 1 && reborn->GetColor(100) == ToRGBColor(1, 2, 3),
          "unloading gives the keyboard back its profile");
    check(loader.unload(), "the library unloads");
    delete reborn;
    std::printf("%s\n", failures ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
    return failures ? 1 : 0;
}

// Everything the plugin does, without its window and without OpenRGB:
// game connection, effects on several devices, previews, setup and undo.
#pragma once

#include "Effects.h"
#include "Engine.h"
#include "GameSetup.h"
#include "Player.h"
#include "Settings.h"
#include "StatsClient.h"

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QTimer>
#include <functional>
#include <memory>

namespace rl {

// A device to draw on.
class Device {
public:
    virtual ~Device() = default;
    // Takes the device over the first time, remembering the user's lighting.
    virtual bool show(const Paint& paint) = 0;
    // Puts the user's own lighting back, if it was taken over.
    virtual bool restore() = 0;
};

// A device OpenRGB offers, whether the plugin uses it or not.
struct AvailableDevice {
    Device* device = nullptr;
    DeviceInfo info;
    QString id() const { return deviceId(info); }
};

struct SeenPlayer {
    QString name;
    QString primaryId;
    int team = -1;
    bool operator==(const SeenPlayer& o) const
    {
        return name == o.name && primaryId == o.primaryId && team == o.team;
    }
};

class App : public QObject {
    Q_OBJECT
public:
    static constexpr double GAMEPAD_REPEAT_SECONDS = 5.0;

    explicit App(const QString& settingsPath, QObject* parent = nullptr);
    ~App() override;

    void start();  // connects to the game
    void shutdown();  // the user's own lighting back, connection closed

    // All devices OpenRGB offers now. The plugin draws on those that are on.
    void setDevices(const std::vector<AvailableDevice>& devices);
    const std::vector<AvailableDevice>& devices() const { return m_devices; }
    // A device's settings: stored ones, or the defaults for this device.
    DeviceSettings deviceSettings(const QString& id) const;
    void changeDevice(const QString& id, const std::function<void(DeviceSettings&)>& change);
    // The effect settings a device uses: its own on top of the shared ones.
    // Empty id: the shared ones.
    EngineConfig effectSettings(const QString& id) const;
    // The devices drawn on, by id. Empty: none (a stand-in keyboard is drawn).
    QStringList inUse() const;
    bool hasDevice() const { return !inUse().isEmpty(); }
    // The layout and what is shown on a device in use (empty id: the first).
    const Layout& layout(const QString& id = {}) const;
    // Nothing means the user's own lighting.
    const std::optional<Paint>& displayed(const QString& id = {}) const;
    // Something else reset the devices (e.g. device detection): write it all again.
    void redraw();

    bool effectsOn() const { return m_settings.effectsOn; }
    void setEffectsOn(bool on);

    const Settings& settings() const { return m_settings; }
    void changeSettings(const std::function<void(Settings&)>& change);
    QString settingsError() const { return m_settingsError; }

    bool gameConnected() const { return m_client.receiving(); }
    bool playerFound() const { return m_state.team() >= 0; }
    int team() const { return m_state.team(); }
    const QList<SeenPlayer>& players() const { return m_players; }
    void choosePlayer(const SeenPlayer& player);

    game::Result setUp();
    game::Result undo();
    QString gameFile() const;  // the file setup changes, or empty
    // The game was found, but its file has the Stats API off (never set up,
    // or reset by a game update).
    bool statsApiOff() const;
    // How the game is found and whether it runs; tests use their own.
    void setGameChecks(std::function<QString()> find, std::function<bool()> running);

    void preview(const QString& effect);
    void stopPreview();
    QString previewing() const { return m_previewEffect; }

    // For tests: feed a message as if it came from the game.
    void feed(const QString& event, const QJsonObject& data);

signals:
    void statusChanged();
    void playersChanged();
    void displayChanged();
    void settingsChanged();
    void devicesChanged();
    void previewChanged();
    void effectStarted(const QString& name);

private:
    std::function<QString()> m_findGame = [] { return game::findSettings(); };
    std::function<bool()> m_gameRunning = [] { return game::running(); };
    // One device in use, with its own engine and player.
    struct Output {
        QString id;  // empty: the stand-in when no device is in use
        Device* device = nullptr;
        DeviceInfo info;
        Layout layout;
        DeviceSettings settings;
        std::unique_ptr<Engine> engine;
        std::unique_ptr<Player> live;
        std::optional<Paint> liveShown;
        std::unique_ptr<Engine> previewEngine;
        std::unique_ptr<Player> previewPlayer;
        std::optional<Paint> display;
    };

    void onLost();
    void apply(Output& out, const std::vector<Action>& actions);
    void reconfigure();
    void updateOutputs();
    std::unique_ptr<Output> makeOutput(const QString& id, Device* device, const DeviceInfo& info,
                                       const DeviceSettings& settings);
    void dropOutput(Output& out);
    const Output* output(const QString& id) const;
    DeviceSettings defaultsFor(const AvailableDevice& device) const;
    void rememberPlayers(const QJsonObject& data);
    void chooseCameraPlayer(const QJsonObject& data);
    bool liveSink(Output& out, const Paint* paint);
    bool previewSink(Output& out, const Paint* paint);
    void runPreview();
    void endPreview(bool handBack);
    void setDisplay(Output& out, const std::optional<Paint>& paint);
    void save();
    double now() const { return m_clock.nsecsElapsed() / 1e9; }

    QString m_settingsPath;
    Settings m_settings;
    QString m_settingsError;
    std::vector<AvailableDevice> m_devices;

    StatsClient m_client;
    QElapsedTimer m_clock;
    // Follows the match on a stand-in keyboard: the status, and the starting
    // point for a device switched on during a match.
    Engine m_state;
    std::vector<std::unique_ptr<Output>> m_outputs;  // never empty
    QList<SeenPlayer> m_players;

    Preview m_previewScript;
    size_t m_previewNext = 0;
    QElapsedTimer m_previewClock;
    QTimer m_previewTimer;
    QString m_previewEffect;
};

}  // namespace rl

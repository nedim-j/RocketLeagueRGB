// Everything the plugin does, without its window and without OpenRGB:
// game connection, effects, previews, setup and undo.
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

// A keyboard to draw on.
class Device {
public:
    virtual ~Device() = default;
    // Takes the keyboard over the first time, remembering the user's lighting.
    virtual bool show(const Paint& paint) = 0;
    // Puts the user's own lighting back, if it was taken over.
    virtual bool restore() = 0;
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
    explicit App(const QString& settingsPath, QObject* parent = nullptr);
    ~App() override;

    void start();  // connects to the game
    void shutdown();  // the user's own lighting back, connection closed

    // nullptr: no keyboard; previews still show in the window.
    void setDevice(Device* device, const DeviceInfo& info);
    Device* device() const { return m_device; }
    const Layout& layout() const { return m_layout; }

    // Something else reset the keyboard (e.g. device detection): write it all again.
    void redraw();

    bool effectsOn() const { return m_settings.effectsOn; }
    void setEffectsOn(bool on);

    const Settings& settings() const { return m_settings; }
    void changeSettings(const std::function<void(Settings&)>& change);
    QString settingsError() const { return m_settingsError; }

    bool gameConnected() const { return m_client.receiving(); }
    bool playerFound() const { return m_engine->team() >= 0; }
    int team() const { return m_engine->team(); }
    const QList<SeenPlayer>& players() const { return m_players; }
    void choosePlayer(const SeenPlayer& player);

    game::Result setUp();
    game::Result undo();
    QString gameFile() const;  // the file setup changes, or empty

    void preview(const QString& effect);
    void stopPreview();
    QString previewing() const { return m_previewEffect; }

    // What the keyboard shows now; nothing means the user's own lighting.
    const std::optional<Paint>& displayed() const { return m_display; }

    // For tests: feed a message as if it came from the game.
    void feed(const QString& event, const QJsonObject& data);

signals:
    void statusChanged();
    void playersChanged();
    void displayChanged();
    void settingsChanged();
    void previewChanged();
    void effectStarted(const QString& name);

private:
    void onLost();
    void apply(const std::vector<Action>& actions);
    void reconfigure();
    void rememberPlayers(const QJsonObject& data);
    bool liveSink(const Paint* paint);
    bool previewSink(const Paint* paint);
    void runPreview();
    void endPreview(bool handBack);
    void setDisplay(const std::optional<Paint>& paint);
    void save();
    double now() const { return m_clock.nsecsElapsed() / 1e9; }

    QString m_settingsPath;
    Settings m_settings;
    QString m_settingsError;
    Layout m_layout;
    Device* m_device = nullptr;

    StatsClient m_client;
    QElapsedTimer m_clock;
    std::unique_ptr<Engine> m_engine;
    Player m_live;
    std::optional<Paint> m_liveShown;
    QList<SeenPlayer> m_players;

    std::unique_ptr<Engine> m_previewEngine;
    Player m_previewPlayer;
    Preview m_previewScript;
    size_t m_previewNext = 0;
    QElapsedTimer m_previewClock;
    QTimer m_previewTimer;
    QString m_previewEffect;

    std::optional<Paint> m_display;
};

}  // namespace rl

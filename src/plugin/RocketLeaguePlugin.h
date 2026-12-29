// The OpenRGB plugin: a "Rocket League" tab and an on/off switch in the tray menu.
#pragma once

#include "OpenRGBPluginInterface.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <memory>
#include <mutex>
#include <vector>

namespace rl {
class App;
}
class OpenRGBDevice;
class RocketLeagueTab;
class QAction;

class RocketLeaguePlugin : public QObject, public OpenRGBPluginInterface {
    Q_OBJECT
    // OpenRGB reads RocketLeagueRGB.json (made by CMake) before loading the plugin.
    Q_PLUGIN_METADATA(IID OpenRGBPluginInterface_IID FILE "RocketLeagueRGB.json")
    Q_INTERFACES(OpenRGBPluginInterface)

public:
    RocketLeaguePlugin();
    ~RocketLeaguePlugin() override;

    OpenRGBPluginInfo GetPluginInfo() override;
    unsigned int GetPluginAPIVersion() override;
    void Load(OpenRGBPluginAPIInterface* api) override;
    QWidget* GetWidget() override;
    QMenu* GetTrayMenu() override;
    void Unload() override;
    void OnProfileAboutToLoad() override {}
    void OnProfileLoad(nlohmann::json) override {}
    nlohmann::json OnProfileSave() override { return {}; }
    unsigned char* OnSDKCommand(unsigned int, unsigned char*, unsigned int* size) override;
    // From OpenRGB, on any thread.
    void ProfileManagerUpdated(unsigned int reason) override;
    void ResourceManagerUpdated(unsigned int reason) override;
    void SettingsManagerUpdated(unsigned int reason) override;

private:
    void refreshDevices();
    void refreshProfile();
    void refreshProblems();
    void afterDetection();
    OpenRGBDevice* deviceById(const QString& id) const;
    void syncMenu();

    OpenRGBPluginAPIInterface* m_api = nullptr;
    std::unique_ptr<rl::App> m_app;
    // One per device OpenRGB can set light by light. Callbacks from other
    // threads go through the list too, hence the lock.
    mutable std::mutex m_devicesMutex;
    std::vector<std::unique_ptr<OpenRGBDevice>> m_devices;
    QTimer m_settle;  // see OpenRGBDevice::settle()
    QPointer<RocketLeagueTab> m_tab;
    QMenu* m_menu = nullptr;
    QAction* m_toggle = nullptr;
    QHash<QString, QString> m_profiles;  // per device, for the log
};

// The OpenRGB plugin: a "Rocket League" tab and an on/off switch in the tray menu.
#pragma once

#include "OpenRGBPluginInterface.h"

#include <QObject>
#include <QPointer>
#include <QHash>
#include <QString>
#include <memory>
#include <mutex>
#include <vector>

namespace rl {
class App;
}
class OpenRGBDevice;
class RocketLeagueTab;
class RGBController;
class QAction;

class RocketLeaguePlugin : public QObject, public OpenRGBPluginInterface {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID OpenRGBPluginInterface_IID)
    Q_INTERFACES(OpenRGBPluginInterface)

public:
    RocketLeaguePlugin();
    ~RocketLeaguePlugin() override;

    OpenRGBPluginInfo GetPluginInfo() override;
    unsigned int GetPluginAPIVersion() override;
    void Load(ResourceManagerInterface* resources) override;
    QWidget* GetWidget() override;
    QMenu* GetTrayMenu() override;
    void Unload() override;

private:
    static void onDetectionStart(void* self);
    static void onDeviceListChanged(void* self);
    static void onDetectionEnd(void* self);

    void refreshDevices();
    void refreshProfile();
    void refreshProblems();
    OpenRGBDevice* deviceById(const QString& id) const;
    void syncMenu();

    ResourceManagerInterface* m_resources = nullptr;
    std::unique_ptr<rl::App> m_app;
    // One per device OpenRGB can set light by light. Callbacks from other
    // threads go through the list too, hence the lock.
    mutable std::mutex m_devicesMutex;
    std::vector<std::unique_ptr<OpenRGBDevice>> m_devices;
    QPointer<RocketLeagueTab> m_tab;
    QMenu* m_menu = nullptr;
    QAction* m_toggle = nullptr;
    QHash<QString, QString> m_profiles;  // per device, for the log
};

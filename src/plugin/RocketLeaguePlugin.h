// The OpenRGB plugin: a "Rocket League" tab and an on/off switch in the tray menu.
#pragma once

#include "OpenRGBPluginInterface.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <memory>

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
    void useKeyboard(RGBController* controller);
    void chooseKeyboard(int index);
    void refreshProfile();
    void syncMenu();

    ResourceManagerInterface* m_resources = nullptr;
    std::unique_ptr<rl::App> m_app;
    std::unique_ptr<OpenRGBDevice> m_device;
    std::vector<RGBController*> m_keyboards;
    QPointer<RocketLeagueTab> m_tab;
    QMenu* m_menu = nullptr;
    QAction* m_toggle = nullptr;
    QString m_profile;
    bool m_profileKnown = false;
};

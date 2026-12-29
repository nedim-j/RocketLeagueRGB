// A device, through OpenRGB's RGBControllerInterface (OpenRGB 1.1, plugin
// API 5).
//
// Only virtual functions of OpenRGB's interfaces are used: the OpenRGB
// program exports no symbols for a plugin to link against.
#pragma once

#include "App.h"
#include "Layout.h"

#include <QString>
#include <QStringList>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

class RGBControllerInterface;
class OpenRGBPluginAPIInterface;

class OpenRGBDevice : public rl::Device {
public:
    explicit OpenRGBDevice(RGBControllerInterface* controller = nullptr);
    ~OpenRGBDevice() override = default;

    bool show(const rl::Paint& paint) override;
    bool restore() override;

    // OpenRGB is about to delete controllers: forget ours, touching nothing,
    // if it is not in this list of OpenRGB's.
    void detachIfGone(const std::vector<RGBControllerInterface*>& controllers);
    RGBControllerInterface* controller() const;
    // After a match, put the device's part of this OpenRGB profile back
    // (empty: none; then the mode and colours OpenRGB had before come back).
    // all: OpenRGB's devices, to tell twins apart.
    void setProfile(const QString& profilesDir, const QString& profile,
                    const std::vector<RGBControllerInterface*>& all);
    // The device was reset elsewhere: send the mode again with the next picture.
    void resend();
    // Called when the plugin changed the device's mode (see settle()).
    void onModeChange(std::function<void()> callback);
    // OpenRGB's device thread forgets a request made while it is still
    // sending the one before. Shortly after a mode change, this asks it to
    // send the device's current mode and colours once more.
    void settle();
    QString problem() const;  // why the last write failed, for the user
    // The colours the device has now, as 0xRRGGBB.
    std::vector<rl::Rgb> colors() const;

    static rl::DeviceInfo describe(RGBControllerInterface* controller);
    // Devices that can be set light by light, once each (OpenRGB can list
    // one twice with the same location). Hidden devices are left out.
    static std::vector<RGBControllerInterface*> usable(OpenRGBPluginAPIInterface* api);
    // OpenRGB's profiles (in profilesDir) that hold this device.
    static QStringList profilesWith(const QString& profilesDir,
                                    RGBControllerInterface* controller,
                                    const std::vector<RGBControllerInterface*>& all);
    // The profile OpenRGB loads when it opens, or empty.
    static QString startProfile(OpenRGBPluginAPIInterface* api);

private:
    int perLedMode() const;
    bool perLed(int mode) const;
    void setMode(int mode);
    bool loadProfile();
    bool restoreKernelColor();

    mutable std::mutex m_mutex;
    RGBControllerInterface* m_controller;
    bool m_taken = false;
    int m_savedMode = 0;
    std::vector<int> m_savedZoneModes;
    std::vector<unsigned int> m_savedColors;
    int m_mode = 0;  // the per-LED mode in use while taken
    QString m_problem;
    QString m_profilesDir;
    QString m_profile;
    int m_twinIndex = 0;  // devices of the same name before it in OpenRGB's list
    bool m_resend = false;
    std::function<void()> m_onModeChange;
    std::chrono::steady_clock::time_point m_modeChangedAt;
    // The colour Linux gave the device's lights (a game controller's light
    // bar), read when taking it over; -1 if there is none.
    long m_kernelColor = -1;
};

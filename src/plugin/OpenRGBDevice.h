// A device, through OpenRGB's RGBController.
//
// Only virtual functions and plain fields of RGBController are used: the
// OpenRGB program exports no symbols for a plugin to link against.
#pragma once

#include "App.h"
#include "Layout.h"

#include <QString>
#include <QStringList>
#include <chrono>
#include <mutex>
#include <string>
#include <vector>

class RGBController;
class ResourceManagerInterface;

class OpenRGBDevice : public rl::Device {
public:
    explicit OpenRGBDevice(RGBController* controller = nullptr);
    ~OpenRGBDevice() override;

    bool show(const rl::Paint& paint) override;
    bool restore() override;

    // Draw on another device from now on (nullptr: none).
    void attach(RGBController* controller);
    // OpenRGB is about to delete the controller: forget it, touch nothing.
    void detach();
    // Forget the controller if OpenRGB no longer lists it.
    void detachIfGone(ResourceManagerInterface* resources);
    RGBController* controller() const;
    // After a match, load the device's part of this OpenRGB profile ("" for
    // none: then the mode and colours OpenRGB had before come back).
    void setProfile(ResourceManagerInterface* resources, const std::string& profile);
    // The device was reset elsewhere: send the mode again with the next picture.
    void resend();
    QString problem() const;  // why the last write failed, for the user
    // The colours the device has now, as 0xRRGGBB.
    std::vector<rl::Rgb> colors() const;

    static rl::DeviceInfo describe(RGBController* controller);
    static QString name(RGBController* controller);
    static QString location(RGBController* controller);
    // Devices that can be set light by light, once each (OpenRGB can list
    // one twice with the same location).
    static std::vector<RGBController*> usable(ResourceManagerInterface* resources);
    // OpenRGB's profiles that hold this device.
    static QStringList profilesWith(ResourceManagerInterface* resources, RGBController* controller);
    // The profile OpenRGB loads when it starts, or empty.
    static QString startProfile(ResourceManagerInterface* resources);

private:
    int perLedMode() const;
    bool loadProfile();
    bool restoreKernelColor();
    void forgetController();

    mutable std::mutex m_mutex;
    RGBController* m_controller;
    bool m_taken = false;
    int m_savedMode = 0;
    int m_mode = 0;  // the per-key mode in use while taken
    std::vector<unsigned int> m_savedColors;
    QString m_problem;
    ResourceManagerInterface* m_resources = nullptr;
    std::string m_profile;
    bool m_resend = false;
    // Some devices miss the mode sent when taking them over (seen after a
    // profile's hardware mode had been on for minutes): it is sent again
    // with every picture for a few seconds.
    static constexpr std::chrono::seconds MODE_AGAIN_FOR{3};
    std::chrono::steady_clock::time_point m_takenAt;
    // OpenRGB's device thread clears its "send the mode" and "send the
    // colours" requests after sending, so a request made while it sends is
    // lost: switching effects off and on quickly left the old mode on. With
    // CONTROLLER_FLAG_RESET_BEFORE_UPDATE it clears them before sending. Set
    // on devices the plugin draws on; taken off again when the plugin goes.
    bool m_addedResetFlag = false;
    // The colour Linux gave the device's lights (a game controller's light
    // bar), read when taking it over; -1 if there is none.
    long m_kernelColor = -1;
};

// A keyboard, through OpenRGB's RGBController.
//
// Only virtual functions and plain fields of RGBController are used: the
// OpenRGB program exports no symbols for a plugin to link against.
#pragma once

#include "App.h"
#include "Layout.h"

#include <QString>
#include <QStringList>
#include <mutex>
#include <string>
#include <vector>

class RGBController;
class ResourceManagerInterface;

class OpenRGBDevice : public rl::Device {
public:
    explicit OpenRGBDevice(RGBController* controller = nullptr);
    ~OpenRGBDevice() override = default;

    bool show(const rl::Paint& paint) override;
    bool restore() override;

    // Draw on another keyboard from now on (nullptr: none).
    void attach(RGBController* controller);
    // OpenRGB is about to delete the controller: forget it, touch nothing.
    void detach();
    // Forget the controller if OpenRGB no longer lists it.
    void detachIfGone(ResourceManagerInterface* resources);
    RGBController* controller() const;
    // After a match, load the keyboard's part of this OpenRGB profile ("" for
    // none: then the mode and colours OpenRGB had before come back).
    void setProfile(ResourceManagerInterface* resources, const std::string& profile);
    // The keyboard was reset elsewhere: send the mode again with the next picture.
    void resend();
    QString problem() const;  // why the last write failed, for the user
    // The colours the keyboard has now, as 0xRRGGBB.
    std::vector<rl::Rgb> colors() const;

    static rl::DeviceInfo describe(RGBController* controller);
    static QString name(RGBController* controller);
    static QString location(RGBController* controller);
    // Keyboards (and keypads and laptops) once each: OpenRGB can list one twice.
    static std::vector<RGBController*> keyboards(ResourceManagerInterface* resources);
    // OpenRGB's profiles that hold this keyboard.
    static QStringList profilesWith(ResourceManagerInterface* resources, RGBController* controller);
    // The profile OpenRGB loads when it starts, or empty.
    static QString startProfile(ResourceManagerInterface* resources);

private:
    int perLedMode() const;
    bool loadProfile();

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
};

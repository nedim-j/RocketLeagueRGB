// The "Rocket League" tab in the OpenRGB window.
#pragma once

#include "App.h"

#include <QWidget>
#include <functional>

class KeyboardView;
class QButtonGroup;
class QCheckBox;
class QHBoxLayout;
class QRadioButton;
class QComboBox;
class QDoubleSpinBox;
class QTabWidget;
class QLabel;
class QPushButton;
class QSpinBox;
class QToolButton;
class QTimer;

class RocketLeagueTab : public QWidget {
    Q_OBJECT
public:
    explicit RocketLeagueTab(rl::App* app, QWidget* parent = nullptr);

    // Where to get a device's own colours (by device id), for the picture
    // between matches.
    void setOwnColors(std::function<std::vector<rl::Rgb>(const QString&)> source);
    void setDeviceProblem(const QString& problem);
    // OpenRGB profiles with the devices, and OpenRGB's start profile.
    void setProfiles(const QStringList& profiles, const QString& start);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    QWidget* buildHeader();
    QWidget* buildEffectsPage();
    QWidget* buildSetupPage();
    QWidget* buildOptionsPage();
    QWidget* buildStatus();
    QWidget* buildSetup();
    QWidget* buildPicture();
    QWidget* buildEffects();
    QWidget* buildTiming(const QString& effect);
    QWidget* buildOptions();

    void refreshStatus();
    void refreshPlayers();
    void refreshSettings();
    void refreshPicture();
    void refreshPreviews();
    void refreshDevices();
    void refreshPictures();
    KeyboardView* view() const;  // the picture of the chosen device
    bool fits(const QString& effect) const;
    template <class T>
    void changeEffect(QHash<QString, T> rl::Settings::*shared,
                      QHash<QString, T> rl::DeviceSettings::*own, const QString& key, T value);
    QString viewed() const;  // the device in the picture
    void showResult(const rl::game::Result& result);
    void chooseColor(const QString& key, const QString& label);
    void setButtonColor(QToolButton* button, rl::Rgb color);
    void showOnButton(bool on);
    void showAdvanced(bool show);

    rl::App* m_app;
    std::function<std::vector<rl::Rgb>(const QString&)> m_ownColors;
    QString m_deviceProblem;
    QString m_viewId;

    QPushButton* m_onButton = nullptr;
    QLabel* m_summary = nullptr;
    QTabWidget* m_pages = nullptr;
    QLabel* m_gameStatus = nullptr;
    QLabel* m_playerStatus = nullptr;
    QWidget* m_deviceList = nullptr;
    QLabel* m_deviceNote = nullptr;
    // The pictures, side by side, and with several devices a button above
    // each to choose the device the settings below are for.
    QHBoxLayout* m_pictureRow = nullptr;
    QButtonGroup* m_choose = nullptr;
    QStringList m_pictureIds;  // the devices the pictures were made for
    QList<QWidget*> m_pictureBoxes;
    QHash<QString, KeyboardView*> m_views;
    QHash<QString, QRadioButton*> m_radios;
    QHash<QString, QCheckBox*> m_deviceChecks;
    QStringList m_deviceIds;  // the list the checks were made for
    QLabel* m_setupResult = nullptr;
    QComboBox* m_players = nullptr;
    QPushButton* m_thisIsMe = nullptr;
    QLabel* m_showing = nullptr;
    QPushButton* m_pickRow = nullptr;
    QComboBox* m_boostKeys = nullptr;
    QComboBox* m_scoreKeys = nullptr;
    QCheckBox* m_advanced = nullptr;
    QPushButton* m_resetTiming = nullptr;
    QCheckBox* m_previewOnDevices = nullptr;
    QSpinBox* m_maxWrites = nullptr;
    QComboBox* m_afterGame = nullptr;
    QTimer* m_ownTimer = nullptr;

    QHash<QString, QCheckBox*> m_enabled;
    // The widgets of each effect, to hide those that make no sense on a device.
    QHash<QString, QList<QWidget*>> m_effectWidgets;
    QHash<QString, QToolButton*> m_colorButtons;
    QHash<QString, QPushButton*> m_previewButtons;
    QHash<QString, QCheckBox*> m_teamColored;
    QHash<QString, QDoubleSpinBox*> m_timings;
    QList<QWidget*> m_timingRows;
};

// The "Rocket League" tab in the OpenRGB window.
#pragma once

#include "App.h"

#include <QWidget>
#include <functional>

class KeyboardView;
class QCheckBox;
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

    // The keyboards to choose from, and which one is used (-1: none).
    void setKeyboards(const QStringList& names, int current);
    // Where to get the keyboard's own colours, for the picture between matches.
    void setOwnColors(std::function<std::vector<rl::Rgb>()> source);
    void setKeyboardProblem(const QString& problem);
    // OpenRGB profiles with this keyboard, and the one "Automatic" stands for.
    void setProfiles(const QStringList& profiles, const QString& automatic);

Q_SIGNALS:
    void keyboardChosen(int index);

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
    void showResult(const rl::game::Result& result);
    void chooseColor(const QString& key, const QString& label);
    void setButtonColor(QToolButton* button, rl::Rgb color);
    void showOnButton(bool on);
    void showAdvanced(bool show);

    rl::App* m_app;
    std::function<std::vector<rl::Rgb>()> m_ownColors;
    QString m_keyboardProblem;

    QPushButton* m_onButton = nullptr;
    QLabel* m_summary = nullptr;
    QTabWidget* m_pages = nullptr;
    QLabel* m_gameStatus = nullptr;
    QLabel* m_playerStatus = nullptr;
    QComboBox* m_keyboards = nullptr;
    QLabel* m_keyboardNote = nullptr;
    QLabel* m_setupResult = nullptr;
    QComboBox* m_players = nullptr;
    QPushButton* m_thisIsMe = nullptr;
    KeyboardView* m_view = nullptr;
    QLabel* m_showing = nullptr;
    QPushButton* m_pickRow = nullptr;
    QComboBox* m_boostKeys = nullptr;
    QComboBox* m_scoreKeys = nullptr;
    QCheckBox* m_advanced = nullptr;
    QPushButton* m_resetTiming = nullptr;
    QCheckBox* m_previewOnKeyboard = nullptr;
    QSpinBox* m_maxWrites = nullptr;
    QComboBox* m_afterGame = nullptr;
    QTimer* m_ownTimer = nullptr;

    QHash<QString, QCheckBox*> m_enabled;
    QHash<QString, QToolButton*> m_colorButtons;
    QHash<QString, QPushButton*> m_previewButtons;
    QHash<QString, QCheckBox*> m_teamColored;
    QHash<QString, QDoubleSpinBox*> m_timings;
    QList<QWidget*> m_timingRows;
};

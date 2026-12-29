#include "RocketLeagueTab.h"

#include "KeyboardView.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

using namespace rl;

namespace {

QLabel* note(const QString& text = {})
{
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont f = label->font();
    f.setPointSizeF(f.pointSizeF() * 0.92);
    label->setFont(f);
    return label;
}

QString teamName(int team)
{
    return team == 0 ? "blue" : team == 1 ? "orange" : QString();
}

QString platform(const QString& primaryId)
{
    const QString p = primaryId.section('|', 0, 0);
    return p == "Steam" ? "Steam" : p == "Epic" ? "Epic Games" : p;
}

}  // namespace

RocketLeagueTab::RocketLeagueTab(App* app, QWidget* parent) : QWidget(parent), m_app(app)
{
    m_pages = new QTabWidget;
    m_pages->setDocumentMode(true);
    m_pages->addTab(buildEffectsPage(), "Effects");
    m_pages->addTab(buildSetupPage(), "Setup");
    m_pages->addTab(buildOptionsPage(), "Options");
    // Setup first until the player is known; after that, it is rarely needed.
    const Settings& s = app->settings();
    if (s.primaryId.isEmpty() && s.playerName.isEmpty())
        m_pages->setCurrentIndex(1);

    auto* outer = new QVBoxLayout(this);
    outer->addWidget(buildHeader());
    outer->addWidget(m_pages, 1);

    m_ownTimer = new QTimer(this);
    m_ownTimer->setInterval(1000);
    connect(m_ownTimer, &QTimer::timeout, this, &RocketLeagueTab::refreshPicture);

    connect(app, &App::statusChanged, this, &RocketLeagueTab::refreshStatus);
    connect(app, &App::playersChanged, this, &RocketLeagueTab::refreshPlayers);
    connect(app, &App::settingsChanged, this, &RocketLeagueTab::refreshSettings);
    connect(app, &App::devicesChanged, this, &RocketLeagueTab::refreshSettings);
    connect(app, &App::displayChanged, this, &RocketLeagueTab::refreshPicture);
    connect(app, &App::previewChanged, this, &RocketLeagueTab::refreshPreviews);
    refreshSettings();
    refreshStatus();
    refreshPlayers();
    refreshPreviews();
}

// The picture of the devices' own lighting is only kept up to date while seen.
void RocketLeagueTab::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    m_ownTimer->start();
    refreshPicture();
    refreshStatus();  // e.g. a game update switched the Stats API off
}

void RocketLeagueTab::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    m_ownTimer->stop();
}

// --- building -----------------------------------------------------------------

QWidget* RocketLeagueTab::buildHeader()
{
    auto* box = new QWidget;
    auto* row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    auto* text = new QVBoxLayout;
    auto* title = new QLabel("<b>Rocket League</b>");
    QFont f = title->font();
    f.setPointSizeF(f.pointSizeF() * 1.4);
    title->setFont(f);
    text->addWidget(title);
    m_summary = note();
    text->addWidget(m_summary);
    row->addLayout(text, 1);

    m_onButton = new QPushButton;
    m_onButton->setObjectName("rlOnButton");
    m_onButton->setCheckable(true);
    m_onButton->setCursor(Qt::PointingHandCursor);
    m_onButton->setMinimumSize(190, 44);
    QFont big = m_onButton->font();
    big.setPointSizeF(big.pointSizeF() * 1.25);
    big.setBold(true);
    m_onButton->setFont(big);
    m_onButton->setToolTip("Switch the effects on or off. Also in OpenRGB's tray menu.");
    connect(m_onButton, &QPushButton::toggled, m_app, &App::setEffectsOn);
    connect(m_onButton, &QPushButton::toggled, this, &RocketLeagueTab::showOnButton);
    row->addWidget(m_onButton, 0, Qt::AlignVCenter);
    return box;
}

void RocketLeagueTab::showOnButton(bool on)
{
    m_onButton->setText(on ? "Effects ON" : "Effects OFF");
    m_onButton->setStyleSheet(
        on ? "#rlOnButton { background: #23a047; color: white; border: none;"
             " border-radius: 8px; padding: 6px 18px; }"
             "#rlOnButton:hover { background: #2bb854; }"
           : "#rlOnButton { background: #8a3a3a; color: #f2f2f2; border: none;"
             " border-radius: 8px; padding: 6px 18px; }"
             "#rlOnButton:hover { background: #a04646; }");
}

namespace {

QScrollArea* scrolling(QWidget* content)
{
    auto* scroll = new QScrollArea;
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    return scroll;
}

}  // namespace

// The picture stays in view; only the list below it scrolls.
QWidget* RocketLeagueTab::buildEffectsPage()
{
    auto* page = new QWidget;
    auto* column = new QVBoxLayout(page);
    column->addWidget(buildPicture());

    auto* tools = new QHBoxLayout;
    m_advanced = new QCheckBox("Advanced: flashes and lengths");
    m_advanced->setToolTip("Shows how often and how long each effect flashes.");
    connect(m_advanced, &QCheckBox::toggled, this, &RocketLeagueTab::showAdvanced);
    tools->addWidget(m_advanced);
    m_resetTiming = new QPushButton("Reset flashes and lengths");
    connect(m_resetTiming, &QPushButton::clicked, this, [this] {
        const QHash<QString, double> defaults = Settings::defaults().timing;
        if (viewed().isEmpty())
            m_app->changeSettings([&](Settings& s) { s.timing = defaults; });
        else
            m_app->changeDevice(viewed(), [&](DeviceSettings& d) { d.timing = defaults; });
    });
    tools->addWidget(m_resetTiming);
    tools->addStretch();
    column->addLayout(tools);

    auto* list = new QWidget;
    auto* inner = new QVBoxLayout(list);
    inner->setContentsMargins(0, 0, 0, 0);
    inner->addWidget(buildEffects());
    inner->addStretch();
    column->addWidget(scrolling(list), 1);
    showAdvanced(false);
    return page;
}

QWidget* RocketLeagueTab::buildSetupPage()
{
    auto* content = new QWidget;
    auto* column = new QVBoxLayout(content);
    column->addWidget(note("Your RGB devices react to your matches. It reads the game's official "
                           "Stats API and changes nothing in the game."));
    column->addWidget(buildStatus());
    column->addWidget(buildSetup());
    column->addStretch();
    return scrolling(content);
}

QWidget* RocketLeagueTab::buildOptionsPage()
{
    auto* content = new QWidget;
    auto* column = new QVBoxLayout(content);
    column->addWidget(buildOptions());
    column->addStretch();
    return scrolling(content);
}

void RocketLeagueTab::showAdvanced(bool show)
{
    for (QWidget* row : m_timingRows)
        row->setVisible(show && fits(row->property("effect").toString()));
    m_resetTiming->setVisible(show);
}

// Whether an effect makes sense on the chosen device: the score needs keys.
bool RocketLeagueTab::fits(const QString& effect) const
{
    return effect != "score" || !m_app->layout(viewed()).keys.isEmpty();
}

// A change to the chosen device's effect settings, or to the shared ones
// while no device is in use.
template <class T>
void RocketLeagueTab::changeEffect(QHash<QString, T> Settings::*shared,
                                   QHash<QString, T> DeviceSettings::*own, const QString& key,
                                   T value)
{
    const QString id = viewed();
    if (id.isEmpty())
        m_app->changeSettings([&](Settings& s) { (s.*shared)[key] = value; });
    else
        m_app->changeDevice(id, [&](DeviceSettings& d) { (d.*own)[key] = value; });
}

QWidget* RocketLeagueTab::buildStatus()
{
    auto* box = new QGroupBox("Status");
    auto* form = new QFormLayout(box);
    m_gameStatus = note();
    m_playerStatus = note();
    form->addRow("Game:", m_gameStatus);
    form->addRow("You:", m_playerStatus);

    auto* devices = new QVBoxLayout;
    devices->addWidget(note("The effects show on the devices that are ticked."));
    m_deviceList = new QWidget;
    new QVBoxLayout(m_deviceList);
    m_deviceList->layout()->setContentsMargins(0, 0, 0, 0);
    devices->addWidget(m_deviceList);
    m_deviceNote = note();
    devices->addWidget(m_deviceNote);
    form->addRow("Devices:", devices);
    return box;
}

QWidget* RocketLeagueTab::buildSetup()
{
    auto* box = new QGroupBox("Setup");
    auto* column = new QVBoxLayout(box);
    column->addWidget(note("1. Close Rocket League.  2. Press Set up: it switches on the game's "
                           "Stats API.  3. Start a match: you are found by yourself. If it's the "
                           "wrong player, choose yourself below."));
    auto* buttons = new QHBoxLayout;
    auto* setUp = new QPushButton("Set up");
    setUp->setToolTip("Switches on the game's Stats API. The game's file is backed up first.");
    connect(setUp, &QPushButton::clicked, this, [this] { showResult(m_app->setUp()); });
    auto* undo = new QPushButton("Undo");
    undo->setToolTip("Puts the game's file back and resets all settings. Use it before "
                     "removing the plugin.");
    connect(undo, &QPushButton::clicked, this, [this] {
        const auto answer = QMessageBox::question(
            this, "Undo everything?",
            "This puts the game's Stats API file back as it was, and resets all settings of "
            "this plugin.\n\nTo remove the plugin afterwards, use Settings → Plugins → "
            "Remove Plugin.");
        if (answer == QMessageBox::Yes)
            showResult(m_app->undo());
    });
    buttons->addWidget(setUp);
    buttons->addWidget(undo);
    buttons->addStretch();
    column->addLayout(buttons);
    m_setupResult = note();
    m_setupResult->hide();
    column->addWidget(m_setupResult);

    auto* who = new QHBoxLayout;
    who->addWidget(new QLabel("Which player are you?"));
    m_players = new QComboBox;
    m_players->setMinimumContentsLength(24);
    who->addWidget(m_players, 1);
    m_thisIsMe = new QPushButton("This is me");
    connect(m_thisIsMe, &QPushButton::clicked, this, [this] {
        const int i = m_players->currentIndex();
        if (i >= 0 && i < m_app->players().size())
            m_app->choosePlayer(m_app->players()[i]);
    });
    who->addWidget(m_thisIsMe);
    column->addLayout(who);
    return box;
}

QWidget* RocketLeagueTab::buildPicture()
{
    auto* box = new QWidget;
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(2);
    m_showing = note();
    column->addWidget(m_showing);
    m_pictureRow = new QHBoxLayout;
    m_pictureRow->setContentsMargins(0, 0, 0, 0);
    m_pictureRow->setSpacing(16);
    column->addLayout(m_pictureRow);
    m_choose = new QButtonGroup(this);
    m_choose->setExclusive(true);
    return box;
}

QWidget* RocketLeagueTab::buildEffects()
{
    auto* box = new QWidget;
    auto* grid = new QGridLayout(box);
    grid->setColumnStretch(1, 1);
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(4);
    int row = 0;
    for (const EffectInfo& effect : effectList()) {
        auto* check = new QCheckBox(effect.name);
        check->setToolTip(effect.description);
        const QString key = effect.key;
        connect(check, &QCheckBox::toggled, this, [this, key](bool on) {
            changeEffect(&Settings::enabled, &DeviceSettings::enabled, key, on);
        });
        m_enabled[key] = check;
        grid->addWidget(check, row, 0, Qt::AlignVCenter);
        QLabel* description = note(effect.description);
        description->setContentsMargins(check->style()->pixelMetric(QStyle::PM_IndicatorWidth) + 6,
                                        0, 0, 8);

        auto* extras = new QWidget;
        auto* colors = new QHBoxLayout(extras);
        colors->setContentsMargins(0, 0, 0, 0);
        for (const ColorSlot& slot : effect.colors) {
            auto* button = new QToolButton;
            button->setText(slot.label);
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            button->setToolTip("Change the colour: " + slot.label);
            const QString colorKey = slot.key, label = slot.label;
            connect(button, &QToolButton::clicked, this,
                    [this, colorKey, label] { chooseColor(colorKey, label); });
            m_colorButtons[slot.key] = button;
            colors->addWidget(button);
        }
        if (key == "boost") {
            m_boostKeys = new QComboBox;
            m_boostKeys->setToolTip("Where the chosen device shows your boost.");
            connect(m_boostKeys, qOverload<int>(&QComboBox::activated), this, [this](int i) {
                const QString id = m_boostKeys->itemData(i).toString();
                m_app->changeDevice(viewed(), [&](DeviceSettings& d) { d.boostKeys = id; });
            });
            colors->addWidget(m_boostKeys);
            m_pickRow = new QPushButton("Pick a row…");
            m_pickRow->setToolTip("Click a light in the picture above to put the bar on its row.");
            connect(m_pickRow, &QPushButton::clicked, this, [this] {
                if (KeyboardView* v = view())
                    v->setPicking(!v->picking());
                refreshPicture();
            });
            colors->addWidget(m_pickRow);
        }
        if (teamColorEffects().contains(key)) {
            auto* team = new QCheckBox("Team colours");
            team->setToolTip("Flash in the colour of the car that was demolished, instead of "
                             "the colour on the left.");
            connect(team, &QCheckBox::toggled, this, [this, key](bool on) {
                changeEffect(&Settings::teamColored, &DeviceSettings::teamColored, key, on);
            });
            m_teamColored[key] = team;
            colors->addWidget(team);
        }
        if (key == "score") {
            m_scoreKeys = new QComboBox;
            m_scoreKeys->setToolTip("Which keys of the chosen keyboard show the score.\n"
                                    "Row and pad: blue on the number row, orange on the number "
                                    "pad.\nWith both on one row, a key with both colours mixes "
                                    "them.");
            m_scoreKeys->addItem("Row and pad", "split");
            m_scoreKeys->addItem("Number row", "digits");
            m_scoreKeys->addItem("Number pad", "numpad");
            connect(m_scoreKeys, qOverload<int>(&QComboBox::activated), this, [this](int i) {
                const QString id = m_scoreKeys->itemData(i).toString();
                m_app->changeDevice(viewed(), [&](DeviceSettings& d) { d.scoreKeys = id; });
            });
            colors->addWidget(m_scoreKeys);
        }
        colors->addStretch();
        grid->addWidget(extras, row, 1, Qt::AlignVCenter);

        auto* preview = new QPushButton("Preview");
        preview->setToolTip("Shows the effect on a made-up match.");
        connect(preview, &QPushButton::clicked, this, [this, key] {
            if (m_app->previewing() == key)
                m_app->stopPreview();
            else
                m_app->preview(key);
        });
        m_previewButtons[key] = preview;
        grid->addWidget(preview, row, 2, Qt::AlignVCenter);
        row++;
        grid->addWidget(description, row++, 0, 1, 2);
        m_effectWidgets[key] = {check, extras, preview, description};
        if (QWidget* timing = buildTiming(key)) {
            grid->addWidget(timing, row, 0, 1, -1);
            timing->setProperty("effect", key);
            m_timingRows << timing;
            row++;
        }
    }
    return box;
}

// The numbers behind one effect, shown under "Advanced".
QWidget* RocketLeagueTab::buildTiming(const QString& effect)
{
    QWidget* box = nullptr;
    QGridLayout* grid = nullptr;
    int n = 0;
    for (const Timing& t : timingList()) {
        if (t.effect != effect)
            continue;
        if (!box) {
            box = new QWidget;
            grid = new QGridLayout(box);
            const int indent = style()->pixelMetric(QStyle::PM_IndicatorWidth) + 6;
            grid->setContentsMargins(indent, 0, 0, 4);
            grid->setHorizontalSpacing(8);
            grid->setColumnStretch(4, 1);
            grid->setColumnMinimumWidth(2, 24);
        }
        auto* spin = new QDoubleSpinBox;
        spin->setRange(t.min, t.max);
        spin->setSingleStep(t.step);
        spin->setDecimals(t.decimals);
        spin->setSuffix(t.suffix);
        spin->setKeyboardTracking(false);
        const QString key = t.key;
        connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, key](double v) {
            changeEffect(&Settings::timing, &DeviceSettings::timing, key, v);
        });
        m_timings[key] = spin;
        auto* pair = new QHBoxLayout;
        pair->addWidget(new QLabel(t.label + ":"));
        pair->addWidget(spin);
        pair->addStretch();
        grid->addLayout(pair, n / 2, (n % 2) * 2);
        n++;
    }
    return box;
}

QWidget* RocketLeagueTab::buildOptions()
{
    auto* box = new QGroupBox("Options");
    auto* form = new QFormLayout(box);
    m_previewOnDevices = new QCheckBox("Show previews on the devices too");
    connect(m_previewOnDevices, &QCheckBox::toggled, this, [this](bool on) {
        m_app->changeSettings([on](Settings& s) { s.previewOnDevices = on; });
    });
    form->addRow(m_previewOnDevices);
    m_maxWrites = new QSpinBox;
    m_maxWrites->setRange(1, 30);
    m_maxWrites->setMaximumWidth(180);
    m_maxWrites->setSuffix(" per second");
    m_maxWrites->setToolTip("A hard limit. It is not known whether many colour changes wear "
                            "out a device's memory.");
    connect(m_maxWrites, qOverload<int>(&QSpinBox::valueChanged), this, [this](int n) {
        m_app->changeSettings([n](Settings& s) { s.maxWritesPerSecond = n; });
    });
    form->addRow("Updates per device, at most:", m_maxWrites);
    m_afterGame = new QComboBox;
    m_afterGame->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_afterGame->setToolTip("What your devices show when you leave a match or close the game.");
    connect(m_afterGame, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        const QString choice = m_afterGame->itemData(i).toString();
        m_app->changeSettings([&](Settings& s) { s.afterGame = choice; });
    });
    form->addRow("After a match:", m_afterGame);
    form->addRow(note("Your devices get their own lighting back on their own. To change that "
                      "lighting, save it as a profile in OpenRGB and choose it here."));
    form->addRow(note("Start with your computer: switch on \"Start at Login\" in OpenRGB's "
                      "settings. The effects start as you left them."));
    return box;
}

// --- keeping it up to date ----------------------------------------------------------

void RocketLeagueTab::setProfiles(const QStringList& profiles, const QString& start)
{
    const QSignalBlocker block(m_afterGame);
    m_afterGame->clear();
    m_afterGame->addItem(profiles.isEmpty() ? "Automatic: what OpenRGB showed before"
                         : profiles.contains(start)
                             ? QString("Automatic: the profile \u201c%1\u201d").arg(start)
                             : QString("Automatic: the first profile with the device"),
                         AUTO_PROFILE);
    m_afterGame->setItemData(0,
                             "For each device: the profile OpenRGB loads at start, if it has the "
                             "device; else the first profile with the device; else what OpenRGB "
                             "showed before the match.",
                             Qt::ToolTipRole);
    for (const QString& p : profiles)
        m_afterGame->addItem(QString("The profile \u201c%1\u201d").arg(p), p);
    m_afterGame->addItem("What OpenRGB showed before", NO_PROFILE);
    const int i = m_afterGame->findData(m_app->settings().afterGame);
    m_afterGame->setCurrentIndex(i >= 0 ? i : 0);
}

void RocketLeagueTab::setOwnColors(std::function<std::vector<Rgb>(const QString&)> source)
{
    m_ownColors = std::move(source);
    refreshPicture();
}

void RocketLeagueTab::setDeviceProblem(const QString& problem)
{
    if (problem == m_deviceProblem)
        return;
    m_deviceProblem = problem;
    refreshSettings();
}

QString RocketLeagueTab::viewed() const
{
    const QStringList inUse = m_app->inUse();
    if (inUse.contains(m_viewId))
        return m_viewId;
    return inUse.isEmpty() ? QString() : inUse.front();
}

namespace {

QString kindName(DeviceKind kind)
{
    switch (kind) {
    case DeviceKind::Keyboard:
        return "keyboard";
    case DeviceKind::Gamepad:
        return "game controller";
    case DeviceKind::Other:
        break;
    }
    return "other device";
}

}  // namespace

// The list of devices to tick, and the choice of device for the picture.
void RocketLeagueTab::refreshDevices()
{
    const std::vector<AvailableDevice>& devices = m_app->devices();
    QStringList ids;
    for (const AvailableDevice& d : devices)
        ids << d.id();
    auto label = [&](const AvailableDevice& d) {
        int same = 0;
        for (const AvailableDevice& other : devices)
            same += other.info.name == d.info.name;
        QString text = d.info.name;
        if (same > 1)
            text += " \u2013 " + d.info.location;
        return text;
    };
    if (ids != m_deviceIds) {  // rebuilt only when the devices change
        m_deviceIds = ids;
        m_deviceChecks.clear();
        QLayout* list = m_deviceList->layout();
        while (QLayoutItem* item = list->takeAt(0)) {
            if (item->widget())
                item->widget()->deleteLater();
            delete item;
        }
        for (const AvailableDevice& d : devices) {
            const QString id = d.id();
            auto* check = new QCheckBox(QString("%1 (%2)").arg(label(d), kindName(d.info.kind)));
            connect(check, &QCheckBox::toggled, this, [this, id](bool on) {
                m_app->changeDevice(id, [on](DeviceSettings& s) { s.on = on; });
            });
            m_deviceChecks[id] = check;
            list->addWidget(check);
        }
        if (devices.empty())
            list->addWidget(note("OpenRGB has found no device that can be set light by light."));
    }
    for (auto it = m_deviceChecks.begin(); it != m_deviceChecks.end(); ++it) {
        const QSignalBlocker block(it.value());
        it.value()->setChecked(m_app->deviceSettings(it.key()).on);
    }
    refreshPictures();
}

KeyboardView* RocketLeagueTab::view() const
{
    return m_views.value(viewed());
}

// A picture of each device in use, side by side. With several, a button above
// each picture chooses the device the settings below are for.
void RocketLeagueTab::refreshPictures()
{
    const std::vector<AvailableDevice>& devices = m_app->devices();
    QStringList ids = m_app->inUse();
    if (ids.isEmpty())
        ids << QString();  // the stand-in keyboard
    if (ids != m_pictureIds) {
        m_pictureIds = ids;
        for (QWidget* box : m_pictureBoxes) {
            m_pictureRow->removeWidget(box);
            box->deleteLater();
        }
        m_pictureBoxes.clear();
        m_views.clear();
        m_radios.clear();
        for (const QString& id : ids) {
            auto* box = new QWidget;
            auto* column = new QVBoxLayout(box);
            column->setContentsMargins(0, 0, 0, 0);
            column->setSpacing(2);
            QString name = "Keyboard";
            for (const AvailableDevice& d : devices)
                if (d.id() == id)
                    name = d.info.name;
            auto* radio = new QRadioButton(name);
            radio->setToolTip("Choose this device to change its settings below.");
            radio->setVisible(ids.size() > 1);
            m_choose->addButton(radio);
            connect(radio, &QRadioButton::toggled, this, [this, id](bool on) {
                if (!on)
                    return;
                m_viewId = id;
                for (KeyboardView* v : std::as_const(m_views))
                    v->setPicking(false);
                refreshSettings();
            });
            column->addWidget(radio);
            auto* picture = new KeyboardView;
            picture->setKeyboard(m_app->layout(id));
            connect(picture, &KeyboardView::rowPicked, this, [this, id](int row) {
                m_app->changeDevice(id, [row](DeviceSettings& d) {
                    d.boostKeys = QString("row:%1").arg(row);
                });
            });
            column->addWidget(picture);
            column->addStretch();
            // Wide devices get more room than a single light.
            const int stretch = std::max(1, int(std::lround(m_app->layout(id).width)));
            m_pictureRow->addWidget(box, stretch, Qt::AlignTop);
            m_pictureBoxes << box;
            m_views[id] = picture;
            m_radios[id] = radio;
        }
    }
    if (QRadioButton* radio = m_radios.value(viewed())) {
        const QSignalBlocker block(radio);
        radio->setChecked(true);
    }
}

void RocketLeagueTab::refreshStatus()
{
    {
        const QSignalBlocker block(m_onButton);
        m_onButton->setChecked(m_app->effectsOn());
    }
    showOnButton(m_app->effectsOn());
    const bool apiOff = !m_app->gameConnected() && m_app->statsApiOff();
    m_gameStatus->setText(m_app->gameConnected() ? "Connected."
                          : apiOff ? "The game's Stats API is off. Close Rocket League and "
                                     "press Set up."
                                   : "Waiting for Rocket League. If this stays while the game "
                                     "runs, close the game and press Set up.");
    const Settings& s = m_app->settings();
    QString who = s.playerName;
    for (const SeenPlayer& p : m_app->players())  // the name in this match
        if (!s.primaryId.isEmpty() && p.primaryId == s.primaryId)
            who = p.name;
    if (who.isEmpty() && !s.primaryId.isEmpty())
        who = QString("The %1 player with ID %2").arg(platform(s.primaryId),
                                                      s.primaryId.section('|', 1, 1));
    QString summary = m_app->gameConnected() ? "Game connected."
                      : apiOff ? "The game's Stats API is off: close Rocket League and press "
                                 "Set up in the Setup tab."
                               : "Waiting for Rocket League.";
    if (who.isEmpty()) {
        m_playerStatus->setText("Not known yet. Start a match: you are found by yourself.");
    } else if (m_app->playerFound()) {
        m_playerStatus->setText(QString("%1, %2 team.").arg(who, teamName(m_app->team())));
        summary += QString(" You: %1, %2 team.").arg(who, teamName(m_app->team()));
    } else {
        m_playerStatus->setText(QString("%1. Not in a match right now.").arg(who));
        summary += QString(" You: %1.").arg(who);
    }
    m_summary->setText(summary);
}

void RocketLeagueTab::refreshPlayers()
{
    const QList<SeenPlayer>& players = m_app->players();
    m_players->clear();
    for (const SeenPlayer& p : players) {
        QString text = p.name;
        if (!platform(p.primaryId).isEmpty())
            text += " (" + platform(p.primaryId) + ")";
        if (p.primaryId == m_app->settings().primaryId)
            text += " – you";
        m_players->addItem(text);
    }
    if (players.isEmpty())
        m_players->addItem("Start a match to see the players");
    m_players->setEnabled(!players.isEmpty());
    m_thisIsMe->setEnabled(!players.isEmpty());
    refreshStatus();
}

void RocketLeagueTab::refreshSettings()
{
    const Settings& s = m_app->settings();
    const QString id = viewed();
    const Layout& layout = m_app->layout(id);
    const DeviceSettings device = m_app->deviceSettings(id);
    const EngineConfig effects = m_app->effectSettings(id);
    refreshDevices();
    for (auto it = m_effectWidgets.begin(); it != m_effectWidgets.end(); ++it)
        for (QWidget* w : it.value())
            w->setVisible(fits(it.key()));
    showAdvanced(m_advanced->isChecked());
    for (auto it = m_enabled.begin(); it != m_enabled.end(); ++it) {
        const QSignalBlocker block(it.value());
        it.value()->setChecked(effects.enabled.value(it.key(), true));
    }
    for (auto it = m_colorButtons.begin(); it != m_colorButtons.end(); ++it)
        setButtonColor(it.value(), effects.colors.value(it.key()));
    for (auto it = m_teamColored.begin(); it != m_teamColored.end(); ++it) {
        const QSignalBlocker block(it.value());
        const bool team = effects.teamColored.value(it.key(), true);
        it.value()->setChecked(team);
        if (QToolButton* button = m_colorButtons.value(it.key()))
            button->setEnabled(!team);
    }
    for (auto it = m_timings.begin(); it != m_timings.end(); ++it) {
        const QSignalBlocker block(it.value());
        it.value()->setValue(effects.timing.value(it.key(), defaultTiming(it.key())));
    }
    {
        const QSignalBlocker block(m_scoreKeys);
        const int i = m_scoreKeys->findData(device.scoreKeys);
        m_scoreKeys->setCurrentIndex(i >= 0 ? i : 0);
    }
    {
        const QSignalBlocker block(m_boostKeys);
        m_boostKeys->clear();
        for (const KeyChoice& choice : boostChoices(layout))
            m_boostKeys->addItem(choice.label, choice.id);
        const int i = m_boostKeys->findData(id.isEmpty() ? QString("function") : device.boostKeys);
        m_boostKeys->setCurrentIndex(i >= 0 ? i : 0);
        // A device with one or a few lights has one choice: no need to show it.
        m_boostKeys->setVisible(m_boostKeys->count() > 1);
        m_pickRow->setVisible(layout.rows.size() > 1);
    }
    {
        const QSignalBlocker block(m_previewOnDevices);
        m_previewOnDevices->setChecked(s.previewOnDevices);
    }
    {
        const QSignalBlocker block(m_maxWrites);
        m_maxWrites->setValue(int(s.maxWritesPerSecond));
    }

    QStringList notes;
    if (!m_app->hasDevice())
        notes << "No device is in use. Previews show on a stand-in keyboard.";
    if (!m_deviceProblem.isEmpty())
        notes << m_deviceProblem;
    if (!m_app->settingsError().isEmpty())
        notes << m_app->settingsError();
    m_deviceNote->setText(notes.join(' '));
    m_deviceNote->setVisible(!notes.isEmpty());

    for (auto it = m_views.begin(); it != m_views.end(); ++it)
        it.value()->setKeyboard(m_app->layout(it.key()));
    refreshPicture();
    refreshStatus();
}

void RocketLeagueTab::refreshPicture()
{
    for (auto it = m_views.begin(); it != m_views.end(); ++it) {
        const QString& id = it.key();
        KeyboardView* v = it.value();
        const Layout& layout = m_app->layout(id);
        const std::optional<Paint>& shown = m_app->displayed(id);
        if (shown)
            v->setColors(shown->expand(layout.ledCount));
        else if (m_ownColors && !id.isEmpty())
            v->setColors(m_ownColors(id));
        else
            v->setColors(std::vector<Rgb>(layout.ledCount, 0x202020));
        const QString boostKeys =
            id.isEmpty() ? QString("function") : m_app->deviceSettings(id).boostKeys;
        v->setOutlined(m_app->effectSettings(id).enabled.value("boost", true)
                           ? boostLeds(layout, boostKeys)
                           : std::vector<int>());
    }
    const QString id = viewed();
    KeyboardView* chosen = view();
    const bool shown = m_app->displayed(id).has_value();
    const bool bar = !boostLeds(m_app->layout(id), id.isEmpty() ? QString("function")
                                                                : m_app->deviceSettings(id).boostKeys)
                          .empty();
    const QString previewing = m_app->previewing();
    QString text;
    if (chosen && chosen->picking())
        text = "Click a light: the boost bar moves to its row.";
    else if (!previewing.isEmpty()) {
        for (const EffectInfo& e : effectList())
            if (e.key == previewing)
                text = "Preview: " + e.name +
                       (m_app->settings().previewOnDevices ? "" : " (only shown here)");
    } else if (!m_app->effectsOn())
        text = "Effects are off. Your devices show your own lighting.";
    else if (shown && bar)
        text = "Showing the match. The dashed lights are the boost bar.";
    else if (shown)
        text = "Showing the match.";
    else
        text = "Your own lighting. The effects start with a match.";
    if (m_pictureIds.size() > 1)
        text += " Choose a device to change its settings below.";
    m_showing->setText(text);
    if (m_pickRow)
        m_pickRow->setText(chosen && chosen->picking() ? "Cancel" : "Pick a row…");
}

void RocketLeagueTab::refreshPreviews()
{
    const QString previewing = m_app->previewing();
    for (auto it = m_previewButtons.begin(); it != m_previewButtons.end(); ++it)
        it.value()->setText(it.key() == previewing ? "Stop" : "Preview");
    refreshPicture();
}

void RocketLeagueTab::showResult(const game::Result& result)
{
    m_setupResult->setText(result.message);
    m_setupResult->setStyleSheet(result.ok ? QString() : "color: #d04040;");
    m_setupResult->show();
}

void RocketLeagueTab::chooseColor(const QString& key, const QString& label)
{
    const Rgb current = m_app->effectSettings(viewed()).colors.value(key);
    const QColor chosen = QColorDialog::getColor(
        QColor((current >> 16) & 0xFF, (current >> 8) & 0xFF, current & 0xFF), this,
        "Colour: " + label);
    if (!chosen.isValid())
        return;
    const Rgb color = (Rgb(chosen.red()) << 16) | (Rgb(chosen.green()) << 8) | Rgb(chosen.blue());
    changeEffect(&Settings::colors, &DeviceSettings::colors, key, color);
}

void RocketLeagueTab::setButtonColor(QToolButton* button, Rgb color)
{
    QPixmap swatch(16, 16);
    swatch.fill(Qt::transparent);
    QPainter p(&swatch);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(palette().color(QPalette::Mid));
    p.setBrush(QColor((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF));
    p.drawRoundedRect(QRectF(0.5, 0.5, 15, 15), 3, 3);
    p.end();
    button->setIcon(QIcon(swatch));
}

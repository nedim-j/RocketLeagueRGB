#include "RocketLeagueTab.h"

#include "KeyboardView.h"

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
    connect(app, &App::displayChanged, this, &RocketLeagueTab::refreshPicture);
    connect(app, &App::previewChanged, this, &RocketLeagueTab::refreshPreviews);
    refreshSettings();
    refreshStatus();
    refreshPlayers();
    refreshPreviews();
}

// The picture of the keyboard's own lighting is only kept up to date while seen.
void RocketLeagueTab::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    m_ownTimer->start();
    refreshPicture();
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
        m_app->changeSettings([](Settings& s) { s.timing = Settings::defaults().timing; });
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
    column->addWidget(note("Your keyboard reacts to your matches. It reads the game's official "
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
        row->setVisible(show);
    m_resetTiming->setVisible(show);
}

QWidget* RocketLeagueTab::buildStatus()
{
    auto* box = new QGroupBox("Status");
    auto* form = new QFormLayout(box);
    m_gameStatus = note();
    m_playerStatus = note();
    form->addRow("Game:", m_gameStatus);
    form->addRow("You:", m_playerStatus);

    m_keyboards = new QComboBox;
    m_keyboards->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    connect(m_keyboards, qOverload<int>(&QComboBox::activated), this,
            &RocketLeagueTab::keyboardChosen);
    auto* keyboard = new QVBoxLayout;
    keyboard->addWidget(m_keyboards, 0, Qt::AlignLeft);
    m_keyboardNote = note();
    keyboard->addWidget(m_keyboardNote);
    form->addRow("Keyboard:", keyboard);
    return box;
}

QWidget* RocketLeagueTab::buildSetup()
{
    auto* box = new QGroupBox("Setup");
    auto* column = new QVBoxLayout(box);
    column->addWidget(note("1. Close Rocket League.  2. Press Set up: it switches on the game's "
                           "Stats API.  3. Start a match and choose yourself below."));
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
    m_view = new KeyboardView;
    connect(m_view, &KeyboardView::rowPicked, this, [this](int row) {
        m_app->changeSettings([row](Settings& s) { s.boostKeys = QString("row:%1").arg(row); });
    });
    column->addWidget(m_view);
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
            m_app->changeSettings([&](Settings& s) { s.enabled[key] = on; });
        });
        m_enabled[key] = check;
        grid->addWidget(check, row, 0, Qt::AlignVCenter);
        QLabel* description = note(effect.description);
        description->setContentsMargins(check->style()->pixelMetric(QStyle::PM_IndicatorWidth) + 6,
                                        0, 0, 8);

        auto* colors = new QHBoxLayout;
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
            m_boostKeys->setToolTip("Which keys show the boost bar.");
            connect(m_boostKeys, qOverload<int>(&QComboBox::activated), this, [this](int i) {
                const QString id = m_boostKeys->itemData(i).toString();
                m_app->changeSettings([&](Settings& s) { s.boostKeys = id; });
            });
            colors->addWidget(m_boostKeys);
            m_pickRow = new QPushButton("Pick a row…");
            m_pickRow->setToolTip("Click a key in the picture above to put the bar on its row.");
            connect(m_pickRow, &QPushButton::clicked, this, [this] {
                m_view->setPicking(!m_view->picking());
                refreshPicture();
            });
            colors->addWidget(m_pickRow);
        }
        if (teamColorEffects().contains(key)) {
            auto* team = new QCheckBox("Team colours");
            team->setToolTip("Flash in the colour of the car that was demolished, instead of "
                             "the colour on the left.");
            connect(team, &QCheckBox::toggled, this, [this, key](bool on) {
                m_app->changeSettings([&](Settings& s) { s.teamColored[key] = on; });
            });
            m_teamColored[key] = team;
            colors->addWidget(team);
        }
        if (key == "score") {
            m_scoreKeys = new QComboBox;
            m_scoreKeys->setToolTip("Which keys show the score.");
            m_scoreKeys->addItem("Blue on number row, orange on number pad", "split");
            m_scoreKeys->addItem("Both on the number row", "digits");
            m_scoreKeys->addItem("Both on the number pad", "numpad");
            connect(m_scoreKeys, qOverload<int>(&QComboBox::activated), this, [this](int i) {
                const QString id = m_scoreKeys->itemData(i).toString();
                m_app->changeSettings([&](Settings& s) { s.scoreKeys = id; });
            });
            colors->addWidget(m_scoreKeys);
        }
        colors->addStretch();
        grid->addLayout(colors, row, 1, Qt::AlignVCenter);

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
        if (QWidget* timing = buildTiming(key)) {
            grid->addWidget(timing, row, 0, 1, 3);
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
            m_app->changeSettings([&](Settings& s) { s.timing[key] = v; });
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
    m_previewOnKeyboard = new QCheckBox("Show previews on the keyboard too");
    connect(m_previewOnKeyboard, &QCheckBox::toggled, this, [this](bool on) {
        m_app->changeSettings([on](Settings& s) { s.previewOnKeyboard = on; });
    });
    form->addRow(m_previewOnKeyboard);
    m_maxWrites = new QSpinBox;
    m_maxWrites->setRange(1, 30);
    m_maxWrites->setMaximumWidth(180);
    m_maxWrites->setSuffix(" per second");
    m_maxWrites->setToolTip("A hard limit. It is not known whether many colour changes wear "
                            "out a keyboard's memory.");
    connect(m_maxWrites, qOverload<int>(&QSpinBox::valueChanged), this, [this](int n) {
        m_app->changeSettings([n](Settings& s) { s.maxWritesPerSecond = n; });
    });
    form->addRow("Keyboard updates, at most:", m_maxWrites);
    m_afterGame = new QComboBox;
    m_afterGame->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_afterGame->setToolTip("What the keyboard shows when you leave a match or close the game.");
    connect(m_afterGame, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        const QString choice = m_afterGame->itemData(i).toString();
        m_app->changeSettings([&](Settings& s) { s.afterGame = choice; });
    });
    form->addRow("After a match:", m_afterGame);
    form->addRow(note("Your keyboard gets its own lighting back on its own. To change that "
                      "lighting, save it as a profile in OpenRGB and choose it here."));
    form->addRow(note("Start with your computer: switch on \"Start at Login\" in OpenRGB's "
                      "settings. The effects start as you left them."));
    return box;
}

// --- keeping it up to date ----------------------------------------------------------

void RocketLeagueTab::setKeyboards(const QStringList& names, int current)
{
    const QSignalBlocker block(m_keyboards);
    m_keyboards->clear();
    m_keyboards->addItems(names);
    m_keyboards->setCurrentIndex(current);
    m_keyboards->setEnabled(!names.isEmpty());
    if (names.isEmpty())
        m_keyboards->addItem("No keyboard found");
    refreshSettings();
}

void RocketLeagueTab::setProfiles(const QStringList& profiles, const QString& automatic)
{
    const QSignalBlocker block(m_afterGame);
    m_afterGame->clear();
    m_afterGame->addItem(automatic.isEmpty()
                             ? "Automatic: what OpenRGB showed before"
                             : QString("Automatic: the profile \u201c%1\u201d").arg(automatic),
                         AUTO_PROFILE);
    for (const QString& p : profiles)
        m_afterGame->addItem(QString("The profile \u201c%1\u201d").arg(p), p);
    m_afterGame->addItem("What OpenRGB showed before", NO_PROFILE);
    const int i = m_afterGame->findData(m_app->settings().afterGame);
    m_afterGame->setCurrentIndex(i >= 0 ? i : 0);
}

void RocketLeagueTab::setOwnColors(std::function<std::vector<Rgb>()> source)
{
    m_ownColors = std::move(source);
    refreshPicture();
}

void RocketLeagueTab::setKeyboardProblem(const QString& problem)
{
    m_keyboardProblem = problem;
    refreshSettings();
}

void RocketLeagueTab::refreshStatus()
{
    {
        const QSignalBlocker block(m_onButton);
        m_onButton->setChecked(m_app->effectsOn());
    }
    showOnButton(m_app->effectsOn());
    m_gameStatus->setText(m_app->gameConnected()
                              ? "Connected."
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
    QString summary = m_app->gameConnected() ? "Game connected." : "Waiting for Rocket League.";
    if (who.isEmpty()) {
        m_playerStatus->setText("Not chosen yet. Start a match, then choose yourself under "
                                "Setup.");
        summary += " Choose yourself in the Setup tab.";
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
    const Layout& layout = m_app->layout();
    for (auto it = m_enabled.begin(); it != m_enabled.end(); ++it) {
        const QSignalBlocker block(it.value());
        it.value()->setChecked(s.enabled.value(it.key(), true));
    }
    for (auto it = m_colorButtons.begin(); it != m_colorButtons.end(); ++it)
        setButtonColor(it.value(), s.colors.value(it.key()));
    for (auto it = m_teamColored.begin(); it != m_teamColored.end(); ++it) {
        const QSignalBlocker block(it.value());
        const bool team = s.teamColored.value(it.key(), true);
        it.value()->setChecked(team);
        if (QToolButton* button = m_colorButtons.value(it.key()))
            button->setEnabled(!team);
    }
    for (auto it = m_timings.begin(); it != m_timings.end(); ++it) {
        const QSignalBlocker block(it.value());
        it.value()->setValue(s.timing.value(it.key(), defaultTiming(it.key())));
    }
    {
        const QSignalBlocker block(m_scoreKeys);
        const int i = m_scoreKeys->findData(s.scoreKeys);
        m_scoreKeys->setCurrentIndex(i >= 0 ? i : 0);
    }
    {
        const QSignalBlocker block(m_boostKeys);
        m_boostKeys->clear();
        for (const KeyChoice& choice : boostChoices(layout))
            m_boostKeys->addItem(choice.label, choice.id);
        const int i = m_boostKeys->findData(s.boostKeys);
        m_boostKeys->setCurrentIndex(i >= 0 ? i : 0);
    }
    {
        const QSignalBlocker block(m_previewOnKeyboard);
        m_previewOnKeyboard->setChecked(s.previewOnKeyboard);
    }
    {
        const QSignalBlocker block(m_maxWrites);
        m_maxWrites->setValue(int(s.maxWritesPerSecond));
    }

    QStringList notes;
    if (!m_app->device())
        notes << "No keyboard found in OpenRGB. Previews show on a stand-in keyboard.";
    else if (layout.keys.isEmpty())
        notes << "This keyboard doesn't tell OpenRGB which light is which key. The boost bar "
                 "can use a whole row; the score can't be shown.";
    if (!m_keyboardProblem.isEmpty())
        notes << m_keyboardProblem;
    if (!m_app->settingsError().isEmpty())
        notes << m_app->settingsError();
    m_keyboardNote->setText(notes.join(' '));
    m_keyboardNote->setVisible(!notes.isEmpty());

    m_view->setKeyboard(layout);
    refreshPicture();
    refreshStatus();
}

void RocketLeagueTab::refreshPicture()
{
    const Layout& layout = m_app->layout();
    const std::optional<Paint>& shown = m_app->displayed();
    const QString previewing = m_app->previewing();
    if (shown) {
        m_view->setColors(shown->expand(layout.ledCount));
    } else if (m_ownColors && m_app->device()) {
        m_view->setColors(m_ownColors());
    } else {
        m_view->setColors(std::vector<Rgb>(layout.ledCount, 0x202020));
    }
    m_view->setOutlined(m_app->settings().enabled.value("boost", true)
                            ? boostLeds(layout, m_app->settings().boostKeys)
                            : std::vector<int>());
    QString text;
    if (m_view->picking())
        text = "Click a key: the boost bar moves to its row.";
    else if (!previewing.isEmpty()) {
        for (const EffectInfo& e : effectList())
            if (e.key == previewing)
                text = "Preview: " + e.name +
                       (m_app->settings().previewOnKeyboard ? "" : " (only shown here)");
    } else if (!m_app->effectsOn())
        text = "Effects are off. The keyboard shows your own lighting.";
    else if (shown)
        text = "Showing the match. The dashed keys are the boost bar.";
    else
        text = "Your own lighting. The effects start with a match.";
    m_showing->setText(text);
    if (m_pickRow)
        m_pickRow->setText(m_view->picking() ? "Cancel" : "Pick a row…");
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
    const Rgb current = m_app->settings().colors.value(key);
    const QColor chosen = QColorDialog::getColor(
        QColor((current >> 16) & 0xFF, (current >> 8) & 0xFF, current & 0xFF), this,
        "Colour: " + label);
    if (!chosen.isValid())
        return;
    const Rgb color = (Rgb(chosen.red()) << 16) | (Rgb(chosen.green()) << 8) | Rgb(chosen.blue());
    m_app->changeSettings([&](Settings& s) { s.colors[key] = color; });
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

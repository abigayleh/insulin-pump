#include "ui/main_window.h"

#include "ui/bolus_wizard_dialog.h"
#include "ui/device_face.h"
#include "ui/instrument_panels.h"
#include "ui/theme.h"
#include "ui/ui_primitives.h"

#include <QAction>
#include <QCursor>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

namespace pump::ui {

namespace {

/// One real second advances the simulation by this much.
constexpr std::int64_t kSimMinutesPerTick = 5;
constexpr int kTickIntervalMs = 1000;
constexpr std::int64_t kAccelerationFactor = kSimMinutesPerTick * 60 / (kTickIntervalMs / 1000);

constexpr int kDeviceColumnWidth = 430;
constexpr int kIobPanelWidth = 260;

QString twoDigit(std::int64_t value) {
    return QStringLiteral("%1").arg(value, 2, 10, QLatin1Char('0'));
}

/// Nav entry. Screens that do not exist yet are drawn in the design's own inactive treatment and
/// disabled — visibly not-yet-built, rather than a button that silently does nothing.
QPushButton* navButton(const QString& text, bool active, bool implemented) {
    auto* button = new QPushButton(text);
    button->setFont(theme::mono(11, QFont::Normal, 0.1));
    button->setFlat(true);
    setButtonVariant(button, active ? theme::kBtnNavActive : theme::kBtnNav);
    if (!implemented) {
        button->setEnabled(false);
        button->setToolTip(QStringLiteral("Not implemented in this build"));
    }
    return button;
}

QLabel* statusDot(const char* colorToken) {
    auto* dot = new QLabel;
    dot->setFixedSize(6, 6);
    dot->setStyleSheet(
        QStringLiteral("background: %1; border-radius: 3px;").arg(QLatin1String(colorToken)));
    return dot;
}

} // namespace

MainWindow::MainWindow(app::PumpController& controller, QWidget* parent)
    : QMainWindow(parent), controller_(controller) {
    setWindowTitle(QStringLiteral("pump_sim — simulation only, not a medical device"));

    auto* central = new QWidget;
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    root->addWidget(buildSafetyStrip());
    root->addWidget(buildChrome());

    auto* body = new QWidget;
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(20, 20, 20, 20);
    bodyLayout->setSpacing(20);
    bodyLayout->addWidget(buildDeviceColumn(), 0);
    bodyLayout->addWidget(buildInstrumentColumn(), 1);
    root->addWidget(body, 1);

    setCentralWidget(central);
    resize(1440, 900);

    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, &MainWindow::onTick);
    timer_->start(kTickIntervalMs);

    refresh();
}

QWidget* MainWindow::buildSafetyStrip() {
    // SAFETY: permanent chrome, not a dismissible dialog. Visible for as long as the program runs.
    QFrame* strip = surface(theme::kRoleSafetyStrip);
    strip->setFixedHeight(26);

    auto* layout = new QHBoxLayout(strip);
    layout->setContentsMargins(16, 0, 16, 0);

    layout->addWidget(
        monoLabel(QStringLiteral("▲ SIMULATION ONLY — NOT A MEDICAL DEVICE — NOT FOR CLINICAL USE"),
                  10, theme::kAlert, QFont::Normal, 0.16));
    layout->addStretch();
    layout->addWidget(monoLabel(QStringLiteral("NO V&V · NO HARDWARE ATTACHED"), 10,
                                theme::kAlertDim, QFont::Normal, 0.16));
    return strip;
}

QWidget* MainWindow::buildChrome() {
    QFrame* chrome = surface(theme::kRoleChrome);
    chrome->setFixedHeight(50);

    auto* layout = new QHBoxLayout(chrome);
    layout->setContentsMargins(16, 0, 16, 0);
    layout->setSpacing(2);

    auto* product = new QLabel(QStringLiteral("pump_sim<span style='color:%1'>/%2</span>")
                                   .arg(QLatin1String(theme::kTextDim))
                                   .arg(QStringLiteral(PUMP_SIM_VERSION)));
    product->setTextFormat(Qt::RichText);
    product->setFont(theme::mono(13, QFont::DemiBold));
    product->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(theme::kText)));
    layout->addWidget(product);
    layout->addSpacing(22);

    // The design's nav also lists EVENT LOG. It is deliberately absent here: the log is already
    // on this screen, in the instrument column, so a greyed-out tab for it would say a working
    // feature is missing. A disabled tab means not built — it must not mean "built, but elsewhere".
    layout->addWidget(navButton(QStringLiteral("DEVICE"), true, true));
    layout->addWidget(navButton(QStringLiteral("SCENARIOS"), false, false));
    layout->addWidget(navButton(QStringLiteral("TRACEABILITY"), false, false));
    layout->addStretch();

    layout->addWidget(monoLabel(QStringLiteral("CGM SEED"), 11, theme::kTextLabel));
    layout->addSpacing(6);
    layout->addWidget(
        monoLabel(QStringLiteral("0x%1").arg(controller_.cgmSeed(), 0, 16), 11, theme::kText));
    layout->addSpacing(16);

    layout->addWidget(monoLabel(QStringLiteral("SIM CLOCK"), 11, theme::kTextLabel));
    layout->addSpacing(6);
    clockLabel_ = monoLabel(QString(), 11, theme::kText);
    layout->addWidget(clockLabel_);
    layout->addSpacing(16);

    layout->addWidget(monoLabel(QStringLiteral("RATE"), 11, theme::kTextLabel));
    layout->addSpacing(6);
    layout->addWidget(monoLabel(QStringLiteral("×%1").arg(kAccelerationFactor), 11, theme::kText));
    layout->addSpacing(16);

    layout->addWidget(statusDot(theme::kGood));
    layout->addSpacing(6);
    runStateLabel_ = monoLabel(QStringLiteral("RUNNING"), 11, theme::kTextLabel);
    layout->addWidget(runStateLabel_);
    layout->addSpacing(12);

    // Beyond the mockup: the design shows RUNNING as a status, but STEP 5 min is only meaningful
    // if the clock can be held still.
    pauseButton_ = new QPushButton(QStringLiteral("PAUSE"));
    pauseButton_->setFont(theme::mono(10, QFont::Normal, 0.1));
    setButtonVariant(pauseButton_, theme::kBtnGhost);
    connect(pauseButton_, &QPushButton::clicked, this, &MainWindow::togglePaused);
    layout->addWidget(pauseButton_);

    return chrome;
}

QWidget* MainWindow::buildDeviceColumn() {
    QFrame* column = surface(theme::kRoleDeviceColumn);
    column->setFixedWidth(kDeviceColumnWidth);

    auto* layout = new QVBoxLayout(column);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(14);

    auto* header = new QHBoxLayout;
    header->addWidget(captionLabel(QStringLiteral("Device under test")));
    header->addStretch();
    header->addWidget(captionLabel(QStringLiteral("ui/ — presentation only"), theme::kTextDim));
    layout->addLayout(header);

    deviceFace_ = new DeviceFace(controller_);
    connect(deviceFace_, &DeviceFace::bolusRequested, this, &MainWindow::openBolusWizard);
    connect(deviceFace_, &DeviceFace::menuRequested, this, &MainWindow::openDeviceMenu);
    layout->addWidget(deviceFace_, 0, Qt::AlignHCenter);

    layout->addStretch();

    auto* harness = new QHBoxLayout;
    harness->setSpacing(8);

    injectButton_ = new QPushButton(QStringLiteral("INJECT EVENT"));
    injectButton_->setFont(theme::mono(10, QFont::Normal, 0.08));
    setButtonVariant(injectButton_, theme::kBtnGhost);
    connect(injectButton_, &QPushButton::clicked, this, &MainWindow::openInjectMenu);

    auto* step = new QPushButton(QStringLiteral("STEP 5 min"));
    step->setFont(theme::mono(10, QFont::Normal, 0.08));
    setButtonVariant(step, theme::kBtnGhost);
    connect(step, &QPushButton::clicked, this, &MainWindow::stepOnce);

    auto* fault = new QPushButton(QStringLiteral("FORCE FAULT"));
    fault->setFont(theme::mono(10, QFont::Normal, 0.08));
    setButtonVariant(fault, theme::kBtnDanger);
    connect(fault, &QPushButton::clicked, this, &MainWindow::forceFault);

    harness->addWidget(injectButton_);
    harness->addWidget(step);
    harness->addWidget(fault);
    layout->addLayout(harness);

    return column;
}

QWidget* MainWindow::buildInstrumentColumn() {
    auto* column = new QWidget;
    auto* layout = new QVBoxLayout(column);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(20);

    conditionCard_ = new ConditionCard(controller_);
    connect(conditionCard_, &ConditionCard::acknowledged, this, &MainWindow::acknowledgeAlarms);
    layout->addWidget(conditionCard_);

    auto* topRow = new QHBoxLayout;
    topRow->setSpacing(20);
    statePanel_ = new StateMachinePanel(controller_);
    iobPanel_ = new IobPanel(controller_);
    iobPanel_->setFixedWidth(kIobPanelWidth);
    topRow->addWidget(statePanel_, 1);
    topRow->addWidget(iobPanel_, 0);
    layout->addLayout(topRow);

    basalPanel_ = new BasalPanel(controller_);
    layout->addWidget(basalPanel_);

    eventPanel_ = new EventLogPanel(controller_);
    layout->addWidget(eventPanel_, 1);

    return column;
}

void MainWindow::onTick() {
    controller_.tick(Minutes{kSimMinutesPerTick});
    refresh();
}

void MainWindow::stepOnce() {
    controller_.tick(Minutes{kSimMinutesPerTick});
    refresh();
}

void MainWindow::togglePaused() {
    paused_ = !paused_;
    if (paused_) {
        timer_->stop();
    } else {
        timer_->start(kTickIntervalMs);
    }
    pauseButton_->setText(paused_ ? QStringLiteral("RUN") : QStringLiteral("PAUSE"));
    refresh();
}

void MainWindow::forceFault() {
    // Drives the motor to deliver nothing. The shortfall accumulates until the occlusion detector
    // trips, suspending the pump through exactly the path a real divergence would take.
    controller_.setDeliveryEfficiency(0.0);
    refresh();
}

void MainWindow::openBolusWizard() {
    BolusWizardDialog dialog(controller_, this);
    dialog.exec();
    refresh();
}

void MainWindow::openDeviceMenu() {
    QMenu menu(this);
    const app::PumpStatus status = controller_.status();

    const QAction* suspendOrResume =
        menu.addAction(status.deliveryPermitted ? QStringLiteral("Suspend delivery")
                                                : QStringLiteral("Resume delivery"));
    menu.addSeparator();
    QAction* toManual = menu.addAction(QStringLiteral("Switch to manual"));
    QAction* toAutomated = menu.addAction(QStringLiteral("Switch to automated delivery"));
    toManual->setEnabled(status.mode != Mode::Manual);
    toAutomated->setEnabled(status.mode != Mode::AutomatedDelivery);

    const QAction* chosen = menu.exec(QCursor::pos());
    if (chosen == nullptr) {
        return;
    }

    Status outcome = ok();
    if (chosen == suspendOrResume) {
        outcome = status.deliveryPermitted ? controller_.suspend() : controller_.resume();
    } else if (chosen == toManual) {
        outcome = controller_.selectMode(Mode::Manual);
    } else if (chosen == toAutomated) {
        outcome = controller_.selectMode(Mode::AutomatedDelivery);
    }

    // A refusal is shown as the controller worded it, never reinterpreted here.
    if (!outcome.isOk()) {
        statusBar()->showMessage(QString::fromUtf8(outcome.error().message()), 6000);
    }
    refresh();
}

void MainWindow::openInjectMenu() {
    QMenu menu(this);
    const QAction* dropCgm = menu.addAction(QStringLiteral("Drop CGM signal"));
    const QAction* restoreCgm = menu.addAction(QStringLiteral("Restore CGM signal"));
    menu.addSeparator();
    const QAction* drainBattery = menu.addAction(QStringLiteral("Drain battery to 10%"));
    const QAction* depleteBattery = menu.addAction(QStringLiteral("Deplete battery"));
    const QAction* rechargeBattery = menu.addAction(QStringLiteral("Recharge battery"));
    menu.addSeparator();
    const QAction* clearFault =
        menu.addAction(QStringLiteral("Clear forced fault (motor to 100%)"));
    const QAction* refill = menu.addAction(QStringLiteral("Refill reservoir"));

    const QAction* chosen = menu.exec(QCursor::pos());
    if (chosen == nullptr) {
        return;
    }
    if (chosen == dropCgm) {
        controller_.setCgmSignalPresent(false);
    } else if (chosen == restoreCgm) {
        controller_.setCgmSignalPresent(true);
    } else if (chosen == drainBattery) {
        controller_.setBatteryFraction(0.10);
    } else if (chosen == depleteBattery) {
        controller_.setBatteryFraction(0.0);
    } else if (chosen == rechargeBattery) {
        controller_.setBatteryFraction(1.0);
    } else if (chosen == clearFault) {
        controller_.setDeliveryEfficiency(1.0);
    } else if (chosen == refill) {
        controller_.refillReservoir();
    }
    refresh();
}

void MainWindow::acknowledgeAlarms() {
    // Copy first — acknowledging mutates the active list.
    std::vector<AlarmCode> pending;
    for (const ActiveAlarm& active : controller_.alarms().active()) {
        if (active.severity == Severity::Alarm && !active.acknowledged) {
            pending.push_back(active.code);
        }
    }
    for (AlarmCode code : pending) {
        static_cast<void>(controller_.acknowledgeAlarm(code));
    }
    refresh();
}

void MainWindow::refresh() {
    const app::PumpStatus status = controller_.status();

    const TimeOfDay tod = TimeOfDay::from(status.now);
    const std::int64_t day = status.now.minutesSinceEpoch() / kMinutesPerDay;
    clockLabel_->setText(QStringLiteral("DAY %1 · %2:%3")
                             .arg(day + 1)
                             .arg(twoDigit(tod.hour()))
                             .arg(twoDigit(tod.minute())));

    runStateLabel_->setText(paused_ ? QStringLiteral("PAUSED") : QStringLiteral("RUNNING"));

    deviceFace_->refresh();
    conditionCard_->refresh();
    statePanel_->refresh();
    iobPanel_->refresh();
    basalPanel_->refresh();
    eventPanel_->refresh();
}

} // namespace pump::ui

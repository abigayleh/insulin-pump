#include "ui/main_window.h"

#include "ui/bolus_wizard_dialog.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace pump::ui {

namespace {

/// One real second of wall time advances the simulation by this much.
constexpr std::int64_t kSimMinutesPerTick = 5;
constexpr int kTickIntervalMs = 1000;

QString formatClock(SimTime now) {
    const TimeOfDay tod = TimeOfDay::from(now);
    const std::int64_t day = now.minutesSinceEpoch() / kMinutesPerDay;
    return QStringLiteral("Day %1  %2:%3")
        .arg(day + 1)
        .arg(tod.hour(), 2, 10, QLatin1Char('0'))
        .arg(tod.minute(), 2, 10, QLatin1Char('0'));
}

QLabel* makeReadout(const QString& initial, int pointSizeDelta, bool bold = false) {
    auto* label = new QLabel(initial);
    QFont f = label->font();
    f.setPointSize(f.pointSize() + pointSizeDelta);
    f.setBold(bold);
    label->setFont(f);
    return label;
}

} // namespace

MainWindow::MainWindow(app::PumpController& controller, QWidget* parent)
    : QMainWindow(parent), controller_(controller) {
    setWindowTitle(QStringLiteral("Insulin Pump Simulator — not a medical device"));

    auto* central = new QWidget;
    auto* layout = new QVBoxLayout(central);

    // SAFETY: the disclaimer is part of the permanent chrome, not a dismissible dialog. It is
    // visible on every screen for as long as the program runs.
    disclaimerLabel_ = new QLabel(
        QStringLiteral("SIMULATION ONLY — NOT A MEDICAL DEVICE. Never use to make a therapy "
                       "decision."));
    disclaimerLabel_->setAlignment(Qt::AlignCenter);
    disclaimerLabel_->setStyleSheet(
        QStringLiteral("background:#7f1d1d; color:white; font-weight:bold; padding:6px;"));
    layout->addWidget(disclaimerLabel_);

    // Alarm banner, shown only while something is unacknowledged.
    alarmBanner_ = new QWidget;
    alarmBanner_->setStyleSheet(QStringLiteral("background:#b45309; color:white;"));
    auto* alarmLayout = new QHBoxLayout(alarmBanner_);
    alarmLabel_ = new QLabel;
    QFont alarmFont = alarmLabel_->font();
    alarmFont.setBold(true);
    alarmLabel_->setFont(alarmFont);
    acknowledgeButton_ = new QPushButton(QStringLiteral("Acknowledge"));
    alarmLayout->addWidget(alarmLabel_, 1);
    alarmLayout->addWidget(acknowledgeButton_);
    alarmBanner_->hide();
    layout->addWidget(alarmBanner_);

    layout->addWidget(buildStatusPanel());

    auto* actions = new QHBoxLayout;
    bolusButton_ = new QPushButton(QStringLiteral("Bolus…"));
    suspendButton_ = new QPushButton(QStringLiteral("Suspend delivery"));
    modeButton_ = new QPushButton(QStringLiteral("Switch to automated"));
    actions->addWidget(bolusButton_);
    actions->addWidget(suspendButton_);
    actions->addWidget(modeButton_);
    layout->addLayout(actions);

    layout->addWidget(buildSimulationPanel());

    eventTable_ = new QTableWidget(0, 4);
    eventTable_->setHorizontalHeaderLabels({QStringLiteral("#"), QStringLiteral("Time"),
                                            QStringLiteral("Event"), QStringLiteral("Amount")});
    eventTable_->horizontalHeader()->setStretchLastSection(true);
    eventTable_->verticalHeader()->setVisible(false);
    eventTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    eventTable_->setSelectionMode(QAbstractItemView::NoSelection);
    eventTable_->setMinimumHeight(200);

    auto* logBox = new QGroupBox(QStringLiteral("Event log (append-only)"));
    auto* logLayout = new QVBoxLayout(logBox);
    logLayout->addWidget(eventTable_);
    layout->addWidget(logBox, 1);

    setCentralWidget(central);
    resize(760, 900);

    connect(bolusButton_, &QPushButton::clicked, this, &MainWindow::openBolusWizard);
    connect(suspendButton_, &QPushButton::clicked, this, &MainWindow::toggleSuspend);
    connect(modeButton_, &QPushButton::clicked, this, &MainWindow::toggleMode);
    connect(acknowledgeButton_, &QPushButton::clicked, this, &MainWindow::acknowledgeAlarms);

    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, &MainWindow::onTick);
    timer_->start(kTickIntervalMs);

    refresh();
    refreshEventLog();
}

QWidget* MainWindow::buildStatusPanel() {
    auto* box = new QGroupBox(QStringLiteral("Status"));
    auto* grid = new QGridLayout(box);

    clockLabel_ = makeReadout(QString(), 0);
    modeLabel_ = makeReadout(QString(), 1, true);
    glucoseLabel_ = makeReadout(QStringLiteral("—"), 18, true);
    iobLabel_ = makeReadout(QStringLiteral("—"), 4);
    basalLabel_ = makeReadout(QStringLiteral("—"), 4);
    extendedLabel_ = makeReadout(QString(), 0);
    reservoirLabel_ = new QLabel;
    batteryLabel_ = new QLabel;

    reservoirBar_ = new QProgressBar;
    reservoirBar_->setRange(0, 100);
    reservoirBar_->setTextVisible(false);
    batteryBar_ = new QProgressBar;
    batteryBar_->setRange(0, 100);
    batteryBar_->setTextVisible(false);

    grid->addWidget(clockLabel_, 0, 0);
    grid->addWidget(modeLabel_, 0, 1, 1, 2, Qt::AlignRight);

    grid->addWidget(glucoseLabel_, 1, 0, 2, 1);
    grid->addWidget(new QLabel(QStringLiteral("mg/dL")), 3, 0);

    grid->addWidget(new QLabel(QStringLiteral("Insulin on board")), 1, 1);
    grid->addWidget(iobLabel_, 2, 1);
    grid->addWidget(new QLabel(QStringLiteral("Active basal")), 1, 2);
    grid->addWidget(basalLabel_, 2, 2);

    grid->addWidget(extendedLabel_, 4, 0, 1, 3);

    grid->addWidget(new QLabel(QStringLiteral("Reservoir")), 5, 0);
    grid->addWidget(reservoirBar_, 5, 1);
    grid->addWidget(reservoirLabel_, 5, 2);
    grid->addWidget(new QLabel(QStringLiteral("Battery")), 6, 0);
    grid->addWidget(batteryBar_, 6, 1);
    grid->addWidget(batteryLabel_, 6, 2);

    return box;
}

QWidget* MainWindow::buildSimulationPanel() {
    auto* box = new QGroupBox(QStringLiteral("Fault injection (simulation controls)"));
    auto* form = new QFormLayout(box);

    efficiencyInput_ = new QDoubleSpinBox;
    efficiencyInput_->setRange(0.0, 1.0);
    efficiencyInput_->setSingleStep(0.1);
    efficiencyInput_->setValue(1.0);
    efficiencyInput_->setToolTip(
        QStringLiteral("Fraction of commanded insulin the motor actually moves. Below 1.0 the "
                       "shortfall accumulates until the occlusion detector trips."));

    batteryInput_ = new QDoubleSpinBox;
    batteryInput_->setRange(0.0, 1.0);
    batteryInput_->setSingleStep(0.05);
    batteryInput_->setValue(1.0);

    cgmSignalInput_ = new QCheckBox(QStringLiteral("CGM signal present"));
    cgmSignalInput_->setChecked(true);

    auto* refillButton = new QPushButton(QStringLiteral("Refill reservoir"));

    form->addRow(QStringLiteral("Motor efficiency"), efficiencyInput_);
    form->addRow(QStringLiteral("Battery charge"), batteryInput_);
    form->addRow(QString(), cgmSignalInput_);
    form->addRow(QString(), refillButton);

    connect(efficiencyInput_, &QDoubleSpinBox::valueChanged, this,
            [this](double v) { controller_.setDeliveryEfficiency(v); });
    connect(batteryInput_, &QDoubleSpinBox::valueChanged, this,
            [this](double v) { controller_.setBatteryFraction(v); });
    connect(cgmSignalInput_, &QCheckBox::toggled, this,
            [this](bool on) { controller_.setCgmSignalPresent(on); });
    connect(refillButton, &QPushButton::clicked, this, [this] {
        controller_.refillReservoir();
        refresh();
        refreshEventLog();
    });

    return box;
}

void MainWindow::onTick() {
    controller_.tick(Minutes{kSimMinutesPerTick});
    refresh();
    refreshEventLog();
}

void MainWindow::refresh() {
    const app::PumpStatus s = controller_.status();

    clockLabel_->setText(formatClock(s.now));
    modeLabel_->setText(QString::fromUtf8(describe(s.mode)));
    modeLabel_->setStyleSheet(s.deliveryPermitted ? QStringLiteral("color:#15803d;")
                                                  : QStringLiteral("color:#b91c1c;"));

    glucoseLabel_->setText(s.glucoseValid ? QString::number(s.glucose.count(), 'f', 0)
                                          : QStringLiteral("- - -"));
    iobLabel_->setText(QString::number(s.iob.count(), 'f', 2) + QStringLiteral(" U"));
    basalLabel_->setText(QString::number(s.activeBasalRate.count(), 'f', 2) +
                         QStringLiteral(" U/h"));

    if (s.extendedBolusActive) {
        extendedLabel_->setText(QStringLiteral("Extended bolus running — %1 U remaining")
                                    .arg(s.extendedBolusRemaining.count(), 0, 'f', 2));
    } else {
        extendedLabel_->clear();
    }

    const double reservoirFraction =
        s.reservoirCapacity > Units::zero() ? s.reservoirRemaining / s.reservoirCapacity : 0.0;
    reservoirBar_->setValue(static_cast<int>(reservoirFraction * 100.0));
    reservoirLabel_->setText(QString::number(s.reservoirRemaining.count(), 'f', 1) +
                             QStringLiteral(" U"));

    batteryBar_->setValue(static_cast<int>(s.batteryFraction * 100.0));
    batteryLabel_->setText(QString::number(s.batteryFraction * 100.0, 'f', 0) +
                           QStringLiteral(" %"));

    // Alarms and alerts are surfaced differently: an alarm holds the banner open until it is
    // acknowledged, an alert is listed but does not demand anything.
    QStringList alarmText;
    QStringList alertText;
    for (const ActiveAlarm& a : controller_.alarms().active()) {
        if (a.severity == Severity::Alarm) {
            alarmText << QString::fromUtf8(describe(a.code)) +
                             (a.acknowledged ? QStringLiteral(" (acknowledged)") : QString());
        } else {
            alertText << QString::fromUtf8(describe(a.code));
        }
    }

    if (s.alarmPending) {
        alarmLabel_->setText(QStringLiteral("ALARM: ") + alarmText.join(QStringLiteral(", ")) +
                             QStringLiteral(" — delivery suspended"));
        alarmBanner_->show();
        acknowledgeButton_->setEnabled(true);
    } else if (!alertText.isEmpty()) {
        alarmLabel_->setText(QStringLiteral("Alert: ") + alertText.join(QStringLiteral(", ")));
        alarmBanner_->show();
        acknowledgeButton_->setEnabled(false);
    } else {
        alarmBanner_->hide();
    }

    suspendButton_->setText(s.deliveryPermitted ? QStringLiteral("Suspend delivery")
                                                : QStringLiteral("Resume delivery"));
    modeButton_->setText(s.mode == Mode::AutomatedDelivery ? QStringLiteral("Switch to manual")
                                                           : QStringLiteral("Switch to automated"));
    bolusButton_->setEnabled(s.deliveryPermitted);
}

void MainWindow::refreshEventLog() {
    const std::vector<EventRecord>& records = controller_.log().records();
    // Append only what is new — the log itself never rewrites history, and neither does the view.
    for (std::size_t i = loggedRows_; i < records.size(); ++i) {
        const EventRecord& r = records[i];
        const int row = eventTable_->rowCount();
        eventTable_->insertRow(row);
        eventTable_->setItem(row, 0, new QTableWidgetItem(QString::number(r.sequence)));
        eventTable_->setItem(row, 1, new QTableWidgetItem(formatClock(r.timestamp)));
        eventTable_->setItem(
            row, 2,
            new QTableWidgetItem(QString::fromUtf8(describe(r.type)) +
                                 (r.detail != nullptr
                                      ? QStringLiteral(" — ") + QString::fromUtf8(r.detail)
                                      : QString())));
        eventTable_->setItem(row, 3,
                             new QTableWidgetItem(r.magnitude != 0.0
                                                      ? QString::number(r.magnitude, 'f', 3)
                                                      : QString()));
    }
    if (records.size() != loggedRows_) {
        loggedRows_ = records.size();
        eventTable_->scrollToBottom();
    }
}

void MainWindow::openBolusWizard() {
    BolusWizardDialog dialog(controller_, this);
    dialog.exec();
    refresh();
    refreshEventLog();
}

void MainWindow::toggleSuspend() {
    const app::PumpStatus s = controller_.status();
    const Status result = s.deliveryPermitted ? controller_.suspend() : controller_.resume();

    if (!result.isOk()) {
        alarmLabel_->setText(QString::fromUtf8(result.error().message()));
        alarmBanner_->show();
    }
    refresh();
    refreshEventLog();
}

void MainWindow::toggleMode() {
    const app::PumpStatus s = controller_.status();
    const Mode target = s.mode == Mode::AutomatedDelivery ? Mode::Manual : Mode::AutomatedDelivery;
    static_cast<void>(controller_.selectMode(target));
    refresh();
    refreshEventLog();
}

void MainWindow::acknowledgeAlarms() {
    // Copy first: acknowledging mutates the active list.
    std::vector<AlarmCode> pending;
    for (const ActiveAlarm& a : controller_.alarms().active()) {
        if (a.severity == Severity::Alarm && !a.acknowledged) {
            pending.push_back(a.code);
        }
    }
    for (AlarmCode code : pending) {
        static_cast<void>(controller_.acknowledgeAlarm(code));
    }
    refresh();
    refreshEventLog();
}

} // namespace pump::ui

#include "ui/bolus_wizard_dialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace pump::ui {

namespace {

QString units(Units value) {
    return QString::number(value.count(), 'f', 2) + QStringLiteral(" U");
}

QLabel* makeValueLabel() {
    auto* label = new QLabel(QStringLiteral("—"));
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return label;
}

} // namespace

BolusWizardDialog::BolusWizardDialog(app::PumpController& controller, QWidget* parent)
    : QDialog(parent), controller_(controller) {
    setWindowTitle(QStringLiteral("Bolus — simulation only"));
    setModal(true);

    const app::PumpStatus status = controller_.status();

    carbsInput_ = new QDoubleSpinBox;
    carbsInput_->setRange(0.0, 300.0);
    carbsInput_->setDecimals(0);
    carbsInput_->setSuffix(QStringLiteral(" g"));

    glucoseInput_ = new QDoubleSpinBox;
    glucoseInput_->setRange(20.0, 600.0);
    glucoseInput_->setDecimals(0);
    glucoseInput_->setSuffix(QStringLiteral(" mg/dL"));
    glucoseInput_->setValue(status.glucoseValid ? status.glucose.count() : 120.0);

    extendedEnabled_ = new QCheckBox(QStringLiteral("Extend part of this bolus over time"));

    immediatePercent_ = new QSpinBox;
    immediatePercent_->setRange(0, 100);
    immediatePercent_->setValue(50);
    immediatePercent_->setSuffix(QStringLiteral(" %"));
    immediatePercent_->setEnabled(false);

    extendedDuration_ = new QSpinBox;
    extendedDuration_->setRange(15, 480);
    extendedDuration_->setSingleStep(15);
    extendedDuration_->setValue(120);
    extendedDuration_->setSuffix(QStringLiteral(" min"));
    extendedDuration_->setEnabled(false);

    carbPortionLabel_ = makeValueLabel();
    correctionPortionLabel_ = makeValueLabel();
    iobLabel_ = makeValueLabel();
    recommendedLabel_ = makeValueLabel();

    QFont recommendedFont = recommendedLabel_->font();
    recommendedFont.setPointSize(recommendedFont.pointSize() + 6);
    recommendedFont.setBold(true);
    recommendedLabel_->setFont(recommendedFont);

    messageLabel_ = new QLabel;
    messageLabel_->setWordWrap(true);
    messageLabel_->setObjectName(QStringLiteral("message"));

    auto* inputs = new QFormLayout;
    inputs->addRow(QStringLiteral("Carbohydrate"), carbsInput_);
    inputs->addRow(QStringLiteral("Glucose"), glucoseInput_);

    auto* breakdown = new QFormLayout;
    const TherapySettings& therapy = controller_.therapy();
    breakdown->addRow(
        QStringLiteral("Carb portion  (carbs ÷ ICR %1 g/U)").arg(therapy.icr.count(), 0, 'f', 1),
        carbPortionLabel_);
    breakdown->addRow(QStringLiteral("Correction  ((BG − %1) ÷ CF %2)")
                          .arg(therapy.targetBg.count(), 0, 'f', 0)
                          .arg(therapy.correctionFactor.count(), 0, 'f', 0),
                      correctionPortionLabel_);
    breakdown->addRow(QStringLiteral("Less insulin on board"), iobLabel_);
    breakdown->addRow(QStringLiteral("Recommended"), recommendedLabel_);

    auto* separator = new QFrame;
    separator->setFrameShape(QFrame::HLine);

    auto* extendedRows = new QFormLayout;
    extendedRows->addRow(QStringLiteral("Deliver now"), immediatePercent_);
    extendedRows->addRow(QStringLiteral("Spread the rest over"), extendedDuration_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    deliverButton_ = buttons->addButton(QStringLiteral("Deliver"), QDialogButtonBox::AcceptRole);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(inputs);
    layout->addWidget(separator);
    layout->addLayout(breakdown);
    layout->addWidget(extendedEnabled_);
    layout->addLayout(extendedRows);
    layout->addWidget(messageLabel_);
    layout->addWidget(buttons);

    connect(carbsInput_, &QDoubleSpinBox::valueChanged, this, &BolusWizardDialog::recalculate);
    connect(glucoseInput_, &QDoubleSpinBox::valueChanged, this, &BolusWizardDialog::recalculate);
    connect(extendedEnabled_, &QCheckBox::toggled, this, [this](bool on) {
        immediatePercent_->setEnabled(on);
        extendedDuration_->setEnabled(on);
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(deliverButton_, &QPushButton::clicked, this, &BolusWizardDialog::deliver);

    recalculate();
}

void BolusWizardDialog::recalculate() {
    const auto preview =
        controller_.previewBolus(Grams{carbsInput_->value()}, MgPerDl{glucoseInput_->value()});

    if (!preview.isOk()) {
        carbPortionLabel_->setText(QStringLiteral("—"));
        correctionPortionLabel_->setText(QStringLiteral("—"));
        iobLabel_->setText(QStringLiteral("—"));
        recommendedLabel_->setText(QStringLiteral("—"));
        messageLabel_->setText(QString::fromUtf8(preview.error().message()));
        deliverButton_->setEnabled(false);
        return;
    }

    const BolusBreakdown& b = preview.value();
    carbPortionLabel_->setText(units(b.carbPortion));
    correctionPortionLabel_->setText(units(b.correctionPortion));
    iobLabel_->setText(QStringLiteral("− ") + units(b.iobSubtracted));
    recommendedLabel_->setText(units(b.recommended));

    if (b.clampedAtZero) {
        messageLabel_->setText(
            QStringLiteral("Insulin on board already exceeds the calculated requirement, so the "
                           "recommendation is held at zero."));
    } else {
        messageLabel_->clear();
    }

    deliverButton_->setEnabled(b.recommended > Units::zero());
}

void BolusWizardDialog::deliver() {
    const auto preview =
        controller_.previewBolus(Grams{carbsInput_->value()}, MgPerDl{glucoseInput_->value()});
    if (!preview.isOk()) {
        messageLabel_->setText(QString::fromUtf8(preview.error().message()));
        return;
    }

    const Units recommended = preview.value().recommended;

    if (extendedEnabled_->isChecked()) {
        ExtendedBolusPlan plan;
        plan.total = recommended;
        plan.immediateFraction = static_cast<double>(immediatePercent_->value()) / 100.0;
        plan.duration = Minutes{extendedDuration_->value()};

        const auto started = controller_.startExtendedBolus(plan);
        if (!started.isOk()) {
            // The safety monitor refused it — show exactly why, and stay open.
            messageLabel_->setText(QStringLiteral("Not delivered: ") +
                                   QString::fromUtf8(started.error().message()));
            return;
        }
        accept();
        return;
    }

    const auto delivered = controller_.deliverBolus(recommended);
    if (!delivered.isOk()) {
        messageLabel_->setText(QStringLiteral("Not delivered: ") +
                               QString::fromUtf8(delivered.error().message()));
        return;
    }
    accept();
}

} // namespace pump::ui

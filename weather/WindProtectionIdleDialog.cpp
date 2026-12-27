#include "WindProtectionIdleDialog.h"

#include "AppSettings.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

WindProtectionIdleDialog::WindProtectionIdleDialog(QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("windProtectionIdleDialog"));
    setWindowTitle(tr("Auto wind protection"));
    setWindowModality(Qt::WindowModal);
    resize(440, 150);

    auto *layout = new QVBoxLayout(this);
    auto *label = new QLabel(tr("Minutes without rotor operation (0 disables)"), this);
    m_minutes = new QSpinBox(this);
    m_minutes->setObjectName(QStringLiteral("windProtectionIdleMinutes"));
    m_minutes->setRange(0, AppSettings::maximumWindProtectionIdleMinutes());
    m_minutes->setSuffix(tr(" min"));
    m_minutes->setValue(AppSettings().windProtectionIdleMinutes());
    label->setBuddy(m_minutes);
    layout->addWidget(label);
    layout->addWidget(m_minutes);
    layout->addStretch(1);

    auto *buttons = new QDialogButtonBox(this);
    buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
    auto *save = buttons->addButton(tr("Save"), QDialogButtonBox::AcceptRole);
    save->setObjectName(QStringLiteral("saveWindProtectionIdle"));
    save->setDefault(true);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted,
            this, &WindProtectionIdleDialog::saveMinutes);
}

void WindProtectionIdleDialog::saveMinutes()
{
    m_minutes->interpretText();
    if (!AppSettings().setWindProtectionIdleMinutes(m_minutes->value())) {
        QMessageBox::warning(this, tr("Auto wind protection"),
                             tr("Could not save the wind protection idle timeout."));
        return;
    }
    accept();
}

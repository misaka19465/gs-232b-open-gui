#pragma once

#include <QDialog>

class QSpinBox;

/** @brief 设置旋转器空闲多少分钟后自动切换到抗风模式。 */
class WindProtectionIdleDialog final : public QDialog
{
    Q_OBJECT

public:
    /** @brief 创建并载入已保存的空闲分钟数。 */
    explicit WindProtectionIdleDialog(QWidget *parent = nullptr);

private:
    void saveMinutes();

    QSpinBox *m_minutes;
};

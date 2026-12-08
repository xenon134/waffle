#include "bottombar.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>

namespace {
// Values unchanged from the pre-refactor code.
constexpr int BarHeight = 50;
const QString BarStyle = QStringLiteral("background-color: #EEF3FA; color: white;");
const QString ButtonStyle = QStringLiteral("background-color: #fff; color: black; border: 1px solid #cccccc; padding: 5px 15px; border-radius: 3px;");
const QString LeftStyle = QStringLiteral("font-family: 'Courier New', monospace; color: black; font-size: 18px;");
const QString StatusStyle = QStringLiteral("color: black; font-size: 18px;");
} // namespace

BottomBar::BottomBar(const QList<BarButtonSpec> &buttons, QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(BarHeight);
    setStyleSheet(BarStyle);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 0, 10, 0);

    // Left info zone (between left edge and buttons)
    m_leftLabel = new QLabel;
    m_leftLabel->setObjectName(QStringLiteral("leftInfoLabel"));
    m_leftLabel->setStyleSheet(LeftStyle);
    m_leftLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_leftLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_leftLabel->setMinimumWidth(0);
    layout->addWidget(m_leftLabel, 1);

    // Center button zone: one table entry per button, same order as the table.
    auto *buttonContainer = new QWidget;
    auto *buttonLayout = new QHBoxLayout(buttonContainer);
    buttonLayout->setContentsMargins(0, 0, 0, 0);
    buttonLayout->setSpacing(10);

    for (const BarButtonSpec &spec : buttons) {
        auto *button = new QPushButton(spec.text);
        button->setObjectName(spec.objectName);
        button->setFocusPolicy(Qt::NoFocus);
        button->setStyleSheet(ButtonStyle);
        if (spec.onClick) connect(button, &QPushButton::clicked, this, spec.onClick);
        buttonLayout->addWidget(button);
        m_buttons << button;
    }

    buttonContainer->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    layout->addWidget(buttonContainer, 0, Qt::AlignCenter);

    // Right info zone (between buttons and right edge)
    m_statusLabel = new QLabel;
    m_statusLabel->setObjectName(QStringLiteral("statusLabel"));
    m_statusLabel->setStyleSheet(StatusStyle);
    m_statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_statusLabel->setMinimumWidth(0);
    layout->addWidget(m_statusLabel, 1, Qt::AlignCenter);
}

void BottomBar::setLeftText(const QString &text)
{
    m_leftLabel->setText(text);
}

void BottomBar::setStatus(const QString &text)
{
    m_statusLabel->setText(text);
}

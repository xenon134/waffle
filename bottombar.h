#pragma once

#include <QList>
#include <QString>
#include <QWidget>

#include <functional>

class QLabel;
class QPushButton;

// One button in the bottom bar's centered row.
struct BarButtonSpec {
    QString text;
    QString objectName;
    std::function<void()> onClick;
};

// The bottom bar: left info label, centered button row and right status label.
class BottomBar : public QWidget
{
    Q_OBJECT

public:
    explicit BottomBar(const QList<BarButtonSpec> &buttons, QWidget *parent = nullptr);

    void setLeftText(const QString &text);
    void setStatus(const QString &text);
    void setBarVisible(bool visible) { setVisible(visible); }

    QLabel *leftLabel() const { return m_leftLabel; }
    QLabel *statusLabel() const { return m_statusLabel; }
    QList<QPushButton *> buttons() const { return m_buttons; }

private:
    QLabel *m_leftLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QList<QPushButton *> m_buttons;
};

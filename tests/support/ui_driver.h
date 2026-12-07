#pragma once

// UiDriver: synthetic input and modal-dialog handling for widget tests.
//
// Static modal calls (QMessageBox, QFileDialog, QMenu::exec) block, so arm the
// driver *before* triggering the action that opens the dialog: it polls with a
// QTimer that fires inside the modal event loop.

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QFileDialog>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QTest>
#include <QTimer>
#include <QWheelEvent>
#include <QWidget>

#include <memory>

class UiDriver {
public:
    // Sends a wheel event with a vertical angle delta to `widget` at `pos`.
    static void sendWheel(QWidget *widget, const QPoint &pos, int deltaY)
    {
        QWheelEvent event(QPointF(pos), QPointF(widget->mapToGlobal(pos)), QPoint(), QPoint(0, deltaY),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(widget, &event);
    }

    // Sends one mouse event at `pos` (widget coordinates).
    static void sendMouse(QWidget *widget, QEvent::Type type, const QPoint &pos,
                          Qt::MouseButton button = Qt::LeftButton,
                          Qt::MouseButtons buttons = Qt::LeftButton)
    {
        QMouseEvent event(type, QPointF(pos), QPointF(widget->mapToGlobal(pos)), button, buttons,
                          Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    }

    // Press, move and release with the left button between two points.
    static void pressMoveRelease(QWidget *widget, const QPoint &from, const QPoint &to)
    {
        sendMouse(widget, QEvent::MouseButtonPress, from);
        sendMouse(widget, QEvent::MouseMove, from, Qt::NoButton, Qt::LeftButton);
        sendMouse(widget, QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
        sendMouse(widget, QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    }

    // Handles the next modal dialog.
    //  - buttonText empty: send Return (activates the default button)
    //  - "!escape": send Escape / reject
    //  - anything else: click the QMessageBox button whose text contains it
    // For QFileDialog: selects filePath (when given) and accepts, or rejects on "!escape".
    static void autoDismissModal(const QString &buttonText = QString(), const QString &filePath = QString())
    {
        auto *timer = new QTimer(qApp);
        timer->setInterval(25);
        auto attempts = std::make_shared<int>(0);
        QObject::connect(timer, &QTimer::timeout, qApp, [timer, buttonText, filePath, attempts]() {
            if (++*attempts > 400) { // 10 s safety net
                timer->stop();
                timer->deleteLater();
                return;
            }
            QWidget *modal = QApplication::activeModalWidget();
            if (!modal) return;

            if (auto *box = qobject_cast<QMessageBox *>(modal)) {
                timer->stop();
                timer->deleteLater();
                if (buttonText == QLatin1String("!escape")) {
                    QTest::keyClick(box, Qt::Key_Escape);
                } else if (buttonText.isEmpty()) {
                    QTest::keyClick(box, Qt::Key_Return);
                } else {
                    for (QAbstractButton *button : box->buttons()) {
                        if (button->text().contains(buttonText)) {
                            button->click();
                            return;
                        }
                    }
                    QTest::keyClick(box, Qt::Key_Escape);
                }
                return;
            }

            if (auto *dialog = qobject_cast<QFileDialog *>(modal)) {
                timer->stop();
                timer->deleteLater();
                if (buttonText == QLatin1String("!escape")) {
                    dialog->reject();
                } else {
                    if (!filePath.isEmpty()) dialog->selectFile(filePath);
                    dialog->accept();
                }
            }
        });
        timer->start();
    }

    // Triggers the context-menu action with exactly `actionText` when the menu shows.
    static void autoPickMenu(const QString &actionText)
    {
        auto *timer = new QTimer(qApp);
        timer->setInterval(25);
        auto attempts = std::make_shared<int>(0);
        QObject::connect(timer, &QTimer::timeout, qApp, [timer, actionText, attempts]() {
            if (++*attempts > 400) {
                timer->stop();
                timer->deleteLater();
                return;
            }
            QWidget *popup = QApplication::activePopupWidget();
            if (!popup) return;
            auto *menu = qobject_cast<QMenu *>(popup);
            if (!menu) return;
            timer->stop();
            timer->deleteLater();
            for (QAction *action : menu->actions()) {
                if (action->text() == actionText) {
                    action->trigger();
                    return;
                }
            }
            menu->close();
        });
        timer->start();
    }
};

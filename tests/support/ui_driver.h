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
#include <QLineEdit>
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
    // The offscreen platform does not maintain activePopupWidget/
    // activeModalWidget reliably, so poll for the first visible widget of a type.
    template <typename T>
    static T *visibleWidget()
    {
        for (QWidget *widget : QApplication::allWidgets())
            if (auto *match = qobject_cast<T *>(widget); match && match->isVisible()) return match;
        return nullptr;
    }

    // Sends a wheel event with a vertical angle delta to `widget` at `pos`.
    static void sendWheel(QWidget *widget, const QPoint &pos, int deltaY)
    {
        QWheelEvent event(QPointF(pos), QPointF(widget->mapToGlobal(pos)), QPoint(), QPoint(0, deltaY),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(widget, &event);
    }

    // Sends a 2D scroll event; pixelDelta (trackpad) wins over angleDelta.
    static void sendWheel2D(QWidget *widget, const QPoint &pos, const QPoint &pixelDelta,
                            const QPoint &angleDelta = QPoint())
    {
        QWheelEvent event(QPointF(pos), QPointF(widget->mapToGlobal(pos)), pixelDelta, angleDelta,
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
            QWidget *modal = visibleWidget<QMessageBox>();
            if (!modal) modal = visibleWidget<QFileDialog>();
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
                // accept()/reject() are protected in QFileDialog; the meta
                // object still exposes the QDialog slots and dispatch is virtual.
                if (buttonText == QLatin1String("!escape")) {
                    QMetaObject::invokeMethod(dialog, "reject", Qt::DirectConnection);
                } else {
                    if (!filePath.isEmpty()) {
                        // selectFile() does not update the line edit synchronously,
                        // so write the chosen name straight into it.
                        if (auto *edit = dialog->findChild<QLineEdit *>("fileNameEdit"))
                            edit->setText(filePath);
                        else
                            dialog->selectFile(filePath);
                    }
                    QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection);
                }
            }
        });
        timer->start();
    }

    // Accepts the next QFileDialog with `filePath`. The overwrite confirmation
    // is suppressed so this is deterministic and leaves no timer behind.
    static void autoAcceptSaveDialog(const QString &filePath)
    {
        auto *timer = new QTimer(qApp);
        timer->setInterval(25);
        auto attempts = std::make_shared<int>(0);
        QObject::connect(timer, &QTimer::timeout, qApp, [timer, filePath, attempts]() {
            if (++*attempts > 400) { // 10 s safety net
                timer->stop();
                timer->deleteLater();
                return;
            }
            QFileDialog *dialog = visibleWidget<QFileDialog>();
            if (!dialog) return;
            timer->stop();
            timer->deleteLater();
            dialog->setOption(QFileDialog::DontConfirmOverwrite, true);
            if (auto *edit = dialog->findChild<QLineEdit *>("fileNameEdit"))
                edit->setText(filePath);
            else
                dialog->selectFile(filePath);
            QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection);
        });
        timer->start();
    }

    // Triggers the context-menu action with exactly `actionText` when the menu
    // shows. If `captured` is given, it receives the menu's action texts.
    static void autoPickMenu(const QString &actionText, QStringList *captured = nullptr)
    {
        auto *timer = new QTimer(qApp);
        timer->setInterval(25);
        auto attempts = std::make_shared<int>(0);
        QObject::connect(timer, &QTimer::timeout, qApp, [timer, actionText, captured, attempts]() {
            if (++*attempts > 400) { // 10 s safety net
                timer->stop();
                timer->deleteLater();
                return;
            }
            QMenu *menu = visibleWidget<QMenu>();
            if (!menu) return;
            if (captured && captured->isEmpty()) {
                for (QAction *action : menu->actions()) *captured << action->text();
            }
            // Keyboard navigation, not QAction::trigger(): only the real
            // activation path closes the menu and gives QMenu::exec a return value.
            if (menu->activeAction() && menu->activeAction()->text() == actionText) {
                QTest::keyClick(menu, Qt::Key_Return);
                timer->stop();
                timer->deleteLater();
                return;
            }
            QTest::keyClick(menu, Qt::Key_Down);
        });
        timer->start();
    }

    // Closes the next popup menu with Escape (used to pin "Esc does nothing").
    static void autoEscapeMenu()
    {
        auto *timer = new QTimer(qApp);
        timer->setInterval(25);
        auto attempts = std::make_shared<int>(0);
        QObject::connect(timer, &QTimer::timeout, qApp, [timer, attempts]() {
            if (++*attempts > 400) {
                timer->stop();
                timer->deleteLater();
                return;
            }
            QMenu *menu = visibleWidget<QMenu>();
            if (!menu) return;
            timer->stop();
            timer->deleteLater();
            QTest::keyClick(menu, Qt::Key_Escape);
        });
        timer->start();
    }
};

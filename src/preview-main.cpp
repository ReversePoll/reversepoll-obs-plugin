#include "reversepoll-dock.hpp"
#include "reversepoll-render.hpp"

#include <QApplication>
#include <QMainWindow>
#include <QDockWidget>
#include <QPainter>
#include <QSettings>
#include <QTemporaryDir>
#include <QToolButton>
#include <QDialog>
#include <QSlider>
#include <QLineEdit>
#include <QTimer>
#include <QSpinBox>
#include <QCheckBox>
#include <QListWidget>
#include <cstdio>

class OverlayPreview final : public QWidget {
public:
    OverlayPreview()
    {
        setMinimumSize(ReversePollOverlayWidth, ReversePollOverlayHeight);
        auto& state = ReversePollState::instance();
        connect(&state, &ReversePollState::questionsChanged, this, [this] { update(); });
        connect(&state, &ReversePollState::appearanceChanged, this, [this] { update(); });
        m_clock.start();
        m_timer.setInterval(16);
        connect(&m_timer, &QTimer::timeout, this, [this] { update(); });
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        for (int y = 0; y < height(); y += 20)
            for (int x = 0; x < width(); x += 20)
                painter.fillRect(x, y, 20, 20, ((x + y) / 20) % 2 ? QColor(80, 80, 80) : QColor(110, 110, 110));
        painter.drawImage(0, 0, m_animator.render(ReversePollState::instance().snapshot(), width(), height(), m_clock.elapsed()));
        if (m_animator.active()) m_timer.start(); else m_timer.stop();
    }
private:
    ReversePollAnimator m_animator;
    QElapsedTimer m_clock;
    QTimer m_timer;
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    auto& state = ReversePollState::instance();
    if (app.arguments().contains("--settings-test")) {
        QTemporaryDir directory;
        if (!directory.isValid()) return 10;
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
        {
            ReversePollDock dock;
            dock.show();
            auto* gear = dock.findChild<QToolButton*>();
            if (!gear || gear->accessibleName() != "Settings") return 11;
            ReversePollQuestion question{"reaction-test", "Author", "Question text", "new", ""};
            question.reactions.insert(QString::fromUtf8("👍"), 2);
            state.setQuestions({question});
            app.processEvents();
            QListWidget* activeList = nullptr;
            for (auto* list : dock.findChildren<QListWidget*>())
                if (list->count() && list->item(0)->data(Qt::UserRole).toString() == "reaction-test") activeList = list;
            if (!activeList) return 19;
            const QImage withText = activeList->viewport()->grab().toImage();
            question.username.clear();
            question.message.clear();
            state.setQuestions({question});
            app.processEvents();
            if (withText == activeList->viewport()->grab().toImage()) return 20;
            auto* slider = dock.findChild<QSlider*>("overlayOpacity");
            if (!slider || slider->isVisible()) return 12;
            gear->click();
            app.processEvents();
            if (!slider->isVisible()) return 13;
            slider->setValue(37);
            if (state.snapshot().backgroundAlpha != qRound(37 * 255.0 / 100)) return 14;
            dock.findChild<QSpinBox*>("overlay/fontSize")->setValue(19);
            dock.findChild<QCheckBox*>("overlay/reactions")->setChecked(false);
            if (state.snapshot().fontSize != 19 || state.snapshot().showReactions) return 17;
        }
        {
            ReversePollDock dock;
            if (dock.findChild<QSlider*>("overlayOpacity")->value() != 37) return 15;
            if (dock.findChild<QSpinBox*>("overlay/fontSize")->value() != 19
                || dock.findChild<QCheckBox*>("overlay/reactions")->isChecked()) return 18;
            QSettings settings(QSettings::IniFormat, QSettings::UserScope, "ReversePoll", "OBSPlugin");
            if (settings.contains("token")) return 16;
        }
        std::puts("PASS: settings hidden behind gear; opacity persisted and restored");
        return 0;
    }
    state.setQuestions({{"demo-1", "Viewer", "How did you start streaming?", "new", ""},
                        {"demo-2", "Зритель", "Пример вопроса на русском языке", "new", ""}});
    if (app.arguments().contains("--self-test")) {
        for (int alpha : {0, 128, 255}) {
            state.setBackgroundAlpha(alpha);
            const QImage image = renderReversePoll(state.snapshot(), 800, 600);
            if (image.pixelColor(0, 0).alpha() != 0 || image.pixelColor(12, 25).alpha() != alpha) return 1;
            bool opaqueText = false;
            for (int y = 18; y < 36; ++y)
                for (int x = 18; x < 180; ++x) {
                    const QColor pixel = image.pixelColor(x, y);
                    if (pixel.red() == 255 && pixel.alpha() == 255) opaqueText = true;
                }
            if (!opaqueText) return 2;
        }
        std::puts("PASS: background alpha 0/128/255, opaque text, transparent canvas");
        return 0;
    }
    QMainWindow window;
    window.setWindowTitle("ReversePoll — overlay preview (checkerboard = transparency)");
    window.setCentralWidget(new OverlayPreview);
    auto* dock = new QDockWidget("ReversePoll", &window);
    dock->setWidget(new ReversePollDock(dock));
    window.addDockWidget(Qt::LeftDockWidgetArea, dock);
    Q_EMIT state.questionsChanged();
    window.show();
    return app.exec();
}

#include "reversepoll-dock.hpp"
#include "reversepoll-state.hpp"
#include "reversepoll-settings.hpp"

#include <QFormLayout>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QSlider>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>
#include <QMenu>
#include <QMessageBox>
#include <QCheckBox>
#include <QSettings>
#include <QToolButton>
#include <QPainter>
#include <QTimer>
#include <QUrl>
#include <QSpinBox>
#include <QApplication>
#include <QScrollArea>
#include <QStyledItemDelegate>
#include <QStyle>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
QString reactionImage(QString emoji)
{
    emoji.remove(QChar(0xfe0e));
    emoji.remove(QChar(0xfe0f));
    if (emoji == QString::fromUtf8("👍")) return ":/reversepoll/reactions/thumbs-up.png";
    if (emoji == QString::fromUtf8("👎")) return ":/reversepoll/reactions/thumbs-down.png";
    if (emoji == QString::fromUtf8("❤")) return ":/reversepoll/reactions/heart.png";
    if (emoji == QString::fromUtf8("🔥")) return ":/reversepoll/reactions/fire.png";
    if (emoji == QString::fromUtf8("😂")) return ":/reversepoll/reactions/laugh.png";
    if (emoji == QString::fromUtf8("🗿")) return ":/reversepoll/reactions/moai.png";
    if (emoji == QString::fromUtf8("😡")) return ":/reversepoll/reactions/angry.png";
    return {};
}

class QuestionItemDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        if (index.data(Qt::UserRole + 3).toMap().isEmpty())
            return QStyledItemDelegate::sizeHint(option, index);
        QStyleOptionViewItem display(option);
        initStyleOption(&display, index);
        display.text = index.data(Qt::UserRole + 4).toString();
        const auto* style = display.widget ? display.widget->style() : QApplication::style();
        QSize size = style->sizeFromContents(QStyle::CT_ItemViewItem, &display, QSize(), display.widget);
        size.rheight() += qMax(18, QFontMetrics(display.font).height()) + 2;
        return size;
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        QStyleOptionViewItem display(option);
        initStyleOption(&display, index);
        const auto reactions = index.data(Qt::UserRole + 3).toMap();
        const auto* style = display.widget ? display.widget->style() : QApplication::style();
        if (!reactions.isEmpty()) {
            QStyleOptionViewItem background(display);
            background.text.clear();
            style->drawControl(QStyle::CE_ItemViewItem, &background, painter, background.widget);
            display.text = index.data(Qt::UserRole + 4).toString();
            display.rect.adjust(0, 0, 0, -qMax(18, QFontMetrics(display.font).height()) - 2);
        }
        style->drawControl(QStyle::CE_ItemViewItem, &display, painter, display.widget);
        if (!reactions.isEmpty()) {
            painter->save();
            QStyleOptionViewItem reactionDisplay(display);
            reactionDisplay.rect = option.rect;
            const QRect textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &reactionDisplay, display.widget);
            painter->setClipRect(textRect);
            painter->setFont(display.font);
            painter->setPen(display.palette.color(display.state & QStyle::State_Selected
                ? QPalette::HighlightedText : QPalette::Text));
            const QFontMetrics metrics(display.font);
            const int height = qMax(18, metrics.height());
            const int y = textRect.bottom() - height + 1;
            int x = textRect.left();
            for (auto it = reactions.cbegin(); it != reactions.cend(); ++it) {
                if (it.value().toInt() <= 0) continue;
                const QImage icon(reactionImage(it.key()));
                if (!icon.isNull()) {
                    painter->drawImage(QRect(x, y + (height - 18) / 2, 18, 18), icon);
                    x += 18;
                } else {
                    painter->drawText(x, y + (height - metrics.height()) / 2 + metrics.ascent(), it.key());
                    x += metrics.horizontalAdvance(it.key());
                }
                const QString count = " " + it.value().toString();
                painter->drawText(x, y + (height - metrics.height()) / 2 + metrics.ascent(), count);
                x += metrics.horizontalAdvance(count + "   ");
            }
            painter->restore();
        }
        if (index.row() + 1 < index.model()->rowCount(index.parent())) {
            painter->save();
            QColor separator = display.palette.color(QPalette::Text);
            separator.setAlpha(45);
            painter->setPen(separator);
            painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());
            painter->restore();
        }
        if (index.data(Qt::UserRole + 1).toString() != "picked_for_answer") return;
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(QColor("#9CA3AF"), 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(QRectF(option.rect).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
        painter->restore();
    }
};
}

ReversePollDock::ReversePollDock(QWidget* parent) : QWidget(parent)
{
    auto* root = new QWidget(this);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(root);
    auto* layout = new QVBoxLayout(root);
    auto* settingsDialog = new QDialog(this);
    settingsDialog->setWindowTitle(tr("ReversePoll settings"));
    settingsDialog->setModal(true);
    settingsDialog->resize(460, 320);
    auto* settingsLayout = new QVBoxLayout(settingsDialog);
    QSettings saved(QSettings::IniFormat, QSettings::UserScope, "ReversePoll", "OBSPlugin");
    auto* form = new QFormLayout;
    m_baseUrl = new QLineEdit(saved.value("apiUrl", "https://reversepoll.com").toString(), settingsDialog);
    m_token = new QLineEdit(settingsDialog); m_token->setEchoMode(QLineEdit::Password);
    form->addRow(tr("API URL"), m_baseUrl);
    form->addRow(tr("OBS token (rp_obs_)"), m_token);
    settingsLayout->addLayout(form);

    auto* appearance = new QHBoxLayout;
    appearance->addWidget(new QLabel(tr("Card background opacity"), settingsDialog));
    m_alpha = new QSlider(Qt::Horizontal, settingsDialog); m_alpha->setRange(0, 100);
    m_alpha->setObjectName("overlayOpacity");
    m_alpha->setValue(qBound(0, saved.value("opacity", 88).toInt(), 100));
    appearance->addWidget(m_alpha); settingsLayout->addLayout(appearance);
    auto* percentage = new QLabel(QString::number(m_alpha->value()) + "%", settingsDialog);
    appearance->addWidget(percentage);

    auto* designPanel = new QWidget(settingsDialog);
    auto* design = new QFormLayout(designPanel);
    auto spin = [&](const QString& label, const QString& key, int minimum, int maximum, int fallback) {
        auto* input = new QSpinBox(settingsDialog);
        input->setObjectName(key);
        input->setRange(minimum, maximum);
        input->setValue(saved.value(key, fallback).toInt());
        design->addRow(label, input);
        return input;
    };
    auto* radius = spin(tr("Card radius"), "overlay/radius", 0, 24, 8);
    auto* spacing = spin(tr("Card spacing"), "overlay/spacing", 4, 32, 8);
    auto* padding = spin(tr("Card padding"), "overlay/padding", 8, 24, 12);
    auto* fontSize = spin(tr("Question font size (px)"), "overlay/fontSize", 12, 28, 15);
    auto toggle = [&](const QString& label, const QString& key, bool fallback) {
        auto* input = new QCheckBox(label, settingsDialog);
        input->setObjectName(key);
        input->setChecked(saved.value(key, fallback).toBool());
        design->addRow(input);
        return input;
    };
    auto* username = toggle(tr("Show username"), "overlay/username", true);
    auto* reactions = toggle(tr("Show reactions"), "overlay/reactions", true);
    bool systemAnimations = QApplication::isEffectEnabled(Qt::UI_AnimateCombo);
#ifdef Q_OS_WIN
    BOOL enabled = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0)) systemAnimations = enabled;
#endif
    auto* animations = toggle(tr("Animate cards (disable for reduced motion)"), "overlay/animations", systemAnimations);
    auto* designScroll = new QScrollArea(settingsDialog);
    designScroll->setWidgetResizable(true);
    designScroll->setWidget(designPanel);
    designScroll->setMinimumHeight(180);
    designScroll->setMaximumHeight(260);
    settingsLayout->addWidget(designScroll);
    auto* resetDesign = new QPushButton(tr("Reset overlay appearance"), settingsDialog);
    settingsLayout->addWidget(resetDesign);
    connect(resetDesign, &QPushButton::clicked, this, [this, radius, spacing, padding, fontSize, username, reactions, animations, systemAnimations] {
        m_alpha->setValue(88);
        radius->setValue(8); spacing->setValue(8); padding->setValue(12); fontSize->setValue(15);
        username->setChecked(true); reactions->setChecked(true); animations->setChecked(systemAnimations);
    });
    auto applyDesign = [radius, spacing, padding, fontSize, username, reactions, animations] {
        auto& state = ReversePollState::instance();
        state.setAppearance(radius->value(), spacing->value(), padding->value(), fontSize->value(),
                            username->isChecked(), reactions->isChecked(), animations->isChecked());
        QSettings preferences(QSettings::IniFormat, QSettings::UserScope, "ReversePoll", "OBSPlugin");
        for (auto* input : {radius, spacing, padding, fontSize}) preferences.setValue(input->objectName(), input->value());
        for (auto* input : {username, reactions, animations}) preferences.setValue(input->objectName(), input->isChecked());
    };
    applyDesign();
    for (auto* input : {radius, spacing, padding, fontSize}) connect(input, &QSpinBox::valueChanged, this, applyDesign);
    for (auto* input : {username, reactions, animations}) connect(input, &QCheckBox::toggled, this, applyDesign);

    auto* autoConnect = new QCheckBox(tr("Remember token securely and connect on startup"), settingsDialog);
    autoConnect->setChecked(saved.value("autoConnect", false).toBool());
    settingsLayout->addWidget(autoConnect);
    auto* settingsNotice = new QLabel(settingsDialog);
    settingsNotice->setTextFormat(Qt::PlainText);
    settingsNotice->setWordWrap(true);
    settingsLayout->addWidget(settingsNotice);
    auto* refresh = new QPushButton(tr("Save and connect / reconnect"), settingsDialog);
    settingsLayout->addWidget(refresh);
    auto* disconnect = new QPushButton(tr("Disconnect"), settingsDialog);
    settingsLayout->addWidget(disconnect);
    auto* forget = new QPushButton(tr("Forget saved token"), settingsDialog);
    settingsLayout->addWidget(forget);
    auto* demo = new QPushButton(tr("Load demo questions (no API)"), settingsDialog);
    settingsLayout->addWidget(demo);
    auto* closeSettings = new QDialogButtonBox(QDialogButtonBox::Close, settingsDialog);
    settingsLayout->addWidget(closeSettings);
    connect(closeSettings, &QDialogButtonBox::rejected, settingsDialog, &QDialog::reject);
    auto* status = new QLabel(root);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    auto* header = new QHBoxLayout;
    header->addWidget(status, 1);
    auto* settingsButton = new QToolButton(root);
    settingsButton->setToolTip(tr("Settings"));
    settingsButton->setAccessibleName(tr("Settings"));
    // Draw the gear rather than relying on a platform emoji font.
    QPixmap gear(48, 48);
    gear.fill(Qt::transparent);
    {
        QPainter painter(&gear);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(palette().color(QPalette::ButtonText), 4));
        painter.translate(24, 24);
        painter.drawEllipse(QPointF(0, 0), 12, 12);
        painter.drawEllipse(QPointF(0, 0), 4, 4);
        for (int i = 0; i < 8; ++i) {
            painter.drawLine(QPointF(0, -13), QPointF(0, -19));
            painter.rotate(45);
        }
    }
    settingsButton->setIcon(QIcon(gear));
    header->addWidget(settingsButton);
    layout->addLayout(header);
    connect(settingsButton, &QToolButton::clicked, settingsDialog, &QDialog::show);
    connect(ReversePollState::instance().api(), &ReversePollApi::operationFailed, settingsDialog,
            [settingsNotice](const QString& message) { settingsNotice->setText(message); });
    auto* composeDialog = new QDialog(this);
    composeDialog->setWindowTitle(tr("New question / message"));
    composeDialog->setModal(true);
    composeDialog->resize(420, 240);
    auto* composeLayout = new QVBoxLayout(composeDialog);
    auto* composer = new QPlainTextEdit(composeDialog);
    composer->setPlaceholderText(tr("Question / message to your channel"));
    composeLayout->addWidget(composer);
    auto* composeError = new QLabel(composeDialog);
    composeError->setTextFormat(Qt::PlainText);
    composeError->setWordWrap(true);
    composeError->hide();
    composeLayout->addWidget(composeError);
    auto* composeButtons = new QDialogButtonBox(QDialogButtonBox::Cancel, composeDialog);
    auto* send = composeButtons->addButton(tr("Send"), QDialogButtonBox::ActionRole);
    composeLayout->addWidget(composeButtons);
    connect(composeButtons, &QDialogButtonBox::rejected, composeDialog, &QDialog::reject);
    auto* api = ReversePollState::instance().api();
    connect(send, &QPushButton::clicked, composeDialog, [composer, composeError, send, api] {
        const QString message = composer->toPlainText().trimmed();
        if (message.isEmpty() || message.toUcs4().size() > 4096) {
            composeError->setText(tr("Enter a message of 1–4096 characters."));
            composeError->show();
            return;
        }
        composeError->hide();
        send->setEnabled(false);
        send->setText(tr("Sending…"));
        composer->setReadOnly(true);
        api->createQuestion(message);
    });
    connect(api, &ReversePollApi::operationFailed, composeDialog, [composeError, send](const QString& message) {
        if (send->isEnabled()) return;
        composeError->setText(message);
        composeError->show();
    });
    connect(api, &ReversePollApi::questionSubmissionFinished, composeDialog,
            [composeDialog, composer, composeError, send, status](bool success) {
        send->setEnabled(true);
        send->setText(tr("Send"));
        composer->setReadOnly(false);
        if (success) {
            composer->clear();
            composeError->hide();
            composeDialog->accept();
            status->setText(tr("Question / message sent."));
        }
    });
    auto* tabs = new QTabWidget(root);
    m_active = new QListWidget(tabs); m_answered = new QListWidget(tabs);
    m_active->setItemDelegate(new QuestionItemDelegate(m_active));
    m_answered->setItemDelegate(new QuestionItemDelegate(m_answered));
    auto* activeTab = new QWidget(tabs);
    auto* answeredTab = new QWidget(tabs);
    auto addPage = [this, composeDialog, composer](QWidget* tab, QListWidget* list, const QString& kind) {
        auto* box = new QVBoxLayout(tab);
        box->addWidget(list);
        auto* buttons = new QHBoxLayout;
        auto* previous = new QPushButton(tr("Previous"), tab);
        auto* next = new QPushButton(tr("Next"), tab);
        auto* reload = new QPushButton(tr("Reload page"), tab);
        auto* newQuestion = new QPushButton(tr("New question…"), tab);
        auto* pageLabel = new QLabel("1", tab);
        previous->setEnabled(false);
        next->setEnabled(false);
        buttons->addWidget(previous); buttons->addWidget(pageLabel); buttons->addWidget(next);
        buttons->addWidget(reload);
        buttons->addWidget(newQuestion);
        connect(newQuestion, &QPushButton::clicked, composeDialog, [composeDialog, composer] {
            composeDialog->show();
            composeDialog->raise();
            composeDialog->activateWindow();
            composer->setFocus();
        });
        box->addLayout(buttons);
        auto* api = ReversePollState::instance().api();
        connect(reload, &QPushButton::clicked, api, &ReversePollApi::refresh);
        connect(api, &ReversePollApi::loadingChanged, tab, [reload](bool loading) {
            reload->setText(loading ? tr("Loading…") : tr("Reload page"));
            reload->setEnabled(!loading);
        });
        connect(api, &ReversePollApi::pageWindowChanged, pageLabel, [pageLabel] {
            if (!pageLabel->text().endsWith(" *")) pageLabel->setText(pageLabel->text() + " *");
            pageLabel->setToolTip(tr("List membership changed. Reload to restore exact page boundaries."));
        });
        connect(previous, &QPushButton::clicked, this, [api, kind] { api->changePage(kind, -1); });
        connect(next, &QPushButton::clicked, this, [api, kind] { api->changePage(kind, 1); });
        connect(api, &ReversePollApi::pageReady, tab, [kind, previous, next, pageLabel](QString status, int page, bool more) {
            if (kind != status) return;
            previous->setEnabled(page > 1); next->setEnabled(more); pageLabel->setText(QString::number(page));
        });
    };
    addPage(activeTab, m_active, "active");
    addPage(answeredTab, m_answered, "answered");
    auto* scrollControls = new QHBoxLayout;
    scrollControls->addWidget(new QLabel(tr("Overlay scroll"), activeTab));
    auto* scrollUp = new QPushButton(tr("Up"), activeTab);
    auto* scrollDown = new QPushButton(tr("Down"), activeTab);
    auto* scroll = new QSlider(Qt::Horizontal, activeTab);
    scroll->setObjectName("overlayScroll");
    scroll->setAccessibleName(tr("Overlay scroll"));
    scroll->setRange(0, 0);
    scrollControls->addWidget(scrollUp);
    scrollControls->addWidget(scroll, 1);
    scrollControls->addWidget(scrollDown);
    activeTab->layout()->addItem(scrollControls);
    auto& scrollState = ReversePollState::instance();
    auto updateScroll = [&scrollState, scroll, scrollUp, scrollDown] {
        const auto snapshot = scrollState.snapshot();
        int count = 0;
        for (const auto& q : snapshot.questions) if (q.status != "picked_for_answer") ++count;
        scroll->setRange(0, qMax(0, count - 1));
        scroll->setValue(snapshot.overlayScroll);
        scrollUp->setEnabled(snapshot.overlayScroll > 0);
        scrollDown->setEnabled(snapshot.overlayScroll < scroll->maximum());
    };
    connect(scroll, &QSlider::valueChanged, this, [&scrollState](int value) { scrollState.setOverlayScroll(value); });
    connect(scrollUp, &QPushButton::clicked, this, [scroll] { scroll->setValue(scroll->value() - 1); });
    connect(scrollDown, &QPushButton::clicked, this, [scroll] { scroll->setValue(scroll->value() + 1); });
    connect(&scrollState, &ReversePollState::questionsChanged, this, updateScroll);
    connect(&scrollState, &ReversePollState::appearanceChanged, this, updateScroll);
    updateScroll();
    tabs->addTab(activeTab, tr("Questions")); tabs->addTab(answeredTab, tr("Answered"));
    layout->addWidget(tabs, 1);

    auto& state = ReversePollState::instance();
    state.setBackgroundAlpha(qRound(m_alpha->value() * 255.0 / 100));
    connect(m_alpha, &QSlider::valueChanged, this, [percentage, &state](int value) {
        percentage->setText(QString::number(value) + "%");
        state.setBackgroundAlpha(qRound(value * 255.0 / 100));
        QSettings saved(QSettings::IniFormat, QSettings::UserScope, "ReversePoll", "OBSPlugin");
        saved.setValue("opacity", value);
    });
    connect(demo, &QPushButton::clicked, this, [&state, status]() {
        state.api()->stop();
        state.setQuestions({{"demo-1", "Viewer", "How did you start streaming?", "new", ""},
                            {"demo-2", "Зритель", "Тест прозрачности: имя и текст остаются непрозрачными.", "new", ""}});
        status->setText(tr("Demo data. Connect to load questions from the API."));
    });
    connect(&state, &ReversePollState::questionsChanged, this, [this, &state]() {
        renderQuestions(m_active, state.snapshot().questions, true);
    });
    connect(state.api(), &ReversePollApi::operationFailed, status, &QLabel::setText);
    connect(state.api(), &ReversePollApi::connectionChanged, status, &QLabel::setText);
    connect(disconnect, &QPushButton::clicked, this, [&state, autoConnect] {
        state.api()->stop();
        autoConnect->setChecked(false);
        QSettings saved(QSettings::IniFormat, QSettings::UserScope, "ReversePoll", "OBSPlugin");
        saved.setValue("autoConnect", false);
    });
    connect(forget, &QPushButton::clicked, this, [this, autoConnect, settingsNotice, &state] {
        QSettings saved(QSettings::IniFormat, QSettings::UserScope, "ReversePoll", "OBSPlugin");
        const auto origin = saved.value("credentialOrigin").toString();
        if (!origin.isEmpty() && !ReversePollCredentials::remove(origin)) {
            settingsNotice->setText(tr("Could not remove the saved token. Unlock your system keyring and try again."));
            return;
        }
        saved.remove("credentialOrigin");
        saved.setValue("autoConnect", false);
        autoConnect->setChecked(false);
        m_token->clear();
        state.api()->stop();
        settingsNotice->setText(tr("Saved token removed."));
    });
    auto addMenu = [this](QListWidget* list, bool answered) {
        list->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(list, &QWidget::customContextMenuRequested, this, [this, list, answered](QPoint point) {
            auto* item = list->itemAt(point);
            if (!item) return;
            const QString id = item->data(Qt::UserRole).toString();
            if (id.startsWith("demo-")) return;
            const QString questionStatus = item->data(Qt::UserRole + 1).toString();
            const QString answerText = item->data(Qt::UserRole + 2).toString();
            QMenu menu(this);
            auto* pick = answered ? nullptr : menu.addAction(tr("Pick for answer"));
            auto* unpick = answered ? nullptr : menu.addAction(tr("Cancel selection"));
            if (pick) pick->setEnabled(questionStatus == "new");
            if (unpick) unpick->setEnabled(questionStatus == "picked_for_answer");
            auto* answer = menu.addAction(answered ? tr("Edit answer") : tr("Mark answered…"));
            auto* remove = answered ? nullptr : menu.addAction(tr("Delete question…"));
            auto* selected = menu.exec(list->viewport()->mapToGlobal(point));
            if (!selected) return;
            auto* api = ReversePollState::instance().api();
            if (selected == pick) api->pick(id);
            else if (selected == unpick) api->unpick(id);
            else if (selected == answer) {
                bool ok = false;
                const QString text = QInputDialog::getMultiLineText(this, tr("Answer"), tr("Answer text (optional)"), answerText, &ok);
                if (ok && text.size() <= 10000) {
                    if (answered) api->updateAnswer(id, text);
                    else api->markAnswered(id, text);
                } else if (ok) QMessageBox::warning(this, tr("Answer"), tr("Maximum answer length: 10000 characters."));
            } else if (selected == remove && QMessageBox::question(this, tr("Delete question"), tr("Delete this question?")) == QMessageBox::Yes) api->remove(id);
        });
    };
    addMenu(m_active, false);
    addMenu(m_answered, true);
    connect(m_active, &QListWidget::itemDoubleClicked, this, [](QListWidgetItem* item) {
        const QString id = item->data(Qt::UserRole).toString();
        if (!id.startsWith("demo-")) ReversePollState::instance().api()->pick(id);
    });
    connect(refresh, &QPushButton::clicked, this, [this, &state, autoConnect, settingsNotice]() {
        QString origin = m_baseUrl->text().trimmed();
        while (origin.endsWith('/')) origin.chop(1);
        const QUrl url(origin);
        const QString token = m_token->text().trimmed();
        if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty()
            || (url.scheme() != "https" && !(url.scheme() == "http" && (url.host() == "127.0.0.1" || url.host() == "localhost")))
            || !token.startsWith("rp_obs_") || token.size() != 71) {
            settingsNotice->setText(tr("Enter a valid HTTPS API URL and OBS token (HTTP is allowed only on localhost)."));
            return;
        }
        QSettings saved(QSettings::IniFormat, QSettings::UserScope, "ReversePoll", "OBSPlugin");
        saved.setValue("apiUrl", origin);
        bool remember = autoConnect->isChecked();
        if (remember && !ReversePollCredentials::write(origin, token)) {
            remember = false;
            autoConnect->setChecked(false);
            settingsNotice->setText(tr("Connected for this session only: secure token storage is unavailable. On Linux install libsecret-tools and unlock a Secret Service keyring, then save again."));
        } else settingsNotice->clear();
        saved.setValue("autoConnect", remember);
        if (remember) saved.setValue("credentialOrigin", origin);
        saved.sync();
        state.api()->configure(origin, token);
        state.api()->refresh();
    });
    connect(state.api(), &ReversePollApi::answeredQuestionsReady, this,
             [this](const QVector<ReversePollQuestion>& questions) { renderQuestions(m_answered, questions, false); });
    QTimer::singleShot(0, this, [this, autoConnect, settingsNotice, status] {
        QSettings saved(QSettings::IniFormat, QSettings::UserScope, "ReversePoll", "OBSPlugin");
        if (!autoConnect->isChecked()) return;
        const QString origin = saved.value("credentialOrigin").toString();
        if (origin != m_baseUrl->text()) return;
        const QString token = ReversePollCredentials::read(origin);
        if (token.isEmpty()) {
            settingsNotice->setText(tr("Saved token is unavailable. Unlock your system keyring or enter the token again."));
            status->setText(tr("Automatic connection unavailable. Open Settings to unlock or replace the saved token."));
            return;
        }
        m_token->setText(token);
        auto* api = ReversePollState::instance().api();
        api->configure(origin, token);
        api->refresh();
    });
}

void ReversePollDock::renderQuestions(QListWidget* list, const QVector<ReversePollQuestion>& questions, bool actions)
{
    const QString selectedId = list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : QString();
    list->clear();
    for (const auto& question : questions) {
        const QString prefix = question.status == "picked_for_answer" ? tr("[Selected] ") : QString();
        const QString questionText = prefix + QString("%1: %2").arg(question.username, question.message);
        auto* row = new QListWidgetItem(questionText, list);
        if (!question.reactions.isEmpty()) row->setText(row->text() + "\n" + question.reactionSummary());
        row->setData(Qt::UserRole, question.id);
        row->setData(Qt::UserRole + 1, question.status);
        row->setData(Qt::UserRole + 2, question.answerText);
        QVariantMap reactions;
        for (auto it = question.reactions.cbegin(); it != question.reactions.cend(); ++it)
            reactions.insert(it.key(), it.value());
        row->setData(Qt::UserRole + 3, reactions);
        row->setData(Qt::UserRole + 4, questionText);
        if (question.id == selectedId) list->setCurrentItem(row);
    }
    Q_UNUSED(actions);
}

#include "gui/OutputSelector.h"
#include "LooperWindow.h"
#include "ui_LooperWindow.h"
#include "NinjamController.h"
#include "gui/GuiUtils.h"
#include "Utils.h"
#include "MainController.h"
#include "persistence/Settings.h"
#include "file/FileUtils.h"
#include "IconFactory.h"
//#include "looper/LooperPersistence.h"

#include <QGridLayout>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QWindow>
#include <QSpinBox>
#include <QCheckBox>
#include <QKeyEvent>
#include <QInputDialog>
#include <QMenu>
#include <QStandardItemModel>
#include <QFileDialog>
#include <QMessageBox>

using controller::MainController;
using controller::NinjamController;
using audio::LoopInfo;
using audio::LoopLoader;
using audio::SamplesBuffer;

LooperWindow::LooperWindow(QWidget *parent, MainController *mainController) :
    QDialog(parent),
    ui(new Ui::LooperWindow),
    mainController(mainController),
    looper(nullptr),
    currentBeat(-1)
{
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint); // remove help/question marker

#ifdef Q_OS_MAC
    setWindowFlags(windowFlags() | Qt::Popup);
#endif

    ui->setupUi(this);

    QGridLayout *layout = new QGridLayout();
    layout->setSpacing(12);
    layout->setContentsMargins(6, 6, 6, 6);
    ui->layersWidget->setLayout(layout);

    // set as non resizable
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setMinimumSize(size());
    setMaximumSize(size());
    setSizeGripEnabled(false);

    initializeControls();

    // this alignments are not available in QtCreator UI designer
    ui->widgetBottom->layout()->setAlignment(ui->modeControlsLayout, Qt::AlignBottom);
    ui->widgetBottom->layout()->setAlignment(ui->layerControlsLayout, Qt::AlignBottom);


    QMenu *loadMenu = new QMenu();
    ui->loadButton->setMenu(loadMenu);
    connect(loadMenu, &QMenu::aboutToShow, this, &LooperWindow::showLoadMenu);

    ui->mainLevelSlider->setOrientation(Qt::Vertical);
    ui->mainVolumeLayout->removeWidget(ui->mainLevelSlider);
    masterMute = new QPushButton(tr("M"), this);
    masterSolo = new QPushButton(tr("S"), this);
    masterMute->setObjectName("muteButton");
    masterSolo->setObjectName("soloButton");
    masterMute->setToolTip(tr("Mute loop playback locally and in the room"));
    masterSolo->setToolTip(tr("Solo loop playback locally only"));
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(2);
    for (auto *button : {masterMute, masterSolo}) {
        button->setAccessibleName(button->toolTip());
        button->setCheckable(true);
        button->setFixedSize(22, 22);
        button->setFocusPolicy(Qt::NoFocus);
        buttons->addWidget(button);
    }
    ui->mainVolumeLayout->addLayout(buttons);
    auto *masterFader = ui->mainLevelSlider->createFaderLayout(tr("Looper master"));
    masterFader->setAlignment(ui->mainLevelSlider, Qt::AlignHCenter);
    ui->mainVolumeLayout->addLayout(masterFader);
    connect(masterMute, &QPushButton::clicked, this, [this](bool on) {
        if (looper) looper->setMasterMuted(on);
    });
    connect(masterSolo, &QPushButton::clicked, this, [this](bool on) {
        if (looper) looper->setMasterSoloed(on);
    });

    connect(ui->mainLevelSlider, &QSlider::valueChanged, [=](int value){
        if (!looper)
            return;

        float gain = Utils::linearGainToPower(value/100.0);
        looper->setMainGain(gain);
    });
}

void LooperWindow::setTintColor(const QColor &color)
{
    this->tintColor = color;

    ui->buttonRec->setIcon(IconFactory::createLooperRecordIcon(color));
    ui->buttonPlay->setIcon(IconFactory::createLooperPlayIcon(color));

    ui->saveButton->setIcon(IconFactory::createLooperSaveIcon(color));
    ui->loadButton->setIcon(IconFactory::createLooperLoadIcon(color));
    ui->resetButton->setIcon(IconFactory::createLooperResetIcon(color));
}

void LooperWindow::changeEvent(QEvent *ev)
{
    if (ev->type() == QEvent::LanguageChange) {

        // translate strings typed directly in LooperWindow.ui file
        ui->retranslateUi(this);

        // translate option checkboxes strings
        translateOptions<Looper::PlayingOption>(ui->groupBoxPlaying->layout());
        translateOptions<Looper::RecordingOption>(ui->groupBoxRecording->layout());

        // translate mode combo box
        for (int i = 0; i < ui->comboBoxPlayMode->count(); ++i) {
            Looper::Mode playMode = static_cast<Looper::Mode>(ui->comboBoxPlayMode->itemData(i).toInt());
            ui->comboBoxPlayMode->setItemText(i, Looper::getModeString(playMode));
        }

        // translate layers pan labels (L & R)
        for (uint l = 0; l < MAX_LOOP_LAYERS; ++l) {
            if (layerViews.contains(l)) {
                layerViews[l].controlsLayout->labelPanL->setText(tr("L"));
                layerViews[l].controlsLayout->labelPanR->setText(tr("R"));
            }
        }
    }

    QDialog::changeEvent(ev);
}

void LooperWindow::showResetMenu()
{
    QMenu *resetMenu = ui->resetButton->menu();
    resetMenu->clear();
    resetMenu->addAction(tr("Reset layers content"), looper, SLOT(resetLayersContent()));
    resetMenu->addAction(tr("Reset layers controls"), this, SLOT(resetLayersControls()));
    resetMenu->addAction(tr("Reset layers content and controls"), this, SLOT(resetAll()));
}

void LooperWindow::keyPressEvent(QKeyEvent *ev)
{
    if (!looper)
        return;

    int key = ev->key();
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        const int layerIndex = key == Qt::Key_0 ? 9 : key - Qt::Key_1;
        if (layerIndex < looper->getLayers())
            looper->selectLayer(layerIndex);
    }
    else {
        bool pressingDelete = key == Qt::Key_Delete;
        if (pressingDelete) {
            looper->clearCurrentLayer();
        }
    }
}

void LooperWindow::paintEvent(QPaintEvent *ev)
{
    QDialog::paintEvent(ev);

    auto ninjamController = mainController->getNinjamController();
    if (!looper || (!roomFrames && !ninjamController))
        return;

    if (looper->isWaitingToRecord()) {

        QPainter painter(this);

        static const QPen pen(QColor(0, 0, 0, 60), 1.0, Qt::DotLine);
        painter.setPen(pen);
        uint bpi = (roomFrames ? roomBpi : ninjamController->getCurrentBpi());
        LooperWavePanel *wavePanel = layerViews[looper->getCurrentLayerIndex()].wavePanel;
        if (!wavePanel)
            return;

        QPointF rectTopLeft = wavePanel->mapTo(this, wavePanel->rect().topLeft());
        QSizeF rectSize = wavePanel->size();
        qreal pixelsPerBeat = (rectSize.width()/static_cast<qreal>(bpi));
        for (uint beat = 0; beat < bpi; ++beat) {
            const qreal x = rectTopLeft.x() + beat * pixelsPerBeat;
            painter.drawLine(QPointF(x, rectTopLeft.y()), QPointF(x, rectTopLeft.y() + rectSize.height()));
        }

        // draw a transparent red rect in current beat when waiting
        if (currentBeat) {
            static const QColor redColor(255, 0, 0, 25);
            const qreal x = rectTopLeft.x() + currentBeat * pixelsPerBeat;
            painter.fillRect(QRectF(x, rectTopLeft.y(), pixelsPerBeat, rectSize.height()), redColor);

            const uint waitBeats = (roomFrames ? roomBpi : ninjamController->getCurrentBpi()) - currentBeat;
            QString text = tr("wait (%1)").arg(QString::number(waitBeats));
            painter.setPen(tintColor);
            painter.drawText(QRectF(rectTopLeft, rectSize), text, QTextOption(Qt::AlignCenter));
        }

        // draw a red border in current layer
        static const QColor redColor(255, 0, 0, 30);
        painter.setPen(redColor);
        painter.drawRect(QRectF(rectTopLeft, QSizeF(wavePanel->width()-1, wavePanel->height()-1)));
    }
}

void LooperWindow::updateDrawings()
{
    if (!looper)
        return;

    if (!looper->isWaitingToRecord()) {
        for (const LayerView &layerView : layerViews.values()) {
            LooperWavePanel *wavePanel = layerView.wavePanel;
            if (wavePanel->isVisible())
                wavePanel->updateDrawings();
        }
    }
    else {
        update(); // paint vertical lines, current beat and wait count
    }

    // Drain every layer, including hidden slots, to avoid replaying old peaks.
    for (auto it = layerViews.cbegin(); it != layerViews.cend(); ++it) {
        const float peak = looper->takeLayerPeak(it.key());
        if (it.value().wavePanel->isVisible()) {
            auto controls = it.value().controlsLayout;
            controls->gainSlider->setPeak(peak, 0.f);
            controls->refreshFades(looper->layerFades(it.key()), looper->layerIsValid(it.key()));
        }
    }

    // update peak meters
    AudioPeak lastPeak = looper->getLastPeak();
    ui->mainLevelSlider->setPeak(lastPeak.getLeftPeak(), lastPeak.getRightPeak(), lastPeak.getLeftRMS(), lastPeak.getRightRMS());
}

void LooperWindow::detachCurrentLooper()
{
    if (looper) {
        disconnectLooperSignals();
        looper = nullptr;
        mainController = nullptr;
    }
}

QComboBox *LooperWindow::addOutputSelector()
{
    auto *output = new QComboBox(this);
    output->setObjectName("looperOutput");
    output->setAccessibleName(tr("Looper output"));
    output->setToolTip(tr("Select the local monitor pair. Auxiliary pairs bypass Master and can share other outputs. Room transmission is unchanged."));
    ui->horizontalLayout->insertWidget(2, outputSelector::label(output, tr("Output")));
    ui->horizontalLayout->insertWidget(3, output);
    return output;
}

void LooperWindow::setLooper(audio::Looper *looper)
{
    Q_ASSERT(looper);
    Q_ASSERT(mainController);

    auto controller = mainController->getNinjamController();
    Q_ASSERT(controller || roomFrames);

    if (looper != this->looper) { // check if user is not just reopening the looper editor

        if (this->looper && this->looper->isRecording()) {
            this->looper->stop();
        }

        deleteWavePanels();

        detachCurrentLooper();

        this->looper = looper;
        masterMute->setChecked(looper->masterMuted());
        masterSolo->setChecked(looper->masterSoloed());

        auto resetMenu = new QMenu();
        connect(resetMenu, &QMenu::aboutToShow, this, &LooperWindow::showResetMenu);
        ui->resetButton->setMenu(resetMenu);

        // create wave panels and layer controls (layers view)
        quint8 currentLayers = looper->getLayers();
        auto gridLayout = qobject_cast<QGridLayout *>(ui->layersWidget->layout());
        for (quint8 layerIndex = 0; layerIndex < MAX_LOOP_LAYERS; ++layerIndex) {
            auto layerWavePanel = new LooperWavePanel(looper, layerIndex);
            auto layerControlsLayout = new LooperWindow::LayerControlsLayout(looper, layerIndex);

            layerWavePanel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::MinimumExpanding);

            gridLayout->addWidget(layerWavePanel, layerIndex, 0);
            gridLayout->addLayout(layerControlsLayout, layerIndex, 1);

            connect(layerWavePanel, &LooperWavePanel::audioFilesDropped, this, &LooperWindow::loadAudioFilesIntoLayer);

            layerViews.insert(layerIndex, LayerView(layerWavePanel, layerControlsLayout));
        }
        gridLayout->setColumnStretch(0, 1);
        updateLayersVisibility(currentLayers);

        // initial values
        ui->maxLayersComboBox->setCurrentText(QString::number(looper->getLayers()));

        ui->loopNameLabel->setText(looper->getLoopName());

        updateModeComboBox();

        if (!roomFrames) {
        connect(controller, &NinjamController::currentBpiChanged, this, &LooperWindow::updateBeatsPerInterval);
        connect(controller, &NinjamController::currentBpmChanged, this, &LooperWindow::updateBeatsPerInterval);
        connect(controller, &NinjamController::intervalBeatChanged, this, &LooperWindow::updateCurrentBeat);
        }

        connectLooperSignals();

        connect(playingCheckBoxes[Looper::PlayLockedLayers], &QCheckBox::clicked, this, &LooperWindow::updateControls);
        connect(recordingCheckBoxes[Looper::HearAllLayers], &QCheckBox::clicked, this, &LooperWindow::updateControls);
    }

    updateBeatsPerInterval();
    handleNewMaxLayers(looper->getLayers());
    updateControls();
}

void LooperWindow::connectLooperSignals()
{
    connect(looper, &Looper::stateChanged, this, &LooperWindow::updateControls);
    connect(looper, &Looper::cycleLengthChanged, this, &LooperWindow::updateBeatsPerInterval);
    connect(looper, &Looper::cycleLengthChanged, this, &LooperWindow::updateDrawings);
    connect(looper, &Looper::layerChanged, this, &LooperWindow::updateControls);
    connect(looper, &Looper::maxLayersChanged, this, &LooperWindow::handleNewMaxLayers);
    connect(looper, &Looper::modeChanged, this, &LooperWindow::handleModeChanged);
    connect(looper, &Looper::currentLayerChanged, this, &LooperWindow::updateControls);
    connect(looper, &Looper::destroyed, this, &LooperWindow::close);
    connect(looper, &Looper::layerMuteStateChanged, this, &LooperWindow::handleLayerMuteStateChanged);
    connect(looper, &Looper::layersContentErased, this, &LooperWindow::updateControls);
    connect(looper, &Looper::currentLoopNameChanged, ui->loopNameLabel, &QLabel::setText);
}

void LooperWindow::disconnectLooperSignals()
{
    disconnect(looper, &Looper::stateChanged, this, &LooperWindow::updateControls);
    disconnect(looper, &Looper::cycleLengthChanged, this, &LooperWindow::updateBeatsPerInterval);
    disconnect(looper, &Looper::cycleLengthChanged, this, &LooperWindow::updateDrawings);
    disconnect(looper, &Looper::layerChanged, this, &LooperWindow::updateControls);
    disconnect(looper, &Looper::maxLayersChanged, this, &LooperWindow::handleNewMaxLayers);
    disconnect(looper, &Looper::modeChanged, this, &LooperWindow::handleModeChanged);
    disconnect(looper, &Looper::currentLayerChanged, this, &LooperWindow::updateControls);
    disconnect(looper, &Looper::destroyed, this, &LooperWindow::close);
    disconnect(looper, &Looper::layerMuteStateChanged, this, &LooperWindow::handleLayerMuteStateChanged);
    disconnect(looper, &Looper::layersContentErased, this, &LooperWindow::updateControls);
    disconnect(looper, &Looper::currentLoopNameChanged, ui->loopNameLabel, &QLabel::setText);
}

void LooperWindow::handleLayerMuteStateChanged(quint8 layer, quint8 state)
{
    if (looper->getMode() != Looper::AllLayers)
        return;

    auto muteButton = layerViews[layer].controlsLayout->muteButton;
    bool waiting = state == LooperLayer::WaitingToMute || state == LooperLayer::WaitingToUnmute;

    bool muted = state == LooperLayer::Muted;
    muteButton->setCheckable(muted);
    muteButton->setChecked(muted);

    if (waiting)
        muteButton->startBlink();
    else
        muteButton->stopBlink();
}

void LooperWindow::updateModeComboBox()
{
    QString selectedMode = looper->getModeString(looper->getMode());
    QSignalBlocker blocker(ui->comboBoxPlayMode);
    for (int i = 0; i < ui->comboBoxPlayMode->count(); ++i) {
        if (ui->comboBoxPlayMode->itemText(i) == selectedMode) {
            ui->comboBoxPlayMode->setCurrentIndex(i);
            break;
        }
    }
}

void LooperWindow::handleModeChanged()
{
    updateControls();

    Q_ASSERT(mainController);
    Q_ASSERT(looper);
    mainController->storeLooperPreferredMode(static_cast<quint8>(looper->getMode()));
}

void LooperWindow::showEvent(QShowEvent *ev)
{
    QDialog::showEvent(ev);
    // Only the VST3 bridge supplies a room grid. Wait for native frame margins
    // and the host's placement of the dialog, including on subsequent shows.
    if (roomFrames)
        QTimer::singleShot(0, this, &LooperWindow::fitHostWindow);
}

void LooperWindow::fitHostWindow()
{
    if (!isVisible() || isMinimized() || !windowHandle() || !windowHandle()->screen())
        return;

    const QRect work = windowHandle()->screen()->availableGeometry();
    if (work.isEmpty() || preferredHeight <= 0)
        return;

    const int decoration = qMax(0, frameGeometry().height() - height());
    setFixedHeight(qMin(preferredHeight, qMax(1, work.height() - decoration)));

    // QWidget::move uses the outer frame origin for a top-level dialog.
    const QRect frame = frameGeometry();
    const int rightmost = qMax(work.left(), work.right() - frame.width() + 1);
    const int lowest = qMax(work.top(), work.bottom() - frame.height() + 1);
    const QPoint target(qBound(work.left(), frame.left(), rightmost),
                        qBound(work.top(), frame.top(), lowest));
    if (target != frame.topLeft())
        move(target);
}

void LooperWindow::handleNewMaxLayers(quint8 newMaxLayers)
{
    updateControls();
    updateLayersVisibility(newMaxLayers);

    // Preserve the original row spacing as the layer count grows.
    preferredHeight = 150 + newMaxLayers * 450 / 8;
    if (roomFrames && isVisible())
        fitHostWindow();
    else
        setFixedHeight(preferredHeight);

    Q_ASSERT(mainController);
    mainController->storeLooperPreferredLayerCount(newMaxLayers);
}

void LooperWindow::LayerControlsLayout::enableMuteButton(bool enabled)
{
    muteButton->setEnabled(enabled);
}

void LooperWindow::LayerControlsLayout::setMuteButtonVisibility(bool show)
{
    if (show) {
        addWidget(muteButton);
        muteButton->show();
    }
    else{
        removeWidget(muteButton);
        muteButton->setChecked(false);
        muteButton->hide();
    }
}

namespace {
// Keep the symbols independent of the theme font and Windows font fallback.
class FadeButton final : public QPushButton
{
public:
    enum Action { In, Out, Undo };
    explicit FadeButton(Action action) : action(action)
    {
        setCheckable(action != Undo);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPushButton::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setWindow(0, 0, 24, 24);
        if (isDown()) painter.translate(1, 1);
        if (!isEnabled()) painter.setOpacity(0.55);
        const QColor ink = palette().color(isChecked() ? QPalette::HighlightedText : QPalette::ButtonText);
        if (action == Undo) {
            QPainterPath arrow;
            arrow.moveTo(9, 5);
            arrow.lineTo(5, 9);
            arrow.lineTo(9, 13);
            arrow.moveTo(5, 9);
            arrow.lineTo(14, 9);
            arrow.cubicTo(21, 9, 21, 18, 14, 18);
            arrow.lineTo(10, 18);
            painter.setPen(QPen(ink, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.drawPath(arrow);
        } else {
            painter.setPen(Qt::NoPen);
            painter.setBrush(ink);
            painter.drawPolygon(QPolygon() << QPoint(5, 18) << QPoint(19, 18)
                                           << QPoint(action == In ? 19 : 5, 6));
        }
    }

private:
    const Action action;
};
}

void LooperWindow::LayerControlsLayout::refreshFades(int flags, bool populated)
{
    fadeIn->setChecked(flags & Looper::FadeIn);
    fadeOut->setChecked(flags & Looper::FadeOut);
    fadeIn->setEnabled(populated);
    fadeOut->setEnabled(populated);
    undoFades->setEnabled(flags != 0);
}

LooperWindow::LayerControlsLayout::LayerControlsLayout(Looper *looper, quint8 layerIndex)
    : QHBoxLayout()
{
    setSpacing(6);
    auto buttons = new QHBoxLayout();
    buttons->setSpacing(1);
    auto addFadeButton = [buttons](FadeButton::Action action, const QString &description) {
        auto button = new FadeButton(action);
        button->setAutoDefault(false);
        button->setFixedSize(24, 24);
        button->setToolTip(description);
        button->setAccessibleName(description);
        button->setStyleSheet("QPushButton { padding: 0; } QPushButton:checked {"
                              " background-color: palette(highlight); color: palette(highlighted-text);"
                              " border: 1px solid palette(highlighted-text); }");
        buttons->addWidget(button);
        return button;
    };
    fadeIn = addFadeButton(FadeButton::In, tr("Fade in first 2 ms"));
    fadeOut = addFadeButton(FadeButton::Out, tr("Fade out last 2 ms"));
    undoFades = addFadeButton(FadeButton::Undo, tr("Undo both fades on this layer"));
    addLayout(buttons);
    auto apply = [this, looper, layerIndex](int flags) {
        looper->setLayerFades(layerIndex, flags);
        refreshFades(looper->layerFades(layerIndex), looper->layerIsValid(layerIndex));
    };
    auto toggle = [this, apply]() {
        apply((fadeIn->isChecked() ? Looper::FadeIn : 0) |
              (fadeOut->isChecked() ? Looper::FadeOut : 0));
    };
    connect(fadeIn, &QPushButton::clicked, this, toggle);
    connect(fadeOut, &QPushButton::clicked, this, toggle);
    connect(undoFades, &QPushButton::clicked, this, [apply]() { apply(0); });
    refreshFades(looper->layerFades(layerIndex), looper->layerIsValid(layerIndex));

    gainSlider = new AudioSlider();
    gainSlider->setStereo(false);
    gainSlider->setObjectName(QStringLiteral("levelSlider"));
    gainSlider->setOrientation(Qt::Horizontal);
    gainSlider->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Maximum);
    gainSlider->setMaximum(120);
    gainSlider->setValue(Utils::poweredGainToLinear(looper->getLayerGain(layerIndex)) * 100);
    gainSlider->setTickPosition(QSlider::NoTicks);
    gainSlider->setMaximumWidth(140);
    gainSlider->setMinimumWidth(140);

    connect(gainSlider, &QSlider::valueChanged, [looper, layerIndex](int value){
        float gain = Utils::linearGainToPower(value/100.0);
        looper->setLayerGain(layerIndex, gain);
    });

    auto panFaderLayout = new QHBoxLayout();
    panFaderLayout->setSpacing(0);
    panFaderLayout->setContentsMargins(0, 0, 0, 0);

    labelPanL = new QLabel(tr("L"));
    labelPanL->setObjectName(QStringLiteral("labelPanL"));

    labelPanR = new QLabel(tr("R"));
    labelPanR->setObjectName(QStringLiteral("labelPanR"));

    panSlider = new PanSlider();
    panSlider->setObjectName(QStringLiteral("panSlider"));
    panSlider->setMinimum(-4);
    panSlider->setMaximum(4);
    panSlider->setOrientation(Qt::Horizontal);
    panSlider->setMaximumWidth(50);
    panSlider->setValue(looper->getLayerPan(layerIndex) * panSlider->maximum());

    connect(panSlider, &QSlider::valueChanged, [looper, layerIndex, this](int value){
        float panValue = value/(float)panSlider->maximum();
        looper->setLayerPan(layerIndex, panValue);

    });

    muteButton = new BlinkableButton(QStringLiteral("M"));
    muteButton->setObjectName("muteButton");
    connect(muteButton, &BlinkableButton::clicked, [looper, layerIndex](){
        looper->nextMuteState(layerIndex);
    });

    panFaderLayout->addWidget(labelPanL);
    panFaderLayout->addWidget(panSlider);
    panFaderLayout->addWidget(labelPanR);

    addLayout(gainSlider->createFaderLayout(LooperWindow::tr("Layer %1").arg(layerIndex + 1)));
    addLayout(panFaderLayout);
}

void LooperWindow::resetAll()
{
    looper->resetLayersContent();
    resetLayersControls();

    looper->setLoopName("");
}

void LooperWindow::resetLayersControls()
{
    for (quint8 layerIndex = 0; layerIndex < looper->getLayers(); ++layerIndex) {
        auto view = layerViews[layerIndex];
        QSlider *faderSlider = view.controlsLayout->gainSlider;
        QSlider *panSlider = view.controlsLayout->panSlider;
        QPushButton *muteButton = view.controlsLayout->muteButton;

        panSlider->setValue(0); // center
        faderSlider->setValue(100); // 100%, unit gain
        muteButton->setChecked(false); // unmuted
    }

    setMaxLayerComboBoxValuesAvailability(0);
}

void LooperWindow::updateLayersVisibility(quint8 newMaxLayers)
{
    for (quint8 layerIndex = 0; layerIndex < MAX_LOOP_LAYERS; ++layerIndex) {
        auto wavePanel = layerViews[layerIndex].wavePanel;
        bool layerIsVisible = layerIndex < newMaxLayers;
        wavePanel->setVisible(layerIsVisible);
        gui::setLayoutItemsVisibility(layerViews[layerIndex].controlsLayout, layerIsVisible);
    }
}

void LooperWindow::updateControls()
{
    if (looper) {
        ui->buttonRec->setChecked(looper->isRecording() || looper->isWaitingToRecord());
        ui->buttonRec->setEnabled(!looper->isStretching() && looper->canRecord());

        ui->buttonPlay->setChecked(looper->isPlaying());
        bool canEnablePlayButton = !looper->isWaitingToRecord() && !looper->isRecording();
        ui->buttonPlay->setEnabled(!looper->isStretching() && canEnablePlayButton);
        ui->buttonPlay->setToolTip(looper->isStretching() ? tr("Time-stretching…") : tr("Play / Stop"));

        ui->comboBoxPlayMode->setEnabled(looper->isPlaying() || looper->isStopped());
        ui->labelPlayMode->setEnabled(ui->comboBoxPlayMode->isEnabled());

        updateMaxLayersControls();

        ui->saveButton->setEnabled(looper->canSave());
        ui->loadButton->setEnabled(!looper->isStretching() && looper->isStopped());

        ui->resetButton->setEnabled(looper->isStopped() || looper->isPlaying());

        // update playing and recording options
        updateOptions<Looper::PlayingOption>(ui->groupBoxPlaying->layout());
        updateOptions<Looper::RecordingOption>(ui->groupBoxRecording->layout());

        // update locked layers check box
        QCheckBox *lockedCheckBox = playingCheckBoxes[Looper::PlayLockedLayers];
        if (lockedCheckBox) {
            bool canEnable = lockedCheckBox->isEnabled() && looper->hasLockedLayers();
            if (looper->getMode() == Looper::SelectedLayer) {
                QCheckBox *hearAllCheckBox = recordingCheckBoxes[Looper::HearAllLayers];
                if (hearAllCheckBox) {
                    canEnable &= hearAllCheckBox->isEnabled() && hearAllCheckBox->isChecked();
                }
            }
            lockedCheckBox->setEnabled(canEnable);
            lockedCheckBox->setChecked(canEnable && lockedCheckBox->isChecked());
        }

        // update random layer check box
        QCheckBox *randomLayersCheckBox = playingCheckBoxes[Looper::RandomizeLayers];
        if (randomLayersCheckBox) {
            bool canEnableRandom = looper->getLayers() > 1;
            if (looper->getOption(Looper::PlayLockedLayers)) // is playing locked only
                canEnableRandom = canEnableRandom && looper->hasLockedLayers();

            randomLayersCheckBox->setEnabled(randomLayersCheckBox->isEnabled() && canEnableRandom);
            randomLayersCheckBox->setChecked(randomLayersCheckBox->isEnabled() && randomLayersCheckBox->isChecked());
        }

        // update 'hear all' checkbox (in ALL layers mode this checkbox will be checked AND disabled)
        if (looper->getMode() == Looper::AllLayers) {
            QCheckBox *hearAllCheckBox = recordingCheckBoxes[Looper::HearAllLayers];
            if (hearAllCheckBox) {
                hearAllCheckBox->setChecked(true);
                hearAllCheckBox->setEnabled(false);
            }
        }

        // update looper name
        QString currentLooperName = ui->loopNameLabel->text();
        if (looper->isChanged() && !currentLooperName.isEmpty() && !currentLooperName.endsWith("*"))
            ui->loopNameLabel->setText(currentLooperName + "*");

        updateButtons();

        // main level
        float mainGain = looper->getMainGain();
        ui->mainLevelSlider->setValue(Utils::poweredGainToLinear(mainGain) * 100);
    }

    update();
}

void LooperWindow::updateButtons()
{
    // update mute buttons
    const bool canShowMuteButtons = looper->getMode() == Looper::AllLayers;
    for (uint l = 0; l < looper->getLayers(); ++l) {
        auto layerView = layerViews[l];

        // disable/hide mute button if looper mode is not AllLayers
        layerView.controlsLayout->setMuteButtonVisibility(canShowMuteButtons);

        // disable mute buttons for non-locked layers
        bool canDisableMuteButton = looper->getOption(Looper::PlayLockedLayers) && !looper->layerIsLocked(l);
        layerView.controlsLayout->enableMuteButton(!canDisableMuteButton);
    }

    // update play button
    if (!looper->isWaitingToStopInNextInterval()) {
        ui->buttonPlay->stopBlink();
    }

    // update rec button
    if (!looper->isWaitingToRecord())
        ui->buttonRec->stopBlink();
}

void LooperWindow::setMaxLayerComboBoxValuesAvailability(int valuesToDisable)
{
    // disable the values before last valid (non empty) layers
    const QStandardItemModel* model = qobject_cast<const QStandardItemModel*>(ui->maxLayersComboBox->model());
    const QColor disabledColor = ui->maxLayersComboBox->palette().color(QPalette::Disabled, QPalette::Text);
    for (int l = 0; l < MAX_LOOP_LAYERS; ++l) {
        QStandardItem* item = model->item(l);
        bool disable = l < valuesToDisable;
        item->setFlags(disable ? item->flags() & ~(Qt::ItemIsSelectable|Qt::ItemIsEnabled) : Qt::ItemIsSelectable|Qt::ItemIsEnabled);
        // visually disable by greying out - works only if combobox has been painted already and palette returns the wanted color
        item->setData(disable ? disabledColor : QVariant(), // clear item data in order to use default color
                                Qt::TextColorRole);
    }
}

void LooperWindow::updateMaxLayersControls()
{
    ui->maxLayersComboBox->setEnabled(looper->isStopped() || looper->isPlaying());
    ui->labelMaxLayers->setEnabled(ui->maxLayersComboBox->isEnabled());
    int currentMaxLayersValue = (ui->maxLayersComboBox->currentIndex() + 1);
    if (currentMaxLayersValue != looper->getLayers()) {
        QSignalBlocker signalBlocker(ui->maxLayersComboBox);
        ui->maxLayersComboBox->setCurrentIndex(looper->getLayers() - 1);
    }

    int lastValidLayerIndex = looper->getLastValidLayer();
    uint layersToDisable = 0;
    if (lastValidLayerIndex >= 0)
        layersToDisable = lastValidLayerIndex;

    setMaxLayerComboBoxValuesAvailability(layersToDisable);
}

void LooperWindow::deleteWavePanels()
{
    for (quint8 key : layerViews.keys()) {
        layerViews[key].wavePanel->deleteLater();
        layerViews[key].controlsLayout->deleteLater();
    }

    layerViews.clear();
}

LooperWindow::~LooperWindow()
{
    delete ui;

    deleteWavePanels();

    if (mainController) {
        auto ninjamController = mainController->getNinjamController();
        if (ninjamController) {
            disconnect(ninjamController, &NinjamController::currentBpiChanged, this, &LooperWindow::updateBeatsPerInterval);
            disconnect(ninjamController, &NinjamController::currentBpmChanged, this, &LooperWindow::updateBeatsPerInterval);
            disconnect(ninjamController, &NinjamController::intervalBeatChanged, this, &LooperWindow::updateCurrentBeat);
        }
    }
}

void LooperWindow::setRoomGrid(uint bpm, uint bpi, uint frames, uint beat)
{
    const bool changed=roomBpi!=bpi || roomFrames!=frames;
    roomBpm=bpm; roomBpi=bpi; roomFrames=frames;
    if(changed && looper) updateBeatsPerInterval();
    updateCurrentBeat(beat);
}

void LooperWindow::updateCurrentBeat(uint currentIntervalBeat)
{
    if (!looper)
        return;

    for (const LayerView &layerView : layerViews.values()) {
        auto wavePanel = layerView.wavePanel;
        wavePanel->setCurrentBeat(currentIntervalBeat);
    }

    currentBeat = currentIntervalBeat;
}

void LooperWindow::updateBeatsPerInterval()
{
    if (!mainController || (!roomFrames && !mainController->getNinjamController()))
        return;

    auto ninjamController = mainController->getNinjamController();

    uint samplesPerInterval = (roomFrames ? roomFrames : ninjamController->getSamplesPerInterval());
    uint beatsPerInterval = (roomFrames ? roomBpi : ninjamController->getCurrentBpi());

    for (const LayerView &layerView : layerViews.values()) {
        auto wavePanel = layerView.wavePanel;
        wavePanel->setBeatsPerInteval(beatsPerInterval, samplesPerInterval);
    }
}

void LooperWindow::initializeControls()
{
    // play modes combo
    ui->comboBoxPlayMode->clear();

    std::vector<Looper::Mode> playModes;
    playModes.push_back(Looper::Sequence);
    playModes.push_back(Looper::AllLayers);
    playModes.push_back(Looper::SelectedLayer);

    for (uint i = 0; i < playModes.size(); ++i) {
        Looper::Mode playMode = playModes[i];
        ui->comboBoxPlayMode->addItem(Looper::getModeString(playMode), qVariantFromValue(playMode));
    }

    createPlayingOptionsCheckBoxes();
    createRecordingOptionsCheckBoxes();

    // max layer combobox
    ui->maxLayersComboBox->clear();
    for (quint8 l = 1; l <= MAX_LOOP_LAYERS; ++l) {
        ui->maxLayersComboBox->addItem(QString::number(l), QVariant::fromValue(l));
    }

    // wire signals/slots
    connect(ui->buttonRec, &QPushButton::clicked, [=] {
        if (looper) {
            looper->toggleRecording();
            if (looper->isWaitingToRecord()) {
                 if(!ui->buttonRec->isBlinking())
                     ui->buttonRec->startBlink();
            }
            else {
                ui->buttonRec->stopBlink();
            }
        }
    });

    connect(ui->buttonPlay, &QPushButton::clicked, [=] {
        if (looper) {
            looper->togglePlay();
            if (looper->isPlaying()) {
                if (looper->isWaitingToStopInNextInterval()) {
                    ui->buttonPlay->startBlink();
                }
            }
            else {
                ui->buttonPlay->stopBlink();
            }
        }
    });

    connect(ui->comboBoxPlayMode, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), [=](int index) {
        if (index >= 0 && looper) {
            looper->setMode(ui->comboBoxPlayMode->currentData().value<Looper::Mode>());
            ui->comboBoxPlayMode->clearFocus();
        }
    });

    connect(ui->maxLayersComboBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), [=](int index) {
        if (looper) {
            uint layers = index + 1;
            looper->setLayers(layers);
            ui->maxLayersComboBox->clearFocus();
        }
    });

    connect(ui->saveButton, &QPushButton::clicked, this, &LooperWindow::showSaveDialogs);
}

void LooperWindow::showSaveDialogs()
{
    if(!looper || (!roomFrames && !mainController->isPlayingInNinjamRoom()))
        return;

    const auto settings = mainController->getSettings();
    const QString savePath = settings.getLooperSavePath();
    const QString title = tr("Save loop");
    QString loopFileName = looper->getLoopName();
    for (;;) {
        bool accepted = false;
        loopFileName = QInputDialog::getText(this, title, tr("Loop file name:"),
                                             QLineEdit::Normal, loopFileName, &accepted).trimmed();
        if (!accepted || !looper || loopFileName.isEmpty()) return;
        loopFileName = file::sanitizeFileName(loopFileName);
        if (loopFileName == "." || loopFileName == "..") continue;
        const QString path = QDir(savePath).absoluteFilePath(loopFileName);
        if (!QFileInfo::exists(path + ".json") && !QFileInfo::exists(path)) break;
        if (!looper->canSave()) return;
        const int origin = looper->stretchOrigin();
        const int renderedBpm = looper->stretchBpm();
        QString warning = tr("Replace the existing loop “%1”?").arg(loopFileName);
        if (origin) {
            warning += "\n\n" + tr("This loop contains time-stretched audio. Replacing the file will overwrite "
                "the saved audio. Choose Save As to keep both versions.\n"
                "Source tempo: %1 BPM. Current render: %2 BPM.")
                .arg(origin).arg(looper->stretchBpm());
        }
        QMessageBox box(QMessageBox::Warning, origin ? tr("Time-stretched loop") : title,
                        warning, QMessageBox::Cancel, this);
        box.setTextFormat(Qt::PlainText);
        auto *saveAs = box.addButton(tr("Save As…"), QMessageBox::ActionRole);
        auto *replace = box.addButton(tr("Replace"), QMessageBox::DestructiveRole);
        box.setDefaultButton(saveAs);
        box.exec();
        if (!looper) return;
        if (box.clickedButton() == saveAs) continue;
        if (box.clickedButton() != replace) return;
        if (looper->stretchOrigin() != origin || looper->stretchBpm() != renderedBpm) continue;
        break;
    }
    if (!looper->canSave() || (!roomFrames && !mainController->isPlayingInNinjamRoom())) return;
    auto ninjamController = mainController->getNinjamController();
    bool encodeInOggVorbis = mainController->getLooperAudioEncodingFlag();
    float vorbisQuality = settings.getEncodingQuality();
    uint sampleRate = mainController->getSampleRate();
    uint bpm = (roomFrames ? roomBpm : ninjamController->getCurrentBpm());
    uint bpi = (roomFrames ? roomBpi : ninjamController->getCurrentBpi());
    quint8 bitDepth = mainController->getLooperBitDepth();

    LoopSaver loopSaver(savePath, looper);

    if (!loopSaver.save(loopFileName, bpm, bpi, encodeInOggVorbis, vorbisQuality, sampleRate, bitDepth)) {
        QMessageBox::warning(this, title, tr("Could not save the loop. Check the folder and free disk space."));
        return;
    }
    updateDrawings();

    looper->setLoopName(loopFileName);

    updateControls();
}

QString LooperWindow::getOptionName(Looper::RecordingOption option)
{
    switch (option) {
    case Looper::HearAllLayers:   return tr("Hear all/Locked");
    case Looper::Overdub:           return tr("Overdub");
    }

    return "Error!";
}

QString LooperWindow::getOptionName(Looper::PlayingOption option)
{
    switch (option) {
    case Looper::RandomizeLayers:       return tr("Random");
    case Looper::PlayLockedLayers:      return tr("Locked");
    case Looper::PlayNonEmptyLayers:    return tr("Non empty");
    }

    return "Error!";
}

QString LooperWindow::getOptionToolTip(audio::Looper::RecordingOption option)
{
    switch (option) {
    case Looper::HearAllLayers:   return tr("Hear all layers while recording");
    case Looper::Overdub:         return tr("Overdub the current layer until REC button is pressed");
    }

    return QString();
}

QString LooperWindow::getOptionToolTip(audio::Looper::PlayingOption option)
{
    switch (option) {
    case Looper::RandomizeLayers:   return tr("Randomize layers while playing");
    case Looper::PlayLockedLayers:  return tr("Play locked layers only");
    case Looper::PlayNonEmptyLayers:  return tr("Play non empty layers");
    }

    return QString();
}

void LooperWindow::createRecordingOptionsCheckBoxes()
{
    createOptionsCheckBoxes(ui->recordingPropertiesLayout, getAllRecordingOptions(), recordingCheckBoxes);
}

void LooperWindow::createPlayingOptionsCheckBoxes()
{
    createOptionsCheckBoxes(ui->playingPropertiesLayout, getAllPlayingOptions(), playingCheckBoxes);
}

QList<audio::Looper::RecordingOption> LooperWindow::getAllRecordingOptions()
{
    QList<audio::Looper::RecordingOption> options;
    options << Looper::Overdub;
    options << Looper::HearAllLayers;

    return options;
}

QList<audio::Looper::PlayingOption> LooperWindow::getAllPlayingOptions()
{
    QList<audio::Looper::PlayingOption> options;
    options << Looper::RandomizeLayers;
    options << Looper::PlayLockedLayers;
    // options << Looper::PlayNonEmptyLayers; // no implemented yet

    return options;
}

void LooperWindow::clearLayout(QLayout *layout)
{
    if (layout) {
        QLayoutItem *item;
        while ((item = layout->takeAt(0)) != nullptr) {
            if (item->widget()) {
                item->widget()->deleteLater();
            }
            delete item;
        }
    }
}

void LooperWindow::showLoadMenu()
{
    QMenu *menu = ui->loadButton->menu();
    menu->clear();

    auto ninjamController = mainController->getNinjamController();
    quint16 currentBpm = (roomFrames ? roomBpm : ninjamController->getCurrentBpm());

    QString loopsDir = mainController->getSettings().getLooperSavePath();
    QList<LoopInfo> loopsInfos = LoopLoader::loadLoopsInfo(loopsDir, currentBpm);

    QString matchedMenuText = (!loopsInfos.isEmpty()) ? (tr("%1 BPM loops").arg(currentBpm)) : (tr("No loops for %1 BPM").arg(currentBpm));
    QMenu *bpmMatchedMenu = new QMenu(matchedMenuText);
    menu->addMenu(bpmMatchedMenu);
    for (const LoopInfo &loopInfo : loopsInfos) {
        QString loopString = loopInfo.toString();
        QAction *action = bpmMatchedMenu->addAction(loopString);
        connect(action, &QAction::triggered, [=](){
            loadLoopInfo(loopsDir, loopInfo);
        });
    }

    // load audio files
    menu->addSeparator();
    QAction *loadAudioFilesAction = menu->addAction(tr("Import audio files ..."));
    connect(loadAudioFilesAction, &QAction::triggered, [=](){
        QString filter = tr("Audio files") + " (*.wav *.ogg *.mp3)";
        QFileDialog audioFilesDialog(this, tr("Importing audio files ..."), loopsDir, filter);
        audioFilesDialog.setAcceptMode(QFileDialog::AcceptOpen);
        audioFilesDialog.setFileMode(QFileDialog::ExistingFiles);
        if (audioFilesDialog.exec()) {
            loadAudioFiles(audioFilesDialog.selectedFiles());
        }
    });


    // browse
    menu->addSeparator();
    QAction *browseAction = menu->addAction(tr("Browse JamTaba loops..."));
    connect(browseAction, &QAction::triggered, [=](){
        QString fileDialogTitle = tr("Open loop file");
        QString filter = tr("JamTaba Loop Files") + " (*.json)";
        QString loopFilePath = QFileDialog::getOpenFileName(this, fileDialogTitle, loopsDir, filter);
        if (!loopFilePath.isEmpty()) {
            QString loopDir = QFileInfo(loopFilePath).dir().absolutePath();
            loadLoopInfo(loopDir, LoopLoader::loadLoopInfo(loopFilePath));
        }
    });

    menu->show();
}

void LooperWindow::loadAudioFiles(const QStringList &audioFilePaths)
{
    if (audioFilePaths.isEmpty())
        return;

    if (audioFilePaths.size() == 1) { // loading just one file?
        loadAudioFilesIntoLayer(audioFilePaths, looper->getFocusedLayerIndex());
        return;
    }

    // loading more than one file
    bool canLoad = looper->getLastValidLayer() < (MAX_LOOP_LAYERS - 1);
    if (canLoad) {
        quint8 firstLayerIndex = looper->getLastValidLayer() + 1;
        if (looper->isEmpty())
            firstLayerIndex = 0;
        else if (firstLayerIndex >= looper->getLayers()) {
            firstLayerIndex = looper->getLayers(); // last layer
            const quint8 newLayersCount = qMin(static_cast<quint8>(MAX_LOOP_LAYERS), static_cast<quint8>(audioFilePaths.size()));
            looper->setLayers(newLayersCount); // expand layer count before add loaded samples
        }
        loadAudioFilesIntoLayer(audioFilePaths, firstLayerIndex);
    }
    else {
        qCritical() << "Can't load the audio files because all looper layers are filled!";
    }
}

void LooperWindow::loadAudioFilesIntoLayer(const QStringList &audioFilePaths, qint8 firstLayerIndex)
{
    if (firstLayerIndex < 0)
        firstLayerIndex = 0;

    if (looper->layerIsLocked(firstLayerIndex) && !audioFilePaths.isEmpty()) {
        QMessageBox::warning(this, tr("Error loading audio file!"), tr("Can't load the file '%1'").arg(QFileInfo(audioFilePaths.first()).fileName()));
        return;
    }

    const uint currentSampleRate = mainController->getSampleRate();
    const uint samplesPerInterval = (roomFrames ? roomFrames : mainController->getNinjamController()->getSamplesPerInterval());
    quint8 layerIndex = firstLayerIndex;
    for (const QString &audioFilePath : audioFilePaths) {
        if (layerIndex >= MAX_LOOP_LAYERS)
            break;
        if (looper->getLayers() <= layerIndex)
            looper->setLayers(layerIndex + 1); // expand looper layers

        SamplesBuffer samples(2, samplesPerInterval);
        bool loadResult = LoopLoader::loadAudioFile(audioFilePath, currentSampleRate, samples);
        if (loadResult) {
            looper->setLayerSamples(layerIndex, samples);
            layerIndex++;
        }
        else {
            QMessageBox::warning(this, tr("Error loading audio file!"), tr("Can't load the file '%1'").arg(QFileInfo(audioFilePath).baseName()));
        }
    }
}

void LooperWindow::updateLayersControls()
{
    for (quint8 layerIndex = 0; layerIndex < looper->getLayers(); ++layerIndex) {
        LayerControlsLayout *layerControlsLayout = layerViews[layerIndex].controlsLayout;

        QSlider *gainSlider = layerControlsLayout->gainSlider;
        QSlider *panSlider = layerControlsLayout->panSlider;

        QSignalBlocker gainBlocker(gainSlider);
        QSignalBlocker panBlocker(panSlider);

        float gain = Utils::poweredGainToLinear(looper->getLayerGain(layerIndex));
        float pan = looper->getLayerPan(layerIndex);
        gainSlider->setValue(gain * 100);
        panSlider->setValue(pan * panSlider->maximum());
    }
}

void LooperWindow::loadLoopInfo(const QString &loopDir, const LoopInfo &loopInfo)
{
    if (loopInfo.isValid()) {

        ui->loopNameLabel->setText("");

        LoopLoader loader(loopDir);
        uint currentSampleRate = mainController->getSampleRate();
        quint32 samplesPerInterval = (roomFrames ? roomFrames : mainController->getNinjamController()->getSamplesPerInterval());
        loader.load(loopInfo, looper, currentSampleRate, samplesPerInterval);

        updateLayersControls(); // update layers pan and gain after loading a loop

        updateModeComboBox();

        ui->loopNameLabel->setText(loopInfo.getName());

        update();
    }
    else {
        qCritical() << "Can't load loop " << loopInfo.getName() << " in " << loopDir;
    }
}

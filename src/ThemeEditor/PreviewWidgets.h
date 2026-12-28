#pragma once
#include <QtWidgets>
#include <cmath>

// These offline widgets expose the client class names to the Qt stylesheet
// engine. There is no login, audio thread, capture device or plug-in host.
class JamRoomViewPanel : public QFrame {
    Q_OBJECT
};
class ChatPanel : public QFrame {
    Q_OBJECT
};
class FxPanelItem : public QFrame {
    Q_OBJECT
};
class LooperWindow : public QFrame {
    Q_OBJECT
};
class LocalTrackViewStandalone : public QFrame {
    Q_OBJECT
    Q_PROPERTY(QColor midiRoutingArrowColor MEMBER arrowColor)
    QColor arrowColor;
};
class NinjamTrackView : public QFrame {
    Q_OBJECT
};

class ChatMessagePanel : public QFrame {
    Q_OBJECT
    Q_PROPERTY(QColor bubbleColor MEMBER bubbleColor)
    QColor bubbleColor;
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(bubbleColor.isValid() ? bubbleColor : QColor("#dce2ec"));
        p.drawRoundedRect(rect(),7,7);
    }
};

class WavePeakPanel : public QWidget {
    Q_OBJECT
    Q_PROPERTY(QColor peaksColor MEMBER peaksColor)
    Q_PROPERTY(QColor loadingColor MEMBER loadingColor)
protected:
    QColor peaksColor = QColor("#87b6cc"), loadingColor;
};

class LooperWavePanel : public WavePeakPanel {
    Q_OBJECT
    Q_PROPERTY(QColor cursorColor MEMBER cursorColor)
    Q_PROPERTY(QColor recordingColor MEMBER recordingColor)
    QColor cursorColor, recordingColor = QColor(255,0,0,30);
public:
    int step = 0;
    bool recording = false;
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int x = step * width()/64;
        if (recording) { QColor overlay(recordingColor); overlay.setAlpha(30); p.fillRect(0,0,x,height(),overlay); }
        p.setPen(peaksColor);
        for (int i=0; i<width(); i+=2) {
            int h=height()*(.06+.39*std::abs(std::sin(i*.08)*std::cos(i*.29)));
            p.drawLine(i,height()/2-h,i,height()/2+h);
        }
        QColor cursor = cursorColor.isValid() ? cursorColor : peaksColor;
        cursor.setAlpha(30);
        p.fillRect(x,0,width()/16,height(),cursor);
    }
};

class IntervalProgressDisplay : public QFrame {
    Q_OBJECT
    Q_PROPERTY(QColor currentBeatColor MEMBER currentBeatColor)
    Q_PROPERTY(QColor accentsColor MEMBER accentsColor)
    Q_PROPERTY(QColor currentAccentColor MEMBER currentAccentColor)
    Q_PROPERTY(QColor secondaryBeatsColor MEMBER secondaryBeatsColor)
    Q_PROPERTY(QColor disabledBeatsColor MEMBER disabledBeatsColor)
    Q_PROPERTY(QColor linesColor MEMBER linesColor)
    QColor currentBeatColor=Qt::cyan, accentsColor=Qt::yellow, currentAccentColor=Qt::green,
           secondaryBeatsColor=Qt::gray, disabledBeatsColor=Qt::darkGray, linesColor=Qt::gray;
public:
    int beat=0;
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(linesColor);
        p.drawLine(width()/32,height()/2,width()-width()/32,height()/2);
        p.setPen(Qt::NoPen);
        for (int i=0;i<16;++i) {
            const bool active=beat==i, accent=i%4==0;
            p.setBrush(active ? (accent?currentAccentColor:currentBeatColor)
                              : (accent?accentsColor:(i==15?disabledBeatsColor:secondaryBeatsColor)));
            int radius=active?9:(accent?6:4);
            p.drawEllipse(QPoint((2*i+1)*width()/32,height()/2),radius,radius);
        }
    }
};

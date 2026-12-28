#include "ThemeLoader.h"
#include "ThemePaths.h"
#include "widgets/Slider.h"
#include "PreviewWidgets.h"
#include "ThemeRules.h"
#include <cmath>

namespace {
struct Rule {
    const char* label;
    const char* selector;
    const char* property;
};

const Rule colors[] = {
    {"Room background", "QMainWindow, #contentTabWidget::pane, #vst3RoomPage", "background"},
    {"Bottom panel", "#bottomPanel, #roomFooter", "background"},
    {"Label text", "QLabel, #roomFooter QLabel, #vst3RoomPage QLabel", "color"},
    {"Button face", "QPushButton, QToolButton", "background"},
    {"Button text", "QPushButton, QToolButton", "color"},
    {"Mute active", "QPushButton#muteButton:checked", "background"},
    {"Solo active", "QPushButton#soloButton:checked", "background"},
    {"Fader handle", "AudioSlider::handle:vertical, AudioSlider::handle:horizontal", "background"},
    {"Fader scale", "AudioSlider", "qproperty-dBMarksColor"},
    {"Meter low", "AudioSlider", "qproperty-peakStartColor"},
    {"Meter high", "AudioSlider", "qproperty-peakEndColor"},
    {"RMS", "AudioSlider", "qproperty-rmsColor"},
    {"Peak hold", "AudioSlider", "qproperty-maxPeakColor"},
    {"Fader groove", "AudioSlider::groove:vertical, AudioSlider::groove:horizontal", "background"},
    {"Pan handle", "QSlider::handle:horizontal", "background"},
    {"Pan groove", "QSlider::groove:horizontal", "background"},
    {"Selector background", "QComboBox", "background"},
    {"Button hover", "QPushButton:hover, QToolButton:hover", "background"},
    {"Button pressed", "QPushButton:pressed, QToolButton:pressed", "background"},
    {"Button checked", "QPushButton:checked, QToolButton:checked", "background"},
    {"Disabled text", "QPushButton:disabled, QToolButton:disabled", "color"},
    {"Menu background", "QMenu, QMenuBar", "background"},
    {"Selected tab", "QTabBar::tab:selected", "background"},
    {"Tooltip text", "QToolTip", "color"},
    {"Tooltip background", "QToolTip", "background"},
    {"Instrument name", "#instrumentNameEditor, #stripName", "color"},
    {"Local strip", "LocalTrackViewStandalone, #localTrack", "background"},
    {"Input selector", "LocalTrackViewStandalone QComboBox, #stripRoute", "background"},
    {"Transmit on", "#xmitButton:checked", "background"},
    {"Transmit off", "#xmitButton:!checked", "background"},
    {"Effect slot", "FxPanelItem[containPlugin=\"true\"]", "background"},
    {"Remote strip", "NinjamTrackView, QFrame#roomStrip", "background"},
    {"Country", "NinjamTrackGroupView #countryLabel, QLabel#countryLabel, #vst3RoomPage QLabel#countryLabel", "color"},
    {"Musician name", "#groupNameField, #vst3RoomPage QLabel#musicianHeader, #musicianHeader", "color"},
    {"Gain pressed", "#boostSpinBox > QToolButton:enabled:pressed, #roomStrip #roomBoost > QToolButton:enabled:pressed", "background"},
    {"Chat bubble", "ChatMessagePanel, RoomChatHistory", "qproperty-bubbleColor"},
    {"System bubble", "ChatMessagePanel[systemMessage=\"true\"]", "qproperty-bubbleColor"},
    {"Message text", "ChatMessagePanel #labelMessage", "color"},
    {"Chat author", "ChatMessagePanel #labelUserName", "color"},
    {"Timestamp", "#chatTimestamp", "color"},
    {"Private messages", "QPlainTextEdit#privateTranscript", "color"},
    {"Private background", "QPlainTextEdit#privateTranscript", "background"},
    {"Chat input", "ChatPanel #chatText", "background"},
    {"Current beat", "IntervalProgressDisplay", "qproperty-currentBeatColor"},
    {"Accent", "IntervalProgressDisplay", "qproperty-accentsColor"},
    {"Current accent", "IntervalProgressDisplay", "qproperty-currentAccentColor"},
    {"Other beats", "IntervalProgressDisplay", "qproperty-secondaryBeatsColor"},
    {"Disabled beat", "IntervalProgressDisplay", "qproperty-disabledBeatsColor"},
    {"Beat line", "IntervalProgressDisplay", "qproperty-linesColor"},
    {"Waveform", "LooperWavePanel", "qproperty-peaksColor"},
    {"Playback cursor", "LooperWavePanel", "qproperty-cursorColor"},
    {"Recording overlay", "LooperWavePanel", "qproperty-recordingColor"},
    {"Layer background", "LooperWindow #layersWidget", "background"},
    {"Record button", "LooperWindow #buttonRec:checked", "background"},
    {"Server name", "JamRoomViewPanel #labelName", "color"},
    {"Room status", "JamRoomViewPanel #labelRoomStatus", "color"},
    {"Room listing", "JamRoomViewPanel[empty=\"false\"] #content", "background"},
    {"Listen active", "JamRoomViewPanel[empty=\"false\"] QPushButton#buttonListen:checked", "background"},
    {"Enter button", "JamRoomViewPanel[empty=\"false\"] QPushButton#buttonEnter", "background"}
};

using Values = QMap<QString, QString>;
const QString fontKey = "Font";
const QString editFile = "Editor.css";

// Keep the file readable and deterministic. Only explicitly edited values override the base.
QString stylesheet(const Values& values)
{
    QString css;
    for (const auto& rule : colors) {
        if (!values.contains(rule.label)) continue;
        const QColor color(values.value(rule.label));
        if (color.isValid())
            css += QString("%1 { %2: %3; }\n").arg(rule.selector, rule.property, color.name());
    }
    QFont font;
    if (values.contains(fontKey) && font.fromString(values.value(fontKey))) {
        QString family = font.family();
        family.remove(QRegularExpression("[^\\p{L}\\p{N} ._-]"));
        css += QString("QWidget, QLabel, QPushButton, QComboBox, QLineEdit { font: %1%2%3pt \"%4\"; }\n")
            .arg(font.italic() ? "italic " : "", font.bold() ? "bold " : "")
            .arg(qMax(1,font.pointSize())).arg(family);
    }
    // The two clients render messages differently but share the same color controls.
    const QMap<QString,QString> chatRules={
        {"System bubble","RoomChatHistory { qproperty-systemColor: %1; }"},
        {"Chat author","RoomChatHistory { qproperty-authorColor: %1; }"},
        {"Message text","RoomChatHistory { qproperty-messageColor: %1; }"},
        {"Timestamp","RoomChatHistory { qproperty-timestampColor: %1; }"},
        {"Private messages","ChatMessagePanel[privateMessage=\"true\"] #labelMessage { color: %1; }"},
        {"Private background","ChatMessagePanel[privateMessage=\"true\"] { qproperty-bubbleColor: %1; }"}
    };
    for (auto it=chatRules.begin();it!=chatRules.end();++it) {
        const QColor color(values.value(it.key()));
        if (color.isValid()) css += it.value().arg(color.name()) + "\n";
    }
    return css + themeRules::render(values);
}

QByteArray encode(const Values& values)
{
    if (values.isEmpty()) return {};
    QJsonObject settings;
    for (auto it = values.begin(); it != values.end(); ++it)
        settings.insert(it.key(), it.value());
    return "/* JamTaba " + QJsonDocument(settings).toJson(QJsonDocument::Compact).toBase64()
           + " */\n" + stylesheet(values).toUtf8();
}

bool readEdits(const QString& path, Values& values)
{
    values.clear();
    QFile f(path);
    if (QFileInfo(path).isSymLink()) return false;
    if (!f.exists()) return true;
    if (!f.open(QIODevice::ReadOnly) || f.size() > 4*1024*1024) return false;
    const auto bytes = f.readAll();
    const auto obj = QJsonDocument::fromJson(QByteArray::fromBase64(bytes.split(' ').value(2))).object();
    for (auto it = obj.begin(); it != obj.end(); ++it)
        values.insert(it.key(), it.value().toString());
    return bytes == encode(values);
}

bool writeEdits(const QString& path, const Values& values)
{
    if (values.isEmpty()) return !QFile::exists(path) || QFile::remove(path);
    const auto bytes = encode(values);
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit();
}

// Copy a complete theme, including fonts and images, without following links
// or exposing an incomplete theme to a running client.
bool copyTheme(const QDir& source, const QDir& parent, const QString& name, const Values& edits)
{
    const QString target = parent.filePath(name);
    if (name.isEmpty() || name.startsWith('.') || name.endsWith('.') ||
        name.contains(QRegularExpression("[^\\p{L}\\p{N} ._-]")) || parent.exists(name)
        || !source.exists() || !parent.exists()) return false;
    if (source.canonicalPath().isEmpty() || parent.canonicalPath().isEmpty()) return false;
    const auto from = source.canonicalPath() + "/";
    if ((parent.canonicalPath() + "/").startsWith(from, Qt::CaseInsensitive)) return false;
    QTemporaryDir stage(parent.filePath(".theme-XXXXXX"));
    if (!stage.isValid()) return false;
    QDirIterator files(source.absolutePath(), QDir::AllEntries | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const auto path = files.next();
        const auto info = files.fileInfo();
        if (info.isSymLink()) return false;
        const auto relative = source.relativeFilePath(path);
        const auto dest = stage.filePath(relative);
        if (relative == editFile) continue;
        if (info.isDir()) {
            if (!QDir().mkpath(dest)) return false;
        } else if (!info.isFile() || !QFile::copy(path, dest)) return false;
    }
    if (!writeEdits(stage.filePath(editFile), edits) || !QDir().rename(stage.path(), target)) return false;
    stage.setAutoRemove(false);
    return true;
}

class Editor : public QMainWindow {
    QDir root;
    QString current;
    QString base;
    Values saved, edits;
    QComboBox* themes = new QComboBox;
    QLabel* status = new QLabel;
    QMainWindow* sample = new QMainWindow;
    QTreeWidget* tree = new QTreeWidget;
    QLineEdit* search = new QLineEdit;
    QMap<QString,QTreeWidgetItem*> rows;
    themeRules::Index rules;
    QList<AudioSlider*> meters;

    QString selected() const {
        auto* item=tree->currentItem();
        return item ? item->data(0,Qt::UserRole).toString() : QString();
    }

    QCheckBox* picking = new QCheckBox("Click preview to select");
    QPushButton* showAll = new QPushButton("Show all");
    QSet<QString> related;

    void selectPreview(QWidget* hit) {
        static const QMap<QString,QStringList> named={
            {"bottomPanel",{"Bottom panel"}},{"roomStrip",{"Remote strip"}},
            {"localTrack",{"Local strip"}},{"instrumentNameEditor",{"Instrument name"}},
            {"stripRoute",{"Input selector"}},{"groupNameField",{"Musician name"}},
            {"countryLabel",{"Country"}},{"muteButton",{"Mute active"}},
            {"soloButton",{"Solo active"}},{"boostSpinBox",{"Gain pressed"}},
            {"labelName",{"Server name"}},{"labelRoomStatus",{"Room status"}},
            {"content",{"Room listing"}},{"buttonListen",{"Listen active"}},
            {"buttonEnter",{"Enter button"}},{"labelUserName",{"Chat author"}},
            {"labelMessage",{"Message text"}},{"chatTimestamp",{"Timestamp"}},
            {"privateTranscript",{"Private background","Private messages"}},
            {"chatText",{"Chat input"}},{"layersWidget",{"Layer background"}},
            {"buttonRec",{"Record button"}}
        };
        QStringList keys;
        // Include the enclosing surface so a label inside a bubble or track
        // can also be used to reach its background.
        for (auto* w=hit;w && w!=sample;w=w->parentWidget()) {
            const auto id=w->objectName();
            keys += named.value(id);
            if (qobject_cast<QTabBar*>(w)) keys << "Selected tab";
            if (auto* button=qobject_cast<QAbstractButton*>(w)) {
                if (id=="xmitButton") {
                    keys << (button->isChecked()?"Transmit on":"Transmit off")
                         << (button->isChecked()?"Transmit off":"Transmit on");
                }
                if (w->parentWidget()->objectName()=="boostSpinBox") keys << "Gain pressed";
                if (!w->isEnabled()) keys << "Disabled text";
                keys << "Button face" << "Button text" << "Button hover" << "Button pressed" << "Button checked";
            } else if (qobject_cast<AudioSlider*>(w))
                keys << "Fader handle" << "Fader scale" << "Meter low" << "Meter high" << "RMS" << "Peak hold" << "Fader groove";
            else if (qobject_cast<QSlider*>(w)) keys << "Pan handle" << "Pan groove";
            else if (qobject_cast<QComboBox*>(w)) keys << "Selector background";
            else if (qobject_cast<IntervalProgressDisplay*>(w))
                keys << "Current beat" << "Accent" << "Current accent" << "Other beats" << "Disabled beat" << "Beat line";
            else if (qobject_cast<LooperWavePanel*>(w)) keys << "Waveform" << "Playback cursor" << "Recording overlay";
            else if (qobject_cast<ChatMessagePanel*>(w)) {
                if (w->property("systemMessage").toBool()) keys << "System bubble";
                keys << "Chat bubble";
            } else if (qobject_cast<FxPanelItem*>(w)) keys << "Effect slot";
            else if (qobject_cast<QLabel*>(w)) keys << "Label text";
        }
        keys << "Room background" << fontKey;
        search->clear();
        related.clear();
        for (const auto& key:keys) related.insert(key);
        // Include detailed rules for the clicked control, including pseudo-states.
        const QString type=hit->metaObject()->className();
        const QString id=hit->objectName();
        for (const auto& rule:rules) {
            const auto target=rule.selector.section(' ',-1).section(':',0,0).section('[',0,0);
            if (target==type || (!id.isEmpty() && (target=="#"+id || target==type+"#"+id)))
                related.insert(rule.key());
        }
        filter();
        auto* item=rows.value(keys.first());
        tree->setCurrentItem(item);
        tree->scrollToItem(item,QAbstractItemView::PositionAtTop);
        tree->setFocus();
    }

    bool eventFilter(QObject* obj,QEvent* event) override {
        if ((event->type()==QEvent::MouseButtonPress ||
                event->type()==QEvent::MouseButtonRelease || event->type()==QEvent::MouseButtonDblClick)
                && picking->isChecked() && obj->isWidgetType() && sample->isAncestorOf(static_cast<QWidget*>(obj))) {
            auto* mouse=static_cast<QMouseEvent*>(event);
            if (mouse->button()==Qt::LeftButton) {
                if (event->type()==QEvent::MouseButtonPress) selectPreview(static_cast<QWidget*>(obj));
                return true;
            }
        }
        return QMainWindow::eventFilter(obj,event);
    }

    void filter() {
        showAll->setEnabled(!related.isEmpty() || !search->text().isEmpty());
        const auto query=search->text().trimmed();
        for (int i=0; i<tree->topLevelItemCount(); ++i) {
            auto* group=tree->topLevelItem(i);
            int count=0;
            for (int j=0; j<group->childCount(); ++j) {
                auto* row=group->child(j);
                const auto text=group->text(0)+" "+row->text(0)+" "+row->toolTip(0)+" "+row->text(1);
                const bool match=(related.isEmpty() || related.contains(row->data(0,Qt::UserRole).toString())) && text.contains(query,Qt::CaseInsensitive);
                row->setHidden(!match);
                count+=match;
            }
            group->setHidden(!count);
            if (!related.isEmpty() || !query.isEmpty()) group->setExpanded(count>0);
        }
    }

    void buildIndex() {
        related.clear();
        showAll->setEnabled(false);
        tree->clear();
        rows.clear();
        rules=themeRules::inventory(QDir(root.filePath(current)));
        QMap<QString,QTreeWidgetItem*> groups;
        auto add=[&](QString group,QString label,QString key,QString hint) {
            if (!groups.contains(group)) {
                auto* section=new QTreeWidgetItem(tree,{group});
                section->setFirstColumnSpanned(true);
                section->setFlags(Qt::ItemIsEnabled);
                auto font=section->font(0);
                font.setBold(true);
                section->setFont(0,font);
                groups.insert(group,section);
            }
            auto* item=new QTreeWidgetItem(groups[group],{label});
            item->setData(0,Qt::UserRole,key);
            item->setToolTip(0,hint);
            rows.insert(key,item);
        };
        add("General","Font",fontKey,"Family, size and style");
        QString group="General";
        const QMap<QString,QString> sections={
            {"Fader handle","Faders and meters"},{"Button hover","Button states"},
            {"Menu background","General"},{"Instrument name","Local tracks"},
            {"Remote strip","Remote tracks"},{"Chat bubble","Chat"},
            {"Current beat","Metronome"},{"Waveform","Looper"},{"Server name","Lobby"}};
        for (const auto& rule:colors) {
            group=sections.value(rule.label,group);
            add(group,rule.label,rule.label,QString(rule.selector)+" • "+rule.property);
        }
        // Keep saved overrides accessible even when the base CSS has changed.
        for (auto it=edits.begin();it!=edits.end();++it) {
            const auto parts=it.key().split('|');
            if (parts.size()==3 && parts.first()=="css" && !rules.contains(it.key()))
                rules.insert(it.key(),{"Saved rules",parts[1],parts[2],{}});
        }
        for (const auto& rule:rules) {
            const auto label=rule.selector+"  •  "+rule.property;
            add("CSS  /  "+rule.category,label,rule.key(),label);
        }
        groups["General"]->setExpanded(true);
        search->clear();
    }

    static QColor cssColor(const QString& value) {
        static const QRegularExpression rgb(R"(^rgba?\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*(?:,\s*(\d+)\s*)?\)$)");
        const auto m=rgb.match(value);
        if (!m.hasMatch()) return QColor(value);
        return QColor(m.captured(1).toInt(),m.captured(2).toInt(),m.captured(3).toInt(),
                      m.captured(4).isEmpty()?255:m.captured(4).toInt());
    }

    void editRule(const QString& key, bool picker=false) {
        if (key.isEmpty()) return;
        if (!rules.contains(key)) { choose(key); return; }
        const auto rule=rules.value(key);
        const auto value=edits.value(key,rule.value);
        if (picker) {
            const auto previous=edits;
            QColorDialog dialog(cssColor(value).isValid()?cssColor(value):QColor(Qt::gray),this);
            dialog.setOption(QColorDialog::ShowAlphaChannel);
            dialog.setOption(QColorDialog::DontUseNativeDialog);
            auto change=[this,key](const QColor& c){
                edits[key]=c.alpha()==255 ? c.name() : QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
                preview();
            };
            connect(&dialog,&QColorDialog::currentColorChanged,this,change);
            if (dialog.exec()) change(dialog.selectedColor());
            else { edits=previous; preview(); }
            return;
        }
        bool ok=false;
        auto text=QInputDialog::getText(this,"Edit CSS value",rule.selector+"\n"+rule.property,QLineEdit::Normal,value,&ok).trimmed();
        if (!ok) return;
        if (!themeRules::valid(text)) { error("Enter one CSS value without braces or semicolons."); return; }
        edits[key]=text;
        preview();
    }

    void refreshRow(const QString& key) {
        auto* row=rows.value(key);
        if (!row) return;
        QString value=edits.value(key,rules.value(key).value);
        if (key==fontKey && !value.isEmpty()) {
            QFont f; f.fromString(value);
            value=f.family()+" "+QString::number(f.pointSize());
        }
        if (value.isEmpty()) value="Use theme";
        row->setText(1,value);
        row->setToolTip(1,value);
        auto font=row->font(1);
        font.setBold(edits.contains(key));
        row->setFont(1,font);
        const QColor color=cssColor(value);
        row->setData(1,Qt::DecorationRole,color.isValid()?QVariant(color):QVariant());
    }
    Values displayed;
    QString path() const { return root.filePath(current + "/" + editFile); }
    void error(const QString& message) { QMessageBox::warning(this, "Theme editor", message); }

    // Qt leaves qproperty values in place when a stylesheet drops a rule.
    QMap<QWidget*, QVariantMap> initialColors;
    void preview()
    {
        setWindowModified(edits != saved);
        QString css=stylesheet(edits);
        theme::Loader::resolveRelativeImagePaths(css,root.filePath(current));
        for (auto widget=initialColors.begin();widget!=initialColors.end();++widget)
            for (auto prop=widget->cbegin();prop!=widget->cend();++prop)
                widget.key()->setProperty(prop.key().toLatin1(),prop.value());
        sample->setStyleSheet(base + "\n" + css);
        for (auto* meter : meters) meter->updateStyleSheet();
        for (const auto& key : displayed.keys()+edits.keys())
            if (displayed.value(key)!=edits.value(key)) refreshRow(key);
        displayed=edits;
        status->setText(isWindowModified() ? "Preview only • Save to apply on next launch" : root.absolutePath());
    }

    bool save()
    {
        Values disk;
        if (!readEdits(path(),disk) || disk != saved) {
            error("Editor.css changed outside the editor. Reopen the theme before saving.");
            return false;
        }
        if (!writeEdits(path(), edits)) {
            error("Could not write " + path());
            return false;
        }
        saved = edits;
        preview();
        status->setText("Saved • Restart JamTaba and select " + current);
        return true;
    }

    bool canLeave()
    {
        if (edits == saved) return true;
        const auto answer = QMessageBox::question(this, "Unsaved changes", "Save changes to " + current + "?",
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
        return answer == QMessageBox::Discard || (answer == QMessageBox::Save && save());
    }

    bool open(const QDir& dir, QString name)
    {
        const auto names = theme::Loader::getAvailableThemes(dir.absolutePath());
        if (names.isEmpty()) {
            error("Choose the Themes folder created by JamTaba. Launch the client once to create it.");
            return false;
        }
        if (!names.contains(name)) name = names.first();
        Values values;
        if (!readEdits(dir.filePath(name + "/" + editFile), values)) {
            error("Unrecognized or modified Editor.css. Back it up and move it outside the theme first.");
            return false;
        }
        const auto css = theme::Loader::loadCSS(dir.absolutePath(), name, false);
        if (css.isEmpty()) return false;
        root = dir;
        current = name;
        saved = edits = values;
        base = css;
        themes->clear();
        themes->addItems(names);
        themes->setCurrentText(name);
        buildIndex();
        for (const auto& key:rows.keys()) refreshRow(key);
        displayed=edits;
        preview();
        return true;
    }

    void copy(bool exporting, bool importing)
    {
        QDir src(root.filePath(current)), dest(root);
        Values values = edits;
        if (importing) {
            if (!canLeave()) return;
            const auto folder = QFileDialog::getExistingDirectory(this, "Import a theme folder");
            if (folder.isEmpty()) return;
            src = QDir(folder);
            if (!theme::Loader::canLoad(QFileInfo(folder).absolutePath(), src.dirName()) ||
                !readEdits(src.filePath(editFile), values)) {
                error("Select a theme containing JamTaba CSS files.");
                return;
            }
        }
        if (exporting) {
            const auto folder = QFileDialog::getExistingDirectory(this, "Export into folder");
            if (folder.isEmpty()) return;
            dest = QDir(folder);
        }
        QString name = src.dirName();
        if (!exporting && !importing) name = "My " + name;
        name = QInputDialog::getText(this, "Theme folder", "New name (keep _nm for night maps)",
                                     QLineEdit::Normal, name).trimmed();
        if (name.isEmpty()) return;
        if (!copyTheme(src,dest,name,values)) {
            error("Could not copy the theme. Use a new folder name, a writable destination outside the source, and no symbolic links.");
            return;
        }
        if (!exporting) open(root,name);
        else status->setText("Exported to " + dest.filePath(name));
    }

    void choose(const QString& key)
    {
        const Values before = edits;
        if (key == fontKey) {
            QFont font = sample->font();
            if (edits.contains(key)) font.fromString(edits.value(key));
            QFontDialog dialog(font,this);
            connect(&dialog,&QFontDialog::currentFontChanged,this,[this](const QFont& f){
                edits[fontKey] = f.toString();
                preview();
            });
            if (dialog.exec()) edits[key] = dialog.selectedFont().toString();
            else edits = before;
        } else {
            QColorDialog dialog(QColor(edits.value(key, "#808080")),this);
            dialog.setWindowTitle(key);
            dialog.setOption(QColorDialog::DontUseNativeDialog);
            connect(&dialog,&QColorDialog::currentColorChanged,this,[this,key](const QColor& color){
                edits[key] = color.name();
                preview();
            });
            if (dialog.exec()) edits[key] = dialog.selectedColor().name();
            else edits = before;
        }
        preview();
    }

    void closeEvent(QCloseEvent* e) override { if (!canLeave()) e->ignore(); }

    void addPages(QTabWidget* tabs) {
        auto* lobby=new QWidget;
        auto* list=new QVBoxLayout(lobby);
        for (int i=0;i<3;++i) {
            auto* card=new JamRoomViewPanel;
            card->setProperty("empty",i==2);
            auto* content=new QFrame;
            content->setObjectName("content");
            auto* grid=new QGridLayout(content);
            auto* title=new QLabel(QString("Studio %1").arg(i+1));
            title->setObjectName("labelName");
            auto* info=new QLabel(QString("%1 / 8 players    120 BPM    16 BPI").arg(i==2?0:i+2));
            info->setObjectName("labelRoomStatus");
            grid->addWidget(title,0,0);
            grid->addWidget(info,1,0,1,3);
            auto* listen=new QPushButton("Listen");
            listen->setObjectName("buttonListen");
            listen->setCheckable(true);
            listen->setChecked(i==0);
            listen->setEnabled(i!=2);
            auto* enter=new QPushButton("Enter");
            enter->setObjectName("buttonEnter");
            grid->addWidget(listen,0,1);
            grid->addWidget(enter,0,2);
            (new QVBoxLayout(card))->addWidget(content);
            list->addWidget(card);
        }
        list->addStretch();
        tabs->addTab(lobby,"Lobby");

        auto* chat=new ChatPanel;
        auto* messages=new QVBoxLayout(chat);
        for (int i=0;i<2;++i) {
            auto* bubble=new ChatMessagePanel;
            bubble->setProperty("systemMessage",i==0);
            auto* grid=new QGridLayout(bubble);
            auto* author=new QLabel(i?"Alex":"Room");
            author->setObjectName("labelUserName");
            auto* timestamp=new QLabel("12:34");
            timestamp->setObjectName("chatTimestamp");
            auto* message=new QLabel(i?"Ready for the next chorus?":"The tempo changed to 120 BPM.");
            message->setObjectName("labelMessage");
            grid->addWidget(author,0,0);
            grid->addWidget(timestamp,0,1);
            grid->addWidget(message,1,0,1,2);
            messages->addWidget(bubble,0,i?Qt::AlignRight:Qt::AlignLeft);
        }
        auto* pm=new QPlainTextEdit("Private • Alex\nCount me in.");
        pm->setReadOnly(true);
        pm->setObjectName("privateTranscript");
        messages->addWidget(pm,1);
        auto* input=new QLineEdit;
        input->setObjectName("chatText");
        input->setPlaceholderText("Type a message");
        messages->addWidget(input);
        tabs->addTab(chat,"Chat");

        auto* looper=new LooperWindow;
        auto* column=new QVBoxLayout(looper);
        auto* rec=new QPushButton("Record");
        rec->setObjectName("buttonRec");
        rec->setCheckable(true);
        rec->setChecked(true);
        column->addWidget(rec);
        auto* layers=new QFrame;
        layers->setObjectName("layersWidget");
        auto* grid=new QGridLayout(layers);
        for (int i=0;i<3;++i) {
            auto* wave=new LooperWavePanel;
            wave->setMinimumHeight(40);
            grid->addWidget(new QLabel(QString::number(i+1)),i,0);
            grid->addWidget(wave,i,1);
            grid->setColumnStretch(1,1);
            auto* mute=new QPushButton("M");
            mute->setObjectName("muteButton");
            mute->setCheckable(true);
            grid->addWidget(mute,i,2);
            if (!i) {
                wave->recording=true;
                connect(rec,&QPushButton::toggled,wave,[wave](bool on){wave->recording=on;});
            }
        }
        column->addWidget(layers,1);
        tabs->addTab(looper,"Looper");
    }

    void buildSample()
    {
        sample->setWindowFlags(Qt::Widget);
        auto* content = new QWidget;
        sample->setCentralWidget(content);
        auto* layout = new QVBoxLayout(content);
        layout->addWidget(new QLabel("Connected as Alex    •    120 BPM    16 BPI"));
        auto* tabs = new QTabWidget;
        tabs->setObjectName("contentTabWidget");
        connect(tabs,&QTabWidget::tabBarClicked,this,[this,tabs](int index){
            if (index>=0 && picking->isChecked()) selectPreview(tabs->tabBar());
        });
        auto* room = new QWidget;
        auto* row = new QHBoxLayout(room);
        for (const auto& name : {"Guitar", "Keys", "Drums"}) {
            const bool local=meters.isEmpty();
            QFrame* track=local ? static_cast<QFrame*>(new LocalTrackViewStandalone) : new NinjamTrackView;
            track->setObjectName(local?"localTrack":"roomStrip");
            auto* strip = new QVBoxLayout(track);
            if (local) {
                auto* field=new QLineEdit(name);
                field->setObjectName("instrumentNameEditor");
                strip->addWidget(field);
                auto* route=new QComboBox;
                route->setObjectName("stripRoute");
                route->addItems({"Stereo 1/2","Stereo 3/4"});
                strip->addWidget(route);
            } else {
                auto* title=new QLabel(name);
                title->setObjectName("groupNameField");
                strip->addWidget(title,0,Qt::AlignCenter);
                auto* country=new QLabel(meters.size()==1?"France":"Chile");
                country->setObjectName("countryLabel");
                strip->addWidget(country,0,Qt::AlignCenter);
            }
            auto* pan = new QSlider(Qt::Horizontal);
            pan->setValue(50);
            strip->addWidget(pan);
            auto* fader = new AudioSlider;
            fader->setOrientation(Qt::Vertical);
            fader->setMinimumHeight(140);
            fader->setValue(100);
            meters << fader;
            strip->addLayout(fader->createFaderLayout(name),1);
            auto* controls = new QHBoxLayout;
            for (auto id : {"muteButton","soloButton"}) {
                auto* button = new QPushButton(*id == 'm' ? "M" : "S");
                button->setObjectName(id);
                button->setCheckable(true);
                button->setChecked(meters.size() == (*id == 'm' ? 1 : 2));
                controls->addWidget(button);
            }
            strip->addLayout(controls);
            if (local) {
                auto* fx=new FxPanelItem;
                fx->setProperty("containPlugin",true);
                (new QHBoxLayout(fx))->addWidget(new QLabel("EQ"));
                strip->addWidget(fx);
                auto* tx=new QPushButton("Transmit");
                tx->setObjectName("xmitButton");
                tx->setCheckable(true);
                tx->setChecked(true);
                strip->addWidget(tx);
            } else {
                auto* gain=new QWidget;
                gain->setObjectName("boostSpinBox");
                auto* steps=new QHBoxLayout(gain);
                for (const auto& sign:{"−","+"}) {
                    auto* b=new QToolButton;
                    b->setText(sign);
                    steps->addWidget(b);
                }
                strip->addWidget(gain);
                auto* receive=new QPushButton("Receive");
                receive->setEnabled(meters.size()==2);
                strip->addWidget(receive);
            }
            row->addWidget(track,1);
        }
        tabs->addTab(room,"Studio [2049]");
        addPages(tabs);
        layout->addWidget(tabs,1);
        auto* footer = new QFrame;
        footer->setObjectName("bottomPanel");
        auto* bottom = new QVBoxLayout(footer);
        auto* beats=new IntervalProgressDisplay;
        beats->setFixedHeight(32);
        bottom->addWidget(beats);
        bottom->addWidget(new QLabel("Room"));
        auto* level = new AudioSlider;
        level->setOrientation(Qt::Horizontal);
        level->setValue(100);
        meters << level;
        bottom->addLayout(level->createFaderLayout("Room"));
        auto* output = new QComboBox;
        output->addItems({"Stereo 1/2","Stereo 3/4","Stereo 5/6","Stereo 7/8"});
        auto* outputRow=new QHBoxLayout;
        outputRow->addWidget(new QLabel("Output"));
        outputRow->addWidget(output,1);
        bottom->addLayout(outputRow);
        layout->addWidget(footer);
        auto* timer = new QTimer(this);
        const auto waves=sample->findChildren<LooperWavePanel*>();
        connect(timer,&QTimer::timeout,this,[this,beats,waves,t=0]() mutable {
            t=(t+1)%64;
            beats->beat=t/4;
            beats->update();
            for (auto* wave:waves) { wave->step=t; wave->update(); }
            for (int i=0; i<meters.size(); ++i) {
                auto* meter = meters[i];
                const float peak = (.51 + .46*std::sin(t*.14+i*2)) * meter->value()/100.;
                meter->setPeak(peak,peak*.75f,peak*.4f,peak*.32f);
            }
        });
        timer->start(80);
    }

public:
    Editor()
    {
        setWindowTitle("Jamtaba Classic Theme Editor[*]");
        resize(1050,680);
        auto* area = new QWidget;
        setCentralWidget(area);
        auto* page = new QVBoxLayout(area);
        auto* actions = new QHBoxLayout;
        page->addLayout(actions);
        actions->addWidget(themes,1);
        auto action = [this,actions](QString text, auto callback) {
            auto* button = new QPushButton(text);
            actions->addWidget(button);
            connect(button,&QPushButton::clicked,this,callback);
            return button;
        };
        action("Folder…",[this]{
            if (!canLeave()) return;
            const auto path = QFileDialog::getExistingDirectory(this,"Choose JamTaba Themes folder",root.absolutePath());
            if (!path.isEmpty()) open(QDir(path),current);
        });
        action("Import…",[this]{ copy(false,true); });
        action("Export…",[this]{ copy(true,false); });
        action("Duplicate…",[this]{ copy(false,false); });
        action("Restore base",[this]{ edits.clear(); preview(); });
        action("Save",[this]{ save(); })->setShortcut(QKeySequence::Save);
        connect(themes,QOverload<int>::of(&QComboBox::activated),this,[this](int index){
            if (!canLeave() || !open(root,themes->itemText(index))) themes->setCurrentText(current);
        });
        auto* body = new QHBoxLayout;
        page->addLayout(body,1);
        auto* toolbox=new QVBoxLayout;
        search->setPlaceholderText("Find a control, selector or property");
        search->setClearButtonEnabled(true);
        auto* pickerRow=new QHBoxLayout;
        picking->setChecked(true);
        picking->setToolTip("Turn off to operate the preview controls normally.");
        pickerRow->addWidget(picking);
        pickerRow->addWidget(showAll);
        toolbox->addLayout(pickerRow);
        toolbox->addWidget(search);
        connect(showAll,&QPushButton::clicked,this,[this]{
            related.clear();
            search->clear();
            filter();
            tree->collapseAll();
            if (auto* row=tree->currentItem()) tree->scrollToItem(row);
        });
        tree->setHeaderLabels({"Control or CSS rule","Value"});
        tree->setColumnWidth(0,235);
        tree->setMinimumWidth(335);
        tree->setUniformRowHeights(true);
        toolbox->addWidget(tree,1);
        auto* tools=new QHBoxLayout;
        auto* edit=new QPushButton("Edit…");
        auto* pick=new QPushButton("Color…");
        auto* reset=new QPushButton("Reset entry");
        for (auto* b:{edit,pick,reset}) tools->addWidget(b);
        toolbox->addLayout(tools);
        connect(search,&QLineEdit::textChanged,this,[this]{related.clear(); filter();});
        connect(tree,&QTreeWidget::itemActivated,this,[this]{editRule(selected());});
        connect(edit,&QPushButton::clicked,this,[this]{editRule(selected());});
        connect(pick,&QPushButton::clicked,this,[this]{editRule(selected(),true);});
        connect(reset,&QPushButton::clicked,this,[this]{edits.remove(selected()); preview();});
        body->addLayout(toolbox,4);
        buildSample();
        body->addWidget(sample,5);
        for (auto* w:sample->findChildren<QWidget*>()) {
            // Leave tabs available for switching pages.
            if (!qobject_cast<QTabBar*>(w) && !qobject_cast<QTabBar*>(w->parentWidget()))
                w->installEventFilter(this);
            const auto* meta=w->metaObject();
            for (int i=QWidget::staticMetaObject.propertyCount();i<meta->propertyCount();++i) {
                const auto prop=meta->property(i);
                if (prop.userType()==QMetaType::QColor && prop.isWritable())
                    initialColors[w].insert(prop.name(),prop.read(w));
            }
        }
        status->setTextInteractionFlags(Qt::TextSelectableByMouse);
        status->setWordWrap(true);
        page->addWidget(status);
    }

    bool start(QString path, const QString& name)
    {
        while (path.isEmpty() || !open(QDir(path),name)) {
            path = QFileDialog::getExistingDirectory(this,"Choose JamTaba Themes folder");
            if (path.isEmpty()) return false;
        }
        return true;
    }
};
}

#ifndef THEME_EDITOR_TEST
int main(int argc, char** argv)
{
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication app(argc,argv);
    Editor editor;
    const auto args = app.arguments();
    QString folder = args.value(1);
    const auto library = theme::library();
    if (folder.isEmpty() && library.exists() && !theme::Loader::getAvailableThemes(library.path()).isEmpty())
        folder = library.path();
    if (!editor.start(folder,args.value(2))) return 0;
    editor.show();
    return app.exec();
}
#endif

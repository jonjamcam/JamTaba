#include "ThemeLoader.h"
#include "widgets/Slider.h"
#include <QtWidgets>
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
    {"Peak hold", "AudioSlider", "qproperty-maxPeakColor"}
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
    return css;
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
    if (!f.open(QIODevice::ReadOnly) || f.size() > 65536) return false;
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
    QMap<QString, QPushButton*> buttons;
    QList<AudioSlider*> meters;

    QString path() const { return root.filePath(current + "/" + editFile); }
    void error(const QString& message) { QMessageBox::warning(this, "Theme editor", message); }

    void preview()
    {
        setWindowModified(edits != saved);
        sample->setStyleSheet(base + "\n" + stylesheet(edits));
        for (auto* meter : meters) meter->updateStyleSheet();
        for (auto it = buttons.begin(); it != buttons.end(); ++it) {
            const auto value = edits.value(it.key());
            auto* button = it.value();
            button->setIcon(QIcon());
            if (value.isEmpty()) button->setText("Use theme");
            else if (it.key() == fontKey) {
                QFont font;
                font.fromString(value);
                button->setText(font.family() + " " + QString::number(font.pointSize()));
            } else {
                QPixmap swatch(20, 16);
                swatch.fill(QColor(value));
                button->setIcon(QIcon(swatch));
                button->setText(value);
            }
        }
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

    void buildSample()
    {
        sample->setWindowFlags(Qt::Widget);
        auto* content = new QWidget;
        sample->setCentralWidget(content);
        auto* layout = new QVBoxLayout(content);
        layout->addWidget(new QLabel("Connected as Alex    •    120 BPM    16 BPI"));
        auto* tabs = new QTabWidget;
        tabs->setObjectName("contentTabWidget");
        auto* room = new QWidget;
        auto* row = new QHBoxLayout(room);
        for (const auto& name : {"Guitar", "Keys", "Drums"}) {
            auto* strip = new QVBoxLayout;
            strip->addWidget(new QLabel(name),0,Qt::AlignCenter);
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
            row->addLayout(strip);
        }
        tabs->addTab(room,"Studio [2049]");
        layout->addWidget(tabs,1);
        auto* footer = new QFrame;
        footer->setObjectName("bottomPanel");
        auto* bottom = new QVBoxLayout(footer);
        bottom->addWidget(new QLabel("Room"));
        auto* level = new AudioSlider;
        level->setOrientation(Qt::Horizontal);
        level->setValue(100);
        meters << level;
        bottom->addLayout(level->createFaderLayout("Room"));
        auto* output = new QComboBox;
        output->addItems({"Stereo 1/2","Stereo 3/4","Stereo 5/6","Stereo 7/8"});
        bottom->addWidget(output);
        layout->addWidget(footer);
        auto* timer = new QTimer(this);
        connect(timer,&QTimer::timeout,this,[this,t=0]() mutable {
            ++t;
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
        setWindowTitle("JamTaba Theme Editor[*]");
        resize(860,600);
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
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        auto* panel = new QWidget;
        auto* grid = new QGridLayout(panel);
        auto add = [this,grid](const QString& key) {
            const int row = buttons.size();
            auto* button = new QPushButton;
            buttons.insert(key,button);
            auto* reset = new QPushButton("↶");
            reset->setToolTip("Restore " + key);
            reset->setFixedWidth(32);
            grid->addWidget(new QLabel(key),row,0);
            grid->addWidget(button,row,1);
            grid->addWidget(reset,row,2);
            connect(button,&QPushButton::clicked,this,[this,key]{choose(key);});
            connect(reset,&QPushButton::clicked,this,[this,key]{edits.remove(key);preview();});
        };
        for (const auto& rule : colors) add(rule.label);
        add(fontKey);
        scroll->setWidget(panel);
        scroll->setMinimumWidth(325);
        body->addWidget(scroll,2);
        buildSample();
        body->addWidget(sample,3);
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
    if (!editor.start(args.value(1),args.value(2))) return 0;
    editor.show();
    return app.exec();
}
#endif

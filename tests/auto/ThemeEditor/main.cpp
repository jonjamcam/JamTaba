#define THEME_EDITOR_TEST
#include "../../../src/ThemeEditor/ThemeEditorMain.cpp"
#include <cstdlib>

#define CHECK(expr) do { if (!(expr)) qFatal("Check failed: %s", #expr); } while (false)

int main(int argc, char** argv)
{
    QApplication app(argc,argv);
    QTemporaryDir temp;
    CHECK(temp.isValid());
    QDir root(temp.path());
    CHECK(root.mkpath("Original/images"));
    const auto path = root.filePath("Original/Editor.css");
    QFile css(root.filePath("Original/General.css"));
    CHECK(css.open(QIODevice::WriteOnly));
    css.write("AudioSlider { qproperty-rmsColor: #112233; }");
    css.close();
    CHECK(css.copy(root.filePath("Original/images/test.txt")));

    Values settings;
    settings["RMS"] = "#abc123";
    settings[fontKey] = QFont("Sans Serif",14,QFont::Bold).toString();
    CHECK(writeEdits(path,settings));
    Values loaded;
    CHECK(readEdits(path,loaded) && loaded == settings);
    settings["css|AudioSlider|qproperty-peakStartColor"] = "#567890";
    settings["Current beat"] = "#123456";
    settings["Chat bubble"] = "#abcdef";
    settings["Waveform"] = "#654321";
    CHECK(writeEdits(path,settings));
    CHECK(readEdits(path,loaded) && loaded == settings);
    CHECK(theme::Loader::loadCSS(root.path(),"Original").contains("#abc123"));
    CHECK(!theme::Loader::loadCSS(root.path(),"Original",false).contains("#abc123"));
    CHECK(copyTheme(QDir(root.filePath("Original")),root,"Copy_nm",settings));
    CHECK(root.exists("Copy_nm/images/test.txt"));
    CHECK(!copyTheme(QDir(root.filePath("Original")),root,"Copy_nm",settings));
    CHECK(!copyTheme(QDir(root.filePath("Original")),root,"../Outside",settings));
    Editor editor;
    CHECK(editor.start(root.path(),"Original"));
    editor.show();
    app.processEvents();
    const auto meters = editor.findChildren<AudioSlider*>();
    CHECK(meters.size()==4);
    auto* tree=editor.findChild<QTreeWidget*>();
    auto* pages=editor.findChild<QTabWidget*>("contentTabWidget");
    auto click=[&](QWidget* w,const QString& key) {
        CHECK(w);
        QMouseEvent down(QEvent::MouseButtonPress,QPointF(3,3),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(w,&down);
        CHECK(tree->currentItem() && tree->currentItem()->text(0)==key);
        CHECK(!tree->currentItem()->isHidden() && tree->currentItem()->parent()->isExpanded());
    };
    auto* mute=pages->findChild<QPushButton*>("muteButton");
    const auto state=mute->isChecked();
    click(mute,"Mute active");
    CHECK(mute->isChecked()==state);
    click(meters.first(),"Fader handle");
    click(editor.findChild<QFrame*>("bottomPanel"),"Bottom panel");
    pages->setCurrentIndex(1);
    click(pages->findChild<QPushButton*>("buttonEnter"),"Enter button");
    pages->setCurrentIndex(2);
    click(pages->findChild<QLabel*>("labelMessage"),"Message text");
    pages->setCurrentIndex(3);
    click(pages->findChild<LooperWavePanel*>(),"Waveform");
    for (auto* button:editor.findChildren<QPushButton*>())
        if (button->text()=="Show all") button->click();
    CHECK(!editor.isWindowModified());
    pages->setCurrentIndex(0);
    for (auto* meter : meters) CHECK(meter->property("rmsColor").value<QColor>() == QColor("#abc123"));
    CHECK(meters.first()->property("peakStartColor").value<QColor>() == QColor("#567890"));
    CHECK(editor.findChild<IntervalProgressDisplay*>()->property("currentBeatColor").value<QColor>() == QColor("#123456"));
    CHECK(editor.findChild<ChatMessagePanel*>()->property("bubbleColor").value<QColor>() == QColor("#abcdef"));
    CHECK(editor.findChild<LooperWavePanel*>()->property("peaksColor").value<QColor>() == QColor("#654321"));
    for (auto* button : editor.findChildren<QPushButton*>())
        if (button->text()=="Restore base") button->click();
    app.processEvents();
    CHECK(editor.isWindowModified());
    CHECK(!editor.findChild<ChatMessagePanel*>()->property("bubbleColor").value<QColor>().isValid());
    CHECK(editor.findChild<IntervalProgressDisplay*>()->property("currentBeatColor").value<QColor>() == QColor(Qt::white));
    for (auto* meter : meters) CHECK(meter->property("rmsColor").value<QColor>() == QColor("#112233"));
    for (auto* button : editor.findChildren<QPushButton*>())
        if (button->text()=="Save") button->click();
    CHECK(!QFile::exists(path) && root.exists("Copy_nm/Editor.css"));
    QFile manual(path);
    CHECK(manual.open(QIODevice::WriteOnly));
    manual.write("QLabel { color: red; }");
    manual.close();
    CHECK(!readEdits(path,loaded));
    if (argc > 1) {
        const auto names = theme::Loader::getAvailableThemes(argv[1]);
        CHECK(names.size() >= 7);
        QSet<QString> keys;
        for (const auto& name : names) {
            const auto index = themeRules::inventory(QDir(QDir(argv[1]).filePath(name)));
            for (auto it=index.begin();it!=index.end();++it) keys.insert(it.key());
            CHECK(editor.start(argv[1],name));
            auto* tabs=editor.findChild<QTabWidget*>("contentTabWidget");
            CHECK(tabs && tabs->count()>=4);
            for (int i=0;i<tabs->count();++i) {
                tabs->setCurrentIndex(i);
                app.processEvents();
                CHECK(!editor.grab().isNull());
            }
        }
        CHECK(keys.size()>2000);
        qInfo() << keys.size() << "rules," << names.size() << "stock previews checked";
    }
    qInfo() << "Theme editor checks passed";
}

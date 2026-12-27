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
    for (auto* meter : meters) CHECK(meter->property("rmsColor").value<QColor>() == QColor("#abc123"));
    for (auto* button : editor.findChildren<QPushButton*>())
        if (button->text()=="Restore base") button->click();
    app.processEvents();
    CHECK(editor.isWindowModified());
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
        for (const auto& name : names) {
            CHECK(editor.start(argv[1],name));
            app.processEvents();
            CHECK(!editor.grab().isNull());
        }
        qInfo() << names.size() << "stock previews checked";
    }
    qInfo() << "Theme editor checks passed";
}

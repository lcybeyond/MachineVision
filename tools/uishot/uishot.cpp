// Offscreen QML screenshot tool.
//
//   uiShot <qml-file> <out.png> [<width>x<height>] [--light]
//
// Loads a QML file (window or item) with the project's generated QML modules on
// the import path, renders it with the software backend, and writes a PNG. Item
// roots are wrapped in a Window so screenshots do not need a display server.
// Used to review Fluent styling and to diff UI changes; it is a development
// tool, not a test.

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <QDebug>

namespace {

struct Options {
    QString qmlPath;
    QString outPath;
    int width = 1280;
    int height = 800;
    bool light = false;
};

bool parseOptions(const QStringList &arguments, Options *options)
{
    const QStringList rest = arguments.mid(1);
    if (rest.size() < 2)
        return false;

    options->qmlPath = rest.at(0);
    options->outPath = rest.at(1);

    for (int i = 2; i < rest.size(); ++i) {
        const QString value = rest.at(i);
        if (value == QLatin1String("--light")) {
            options->light = true;
            continue;
        }
        const QStringList parts = value.split(QLatin1Char('x'));
        if (parts.size() == 2) {
            bool widthOk = false;
            bool heightOk = false;
            const int width = parts.at(0).toInt(&widthOk);
            const int height = parts.at(1).toInt(&heightOk);
            if (widthOk && heightOk && width > 0 && height > 0) {
                options->width = width;
                options->height = height;
                continue;
            }
        }
        qCritical().noquote() << "Unknown argument:" << value;
        return false;
    }
    return true;
}

QString writeWrapper(const Options &options)
{
    const QString wrapperPath = QDir::tempPath() + QStringLiteral("/uishot-wrapper.qml");
    QFile wrapper(wrapperPath);
    if (!wrapper.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qCritical() << "Cannot write wrapper:" << wrapper.errorString();
        return {};
    }

    const QString sourceUrl = QUrl::fromLocalFile(QFileInfo(options.qmlPath).absoluteFilePath()).toString();

    QTextStream stream(&wrapper);
    stream << "import QtQuick\n"
           << "import QtQuick.Window\n"
           << "import com.lcy.theme\n"
           << "\n"
           << "Window {\n"
           << "    width: " << options.width << "\n"
           << "    height: " << options.height << "\n"
           << "    visible: true\n"
           << "    color: Theme.canvas\n"
           << "    property bool lightPreview: " << (options.light ? "true" : "false") << "\n"
           << "    Component.onCompleted: Theme.darkMode = !lightPreview\n"
           << "\n"
           << "    Loader {\n"
           << "        anchors.fill: parent\n"
           << "        source: \"" << sourceUrl << "\"\n"
           << "    }\n"
           << "}\n";
    wrapper.close();
    return wrapperPath;
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    // Deterministic, display-free rendering.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);

    Options options;
    if (!parseOptions(app.arguments(), &options)) {
        qCritical() << "Usage: uiShot <qml-file> <out.png> [<width>x<height>] [--light]";
        return 2;
    }

    const QString qmlPath = QFileInfo(options.qmlPath).absoluteFilePath();
    if (!QFile::exists(qmlPath)) {
        qCritical() << "No such QML file:" << qmlPath;
        return 2;
    }

    QQmlEngine engine;
    engine.addImportPath(QStringLiteral(MACHINEVISION_BUILD_DIR));

    // A QML file may already be a window (Window/ApplicationWindow). Prefer
    // loading it directly; only item roots need the wrapping window.
    QObject *root = nullptr;
    {
        QQmlComponent direct(&engine, QUrl::fromLocalFile(qmlPath));
        if (direct.isError()) {
            // 不是"可忽略"的错误：把原因打出来，便于区分"文件本身错"与"需要套窗口"
            qWarning().noquote() << "Direct load failed," << qmlPath
                                 << "- falling back to wrapped window";
            const QList<QQmlError> errors = direct.errors();
            for (const QQmlError &error : errors)
                qWarning().noquote() << "  " << error.toString();
        } else {
            root = direct.create();
            if (!root) {
                qCritical().noquote() << "Failed to create" << qmlPath;
                const QList<QQmlError> errors = direct.errors();
                for (const QQmlError &error : errors)
                    qCritical().noquote() << "  " << error.toString();
                return 1;
            }
        }
    }

    auto *window = qobject_cast<QQuickWindow *>(root);
    if (!window) {
        // Keep the discarded instance alive: destroying a QML object that has
        // pending Qt.callLater() callbacks makes the engine log null derefs.
        root = nullptr;

        const QString wrapperPath = writeWrapper(options);
        if (wrapperPath.isEmpty())
            return 1;

        QQmlComponent component(&engine, QUrl::fromLocalFile(wrapperPath));
        if (component.isError()) {
            qCritical().noquote() << "Failed to load" << qmlPath;
            const QList<QQmlError> errors = component.errors();
            for (const QQmlError &error : errors)
                qCritical().noquote() << "  " << error.toString();
            return 1;
        }

        root = component.create();
        window = qobject_cast<QQuickWindow *>(root);
    }

    if (!window) {
        qCritical() << "Wrapper did not create a window";
        delete root;
        return 1;
    }

    QTimer::singleShot(1200, window, [window, &options, &app]() {
        const QImage image = window->grabWindow();
        if (image.isNull()) {
            qCritical() << "grabWindow returned an empty image";
            app.exit(1);
            return;
        }
        if (!image.save(options.outPath)) {
            qCritical() << "Cannot write" << options.outPath;
            app.exit(1);
            return;
        }
        qInfo().noquote() << "Wrote" << options.outPath << image.width() << "x" << image.height();
        app.exit(0);
    });

    return app.exec();
}

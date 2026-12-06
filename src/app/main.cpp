#include <QGuiApplication>
#include <QImage>
#include <QQmlContext>
#include <QQuickWindow>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QTimer>


int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Keep native platform styles from overriding the application's own Fluent
    // QML controls. All visible control styling lives in ui/qml/components.
    QQuickStyle::setStyle("Basic");

    QQmlApplicationEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath());

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    // 文档截图/自动验收：MACHINEVISION_START_PAGE 指定启动页签，
    // MACHINEVISION_APP_SHOT 在界面稳定后截图并退出。
    engine.rootContext()->setContextProperty(
        QStringLiteral("startupPage"),
        qEnvironmentVariableIntValue("MACHINEVISION_START_PAGE"));
    engine.loadFromModule("MachineVision", "Main");

    // 无头联调/CI 钩子：MACHINEVISION_AUTOLOGIN=user:pass 自动登录并连接默认 PLC。
    // 仅在该环境变量存在时生效，正常启动完全不受影响。
    const QString autoLogin = qEnvironmentVariable("MACHINEVISION_AUTOLOGIN");
    if (!autoLogin.isEmpty() && !autoLogin.contains(QLatin1Char(':'))) {
        qWarning("MACHINEVISION_AUTOLOGIN 需要 user:pass 格式");
    } else if (!autoLogin.isEmpty()) {
        const QStringList parts = autoLogin.split(QLatin1Char(':'));
        const QString user = parts.value(0);
        QString password = parts.value(1);
        QObject *auth = engine.singletonInstance<QObject *>(
            QStringLiteral("com.lcy.authManager"), QStringLiteral("AuthManager"));
        if (auth) {
            bool loggedIn = false;
            QMetaObject::invokeMethod(auth, "login", Q_RETURN_ARG(bool, loggedIn),
                                      Q_ARG(QString, user), Q_ARG(QString, password));
            if (!loggedIn) {
                qWarning("自动登录失败");
            } else if (auth->property("passwordChangeRequired").toBool()) {
                bool changed = false;
                QMetaObject::invokeMethod(auth, "changePassword",
                                          Q_RETURN_ARG(bool, changed),
                                          Q_ARG(QString, password),
                                          Q_ARG(QString, password + QStringLiteral("Aa1!")));
                if (!changed)
                    qWarning("自动改密失败");
            }
        }
        QTimer::singleShot(1500, &engine, [&engine]() {
            for (QObject *root : engine.rootObjects()) {
                QObject *manager = root->findChild<QObject *>(
                    QStringLiteral("connectionManager"));
                if (!manager)
                    continue;
                QObject *connection = nullptr;
                QMetaObject::invokeMethod(manager, "connection",
                                          Q_RETURN_ARG(QObject *, connection),
                                          Q_ARG(QString, QStringLiteral("modbus1")));
                if (connection)
                    QMetaObject::invokeMethod(connection, "connect");
            }
        });
    }

    const QString shotPath = qEnvironmentVariable("MACHINEVISION_APP_SHOT");
    if (!shotPath.isEmpty()) {
        QTimer::singleShot(2500, &app, [&engine, shotPath]() {
            bool saved = false;
            for (QObject *object : engine.rootObjects()) {
                auto *window = qobject_cast<QQuickWindow *>(object);
                if (!window)
                    continue;
                const QImage image = window->grabWindow();
                saved = !image.isNull() && image.save(shotPath);
                break;
            }
            QCoreApplication::exit(saved ? 0 : 1);
        });
    }

    return app.exec();
}

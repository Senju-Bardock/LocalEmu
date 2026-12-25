// creates the app, loads interfaces and waits for events

#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
	QGuiApplication app(argc, argv);
	QQmlApplicationEngine engine;
	engine.load(Qurl("qrc:/LocalEmu/qml/Main.qml"));
	if (engine.rootObjects().isEmpty())
		return 1;
	return app.exec();
}

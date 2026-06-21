#include <QApplication>
#include <KAboutData>
#include "ScannerEngine.h"
#include "MainWindow.h"
#include "Version.h"

int main(int argc, char* argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--version") {
            std::cout << "kiztree v" << Version::VERSION << std::endl;
            return 0;
        }
    }

    QApplication app(argc, argv);

    KAboutData aboutData(
        QStringLiteral("kiztree"),
        QStringLiteral("KizTree"),
        QString::fromUtf8(Version::VERSION),
        QStringLiteral("A fast disk space analyzer for Linux, inspired by WizTree for Windows."),
        KAboutLicense::GPL_V3,
        QStringLiteral("KizTree")
    );

    aboutData.addAuthor("KizTree", "Developer");
    aboutData.setHomepage("https://github.com/kiztree");

    KAboutData::setApplicationData(aboutData);

    QApplication::setDesktopFileName(QStringLiteral("net.kiztree.kiztree"));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("drive-harddisk")));

    MainWindow window;
    window.show();

    return app.exec();
}

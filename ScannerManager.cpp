#include <QProcess>
#include <QCoreApplication>
#include <QDataStream>
#include <QDebug>
#include <QMessageBox>
#include <limits>
#include "ScannerManager.h"

ScannerManager::ScannerManager(QObject *parent) : QObject(parent) {}

ScannerManager::~ScannerManager() {
    requestCancel();
}

std::optional<ScannerEngine::SearchDatabase> ScannerManager::scanDevice(const QString &devicePath, const QString &fsType, const QString &mountPoint) {
    m_isRunning = true;
    m_cancelRequested = false;
    Q_EMIT scannerStarted();
    Q_EMIT progressMessage("Authenticating and starting scanner...");

    auto helper = std::make_unique<QProcess>();
    QString helperPath = QCoreApplication::applicationDirPath() + "/kiztree-scanner-helper";

    qDebug() << "Launching helper:" << helperPath << "on" << devicePath << "type:" << fsType;
    QStringList args = {helperPath, devicePath, fsType};
    if (!mountPoint.isEmpty() && fsType == "btrfs") {
        args << mountPoint;
    }
    helper->start("pkexec", args);

    QByteArray rawData;
    rawData.reserve(1024 * 1024 * 16);

    QByteArray stderrBuf;
    stderrBuf.reserve(4096);
    int lastPct = -1;

    auto drainAndParseStderr = [&](bool flushPartialLine = false) {
        stderrBuf += helper->readAllStandardError();
        std::optional<int> latestPctSeen;

        auto consumeLine = [&](QByteArrayView lineView) {
            static constexpr QByteArrayView kPrefix("KIZTREE_PROGRESS ");
            if (!lineView.startsWith(kPrefix)) {
                return;
            }

            bool ok = false;
            int pct = lineView.mid(kPrefix.size()).trimmed().toInt(&ok);
            if (!ok) {
                return;
            }

            pct = std::clamp(pct, 0, 100);
            latestPctSeen = pct;
        };

        while (true) {
            const int nl = stderrBuf.indexOf('\n');
            if (nl < 0) {
                break;
            }

            QByteArrayView lineView(stderrBuf.constData(), nl);
            consumeLine(lineView);
            stderrBuf.remove(0, nl + 1);
        }

        if (flushPartialLine && !stderrBuf.isEmpty()) {
            consumeLine(stderrBuf);
            stderrBuf.clear();
        }

        if (latestPctSeen && *latestPctSeen != lastPct) {
            lastPct = *latestPctSeen;
            Q_EMIT progressValue(lastPct);
            Q_EMIT progressMessage(QStringLiteral("Scanning device... %1%").arg(lastPct));
        }
    };

    while (!helper->waitForFinished(100)) {
        QCoreApplication::processEvents();
        rawData += helper->readAllStandardOutput();
        drainAndParseStderr();

        if (m_cancelRequested) {
            qDebug() << "Cancellation requested. Abandoning process...";
            helper->kill();

            QProcess* helperPtr = helper.release();
            connect(helperPtr, &QProcess::finished, helperPtr, &QObject::deleteLater);

            m_isRunning = false;
            Q_EMIT progressMessage("Scanner cancelled.");
            Q_EMIT scannerFinished();
            return std::nullopt;
        }
    }

    rawData += helper->readAllStandardOutput();
    drainAndParseStderr();

    if (helper->exitCode() != 0) {
        m_isRunning = false;
        qDebug() << "Helper failed with exit code" << helper->exitCode();
        Q_EMIT progressMessage("Scanner failed.");
        Q_EMIT errorMessage("Scanner Helper Failed",
            QString("The scanner process exited with code %1.\n\n"
                    "This usually means the partition is busy or pkexec was cancelled.")
            .arg(helper->exitCode()));
        Q_EMIT scannerFinished();
        return std::nullopt;
    }

    qDebug() << "Helper finished with exit code" << helper->exitCode();
    Q_EMIT progressMessage("Processing data from helper...");
    QCoreApplication::processEvents();

    if (rawData.isEmpty()) {
        m_isRunning = false;
        qDebug() << "No data received from helper.";
        Q_EMIT progressMessage("No data received.");
        Q_EMIT errorMessage("No Data Received",
            "The scanner helper finished but sent no data.");
        Q_EMIT scannerFinished();
        return std::nullopt;
    }

    QDataStream stream(rawData);
    stream.setByteOrder(QDataStream::LittleEndian);

    ScannerEngine::SearchDatabase db;

    auto readVal = [&](auto& val) {
        return stream.readRawData(reinterpret_cast<char*>(&val), sizeof(val)) == sizeof(val);
    };

    // 1. Read record count
    quint64 recordCount = 0;
    if (!readVal(recordCount)) {
        m_isRunning = false;
        Q_EMIT progressMessage("Data stream error.");
        Q_EMIT errorMessage("Data Stream Error", "Failed to read record count from the helper stream.");
        Q_EMIT scannerFinished();
        return std::nullopt;
    }
    qDebug() << "Helper reporting" << recordCount << "records. Allocating memory...";

    static constexpr quint64 kMaxRecords = 500'000'000ULL;
    if (recordCount == 0 || recordCount > kMaxRecords) {
        m_isRunning = false;
        Q_EMIT progressMessage("Data stream error.");
        Q_EMIT errorMessage("Data Stream Error",
            QString("Helper returned an invalid record count: %1").arg(recordCount));
        Q_EMIT scannerFinished();
        return std::nullopt;
    }

    // 2. Read records
    const quint64 recordBytes64 = recordCount * static_cast<quint64>(sizeof(ScannerEngine::FileRecord));
    if (recordBytes64 / static_cast<quint64>(sizeof(ScannerEngine::FileRecord)) != recordCount) {
        m_isRunning = false;
        Q_EMIT progressMessage("Data stream error.");
        Q_EMIT errorMessage("Data Stream Error", "Record byte size overflow.");
        Q_EMIT scannerFinished();
        return std::nullopt;
    }

    if (recordBytes64 > static_cast<quint64>(std::numeric_limits<qint64>::max())) {
        m_isRunning = false;
        Q_EMIT progressMessage("Data stream error.");
        Q_EMIT errorMessage("Data Stream Error", "Record data is too large to read safely.");
        Q_EMIT scannerFinished();
        return std::nullopt;
    }

    try {
        db.records.resize(recordCount);
    } catch (const std::exception& e) {
        m_isRunning = false;
        Q_EMIT progressMessage("Memory allocation failed.");
        Q_EMIT errorMessage("Memory Allocation Failed",
            QString("Failed to allocate memory for %1 records.\nError: %2")
            .arg(recordCount).arg(e.what()));
        Q_EMIT scannerFinished();
        return std::nullopt;
    }

    if (stream.readRawData(reinterpret_cast<char*>(db.records.data()),
                           static_cast<qint64>(recordBytes64)) != static_cast<qint64>(recordBytes64)) {
        m_isRunning = false;
        Q_EMIT progressMessage("Data stream error.");
        Q_EMIT errorMessage("Data Stream Error", "Truncated stream while reading records.");
        Q_EMIT scannerFinished();
        return std::nullopt;
    }
    qDebug() << "Records transfer complete.";

    // 3. Read string pool size
    quint64 poolSize = 0;
    if (!readVal(poolSize)) {
        m_isRunning = false;
        Q_EMIT progressMessage("Data stream error.");
        Q_EMIT errorMessage("Data Stream Error", "Failed to read string pool size.");
        Q_EMIT scannerFinished();
        return std::nullopt;
    }

    static constexpr quint64 kMaxPoolBytes = 8ULL * 1024 * 1024 * 1024;
    if (poolSize == 0 || poolSize > kMaxPoolBytes) {
        m_isRunning = false;
        Q_EMIT progressMessage("Data stream error.");
        Q_EMIT errorMessage("Data Stream Error",
            QString("Helper returned an invalid string pool size: %1 bytes").arg(poolSize));
        Q_EMIT scannerFinished();
        return std::nullopt;
    }

    if (poolSize > static_cast<quint64>(std::numeric_limits<qint64>::max())) {
        m_isRunning = false;
        Q_EMIT progressMessage("Data stream error.");
        Q_EMIT errorMessage("Data Stream Error", "String pool is too large to read safely.");
        Q_EMIT scannerFinished();
        return std::nullopt;
    }

    qDebug() << "String pool size:" << poolSize;

    // 4. Read string pool
    db.stringPool.resize(poolSize);
    if (stream.readRawData(db.stringPool.data(), static_cast<qint64>(poolSize)) != static_cast<qint64>(poolSize)) {
        m_isRunning = false;
        Q_EMIT progressMessage("Data stream error.");
        Q_EMIT errorMessage("Data Stream Error", "Truncated stream while reading string pool.");
        Q_EMIT scannerFinished();
        return std::nullopt;
    }

    qDebug() << "Data processing complete.";
    Q_EMIT progressMessage("Data processing complete.");
    QCoreApplication::processEvents();

    m_isRunning = false;
    Q_EMIT scannerFinished();
    return db;
}

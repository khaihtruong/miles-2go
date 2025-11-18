#include "fit_processor.hpp"

#include <QApplication>
#include <QFileDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QFormLayout>
#include <QPushButton>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QFile>
#include <QTextStream>
#include <QMessageBox>
#include <QStandardPaths>
#include <QDir>
#include <QColor>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>

namespace {

QString formatDuration(double seconds) {
    if (seconds <= 0.0) {
        return "00:00:00";
    }
    const auto totalSeconds = static_cast<long long>(seconds + 0.5);
    const auto hours = totalSeconds / 3600;
    const auto minutes = (totalSeconds % 3600) / 60;
    const auto secs = totalSeconds % 60;
    return QString("%1:%2:%3")
        .arg(hours, 2, 10, QChar('0'))
        .arg(minutes, 2, 10, QChar('0'))
        .arg(secs, 2, 10, QChar('0'));
}

QString formatPace(double speedMetersPerSecond) {
    constexpr double metersPerMile = 1609.34;
    if (speedMetersPerSecond <= 0.0) {
        return "N/A";
    }
    const auto totalSeconds = static_cast<int>(std::round(metersPerMile / speedMetersPerSecond));
    const auto minutes = totalSeconds / 60;
    const auto seconds = totalSeconds % 60;
    return QString("%1:%2 min/mi").arg(minutes).arg(seconds, 2, 10, QChar('0'));
}

QString formatSummary(const FitRecordSummary& records) {
    if (records.messageCount == 0) {
        return "No record messages found.";
    }

    constexpr double metersPerMile = 1609.34;
    const auto totalDistanceMiles = records.totalDistanceMeters / metersPerMile;
    const auto durationSeconds = records.durationSeconds();
    const auto avgSpeedDistance = durationSeconds > 0.0
        ? records.totalDistanceMeters / durationSeconds
        : 0.0;
    const auto avgSpeedSamples = records.averageSpeedMetersPerSecond();

    QStringList lines;
    lines << QString("Total distance: %1 mi").arg(totalDistanceMiles, 0, 'f', 2);
    lines << QString("Duration: %1 (%2 s)").arg(formatDuration(durationSeconds)).arg(durationSeconds, 0, 'f', 0);
    lines << QString("Average pace (distance/time): %1").arg(formatPace(avgSpeedDistance));
    lines << QString("Average pace (samples): %1").arg(formatPace(avgSpeedSamples));
    lines << QString("Best pace: %1").arg(formatPace(records.maxSpeedMetersPerSecond));
    lines << QString("Average heart rate: %1 bpm").arg(records.averageHeartRateBpm(), 0, 'f', 1);
    lines << QString("Max heart rate: %1 bpm").arg(static_cast<int>(records.maxHeartRate));
    return lines.join("\n");
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QWidget window;
    window.setWindowTitle("miles-2go — FIT Viewer");

    auto* layout = new QVBoxLayout(&window);

    auto* tabs = new QTabWidget();
    layout->addWidget(tabs);

    // Plan tab
    auto* planPage = new QWidget();
    auto* planLayout = new QVBoxLayout(planPage);

    const QString appDataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString planDbPath = appDataDir.isEmpty()
        ? QString()
        : (QDir(appDataDir).filePath("plan.sqlite"));
    if (!appDataDir.isEmpty()) {
        QDir().mkpath(appDataDir);
    }
    QString activePlanPath; // last imported/exported CSV path

    const QStringList planHeaders = {
        "Week",
        "Day",
        "Workout Type",
        "Description",
        "Pace/Effort",
        "Result Distance",
        "Result Pace",
        "Result Duration",
        "FIT Path"
    };

    const int colResultDistance = 5;
    const int colResultPace = 6;
    const int colResultDuration = 7;
    const int colFitPath = 8;

    auto openPlanDatabase = [&]() -> bool {
        if (planDbPath.isEmpty()) {
            return false;
        }
        auto db = QSqlDatabase::addDatabase("QSQLITE");
        db.setDatabaseName(planDbPath);
        if (!db.open()) {
            QMessageBox::warning(&window, "Database error", "Could not open plan database: " + db.lastError().text());
            return false;
        }
        QSqlQuery query;
        if (!query.exec("CREATE TABLE IF NOT EXISTS plan_rows ("
                        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                        "position INTEGER,"
                        "week TEXT,"
                        "day TEXT,"
                        "workout_type TEXT,"
                        "description TEXT,"
                        "pace_effort TEXT,"
                        "result_distance TEXT,"
                        "result_pace TEXT,"
                        "result_duration TEXT,"
                        "fit_path TEXT"
                        ")")) {
            QMessageBox::warning(&window, "Database error", "Failed to create plan table: " + query.lastError().text());
            return false;
        }
        if (!query.exec("CREATE TABLE IF NOT EXISTS settings ("
                        "key TEXT PRIMARY KEY,"
                        "value TEXT"
                        ")")) {
            QMessageBox::warning(&window, "Database error", "Failed to create settings table: " + query.lastError().text());
            return false;
        }
        return true;
    };

    const auto resultColumns = std::array<int, 4>{colResultDistance, colResultPace, colResultDuration, colFitPath};
    auto* table = new QTableWidget();
    table->setColumnCount(planHeaders.size());
    table->setHorizontalHeaderLabels(planHeaders);
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->setVisible(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::AllEditTriggers);
    for (int col : resultColumns) {
        if (auto* headerItem = table->horizontalHeaderItem(col)) {
            headerItem->setBackground(QColor(235, 245, 255));
        }
    }

    auto* importButton = new QPushButton("Import CSV…");
    auto* exportButton = new QPushButton("Export CSV…");
    auto* addRowButton = new QPushButton("Add Row");
    auto* attachFitButton = new QPushButton("Attach FIT to selected row…");

    auto* buttonPlanRow = new QHBoxLayout();
    buttonPlanRow->addWidget(importButton);
    buttonPlanRow->addWidget(exportButton);
    buttonPlanRow->addWidget(addRowButton);
    buttonPlanRow->addWidget(attachFitButton);
    buttonPlanRow->addStretch(1);

    planLayout->addLayout(buttonPlanRow);
    planLayout->addWidget(table);
    auto* reviewGroup = new QGroupBox("LLM Review");
    auto* reviewLayout = new QVBoxLayout(reviewGroup);
    auto* reviewButton = new QPushButton("Review plan with LLM (preview)");
    auto* reviewOutput = new QTextEdit();
    reviewOutput->setReadOnly(true);
    reviewLayout->addWidget(reviewButton);
    reviewLayout->addWidget(reviewOutput);
    planLayout->addWidget(reviewGroup);

    auto setRowItem = [&](int row, int col, const QString& value) {
        auto* item = new QTableWidgetItem(value);
        if (std::find(resultColumns.begin(), resultColumns.end(), col) != resultColumns.end()) {
            item->setBackground(QColor(235, 245, 255));
        }
        table->setItem(row, col, item);
    };

    auto clearTable = [table]() {
        table->setRowCount(0);
    };

    auto savePlanToDb = [&]() {
        QSqlDatabase db = QSqlDatabase::database();
        if (!db.isOpen()) {
            return false;
        }
        QSqlQuery txStart;
        txStart.exec("BEGIN TRANSACTION");
        QSqlQuery clear;
        clear.exec("DELETE FROM plan_rows");

        QSqlQuery insert;
        insert.prepare("INSERT INTO plan_rows (position, week, day, workout_type, description, pace_effort, result_distance, result_pace, result_duration, fit_path) "
                       "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");

        for (int row = 0; row < table->rowCount(); ++row) {
            insert.bindValue(0, row);
            insert.bindValue(1, table->item(row, 0) ? table->item(row, 0)->text() : "");
            insert.bindValue(2, table->item(row, 1) ? table->item(row, 1)->text() : "");
            insert.bindValue(3, table->item(row, 2) ? table->item(row, 2)->text() : "");
            insert.bindValue(4, table->item(row, 3) ? table->item(row, 3)->text() : "");
            insert.bindValue(5, table->item(row, 4) ? table->item(row, 4)->text() : "");
            insert.bindValue(6, table->item(row, 5) ? table->item(row, 5)->text() : "");
            insert.bindValue(7, table->item(row, 6) ? table->item(row, 6)->text() : "");
            insert.bindValue(8, table->item(row, 7) ? table->item(row, 7)->text() : "");
            insert.bindValue(9, table->item(row, 8) ? table->item(row, 8)->text() : "");
            if (!insert.exec()) {
                QMessageBox::warning(&window, "Database error", "Failed to save plan row: " + insert.lastError().text());
                QSqlQuery rollback;
                rollback.exec("ROLLBACK");
                return false;
            }
        }
        QSqlQuery commit;
        commit.exec("COMMIT");
        return true;
    };

    auto saveSetting = [&](const QString& key, const QString& value) {
        QSqlDatabase db = QSqlDatabase::database();
        if (!db.isOpen()) {
            return;
        }
        QSqlQuery query;
        query.prepare("INSERT INTO settings (key, value) VALUES (:key, :value) "
                      "ON CONFLICT(key) DO UPDATE SET value = excluded.value");
        query.bindValue(":key", key);
        query.bindValue(":value", value);
        if (!query.exec()) {
            QMessageBox::warning(&window, "Database error", "Failed to save setting: " + query.lastError().text());
        }
    };

    auto loadSetting = [&](const QString& key) -> QString {
        QSqlDatabase db = QSqlDatabase::database();
        if (!db.isOpen()) {
            return {};
        }
        QSqlQuery query;
        query.prepare("SELECT value FROM settings WHERE key = :key");
        query.bindValue(":key", key);
        if (!query.exec()) {
            return {};
        }
        if (query.next()) {
            return query.value(0).toString();
        }
        return {};
    };

    auto loadPlanFromDb = [&]() {
        QSqlDatabase db = QSqlDatabase::database();
        if (!db.isOpen()) {
            return false;
        }
        QSqlQuery query("SELECT week, day, workout_type, description, pace_effort, result_distance, result_pace, result_duration, fit_path "
                        "FROM plan_rows ORDER BY position ASC");
        if (query.lastError().isValid()) {
            return false;
        }

        clearTable();
        int row = 0;
        while (query.next()) {
            table->insertRow(row);
            for (int col = 0; col < table->columnCount(); ++col) {
                setRowItem(row, col, query.value(col).toString());
            }
            ++row;
        }
        return true;
    };

    QObject::connect(addRowButton, &QPushButton::clicked, [table, setRowItem]() {
        const int row = table->rowCount();
        table->insertRow(row);
        for (int col = 0; col < table->columnCount(); ++col) {
            setRowItem(row, col, QString());
        }
    });

    if (openPlanDatabase()) {
        loadPlanFromDb();
    }

    QObject::connect(importButton, &QPushButton::clicked, [&, table, clearTable, planHeaders, setRowItem, savePlanToDb]() {
        const QString fileName = QFileDialog::getOpenFileName(
            &window,
            "Import plan CSV",
            QString::fromStdString(std::filesystem::current_path().string()),
            "CSV files (*.csv);;All files (*)"
        );
        if (fileName.isEmpty()) {
            return;
        }

        QFile file(fileName);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QMessageBox::warning(&window, "Import failed", "Could not open CSV for reading.");
            return;
        }

        clearTable();
        QTextStream in(&file);
        bool firstLine = true;
        while (!in.atEnd()) {
            const QString line = in.readLine();
            if (line.isEmpty()) {
                continue;
            }
            const QStringList parts = line.split(',');
            if (firstLine) {
                firstLine = false;
                if (parts == planHeaders) {
                    continue;
                }
            }
            const int row = table->rowCount();
            table->insertRow(row);
            for (int col = 0; col < table->columnCount(); ++col) {
                const QString value = col < parts.size() ? parts[col].trimmed() : QString();
                setRowItem(row, col, value);
            }
        }

        activePlanPath = fileName;
        savePlanToDb();
    });

    QObject::connect(exportButton, &QPushButton::clicked, [&, table, planHeaders, savePlanToDb]() {
        const QString fileName = QFileDialog::getSaveFileName(
            &window,
            "Export plan CSV",
            QString::fromStdString(std::filesystem::current_path().string()),
            "CSV files (*.csv);;All files (*)"
        );
        if (fileName.isEmpty()) {
            return;
        }

        QFile file(fileName);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QMessageBox::warning(&window, "Export failed", "Could not open CSV for writing.");
            return;
        }

        QTextStream out(&file);
        out << planHeaders.join(',') << '\n';
        for (int row = 0; row < table->rowCount(); ++row) {
            QStringList cells;
            for (int col = 0; col < table->columnCount(); ++col) {
                const auto* item = table->item(row, col);
                cells << (item ? item->text() : "");
            }
            out << cells.join(',') << '\n';
        }

        activePlanPath = fileName;
        savePlanToDb();
    });

    auto metersToMiles = [](double meters) {
        constexpr double metersPerMile = 1609.34;
        return meters / metersPerMile;
    };

    QObject::connect(attachFitButton, &QPushButton::clicked, [&, table, metersToMiles, colResultDistance, colResultPace, colResultDuration, colFitPath, savePlanToDb]() {
        const int row = table->currentRow();
        if (row < 0) {
            QMessageBox::information(&window, "No row selected", "Select a plan row first.");
            return;
        }

        const QString fileName = QFileDialog::getOpenFileName(
            &window,
            "Attach FIT to selected row",
            QString::fromStdString(std::filesystem::current_path().string()),
            "FIT files (*.fit);;All files (*)"
        );
        if (fileName.isEmpty()) {
            return;
        }

        try {
            const auto utf8 = fileName.toUtf8();
            const std::string filePath(utf8.constData(), static_cast<std::size_t>(utf8.size()));

            FitProcessor processor;
            const auto result = processor.process(filePath);
            const auto& records = result.recordSummary;

            const double distanceMiles = metersToMiles(records.totalDistanceMeters);
            const double durationSeconds = records.durationSeconds();
            const double avgSpeedDistance = durationSeconds > 0.0
                ? records.totalDistanceMeters / durationSeconds
                : 0.0;

            setRowItem(row, colFitPath, fileName);
            setRowItem(row, colResultDistance, QString::number(distanceMiles, 'f', 2));
            setRowItem(row, colResultPace, formatPace(avgSpeedDistance));
            setRowItem(row, colResultDuration, formatDuration(durationSeconds));
            savePlanToDb();
        } catch (const std::exception& ex) {
            QMessageBox::warning(&window, "FIT parse failed", QString::fromUtf8(ex.what()));
        }
    });

    tabs->addTab(planPage, "Plan");

    // Summary tab
    auto* summaryPage = new QWidget();
    auto* summaryPageLayout = new QVBoxLayout(summaryPage);

    auto* buttonRow = new QHBoxLayout();
    auto* loadButton = new QPushButton("Open FIT…");
    auto* pathLabel = new QLabel("No file loaded");
    pathLabel->setWordWrap(true);
    buttonRow->addWidget(loadButton);
    buttonRow->addWidget(pathLabel, 1);

    auto* summaryBox = new QGroupBox("Workout Summary");
    auto* summaryContentLayout = new QVBoxLayout(summaryBox);
    auto* summaryText = new QTextEdit();
    summaryText->setReadOnly(true);
    summaryContentLayout->addWidget(summaryText);

    summaryPageLayout->addLayout(buttonRow);
    summaryPageLayout->addWidget(summaryBox);
    summaryPageLayout->setContentsMargins(0, 0, 0, 0);

    tabs->addTab(summaryPage, "Summary");

    // Settings tab
    auto* settingsPage = new QWidget();
    auto* settingsLayout = new QVBoxLayout(settingsPage);

    auto* openAiBox = new QGroupBox("OpenAI");
    auto* openAiForm = new QFormLayout(openAiBox);
    auto* openAiKey = new QLineEdit();
    openAiKey->setEchoMode(QLineEdit::Password);
    auto* openAiModel = new QComboBox();
    openAiModel->addItems({"gpt-4.1", "gpt-4o", "gpt-3.5-turbo"});
    openAiForm->addRow("API key:", openAiKey);
    openAiForm->addRow("Model:", openAiModel);

    auto* claudeBox = new QGroupBox("Claude");
    auto* claudeForm = new QFormLayout(claudeBox);
    auto* claudeKey = new QLineEdit();
    claudeKey->setEchoMode(QLineEdit::Password);
    auto* claudeModel = new QComboBox();
    claudeModel->addItems({"claude-3-5-sonnet-latest", "claude-3-opus-20240229"});
    claudeForm->addRow("API key:", claudeKey);
    claudeForm->addRow("Model:", claudeModel);

    // load settings into UI
    if (openPlanDatabase()) {
        openAiKey->setText(loadSetting("openai_key"));
        const auto openAiModelStored = loadSetting("openai_model");
        if (!openAiModelStored.isEmpty()) {
            const int idx = openAiModel->findText(openAiModelStored);
            if (idx >= 0) {
                openAiModel->setCurrentIndex(idx);
            }
        }

        claudeKey->setText(loadSetting("claude_key"));
        const auto claudeModelStored = loadSetting("claude_model");
        if (!claudeModelStored.isEmpty()) {
            const int idx = claudeModel->findText(claudeModelStored);
            if (idx >= 0) {
                claudeModel->setCurrentIndex(idx);
            }
        }
    }

    QObject::connect(openAiKey, &QLineEdit::editingFinished, [&, openAiKey]() {
        saveSetting("openai_key", openAiKey->text());
    });
    QObject::connect(openAiModel, &QComboBox::currentTextChanged, [&, openAiModel](const QString& value) {
        saveSetting("openai_model", value);
    });
    QObject::connect(claudeKey, &QLineEdit::editingFinished, [&, claudeKey]() {
        saveSetting("claude_key", claudeKey->text());
    });
    QObject::connect(claudeModel, &QComboBox::currentTextChanged, [&, claudeModel](const QString& value) {
        saveSetting("claude_model", value);
    });

    auto* settingsNote = new QLabel("Settings are stored locally (SQLite). LLM calls are not executed here; see Plan tab for prompt preview.");
    settingsNote->setWordWrap(true);

    settingsLayout->addWidget(openAiBox);
    settingsLayout->addWidget(claudeBox);
    settingsLayout->addWidget(settingsNote);
    settingsLayout->addStretch(1);

    tabs->addTab(settingsPage, "Settings");

    QObject::connect(loadButton, &QPushButton::clicked, [&]() {
        const QString fileName = QFileDialog::getOpenFileName(
            &window,
            "Open FIT file",
            QString::fromStdString(std::filesystem::current_path().string()),
            "FIT files (*.fit);;All files (*)"
        );
        if (fileName.isEmpty()) {
            return;
        }

        try {
            const auto utf8 = fileName.toUtf8();
            const std::string filePath(utf8.constData(), static_cast<std::size_t>(utf8.size()));

            FitProcessor processor;
            const auto result = processor.process(filePath);
            pathLabel->setText("Loaded: " + fileName);
            summaryText->setPlainText(formatSummary(result.recordSummary));
        } catch (const std::exception& ex) {
            pathLabel->setText("Error: " + QString::fromUtf8(ex.what()));
            summaryText->setPlainText("Failed to process FIT file.");
        }
    });

    QObject::connect(&app, &QApplication::aboutToQuit, [&, savePlanToDb]() {
        savePlanToDb();
    });

    QObject::connect(reviewButton, &QPushButton::clicked, [&, table, reviewOutput, openAiModel, claudeModel]() {
        if (table->rowCount() == 0) {
            reviewOutput->setPlainText("No plan rows to review.");
            return;
        }

        QJsonArray rows;
        for (int row = 0; row < table->rowCount(); ++row) {
            QJsonObject obj;
            obj["week"] = table->item(row, 0) ? table->item(row, 0)->text() : "";
            obj["day"] = table->item(row, 1) ? table->item(row, 1)->text() : "";
            obj["workout_type"] = table->item(row, 2) ? table->item(row, 2)->text() : "";
            obj["description"] = table->item(row, 3) ? table->item(row, 3)->text() : "";
            obj["pace_effort"] = table->item(row, 4) ? table->item(row, 4)->text() : "";
            obj["result_distance"] = table->item(row, 5) ? table->item(row, 5)->text() : "";
            obj["result_pace"] = table->item(row, 6) ? table->item(row, 6)->text() : "";
            obj["result_duration"] = table->item(row, 7) ? table->item(row, 7)->text() : "";
            obj["fit_path"] = table->item(row, 8) ? table->item(row, 8)->text() : "";
            rows.append(obj);
        }

        const auto planJson = QJsonDocument(rows).toJson(QJsonDocument::Compact);

        QString prompt;
        prompt += "You are a running coach. Review the plan and actuals, suggest adjustments, and keep weekly mileage changes moderate.\n";
        prompt += "Plan data (JSON rows):\n";
        prompt += planJson;
        prompt += "\nPreferred OpenAI model: " + openAiModel->currentText();
        prompt += "\nPreferred Claude model: " + claudeModel->currentText();
        prompt += "\nNetwork calls are disabled in this build. Copy this prompt to your LLM client to get recommendations.";

        reviewOutput->setPlainText(prompt);
    });

    window.resize(640, 720);
    window.show();
    return app.exec();
}

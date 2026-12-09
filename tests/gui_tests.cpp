#include "window.h"

#include <gtest/gtest.h>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <stdexcept>

namespace autoservice {
namespace {

void saveDialog(QDialog& dialog) {
    QDialogButtonBox* buttons = dialog.findChild<QDialogButtonBox*>("formButtons");
    ASSERT_NE(buttons, nullptr);
    buttons->button(QDialogButtonBox::Save)->click();
}

template<typename Fill>
void openDialog(QWidget& window, const char* buttonName, const Fill& fill) {
    QPushButton* button = window.findChild<QPushButton*>(QString::fromLatin1(buttonName));
    ASSERT_NE(button, nullptr);
    ASSERT_TRUE(button->isEnabled());
    bool opened = false;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &window, [&] {
        QDialog* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (dialog != nullptr) {
            opened = true;
            fill(*dialog);
            if (dialog->isVisible()) {
                dialog->reject();
            }
        }
    });
    timer.start(0);
    button->click();
    EXPECT_TRUE(opened) << buttonName;
}

void fillOwner(QDialog& dialog) {
    dialog.findChild<QLineEdit*>("ownerName")->setText(QStringLiteral("Анна Петрова"));
    dialog.findChild<QLineEdit*>("ownerPhone")->setText("+7 900 000 00 01");
    saveDialog(dialog);
}

bool executeTestSql(const QString& path, const QString& sql) {
    const QString connection = "test-sql";
    bool executed = false;
    {
        QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", connection);
        database.setDatabaseName(path);
        if (database.open()) {
            QSqlQuery query(database);
            executed = query.exec(sql);
        }
    }
    QSqlDatabase::removeDatabase(connection);
    return executed;
}

TEST(AutoServiceGui, CompletesServiceAndReloadsSavedData) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("данные ТО.sqlite3"));
    {
        MainWindow window(path);
        window.show();
        QApplication::processEvents();
        EXPECT_FALSE(window.findChild<QPushButton*>("addVehicle")->isEnabled());
        openDialog(window, "addOwner", fillOwner);
        openDialog(window, "addVehicle", [](QDialog& dialog) {
            dialog.findChild<QLineEdit*>("make")->setText("Lada");
            dialog.findChild<QLineEdit*>("model")->setText("Vesta");
            dialog.findChild<QLineEdit*>("plate")->setText(QStringLiteral("а123вс154"));
            dialog.findChild<QSpinBox*>("mileage")->setValue(59800);
            saveDialog(dialog);
        });
        openDialog(window, "planService", [](QDialog& dialog) {
            dialog.findChild<QLineEdit*>("serviceTitle")->setText(QStringLiteral("ТО 60 000"));
            dialog.findChild<QCheckBox*>("useDate")->setChecked(false);
            dialog.findChild<QCheckBox*>("useMileage")->setChecked(true);
            dialog.findChild<QSpinBox*>("dueMileage")->setValue(60000);
            saveDialog(dialog);
        });

        QTableWidget* plans = window.findChild<QTableWidget*>("plans");
        ASSERT_EQ(plans->rowCount(), 1);
        EXPECT_EQ(plans->item(0, 3)->text(), QStringLiteral("Запланировано"));
        openDialog(window, "editVehicle", [](QDialog& dialog) {
            dialog.findChild<QSpinBox*>("mileage")->setValue(60000);
            saveDialog(dialog);
        });
        EXPECT_EQ(plans->item(0, 3)->text(), QStringLiteral("Пора выполнить"));

        openDialog(window, "completeService", [](QDialog& dialog) {
            dialog.findChild<QDateEdit*>("completedDate")->setDate(QDate(2026, 12, 12));
            openDialog(dialog, "addWork", [](QDialog& item) {
                item.findChild<QLineEdit*>("itemName")->setText(QStringLiteral("Замена масла"));
                item.findChild<QDoubleSpinBox*>("itemPrice")->setValue(1500.0);
                saveDialog(item);
            });
            openDialog(dialog, "addSupply", [](QDialog& item) {
                item.findChild<QLineEdit*>("itemName")->setText(QStringLiteral("Масло 1 л"));
                item.findChild<QDoubleSpinBox*>("itemPrice")->setValue(640.50);
                item.findChild<QSpinBox*>("itemQuantity")->setValue(4);
                saveDialog(item);
            });
            saveDialog(dialog);
        });
        EXPECT_EQ(plans->rowCount(), 0);
        EXPECT_EQ(window.findChild<QTableWidget*>("history")->rowCount(), 1);
        EXPECT_EQ(window.findChild<QTableWidget*>("items")->rowCount(), 2);
        EXPECT_TRUE(window.findChild<QLabel*>("total")->text().endsWith(QStringLiteral(",00 ₽")));
        EXPECT_TRUE(QFileInfo::exists(path));
    }

    MainWindow reopened(path);
    reopened.show();
    QListWidget* vehicles = reopened.findChild<QListWidget*>("vehicles");
    ASSERT_EQ(vehicles->count(), 1);
    EXPECT_TRUE(vehicles->item(0)->text().contains(QStringLiteral("А123ВС154")));
    QTableWidget* history = reopened.findChild<QTableWidget*>("history");
    ASSERT_EQ(history->rowCount(), 1);
    EXPECT_EQ(history->item(0, 1)->text(), QStringLiteral("12.12.2026"));
    EXPECT_EQ(history->item(0, 2)->text(), QStringLiteral("60000 км"));
    QString cost = history->item(0, 3)->text();
    cost.remove(QChar(0x00a0)).remove(QChar(0x202f)).remove(' ');
    EXPECT_EQ(cost, QStringLiteral("4062,00₽"));
}

TEST(AutoServiceGui, FailedSaveLeavesTheWindowUnchangedAndCanBeRetried) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString path = directory.filePath("data.sqlite3");
    MainWindow window(path);
    window.show();
    openDialog(window, "addOwner", fillOwner);
    QComboBox* owners = window.findChild<QComboBox*>("owners");
    ASSERT_NE(owners, nullptr);
    ASSERT_EQ(owners->count(), 1);
    ASSERT_TRUE(executeTestSql(path, "CREATE TRIGGER reject_owner BEFORE INSERT ON owners "
                                     "WHEN NEW.id = 2 BEGIN SELECT RAISE(ABORT, 'test rejection'); END"));
    bool errorShown = false;
    openDialog(window, "addOwner", [&](QDialog& dialog) {
        QTimer::singleShot(0, &dialog, [&] {
            QMessageBox* error = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (error != nullptr) {
                errorShown = true;
                error->accept();
            }
        });
        fillOwner(dialog);
    });
    EXPECT_TRUE(errorShown);
    EXPECT_EQ(owners->count(), 1);
    EXPECT_EQ(SqliteStore(path).load().owners().size(), 1u);
    ASSERT_TRUE(executeTestSql(path, "DROP TRIGGER reject_owner"));
    openDialog(window, "addOwner", fillOwner);
    EXPECT_EQ(owners->count(), 2);
    EXPECT_EQ(SqliteStore(path).load().owners().size(), 2u);
}

TEST(SqliteStorage, KeepsPlansAndCostsAfterReopening) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString path = directory.filePath("service.sqlite3");
    {
        SqliteStore store(path);
        store.update([](ServiceRegistry& registry) {
            int owner = registry.addOwner("Мария", "");
            int car = registry.addVehicle(owner, "Lada", "Vesta", "А123ВС154", 59800);
            registry.planService(car, "Inspection", "", 60000);
            int plan = registry.planService(car, "Oil change", "2026-12-13", noMileage);
            ServiceItems items;
            WorkItemCreator().append(items, "Labor", 150000, 1);
            ConsumableItemCreator().append(items, "Oil", 64050, 4);
            registry.completeService(plan, "2026-12-14", std::move(items));
        });
    }
    ServiceRegistry saved = SqliteStore(path).load();
    EXPECT_EQ(saved.owner(1).name(), "Мария");
    EXPECT_EQ(saved.vehicle(1).plate(), "А123ВС154");
    EXPECT_FALSE(saved.service(1).completed());
    EXPECT_EQ(saved.service(1).dueMileage(), 60000);
    EXPECT_EQ(saved.service(2).dueDate(), "2026-12-13");
    EXPECT_EQ(saved.service(2).totalCost(), 406200);
}

TEST(SqliteStorage, RejectsAnUnrelatedDatabaseAndUnsupportedSchemaVersion) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString unrelated = directory.filePath("unrelated.sqlite3");
    ASSERT_TRUE(executeTestSql(unrelated, "CREATE TABLE another_app (id INTEGER PRIMARY KEY)"));
    EXPECT_THROW(SqliteStore{unrelated}, std::runtime_error);

    const QString newer = directory.filePath("newer.sqlite3");
    ASSERT_TRUE(executeTestSql(newer, "PRAGMA user_version = 2"));
    EXPECT_THROW(SqliteStore{newer}, std::runtime_error);
}

} // namespace
} // namespace autoservice

int main(int argc, char* argv[]) {
    QApplication application(argc, argv);
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

#pragma once

#include "sqlite_store.h"

#include <QMainWindow>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QTabWidget;
class QTableWidget;

namespace autoservice {

/// Format an integer amount in kopecks for display in rubles
QString formatMoney(Money amount);

/// Desktop window for managing vehicles and their service history
class MainWindow : public QMainWindow {
public:
    /// Open the database and restore the registry before showing the window
    explicit MainWindow(const QString& dataPath);

private:
    void buildUi();
    void refresh(int vehicleId, int ownerId);
    void refreshServices();
    void refreshSelection();
    int selectedOwner() const;
    int selectedVehicle() const;
    int selectedRecord() const;
    void ownerForm(int ownerId);
    void vehicleForm(int vehicleId);
    void planForm();
    void completionForm(int recordId);
    template<typename Change>
    bool apply(const Change& change, QWidget& parent);

    SqliteStore store_;
    ServiceRegistry registry_;
    QComboBox* owners_ = nullptr;
    QListWidget* vehicles_ = nullptr;
    QLabel* vehicleInfo_ = nullptr;
    QPushButton* editOwner_ = nullptr;
    QPushButton* addVehicle_ = nullptr;
    QPushButton* editVehicle_ = nullptr;
    QPushButton* planService_ = nullptr;
    QPushButton* recordService_ = nullptr;
    QPushButton* completeService_ = nullptr;
    QTabWidget* serviceTabs_ = nullptr;
    QTableWidget* plans_ = nullptr;
    QTableWidget* history_ = nullptr;
    QTableWidget* items_ = nullptr;
    QLabel* total_ = nullptr;
};

} // namespace autoservice

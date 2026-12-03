#include "window.h"

#include <QComboBox>
#include <QDate>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace autoservice {
namespace {

QTableWidget* makeTable(const QStringList& headers, QWidget* parent) {
    QTableWidget* table = new QTableWidget(0, static_cast<int>(headers.size()), parent);
    table->setHorizontalHeaderLabels(headers);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->setAlternatingRowColors(true);
    return table;
}

QString displayDate(const std::string& value) {
    if (value.empty()) {
        return QStringLiteral("—");
    }
    return QDate::fromString(QString::fromStdString(value), Qt::ISODate).toString("dd.MM.yyyy");
}

void setCell(QTableWidget& table, int row, int column, const QString& value, int id = 0) {
    QTableWidgetItem* item = new QTableWidgetItem(value);
    item->setData(Qt::UserRole, id);
    table.setItem(row, column, item);
}

} // namespace

// Use integers so rounding cannot change the last kopeck
QString formatMoney(Money amount) {
    const QLocale locale(QLocale::Russian, QLocale::Russia);
    return QStringLiteral("%1,%2 ₽")
        .arg(locale.toString(amount / 100))
        .arg(amount % 100, 2, 10, QChar('0'));
}

MainWindow::MainWindow(const QString& dataPath)
    : store_(dataPath), registry_(store_.load()) {
    buildUi();
    refresh(0, 0);
    statusBar()->showMessage(QStringLiteral("База данных: %1").arg(dataPath));
}

void MainWindow::buildUi() {
    setWindowTitle(QStringLiteral("Обслуживание автомобилей"));
    resize(1000, 660);
    setMinimumSize(820, 530);

    QWidget* central = new QWidget(this);
    setCentralWidget(central);
    QHBoxLayout* layout = new QHBoxLayout(central);
    layout->setContentsMargins(14, 14, 14, 12);
    layout->setSpacing(14);

    QGroupBox* directory = new QGroupBox(QStringLiteral("Автомобили и владельцы"), central);
    directory->setMinimumWidth(255);
    QVBoxLayout* directoryLayout = new QVBoxLayout(directory);
    vehicles_ = new QListWidget(directory);
    vehicles_->setObjectName("vehicles");
    addVehicle_ = new QPushButton(QStringLiteral("Добавить автомобиль"), directory);
    addVehicle_->setObjectName("addVehicle");
    editVehicle_ = new QPushButton(QStringLiteral("Изменить автомобиль"), directory);
    editVehicle_->setObjectName("editVehicle");
    QLabel* ownerLabel = new QLabel(QStringLiteral("Владелец"), directory);
    owners_ = new QComboBox(directory);
    owners_->setObjectName("owners");
    ownerLabel->setBuddy(owners_);
    QPushButton* addOwner = new QPushButton(QStringLiteral("Добавить"), directory);
    addOwner->setObjectName("addOwner");
    editOwner_ = new QPushButton(QStringLiteral("Изменить"), directory);
    QHBoxLayout* ownerActions = new QHBoxLayout;
    ownerActions->addWidget(addOwner);
    ownerActions->addWidget(editOwner_);
    directoryLayout->addWidget(vehicles_, 1);
    directoryLayout->addWidget(addVehicle_);
    directoryLayout->addWidget(editVehicle_);
    directoryLayout->addSpacing(8);
    directoryLayout->addWidget(ownerLabel);
    directoryLayout->addWidget(owners_);
    directoryLayout->addLayout(ownerActions);
    layout->addWidget(directory);

    QVBoxLayout* detail = new QVBoxLayout;
    vehicleInfo_ = new QLabel(central);
    vehicleInfo_->setTextFormat(Qt::PlainText);
    vehicleInfo_->setWordWrap(true);
    detail->addWidget(vehicleInfo_);
    QHBoxLayout* actions = new QHBoxLayout;
    planService_ = new QPushButton(QStringLiteral("Запланировать ТО"), central);
    planService_->setObjectName("planService");
    recordService_ = new QPushButton(QStringLiteral("Записать выполненное"), central);
    completeService_ = new QPushButton(QStringLiteral("Завершить выбранное"), central);
    completeService_->setObjectName("completeService");
    actions->addWidget(planService_);
    actions->addWidget(recordService_);
    actions->addWidget(completeService_);
    actions->addStretch();
    detail->addLayout(actions);

    serviceTabs_ = new QTabWidget(central);
    plans_ = makeTable({QStringLiteral("Обслуживание"), QStringLiteral("Дата"),
                        QStringLiteral("Пробег, км"), QStringLiteral("Статус")}, serviceTabs_);
    plans_->setObjectName("plans");
    history_ = makeTable({QStringLiteral("Обслуживание"), QStringLiteral("Выполнено"),
                          QStringLiteral("Плановый срок"), QStringLiteral("Стоимость")}, serviceTabs_);
    history_->setObjectName("history");
    serviceTabs_->addTab(plans_, QStringLiteral("Плановые ТО"));
    serviceTabs_->addTab(history_, QStringLiteral("История"));
    detail->addWidget(serviceTabs_, 3);

    QGroupBox* itemGroup = new QGroupBox(QStringLiteral("Работы и расходники"), central);
    QVBoxLayout* itemLayout = new QVBoxLayout(itemGroup);
    items_ = makeTable({QStringLiteral("Наименование"), QStringLiteral("Вид"),
                        QStringLiteral("Кол-во"), QStringLiteral("Цена"),
                        QStringLiteral("Сумма")}, itemGroup);
    items_->setObjectName("items");
    total_ = new QLabel(itemGroup);
    total_->setObjectName("total");
    itemLayout->addWidget(items_);
    itemLayout->addWidget(total_);
    detail->addWidget(itemGroup, 2);
    layout->addLayout(detail, 1);

    connect(addOwner, &QPushButton::clicked, this, [this] { ownerForm(0); });
    connect(editOwner_, &QPushButton::clicked, this, [this] { ownerForm(selectedOwner()); });
    connect(addVehicle_, &QPushButton::clicked, this, [this] { vehicleForm(0); });
    connect(editVehicle_, &QPushButton::clicked, this, [this] { vehicleForm(selectedVehicle()); });
    connect(planService_, &QPushButton::clicked, this, &MainWindow::planForm);
    connect(recordService_, &QPushButton::clicked, this, [this] { completionForm(0); });
    connect(completeService_, &QPushButton::clicked, this, [this] { completionForm(selectedRecord()); });
    connect(vehicles_, &QListWidget::currentRowChanged, this, &MainWindow::refreshServices);
    connect(serviceTabs_, &QTabWidget::currentChanged, this, &MainWindow::refreshSelection);
    connect(plans_, &QTableWidget::itemSelectionChanged, this, &MainWindow::refreshSelection);
    connect(history_, &QTableWidget::itemSelectionChanged, this, &MainWindow::refreshSelection);
}

int MainWindow::selectedOwner() const { return owners_->currentData().toInt(); }

int MainWindow::selectedVehicle() const {
    const QListWidgetItem* item = vehicles_->currentItem();
    return item ? item->data(Qt::UserRole).toInt() : 0;
}

int MainWindow::selectedRecord() const {
    const QTableWidget* table = static_cast<QTableWidget*>(serviceTabs_->currentWidget());
    const QTableWidgetItem* item = table->item(table->currentRow(), 0);
    return item ? item->data(Qt::UserRole).toInt() : 0;
}

void MainWindow::refresh(int vehicleId, int ownerId) {
    const QSignalBlocker blockVehicles(vehicles_);
    owners_->clear();
    for (const Owner& owner : registry_.owners()) {
        owners_->addItem(QString::fromStdString(owner.name()), owner.id());
    }
    const int ownerIndex = owners_->findData(ownerId);
    owners_->setCurrentIndex(ownerIndex >= 0 ? ownerIndex : 0);
    editOwner_->setEnabled(owners_->count() > 0);
    addVehicle_->setEnabled(owners_->count() > 0);

    vehicles_->clear();
    int selectedRow = 0;
    for (const Vehicle& car : registry_.vehicles()) {
        QListWidgetItem* item = new QListWidgetItem(
            QStringLiteral("%1 %2 · %3").arg(QString::fromStdString(car.make()),
                                            QString::fromStdString(car.model()),
                                            QString::fromStdString(car.plate())), vehicles_);
        item->setData(Qt::UserRole, car.id());
        if (car.id() == vehicleId) {
            selectedRow = vehicles_->count() - 1;
        }
    }
    vehicles_->setCurrentRow(selectedRow);
    refreshServices();
}

void MainWindow::refreshServices() {
    const QSignalBlocker blockPlans(plans_);
    const QSignalBlocker blockHistory(history_);
    plans_->setRowCount(0);
    history_->setRowCount(0);
    const int vehicleId = selectedVehicle();
    editVehicle_->setEnabled(vehicleId != 0);
    planService_->setEnabled(vehicleId != 0);
    recordService_->setEnabled(vehicleId != 0);
    if (vehicleId == 0) {
        vehicleInfo_->setText(QStringLiteral("Добавьте владельца и автомобиль, чтобы вести учёт ТО."));
        refreshSelection();
        return;
    }
    const Vehicle& car = registry_.vehicle(vehicleId);
    const Owner& owner = registry_.owner(car.ownerId());
    QString contact = QString::fromStdString(owner.name());
    if (!owner.phone().empty()) {
        contact += QStringLiteral(" · ") + QString::fromStdString(owner.phone());
    }
    vehicleInfo_->setText(QStringLiteral("%1 %2 · %3 · %4 км\nВладелец: %5")
                              .arg(QString::fromStdString(car.make()), QString::fromStdString(car.model()),
                                   QString::fromStdString(car.plate()), QString::number(car.mileage()),
                                   contact));
    const std::string today = QDate::currentDate().toString(Qt::ISODate).toStdString();
    for (const ServiceRecord& service : registry_.records()) {
        if (service.vehicleId() != vehicleId) {
            continue;
        }
        const QString title = QString::fromStdString(service.title());
        const QString dueDate = displayDate(service.dueDate());
        if (service.completed()) {
            history_->insertRow(0);
            QString planned = dueDate;
            if (service.dueMileage() != noMileage) {
                const QString mileage = QStringLiteral("%1 км").arg(service.dueMileage());
                planned = service.dueDate().empty() ? mileage : dueDate + QStringLiteral(" / ") + mileage;
            }
            setCell(*history_, 0, 0, title, service.id());
            setCell(*history_, 0, 1, displayDate(service.completedDate()));
            setCell(*history_, 0, 2, planned);
            setCell(*history_, 0, 3, formatMoney(service.totalCost()));
        } else {
            const int row = plans_->rowCount();
            plans_->insertRow(row);
            setCell(*plans_, row, 0, title, service.id());
            setCell(*plans_, row, 1, dueDate);
            setCell(*plans_, row, 2, service.dueMileage() == noMileage
                                       ? QStringLiteral("—") : QString::number(service.dueMileage()));
            setCell(*plans_, row, 3, service.isDue(today, car.mileage())
                                       ? QStringLiteral("Пора выполнить") : QStringLiteral("Запланировано"));
        }
    }
    if (plans_->rowCount() > 0) {
        plans_->selectRow(0);
    }
    if (history_->rowCount() > 0) {
        history_->selectRow(0);
    }
    refreshSelection();
}

void MainWindow::refreshSelection() {
    const int id = selectedRecord();
    const bool planned = serviceTabs_->currentWidget() == plans_;
    completeService_->setEnabled(planned && id != 0);
    items_->setRowCount(0);
    if (id == 0 || planned) {
        total_->setText(planned ? QStringLiteral("Позиции добавляются при завершении ТО.")
                                : QStringLiteral("Выберите запись в истории."));
        return;
    }
    const ServiceRecord& service = registry_.service(id);
    for (const std::unique_ptr<ServiceItem>& item : service.items()) {
        const int row = items_->rowCount();
        items_->insertRow(row);
        setCell(*items_, row, 0, QString::fromStdString(item->name()));
        setCell(*items_, row, 1, item->kind() == ItemKind::work
                                    ? QStringLiteral("Работа") : QStringLiteral("Расходник"));
        setCell(*items_, row, 2, QString::number(item->quantity()));
        setCell(*items_, row, 3, formatMoney(item->unitPrice()));
        setCell(*items_, row, 4, formatMoney(item->cost()));
    }
    total_->setText(QStringLiteral("Итого: %1").arg(formatMoney(service.totalCost())));
}

} // namespace autoservice

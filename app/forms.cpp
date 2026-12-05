#include "window.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>

#include <cmath>
#include <exception>
#include <limits>
#include <utility>

namespace autoservice {

namespace {

QDialogButtonBox* addButtons(QDialog& dialog, QFormLayout& form) {
    QDialogButtonBox* buttons =
        new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->setObjectName("formButtons");
    buttons->button(QDialogButtonBox::Save)->setText(QStringLiteral("Сохранить"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Отмена"));
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form.addRow(buttons);
    return buttons;
}

QLineEdit* addText(QFormLayout& form, const QString& label, const char* name,
                   const std::string& value = {}) {
    QLineEdit* field = new QLineEdit(QString::fromStdString(value));
    field->setObjectName(QString::fromLatin1(name));
    form.addRow(label, field);
    return field;
}

QDateEdit* dateEditor() {
    QDateEdit* field = new QDateEdit(QDate::currentDate());
    field->setDisplayFormat("dd.MM.yyyy");
    field->setCalendarPopup(true);
    return field;
}

void selectRecord(QTableWidget& table, int id) {
    for (int row = 0; row < table.rowCount(); ++row) {
        if (table.item(row, 0)->data(Qt::UserRole).toInt() == id) {
            table.selectRow(row);
            return;
        }
    }
}

struct ItemInput {
    ItemKind kind;
    std::string name;
    Money price;
    int quantity;
};

void addItem(QDialog& dialog, QListWidget& list, std::vector<ItemInput>& draft, ItemKind kind) {
    QDialog itemDialog(&dialog);
    const bool work = kind == ItemKind::work;
    const QString label = work ? QStringLiteral("Работа") : QStringLiteral("Расходник");
    itemDialog.setWindowTitle(label);
    itemDialog.setMinimumWidth(350);
    QFormLayout fields(&itemDialog);
    QLineEdit* name = addText(fields, QStringLiteral("Наименование"), "itemName");
    QDoubleSpinBox* price = new QDoubleSpinBox;
    price->setObjectName("itemPrice");
    price->setLocale(QLocale(QLocale::Russian, QLocale::Russia));
    price->setRange(0, maxUnitPrice / 100.0);
    price->setDecimals(2);
    fields.addRow(work ? QStringLiteral("Стоимость, ₽") : QStringLiteral("Цена за единицу, ₽"), price);
    QSpinBox* quantity = new QSpinBox(&itemDialog);
    quantity->setObjectName("itemQuantity");
    quantity->setRange(1, maxQuantity);
    if (work) {
        quantity->hide();
    } else {
        fields.addRow(QStringLiteral("Количество"), quantity);
    }
    QDialogButtonBox* buttons = addButtons(itemDialog, fields);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &itemDialog, [&] {
        if (name->text().trimmed().isEmpty()) {
            QMessageBox::warning(&itemDialog, QStringLiteral("Проверьте данные"),
                                 QStringLiteral("Укажите наименование позиции."));
            return;
        }
        const Money kopecks = std::llround(price->value() * 100);
        draft.push_back({kind, name->text().trimmed().toStdString(), kopecks, quantity->value()});
        list.addItem(QStringLiteral("%1 · %2 · %3 × %4")
                          .arg(label, name->text().trimmed(), QString::number(quantity->value()),
                               formatMoney(kopecks)));
        list.setCurrentRow(list.count() - 1);
        itemDialog.accept();
    });
    itemDialog.exec();
}

} // namespace

template<typename Change>
bool MainWindow::apply(const Change& change, QWidget& parent) {
    try {
        // Refresh the in-memory registry only after the SQLite transaction commits
        registry_ = store_.update(change);
        statusBar()->showMessage(QStringLiteral("Изменения сохранены"), 3500);
        return true;
    } catch (const std::exception& error) {
        QMessageBox::warning(&parent, QStringLiteral("Не удалось внести изменения"),
                             QString::fromUtf8(error.what()));
        return false;
    }
}

void MainWindow::ownerForm(int ownerId) {
    QDialog dialog(this);
    dialog.setWindowTitle(ownerId == 0 ? QStringLiteral("Новый владелец") : QStringLiteral("Владелец"));
    dialog.setMinimumWidth(390);
    QFormLayout form(&dialog);
    const Owner* owner = ownerId == 0 ? nullptr : &registry_.owner(ownerId);
    QLineEdit* name = addText(form, QStringLiteral("Имя"), "ownerName", owner ? owner->name() : "");
    QLineEdit* phone = addText(form, QStringLiteral("Телефон"), "ownerPhone", owner ? owner->phone() : "");
    QDialogButtonBox* buttons = addButtons(dialog, form);
    const int vehicleId = selectedVehicle();
    int savedId = ownerId;
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (name->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dialog, QStringLiteral("Проверьте данные"),
                                 QStringLiteral("Укажите имя владельца."));
            return;
        }
        const bool saved = apply([&](ServiceRegistry& registry) {
            if (ownerId == 0) {
                savedId = registry.addOwner(name->text().toStdString(), phone->text().toStdString());
            } else {
                registry.updateOwner(ownerId, name->text().toStdString(), phone->text().toStdString());
            }
        }, dialog);
        if (saved) {
            dialog.accept();
        }
    });
    if (dialog.exec() == QDialog::Accepted) {
        refresh(vehicleId, savedId);
    }
}

void MainWindow::vehicleForm(int vehicleId) {
    QDialog dialog(this);
    dialog.setWindowTitle(vehicleId == 0 ? QStringLiteral("Новый автомобиль")
                                         : QStringLiteral("Автомобиль"));
    dialog.setMinimumWidth(400);
    QFormLayout form(&dialog);
    const Vehicle* car = vehicleId == 0 ? nullptr : &registry_.vehicle(vehicleId);
    QComboBox* owner = new QComboBox;
    for (const Owner& candidate : registry_.owners()) {
        owner->addItem(QString::fromStdString(candidate.name()), candidate.id());
    }
    owner->setCurrentIndex(owner->findData(car ? car->ownerId() : selectedOwner()));
    form.addRow(QStringLiteral("Владелец"), owner);
    QLineEdit* make = addText(form, QStringLiteral("Марка"), "make", car ? car->make() : "");
    QLineEdit* model = addText(form, QStringLiteral("Модель"), "model", car ? car->model() : "");
    QLineEdit* plate = addText(form, QStringLiteral("Госномер"), "plate", car ? car->plate() : "");
    QSpinBox* mileage = new QSpinBox;
    mileage->setObjectName("mileage");
    mileage->setRange(0, std::numeric_limits<int>::max());
    mileage->setValue(car ? car->mileage() : 0);
    form.addRow(QStringLiteral("Пробег, км"), mileage);
    QDialogButtonBox* buttons = addButtons(dialog, form);
    int savedId = vehicleId;
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const QString makeText = make->text().trimmed();
        const QString modelText = model->text().trimmed();
        const QString plateText = plate->text().trimmed().toUpper();
        if (makeText.isEmpty() || modelText.isEmpty() || plateText.isEmpty()) {
            QMessageBox::warning(&dialog, QStringLiteral("Проверьте данные"),
                                 QStringLiteral("Укажите марку, модель и госномер."));
            return;
        }
        const int ownerId = owner->currentData().toInt();
        const bool saved = apply([&](ServiceRegistry& registry) {
            if (vehicleId == 0) {
                savedId = registry.addVehicle(ownerId, makeText.toStdString(), modelText.toStdString(),
                                              plateText.toStdString(), mileage->value());
            } else {
                registry.updateVehicle(vehicleId, ownerId, makeText.toStdString(), modelText.toStdString(),
                                       plateText.toStdString(), mileage->value());
            }
        }, dialog);
        if (saved) {
            dialog.accept();
        }
    });
    if (dialog.exec() == QDialog::Accepted) {
        refresh(savedId, owner->currentData().toInt());
    }
}

void MainWindow::planForm() {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Запланировать ТО"));
    dialog.setMinimumWidth(400);
    QFormLayout form(&dialog);
    QLineEdit* title = addText(form, QStringLiteral("Обслуживание"), "serviceTitle");
    QCheckBox* useDate = new QCheckBox(QStringLiteral("По дате"));
    useDate->setObjectName("useDate");
    QDateEdit* date = dateEditor();
    useDate->setChecked(true);
    form.addRow(useDate, date);
    QCheckBox* useMileage = new QCheckBox(QStringLiteral("По пробегу"));
    useMileage->setObjectName("useMileage");
    QSpinBox* mileage = new QSpinBox;
    mileage->setObjectName("dueMileage");
    mileage->setRange(0, std::numeric_limits<int>::max());
    mileage->setSuffix(QStringLiteral(" км"));
    mileage->setValue(registry_.vehicle(selectedVehicle()).mileage());
    mileage->setEnabled(false);
    form.addRow(useMileage, mileage);
    connect(useDate, &QCheckBox::toggled, date, &QDateEdit::setEnabled);
    connect(useMileage, &QCheckBox::toggled, mileage, &QSpinBox::setEnabled);
    QDialogButtonBox* buttons = addButtons(dialog, form);
    const int vehicleId = selectedVehicle();
    int recordId = 0;
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (title->text().trimmed().isEmpty() || (!useDate->isChecked() && !useMileage->isChecked())) {
            QMessageBox::warning(&dialog, QStringLiteral("Проверьте данные"),
                                 QStringLiteral("Укажите название и хотя бы один срок."));
            return;
        }
        const std::string dueDate = useDate->isChecked()
            ? date->date().toString(Qt::ISODate).toStdString() : std::string{};
        const int dueMileage = useMileage->isChecked() ? mileage->value() : noMileage;
        if (apply([&](ServiceRegistry& registry) {
                recordId = registry.planService(vehicleId, title->text().toStdString(), dueDate, dueMileage);
            }, dialog)) {
            dialog.accept();
        }
    });
    if (dialog.exec() == QDialog::Accepted) {
        refreshServices();
        serviceTabs_->setCurrentWidget(plans_);
        selectRecord(*plans_, recordId);
    }
}

void MainWindow::completionForm(int recordId) {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Выполненное обслуживание"));
    dialog.setMinimumSize(520, 390);
    QFormLayout form(&dialog);
    QLineEdit* title = addText(form, QStringLiteral("Обслуживание"), "serviceTitle",
                          recordId == 0 ? "" : registry_.service(recordId).title());
    title->setReadOnly(recordId != 0);
    QDateEdit* date = dateEditor();
    date->setObjectName("completedDate");
    form.addRow(QStringLiteral("Дата выполнения"), date);
    QListWidget* list = new QListWidget;
    form.addRow(list);

    QHBoxLayout* actions = new QHBoxLayout;
    QPushButton* addWork = new QPushButton(QStringLiteral("Добавить работу"));
    addWork->setObjectName("addWork");
    QPushButton* addSupply = new QPushButton(QStringLiteral("Добавить расходник"));
    addSupply->setObjectName("addSupply");
    QPushButton* remove = new QPushButton(QStringLiteral("Убрать позицию"));
    remove->setEnabled(false);
    actions->addWidget(addWork);
    actions->addWidget(addSupply);
    actions->addWidget(remove);
    form.addRow(actions);
    std::vector<ItemInput> draft;
    connect(addWork, &QPushButton::clicked, &dialog, [&] {
        addItem(dialog, *list, draft, ItemKind::work);
    });
    connect(addSupply, &QPushButton::clicked, &dialog, [&] {
        addItem(dialog, *list, draft, ItemKind::consumable);
    });
    connect(list, &QListWidget::currentRowChanged, &dialog, [remove](int row) { remove->setEnabled(row >= 0); });
    connect(remove, &QPushButton::clicked, &dialog, [&] {
        const int row = list->currentRow();
        draft.erase(draft.begin() + row);
        delete list->takeItem(row);
    });

    QDialogButtonBox* buttons = addButtons(dialog, form);
    const int vehicleId = selectedVehicle();
    int savedId = recordId;
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (title->text().trimmed().isEmpty() || draft.empty()) {
            QMessageBox::warning(&dialog, QStringLiteral("Проверьте данные"),
                                 QStringLiteral("Укажите название и добавьте хотя бы одну позицию."));
            return;
        }
        const bool saved = apply([&](ServiceRegistry& registry) {
            ServiceItems items;
            const WorkItemCreator work;
            const ConsumableItemCreator consumable;
            for (const ItemInput& input : draft) {
                if (input.kind == ItemKind::work) {
                    work.append(items, input.name, input.price, input.quantity);
                } else {
                    consumable.append(items, input.name, input.price, input.quantity);
                }
            }
            const std::string actualDate = date->date().toString(Qt::ISODate).toStdString();
            if (recordId == 0) {
                savedId = registry.recordService(vehicleId, title->text().toStdString(),
                                                actualDate, std::move(items));
            } else {
                registry.completeService(recordId, actualDate, std::move(items));
            }
        }, dialog);
        if (saved) {
            dialog.accept();
        }
    });
    if (dialog.exec() == QDialog::Accepted) {
        refreshServices();
        serviceTabs_->setCurrentWidget(history_);
        selectRecord(*history_, savedId);
    }
}

} // namespace autoservice

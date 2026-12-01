#include "sqlite_store.h"


#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

#include <stdexcept>
#include <utility>

namespace autoservice {
namespace {

template<typename SqlObject>
void checkSql(bool success, const SqlObject& object) {
    if (!success) {
        throw std::runtime_error(object.lastError().text().toStdString());
    }
}

QSqlQuery query(QSqlDatabase& database, const QString& sql) {
    QSqlQuery result(database);
    checkSql(result.exec(sql), result);
    return result;
}

QSqlQuery prepare(QSqlDatabase& database, const QString& sql) {
    QSqlQuery result(database);
    checkSql(result.prepare(sql), result);
    return result;
}

void execute(QSqlQuery& statement, const QVariantList& values) {
    int index = 0;
    for (const QVariant& value : values) {
        statement.bindValue(index++, value);
    }
    checkSql(statement.exec(), statement);
}

bool nextRow(QSqlQuery& result) {
    const bool found = result.next();
    checkSql(!result.lastError().isValid(), result);
    return found;
}

void checkStoredId(int assigned, int stored) {
    if (assigned != stored) {
        throw std::runtime_error("Invalid record sequence in the service database");
    }
}

ServiceItems loadItems(QSqlQuery& rows, int serviceId) {
    execute(rows, {serviceId});
    ServiceItems items;
    const WorkItemCreator work;
    const ConsumableItemCreator consumable;
    while (nextRow(rows)) {
        const QString kind = rows.value(0).toString();
        const std::string name = rows.value(1).toString().toStdString();
        const Money price = rows.value(2).toLongLong();
        const int quantity = rows.value(3).toInt();
        if (kind == "W") {
            work.append(items, name, price, quantity);
        } else if (kind == "C") {
            consumable.append(items, name, price, quantity);
        } else {
            throw std::runtime_error("Unknown item type in the service database");
        }
    }
    return items;
}

} // namespace

SqliteStore::Transaction::Transaction(QSqlDatabase& database) : database_(database) {
    checkSql(database_.transaction(), database_);
}

SqliteStore::Transaction::~Transaction() {
    if (!committed_) {
        database_.rollback();
    }
}

void SqliteStore::Transaction::commit() {
    checkSql(database_.commit(), database_);
    committed_ = true;
}

SqliteStore::SqliteStore(const QString& path)
    : connectionName_(QUuid::createUuid().toString()),
      database_(QSqlDatabase::addDatabase("QSQLITE", connectionName_)) {
    try {
        if (!database_.isValid()) {
            throw std::runtime_error("The Qt SQLite driver (QSQLITE) is unavailable");
        }
        database_.setDatabaseName(path);
        checkSql(database_.open(), database_);
        query(database_, "PRAGMA foreign_keys = ON");
        initialize();
    } catch (...) {
        close();
        throw;
    }
}

SqliteStore::~SqliteStore() {
    close();
}

void SqliteStore::close() {
    database_.close();
    database_ = QSqlDatabase();
    QSqlDatabase::removeDatabase(connectionName_);
}

void SqliteStore::initialize() {
    Transaction transaction(database_);
    QSqlQuery version = query(database_, "PRAGMA user_version");
    nextRow(version);
    const int schemaVersion = version.value(0).toInt();
    version.finish();
    if (schemaVersion == 1) {
        transaction.commit();
        return;
    }
    if (schemaVersion != 0) {
        throw std::runtime_error("Unsupported service database version");
    }

    QSqlQuery tables = query(database_, "SELECT name FROM sqlite_schema WHERE name NOT LIKE 'sqlite_%'");
    if (nextRow(tables)) {
        throw std::runtime_error("This SQLite file is not an AutoService database");
    }
    query(database_, "CREATE TABLE owners ("
                     "id INTEGER PRIMARY KEY, name TEXT NOT NULL, phone TEXT)");
    query(database_, "CREATE TABLE vehicles ("
                     "id INTEGER PRIMARY KEY, owner_id INTEGER NOT NULL REFERENCES owners(id), "
                     "make TEXT NOT NULL, model TEXT NOT NULL, plate TEXT NOT NULL UNIQUE, "
                     "mileage INTEGER NOT NULL CHECK(mileage >= 0))");
    query(database_, "CREATE TABLE service_records ("
                     "id INTEGER PRIMARY KEY, vehicle_id INTEGER NOT NULL REFERENCES vehicles(id), "
                     "title TEXT NOT NULL, due_date TEXT, "
                     "due_mileage INTEGER NOT NULL CHECK(due_mileage >= -1), completed_date TEXT)");
    query(database_, "CREATE TABLE service_items ("
                     "service_id INTEGER NOT NULL REFERENCES service_records(id), "
                     "position INTEGER NOT NULL CHECK(position >= 0), "
                     "kind TEXT NOT NULL CHECK(kind IN ('W', 'C')), name TEXT NOT NULL, "
                     "unit_price INTEGER NOT NULL CHECK(unit_price >= 0), "
                     "quantity INTEGER NOT NULL CHECK(quantity > 0 AND (kind = 'C' OR quantity = 1)), "
                     "PRIMARY KEY(service_id, position))");

    query(database_, "PRAGMA user_version = 1");
    transaction.commit();
}

ServiceRegistry SqliteStore::load() {
    Transaction transaction(database_);
    ServiceRegistry registry = readRows();
    transaction.commit();
    return registry;
}

ServiceRegistry SqliteStore::readRows() {
    ServiceRegistry registry;

    QSqlQuery owners = query(database_, "SELECT id, name, phone FROM owners ORDER BY id");
    while (nextRow(owners)) {
        const int id = registry.addOwner(owners.value(1).toString().toStdString(),
                                         owners.value(2).toString().toStdString());
        checkStoredId(id, owners.value(0).toInt());
    }
    QSqlQuery vehicles = query(database_, "SELECT id, owner_id, make, model, plate, mileage "
                                           "FROM vehicles ORDER BY id");
    while (nextRow(vehicles)) {
        const int id = registry.addVehicle(vehicles.value(1).toInt(),
                                           vehicles.value(2).toString().toStdString(),
                                           vehicles.value(3).toString().toStdString(),
                                           vehicles.value(4).toString().toStdString(),
                                           vehicles.value(5).toInt());
        checkStoredId(id, vehicles.value(0).toInt());
    }
    QSqlQuery records = query(database_, "SELECT id, vehicle_id, title, due_date, due_mileage, "
                                          "completed_date FROM service_records ORDER BY id");
    QSqlQuery itemRows = prepare(database_, "SELECT kind, name, unit_price, quantity FROM service_items "
                                            "WHERE service_id = ? ORDER BY position");
    while (nextRow(records)) {
        const int storedId = records.value(0).toInt();
        const int vehicleId = records.value(1).toInt();
        const std::string title = records.value(2).toString().toStdString();
        const std::string dueDate = records.value(3).toString().toStdString();
        const int dueMileage = records.value(4).toInt();
        const std::string completedDate = records.value(5).toString().toStdString();
        ServiceItems items = loadItems(itemRows, storedId);

        if (!completedDate.empty() && dueDate.empty() && dueMileage == noMileage) {
            checkStoredId(registry.recordService(vehicleId, title, completedDate, std::move(items)),
                          storedId);
        } else {
            const int id = registry.planService(vehicleId, title, dueDate, dueMileage);
            checkStoredId(id, storedId);
            if (!completedDate.empty()) {
                registry.completeService(id, completedDate, std::move(items));
            } else if (!items.empty()) {
                throw std::runtime_error("A pending service record cannot contain line items");
            }
        }
    }
    return registry;
}

void SqliteStore::clearRows() {
    query(database_, "DELETE FROM service_items");
    query(database_, "DELETE FROM service_records");
    query(database_, "DELETE FROM vehicles");
    query(database_, "DELETE FROM owners");
}

void SqliteStore::writeRows(const ServiceRegistry& registry) {
    QSqlQuery ownerRow = prepare(database_, "INSERT INTO owners (id, name, phone) VALUES (?, ?, ?)");
    for (const Owner& owner : registry.owners()) {
        execute(ownerRow, {owner.id(), QString::fromStdString(owner.name()),
                           QString::fromStdString(owner.phone())});
    }
    QSqlQuery vehicleRow = prepare(database_, "INSERT INTO vehicles (id, owner_id, make, model, plate, mileage) "
                                             "VALUES (?, ?, ?, ?, ?, ?)");
    for (const Vehicle& vehicle : registry.vehicles()) {
        execute(vehicleRow, {vehicle.id(), vehicle.ownerId(), QString::fromStdString(vehicle.make()),
                             QString::fromStdString(vehicle.model()), QString::fromStdString(vehicle.plate()),
                             vehicle.mileage()});
    }
    QSqlQuery serviceRow = prepare(database_, "INSERT INTO service_records (id, vehicle_id, title, "
                                             "due_date, due_mileage, completed_date) VALUES (?, ?, ?, ?, ?, ?)");
    QSqlQuery itemRow = prepare(database_, "INSERT INTO service_items (service_id, position, kind, name, "
                                          "unit_price, quantity) VALUES (?, ?, ?, ?, ?, ?)");
    for (const ServiceRecord& service : registry.records()) {
        execute(serviceRow, {service.id(), service.vehicleId(), QString::fromStdString(service.title()),
                             QString::fromStdString(service.dueDate()), service.dueMileage(),
                             QString::fromStdString(service.completedDate())});
        int position = 0;
        for (const std::unique_ptr<ServiceItem>& item : service.items()) {
            const QString kind = item->kind() == ItemKind::work ? "W" : "C";
            execute(itemRow, {service.id(), position++, kind, QString::fromStdString(item->name()),
                              item->unitPrice(), item->quantity()});
        }
    }
}

} // namespace autoservice

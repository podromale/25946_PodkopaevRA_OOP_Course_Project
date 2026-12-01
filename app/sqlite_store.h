#pragma once

#include "model.h"

#include <QSqlDatabase>
#include <QString>

namespace autoservice {

/// Stores a service registry in a local SQLite database through Qt SQL
class SqliteStore {
public:
    /// Open the database and create the tables if needed
    /// @param path Path of the SQLite database
    explicit SqliteStore(const QString& path);
    ~SqliteStore();
    SqliteStore(const SqliteStore&) = delete;
    SqliteStore& operator=(const SqliteStore&) = delete;

    /// Read and check all records in one transaction
    ServiceRegistry load();

    /// Apply a change and return the registry after the transaction commits
    /// A rejected change or failed write rolls back the transaction
    template<typename Change>
    ServiceRegistry update(const Change& change);

private:
    class Transaction {
    public:
        explicit Transaction(QSqlDatabase& database);
        ~Transaction();
        Transaction(const Transaction&) = delete;
        Transaction& operator=(const Transaction&) = delete;
        void commit();

    private:
        QSqlDatabase& database_;
        bool committed_ = false;
    };

    void initialize();
    ServiceRegistry readRows();
    void clearRows();
    void writeRows(const ServiceRegistry& registry);
    void close();

    QString connectionName_;
    QSqlDatabase database_;
};

template<typename Change>
ServiceRegistry SqliteStore::update(const Change& change) {
    Transaction transaction(database_);
    ServiceRegistry registry = readRows();
    change(registry);
    clearRows();
    writeRows(registry);
    transaction.commit();
    return registry;
}

} // namespace autoservice

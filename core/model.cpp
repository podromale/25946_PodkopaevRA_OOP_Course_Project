#include "model.h"

#include <limits>
#include <stdexcept>
#include <utility>

namespace autoservice {

const Money maxUnitPrice = 99999999999LL;
const int maxQuantity = 1000000;
const int noMileage = -1;

namespace {

std::string checkedText(const std::string& value, bool required = true) {
    if (value.find_first_of("\r\n") != std::string::npos ||
        value.find('\0') != std::string::npos) {
        throw std::invalid_argument("Text must occupy one line");
    }
    const std::string::size_type first = value.find_first_not_of(" \t");
    if (first == std::string::npos) {
        if (required) {
            throw std::invalid_argument("A required field is empty");
        }
        return {};
    }
    return value.substr(first, value.find_last_not_of(" \t") - first + 1);
}

void checkId(int id) {
    if (id <= 0) {
        throw std::invalid_argument("Identifiers must be positive");
    }
}

void checkDate(const std::string& date) {
    if (date.size() != 10 || date[4] != '-' || date[7] != '-') {
        throw std::invalid_argument("Expected a date in YYYY-MM-DD format");
    }
    for (std::size_t i = 0; i < date.size(); ++i) {
        if (i != 4 && i != 7 && (date[i] < '0' || date[i] > '9')) {
            throw std::invalid_argument("Expected a date in YYYY-MM-DD format");
        }
    }
    const int year = std::stoi(date.substr(0, 4));
    const int month = std::stoi(date.substr(5, 2));
    const int day = std::stoi(date.substr(8, 2));
    if (year < 1 || month < 1 || month > 12 || day < 1) {
        throw std::invalid_argument("Invalid calendar date");
    }
    const int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    if (day > daysInMonth[month - 1] + (month == 2 && leap ? 1 : 0)) {
        throw std::invalid_argument("Invalid calendar date");
    }
}

// IDs start at 1. Records are added in order and never removed
std::size_t indexFor(int id, std::size_t count) {
    if (id <= 0 || static_cast<std::size_t>(id) > count) {
        throw std::out_of_range("Unknown identifier");
    }
    return id - 1;
}

Money sumItems(const ServiceItems& items) {
    Money total = 0;
    for (const std::unique_ptr<ServiceItem>& item : items) {
        if (!item) {
            throw std::invalid_argument("An item is missing");
        }
        const Money cost = item->cost();
        if (cost < 0 || cost > std::numeric_limits<Money>::max() - total) {
            throw std::overflow_error("The total cost is out of range");
        }
        total += cost;
    }
    return total;
}

} // namespace

Owner::Owner(int id, std::string name, std::string phone)
    : id_(id), name_(checkedText(name)), phone_(checkedText(phone, false)) {
    checkId(id);
}

int Owner::id() const { return id_; }
const std::string& Owner::name() const { return name_; }
const std::string& Owner::phone() const { return phone_; }

Vehicle::Vehicle(int id, int ownerId, std::string make, std::string model,
                 std::string plate, int mileage)
    : id_(id), ownerId_(ownerId), make_(checkedText(make)), model_(checkedText(model)),
      plate_(checkedText(plate)), mileage_(mileage) {
    checkId(id);
    checkId(ownerId);
    if (mileage < 0) {
        throw std::invalid_argument("Mileage cannot be negative");
    }
}

int Vehicle::id() const { return id_; }
int Vehicle::ownerId() const { return ownerId_; }
const std::string& Vehicle::make() const { return make_; }
const std::string& Vehicle::model() const { return model_; }
const std::string& Vehicle::plate() const { return plate_; }
int Vehicle::mileage() const { return mileage_; }

ServiceItem::ServiceItem(std::string name, Money unitPrice, int quantity)
    : name_(checkedText(name)), unitPrice_(unitPrice), quantity_(quantity) {
    if (unitPrice < 0 || unitPrice > maxUnitPrice || quantity < 1 || quantity > maxQuantity) {
        throw std::invalid_argument("Price or quantity is out of range");
    }
}

ServiceItem::~ServiceItem() = default;

const std::string& ServiceItem::name() const { return name_; }
Money ServiceItem::unitPrice() const { return unitPrice_; }
int ServiceItem::quantity() const { return quantity_; }

WorkItem::WorkItem(std::string name, Money price)
    : ServiceItem(std::move(name), price, 1) {}

ItemKind WorkItem::kind() const { return ItemKind::work; }
Money WorkItem::cost() const { return unitPrice(); }

ConsumableItem::ConsumableItem(std::string name, Money unitPrice, int quantity)
    : ServiceItem(std::move(name), unitPrice, quantity) {}

ItemKind ConsumableItem::kind() const { return ItemKind::consumable; }
Money ConsumableItem::cost() const { return unitPrice() * quantity(); }

ItemCreator::~ItemCreator() = default;

void ItemCreator::append(ServiceItems& items, const std::string& name, Money price,
                         int quantity) const {
    items.push_back(create(name, price, quantity));
}

std::unique_ptr<ServiceItem> WorkItemCreator::create(const std::string& name, Money price,
                                                    int quantity) const {
    if (quantity != 1) {
        throw std::invalid_argument("A labor item must represent one job");
    }
    return std::make_unique<WorkItem>(name, price);
}

std::unique_ptr<ServiceItem> ConsumableItemCreator::create(const std::string& name, Money price,
                                                          int quantity) const {
    return std::make_unique<ConsumableItem>(name, price, quantity);
}

ServiceRecord::ServiceRecord(int id, int vehicleId, std::string title, std::string dueDate,
                             int dueMileage)
    : id_(id), vehicleId_(vehicleId), title_(checkedText(title)), dueDate_(std::move(dueDate)),
      dueMileage_(dueMileage) {
    checkId(id);
    checkId(vehicleId);
    if (dueMileage < noMileage || (dueMileage == noMileage && dueDate_.empty())) {
        throw std::invalid_argument("Set a planned date or odometer threshold");
    }
    if (!dueDate_.empty()) {
        checkDate(dueDate_);
    }
}

ServiceRecord::ServiceRecord(int id, int vehicleId, std::string title, std::string completedDate,
                             ServiceItems items)
    : id_(id), vehicleId_(vehicleId), title_(checkedText(title)), dueMileage_(noMileage) {
    checkId(id);
    checkId(vehicleId);
    complete(std::move(completedDate), std::move(items));
}

int ServiceRecord::id() const { return id_; }
int ServiceRecord::vehicleId() const { return vehicleId_; }
const std::string& ServiceRecord::title() const { return title_; }
const std::string& ServiceRecord::dueDate() const { return dueDate_; }
int ServiceRecord::dueMileage() const { return dueMileage_; }
const std::string& ServiceRecord::completedDate() const { return completedDate_; }
bool ServiceRecord::completed() const { return !completedDate_.empty(); }
const ServiceItems& ServiceRecord::items() const { return items_; }
Money ServiceRecord::totalCost() const { return sumItems(items_); }

bool ServiceRecord::isDue(const std::string& today, int currentMileage) const {
    return !completed() && ((!dueDate_.empty() && today >= dueDate_) ||
                           (dueMileage_ != noMileage && currentMileage >= dueMileage_));
}

void ServiceRecord::complete(std::string date, ServiceItems items) {
    if (completed()) {
        throw std::logic_error("This service record has already been completed");
    }
    checkDate(date);
    if (items.empty()) {
        throw std::invalid_argument("A completed service must contain at least one item");
    }
    sumItems(items);
    completedDate_ = std::move(date);
    items_ = std::move(items);
}

int ServiceRegistry::addOwner(std::string name, std::string phone) {
    const int id = static_cast<int>(owners_.size()) + 1;
    owners_.emplace_back(id, std::move(name), std::move(phone));
    return id;
}

void ServiceRegistry::updateOwner(int id, std::string name, std::string phone) {
    owners_[indexFor(id, owners_.size())] = Owner(id, std::move(name), std::move(phone));
}

int ServiceRegistry::addVehicle(int ownerId, std::string make, std::string model,
                                std::string plate, int mileage) {
    owner(ownerId);
    const int id = static_cast<int>(vehicles_.size()) + 1;
    Vehicle vehicle(id, ownerId, std::move(make), std::move(model), std::move(plate), mileage);
    checkPlate(vehicle.plate(), 0);
    vehicles_.push_back(std::move(vehicle));
    return id;
}

void ServiceRegistry::updateVehicle(int id, int ownerId, std::string make, std::string model,
                                    std::string plate, int mileage) {
    owner(ownerId);
    Vehicle updated(id, ownerId, std::move(make), std::move(model), std::move(plate), mileage);
    checkPlate(updated.plate(), id);
    vehicles_[indexFor(id, vehicles_.size())] = std::move(updated);
}

int ServiceRegistry::planService(int vehicleId, std::string title, std::string dueDate,
                                 int dueMileage) {
    vehicle(vehicleId);
    const int id = static_cast<int>(records_.size()) + 1;
    records_.emplace_back(id, vehicleId, std::move(title), std::move(dueDate), dueMileage);
    return id;
}

int ServiceRegistry::recordService(int vehicleId, std::string title, std::string completedDate,
                                   ServiceItems items) {
    vehicle(vehicleId);
    const int id = static_cast<int>(records_.size()) + 1;
    records_.emplace_back(id, vehicleId, std::move(title), std::move(completedDate), std::move(items));
    return id;
}

void ServiceRegistry::completeService(int id, std::string completedDate, ServiceItems items) {
    records_[indexFor(id, records_.size())].complete(std::move(completedDate),
                                                 std::move(items));
}

const Owner& ServiceRegistry::owner(int id) const {
    return owners_[indexFor(id, owners_.size())];
}

const Vehicle& ServiceRegistry::vehicle(int id) const {
    return vehicles_[indexFor(id, vehicles_.size())];
}

const ServiceRecord& ServiceRegistry::service(int id) const {
    return records_[indexFor(id, records_.size())];
}

const std::vector<Owner>& ServiceRegistry::owners() const { return owners_; }
const std::vector<Vehicle>& ServiceRegistry::vehicles() const { return vehicles_; }
const std::vector<ServiceRecord>& ServiceRegistry::records() const { return records_; }

void ServiceRegistry::checkPlate(const std::string& plate, int existingId) const {
    for (const Vehicle& car : vehicles_) {
        if (car.id() != existingId && car.plate() == plate) {
            throw std::invalid_argument("This registration plate already exists");
        }
    }
}

} // namespace autoservice

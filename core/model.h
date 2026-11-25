#pragma once

#include <memory>
#include <string>
#include <vector>

/// Domain model, persistence and desktop interface for vehicle maintenance
namespace autoservice {

/// Monetary amounts are stored as integer kopecks
using Money = long long;
/// Maximum price of one labor item or one unit of a consumable, in kopecks
extern const Money maxUnitPrice;
/// Maximum number of units for one consumable line
extern const int maxQuantity;
/// Use this value when a plan has no mileage limit
extern const int noMileage;

/// Contact data for a vehicle owner
class Owner {
public:
    /// Create an owner with a stable positive identifier and a nonempty name
    Owner(int id, std::string name, std::string phone);
    /// Return the ID
    int id() const;
    /// Return the owner's name
    const std::string& name() const;
    /// Return the contact number, or an empty string if omitted
    const std::string& phone() const;

private:
    int id_;
    std::string name_;
    std::string phone_;
};

/// A registered car and its current odometer reading
class Vehicle {
public:
    /// Create a vehicle with a nonnegative odometer reading
    Vehicle(int id, int ownerId, std::string make, std::string model,
            std::string plate, int mileage);
    /// Return the ID
    int id() const;
    /// Return the associated owner identifier
    int ownerId() const;
    /// Return the manufacturer
    const std::string& make() const;
    /// Return the model name
    const std::string& model() const;
    /// Return the stored registration plate
    const std::string& plate() const;
    /// Return the current odometer reading in kilometers
    int mileage() const;

private:
    int id_, ownerId_;
    std::string make_, model_, plate_;
    int mileage_;
};

/// The two kinds of line items in a completed service record
enum class ItemKind { work, consumable };

/// Abstract line item with a title, unit price, and quantity
class ServiceItem {
public:
    /// Allow deletion through a base-class pointer
    virtual ~ServiceItem();
    ServiceItem(const ServiceItem&) = delete;
    ServiceItem& operator=(const ServiceItem&) = delete;
    /// Return the description shown in the record
    const std::string& name() const;
    /// Return the price per unit in kopecks
    Money unitPrice() const;
    /// Return the quantity. A labor item always represents one job
    int quantity() const;
    /// Identify the line type used by the window and persistence code
    virtual ItemKind kind() const = 0;
    /// Calculate the total for this line in kopecks
    virtual Money cost() const = 0;

protected:
    /// Validate common fields before creating a line item
    ServiceItem(std::string name, Money unitPrice, int quantity);

private:
    std::string name_;
    Money unitPrice_;
    int quantity_;
};

/// Labor charged as a fixed price per job
class WorkItem final : public ServiceItem {
public:
    /// Create one labor item
    WorkItem(std::string name, Money price);
    ItemKind kind() const override;
    Money cost() const override;
};

/// A used material or part charged per unit
class ConsumableItem final : public ServiceItem {
public:
    /// Create a consumable item with a positive quantity
    ConsumableItem(std::string name, Money unitPrice, int quantity);
    ItemKind kind() const override;
    Money cost() const override;
};

/// The list owns its items and keeps them in entry order
using ServiceItems = std::vector<std::unique_ptr<ServiceItem>>;

/// Creates service items for the form and the database reader
class ItemCreator {
public:
    /// Allow deletion through the creator interface
    virtual ~ItemCreator();
    /// Construct and append a line item, preserving the list if creation fails
    void append(ServiceItems& items, const std::string& name, Money price, int quantity) const;

private:
    /// Create a labor or consumable item
    virtual std::unique_ptr<ServiceItem> create(const std::string& name, Money price,
                                                int quantity) const = 0;
};

/// Concrete creator for fixed-price labor
class WorkItemCreator final : public ItemCreator {
    std::unique_ptr<ServiceItem> create(const std::string& name, Money price,
                                        int quantity) const override;
};

/// Concrete creator for quantity-based consumables
class ConsumableItemCreator final : public ItemCreator {
    std::unique_ptr<ServiceItem> create(const std::string& name, Money price,
                                        int quantity) const override;
};

/// One service event, with an optional plan and a completion state
class ServiceRecord {
public:
    /// Create a planned event. Use an empty date or noMileage to omit a threshold
    ServiceRecord(int id, int vehicleId, std::string title, std::string dueDate, int dueMileage);
    /// Create a historical event without an associated plan
    ServiceRecord(int id, int vehicleId, std::string title, std::string completedDate,
                  ServiceItems items);
    /// Return the ID
    int id() const;
    /// Return the identifier of the serviced vehicle
    int vehicleId() const;
    /// Return the event title
    const std::string& title() const;
    /// Return the planned date in YYYY-MM-DD format, or an empty string
    const std::string& dueDate() const;
    /// Return the planned odometer threshold or noMileage
    int dueMileage() const;
    /// Return the actual completion date, or an empty string if still planned
    const std::string& completedDate() const;
    /// Return whether the event has been completed
    bool completed() const;
    /// Return true if a pending event has reached either threshold, using an ISO date
    bool isDue(const std::string& today, int currentMileage) const;
    /// Complete a planned event once, keeping the original thresholds
    /// @param date Actual completion date in YYYY-MM-DD format
    /// @param items Labor and consumables to transfer into the record
    /// @throws std::logic_error If the event has already been completed
    /// @throws std::invalid_argument If the date is invalid or items are empty or missing
    /// @throws std::overflow_error If the total cost is outside the supported range
    void complete(std::string date, ServiceItems items);
    /// Return the recorded work and consumables in input order
    const ServiceItems& items() const;
    /// Return the total cost in kopecks. A plan without items has a zero total
    Money totalCost() const;

private:
    int id_, vehicleId_;
    std::string title_, dueDate_;
    int dueMileage_;
    std::string completedDate_;
    ServiceItems items_;
};

/// In-memory registry and relationships between owners, vehicles, and service records
class ServiceRegistry {
public:
    /// Register an owner and return the new identifier
    int addOwner(std::string name, std::string phone);
    /// Replace contact data for an existing owner
    void updateOwner(int id, std::string name, std::string phone);
    /// Register a car for an existing owner and return its identifier
    int addVehicle(int ownerId, std::string make, std::string model, std::string plate,
                   int mileage);
    /// Update the vehicle while retaining its identifier and service history
    void updateVehicle(int id, int ownerId, std::string make, std::string model,
                       std::string plate, int mileage);
    /// Add a service plan for an existing vehicle and return its identifier
    /// At least one threshold must be set. An empty date or noMileage omits a threshold
    int planService(int vehicleId, std::string title, std::string dueDate, int dueMileage);
    /// Add a completed event without a prior plan and return its identifier
    int recordService(int vehicleId, std::string title, std::string completedDate,
                      ServiceItems items);
    /// Complete an existing planned event
    void completeService(int id, std::string completedDate, ServiceItems items);
    /// Look up an owner. Throws std::out_of_range for an unknown identifier
    const Owner& owner(int id) const;
    /// Look up a vehicle. Throws std::out_of_range for an unknown identifier
    const Vehicle& vehicle(int id) const;
    /// Look up a service record. Throws std::out_of_range for an unknown identifier
    const ServiceRecord& service(int id) const;
    /// Return the owners in order of registration
    const std::vector<Owner>& owners() const;
    /// Return the vehicles in order of registration
    const std::vector<Vehicle>& vehicles() const;
    /// Return the service records in order of registration
    const std::vector<ServiceRecord>& records() const;

private:
    void checkPlate(const std::string& plate, int existingId) const;
    std::vector<Owner> owners_;
    std::vector<Vehicle> vehicles_;
    std::vector<ServiceRecord> records_;
};

} // namespace autoservice

#include "model.h"

#include <gtest/gtest.h>

#include <stdexcept>
#include <utility>

namespace autoservice {
namespace {

ServiceItems oilChangeItems() {
    ServiceItems items;
    WorkItemCreator().append(items, "Замена масла", 150000, 1);
    ConsumableItemCreator().append(items, "Масло 1 л", 64050, 4);
    return items;
}

class RegistryTest : public testing::Test {
protected:
    void SetUp() override {
        ownerId = registry.addOwner("Анна Петрова", "+7 900 000 00 01");
        carId = registry.addVehicle(ownerId, "Lada", "Vesta", "А123ВС154", 59800);
    }

    ServiceRegistry registry;
    int ownerId = 0;
    int carId = 0;
};

TEST_F(RegistryTest, SharesAnOwnerBetweenVehiclesAndPreservesStableIds) {
    const int second = registry.addVehicle(ownerId, "Kia", "Rio", "А654ВС154", 42000);
    ASSERT_EQ(registry.vehicles().size(), 2u);
    EXPECT_NE(carId, second);
    EXPECT_EQ(registry.vehicle(second).ownerId(), ownerId);
    registry.updateOwner(ownerId, "Анна Петрова", "+7 900 000 00 02");
    EXPECT_EQ(registry.owner(ownerId).phone(), "+7 900 000 00 02");
    EXPECT_EQ(registry.vehicle(carId).ownerId(), ownerId);
}

TEST_F(RegistryTest, EditsVehicleAndUpdatesMileageDeadline) {
    const int plan = registry.planService(carId, "ТО 60 000", "", 60000);
    const int newOwner = registry.addOwner("Борис", "");
    EXPECT_FALSE(registry.service(plan).isDue("2026-12-01", registry.vehicle(carId).mileage()));
    registry.updateVehicle(carId, newOwner, "Lada", "Vesta", "А123ВС154", 60000);
    EXPECT_EQ(registry.vehicle(carId).ownerId(), newOwner);
    EXPECT_EQ(registry.service(plan).vehicleId(), carId);
    EXPECT_TRUE(registry.service(plan).isDue("2026-12-01", registry.vehicle(carId).mileage()));
}

TEST_F(RegistryTest, RejectsInvalidAndUnknownEntities) {
    EXPECT_THROW(registry.owner(99), std::out_of_range);
    EXPECT_THROW(registry.vehicle(99), std::out_of_range);
    EXPECT_THROW(registry.service(99), std::out_of_range);
    EXPECT_THROW(Owner(0, "Анна", ""), std::invalid_argument);
    EXPECT_THROW(registry.addOwner(" \t", ""), std::invalid_argument);
    EXPECT_THROW(registry.updateOwner(ownerId, "Имя\nФамилия", ""), std::invalid_argument);
    EXPECT_THROW(registry.updateOwner(99, "Анна", ""), std::out_of_range);
    EXPECT_THROW(registry.addVehicle(ownerId, "Lada", "", "XYZ", 5), std::invalid_argument);
    EXPECT_THROW(registry.addVehicle(99, "Lada", "Granta", "XYZ", 5), std::out_of_range);
    EXPECT_THROW(registry.updateVehicle(carId, ownerId, "Lada", "Vesta", "XYZ", -1),
                 std::invalid_argument);
    EXPECT_THROW(registry.updateVehicle(99, ownerId, "Lada", "Vesta", "XYZ", 5),
                 std::out_of_range);
    EXPECT_THROW(registry.planService(99, "ТО", "2026-12-01", noMileage), std::out_of_range);
    EXPECT_THROW(registry.recordService(99, "ТО", "2026-12-01", oilChangeItems()), std::out_of_range);
    EXPECT_THROW(registry.completeService(99, "2026-12-01", oilChangeItems()), std::out_of_range);
    EXPECT_EQ(registry.vehicle(carId).mileage(), 59800);
    EXPECT_EQ(registry.owners().size(), 1u);
    EXPECT_EQ(registry.vehicles().size(), 1u);
    EXPECT_TRUE(registry.records().empty());
}

TEST_F(RegistryTest, RejectsDuplicatePlatesOnCreationAndEdit) {
    EXPECT_THROW(registry.addVehicle(ownerId, "Lada", "Granta", " А123ВС154 ", 10),
                 std::invalid_argument);
    const int second = registry.addVehicle(ownerId, "Lada", "Granta", "А456ВС154", 10);
    EXPECT_THROW(registry.updateVehicle(second, ownerId, "Lada", "Granta", "А123ВС154", 30),
                 std::invalid_argument);
    EXPECT_EQ(registry.vehicle(second).plate(), "А456ВС154");
    EXPECT_EQ(registry.vehicle(second).mileage(), 10);
}

TEST_F(RegistryTest, CalculatesBothIndependentDueThresholds) {
    const int dateOnly = registry.planService(carId, "Ежегодное ТО", "2026-12-15", noMileage);
    const int both = registry.planService(carId, "ТО 60 000", "2026-12-15", 60000);
    EXPECT_FALSE(registry.service(dateOnly).isDue("2026-12-14", 70000));
    EXPECT_TRUE(registry.service(dateOnly).isDue("2026-12-15", 1));
    EXPECT_FALSE(registry.service(both).isDue("2026-12-14", 59999));
    EXPECT_TRUE(registry.service(both).isDue("2026-12-14", 60000));
    EXPECT_TRUE(registry.service(both).isDue("2026-12-15", 59999));
}

TEST_F(RegistryTest, ChecksCalendarAndRequiresAtLeastOneThreshold) {
    EXPECT_NO_THROW(registry.planService(carId, "ТО", "2000-02-29", noMileage));
    EXPECT_THROW(registry.planService(carId, "ТО", "1900-02-29", noMileage), std::invalid_argument);
    EXPECT_THROW(registry.planService(carId, "ТО", "2026-04-31", noMileage), std::invalid_argument);
    EXPECT_THROW(registry.planService(carId, "ТО", "2026-13-01", noMileage), std::invalid_argument);
    EXPECT_THROW(registry.planService(carId, "ТО", "2026-AA-12", noMileage), std::invalid_argument);
    EXPECT_THROW(registry.planService(carId, "ТО", "12.12.2026", noMileage), std::invalid_argument);
    EXPECT_THROW(registry.planService(carId, "ТО", "", noMileage), std::invalid_argument);
    EXPECT_THROW(registry.planService(carId, "ТО", "2026-12-01", -2), std::invalid_argument);
}

TEST_F(RegistryTest, CompletesTheSameRecordAndRetainsItsPlan) {
    const int id = registry.planService(carId, "ТО 60 000", "2026-12-15", 60000);
    EXPECT_EQ(registry.service(id).totalCost(), 0);
    registry.completeService(id, "2026-12-12", oilChangeItems());
    const ServiceRecord& record = registry.service(id);
    EXPECT_EQ(registry.records().size(), 1u);
    EXPECT_TRUE(record.completed());
    EXPECT_EQ(record.dueDate(), "2026-12-15");
    EXPECT_EQ(record.dueMileage(), 60000);
    EXPECT_EQ(record.completedDate(), "2026-12-12");
    EXPECT_EQ(record.totalCost(), 406200);
    EXPECT_FALSE(record.isDue("2027-01-01", 65000));
    EXPECT_THROW(registry.completeService(id, "2026-12-13", oilChangeItems()), std::logic_error);
    EXPECT_EQ(record.completedDate(), "2026-12-12");
}

TEST_F(RegistryTest, RejectsInvalidCompletionWithoutChangingThePlan) {
    const int id = registry.planService(carId, "ТО", "", 60000);
    EXPECT_THROW(registry.completeService(id, "", oilChangeItems()), std::invalid_argument);
    EXPECT_THROW(registry.completeService(id, "2026-12-12", {}), std::invalid_argument);
    ServiceItems incomplete(1);
    EXPECT_THROW(registry.completeService(id, "2026-12-12", std::move(incomplete)),
                 std::invalid_argument);
    EXPECT_FALSE(registry.service(id).completed());
    EXPECT_TRUE(registry.service(id).items().empty());
}

TEST_F(RegistryTest, ProtectsTheTotalFromOverflow) {
    const int id = registry.planService(carId, "ТО", "", 60000);
    ServiceItems items;
    for (int i = 0; i < 100; ++i) {
        ConsumableItemCreator().append(items, "Материал", maxUnitPrice, maxQuantity);
    }
    EXPECT_THROW(registry.completeService(id, "2026-12-12", std::move(items)), std::overflow_error);
    EXPECT_FALSE(registry.service(id).completed());
}

TEST_F(RegistryTest, RecordsWorkThatWasNotPlanned) {
    const int id = registry.recordService(carId, "Ремонт", "2026-12-01", oilChangeItems());
    const ServiceRecord& record = registry.service(id);
    EXPECT_TRUE(record.completed());
    EXPECT_TRUE(record.dueDate().empty());
    EXPECT_EQ(record.dueMileage(), noMileage);
    EXPECT_EQ(record.totalCost(), 406200);
}

TEST(ItemFactory, CalculatesDifferentCostsThroughTheSameInterface) {
    const ServiceItems items = oilChangeItems();
    ASSERT_EQ(items.size(), 2u);
    EXPECT_EQ(items[0]->kind(), ItemKind::work);
    EXPECT_EQ(items[0]->cost(), 150000);
    EXPECT_EQ(items[0]->quantity(), 1);
    EXPECT_EQ(items[1]->kind(), ItemKind::consumable);
    EXPECT_EQ(items[1]->unitPrice(), 64050);
    EXPECT_EQ(items[1]->quantity(), 4);
    EXPECT_EQ(items[1]->cost(), 256200);
}

TEST(ItemFactory, FailedCreationKeepsTheListUnchanged) {
    ServiceItems items = oilChangeItems();
    const WorkItemCreator work;
    const ConsumableItemCreator supply;
    EXPECT_THROW(work.append(items, "Работа", 500, 2), std::invalid_argument);
    EXPECT_THROW(work.append(items, "", 500, 1), std::invalid_argument);
    EXPECT_THROW(work.append(items, "Работа", -1, 1), std::invalid_argument);
    EXPECT_THROW(supply.append(items, "Масло", 500, 0), std::invalid_argument);
    EXPECT_THROW(supply.append(items, "Масло", maxUnitPrice + 1, 1), std::invalid_argument);
    EXPECT_THROW(supply.append(items, "Масло", 500, maxQuantity + 1), std::invalid_argument);
    EXPECT_EQ(items.size(), 2u);
}

} // namespace
} // namespace autoservice

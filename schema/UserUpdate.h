#ifndef USER_UPDATE_H
#define USER_UPDATE_H

#include <string>
#include "database/Database.h"
#include "database/Record.h"
#include "datastructure/vector/Vector.h"
#include "database/OperationResult.h"

namespace user_update
{
    // Generic record update enforcing schema/type, NOT NULL/UNIQUE constraints, and domain rules.
    // Handles post-update side effects (is_sold audit log, cancel cascades, PENDING -> PROCESSING promotion).
    OperationResult updateRecord(
        Database* db,
        const std::string& tableName,
        int recordId,
        const Vector<std::string>& modifiedColumns,
        const Vector<Value>& modifyingValues
    );

    // Updates the `status` column of a transaction, logistics batch, inventory check, or adjustment movement via `updateRecord`.
    OperationResult updateStatus(
        Database* db,
        const std::string& tableName,
        int recordId,
        const std::string& newStatus
    );

    // Updates the `note` column on `inbound_transaction`, `outbound_transaction`, `inventory_check`, or `adjustment_movement`.
    OperationResult updateNote(
        Database* db,
        const std::string& tableName,
        int recordId,
        const std::string& newNote
    );

    // Updates `product.is_sold` (blocks discontinuing while stock > 0 or frozen) and atomically logs `is_sold_changing`.
    OperationResult updateProductSellingStatus(
        Database* db,
        int productId,
        bool isSold,
        const std::string& dateStr = ""
    );

    // Updates customer contact fields (protects system customer `BS-0000000`, `customer_code`, ID, and `type`).
    OperationResult updateCustomerContact(
        Database* db,
        int customerId,
        const std::string& nameOrCompany,
        const std::string& phone,
        const std::string& email,
        const std::string& taxCode = "",
        const std::string& address = ""
    );

    // Updates `brand.brand` display name via `updateRecord` (enforcing non-empty and UNIQUE constraints).
    OperationResult updateBrand(
        Database* db,
        int brandId,
        const std::string& newBrandName
    );

    // ========================================================
    // SHIPMENT DISPATCHING & LOGISTICS UNIT STATUS
    // ========================================================

    // Dispatches units across multiple products for one shipment atomically in a single transaction.
    // `entries` Record keys: `product_id` (int), `serial` (string).
    OperationResult dispatchUnitsForShipmentBatch(
        Database* db,
        int shipmentId,
        const Vector<Record>& entries
    );

    // Creates an `ADJUSTMENT_OUT` order from a COMPLETED check and dispatches all units in one atomic transaction.
    // `entries` Record keys: `product_id` (int), `serial` (string).
    OperationResult createAndDispatchAdjustmentOutbound(
        Database* db,
        const std::string& checkCode,
        const std::string& orderDate,
        const Vector<Record>& entries,
        const std::string& note = ""
    );

    // Changes the target status of a unit inside an in-progress delivery/shipment (locked once COMPLETED/CANCELLED).
    // Validates allowed statuses per order type and syncs `unit_inventory`, `product` counters, and `status_history`.
    OperationResult changeUnitStatusInLogistics(
        Database* db,
        const std::string& logisticsCode,
        bool isInbound,
        const std::string& serial,
        const std::string& newStatus
    );

    // ========================================================
    // INVENTORY CHECK & ADJUSTMENT MOVEMENT UPDATES
    // ========================================================

    // Updates actual physical counts and note on a single `inventory_check_quantity` row while the check is open.
    OperationResult updateInventoryCheckQuantity(
        Database* db,
        int checkQuantityId,
        int actualAvail,
        int actualWarr,
        int actualScrap,
        const std::string& note = ""
    );

    // Saves modified scanned statuses and newly recorded surplus units in one O(N) atomic transaction.
    // `modifiedUnits` keys: `check_unit_id` (int), `scanned_status` (string).
    // `surplusUnits` keys: `check_quantity_id` (int), `serial` (string), `system_status` (string, "" for NULL), `scanned_status` (string).
    OperationResult saveInventoryCheckBatch(
        Database* db,
        int checkId,
        const Vector<Record>& modifiedUnits,
        const Vector<Record>& surplusUnits
    );

    // Executes internal status shifts for staged units on an existing adjustment movement in one atomic transaction.
    // `stagedUnits` Record keys: `adjust_detail_id` (int), `serial` (string).
    OperationResult executeAdjustmentMovementUnits(
        Database* db,
        int adjustId,
        const Vector<Record>& stagedUnits
    );

    // Creates an `ADJUSTMENT_MOVEMENT` (`STOCKTAKE_DIFF`) from a COMPLETED check and executes all shifts atomically.
    // `entries` Record keys: `product_id` (int), `from_status` (string), `to_status` (string), `serial` (string).
    OperationResult createAndExecuteAdjustmentMovement(
        Database* db,
        const std::string& checkCode,
        const std::string& adjustedAt,
        const Vector<Record>& entries,
        const std::string& note = ""
    );
}

#endif // USER_UPDATE_H

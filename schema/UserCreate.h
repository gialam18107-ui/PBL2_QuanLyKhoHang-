#ifndef USER_CREATE_H
#define USER_CREATE_H

#include <string>
#include "datastructure/vector/Vector.h"
#include "datastructure/hashmap/Pair.h"
#include "database/Database.h"
#include "database/Record.h"
#include "database/OperationResult.h"

namespace user_create
{
    // Inserts a new value into an auxiliary hardware spec table (requires table to have a `spec` column).
    OperationResult createSpecValue(Database* db, const std::string& specTableName, const std::string& specValue);

    // Atomically creates a product (zeroed stock counters, default is_sold = true) and its hardware spec row.
    OperationResult createProduct(
        Database* db,
        const Record& productRecord,
        const std::string& categoryName,
        const Record& specRecord
    );

    // ========================================================
    // CUSTOMER & BRAND CREATION
    // ========================================================

    // Creates an individual customer across `customer` and `individual_info` atomically (`IN-xxxxxxx`).
    OperationResult createIndividualCustomer(
        Database* db,
        const std::string& name,
        const std::string& phone,
        const std::string& email
    );

    // Creates a business customer across `customer` and `business_info` atomically (`BS-xxxxxxx`), rejecting duplicate `tax_code`.
    OperationResult createBusinessCustomer(
        Database* db,
        const std::string& companyName,
        const std::string& taxCode,
        const std::string& address,
        const std::string& phone,
        const std::string& email
    );

    // Creates a new brand/manufacturer after checking name and code uniqueness.
    OperationResult createBrand(
        Database* db,
        const std::string& brandName,
        const std::string& brandCode
    );

    // ========================================================
    // COUPLED ORDER & LOGISTICS BATCH CREATION
    // ========================================================

    // Atomically creates an inbound (`isInbound = true`) or outbound order coupled with all its delivery/shipment batches.
    // Commercial orders require a valid `customerCode`; ADJ orders forbid a customer (`customer_id = NULL`) and require `sourceCode` (`check_code`).
    // Outbound orders may exceed current stock (backorder). `totalOrderedItems` keys: `product_id` (int), `quantity` (int).
    // `batches`: Pair<`expected_at` (string, YYYY-MM-DD), Vector<Record>> where each item Record has `product_id` (int), `quantity` (int).
    OperationResult createOrder(
        Database* db,
        bool isInbound,
        const std::string& orderType,
        const std::string& customerCode,
        const Vector<Record>& totalOrderedItems,
        const Vector<Pair<std::string, Vector<Record>>>& batches,
        const std::string& orderDate,
        const std::string& note = "",
        const std::string& sourceCode = ""
    );

    // ========================================================
    // SERIAL, PRODUCT CODE & UNIT RECEIVING
    // ========================================================

    // Generates a unique unit serial in `SN-` + 7 uppercase alphanumeric characters format.
    std::string generateUniqueSerial(Database* db);

    // Returns true if `serial` does not yet exist in `unit_inventory`.
    bool isSerialUnique(Database* db, const std::string& serial);

    // Returns true if `serial` matches `SN-` followed by exactly 7 ASCII alphanumeric characters.
    bool isValidSerialFormat(const std::string& serial);

    // Receives units across multiple products into one delivery batch in a single atomic transaction.
    // Accepts only `NULL` (PUR/WRP/ADJ surplus) or `OUT` (WCK/CRT/ADJ rediscovered) units; `entries` keys: `product_id` (int), `target_status` (string), `serial` (string, "" = auto).
    OperationResult receiveUnitsForDeliveryBatch(
        Database* db,
        int deliveryId,
        const Vector<Record>& entries
    );

    // Creates an `ADJUSTMENT_IN` order from a COMPLETED check and receives all units in one atomic transaction.
    // `entries` Record keys: `product_id` (int), `target_status` (string), `serial` (string, "" = auto).
    OperationResult createAndReceiveAdjustmentInbound(
        Database* db,
        const std::string& checkCode,
        const std::string& orderDate,
        const Vector<Record>& entries,
        const std::string& note = ""
    );

    // Generates the next unique `<brand_code>-<cat_code>-XXXX-YYYY` product code with O(1) collision guarding.
    std::string generateNextProductCode(
        Database* db,
        const std::string& brandName,
        const std::string& categoryName
    );

    // ========================================================
    // INVENTORY CHECK & ADJUSTMENT MOVEMENT CREATION
    // ========================================================

    // Creates a `UNIT` inventory check (`CHK-UNIT-xxxxxx`), freezes deduplicated `productIds`, snapshots counts, and pre-populates in-warehouse units.
    // Returns the created `check_id` in `OperationResult::affectedCount`.
    OperationResult createInventoryCheck(
        Database* db,
        const std::string& checkType,
        const std::string& checkDate,
        const Vector<int>& productIds,
        const std::string& note = ""
    );

    // Creates an internal adjustment movement (`ADJ-<reason_code>-xxxxxx`) with immutable upfront detail lines; merges duplicate transitions in O(M).
    // `items` Record keys: `product_id` (int), `from_status` (string), `to_status` (string), `quantity` (int). Returns `adjust_id` in `affectedCount`.
    OperationResult createAdjustmentMovement(
        Database* db,
        const std::string& sourceCheckCode,
        const std::string& reason,
        const std::string& adjustedAt,
        const Vector<Record>& items,
        const std::string& note = ""
    );
}

#endif // USER_CREATE_H

#ifndef USERQUERY_H
#define USERQUERY_H

#include "database/Database.h"
#include "database/Record.h"
#include "datastructure/vector/Vector.h"
#include "datastructure/hashmap/Pair.h"
#include "query/Query.h"
#include <string>

using namespace std;

namespace user_query {

	// Sorts an already-fetched `Vector<Record>` in place using `std::sort` without re-querying the DB.
	// Useful for UI column sorting on cached query results.
	inline void sort_query_results(Vector<Record>& records, const string& chosenColumn, bool ascending = true) {
		Query::querySort(records, chosenColumn, ascending);
	}

	// ========================================================
	// CORE VIEW QUERIES (INDEX-BACKED SINGLE-CRITERION FILTERS)
	// Always return full view columns including the table's `*_id` primary key.
	// ========================================================

	// 1. Returns product catalog with warehouse stock counters (`available/warranty/scrapped_quan`, `is_sold`).
	// Filterable by indexed column `product.is_sold` (accepts bool or Vietnamese/string labels like "Đang kinh doanh").
	void product_quantity_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());

	// 2. Returns physical units joined with product names (`unit_id`, `product.product_name`, `serial`, `status`).
	// Filterable by indexed columns `serial` (Hash) or `status` (HashTree).
	void unit_inventory_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());

	// 3. Returns unit transition history with resolved `transaction` code (delivery/shipment/adjust code) and `date`.
	// Filters by `transaction` (Hash), `date` exact/range (AVL), `serial` (Hash), or `type` (HashTree).
	void status_history_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& minVal = Value(), const Value& maxVal = Value());

	// 4. Returns inbound order headers joined with `customer_code` and `source_code` (`inbound_transaction_id`, `inbound_code`, `order_at`, `type`, `status`, `note`).
	// Filters by `order_at` exact/range (AVL), `type`/`status` (HashTree), `inbound_code`/`customer_code` (Hash).
	void inbound_transaction_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& minVal = Value(), const Value& maxVal = Value());

	// 5. Returns inbound order line items joined with `inbound_code`, `product_code`, `product_name`, `ordered_quantity`, `actual_quantity`.
	// Filterable by `inbound_code` or `product_code` (Hash index lookup before joining).
	void inbound_detail_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());

	// 6. Returns inbound delivery batches joined with `inbound_code` (`delivery_id`, `delivery_code`, `delivery_at`, `expected_at`, `status`).
	// Filters by `delivery_at`/`expected_at` exact/range (AVL), `status` (HashTree), `delivery_code`/`inbound_code` (Hash).
	void delivery_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& minVal = Value(), const Value& maxVal = Value());

	// 7. Returns delivery batch line items joined with `delivery_code`, `product_code`, `product_name`, `received_quantity`, `actual_quantity`.
	// Filters by `delivery_at`/`expected_at` exact/range (AVL), `delivery_code` or `product_code` (Hash).
	void delivery_detail_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& minVal = Value(), const Value& maxVal = Value());

	// 8. Returns outbound order headers joined with `customer_code` and `source_code` (`outbound_transaction_id`, `outbound_code`, `order_at`, `type`, `status`, `note`).
	// Filters by `order_at` exact/range (AVL), `type`/`status` (HashTree), `outbound_code`/`customer_code` (Hash).
	void outbound_transaction_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& minVal = Value(), const Value& maxVal = Value());

	// 9. Returns outbound order line items joined with `outbound_code`, `product_code`, `product_name`, `ordered_quantity`, `actual_quantity`.
	// Filterable by `outbound_code` or `product_code` (Hash index lookup before joining).
	void outbound_detail_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());

	// 10. Returns outbound shipment batches joined with `outbound_code` (`shipment_id`, `shipment_code`, `ship_at`, `expected_at`, `status`).
	// Filters by `ship_at`/`expected_at` exact/range (AVL), `status` (HashTree), `shipment_code`/`outbound_code` (Hash).
	void shipment_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& minVal = Value(), const Value& maxVal = Value());

	// 11. Returns shipment batch line items joined with `shipment_code`, `product_code`, `product_name`, `received_quantity`, `actual_quantity`.
	// Filters by `ship_at`/`expected_at` exact/range (AVL), `shipment_code` or `product_code` (Hash).
	void shipment_detail_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& minVal = Value(), const Value& maxVal = Value());

	// ========================================================
	// HARDWARE CATEGORY, SPEC & CUSTOMER QUERIES
	// ========================================================

	// 12. Category hardware views joined with `product` (`<cat>_id`, `product_code`, `product_name`, category spec columns, `is_sold`).
	// Each supports optional filtering by `is_sold` or any indexed category spec column (HashTree).
	void cpu_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());
	void gpu_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());
	void mainboard_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());
	void ram_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());
	void ssd_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());
	void psu_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());
	void cooling_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());
	void case_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());

	// 13. Returns all columns (both `table.col` and `col`) from small lookup/spec tables (`brand`, `category`, `cpu_socket`, ...).
	// Performs an optional exact-match filter on `filterColumn == val` without requiring an index.
	void auxiliary_spec_query(Database *db, const string& tableName, Vector<Record> &results, const string& filterColumn = "", const Value& val = Value());

	// 14. Returns individual customers (`customer_id`, `customer_code`, `name`, `phone_number`, `email`) filtered by code, ID, phone, email, or name.
	void individual_customer_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());
	// Returns business customers (`customer_id`, `customer_code`, `name`, `tax_code`, `address`, `phone_number`, `email`) with indexed lookup on `tax_code`/`customer_code`.
	void business_customer_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& val = Value());

	// ========================================================
	// PERIODIC REPORT & LOGISTICS QUERIES
	// ========================================================

	// 15. Computes monthly opening, inbound, outbound, closing stock, and end-of-month status breakdown per active product.
	// Populates `results` (skipping all-zero rows) and writes column totals into `grandTotal`.
	void periodic_inventory_report(Database *db, int month, int year, Vector<Record> &results, Record &grandTotal);

	// 16. Returns deduplicated unit transitions for a delivery/shipment batch, tracking initial `old_status` and latest `curr_status`.
	// Record keys: `unit_id`, `serial`, `product_id`, `product_name`, `product_code`, `old_status`, `curr_status`, `type`, `date`.
	void logistics_units_history_query(Database *db, const string& logisticsCode, Vector<Record> &results);

	// Returns true if the specified delivery (`isInbound`) or shipment batch has reached `COMPLETED` status.
	bool is_logistics_completed(Database *db, const string& logisticsCode, bool isInbound);

	// Collects all units belonging to `productIds` (`unit_id`, `serial`, `product_id`, `status`, `product_name`, `product_code`).
	void get_candidate_units_for_order(Database *db, const Vector<int>& productIds, Vector<Record>& results);

	// Returns raw records for every customer (both individual and business) in the `customer` table.
	void all_customers_query(Database *db, Vector<Record> &results);

	// Returns per-product batch allocation progress and current warehouse stock for an inbound/outbound order.
	// Record keys: `product_id`, `product_code`, `product_name`, `ordered_qty`, `already_allocated_qty`, `remaining_to_allocate`, `current_stock_avail`, `current_stock_wrt`, `current_stock_scrap` (`int`/`string`).
	void get_logistics_batch_allocation_info(Database* db, int txnId, bool isInbound, Vector<Record>& items);

	// Summarizes planned, actual, and per-status unit counts for every product inside a delivery or shipment batch.
	// Record keys: `product_id`, `product_code`, `product_name`, `batch_qty`, `actual_qty`, `available_qty`, `warranty_qty`, `scrapped_qty`, `out_qty` (`int`/`string`).
	void logistics_product_status_summary(Database* db, const string& logisticsCode, bool isInbound, Vector<Record>& summary);

	// ========================================================
	// INVENTORY CHECK, ADJUSTMENT & AUDIT LOG QUERIES
	// ========================================================

	// 17. Returns inventory check headers (exposes both `check_at` and `check_date` aliases).
	// Filters by `check_at` exact/range (AVL), `status`/`check_type` (HashTree), or `check_code` (Hash).
	void inventory_check_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& minVal = Value(), const Value& maxVal = Value());

	// Returns per-product audit snapshot & physical counts joined with product info and computed `diff_*` / `total_*_quan` columns.
	// Pass `checkId <= 0` to return rows across all inventory checks.
	void inventory_check_quantity_query(Database *db, int checkId, Vector<Record> &results);

	// Returns per-serial audit records joined with product info and a localized `match_result` label (matched, missing, surplus, shift).
	// Pass `checkId <= 0` to return rows across all inventory checks.
	void inventory_check_unit_query(Database *db, int checkId, Vector<Record> &results);

	// Returns internal adjustment movement headers (`adjust_id`, `adjust_code`, `source_code`, `reason`, `adjusted_at`, `status`, `note`).
	// Filters by `adjusted_at` exact/range (AVL), `status`/`reason` (HashTree), or `adjust_code`/`source_code` (Hash).
	void adjustment_movement_query(Database *db, Vector<Record> &results, const string& indexedColumn = "", const Value& minVal = Value(), const Value& maxVal = Value());

	// Returns adjustment movement detail lines joined with `adjust_code`, `source_code`, `adjust_status`, `product_code`, and `product_name`.
	// Pass `adjustId <= 0` to return rows across all adjustment movements.
	void adjust_movement_detail_query(Database *db, int adjustId, Vector<Record> &results);

	// Returns immutable `product.is_sold` status change audit logs joined with `product_code` and `product_name`.
	// Pass `productId <= 0` to return logs across all products.
	void is_sold_changing_query(Database *db, Vector<Record> &results, int productId = 0);

	// ========================================================
	// UI & BUSINESS LOOKUP HELPERS
	// ========================================================

	// 18. Looks up an inbound/outbound order by `orderCode` via Hash index and returns false if not found.
	// `outOrder` keys: `txn_id` (int), `type` (string), `status` (string), `order_at` (string), `source_code` (string), `note` (string).
	bool get_order_by_code(Database* db, const string& orderCode, bool isInbound, Record& outOrder);

	// Looks up `delivery_id` or `shipment_id` from `logisticsCode` via Hash index; returns 0 if not found.
	int resolve_logistics_id_by_code(Database* db, const string& logisticsCode, bool isInbound);

	// Finds a single `product_id` via O(1) Hash lookup (`product_code`/`barcode`/`sku`), falling back to case-insensitive multi-token search.
	// Sets `isSoldOut = true` if the matched product is discontinued (`is_sold == false`); returns -1 if not found.
	int search_single_product(Database* db, const string& keyword, bool& isSoldOut);

	// Looks up `unit_id`, `product_id`, `status`, and `is_sold` for a unit `serial` via Hash index.
	// Returns false if the serial does not exist in `unit_inventory`.
	bool get_unit_details_by_serial(
		Database* db, const string& serial,
		int& unitId, int& productId, string& status, bool& isSold
	);

	// Loads display fields (`product_code`, `product_name`, `is_sold`) for `productId`; returns false if not found.
	bool get_product_display_info(
		Database* db, int productId, string& productCode, string& productName, bool& isSold
	);

	// Looks up `product_id` from `product_code` via Hash index; returns -1 if not found.
	int resolve_product_id_by_code(Database* db, const string& productCode);

	// Looks up `customer_id` from `customer_code` via Hash index; returns -1 if not found.
	int resolve_customer_id_by_code(Database* db, const string& customerCode);

	// Returns true if at least one product in `product` references `brandName`.
	bool is_brand_referenced_by_product(Database* db, const string& brandName);

	// Returns true if any detail line in delivery/shipment `logId` has `actual_quantity > 0`.
	bool has_logistics_batch_progress(Database* db, int logId, bool isInbound);

	// Computes `totalPlanQty`, `totalActQty`, and whether any progress has started (`hasProgress`) for order `txnId`.
	void get_order_progress_summary(
		Database* db, int txnId, bool isInbound,
		int& totalPlanQty, int& totalActQty, bool& hasProgress
	);

	// Returns all `product_id` values declared in the scope of inventory check `checkCode`.
	void get_check_product_ids(Database* db, const string& checkCode, Vector<int>& productIds);

	// Lists in-warehouse units eligible to shift `fromStatus -> toStatus`, prioritizing discrepancies when `sourceCheckCode` is given.
	// Record keys: `unit_id` (int), `serial` (string), `status` (string), `is_sold` (bool), `is_discrepancy` (bool).
	void get_candidate_units_for_adjustment(
		Database* db, int productId, const string& fromStatus, const string& toStatus,
		const string& sourceCheckCode, const Vector<string>& excludeList, Vector<Record>& results
	);

	// Returns unit transitions recorded by adjustment movement `adjustId` (`unit_id`, `product_id`, `product_code`, `product_name`, `serial`, `from_status`, `to_status`).
	void adjustment_units_history_query(Database* db, int adjustId, Vector<Record>& results);

	// Lists in-warehouse units eligible for dispatch on `productId`, prioritizing missing units when `sourceCheckCode` is given.
	// Record keys: `unit_id` (int), `serial` (string), `status` (string), `is_sold` (bool), `is_missing_from_check` (bool).
	void get_candidate_units_for_order_dispatch(
		Database* db, int productId, const string& sourceCheckCode,
		const Vector<string>& excludeList, Vector<Record>& results
	);

	// Retrieves existing reconciliation codes (`inboundCode`, `outboundCode`, `adjustCode`) linked to `checkCode` via `source_code`.
	// Returns true if at least one consequential adjustment document already exists.
	bool get_check_consequential_codes(
		Database* db, const string& checkCode,
		string& inboundCode, string& outboundCode, string& adjustCode
	);

	// Checks Stock Freeze for a single `productId`; returns the open `check_code` (`PENDING`/`PROCESSING`) or empty if unfrozen.
	string find_active_inventory_check_for_product(Database* db, int productId);

	// Checks Stock Freeze across `productIds`; returns the first conflicting open `check_code` and writes `outConflictProductId`.
	string find_active_inventory_check_for_products(
		Database* db, const Vector<int>& productIds, int& outConflictProductId
	);

	// Searches `product` records via Hash (O(1)) -> HashTree (category/brand/is_sold) -> multi-token substring match.
	// Returns raw `product` records in `results` and sets `outExactHashMatch` when matched directly by code/barcode/sku.
	bool search_products_for_picker(
		Database* db, const string& keyword, const string& categoryFilter, const string& brandFilter,
		bool onlySold, const Vector<int>& allowedProductIds, Vector<Record>& results, bool& outExactHashMatch
	);

	// Loads all non-empty string values from `columnName` in `tableName` (e.g. `category.category_name`, `brand.brand`).
	void get_column_values(Database* db, const string& tableName, const string& columnName, Vector<string>& outValues);
}

#endif // USERQUERY_H

#ifndef USER_COMMON_H
#define USER_COMMON_H

/**
 * @file UserCommon.h
 * @brief Shared internal helper utilities (`namespace user_internal`) for
 *        `UserCreate`, `UserUpdate`, `UserDelete`, and `UserQuery`.
 *        Uses no STL containers or smart pointers (per `project_rules.md`).
 */

#include <algorithm>
#include <cctype>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <string>

#include "SchemaLocalization.h"
#include "UserQuery.h"
#include "database/Database.h"
#include "database/OperationResult.h"
#include "database/Record.h"
#include "datastructure/hashmap/HashMap.h"
#include "datastructure/vector/Vector.h"

namespace user_internal {

// ========================================================
// RAII TRANSACTION GUARD
// ========================================================

/**
 * @brief Manages database transaction lifetime using RAII.
 * - Automatically calls `rollback()` in the destructor if a transaction is
 *   still active without a prior `commit()` (prevents leaks on early returns).
 * - Set `shouldManage = false` when called inside an outer transaction
 *   already started by the caller (`begin()`/`commit()`/`rollback()` become no-ops).
 */
struct TxGuard {
    Database* db = nullptr;
    bool manage = false;
    bool active = false;

    TxGuard(Database* database, bool shouldManage = true)
        : db(database), manage(shouldManage), active(false) {}

    TxGuard(const TxGuard&) = delete;
    TxGuard& operator=(const TxGuard&) = delete;

    /// Begins a transaction if `manage == true`. Returns true when ready to execute.
    bool begin() {
        if (!manage) return true;
        if (!db || !db->beginTransaction()) return false;
        active = true;
        return true;
    }

    /// Commits pending changes and closes the active transaction.
    void commit() {
        if (active && db) {
            db->commit();
            active = false;
        }
    }

    /// Rolls back pending changes if the transaction is still active.
    void rollback() {
        if (active && db) {
            db->rollback();
            active = false;
        }
    }

    ~TxGuard() {
        rollback();
    }
};

// ========================================================
// SAFE RECORD ACCESSORS & WRITERS
// ========================================================

/// Safely reads an `int` column (accepts `double` via cast). Returns `def` if missing or incompatible.
inline int getInt(const Record& r, const std::string& col, int def = 0) {
    if (!r.has(col)) return def;
    const Value& v = r.get(col);
    if (std::holds_alternative<int>(v)) return std::get<int>(v);
    if (std::holds_alternative<double>(v)) return static_cast<int>(std::get<double>(v));
    return def;
}

/// Pointer overload of `getInt`; returns `def` when `r == nullptr`.
inline int getInt(const Record* r, const std::string& col, int def = 0) {
    return r ? getInt(*r, col, def) : def;
}

/// Reads a column only if it holds `std::string`. Returns `def` if missing, NULL, or another type.
inline std::string getStr(const Record& r, const std::string& col, const std::string& def = "") {
    if (!r.has(col)) return def;
    const Value& v = r.get(col);
    return std::holds_alternative<std::string>(v) ? std::get<std::string>(v) : def;
}

/// Pointer overload of `getStr`; returns `def` when `r == nullptr`.
inline std::string getStr(const Record* r, const std::string& col, const std::string& def = "") {
    return r ? getStr(*r, col, def) : def;
}

/**
 * @brief Converts any non-NULL Value (int, double, bool, string) to string via `valueToString`.
 * Unlike `getStr`, which requires `std::string`, this accepts all types except `monostate`.
 */
inline std::string getValStr(const Record& r, const std::string& col, const std::string& def = "") {
    if (!r.has(col)) return def;
    const Value& v = r.get(col);
    if (std::holds_alternative<std::monostate>(v)) return def;
    return valueToString(v);
}

/// Safely reads a `bool` column. Returns `def` if missing or incompatible.
inline bool getBool(const Record& r, const std::string& col, bool def = false) {
    if (!r.has(col)) return def;
    const Value& v = r.get(col);
    return std::holds_alternative<bool>(v) ? std::get<bool>(v) : def;
}

/// Pointer overload of `getBool`; returns `def` when `r == nullptr`.
inline bool getBool(const Record* r, const std::string& col, bool def = false) {
    return r ? getBool(*r, col, def) : def;
}

/// Converts an empty string to SQL NULL (`Value{}` / `monostate`); keeps non-empty strings as `Value(s)`.
inline Value nullableStr(const std::string& s) {
    return s.empty() ? Value{} : Value(s);
}

/// Copies `src[srcKey]` into `dst[dstKey]` if `src` contains `srcKey`.
inline void copyCol(Record& dst, const std::string& dstKey, const Record& src, const std::string& srcKey) {
    if (src.has(srcKey)) dst.set(dstKey, src.get(srcKey));
}

/**
 * @brief Writes both `prefix.col` and `col` into `dst` when `src` contains `col`.
 * Used in `UserQuery` to stay compatible with both qualified (`product.product_code`)
 * and unqualified (`product_code`) column keys expected by UI and tests.
 */
inline void copyDual(Record& dst, const std::string& prefix, const Record& src, const std::string& col) {
    if (src.has(col)) {
        const Value& v = src.get(col);
        dst.set(prefix + "." + col, v);
        dst.set(col, v);
    }
}

// ========================================================
// STRING, DATE & SEQUENCE CODE HELPERS
// ========================================================

/// Converts ASCII characters to uppercase while leaving UTF-8 multibyte sequences intact.
inline std::string toUpperAscii(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return out;
}

/// Trims leading and trailing whitespace characters.
inline std::string trimWhitespace(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

/// Returns the current local date formatted as `YYYY-MM-DD`.
inline std::string getTodayDateStr() {
    std::time_t t = std::time(nullptr);
    std::tm tmVal{};
#if defined(_WIN32) || defined(_WIN64)
    localtime_s(&tmVal, &t);
#else
    localtime_r(&t, &tmVal);
#endif
    std::ostringstream oss;
    oss << std::setfill('0')
        << (tmVal.tm_year + 1900) << "-"
        << std::setw(2) << (tmVal.tm_mon + 1) << "-"
        << std::setw(2) << tmVal.tm_mday;
    return oss.str();
}

/// Formats a prefix with a zero-padded sequence number (e.g. `formatSeqCode("IN-PUR-", 12, 6)` -> `"IN-PUR-000012"`).
inline std::string formatSeqCode(const std::string& prefix, int seq, int width) {
    std::ostringstream oss;
    oss << prefix << std::setfill('0') << std::setw(width) << seq;
    return oss.str();
}

/**
 * @brief Finds the maximum numeric sequence among codes starting with `prefix`.
 * Used for `customer_code` (`"IN-"` / `"BS-"`), where no single lookup row stores `next_code_no`.
 */
inline int extractMaxSequence(const Table* tbl, const std::string& col, const std::string& prefix) {
    if (!tbl) return 0;
    const size_t numOffset = prefix.size();
    int maxSeq = 0;
    for (const Record& r : tbl->view()) {
        std::string code = getStr(r, col);
        if (code.rfind(prefix, 0) == 0 && code.length() > numOffset) {
            try {
                int seq = std::stoi(code.substr(numOffset));
                if (seq > maxSeq) maxSeq = seq;
            } catch (...) {}
        }
    }
    return maxSeq;
}

/**
 * @brief Reads a lookup row's PK, short code, and `next_code_no` without mutating the DB.
 * Matches `typeCol == typeVal` first, then falls back to `codeCol == typeVal` so short aliases
 * like `"PUR"`, `"ADJ"`, or `"DMG"` are also accepted.
 */
inline bool peekNextCodeInfo(
    Database* db,
    const std::string& lookupTblName,
    const std::string& typeCol,
    const std::string& typeVal,
    const std::string& codeCol,
    int& outRowId,
    std::string& outShortCode,
    int& outSeq
) {
    outRowId = 0;
    outShortCode.clear();
    outSeq = 1;
    const Table* tbl = db ? db->getTable(lookupTblName) : nullptr;
    if (!tbl) return false;

    const std::string pkCol = tbl->getPrimaryKeyColumn();
    const Record* matched = nullptr;
    Record fallbackCopy;

    for (const auto& r : tbl->view()) {
        if (getStr(r, typeCol) == typeVal) {
            fallbackCopy = r;
            matched = &fallbackCopy;
            break;
        }
        if (!codeCol.empty() && getStr(r, codeCol) == typeVal && !matched) {
            fallbackCopy = r;
            matched = &fallbackCopy;
        }
    }
    if (!matched) return false;

    outRowId = getInt(*matched, pkCol, 0);
    outShortCode = (!codeCol.empty() && !getStr(*matched, codeCol).empty()) ? getStr(*matched, codeCol) : typeVal;
    outSeq = std::max(1, getInt(*matched, "next_code_no", 1));
    return true;
}

/**
 * @brief Starts at `startSeq` and advances until `fullPrefix + zeroPad(seq, 6)` is unused.
 * Takes O(1) (one Hash lookup) when `next_code_no` is synced, and stays collision-proof if stale.
 */
inline int resolveNextUniqueSeq(
    const Table* targetTbl,
    const std::string& targetCodeCol,
    const std::string& fullPrefix,
    int startSeq
) {
    int seq = std::max(1, startSeq);
    if (!targetTbl) return seq;
    while (targetTbl->contains(targetCodeCol, Value(formatSeqCode(fullPrefix, seq, 6)))) {
        ++seq;
    }
    return seq;
}

/// Previews the next formatted code from a master lookup table without incrementing `next_code_no`.
inline std::string previewNextCode(
    Database* db,
    const std::string& lookupTblName,
    const std::string& typeCol,
    const std::string& typeVal,
    const std::string& codeCol,
    const std::string& targetTblName,
    const std::string& targetCodeCol,
    const std::string& outerPrefix,
    const std::string& fallbackShortCode
) {
    int rowId = 0;
    std::string shortCode;
    int startSeq = 1;
    if (!peekNextCodeInfo(db, lookupTblName, typeCol, typeVal, codeCol, rowId, shortCode, startSeq)) {
        shortCode = fallbackShortCode;
    }
    std::string fullPrefix = outerPrefix + shortCode + "-";
    int seq = resolveNextUniqueSeq(db ? db->getTable(targetTblName) : nullptr, targetCodeCol, fullPrefix, startSeq);
    return formatSeqCode(fullPrefix, seq, 6);
}

/**
 * @brief Allocates the next formatted code from a master lookup table and bumps `next_code_no = seq + 1`.
 * @note Must be called inside the caller's active `TxGuard` so rollback reverts `next_code_no`.
 */
inline OperationResult consumeNextCode(
    Database* db,
    const std::string& lookupTblName,
    const std::string& typeCol,
    const std::string& typeVal,
    const std::string& codeCol,
    const std::string& targetTblName,
    const std::string& targetCodeCol,
    const std::string& outerPrefix,
    const std::string& fallbackShortCode,
    std::string& outCode
) {
    outCode.clear();
    int rowId = 0;
    std::string shortCode;
    int startSeq = 1;
    bool found = peekNextCodeInfo(db, lookupTblName, typeCol, typeVal, codeCol, rowId, shortCode, startSeq);
    if (!found) shortCode = fallbackShortCode;

    std::string fullPrefix = outerPrefix + shortCode + "-";
    int seq = resolveNextUniqueSeq(db ? db->getTable(targetTblName) : nullptr, targetCodeCol, fullPrefix, startSeq);
    outCode = formatSeqCode(fullPrefix, seq, 6);

    if (found && rowId > 0) {
        Record upd;
        upd.set("next_code_no", seq + 1);
        OperationResult rUp = db->update(lookupTblName, rowId, upd);
        if (!rUp) return rUp;
    }
    return OperationResult{true, "", 0};
}

// ========================================================
// SCHEMA & DOMAIN HELPERS
// ========================================================

/// Maps a category name (`CPU`, `GPU`, etc.) to its hardware spec table name (`cpu`, `gpu`, etc.).
inline std::string getSpecTableName(const std::string& categoryName) {
    std::string up = toUpperAscii(categoryName);
    if (up == "CPU") return "cpu";
    if (up == "GPU") return "gpu";
    if (up == "MAINBOARD") return "mainboard";
    if (up == "RAM") return "ram";
    if (up == "SSD") return "ssd";
    if (up == "PSU") return "psu";
    if (up == "COOLING") return "cooling";
    if (up == "CASE") return "case";
    return "";
}

/// Extracts inbound transaction ID from `inbound_transaction_id` or legacy alias `inbound_id`.
inline int getInboundTxnId(const Record& r) {
    int id = getInt(r, "inbound_transaction_id", -1);
    return (id >= 0) ? id : getInt(r, "inbound_id", -1);
}

/**
 * @brief Extracts outbound transaction ID as a `Value`.
 * Handles the existing schema/CSV PK typo (`outbound_trainsaction_id` on `outbound_transaction`)
 * while falling back to `outbound_transaction_id` (child tables) and `outbound_id`.
 */
inline Value getOutboundTxnIdVal(const Record& r) {
    // Handle schema PK typo: outbound_transaction uses "outbound_trainsaction_id"
    if (r.has("outbound_trainsaction_id")) return r.get("outbound_trainsaction_id");
    if (r.has("outbound_transaction_id")) return r.get("outbound_transaction_id");
    if (r.has("outbound_id")) return r.get("outbound_id");
    return Value{};
}

/// Extracts outbound transaction ID as `int` (returns -1 if missing or not an integer).
inline int getOutboundTxnId(const Record& r) {
    Value v = getOutboundTxnIdVal(r);
    return std::holds_alternative<int>(v) ? std::get<int>(v) : -1;
}

/**
 * @brief Reverse-looks up the auto-increment primary key (ID) of a record using a unique column
 *        (e.g. `product_code`, `inbound_code`, `serial`) right after `insertRecord`.
 * Returns `0` if not found. Defaults to `tbl->getPrimaryKeyColumn()` when `pkCol` is empty.
 */
inline int findIdByUniqueCol(const Table* tbl, const std::string& matchCol, const Value& matchVal, const std::string& pkCol = "") {
    if (!tbl) return 0;
    std::string resolvedPk = pkCol.empty() ? tbl->getPrimaryKeyColumn() : pkCol;
    for (const auto& r : tbl->view(matchCol, matchVal)) {
        if (!resolvedPk.empty() && r.has(resolvedPk) && std::holds_alternative<int>(r.get(resolvedPk))) {
            return std::get<int>(r.get(resolvedPk));
        }
        int otId = getOutboundTxnId(r);
        if (otId >= 0) return otId;
    }
    return 0;
}

/// Returns `product_code` for error messages, falling back to `"ID <pid>"` or `"<pid>"`.
inline std::string getProductCodeLabel(Database* db, int pid, bool idPrefixFallback = true) {
    if (db && pid > 0) {
        const Table* prodTbl = db->getTable("product");
        if (prodTbl) {
            std::string code = getStr(prodTbl->getRecordById(pid), "product_code");
            if (!code.empty()) return code;
        }
    }
    return idPrefixFallback ? ("ID " + std::to_string(pid)) : std::to_string(pid);
}

// ========================================================
// STATUS PREDICATES
// ========================================================

/// Returns true for internal warehouse unit statuses (`AVAILABLE`, `WARRANTY`, `SCRAPPED`).
inline bool isInternalUnitStatus(const std::string& st) {
    return st == "AVAILABLE" || st == "WARRANTY" || st == "SCRAPPED";
}

/// Returns true for completed statuses (`COMPLETED` or lowercase `completed`).
inline bool isCompletedStatus(const std::string& st) {
    return st == "COMPLETED" || st == "completed";
}

/// Returns true for cancelled statuses (`CANCELLED` or lowercase `cancelled`).
inline bool isCancelledStatus(const std::string& st) {
    return st == "CANCELLED" || st == "cancelled";
}

/// Returns true for terminal/locked statuses (`COMPLETED` or `CANCELLED`).
inline bool isTerminalStatus(const std::string& st) {
    return isCompletedStatus(st) || isCancelledStatus(st);
}

// ========================================================
// PRODUCT STOCK BUCKET HELPERS
// ========================================================

/**
 * @brief Bundles the three warehouse stock counters on `product`
 *        (`AVAILABLE`, `WARRANTY`, `SCRAPPED`) with non-negative updates.
 */
struct ProductStock {
    int avail = 0;
    int warr = 0;
    int scrap = 0;

    /// Total in-warehouse quantity (excludes `OUT`).
    int total() const { return avail + warr + scrap; }

    /// Adds `delta` to the matching status bucket, clamped to >= 0.
    void add(const std::string& st, int delta) {
        if (st == "AVAILABLE") avail = std::max(0, avail + delta);
        else if (st == "WARRANTY") warr = std::max(0, warr + delta);
        else if (st == "SCRAPPED") scrap = std::max(0, scrap + delta);
    }

    /// Builds a `Record` containing the three counter fields for `db->update("product", ...)`.
    Record toUpdateRecord() const {
        Record r;
        r.set("available_quantity", avail);
        r.set("warranty_quantity", warr);
        r.set("scrapped_quantity", scrap);
        return r;
    }
};

/// Reads the three stock counters from a product record (zeros if `pRec == nullptr`).
inline ProductStock readProductStock(const Record* pRec) {
    ProductStock s;
    if (pRec) {
        s.avail = getInt(*pRec, "available_quantity", 0);
        s.warr = getInt(*pRec, "warranty_quantity", 0);
        s.scrap = getInt(*pRec, "scrapped_quantity", 0);
    }
    return s;
}

/// Moves `count` units of `productId` from bucket `fromSt` to `toSt` and updates `product`.
inline OperationResult shiftProductStock(
    Database* db,
    int productId,
    const std::string& fromSt,
    const std::string& toSt,
    int count
) {
    const Table* prodTbl = db ? db->getTable("product") : nullptr;
    const Record* pRec = prodTbl ? prodTbl->getRecordById(productId) : nullptr;
    if (!pRec) return OperationResult{true, "", 0};
    ProductStock stock = readProductStock(pRec);
    stock.add(fromSt, -count);
    stock.add(toSt, count);
    return db->update("product", productId, stock.toUpdateRecord());
}

// ========================================================
// SHARED BUSINESS RULE HELPERS
// ========================================================

/**
 * @brief Enforces Stock Freeze (Rule 5.1.3) for a list of products.
 * Returns a failure result if any product belongs to an open (`PENDING`/`PROCESSING`) check.
 */
inline OperationResult checkStockFreeze(
    Database* db,
    const Vector<int>& productIds,
    const std::string& actionMsg
) {
    int conflictPid = 0;
    std::string activeCheckCode = user_query::find_active_inventory_check_for_products(db, productIds, conflictPid);
    if (!activeCheckCode.empty()) {
        return OperationResult{
            false,
            "Sản phẩm [" + getProductCodeLabel(db, conflictPid) + "] đang thuộc đợt kiểm kê [" +
                activeCheckCode + "] chưa kết thúc. " + actionMsg,
            0
        };
    }
    return OperationResult{true, "", 0};
}

/// Enforces Stock Freeze (Rule 5.1.3) for a single product.
inline OperationResult checkStockFreezeSingle(
    Database* db,
    int productId,
    const std::string& actionMsg
) {
    std::string activeCheckCode = user_query::find_active_inventory_check_for_product(db, productId);
    if (!activeCheckCode.empty()) {
        return OperationResult{
            false,
            "Sản phẩm [" + getProductCodeLabel(db, productId) + "] đang thuộc đợt kiểm kê [" +
                activeCheckCode + "] chưa kết thúc. " + actionMsg,
            0
        };
    }
    return OperationResult{true, "", 0};
}

/**
 * @brief Validates a referenced inventory check code (`source_code`) and product scope (Rule 5.4).
 * - Verifies `checkCode` exists in `inventory_check`.
 * - When `requireCompleted == true`, requires the check status to be `COMPLETED`.
 * - When `uniqueInTable` is non-empty, ensures no record in that table already uses `source_code == checkCode`.
 * - Verifies every ID in `productIds` exists in `inventory_check_quantity` for that check.
 */
inline OperationResult validateCheckProductScope(
    Database* db,
    const std::string& checkCode,
    const Vector<int>& productIds,
    bool requireCompleted = false,
    const std::string& uniqueInTable = "",
    const std::string& docLabelVi = ""
) {
    const Table* chkTbl = db ? db->getTable("inventory_check") : nullptr;
    if (!chkTbl) return OperationResult{false, "Dữ liệu kiểm kê kho không khả dụng.", 0};

    TableView chkRecs = chkTbl->view("check_code", Value(checkCode));
    if (chkRecs.empty()) {
        return OperationResult{false, "Mã đợt kiểm kho '" + checkCode + "' không tồn tại trong hệ thống.", 0};
    }

    const Record& chkRec = *chkRecs.begin();
    if (requireCompleted && getStr(chkRec, "status") != "COMPLETED") {
        return OperationResult{
            false,
            "Chỉ được tạo " + docLabelVi + " sau khi đợt kiểm kho [" + checkCode + "] đã hoàn thành.",
            0
        };
    }

    if (!uniqueInTable.empty()) {
        const Table* targetTbl = db->getTable(uniqueInTable);
        if (targetTbl && !targetTbl->view("source_code", Value(checkCode)).empty()) {
            return OperationResult{
                false,
                "Đợt kiểm kho [" + checkCode + "] đã được tạo " + docLabelVi + " trước đó.",
                0
            };
        }
    }

    const Table* cqTbl = db->getTable("inventory_check_quantity");
    if (cqTbl) {
        int chkId = getInt(chkRec, "check_id", 0);
        HashMap<int, bool> allowedPids;
        for (const auto& cq : cqTbl->view("check_id", Value(chkId))) {
            int pid = getInt(cq, "product_id", -1);
            if (pid > 0) allowedPids[pid] = true;
        }
        for (size_t i = 0; i < productIds.size(); ++i) {
            if (!allowedPids.contains(productIds[i])) {
                return OperationResult{
                    false,
                    "Sản phẩm [" + getProductCodeLabel(db, productIds[i]) +
                        "] không thuộc phạm vi đợt kiểm kho " + checkCode + ".",
                    0
                };
            }
        }
    }

    return OperationResult{true, "", 0};
}

/// Inserts an immutable unit status transition entry into `status_history`.
inline OperationResult logStatusHistory(
    Database* db,
    int unitId,
    const Value& oldStatus,
    const std::string& currStatus,
    int txId,
    const std::string& type,
    const std::string& dateStr = ""
) {
    Record hRec;
    hRec.set("unit_id", unitId);
    hRec.set("old_status", oldStatus);
    hRec.set("curr_status", currStatus);
    hRec.set("transaction", txId);
    hRec.set("type", type);
    if (!dateStr.empty()) hRec.set("date", dateStr);
    return db->insertRecord("status_history", hRec);
}

/**
 * @brief Creates an `ADJUSTMENT_IN` or `ADJUSTMENT_OUT` order skeleton: order header,
 *        order detail lines, single logistics batch (`-D01`/`-S01`), and batch detail lines.
 * @note Must be called inside an already-open transaction (managed by caller's `TxGuard`).
 *       Shared by `UserCreate::createAndReceiveAdjustmentInbound` and
 *       `UserUpdate::createAndDispatchAdjustmentOutbound`.
 * @param outLogisticsId Outputs the created `delivery_id` or `shipment_id`.
 * @param outOrderCode Outputs the generated order code (`IN-ADJ-xxxxxx` or `OUT-ADJ-xxxxxx`).
 */
inline OperationResult createAdjustmentOrderSkeleton(
    Database* db,
    bool isInbound,
    const std::string& checkCode,
    const std::string& orderDate,
    const Vector<int>& orderedPids,
    const HashMap<int, int>& qtyByPid,
    const std::string& note,
    int& outLogisticsId,
    std::string& outOrderCode
) {
    outLogisticsId = 0;
    outOrderCode.clear();

    const char* orderTblName = isInbound ? "inbound_transaction" : "outbound_transaction";
    const char* orderDetTblName = isInbound ? "inbound_detail" : "outbound_detail";
    const char* orderCodeCol = isInbound ? "inbound_code" : "outbound_code";
    const char* orderFkCol = isInbound ? "inbound_transaction_id" : "outbound_transaction_id";
    const char* orderType = isInbound ? "ADJUSTMENT_IN" : "ADJUSTMENT_OUT";
    const char* nextNoCol = isInbound ? "next_delivery_no" : "next_ship_no";
    const char* logTblName = isInbound ? "delivery" : "shipment";
    const char* logCodeCol = isInbound ? "delivery_code" : "shipment_code";
    const char* logDateCol = isInbound ? "delivery_at" : "ship_at";
    const char* logSuffix = isInbound ? "-D01" : "-S01";
    const char* logDetTblName = isInbound ? "delivery_detail" : "shipment_detail";
    const char* logFkCol = isInbound ? "delivery_id" : "shipment_id";
    const char* logPkCol = isInbound ? "delivery_id" : "shipment_id";

    const Table* orderTbl = db->getTable(orderTblName);
    const Table* logTbl = db->getTable(logTblName);
    if (!orderTbl || !logTbl) {
        return OperationResult{false, "Dữ liệu đơn điều chỉnh không đầy đủ.", 0};
    }

    OperationResult codeRes = consumeNextCode(
        db,
        isInbound ? "inbound_type" : "outbound_type",
        "type", orderType, "code",
        orderTblName, orderCodeCol,
        isInbound ? "IN-" : "OUT-", "ADJ",
        outOrderCode
    );
    if (!codeRes) return codeRes;
    std::string logCode = outOrderCode + logSuffix;

    Record orderRec;
    orderRec.set(orderCodeCol, outOrderCode);
    orderRec.set("customer_id", Value{});
    orderRec.set("source_code", checkCode);
    orderRec.set("order_at", orderDate);
    orderRec.set("type", std::string(orderType));
    orderRec.set("status", std::string("PENDING"));
    orderRec.set(nextNoCol, 2);
    orderRec.set("note", note);

    OperationResult r1 = db->insertRecord(orderTblName, orderRec);
    if (!r1) return r1;

    int orderId = findIdByUniqueCol(orderTbl, orderCodeCol, Value(outOrderCode), isInbound ? "inbound_transaction_id" : "");
    if (orderId <= 0) {
        return OperationResult{false, isInbound ? "Không thể truy xuất ID đơn nhập điều chỉnh vừa tạo." : "Không thể truy xuất ID đơn xuất điều chỉnh vừa tạo.", 0};
    }

    for (size_t i = 0; i < orderedPids.size(); ++i) {
        int pid = orderedPids[i];
        Record det;
        det.set(orderFkCol, orderId);
        det.set("product_id", pid);
        det.set("ordered_quantity", qtyByPid.contains(pid) ? qtyByPid.get(pid) : 0);
        det.set("actual_quantity", 0);
        OperationResult rd = db->insertRecord(orderDetTblName, det);
        if (!rd) return rd;
    }

    Record logRec;
    logRec.set(logCodeCol, logCode);
    logRec.set(orderFkCol, orderId);
    logRec.set("expected_at", orderDate);
    logRec.set(logDateCol, Value{});
    logRec.set("status", std::string("PENDING"));

    OperationResult r2 = db->insertRecord(logTblName, logRec);
    if (!r2) return r2;

    outLogisticsId = findIdByUniqueCol(logTbl, logCodeCol, Value(logCode), logPkCol);
    if (outLogisticsId <= 0) {
        return OperationResult{false, isInbound ? "Không thể truy xuất ID đợt nhận hàng vừa tạo." : "Không thể truy xuất ID đợt xuất hàng vừa tạo.", 0};
    }

    for (size_t i = 0; i < orderedPids.size(); ++i) {
        int pid = orderedPids[i];
        Record lDet;
        lDet.set(logFkCol, outLogisticsId);
        lDet.set("product_id", pid);
        lDet.set("received_quantity", qtyByPid.contains(pid) ? qtyByPid.get(pid) : 0);
        lDet.set("actual_quantity", 0);
        OperationResult rld = db->insertRecord(logDetTblName, lDet);
        if (!rld) return rld;
    }

    return OperationResult{true, "", 0};
}

} // namespace user_internal

#endif // USER_COMMON_H

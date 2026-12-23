#ifndef USER_COMMON_H
#define USER_COMMON_H

/**
 * @file UserCommon.h
 * @brief Shared internal helpers (`namespace user_internal`) for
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
 * @brief Manages transaction lifetime via RAII.
 * Rolls back automatically in `~TxGuard()` if `commit()` was not called.
 * Pass `shouldManage = false` when already inside an outer transaction.
 */
struct TxGuard {
    Database* db = nullptr;
    bool manage = false;
    bool active = false;

    TxGuard(Database* database, bool shouldManage = true)
        : db(database), manage(shouldManage), active(false) {}
    TxGuard(const TxGuard&) = delete;
    TxGuard& operator=(const TxGuard&) = delete;

    bool begin() {
        if (!manage) return true;
        if (!db || !db->beginTransaction()) return false;
        active = true;
        return true;
    }

    void commit() {
        if (active && db) { db->commit(); active = false; }
    }

    void rollback() {
        if (active && db) { db->rollback(); active = false; }
    }

    ~TxGuard() { rollback(); }
};

// ========================================================
// SAFE RECORD ACCESSORS & WRITERS
// ========================================================

/// Safely reads an `int` column (accepts `double` via cast).
inline int getInt(const Record& r, const std::string& col, int def = 0) {
    if (!r.has(col)) return def;
    const Value& v = r.get(col);
    if (std::holds_alternative<int>(v)) return std::get<int>(v);
    if (std::holds_alternative<double>(v)) return static_cast<int>(std::get<double>(v));
    return def;
}
inline int getInt(const Record* r, const std::string& col, int def = 0) {
    return r ? getInt(*r, col, def) : def;
}

/// Reads a column only if it holds `std::string`.
inline std::string getStr(const Record& r, const std::string& col, const std::string& def = "") {
    if (!r.has(col)) return def;
    const Value& v = r.get(col);
    return std::holds_alternative<std::string>(v) ? std::get<std::string>(v) : def;
}
inline std::string getStr(const Record* r, const std::string& col, const std::string& def = "") {
    return r ? getStr(*r, col, def) : def;
}

/// Converts any non-NULL Value to string via `valueToString`.
inline std::string getValStr(const Record& r, const std::string& col, const std::string& def = "") {
    if (!r.has(col)) return def;
    const Value& v = r.get(col);
    return std::holds_alternative<std::monostate>(v) ? def : valueToString(v);
}

/// Safely reads a `bool` column.
inline bool getBool(const Record& r, const std::string& col, bool def = false) {
    if (!r.has(col)) return def;
    const Value& v = r.get(col);
    return std::holds_alternative<bool>(v) ? std::get<bool>(v) : def;
}
inline bool getBool(const Record* r, const std::string& col, bool def = false) {
    return r ? getBool(*r, col, def) : def;
}

/// Converts an empty string to SQL NULL (`Value{}`).
inline Value nullableStr(const std::string& s) {
    return s.empty() ? Value{} : Value(s);
}

/// Copies `src[srcKey]` into `dst[dstKey]` if present.
inline void copyCol(Record& dst, const std::string& dstKey, const Record& src, const std::string& srcKey) {
    if (src.has(srcKey)) dst.set(dstKey, src.get(srcKey));
}

/// Writes both `prefix.col` and `col` into `dst` (for qualified/unqualified query keys).
inline void copyDual(Record& dst, const std::string& prefix, const Record& src, const std::string& col) {
    if (src.has(col)) {
        const Value& v = src.get(col);
        dst.set(prefix + "." + col, v);
        dst.set(col, v);
    }
}

// ========================================================
// STRING, DATE & CODE SEQUENCE HELPERS
// ========================================================

/// Uppercases ASCII characters while leaving UTF-8 sequences intact.
inline std::string toUpperAscii(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

/// Trims leading and trailing whitespace.
inline std::string trimWhitespace(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

/// Returns the current local date as `YYYY-MM-DD`.
inline std::string getTodayDateStr() {
    std::time_t t = std::time(nullptr);
    std::tm tmVal{};
#if defined(_WIN32) || defined(_WIN64)
    localtime_s(&tmVal, &t);
#else
    localtime_r(&t, &tmVal);
#endif
    std::ostringstream oss;
    oss << std::setfill('0') << (tmVal.tm_year + 1900) << "-"
        << std::setw(2) << (tmVal.tm_mon + 1) << "-"
        << std::setw(2) << tmVal.tm_mday;
    return oss.str();
}

/// Formats `prefix` followed by a zero-padded sequence number (e.g. `"IN-PUR-000012"`).
inline std::string formatSeqCode(const std::string& prefix, int seq, int width) {
    std::ostringstream oss;
    oss << prefix << std::setfill('0') << std::setw(width) << seq;
    return oss.str();
}

/// Finds the maximum numeric sequence among codes starting with `prefix` (used for `customer_code`).
inline int extractMaxSequence(const Table* tbl, const std::string& col, const std::string& prefix) {
    if (!tbl) return 0;
    const size_t offset = prefix.size();
    int maxSeq = 0;
    for (const Record& r : tbl->view()) {
        std::string code = getStr(r, col);
        if (code.rfind(prefix, 0) == 0 && code.length() > offset) {
            try { maxSeq = std::max(maxSeq, std::stoi(code.substr(offset))); } catch (...) {}
        }
    }
    return maxSeq;
}

/**
 * @brief Allocates (or previews) the next unique 6-digit code from a lookup table's `next_code_no`.
 * Matches `typeCol == typeVal` first, then falls back to `codeCol == typeVal` for short aliases.
 * When `consume == true`, updates `next_code_no = seq + 1` (call inside an active `TxGuard`).
 */
inline OperationResult allocateCode(
    Database* db,
    const std::string& lookupTblName,
    const std::string& typeCol,
    const std::string& typeVal,
    const std::string& codeCol,
    const std::string& targetTblName,
    const std::string& targetCodeCol,
    const std::string& outerPrefix,
    const std::string& fallbackShortCode,
    std::string& outCode,
    bool consume
) {
    outCode.clear();
    int rowId = 0;
    int seq = 1;
    std::string shortCode = fallbackShortCode;
    bool found = false;

    if (const Table* lookupTbl = db ? db->getTable(lookupTblName) : nullptr) {
        const std::string pkCol = lookupTbl->getPrimaryKeyColumn();
        Record matched;
        for (const auto& r : lookupTbl->view()) {
            if (getStr(r, typeCol) == typeVal) {
                matched = r; found = true; break;
            }
            if (!codeCol.empty() && getStr(r, codeCol) == typeVal && !found) {
                matched = r; found = true;
            }
        }
        if (found) {
            rowId = getInt(matched, pkCol, 0);
            if (!codeCol.empty() && !getStr(matched, codeCol).empty()) shortCode = getStr(matched, codeCol);
            else shortCode = typeVal;
            seq = std::max(1, getInt(matched, "next_code_no", 1));
        }
    }

    const std::string fullPrefix = outerPrefix + shortCode + "-";
    if (const Table* targetTbl = db ? db->getTable(targetTblName) : nullptr) {
        while (targetTbl->contains(targetCodeCol, Value(formatSeqCode(fullPrefix, seq, 6)))) {
            ++seq;
        }
    }
    outCode = formatSeqCode(fullPrefix, seq, 6);

    if (consume && found && rowId > 0) {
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

/// Maps a category name (`CPU`, `GPU`, ...) to its spec table name (`cpu`, `gpu`, ...).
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

/// Extracts inbound transaction ID (`inbound_transaction_id` or `inbound_id`).
inline int getInboundTxnId(const Record& r) {
    int id = getInt(r, "inbound_transaction_id", -1);
    return (id >= 0) ? id : getInt(r, "inbound_id", -1);
}

/// Extracts outbound transaction ID as `Value` (handles PK typo `outbound_trainsaction_id`).
inline Value getOutboundTxnIdVal(const Record& r) {
    if (r.has("outbound_trainsaction_id")) return r.get("outbound_trainsaction_id");
    if (r.has("outbound_transaction_id")) return r.get("outbound_transaction_id");
    if (r.has("outbound_id")) return r.get("outbound_id");
    return Value{};
}

/// Extracts outbound transaction ID as `int` (-1 if missing).
inline int getOutboundTxnId(const Record& r) {
    Value v = getOutboundTxnIdVal(r);
    return std::holds_alternative<int>(v) ? std::get<int>(v) : -1;
}

/// Returns `outCol` (or the table's PK if `outCol` is empty) from the first row matching `matchCol == matchVal`.
inline Value findFirstValue(const Table* tbl, const std::string& matchCol, const Value& matchVal, const std::string& outCol = "") {
    if (!tbl) return Value{};
    const std::string col = outCol.empty() ? tbl->getPrimaryKeyColumn() : outCol;
    for (const auto& r : tbl->view(matchCol, matchVal)) {
        if (!col.empty() && r.has(col)) return r.get(col);
        if (outCol.empty()) return getOutboundTxnIdVal(r);
        return Value{};
    }
    return Value{};
}

/// Reverse-looks up the auto-increment PK right after `insertRecord` using a unique column (returns 0 if missing).
inline int findIdByUniqueCol(const Table* tbl, const std::string& matchCol, const Value& matchVal, const std::string& pkCol = "") {
    Value v = findFirstValue(tbl, matchCol, matchVal, pkCol);
    if (std::holds_alternative<int>(v)) return std::get<int>(v);
    if (!pkCol.empty() && tbl) {
        Value fallback = findFirstValue(tbl, matchCol, matchVal, "");
        if (std::holds_alternative<int>(fallback)) return std::get<int>(fallback);
    }
    return 0;
}

/// Returns `product_code` for error messages, falling back to `"ID <pid>"`.
inline std::string getProductCodeLabel(Database* db, int pid) {
    if (db && pid > 0) {
        if (const Table* prodTbl = db->getTable("product")) {
            std::string code = getStr(prodTbl->getRecordById(pid), "product_code");
            if (!code.empty()) return code;
        }
    }
    return "ID " + std::to_string(pid);
}

// ========================================================
// STATUS PREDICATES
// ========================================================

inline bool isInternalUnitStatus(const std::string& st) {
    return st == "AVAILABLE" || st == "WARRANTY" || st == "SCRAPPED";
}
inline bool isCompletedStatus(const std::string& st) { return st == "COMPLETED"; }
inline bool isCancelledStatus(const std::string& st) { return st == "CANCELLED"; }
inline bool isTerminalStatus(const std::string& st) { return isCompletedStatus(st) || isCancelledStatus(st); }

// ========================================================
// PRODUCT STOCK BUCKET HELPERS
// ========================================================

/// Bundles the three in-warehouse stock counters on `product` with non-negative updates.
struct ProductStock {
    int avail = 0;
    int warr = 0;
    int scrap = 0;

    int total() const { return avail + warr + scrap; }

    void add(const std::string& st, int delta) {
        if (st == "AVAILABLE") avail = std::max(0, avail + delta);
        else if (st == "WARRANTY") warr = std::max(0, warr + delta);
        else if (st == "SCRAPPED") scrap = std::max(0, scrap + delta);
    }

    Record toUpdateRecord() const {
        Record r;
        r.set("available_quantity", avail);
        r.set("warranty_quantity", warr);
        r.set("scrapped_quantity", scrap);
        return r;
    }
};

inline ProductStock readProductStock(const Record* pRec) {
    return pRec ? ProductStock{
        getInt(*pRec, "available_quantity", 0),
        getInt(*pRec, "warranty_quantity", 0),
        getInt(*pRec, "scrapped_quantity", 0)
    } : ProductStock{};
}

/// Shifts `count` units of `productId` from `fromSt` to `toSt` on `product`.
inline OperationResult shiftProductStock(
    Database* db, int productId, const std::string& fromSt, const std::string& toSt, int count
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

/// Enforces Stock Freeze (Rule 5.1.3) for one or more products in open (`PENDING`/`PROCESSING`) checks.
inline OperationResult checkStockFreeze(Database* db, const Vector<int>& productIds, const std::string& actionMsg) {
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

inline OperationResult checkStockFreeze(Database* db, int productId, const std::string& actionMsg) {
    Vector<int> ids;
    ids.push_back(productId);
    return checkStockFreeze(db, ids, actionMsg);
}

/**
 * @brief Validates a referenced `check_code` (`source_code`) and audited product scope (Rule 5.4).
 * Optionally enforces `status == COMPLETED` and uniqueness in `uniqueInTable`.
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
        return OperationResult{false, "Chỉ được tạo " + docLabelVi + " sau khi đợt kiểm kho [" + checkCode + "] đã hoàn thành.", 0};
    }
    if (!uniqueInTable.empty()) {
        const Table* targetTbl = db->getTable(uniqueInTable);
        if (targetTbl && !targetTbl->view("source_code", Value(checkCode)).empty()) {
            return OperationResult{false, "Đợt kiểm kho [" + checkCode + "] đã được tạo " + docLabelVi + " trước đó.", 0};
        }
    }

    if (const Table* cqTbl = db->getTable("inventory_check_quantity")) {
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
                    "Sản phẩm [" + getProductCodeLabel(db, productIds[i]) + "] không thuộc phạm vi đợt kiểm kho " + checkCode + ".",
                    0
                };
            }
        }
    }
    return OperationResult{true, "", 0};
}

/// Inserts an immutable unit status transition entry into `status_history`.
inline OperationResult logStatusHistory(
    Database* db, int unitId, const Value& oldStatus, const std::string& currStatus,
    int txId, const std::string& type, const std::string& dateStr = ""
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
 * @brief Creates an `ADJUSTMENT_IN` / `ADJUSTMENT_OUT` order header, detail lines,
 *        single logistics batch (`-D01`/`-S01`), and batch details inside an open `TxGuard`.
 */
inline OperationResult createAdjustmentOrderSkeleton(
    Database* db, bool isInbound, const std::string& checkCode, const std::string& orderDate,
    const Vector<int>& orderedPids, const HashMap<int, int>& qtyByPid, const std::string& note,
    int& outLogisticsId, std::string& outOrderCode
) {
    struct AdjMeta {
        const char *orderTbl, *orderDetTbl, *orderCodeCol, *orderFkCol, *orderType, *typeTbl, *prefix, *nextNoCol;
        const char *logTbl, *logCodeCol, *logDateCol, *logSuffix, *logDetTbl, *logFkCol;
    };
    const AdjMeta m = isInbound
        ? AdjMeta{"inbound_transaction", "inbound_detail", "inbound_code", "inbound_transaction_id",
                  "ADJUSTMENT_IN", "inbound_type", "IN-", "next_delivery_no",
                  "delivery", "delivery_code", "delivery_at", "-D01", "delivery_detail", "delivery_id"}
        : AdjMeta{"outbound_transaction", "outbound_detail", "outbound_code", "outbound_transaction_id",
                  "ADJUSTMENT_OUT", "outbound_type", "OUT-", "next_ship_no",
                  "shipment", "shipment_code", "ship_at", "-S01", "shipment_detail", "shipment_id"};

    outLogisticsId = 0;
    outOrderCode.clear();
    const Table* orderTbl = db->getTable(m.orderTbl);
    const Table* logTbl = db->getTable(m.logTbl);
    if (!orderTbl || !logTbl) return OperationResult{false, "Dữ liệu đơn điều chỉnh không đầy đủ.", 0};

    OperationResult codeRes = allocateCode(
        db, m.typeTbl, "type", m.orderType, "code", m.orderTbl, m.orderCodeCol, m.prefix, "ADJ", outOrderCode, true
    );
    if (!codeRes) return codeRes;

    Record orderRec;
    orderRec.set(m.orderCodeCol, outOrderCode);
    orderRec.set("customer_id", Value{});
    orderRec.set("source_code", checkCode);
    orderRec.set("order_at", orderDate);
    orderRec.set("type", std::string(m.orderType));
    orderRec.set("status", std::string("PENDING"));
    orderRec.set(m.nextNoCol, 2);
    orderRec.set("note", note);
    if (OperationResult r1 = db->insertRecord(m.orderTbl, orderRec); !r1) return r1;

    int orderId = findIdByUniqueCol(orderTbl, m.orderCodeCol, Value(outOrderCode));
    if (orderId <= 0) {
        return OperationResult{false, isInbound ? "Không thể truy xuất ID đơn nhập điều chỉnh vừa tạo." : "Không thể truy xuất ID đơn xuất điều chỉnh vừa tạo.", 0};
    }

    auto insertDetails = [&](const char* tbl, const char* fkCol, int fkId, const char* qtyCol) -> OperationResult {
        for (size_t i = 0; i < orderedPids.size(); ++i) {
            int pid = orderedPids[i];
            Record d;
            d.set(fkCol, fkId);
            d.set("product_id", pid);
            d.set(qtyCol, qtyByPid.contains(pid) ? qtyByPid.get(pid) : 0);
            d.set("actual_quantity", 0);
            if (OperationResult r = db->insertRecord(tbl, d); !r) return r;
        }
        return OperationResult{true, "", 0};
    };
    if (OperationResult rd = insertDetails(m.orderDetTbl, m.orderFkCol, orderId, "ordered_quantity"); !rd) return rd;

    std::string logCode = outOrderCode + m.logSuffix;
    Record logRec;
    logRec.set(m.logCodeCol, logCode);
    logRec.set(m.orderFkCol, orderId);
    logRec.set("expected_at", orderDate);
    logRec.set(m.logDateCol, Value{});
    logRec.set("status", std::string("PENDING"));
    if (OperationResult r2 = db->insertRecord(m.logTbl, logRec); !r2) return r2;

    outLogisticsId = findIdByUniqueCol(logTbl, m.logCodeCol, Value(logCode));
    if (outLogisticsId <= 0) {
        return OperationResult{false, isInbound ? "Không thể truy xuất ID đợt nhận hàng vừa tạo." : "Không thể truy xuất ID đợt xuất hàng vừa tạo.", 0};
    }
    return insertDetails(m.logDetTbl, m.logFkCol, outLogisticsId, "received_quantity");
}

// Validates (and defaults when empty) the target status of a unit entering an inbound transaction.
// Enforces PUR (AVAILABLE/SCRAPPED), WRP/WCK (WARRANTY), CRT/ADJ (internal statuses), and forbids OUT.
inline OperationResult validateInboundTargetStatus(const std::string& inType, std::string& effTarget)
{
    const bool isPurch = (inType == "PURCHASING" || inType == "PUR");
    const bool isWrp = (inType == "WARRANTY_REPLACEMENT" || inType == "WRP");
    const bool isWck = (inType == "WARRANTY_CHECKING" || inType == "WCK");
    const bool isCrt = (inType == "CUSTOMER_RETURN" || inType == "CRT");
    const bool isAdj = (inType == "ADJUSTMENT_IN" || inType == "ADJ");

    if (effTarget.empty()) {
        effTarget = (isWrp || isWck) ? "WARRANTY" : "AVAILABLE";
    }
    if (isPurch && effTarget != "AVAILABLE" && effTarget != "SCRAPPED") {
        return OperationResult{false, "Đơn mua mới chỉ được nhận linh kiện với trạng thái 'Khả dụng' hoặc 'Lỗi/hỏng'.", 0};
    }
    if (isWrp && effTarget != "WARRANTY") {
        return OperationResult{false, "Đơn đổi bảo hành hãng chỉ được nhận linh kiện với trạng thái 'Bảo hành'.", 0};
    }
    if (isWck && effTarget != "WARRANTY") {
        return OperationResult{false, "Đơn nhận bảo hành chỉ được nhận linh kiện với trạng thái 'Bảo hành'.", 0};
    }
    if ((isCrt || isAdj) && !isInternalUnitStatus(effTarget)) {
        std::string label = isCrt ? "Đơn khách trả hàng" : "Đơn nhập điều chỉnh";
        return OperationResult{false, label + " chỉ được nhận linh kiện với trạng thái 'Khả dụng', 'Bảo hành' hoặc 'Lỗi/hỏng'.", 0};
    }
    if (effTarget == "OUT") {
        return OperationResult{false, "Trạng thái nhận của đơn nhập kho không được là 'Đã xuất'.", 0};
    }
    return OperationResult{true, "", 0};
}

} // namespace user_internal

#endif // USER_COMMON_H

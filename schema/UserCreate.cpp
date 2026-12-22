#include "UserCreate.h"
#include "UserCommon.h"
#include "UserQuery.h"
#include "SchemaLocalization.h"
#include <cctype>
#include <chrono>
#include <cstdio>
#include <random>
#include <sstream>

namespace user_create
{
    using user_internal::TxGuard;
    using user_internal::getBool;
    using user_internal::getInt;
    using user_internal::getStr;
    using user_internal::nullableStr;
    using user_internal::toUpperAscii;
    using user_internal::formatSeqCode;
    using user_internal::extractMaxSequence;
    using user_internal::extractMaxSuffixSequence;
    using user_internal::findIdByUniqueCol;
    using user_internal::getProductCodeLabel;
    using user_internal::isInternalUnitStatus;
    using user_internal::isCompletedStatus;
    using user_internal::ProductStock;
    using user_internal::readProductStock;
    using user_internal::checkStockFreeze;
    using user_internal::validateCheckProductScope;
    using user_internal::logStatusHistory;
    using user_internal::createAdjustmentOrderSkeleton;

    namespace {

        bool isColumnValueUnique(const Table* table, const std::string& colName, const std::string& val)
        {
            return !table || !table->contains(colName, Value(val));
        }

        int findCustomerIdByCode(const Table* custTable, const std::string& customerCode)
        {
            if (!custTable || customerCode.empty()) return -1;
            for (const auto& r : custTable->view("customer_code", Value(customerCode))) {
                return getInt(r, "customer_id", -1);
            }
            return -1;
        }

        OperationResult insertCustomerBase(
            Database* db,
            const std::string& prefix,
            const std::string& custType,
            const std::string& name,
            int& outCustId,
            std::string& outCustCode,
            int& outSeq
        ) {
            const Table* custTable = db->getTable("customer");
            outSeq = extractMaxSequence(custTable, "customer_code", prefix, prefix.size()) + 1;
            outCustCode = formatSeqCode(prefix, outSeq, 7);

            Record rCust;
            rCust.set("customer_code", outCustCode);
            rCust.set("name", name);
            rCust.set("type", custType);

            OperationResult resCust = db->insertRecord("customer", rCust);
            if (!resCust) {
                return OperationResult{false, "Lỗi khi lưu thông tin khách hàng: " + resCust.message, 0};
            }

            outCustId = findIdByUniqueCol(custTable, "customer_code", Value(outCustCode), "customer_id");
            return OperationResult{true, "", 1};
        }

        struct OrderSpec {
            bool isInbound;
            const char* txnTable;
            const char* detTable;
            const char* txnCodeCol;
            const char* txnFkCol;
            const char* txnPkCol;
            const char* txnPrefix;
            const char* nextNoCol;
            const char* logTable;
            const char* logCodeCol;
            const char* logDateCol;
            const char* logPkCol;
            const char* logDetTable;
            const char* logFkCol;
            const char* logTag;
            const char* adjTypeName;
            const char* orderNoun;
            const char* batchNoun;
            const char* batchAction;
            const char* partnerMissingMsg;
            const char* partnerNotFoundPrefix;
            const char* adjHasCustomerMsg;
            const char* adjNoSourceMsg;
            const char* emptyItemsMsg;
            const char* emptyBatchesMsg;
            const char* disallowedSoldMsg;
            const char* singleSuccessMsg;
            const char* multiSuccessMsg;
        };

        OrderSpec makeOrderSpec(bool isInbound)
        {
            if (isInbound) {
                return {
                    true, "inbound_transaction", "inbound_detail", "inbound_code",
                    "inbound_transaction_id", "inbound_transaction_id", "IN-", "next_delivery_no",
                    "delivery", "delivery_code", "delivery_at", "delivery_id",
                    "delivery_detail", "delivery_id", "-D", "ADJUSTMENT_IN",
                    "đơn nhập", "đợt giao", "nhận",
                    "Mã đối tác / nhà cung cấp không được để trống.",
                    "Không tìm thấy đối tác/khách hàng với mã: '",
                    "Đối với đơn nhập điều chỉnh, không được có khách hàng/đối tác.",
                    "Đơn nhập điều chỉnh bắt buộc phải có mã đợt kiểm kho tham chiếu hợp lệ.",
                    "Đơn nhập kho phải có ít nhất một mặt hàng.",
                    "Phải ấn định ít nhất một đợt nhận hàng.",
                    " đã ngừng kinh doanh, không thể nhập kho.",
                    "Tạo đơn nhập kho và đợt nhận hàng thành công! Mã: ",
                    "Tạo đơn nhập kho và các đợt nhận hàng thành công! Mã: "
                };
            }
            return {
                false, "outbound_transaction", "outbound_detail", "outbound_code",
                "outbound_transaction_id", "", "OUT-", "next_ship_no",
                "shipment", "shipment_code", "ship_at", "shipment_id",
                "shipment_detail", "shipment_id", "-S", "ADJUSTMENT_OUT",
                "đơn xuất", "đợt xuất", "xuất",
                "Mã khách hàng / đối tác không được để trống.",
                "Không tìm thấy khách hàng/đối tác với mã: '",
                "Đối với đơn xuất điều chỉnh, không được có khách hàng/đối tác.",
                "Đơn xuất điều chỉnh bắt buộc phải có mã đợt kiểm kho tham chiếu hợp lệ.",
                "Đơn xuất kho phải có ít nhất một mặt hàng.",
                "Phải ấn định ít nhất một đợt xuất hàng.",
                " đã ngừng kinh doanh, không thể xuất kho.",
                "Tạo đơn xuất kho và đợt xuất hàng thành công! Mã: ",
                "Tạo đơn xuất kho và các đợt xuất hàng thành công! Mã: "
            };
        }

        std::string resolveOrderTypeCode(bool isInbound, const std::string& orderType)
        {
            if (isInbound) {
                if (orderType == "CUSTOMER_RETURN" || orderType == "CRT") return "CRT";
                if (orderType == "ADJUSTMENT_IN" || orderType == "ADJ") return "ADJ";
                if (orderType == "WARRANTY_CHECKING" || orderType == "WCK") return "WCK";
                if (orderType == "WARRANTY_REPLACEMENT" || orderType == "WRP") return "WRP";
                return "PUR";
            }
            if (orderType == "ADJUSTMENT_OUT" || orderType == "ADJ") return "ADJ";
            if (orderType == "WARRANTY_RETURN" || orderType == "WRT") return "WRT";
            if (orderType == "WARRANTY_REPLACEMENT_TO_CUSTOMER" || orderType == "WRC") return "WRC";
            return "SEL";
        }

        OperationResult createOrderWithBatchesInternal(
            Database* db,
            bool isInbound,
            const std::string& orderType,
            const std::string& customerCode,
            const Vector<Pair<int, int>>& totalOrderedItems,
            const Vector<LogisticsBatchInput>& batches,
            const std::string& orderDate,
            const std::string& note,
            const std::string& sourceCode,
            bool singleBatchMode
        ) {
            if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
            if (!isInbound && (orderType == "RETURN_TO_SUPPLIER" || orderType == "RTS")) {
                return OperationResult{false, "Loại xuất trả nhà cung cấp không còn được hỗ trợ trong hệ thống.", 0};
            }

            const OrderSpec spec = makeOrderSpec(isInbound);
            const bool isAdj = (orderType == spec.adjTypeName || orderType == "ADJ");

            if (isAdj) {
                if (!customerCode.empty()) {
                    return OperationResult{false, spec.adjHasCustomerMsg, 0};
                }
                if (sourceCode.empty()) {
                    return OperationResult{false, spec.adjNoSourceMsg, 0};
                }
                Vector<int> orderedPids;
                orderedPids.reserve(totalOrderedItems.size());
                for (size_t i = 0; i < totalOrderedItems.size(); ++i) {
                    orderedPids.push_back(totalOrderedItems[i].first);
                }
                OperationResult scopeRes = validateCheckProductScope(db, sourceCode, orderedPids);
                if (!scopeRes) return scopeRes;
            } else if (customerCode.empty()) {
                return OperationResult{false, spec.partnerMissingMsg, 0};
            }

            if (totalOrderedItems.empty()) return OperationResult{false, spec.emptyItemsMsg, 0};
            if (batches.empty()) return OperationResult{false, spec.emptyBatchesMsg, 0};
            if (orderDate.empty()) return OperationResult{false, "Ngày đặt hàng không được để trống.", 0};

            const Table* custTable = db->getTable("customer");
            if (!custTable) return OperationResult{false, "Dữ liệu khách hàng không khả dụng.", 0};

            Value customerIdVal = Value{};
            if (!isAdj) {
                int customerId = findCustomerIdByCode(custTable, customerCode);
                if (customerId < 0) {
                    return OperationResult{false, std::string(spec.partnerNotFoundPrefix) + customerCode + "'.", 0};
                }
                customerIdVal = Value(customerId);
            }

            const Table* prodTable = db->getTable("product");
            if (!prodTable) return OperationResult{false, "Dữ liệu sản phẩm không khả dụng.", 0};

            HashMap<int, int> orderedMap;
            for (size_t i = 0; i < totalOrderedItems.size(); ++i) {
                int pid = totalOrderedItems[i].first;
                int qty = totalOrderedItems[i].second;
                if (qty <= 0) {
                    return OperationResult{
                        false,
                        std::string("Số lượng ") + spec.batchAction + " của sản phẩm [" +
                            getProductCodeLabel(db, pid) + "] phải lớn hơn 0.",
                        0
                    };
                }
                const Record* pRec = prodTable->getRecordById(pid);
                if (!pRec) return OperationResult{false, "Sản phẩm không tồn tại trong danh mục.", 0};
                if (!isAdj && !getBool(pRec, "is_sold", true)) {
                    return OperationResult{
                        false,
                        "Sản phẩm [" + getProductCodeLabel(db, pid) + "]" +
                            (singleBatchMode ? spec.disallowedSoldMsg : " đã ngừng kinh doanh."),
                        0
                    };
                }
                orderedMap[pid] = qty;
            }

            // Validate batches and enforce strict equality sum(batch.qty) == ordered_qty
            HashMap<int, int> totalAllocated;
            for (size_t b = 0; b < batches.size(); ++b) {
                const auto& batch = batches[b];
                if (batch.expectedDate.empty() || batch.expectedDate < orderDate) {
                    return OperationResult{
                        false,
                        std::string("Ngày dự kiến ") + spec.batchNoun + " " + std::to_string(b + 1) +
                            " (" + batch.expectedDate + ") không được sớm hơn ngày đặt (" + orderDate + ").",
                        0
                    };
                }
                if (batch.items.empty()) {
                    return OperationResult{
                        false,
                        std::string(isInbound ? "Đợt giao " : "Đợt xuất ") + std::to_string(b + 1) + " không có mặt hàng nào.",
                        0
                    };
                }
                for (size_t i = 0; i < batch.items.size(); ++i) {
                    int pid = batch.items[i].first;
                    int qty = batch.items[i].second;
                    if (qty <= 0) {
                        return OperationResult{
                            false,
                            std::string("Số lượng ") + spec.batchNoun + " cho sản phẩm [" +
                                getProductCodeLabel(db, pid) + "] phải lớn hơn 0.",
                            0
                        };
                    }
                    if (!orderedMap.contains(pid)) {
                        return OperationResult{
                            false,
                            "Sản phẩm [" + getProductCodeLabel(db, pid) + "] trong " +
                                spec.batchNoun + " không thuộc " + spec.orderNoun + " hàng.",
                            0
                        };
                    }
                    totalAllocated[pid] = (totalAllocated.contains(pid) ? totalAllocated[pid] : 0) + qty;
                    if (totalAllocated[pid] > orderedMap[pid]) {
                        return OperationResult{
                            false,
                            "Tổng số lượng ấn định qua các " + std::string(spec.batchNoun) + " (" +
                                std::to_string(totalAllocated[pid]) + ") vượt quá số lượng đặt (" +
                                std::to_string(orderedMap[pid]) + ") cho sản phẩm [" +
                                getProductCodeLabel(db, pid) + "].",
                            0
                        };
                    }
                }
            }

            for (size_t i = 0; i < totalOrderedItems.size(); ++i) {
                int pid = totalOrderedItems[i].first;
                int ordQty = totalOrderedItems[i].second;
                int allocQty = totalAllocated.contains(pid) ? totalAllocated[pid] : 0;
                if (allocQty != ordQty) {
                    return OperationResult{
                        false,
                        "Tổng số lượng của từng " + std::string(spec.batchNoun) + " (" +
                            std::to_string(allocQty) + ") phải bằng đúng số lượng của " +
                            spec.orderNoun + " (" + std::to_string(ordQty) + ") cho sản phẩm [" +
                            getProductCodeLabel(db, pid) + "].",
                        0
                    };
                }
            }

            const Table* txnTable = db->getTable(spec.txnTable);
            const Table* logTable = db->getTable(spec.logTable);
            if (!txnTable || !logTable) {
                return OperationResult{
                    false,
                    isInbound ? "Dữ liệu đơn nhập kho không khả dụng." : "Dữ liệu đơn xuất kho không khả dụng.",
                    0
                };
            }

            std::string prefix = std::string(spec.txnPrefix) + resolveOrderTypeCode(isInbound, orderType) + "-";
            int newSeq = extractMaxSequence(txnTable, spec.txnCodeCol, prefix, prefix.size()) + 1;
            std::string orderCode = formatSeqCode(prefix, newSeq, 6);

            TxGuard tx(db);
            if (!tx.begin()) {
                return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
            }

            Record txnRec;
            txnRec.set(spec.txnCodeCol, orderCode);
            txnRec.set("customer_id", customerIdVal);
            if (isAdj || !sourceCode.empty()) txnRec.set("source_code", sourceCode);
            txnRec.set("order_at", orderDate);
            txnRec.set("type", orderType);
            txnRec.set("status", std::string("PENDING"));
            txnRec.set(spec.nextNoCol, static_cast<int>(batches.size() + 1));
            txnRec.set("note", note);

            OperationResult r1 = db->insertRecord(spec.txnTable, txnRec);
            if (!r1) return r1;

            int txnId = findIdByUniqueCol(txnTable, spec.txnCodeCol, Value(orderCode), spec.txnPkCol);
            if (txnId <= 0) {
                return OperationResult{false, "Không thể tìm lại đơn hàng sau khi thêm.", 0};
            }

            for (size_t i = 0; i < totalOrderedItems.size(); ++i) {
                Record detRec;
                detRec.set(spec.txnFkCol, txnId);
                detRec.set("product_id", totalOrderedItems[i].first);
                detRec.set("ordered_quantity", totalOrderedItems[i].second);
                detRec.set("actual_quantity", 0);
                OperationResult rd = db->insertRecord(spec.detTable, detRec);
                if (!rd) return rd;
            }

            int totalAffected = 1 + static_cast<int>(totalOrderedItems.size());
            for (size_t b = 0; b < batches.size(); ++b) {
                const auto& batch = batches[b];
                std::string logCode = formatSeqCode(orderCode + spec.logTag, static_cast<int>(b + 1), 2);

                Record logRec;
                logRec.set(spec.logCodeCol, logCode);
                logRec.set(spec.txnFkCol, txnId);
                logRec.set("expected_at", batch.expectedDate);
                logRec.set(spec.logDateCol, Value{});
                logRec.set("status", std::string("PENDING"));

                OperationResult rLog = db->insertRecord(spec.logTable, logRec);
                if (!rLog) return rLog;
                totalAffected++;

                int logId = findIdByUniqueCol(logTable, spec.logCodeCol, Value(logCode), spec.logPkCol);
                if (logId <= 0) {
                    return OperationResult{false, "Không thể tìm lại đợt giao vận sau khi thêm.", 0};
                }

                for (size_t i = 0; i < batch.items.size(); ++i) {
                    Record logDet;
                    logDet.set(spec.logFkCol, logId);
                    logDet.set("product_id", batch.items[i].first);
                    logDet.set("received_quantity", batch.items[i].second);
                    logDet.set("actual_quantity", 0);
                    OperationResult rld = db->insertRecord(spec.logDetTable, logDet);
                    if (!rld) return rld;
                    totalAffected++;
                }
            }

            tx.commit();
            std::string msg = std::string(singleBatchMode ? spec.singleSuccessMsg : spec.multiSuccessMsg) + orderCode;
            return OperationResult{true, msg, totalAffected};
        }

        OperationResult rejectPostConfirmBatch(Database* db, bool isInbound, int txnId)
        {
            if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
            const Table* tbl = db->getTable(isInbound ? "inbound_transaction" : "outbound_transaction");
            if (!tbl) {
                return OperationResult{
                    false,
                    isInbound ? "Dữ liệu đơn nhập kho không khả dụng." : "Dữ liệu đơn xuất kho không khả dụng.",
                    0
                };
            }
            if (!tbl->getRecordById(txnId)) {
                return OperationResult{
                    false,
                    isInbound ? "Không tìm thấy đơn nhập kho tương ứng." : "Không tìm thấy đơn xuất kho tương ứng.",
                    0
                };
            }
            return OperationResult{
                false,
                isInbound
                    ? "Không được phép tạo thêm đợt giao hàng sau khi đã xác nhận đơn nhập."
                    : "Không được phép tạo thêm đợt xuất hàng sau khi đã xác nhận đơn xuất.",
                0
            };
        }

        OperationResult validateInboundTargetStatus(const std::string& inType, std::string& effTarget)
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

        OperationResult insertNewUnitAndLog(
            Database* db,
            const Table* unitTable,
            int productId,
            std::string sn,
            const std::string& targetStatus,
            int deliveryId,
            int& totalAffected
        ) {
            if (!sn.empty()) {
                if (!isValidSerialFormat(sn)) {
                    return OperationResult{false, "Mã serial '" + sn + "' không đúng định dạng SN-XXXXXXX.", 0};
                }
                if (!isSerialUnique(db, sn)) {
                    return OperationResult{false, "Mã serial '" + sn + "' đã tồn tại trong kho linh kiện.", 0};
                }
            } else {
                sn = generateUniqueSerial(db);
            }

            Record uRec;
            uRec.set("product_id", productId);
            uRec.set("serial", sn);
            uRec.set("status", targetStatus);

            OperationResult rU = db->insertRecord("unit_inventory", uRec);
            if (!rU) return rU;
            totalAffected++;

            int unitId = findIdByUniqueCol(unitTable, "serial", Value(sn), "unit_id");
            if (unitId <= 0) {
                return OperationResult{false, "Không thể tìm lại linh kiện vừa thêm.", 0};
            }

            OperationResult rH = logStatusHistory(db, unitId, Value{}, targetStatus, deliveryId, "INBOUND");
            if (!rH) return rH;
            totalAffected++;
            return OperationResult{true, "", 0};
        }

        OperationResult receiveExistingUnitAndLog(
            Database* db,
            int unitId,
            const std::string& oldStatus,
            const std::string& targetStatus,
            int deliveryId,
            int& totalAffected
        ) {
            Record uUp;
            uUp.set("status", targetStatus);
            OperationResult rU = db->update("unit_inventory", unitId, uUp);
            if (!rU) return rU;
            totalAffected++;

            OperationResult rH = logStatusHistory(db, unitId, oldStatus, targetStatus, deliveryId, "INBOUND");
            if (!rH) return rH;
            totalAffected++;
            return OperationResult{true, "", 0};
        }

    } // anonymous namespace

    // ========================================================
    // PRODUCT CODE & UNIQUENESS HELPERS
    // ========================================================

    std::string generateNextProductCode(
        Database* db,
        const std::string& brandName,
        const std::string& categoryName
    ) {
        if (!db) return "";

        std::string brandCode = brandName;
        if (const Table* brandTable = db->getTable("brand")) {
            for (const auto& r : brandTable->view("brand", Value(brandName))) {
                std::string c = getStr(r, "code");
                if (!c.empty()) brandCode = c;
                break;
            }
        }

        std::string catCode = categoryName;
        if (const Table* catTable = db->getTable("category")) {
            for (const auto& r : catTable->view("category_name", Value(categoryName))) {
                std::string c = getStr(r, "code");
                if (!c.empty()) catCode = c;
                break;
            }
        }

        int brandSeq = 1;
        int catSeq = 1;
        if (const Table* prodTable = db->getTable("product")) {
            brandSeq = static_cast<int>(prodTable->view("brand", Value(brandName)).size()) + 1;
            catSeq = static_cast<int>(prodTable->view("category", Value(categoryName)).size()) + 1;
        }

        return formatSeqCode(brandCode + "-" + catCode + "-", brandSeq, 4) +
               formatSeqCode("-", catSeq, 4);
    }

    bool isValidProductCodeFormat(const std::string& code)
    {
        if (code.length() < 13) return false;

        Vector<std::string> parts;
        std::stringstream ss(code);
        std::string token;
        while (std::getline(ss, token, '-')) {
            parts.push_back(token);
        }

        if (parts.size() != 4 || parts[0].empty() || parts[1].empty()) return false;
        if (parts[2].length() != 4 || parts[3].length() != 4) return false;

        for (char c : parts[2]) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
        for (char c : parts[3]) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
        return true;
    }

    bool isProductCodeUnique(Database* db, const std::string& code)
    {
        return !db || isColumnValueUnique(db->getTable("product"), "product_code", code);
    }

    bool isBarcodeUnique(Database* db, const std::string& barcode)
    {
        return !db || isColumnValueUnique(db->getTable("product"), "barcode", barcode);
    }

    bool isSkuUnique(Database* db, const std::string& sku)
    {
        return !db || isColumnValueUnique(db->getTable("product"), "sku", sku);
    }

    OperationResult insertRecord(Database* db, const std::string& tableName, const Record& r)
    {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        return db->insertRecord(tableName, r);
    }

    // ========================================================
    // PRODUCT, CUSTOMER & BRAND CREATION
    // ========================================================

    OperationResult createProduct(
        Database* db,
        const Record& productRecord,
        const std::string& categoryName,
        const Record& specRecord
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu không hợp lệ.", 0};
        if (!db->hasTable("product")) return OperationResult{false, "Dữ liệu sản phẩm không khả dụng.", 0};

        std::string specTable = user_internal::getSpecTableName(categoryName);
        if (specTable.empty()) {
            return OperationResult{false, "Danh mục không hợp lệ: '" + categoryName + "'.", 0};
        }
        if (!db->hasTable(specTable)) {
            return OperationResult{false, "Dữ liệu thông số kỹ thuật cho danh mục này không khả dụng.", 0};
        }

        std::string prodName = getStr(productRecord, "product_name");
        if (prodName.empty()) return OperationResult{false, "Tên sản phẩm không được để trống.", 0};

        std::string brandName = getStr(productRecord, "brand");
        if (brandName.empty()) return OperationResult{false, "Hãng sản xuất không được để trống.", 0};

        const Table* brandTable = db->getTable("brand");
        if (!brandTable || !brandTable->contains("brand", Value(brandName))) {
            return OperationResult{false, "Hãng sản xuất '" + brandName + "' không tồn tại trong hệ thống.", 0};
        }

        std::string catUpper = toUpperAscii(categoryName);
        const Table* catTable = db->getTable("category");
        if (!catTable || !catTable->contains("category_name", Value(catUpper))) {
            return OperationResult{false, "Danh mục '" + catUpper + "' không tồn tại trong hệ thống.", 0};
        }

        std::string prodCode = getStr(productRecord, "product_code");
        if (prodCode.empty()) return OperationResult{false, "Mã sản phẩm không được để trống.", 0};
        if (!isValidProductCodeFormat(prodCode)) {
            return OperationResult{false, "Định dạng mã sản phẩm không hợp lệ (yêu cầu dạng: BRAND-CAT-XXXX-YYYY).", 0};
        }
        if (!isProductCodeUnique(db, prodCode)) {
            return OperationResult{false, "Mã sản phẩm '" + prodCode + "' đã tồn tại trong hệ thống.", 0};
        }

        std::string barcode = getStr(productRecord, "barcode");
        if (barcode.empty()) return OperationResult{false, "Mã vạch không được để trống.", 0};
        if (barcode.length() != 13) {
            return OperationResult{false, "Mã vạch phải đúng 13 ký số (chuẩn EAN-13).", 0};
        }
        if (!isBarcodeUnique(db, barcode)) {
            return OperationResult{false, "Mã vạch '" + barcode + "' đã tồn tại trong hệ thống.", 0};
        }

        std::string sku = getStr(productRecord, "sku");
        if (sku.empty()) return OperationResult{false, "Mã SKU không được để trống.", 0};
        if (!isSkuUnique(db, sku)) {
            return OperationResult{false, "Mã SKU '" + sku + "' đã tồn tại trong hệ thống.", 0};
        }

        Record finalProductRecord = productRecord;
        finalProductRecord.set("category", catUpper);
        if (!finalProductRecord.has("is_sold")) finalProductRecord.set("is_sold", true);
        finalProductRecord.set("available_quantity", 0);
        finalProductRecord.set("warranty_quantity", 0);
        finalProductRecord.set("scrapped_quantity", 0);

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        if (!db->insert("product", finalProductRecord)) {
            return OperationResult{false, "Lỗi khi lưu thông tin sản phẩm.", 0};
        }

        int productId = findIdByUniqueCol(db->getTable("product"), "product_code", Value(prodCode), "product_id");

        Record finalSpecRecord = specRecord;
        finalSpecRecord.set("product_id", productId);
        if (specTable == "case" && !finalSpecRecord.has("product_name")) {
            finalSpecRecord.set("product_name", prodName);
        }

        if (!db->insert(specTable, finalSpecRecord)) {
            return OperationResult{false, "Lỗi khi lưu thông số kỹ thuật sản phẩm.", 0};
        }

        tx.commit();
        return OperationResult{true, "Thêm sản phẩm và đồng bộ thông số kỹ thuật thành công!", 3};
    }

    OperationResult createIndividualCustomer(
        Database* db,
        const std::string& name,
        const std::string& phone,
        const std::string& email
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        if (name.empty()) return OperationResult{false, "Họ tên khách hàng không được để trống.", 0};
        if (phone.empty()) return OperationResult{false, "Số điện thoại không được để trống.", 0};

        if (!db->getTable("customer") || !db->getTable("individual_info")) {
            return OperationResult{false, "Dữ liệu khách hàng không khả dụng.", 0};
        }

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        int custId = 0, newSeq = 0;
        std::string custCode;
        OperationResult rCust = insertCustomerBase(db, "IN-", "individual", name, custId, custCode, newSeq);
        if (!rCust) return rCust;

        Record rInfo;
        rInfo.set("customer_id", custId);
        rInfo.set("phone_number", phone);
        rInfo.set("email", nullableStr(email));
        rInfo.set("next_code_no", newSeq + 1);

        OperationResult resInfo = db->insertRecord("individual_info", rInfo);
        if (!resInfo) {
            return OperationResult{false, "Lỗi khi lưu thông tin khách hàng cá nhân: " + resInfo.message, 0};
        }

        tx.commit();
        return OperationResult{true, "Tạo khách hàng cá nhân thành công! Mã: " + custCode, 2};
    }

    OperationResult createBusinessCustomer(
        Database* db,
        const std::string& companyName,
        const std::string& taxCode,
        const std::string& address,
        const std::string& phone,
        const std::string& email
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        if (companyName.empty()) return OperationResult{false, "Tên công ty/doanh nghiệp không được để trống.", 0};
        if (taxCode.empty()) return OperationResult{false, "Mã số thuế không được để trống.", 0};
        if (address.empty()) return OperationResult{false, "Địa chỉ doanh nghiệp không được để trống.", 0};

        const Table* infoTable = db->getTable("business_info");
        if (!db->getTable("customer") || !infoTable) {
            return OperationResult{false, "Dữ liệu khách hàng không khả dụng.", 0};
        }

        if (infoTable->contains("tax_code", Value(taxCode))) {
            return OperationResult{false, "Mã số thuế '" + taxCode + "' đã tồn tại trong hệ thống.", 0};
        }

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        int custId = 0, newSeq = 0;
        std::string custCode;
        OperationResult rCust = insertCustomerBase(db, "BS-", "business", companyName, custId, custCode, newSeq);
        if (!rCust) return rCust;

        Record rInfo;
        rInfo.set("customer_id", custId);
        rInfo.set("phone_number", nullableStr(phone));
        rInfo.set("email", nullableStr(email));
        rInfo.set("tax_code", taxCode);
        rInfo.set("address", address);
        rInfo.set("next_code_no", newSeq + 1);

        OperationResult resInfo = db->insertRecord("business_info", rInfo);
        if (!resInfo) {
            return OperationResult{false, "Lỗi khi lưu thông tin khách hàng doanh nghiệp: " + resInfo.message, 0};
        }

        tx.commit();
        return OperationResult{true, "Tạo khách hàng doanh nghiệp thành công! Mã: " + custCode, 2};
    }

    OperationResult createBrand(
        Database* db,
        const std::string& brandName,
        const std::string& brandCode
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        if (brandName.empty() || brandCode.empty()) {
            return OperationResult{false, "Tên thương hiệu và mã thương hiệu không được để trống.", 0};
        }

        const Table* brandTable = db->getTable("brand");
        if (!brandTable) return OperationResult{false, "Dữ liệu thương hiệu không khả dụng.", 0};

        if (brandTable->contains("brand", Value(brandName))) {
            return OperationResult{false, "Thương hiệu '" + brandName + "' đã tồn tại trong hệ thống.", 0};
        }
        if (brandTable->contains("code", Value(brandCode))) {
            return OperationResult{false, "Mã thương hiệu '" + brandCode + "' đã tồn tại trong hệ thống.", 0};
        }

        Record rBrand;
        rBrand.set("brand", brandName);
        rBrand.set("code", brandCode);
        return db->insertRecord("brand", rBrand);
    }

    // ========================================================
    // TRANSACTION & LOGISTICS COUPLED CREATION
    // ========================================================

    OperationResult createInboundOrder(
        Database* db,
        const std::string& inboundType,
        const std::string& customerCode,
        const Vector<Pair<int, int>>& items,
        const std::string& orderDate,
        const std::string& expectedDeliveryDate,
        const std::string& note,
        const std::string& sourceCode
    ) {
        Vector<LogisticsBatchInput> batches;
        batches.push_back(LogisticsBatchInput{expectedDeliveryDate, items});
        return createOrderWithBatchesInternal(db, true, inboundType, customerCode, items, batches, orderDate, note, sourceCode, true);
    }

    OperationResult createOutboundOrder(
        Database* db,
        const std::string& outboundType,
        const std::string& customerCode,
        const Vector<Pair<int, int>>& items,
        const std::string& orderDate,
        const std::string& expectedShipDate,
        const std::string& note,
        const std::string& sourceCode
    ) {
        Vector<LogisticsBatchInput> batches;
        batches.push_back(LogisticsBatchInput{expectedShipDate, items});
        return createOrderWithBatchesInternal(db, false, outboundType, customerCode, items, batches, orderDate, note, sourceCode, true);
    }

    OperationResult createInboundOrderWithDeliveries(
        Database* db,
        const std::string& inboundType,
        const std::string& customerCode,
        const Vector<Pair<int, int>>& totalOrderedItems,
        const Vector<LogisticsBatchInput>& deliveryBatches,
        const std::string& orderDate,
        const std::string& note,
        const std::string& sourceCode
    ) {
        return createOrderWithBatchesInternal(db, true, inboundType, customerCode, totalOrderedItems, deliveryBatches, orderDate, note, sourceCode, false);
    }

    OperationResult createOutboundOrderWithShipments(
        Database* db,
        const std::string& outboundType,
        const std::string& customerCode,
        const Vector<Pair<int, int>>& totalOrderedItems,
        const Vector<LogisticsBatchInput>& shipmentBatches,
        const std::string& orderDate,
        const std::string& note,
        const std::string& sourceCode
    ) {
        return createOrderWithBatchesInternal(db, false, outboundType, customerCode, totalOrderedItems, shipmentBatches, orderDate, note, sourceCode, false);
    }

    OperationResult createDeliveryBatch(
        Database* db,
        int inboundTransactionId,
        const std::string& expectedDate,
        const Vector<Pair<int, int>>& items
    ) {
        (void)expectedDate;
        (void)items;
        return rejectPostConfirmBatch(db, true, inboundTransactionId);
    }

    OperationResult createShipmentBatch(
        Database* db,
        int outboundTransactionId,
        const std::string& expectedDate,
        const Vector<Pair<int, int>>& items
    ) {
        (void)expectedDate;
        (void)items;
        return rejectPostConfirmBatch(db, false, outboundTransactionId);
    }

    // ========================================================
    // SERIAL GENERATION & UNIT RECEIVING
    // ========================================================

    bool isValidSerialFormat(const std::string& serial)
    {
        if (serial.size() != 10 || serial.compare(0, 3, "SN-") != 0) return false;
        for (size_t i = 3; i < 10; ++i) {
            if (!std::isalnum(static_cast<unsigned char>(serial[i]))) return false;
        }
        return true;
    }

    bool isSerialUnique(Database* db, const std::string& serial)
    {
        if (!db) return true;
        return isColumnValueUnique(db->getTable("unit_inventory"), "serial", serial);
    }

    std::string generateUniqueSerial(Database* db)
    {
        static const char charset[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        static const size_t charsetSize = sizeof(charset) - 1;
        static std::mt19937_64 rng(1337 + std::chrono::steady_clock::now().time_since_epoch().count());
        std::uniform_int_distribution<size_t> dist(0, charsetSize - 1);

        for (int attempt = 0; attempt < 10000; ++attempt) {
            std::string serial = "SN-";
            for (int i = 0; i < 7; ++i) {
                serial += charset[dist(rng)];
            }
            if (isSerialUnique(db, serial)) return serial;
        }
        return "SN-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()).substr(0, 7);
    }

    static OperationResult receiveUnitsForDeliveryBatchInternal(
        Database* db,
        int deliveryId,
        const Vector<BatchReceiveUnitEntry>& entries,
        bool manageTransaction
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        if (entries.empty()) return OperationResult{false, "Danh sách linh kiện cần nhận không được để trống.", 0};

        const Table* delTable = db->getTable("delivery");
        const Table* delDetTable = db->getTable("delivery_detail");
        const Table* inTxnTable = db->getTable("inbound_transaction");
        const Table* inDetTable = db->getTable("inbound_detail");
        const Table* unitTable = db->getTable("unit_inventory");
        const Table* histTable = db->getTable("status_history");
        const Table* prodTable = db->getTable("product");

        if (!delTable || !delDetTable || !inTxnTable || !inDetTable || !unitTable || !histTable || !prodTable) {
            return OperationResult{false, "Dữ liệu nhận hàng và linh kiện không khả dụng.", 0};
        }

        const Record* delRec = delTable->getRecordById(deliveryId);
        if (!delRec) return OperationResult{false, "Không tìm thấy đợt nhận hàng tương ứng.", 0};

        std::string delStatus = getStr(delRec, "status");
        if (user_internal::isTerminalStatus(delStatus)) {
            return OperationResult{false, "Đợt nhận hàng này đã ở trạng thái Hoàn thành hoặc Đã hủy, không thể nhận thêm linh kiện.", 0};
        }

        int inTxnId = getInt(delRec, "inbound_transaction_id", -1);
        const Record* inTxnRec = inTxnTable->getRecordById(inTxnId);
        if (!inTxnRec) return OperationResult{false, "Không tìm thấy đơn nhập kho gốc của đợt nhận hàng này.", 0};

        std::string inTxnSt = getStr(inTxnRec, "status");
        if (inTxnSt == "COMPLETED" || inTxnSt == "CANCELLED") {
            return OperationResult{
                false,
                "Đơn nhập kho (" + schema_i18n::statusVi(inTxnSt) + ") đã hoàn tất hoặc bị hủy. Toàn bộ các đợt nhận hàng đã bị khóa vĩnh viễn.",
                0
            };
        }

        std::string inType = getStr(inTxnRec, "type", "PURCHASING");
        bool isAdjustmentIn = (inType == "ADJUSTMENT_IN" || inType == "ADJ");
        bool isNewAcquisition = (inType == "PURCHASING" || inType == "PUR" ||
                                 inType == "WARRANTY_REPLACEMENT" || inType == "WRP");

        // Group entry indices by productId while validating target statuses upfront
        HashMap<int, Vector<size_t>> entriesByPid;
        Vector<int> orderedPids;
        Vector<std::string> resolvedStatuses;
        resolvedStatuses.reserve(entries.size());

        for (size_t i = 0; i < entries.size(); ++i) {
            int pid = entries[i].productId;
            if (pid <= 0) {
                return OperationResult{false, "Mã sản phẩm trong danh sách nhận hàng không hợp lệ.", 0};
            }

            std::string effTarget = entries[i].targetStatus;
            OperationResult stRes = validateInboundTargetStatus(inType, effTarget);
            if (!stRes) return stRes;

            if (!isNewAcquisition && !isAdjustmentIn && entries[i].serial.empty()) {
                return OperationResult{false, "Đơn " + schema_i18n::orderTypeVi(inType) + " yêu cầu cung cấp mã serial cho từng linh kiện.", 0};
            }

            resolvedStatuses.push_back(effTarget);
            if (!entriesByPid.contains(pid)) orderedPids.push_back(pid);
            entriesByPid[pid].push_back(i);
        }

        OperationResult freezeRes = checkStockFreeze(db, orderedPids, "Tạm khóa nhập kho cho tới khi đợt kiểm kê kết thúc.");
        if (!freezeRes) return freezeRes;

        // Pre-index delivery_detail and inbound_detail rows by product_id
        struct DetailInfo { int detailId = -1; int planQty = 0; int actQty = 0; };
        HashMap<int, DetailInfo> delDetailMap, inDetailMap;
        for (const auto& row : delDetTable->view("delivery_id", Value(deliveryId))) {
            int p = getInt(row, "product_id", -1);
            if (p > 0) delDetailMap[p] = {getInt(row, "delivery_detail_id"), getInt(row, "received_quantity"), getInt(row, "actual_quantity")};
        }
        for (const auto& row : inDetTable->view("inbound_transaction_id", Value(inTxnId))) {
            int p = getInt(row, "product_id", -1);
            if (p > 0) inDetailMap[p] = {getInt(row, "inbound_detail_id"), getInt(row, "ordered_quantity"), getInt(row, "actual_quantity")};
        }

        for (size_t pi = 0; pi < orderedPids.size(); ++pi) {
            int pid = orderedPids[pi];
            int qty = static_cast<int>(entriesByPid[pid].size());

            if (!delDetailMap.contains(pid)) {
                return OperationResult{false, "Sản phẩm [" + getProductCodeLabel(db, pid) + "] không thuộc đợt nhận hàng này.", 0};
            }
            const auto& dInfo = delDetailMap[pid];
            if (dInfo.actQty + qty > dInfo.planQty) {
                return OperationResult{
                    false,
                    "Số lượng nhận của sản phẩm [" + getProductCodeLabel(db, pid) + "] (" +
                        std::to_string(dInfo.actQty + qty) + ") vượt quá số lượng ấn định (" +
                        std::to_string(dInfo.planQty) + ") của đợt nhận hàng này.",
                    0
                };
            }
            if (!inDetailMap.contains(pid)) {
                return OperationResult{false, "Sản phẩm [" + getProductCodeLabel(db, pid) + "] không thuộc đơn nhập kho gốc.", 0};
            }
            const auto& iInfo = inDetailMap[pid];
            if (iInfo.actQty + qty > iInfo.planQty) {
                return OperationResult{
                    false,
                    "Số lượng nhận của sản phẩm [" + getProductCodeLabel(db, pid) +
                        "] vượt quá tổng số lượng đặt hàng (" + std::to_string(iInfo.planQty) + ") của đơn nhập.",
                    0
                };
            }
        }

        TxGuard tx(db, manageTransaction);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        int totalAffected = 0;
        for (size_t pi = 0; pi < orderedPids.size(); ++pi) {
            int productId = orderedPids[pi];
            const Vector<size_t>& idxList = entriesByPid[productId];
            int quantity = static_cast<int>(idxList.size());
            ProductStock stock = readProductStock(prodTable->getRecordById(productId));

            for (size_t k = 0; k < idxList.size(); ++k) {
                size_t eIdx = idxList[k];
                const std::string& sn = entries[eIdx].serial;
                const std::string& effTarget = resolvedStatuses[eIdx];

                if (isAdjustmentIn) {
                    int targetUnitId = -1;
                    int existingPid = -1;
                    std::string currentUnitStatus;
                    if (!sn.empty()) {
                        for (const auto& uRow : unitTable->view("serial", Value(sn))) {
                            targetUnitId = getInt(uRow, "unit_id", -1);
                            existingPid = getInt(uRow, "product_id", -1);
                            currentUnitStatus = getStr(uRow, "status");
                            break;
                        }
                    }

                    if (targetUnitId != -1) {
                        if (existingPid != productId) {
                            return OperationResult{false, "Linh kiện serial '" + sn + "' thuộc sản phẩm khác, không khớp [" + getProductCodeLabel(db, productId) + "].", 0};
                        }
                        if (currentUnitStatus != "OUT") {
                            return OperationResult{
                                false,
                                "Đơn nhập điều chỉnh chỉ được nhận linh kiện có trạng thái cũ là 'Đã xuất' (tái phát hiện) hoặc chưa có trong kho (hàng mới). Linh kiện '" +
                                    sn + "' hiện đang có trạng thái '" + schema_i18n::statusVi(currentUnitStatus) + "' trong kho.",
                                0
                            };
                        }
                        OperationResult rRecv = receiveExistingUnitAndLog(db, targetUnitId, currentUnitStatus, effTarget, deliveryId, totalAffected);
                        if (!rRecv) return rRecv;
                    } else {
                        OperationResult rIns = insertNewUnitAndLog(db, unitTable, productId, sn, effTarget, deliveryId, totalAffected);
                        if (!rIns) return rIns;
                    }
                } else if (isNewAcquisition) {
                    OperationResult rIns = insertNewUnitAndLog(db, unitTable, productId, sn, effTarget, deliveryId, totalAffected);
                    if (!rIns) return rIns;
                } else {
                    int targetUnitId = -1;
                    std::string currentUnitStatus;
                    for (const auto& uRow : unitTable->view("serial", Value(sn))) {
                        if (getInt(uRow, "product_id", -1) == productId) {
                            targetUnitId = getInt(uRow, "unit_id", -1);
                            currentUnitStatus = getStr(uRow, "status");
                            break;
                        }
                    }
                    if (targetUnitId == -1) {
                        return OperationResult{false, "Không tìm thấy linh kiện có serial '" + sn + "' của sản phẩm [" + getProductCodeLabel(db, productId) + "].", 0};
                    }
                    if (currentUnitStatus != "OUT") {
                        return OperationResult{false, "Linh kiện có mã serial '" + sn + "' hiện đang có trạng thái '" + schema_i18n::statusVi(currentUnitStatus) + "', không phải 'Đã xuất'.", 0};
                    }
                    OperationResult rRecv = receiveExistingUnitAndLog(db, targetUnitId, "OUT", effTarget, deliveryId, totalAffected);
                    if (!rRecv) return rRecv;
                }

                stock.add(effTarget, 1);
            }

            OperationResult rPq = db->update("product", productId, stock.toUpdateRecord());
            if (!rPq) return rPq;
            totalAffected++;

            const auto& dInfo = delDetailMap[productId];
            Record ddUp;
            ddUp.set("actual_quantity", dInfo.actQty + quantity);
            OperationResult rDUp = db->update("delivery_detail", dInfo.detailId, ddUp);
            if (!rDUp) return rDUp;
            totalAffected++;

            const auto& iInfo = inDetailMap[productId];
            Record idUp;
            idUp.set("actual_quantity", iInfo.actQty + quantity);
            OperationResult rIUp = db->update("inbound_detail", iInfo.detailId, idUp);
            if (!rIUp) return rIUp;
            totalAffected++;
        }

        if (!isCompletedStatus(delStatus)) {
            Record delStatusUp;
            delStatusUp.set("status", std::string("RECEIVING"));
            OperationResult rDelSt = db->update("delivery", deliveryId, delStatusUp);
            if (!rDelSt) return rDelSt;
        }
        if (!isCompletedStatus(inTxnSt)) {
            Record inTxnStatusUp;
            inTxnStatusUp.set("status", std::string("PROCESSING"));
            OperationResult rTxnSt = db->update("inbound_transaction", inTxnId, inTxnStatusUp);
            if (!rTxnSt) return rTxnSt;
        }

        tx.commit();
        return OperationResult{true, "Đã nhận " + std::to_string(entries.size()) + " linh kiện vào đợt giao " + std::to_string(deliveryId) + " thành công!", totalAffected};
    }

    OperationResult receiveUnitsForDeliveryBatch(
        Database* db,
        int deliveryId,
        const Vector<BatchReceiveUnitEntry>& entries
    ) {
        return receiveUnitsForDeliveryBatchInternal(db, deliveryId, entries, true);
    }

    OperationResult receiveUnitsForDelivery(
        Database* db,
        int deliveryId,
        int productId,
        const std::string& targetStatus,
        int quantity,
        const Vector<std::string>& customSerials
    ) {
        if (quantity <= 0) return OperationResult{false, "Số lượng linh kiện cần nhận phải lớn hơn 0.", 0};
        Vector<BatchReceiveUnitEntry> entries;
        entries.reserve(static_cast<size_t>(quantity));
        for (int k = 0; k < quantity; ++k) {
            BatchReceiveUnitEntry e;
            e.productId = productId;
            e.targetStatus = targetStatus;
            e.serial = (k < static_cast<int>(customSerials.size())) ? customSerials[k] : "";
            entries.push_back(e);
        }
        return receiveUnitsForDeliveryBatch(db, deliveryId, entries);
    }

    OperationResult createAndReceiveAdjustmentInbound(
        Database* db,
        const std::string& checkCode,
        const std::string& orderDate,
        const Vector<BatchReceiveUnitEntry>& entries,
        const std::string& note
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        if (checkCode.empty()) return OperationResult{false, "Mã đợt kiểm kho tham chiếu không được để trống.", 0};
        if (orderDate.empty()) return OperationResult{false, "Ngày lập đơn nhập điều chỉnh không được để trống.", 0};
        if (entries.empty()) return OperationResult{false, "Danh sách linh kiện cần nhập điều chỉnh không được để trống.", 0};

        const Table* prodTable = db->getTable("product");
        if (!prodTable) return OperationResult{false, "Các bảng dữ liệu liên quan đến nhập điều chỉnh không đầy đủ.", 0};

        HashMap<int, int> qtyByPid;
        Vector<int> orderedPids;
        for (size_t i = 0; i < entries.size(); ++i) {
            int pid = entries[i].productId;
            if (pid <= 0 || !prodTable->getRecordById(pid)) {
                return OperationResult{false, "Sản phẩm không tồn tại trong danh mục.", 0};
            }
            if (!qtyByPid.contains(pid)) {
                orderedPids.push_back(pid);
                qtyByPid[pid] = 0;
            }
            qtyByPid[pid] = qtyByPid[pid] + 1;
        }

        OperationResult scopeRes = validateCheckProductScope(db, checkCode, orderedPids, true, "inbound_transaction", "đơn nhập điều chỉnh");
        if (!scopeRes) return scopeRes;

        OperationResult freezeRes = checkStockFreeze(db, orderedPids, "Tạm khóa nhập điều chỉnh cho tới khi đợt kiểm kê kết thúc.");
        if (!freezeRes) return freezeRes;

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        int delId = 0;
        std::string inCode;
        OperationResult skelRes = createAdjustmentOrderSkeleton(db, true, checkCode, orderDate, orderedPids, qtyByPid, note, delId, inCode);
        if (!skelRes) return skelRes;

        OperationResult rRecv = receiveUnitsForDeliveryBatchInternal(db, delId, entries, false);
        if (!rRecv) return rRecv;

        tx.commit();
        return OperationResult{
            true,
            "Đã tạo đơn nhập điều chỉnh [" + inCode + "] và tự động nhập kho thành công " + std::to_string(entries.size()) + " linh kiện!",
            rRecv.affectedCount
        };
    }

    OperationResult receiveUnitForDelivery(
        Database* db,
        int deliveryId,
        int productId,
        const std::string& targetStatus,
        const std::string& customSerial
    ) {
        Vector<std::string> serials;
        if (!customSerial.empty()) serials.push_back(customSerial);
        return receiveUnitsForDelivery(db, deliveryId, productId, targetStatus, 1, serials);
    }

    // ========================================================
    // INVENTORY CHECK & ADJUSTMENT MOVEMENT CREATION
    // ========================================================

    std::string generateUniqueCheckCode(Database* db, const std::string& checkType)
    {
        int maxSeq = extractMaxSuffixSequence(db ? db->getTable("inventory_check") : nullptr, "check_code");
        return formatSeqCode("CHK-" + checkType + "-", maxSeq + 1, 6);
    }

    std::string generateUniqueAdjustCode(Database* db, const std::string& reason)
    {
        std::string rCode = "STD";
        if (reason == "DAMAGED" || reason == "DMG") rCode = "DMG";
        else if (reason == "OTHER" || reason == "OTH") rCode = "OTH";
        else if (reason == "STOCKTAKE_DIFF" || reason == "STD") rCode = "STD";
        else if (db) {
            if (const Table* rsnTbl = db->getTable("reason")) {
                for (const auto& r : rsnTbl->view()) {
                    if (getStr(r, "reason") == reason) {
                        std::string c = getStr(r, "code");
                        if (!c.empty()) rCode = c;
                        break;
                    }
                }
            }
        }

        int maxSeq = extractMaxSuffixSequence(db ? db->getTable("adjustment_movement") : nullptr, "adjust_code");
        return formatSeqCode("ADJ-" + rCode + "-", maxSeq + 1, 6);
    }

    OperationResult createInventoryCheck(
        Database* db,
        const std::string& checkType,
        const std::string& checkDate,
        const Vector<int>& productIds,
        const std::string& note
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        if (checkType != "UNIT") {
            return OperationResult{false, "Loại kiểm kho không hợp lệ (hệ thống hiện tại chỉ áp dụng kiểm kê chi tiết theo Serial).", 0};
        }
        if (checkDate.empty()) return OperationResult{false, "Ngày kiểm kho không được để trống.", 0};
        if (productIds.empty()) return OperationResult{false, "Đợt kiểm kho phải khai báo danh sách sản phẩm cần kiểm kê trước.", 0};

        const Table* chkTbl = db->getTable("inventory_check");
        const Table* cqTbl = db->getTable("inventory_check_quantity");
        const Table* prodTbl = db->getTable("product");
        const Table* unitTbl = db->getTable("unit_inventory");
        if (!chkTbl || !cqTbl || !prodTbl) {
            return OperationResult{false, "Các bảng dữ liệu kiểm kho không tồn tại.", 0};
        }

        for (size_t i = 0; i < productIds.size(); ++i) {
            if (!prodTbl->getRecordById(productIds[i])) {
                return OperationResult{false, "Sản phẩm không tồn tại trong danh mục.", 0};
            }
        }

        OperationResult freezeRes = checkStockFreeze(
            db, productIds,
            "Vui lòng hoàn thành hoặc hủy đợt cũ trước khi mở đợt kiểm mới trùng sản phẩm."
        );
        if (!freezeRes) return freezeRes;

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        std::string checkCode = generateUniqueCheckCode(db, checkType);
        Record chkRec;
        chkRec.set("check_code", checkCode);
        chkRec.set("check_type", checkType);
        chkRec.set("check_at", checkDate);
        chkRec.set("status", std::string("PENDING"));
        chkRec.set("note", note);

        OperationResult rChk = db->insertRecord("inventory_check", chkRec);
        if (!rChk) return rChk;

        int checkId = findIdByUniqueCol(chkTbl, "check_code", Value(checkCode), "check_id");
        if (checkId <= 0) {
            return OperationResult{false, "Không thể tìm lại đợt kiểm kho vừa tạo.", 0};
        }

        for (size_t i = 0; i < productIds.size(); ++i) {
            int pid = productIds[i];
            ProductStock sysStock = readProductStock(prodTbl->getRecordById(pid));

            Record cqRec;
            cqRec.set("check_id", checkId);
            cqRec.set("product_id", pid);
            cqRec.set("system_available_quan", sysStock.avail);
            cqRec.set("system_warranty_quan", sysStock.warr);
            cqRec.set("system_scrapped_quan", sysStock.scrap);
            cqRec.set("actual_available_quan", 0);
            cqRec.set("actual_warranty_quan", 0);
            cqRec.set("actual_scrapped_quan", 0);
            cqRec.set("note", std::string(""));

            OperationResult rCq = db->insertRecord("inventory_check_quantity", cqRec);
            if (!rCq) return rCq;
        }

        HashMap<int, int> pidToCqId;
        for (const auto& cqR : cqTbl->view("check_id", Value(checkId))) {
            pidToCqId[getInt(cqR, "product_id")] = getInt(cqR, "check_quantity_id");
        }

        // Pre-populate inventory_check_unit with all physical units currently in warehouse (status != OUT)
        if (unitTbl) {
            if (!db->getTable("inventory_check_unit")) {
                return OperationResult{false, "Dữ liệu linh kiện kiểm kê không khả dụng.", 0};
            }
            for (size_t pi = 0; pi < productIds.size(); ++pi) {
                int pid = productIds[pi];
                int cqId = pidToCqId.contains(pid) ? pidToCqId[pid] : 0;
                for (const auto& u : unitTbl->view("product_id", Value(pid))) {
                    std::string st = getStr(u, "status");
                    if (st == "OUT") continue;

                    Record cuRec;
                    cuRec.set("check_id", checkId);
                    cuRec.set("check_quantity_id", cqId);
                    cuRec.set("serial", getStr(u, "serial"));
                    cuRec.set("system_status", st);
                    cuRec.set("scanned_status", Value{});

                    OperationResult rCu = db->insertRecord("inventory_check_unit", cuRec);
                    if (!rCu) return rCu;
                }
            }
        }

        tx.commit();
        return OperationResult{true, "Tạo đợt kiểm kho thành công! Mã đợt: " + checkCode, checkId};
    }

    OperationResult createAdjustmentMovement(
        Database* db,
        const std::string& sourceCheckCode,
        const std::string& reason,
        const std::string& adjustedAt,
        const Vector<AdjustMovementItem>& items,
        const std::string& note
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        if (reason.empty()) return OperationResult{false, "Lý do điều chỉnh không được để trống.", 0};
        if (adjustedAt.empty()) return OperationResult{false, "Ngày điều chỉnh không được để trống.", 0};
        if (items.empty()) return OperationResult{false, "Phiếu điều chỉnh phải có ít nhất một mặt hàng.", 0};

        // Merge duplicate (productId, fromStatus, toStatus) lines
        Vector<AdjustMovementItem> effectiveItems;
        for (size_t i = 0; i < items.size(); ++i) {
            bool merged = false;
            for (size_t j = 0; j < effectiveItems.size(); ++j) {
                if (effectiveItems[j].productId == items[i].productId &&
                    effectiveItems[j].fromStatus == items[i].fromStatus &&
                    effectiveItems[j].toStatus == items[i].toStatus) {
                    effectiveItems[j].quantity += items[i].quantity;
                    merged = true;
                    break;
                }
            }
            if (!merged) effectiveItems.push_back(items[i]);
        }

        if ((reason == "STOCKTAKE_DIFF" || reason == "STOCK_DIFF") && sourceCheckCode.empty()) {
            return OperationResult{false, "Điều chỉnh do lệch kiểm kê bắt buộc phải có mã đợt kiểm kê tham chiếu.", 0};
        }

        if (const Table* rTable = db->getTable("reason")) {
            if (!rTable->contains("reason", Value(reason))) {
                return OperationResult{false, "Lý do điều chỉnh '" + schema_i18n::reasonVi(reason) + "' không tồn tại trong hệ thống.", 0};
            }
        }

        if (!sourceCheckCode.empty()) {
            Vector<int> pids;
            pids.reserve(effectiveItems.size());
            for (size_t i = 0; i < effectiveItems.size(); ++i) pids.push_back(effectiveItems[i].productId);
            OperationResult scopeRes = validateCheckProductScope(db, sourceCheckCode, pids);
            if (!scopeRes) return scopeRes;
        }

        const Table* adjTbl = db->getTable("adjustment_movement");
        const Table* detTbl = db->getTable("adjust_movement_detail");
        const Table* prodTbl = db->getTable("product");
        if (!adjTbl || !detTbl || !prodTbl) {
            return OperationResult{false, "Dữ liệu phiếu điều chỉnh không đầy đủ.", 0};
        }

        for (size_t i = 0; i < effectiveItems.size(); ++i) {
            const auto& item = effectiveItems[i];
            if (item.quantity <= 0) {
                return OperationResult{false, "Số lượng điều chỉnh phải lớn hơn 0.", 0};
            }
            if (!prodTbl->getRecordById(item.productId)) {
                return OperationResult{false, "Sản phẩm không tồn tại trong danh mục.", 0};
            }
            if (item.fromStatus == item.toStatus) {
                return OperationResult{false, "Trạng thái nguồn và trạng thái đích không được trùng nhau.", 0};
            }
            if (!isInternalUnitStatus(item.fromStatus)) {
                return OperationResult{false, "Trạng thái nguồn '" + schema_i18n::statusVi(item.fromStatus) + "' không hợp lệ.", 0};
            }
            if (!isInternalUnitStatus(item.toStatus)) {
                return OperationResult{false, "Trạng thái đích '" + schema_i18n::statusVi(item.toStatus) + "' không hợp lệ (không được là 'Đã xuất').", 0};
            }
            if (reason == "DAMAGED" && item.toStatus != "SCRAPPED") {
                return OperationResult{false, "Khi lý do điều chỉnh là Hư hỏng, trạng thái đích chỉ được phép là 'Lỗi/hỏng'.", 0};
            }
        }

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        std::string adjCode = generateUniqueAdjustCode(db, reason);
        Record adjRec;
        adjRec.set("adjust_code", adjCode);
        adjRec.set("source_code", nullableStr(sourceCheckCode));
        adjRec.set("reason", reason);
        adjRec.set("adjusted_at", adjustedAt);
        adjRec.set("status", std::string("PENDING"));
        adjRec.set("note", note);

        OperationResult rAdj = db->insertRecord("adjustment_movement", adjRec);
        if (!rAdj) return rAdj;

        int adjId = findIdByUniqueCol(adjTbl, "adjust_code", Value(adjCode), "adjust_id");
        if (adjId <= 0) {
            return OperationResult{false, "Không thể tìm lại phiếu điều chỉnh vừa tạo.", 0};
        }

        for (size_t i = 0; i < effectiveItems.size(); ++i) {
            const auto& item = effectiveItems[i];
            Record dRec;
            dRec.set("adjust_id", adjId);
            dRec.set("product_id", item.productId);
            dRec.set("from_status", item.fromStatus);
            dRec.set("to_status", item.toStatus);
            dRec.set("adjust_quantity", item.quantity);
            dRec.set("actual_quantity", 0);

            OperationResult rDet = db->insertRecord("adjust_movement_detail", dRec);
            if (!rDet) return rDet;
        }

        tx.commit();
        return OperationResult{true, "Tạo phiếu điều chỉnh trạng thái thành công! Mã: " + adjCode, adjId};
    }

    OperationResult createAdjustmentsFromCheck(
        Database* db,
        int checkId,
        const std::string& actionDate
    ) {
        if (!db || checkId <= 0) return OperationResult{false, "Tham số kiểm kho không hợp lệ.", 0};
        const Table* chkTbl = db->getTable("inventory_check");
        const Table* cqTbl = db->getTable("inventory_check_quantity");
        if (!chkTbl || !cqTbl) return OperationResult{false, "Dữ liệu kiểm kê không khả dụng.", 0};

        const Record* chkRec = chkTbl->getRecordById(checkId);
        if (!chkRec) return OperationResult{false, "Không tìm thấy đợt kiểm kê tương ứng.", 0};

        if (getStr(chkRec, "status") != "COMPLETED") {
            return OperationResult{false, "Chỉ có thể tạo đơn điều chỉnh sau khi đợt kiểm kê đã được chuyển sang trạng thái Hoàn thành.", 0};
        }

        std::string checkCode = getStr(chkRec, "check_code");
        HashMap<int, int> inMap, outMap;
        struct ShiftKey { int pid; std::string fromSt; std::string toSt; };
        Vector<ShiftKey> shiftKeys;
        Vector<int> shiftCounts;

        if (const Table* cuTbl = db->getTable("inventory_check_unit")) {
            for (const auto& cu : cuTbl->view("check_id", Value(checkId))) {
                std::string sysSt = getStr(cu, "system_status");
                std::string scanSt = getStr(cu, "scanned_status");
                int cqId = getInt(cu, "check_quantity_id", 0);
                int pid = getInt(cqTbl->getRecordById(cqId), "product_id", 0);
                if (pid <= 0) continue;

                // Strict No-Netting Classification (Rule 5.2.2)
                if (sysSt == "OUT" || sysSt.empty()) {
                    if (!scanSt.empty() && scanSt != "OUT") inMap[pid] = (inMap.contains(pid) ? inMap[pid] : 0) + 1;
                } else if (scanSt.empty() || scanSt == "OUT") {
                    outMap[pid] = (outMap.contains(pid) ? outMap[pid] : 0) + 1;
                } else if (sysSt != scanSt) {
                    bool found = false;
                    for (size_t sk = 0; sk < shiftKeys.size(); ++sk) {
                        if (shiftKeys[sk].pid == pid && shiftKeys[sk].fromSt == sysSt && shiftKeys[sk].toSt == scanSt) {
                            shiftCounts[sk]++;
                            found = true;
                            break;
                        }
                    }
                    if (!found) {
                        shiftKeys.push_back({pid, sysSt, scanSt});
                        shiftCounts.push_back(1);
                    }
                }
            }
        }

        Vector<Pair<int, int>> inboundItems, outboundItems;
        Vector<AdjustMovementItem> movements;
        for (const auto& kv : inMap) if (kv.second > 0) inboundItems.push_back({kv.first, kv.second});
        for (const auto& kv : outMap) if (kv.second > 0) outboundItems.push_back({kv.first, kv.second});
        for (size_t sk = 0; sk < shiftKeys.size(); ++sk) {
            movements.push_back({shiftKeys[sk].pid, shiftKeys[sk].fromSt, shiftKeys[sk].toSt, shiftCounts[sk]});
        }

        int createdCount = 0;
        std::string resultMsg = "Kết quả tạo điều chỉnh từ đợt kiểm kho " + checkCode + ":\\n";

        auto appendResult = [&](const OperationResult& res, const std::string& okLine, const std::string& errPrefix) {
            if (res.success) {
                createdCount++;
                resultMsg += okLine;
            } else {
                resultMsg += errPrefix + res.message + "\\n";
            }
        };

        if (!inboundItems.empty()) {
            appendResult(
                createInboundOrder(db, "ADJUSTMENT_IN", "", inboundItems, actionDate, actionDate,
                    "Điều chỉnh nhập kho tự động từ đợt kiểm kho " + checkCode, checkCode),
                "- Đã tạo đơn nhập điều chỉnh.\\n", "- Lỗi tạo đơn nhập điều chỉnh: "
            );
        }
        if (!outboundItems.empty()) {
            appendResult(
                createOutboundOrder(db, "ADJUSTMENT_OUT", "", outboundItems, actionDate, actionDate,
                    "Điều chỉnh xuất kho tự động từ đợt kiểm kho " + checkCode, checkCode),
                "- Đã tạo đơn xuất điều chỉnh.\\n", "- Lỗi tạo đơn xuất điều chỉnh: "
            );
        }
        if (!movements.empty()) {
            appendResult(
                createAdjustmentMovement(db, checkCode, "STOCKTAKE_DIFF", actionDate, movements,
                    "Điều chỉnh trạng thái linh kiện từ đợt kiểm kê " + checkCode),
                "- Đã tạo phiếu điều chỉnh trạng thái.\\n", "- Lỗi tạo phiếu điều chỉnh: "
            );
        }

        if (createdCount == 0 && inboundItems.empty() && outboundItems.empty()) {
            return OperationResult{true, "Số lượng kiểm kê khớp hoàn toàn với hệ thống. Không cần tạo đơn điều chỉnh.", 0};
        }
        return OperationResult{createdCount > 0, resultMsg, createdCount};
    }
}

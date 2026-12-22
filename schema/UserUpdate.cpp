#include "UserUpdate.h"
#include "UserCommon.h"
#include "UserCreate.h"
#include "UserQuery.h"
#include "SchemaLocalization.h"
#include <algorithm>

namespace user_update
{
    using user_internal::TxGuard;
    using user_internal::getBool;
    using user_internal::getInt;
    using user_internal::getStr;
    using user_internal::nullableStr;
    using user_internal::getTodayDateStr;
    using user_internal::getInboundTxnId;
    using user_internal::getOutboundTxnId;
    using user_internal::findIdByUniqueCol;
    using user_internal::getProductCodeLabel;
    using user_internal::isInternalUnitStatus;
    using user_internal::isCompletedStatus;
    using user_internal::isCancelledStatus;
    using user_internal::isTerminalStatus;
    using user_internal::ProductStock;
    using user_internal::readProductStock;
    using user_internal::shiftProductStock;
    using user_internal::checkStockFreeze;
    using user_internal::checkStockFreezeSingle;
    using user_internal::validateCheckProductScope;
    using user_internal::logStatusHistory;
    using user_internal::createAdjustmentOrderSkeleton;

    namespace {

        bool hasInventoryCheckScannedProgress(Database* db, int checkId)
        {
            if (!db || checkId <= 0) return false;
            if (const Table* cuTbl = db->getTable("inventory_check_unit")) {
                for (const auto& u : cuTbl->view("check_id", Value(checkId))) {
                    std::string scanSt = getStr(u, "scanned_status");
                    if (!scanSt.empty() && scanSt != "UNCHECKED") return true;
                    std::string sysSt = getStr(u, "system_status");
                    if (sysSt.empty() || sysSt == "OUT") return true;
                }
            }
            if (const Table* cqTbl = db->getTable("inventory_check_quantity")) {
                for (const auto& cq : cqTbl->view("check_id", Value(checkId))) {
                    if (getInt(cq, "actual_available_quan") > 0 ||
                        getInt(cq, "actual_warranty_quan") > 0 ||
                        getInt(cq, "actual_scrapped_quan") > 0) {
                        return true;
                    }
                }
            }
            return false;
        }

        OperationResult updateSingleColumn(
            Database* db,
            const std::string& tableName,
            int recordId,
            const std::string& colName,
            const Value& value
        ) {
            Vector<std::string> cols;
            cols.push_back(colName);
            Vector<Value> vals;
            vals.push_back(value);
            return updateRecord(db, tableName, recordId, cols, vals);
        }

        OperationResult logIsSoldChange(
            Database* db,
            int productId,
            bool oldSold,
            bool newSold,
            const std::string& dateStr = ""
        ) {
            if (!db || !db->getTable("is_sold_changing")) {
                return OperationResult{true, "", 0};
            }
            Record hRec;
            hRec.set("product_id", productId);
            hRec.set("date", dateStr.empty() ? getTodayDateStr() : dateStr);
            hRec.set("old_status", oldSold);
            hRec.set("new_status", newSold);
            return db->insertRecord("is_sold_changing", hRec);
        }

        void recalcCheckQuantityActuals(Database* db, int checkQuantityId)
        {
            const Table* cuTbl = db ? db->getTable("inventory_check_unit") : nullptr;
            if (!cuTbl) return;
            int actAvail = 0, actWarr = 0, actScrap = 0;
            for (const auto& u : cuTbl->view("check_quantity_id", Value(checkQuantityId))) {
                std::string st = getStr(u, "scanned_status");
                if (st == "AVAILABLE") actAvail++;
                else if (st == "WARRANTY") actWarr++;
                else if (st == "SCRAPPED") actScrap++;
            }
            Record cqUp;
            cqUp.set("actual_available_quan", actAvail);
            cqUp.set("actual_warranty_quan", actWarr);
            cqUp.set("actual_scrapped_quan", actScrap);
            db->update("inventory_check_quantity", checkQuantityId, cqUp);
        }

        void promoteCheckIfPending(Database* db, int checkId)
        {
            if (!db || checkId <= 0) return;
            const Table* chkTbl = db->getTable("inventory_check");
            const Record* chk = chkTbl ? chkTbl->getRecordById(checkId) : nullptr;
            if (chk && getStr(chk, "status") == "PENDING") {
                Record chkUp;
                chkUp.set("status", std::string("PROCESSING"));
                db->update("inventory_check", checkId, chkUp);
            }
        }

        OperationResult moveUnitStatus(
            Database* db,
            int unitId,
            const std::string& fromSt,
            const std::string& toSt,
            int adjustId
        ) {
            Record uUp;
            uUp.set("status", toSt);
            OperationResult rU = db->update("unit_inventory", unitId, uUp);
            if (!rU) return rU;
            return logStatusHistory(db, unitId, fromSt, toSt, adjustId, "ADJUSTMENT");
        }

        // ========================================================
        // updateRecord() VALIDATION & SIDE-EFFECT HELPERS
        // ========================================================

        OperationResult validateTableConstraints(
            const Table* table,
            const std::string& pkCol,
            int recordId,
            const Vector<std::string>& cols,
            const Vector<Value>& vals
        ) {
            for (size_t i = 0; i < cols.size(); ++i) {
                const std::string& colName = cols[i];
                const Value& val = vals[i];

                if (!table->getColumn(colName)) {
                    return OperationResult{false, "Trường dữ liệu cần cập nhật không hợp lệ.", 0};
                }
                if (colName == pkCol) {
                    return OperationResult{false, "Không được phép chỉnh sửa cột khóa chính '" + pkCol + "'.", 0};
                }
                if (table->isColumnNotNull(colName) && isNull(val)) {
                    return OperationResult{false, "Trường '" + colName + "' bắt buộc nhập, không thể để trống.", 0};
                }
                if (table->isColumnUnique(colName) && !isNull(val) &&
                    !(std::holds_alternative<std::string>(val) && std::get<std::string>(val).empty())) {
                    for (const auto& mRec : table->view(colName, val)) {
                        if (getInt(mRec, pkCol, -1) == recordId) continue;
                        return OperationResult{false, "Giá trị cập nhật của trường '" + colName + "' đã tồn tại (bị trùng lặp).", 0};
                    }
                }
            }
            return OperationResult{true, "", 0};
        }

        OperationResult validateTransactionUpdate(
            Database* db,
            bool isInbound,
            int recordId,
            const Record& oldRecord,
            const Vector<std::string>& cols,
            const Vector<Value>& vals
        ) {
            std::string oldSt = getStr(oldRecord, "status");
            if (isCompletedStatus(oldSt)) {
                return OperationResult{false, "Đơn giao dịch đã ở trạng thái Hoàn thành (đã khóa vĩnh viễn), không thể chỉnh sửa trạng thái hoặc ghi chú.", 0};
            }
            if (oldSt == "CANCELLED") {
                return OperationResult{false, "Đơn giao dịch đã ở trạng thái Đã hủy (đã khóa vĩnh viễn), không thể chỉnh sửa trạng thái hoặc ghi chú.", 0};
            }

            const char* batchTblName = isInbound ? "delivery" : "shipment";
            const char* batchDetTblName = isInbound ? "delivery_detail" : "shipment_detail";
            const char* txnFkCol = isInbound ? "inbound_transaction_id" : "outbound_transaction_id";
            const char* batchPkCol = isInbound ? "delivery_id" : "shipment_id";
            const char* batchCodeCol = isInbound ? "delivery_code" : "shipment_code";
            const char* doneAltStatus = isInbound ? "DELIVERED" : "SHIPPED";

            for (size_t i = 0; i < cols.size(); ++i) {
                const std::string& col = cols[i];
                if (col != "status" && col != "note") {
                    return OperationResult{false, "Chỉ được phép cập nhật trạng thái hoặc ghi chú của đơn giao dịch.", 0};
                }
                if (col != "status") continue;

                std::string newSt = std::holds_alternative<std::string>(vals[i]) ? std::get<std::string>(vals[i]) : "";
                if (newSt == "CANCELLED") {
                    if (oldSt != "PENDING") {
                        return OperationResult{false, "Chỉ được phép hủy đơn hàng khi đơn đang ở trạng thái Chờ xử lý.", 0};
                    }
                    const Table* bTbl = db->getTable(batchTblName);
                    const Table* bdTbl = db->getTable(batchDetTblName);
                    if (bTbl) {
                        for (const auto& b : bTbl->view(txnFkCol, Value(recordId))) {
                            std::string bSt = getStr(b, "status");
                            if (bSt == "COMPLETED" || bSt == doneAltStatus) {
                                return OperationResult{
                                    false,
                                    isInbound ? "Không thể hủy đơn hàng: Đã có đợt nhận/xuất hoàn thành."
                                              : "Không thể hủy đơn giao dịch: Đã có đợt xuất hàng hoàn tất.",
                                    0
                                };
                            }
                            int bId = getInt(b, batchPkCol, -1);
                            if (bdTbl && bId >= 0) {
                                for (const auto& bd : bdTbl->view(batchPkCol, Value(bId))) {
                                    if (getInt(bd, "actual_quantity") > 0) {
                                        return OperationResult{
                                            false,
                                            isInbound ? "Không thể hủy đơn giao dịch: Đã có linh kiện được ghi nhận thực tế."
                                                      : "Không thể hủy đơn giao dịch: Đã có linh kiện được xuất thực tế.",
                                            0
                                        };
                                    }
                                }
                            }
                        }
                    }
                } else if (newSt == "COMPLETED") {
                    if (oldSt != "PROCESSING") {
                        return OperationResult{false, "Chỉ được hoàn thành đơn hàng khi đơn đang ở trạng thái Đang xử lý.", 0};
                    }
                    if (const Table* bTbl = db->getTable(batchTblName)) {
                        for (const auto& b : bTbl->view(txnFkCol, Value(recordId))) {
                            std::string bSt = getStr(b, "status");
                            if (bSt != "COMPLETED" && bSt != doneAltStatus && bSt != "CANCELLED") {
                                return OperationResult{
                                    false,
                                    std::string(isInbound ? "Không thể hoàn thành đơn nhập kho: Đợt nhận hàng ["
                                                          : "Không thể hoàn thành đơn xuất kho: Đợt xuất hàng [") +
                                        getStr(b, batchCodeCol) + "] vẫn đang ở trạng thái " +
                                        schema_i18n::statusVi(bSt) +
                                        (isInbound ? ". Vui lòng hoàn thành hoặc hủy toàn bộ các đợt nhận hàng trước."
                                                   : ". Vui lòng hoàn thành hoặc hủy toàn bộ các đợt xuất hàng trước."),
                                    0
                                };
                            }
                        }
                    }
                } else if (newSt == "PENDING" && oldSt != "PENDING") {
                    return OperationResult{false, "Không thể chuyển ngược trạng thái đơn hàng về Chờ xử lý.", 0};
                }
            }
            return OperationResult{true, "", 0};
        }

        OperationResult validateLogisticsUpdate(
            Database* db,
            bool isInbound,
            int recordId,
            const Record& oldRecord,
            const Vector<std::string>& cols,
            const Vector<Value>& vals
        ) {
            const char* parentTblName = isInbound ? "inbound_transaction" : "outbound_transaction";
            const char* detTblName = isInbound ? "delivery_detail" : "shipment_detail";
            const char* detFkCol = isInbound ? "delivery_id" : "shipment_id";
            const char* dateCol = isInbound ? "delivery_at" : "ship_at";
            const char* activeSt = isInbound ? "RECEIVING" : "PICKING";
            const char* batchLabel = isInbound ? "đợt nhận hàng" : "đợt xuất hàng";
            const char* activeLabel = isInbound ? "Đang nhận hàng" : "Đang lấy hàng";

            int parentId = isInbound ? getInboundTxnId(oldRecord) : getOutboundTxnId(oldRecord);
            const Table* parentTbl = db->getTable(parentTblName);
            const Record* parentRec = (parentTbl && parentId != -1) ? parentTbl->getRecordById(parentId) : nullptr;
            if (parentRec) {
                std::string pSt = getStr(parentRec, "status");
                if (pSt == "COMPLETED" || pSt == "CANCELLED") {
                    return OperationResult{
                        false,
                        "Đơn hàng (" + schema_i18n::statusVi(pSt) + ") đã hoàn tất hoặc bị hủy. Toàn bộ các " +
                            batchLabel + " đã bị khóa vĩnh viễn.",
                        0
                    };
                }
            }

            std::string oldSt = getStr(oldRecord, "status");
            for (size_t i = 0; i < cols.size(); ++i) {
                const std::string& col = cols[i];
                if (col != "status" && col != dateCol) {
                    return OperationResult{
                        false,
                        isInbound ? "Chỉ được phép chỉnh sửa trạng thái và ngày giao nhận thực tế của đợt nhận hàng."
                                  : "Chỉ được phép chỉnh sửa trạng thái và ngày xuất thực tế của đợt xuất hàng.",
                        0
                    };
                }
                if (col == "status") {
                    std::string newSt = std::holds_alternative<std::string>(vals[i]) ? std::get<std::string>(vals[i]) : "";
                    if (isCompletedStatus(oldSt) && newSt != "COMPLETED") {
                        return OperationResult{false, std::string(isInbound ? "Đợt nhận hàng" : "Đợt xuất hàng") + " đã ở trạng thái Hoàn thành, không thể chuyển ngược trạng thái.", 0};
                    }
                    if (oldSt == "CANCELLED" && newSt != "CANCELLED") {
                        return OperationResult{false, std::string(isInbound ? "Đợt nhận hàng" : "Đợt xuất hàng") + " đã ở trạng thái Đã hủy, trạng thái bị khóa vĩnh viễn.", 0};
                    }
                    if (newSt == "PENDING" && oldSt != "PENDING") {
                        return OperationResult{false, std::string("Không thể chuyển ngược trạng thái ") + batchLabel + " về Chờ xử lý.", 0};
                    }
                    if (newSt == "COMPLETED" && oldSt != activeSt && !isCompletedStatus(oldSt)) {
                        return OperationResult{
                            false,
                            std::string("Chỉ được hoàn thành ") + batchLabel + " khi đợt đang ở trạng thái " + activeLabel + ".",
                            0
                        };
                    }
                    if (newSt == "CANCELLED") {
                        if (oldSt != "PENDING") {
                            return OperationResult{false, std::string("Chỉ được phép hủy ") + batchLabel + " khi đợt đang ở trạng thái Chờ xử lý.", 0};
                        }
                        if (const Table* detTbl = db->getTable(detTblName)) {
                            for (const auto& d : detTbl->view(detFkCol, Value(recordId))) {
                                int act = getInt(d, "actual_quantity");
                                if (act > 0) {
                                    return OperationResult{
                                        false,
                                        std::string("Không thể hủy ") + batchLabel +
                                            (isInbound ? ": Đã có linh kiện được ghi nhận thực tế (" : ": Đã có linh kiện được xuất thực tế (") +
                                            std::to_string(act) + " cái).",
                                        0
                                    };
                                }
                            }
                        }
                    }
                } else if (col == dateCol && std::holds_alternative<std::string>(vals[i]) && parentRec) {
                    std::string newDate = std::get<std::string>(vals[i]);
                    std::string orderAt = getStr(parentRec, "order_at");
                    if (!orderAt.empty() && newDate < orderAt) {
                        return OperationResult{
                            false,
                            std::string(isInbound ? "Ngày giao nhận thực tế (" : "Ngày xuất hàng thực tế (") +
                                newDate + ") không được sớm hơn ngày đặt hàng (" + orderAt + ").",
                            0
                        };
                    }
                }
            }
            return OperationResult{true, "", 0};
        }

        OperationResult validateInventoryCheckUpdate(
            Database* db,
            int recordId,
            const Record& oldRecord,
            const Vector<std::string>& cols,
            const Vector<Value>& vals
        ) {
            std::string oldSt = getStr(oldRecord, "status");
            if (isCompletedStatus(oldSt)) {
                return OperationResult{false, "Đợt kiểm kho đã hoàn thành, không thể chỉnh sửa.", 0};
            }
            if (isCancelledStatus(oldSt)) {
                return OperationResult{false, "Đợt kiểm kho đã bị hủy, trạng thái bị khóa vĩnh viễn.", 0};
            }
            for (size_t i = 0; i < cols.size(); ++i) {
                if (cols[i] != "status" && cols[i] != "note") {
                    return OperationResult{false, "Chỉ được phép cập nhật trạng thái hoặc ghi chú của đợt kiểm kho.", 0};
                }
                if (cols[i] != "status") continue;
                std::string newSt = std::holds_alternative<std::string>(vals[i]) ? std::get<std::string>(vals[i]) : "";
                if (newSt != "PENDING" && newSt != "PROCESSING" && newSt != "COMPLETED" && newSt != "CANCELLED") {
                    return OperationResult{false, "Trạng thái kiểm kho '" + schema_i18n::statusVi(newSt) + "' không hợp lệ.", 0};
                }
                if (newSt == "PENDING" && oldSt != "PENDING") {
                    return OperationResult{false, "Không thể chuyển ngược trạng thái đợt kiểm kê về Chờ xử lý.", 0};
                }
                if (newSt == "CANCELLED") {
                    if (oldSt != "PENDING") {
                        return OperationResult{false, "Chỉ được phép hủy đợt kiểm kê khi đang ở trạng thái Chờ xử lý.", 0};
                    }
                    if (hasInventoryCheckScannedProgress(db, recordId)) {
                        return OperationResult{false, "Không thể hủy đợt kiểm kho: Đã có linh kiện hoặc số lượng kiểm đếm được ghi nhận.", 0};
                    }
                }
            }
            return OperationResult{true, "", 0};
        }

        OperationResult validateAdjustmentMovementUpdate(
            Database* db,
            int recordId,
            const Record& oldRecord,
            const Vector<std::string>& cols,
            const Vector<Value>& vals
        ) {
            std::string oldSt = getStr(oldRecord, "status");
            if (isCompletedStatus(oldSt)) {
                return OperationResult{false, "Phiếu điều chỉnh đã ở trạng thái Hoàn thành (đã khóa vĩnh viễn), không thể chỉnh sửa trạng thái hoặc ghi chú.", 0};
            }
            if (oldSt == "CANCELLED") {
                return OperationResult{false, "Phiếu điều chỉnh đã ở trạng thái Đã hủy (đã khóa vĩnh viễn), không thể chỉnh sửa trạng thái hoặc ghi chú.", 0};
            }
            for (size_t i = 0; i < cols.size(); ++i) {
                if (cols[i] != "status" && cols[i] != "note") {
                    return OperationResult{false, "Chỉ được phép cập nhật trạng thái hoặc ghi chú của phiếu điều chỉnh.", 0};
                }
                if (cols[i] != "status") continue;
                std::string newSt = std::holds_alternative<std::string>(vals[i]) ? std::get<std::string>(vals[i]) : "";
                if (newSt == "CANCELLED") {
                    if (oldSt != "PENDING") {
                        return OperationResult{false, "Chỉ được phép hủy phiếu điều chỉnh khi phiếu đang ở trạng thái Chờ xử lý.", 0};
                    }
                    if (const Table* detTbl = db->getTable("adjust_movement_detail")) {
                        for (const auto& d : detTbl->view("adjust_id", Value(recordId))) {
                            if (getInt(d, "actual_quantity") > 0) {
                                return OperationResult{false, "Không thể hủy phiếu điều chỉnh: Đã có linh kiện được điều chỉnh trạng thái.", 0};
                            }
                        }
                    }
                } else if (newSt == "PENDING" && oldSt != "PENDING") {
                    return OperationResult{false, "Không thể chuyển ngược trạng thái phiếu điều chỉnh về Chờ xử lý.", 0};
                }
            }
            return OperationResult{true, "", 0};
        }

        OperationResult validateProductUpdate(
            Database* db,
            int recordId,
            const Record& oldRecord,
            const Vector<std::string>& cols,
            const Vector<Value>& vals
        ) {
            for (size_t i = 0; i < cols.size(); ++i) {
                if (cols[i] != "is_sold") continue;
                bool newSold = std::holds_alternative<bool>(vals[i]) ? std::get<bool>(vals[i]) : true;
                bool oldSold = getBool(oldRecord, "is_sold", true);
                if (oldSold == newSold) continue;

                OperationResult freezeRes = checkStockFreezeSingle(db, recordId, "Tạm khóa thay đổi trạng thái kinh doanh.");
                if (!freezeRes) return freezeRes;

                if (!newSold) {
                    int total = readProductStock(&oldRecord).total();
                    if (total > 0) {
                        return OperationResult{false, "Không thể chuyển trạng thái sang Ngừng kinh doanh: Sản phẩm vẫn còn tồn kho (" + std::to_string(total) + " cái).", 0};
                    }
                }
            }
            return OperationResult{true, "", 0};
        }

        OperationResult validateDomainUpdate(
            Database* db,
            const std::string& tableName,
            int recordId,
            const Record& oldRecord,
            const Vector<std::string>& cols,
            const Vector<Value>& vals
        ) {
            if (tableName == "inbound_transaction") return validateTransactionUpdate(db, true, recordId, oldRecord, cols, vals);
            if (tableName == "outbound_transaction") return validateTransactionUpdate(db, false, recordId, oldRecord, cols, vals);
            if (tableName == "delivery") return validateLogisticsUpdate(db, true, recordId, oldRecord, cols, vals);
            if (tableName == "shipment") return validateLogisticsUpdate(db, false, recordId, oldRecord, cols, vals);
            if (tableName == "inventory_check") return validateInventoryCheckUpdate(db, recordId, oldRecord, cols, vals);
            if (tableName == "adjustment_movement") return validateAdjustmentMovementUpdate(db, recordId, oldRecord, cols, vals);
            if (tableName == "product") return validateProductUpdate(db, recordId, oldRecord, cols, vals);

            if (tableName == "inventory_check_quantity") {
                for (size_t i = 0; i < cols.size(); ++i) {
                    const std::string& col = cols[i];
                    if (col == "check_id" || col == "product_id" || col == "system_available_quan" ||
                        col == "system_warranty_quan" || col == "system_scrapped_quan") {
                        return OperationResult{false, "Không thể sửa đổi phạm vi hoặc số lượng hệ thống của đợt kiểm kê.", 0};
                    }
                }
            } else if (tableName == "inventory_check_unit") {
                for (size_t i = 0; i < cols.size(); ++i) {
                    if (cols[i] != "scanned_status") {
                        return OperationResult{false, "Chỉ được phép cập nhật trạng thái quét cho linh kiện kiểm kê.", 0};
                    }
                }
            } else if (tableName == "adjust_movement_detail") {
                for (size_t i = 0; i < cols.size(); ++i) {
                    if (cols[i] != "actual_quantity") {
                        return OperationResult{false, "Không thể sửa đổi thông tin chi tiết điều chỉnh đã khai báo.", 0};
                    }
                }
            } else if (tableName == "inbound_detail" || tableName == "delivery_detail" ||
                       tableName == "outbound_detail" || tableName == "shipment_detail" ||
                       tableName == "status_history") {
                return OperationResult{false, "Dữ liệu chi tiết và lịch sử không được phép sửa đổi trực tiếp.", 0};
            } else if (tableName == "customer") {
                for (size_t i = 0; i < cols.size(); ++i) {
                    if (cols[i] == "customer_code" || cols[i] == "customer_id" || cols[i] == "type") {
                        return OperationResult{false, "Không được phép thay đổi mã khách hàng, ID hoặc loại khách hàng.", 0};
                    }
                }
            } else if (tableName == "brand") {
                for (size_t i = 0; i < cols.size(); ++i) {
                    if (cols[i] == "code") {
                        const Table* prodTable = db->getTable("product");
                        std::string bName = getStr(oldRecord, "brand");
                        if (prodTable && !bName.empty() && prodTable->contains("brand", Value(bName))) {
                            return OperationResult{false, "Không được phép sửa mã thương hiệu khi đã có sản phẩm trong danh mục.", 0};
                        }
                    }
                }
            }
            return OperationResult{true, "", 0};
        }

        void applyPostUpdateSideEffects(
            Database* db,
            const std::string& tableName,
            int recordId,
            const Record& oldRecord,
            const Vector<std::string>& cols,
            const Vector<Value>& vals
        ) {
            if (tableName == "product") {
                for (size_t i = 0; i < cols.size(); ++i) {
                    if (cols[i] != "is_sold") continue;
                    bool newSold = std::holds_alternative<bool>(vals[i]) ? std::get<bool>(vals[i]) : true;
                    bool oldSold = getBool(oldRecord, "is_sold", true);
                    if (oldSold != newSold) logIsSoldChange(db, recordId, oldSold, newSold);
                    return;
                }
            }

            if (tableName == "inbound_transaction" || tableName == "outbound_transaction") {
                bool isInbound = (tableName == "inbound_transaction");
                for (size_t i = 0; i < cols.size(); ++i) {
                    if (cols[i] != "status") continue;
                    if (std::holds_alternative<std::string>(vals[i]) && std::get<std::string>(vals[i]) == "CANCELLED") {
                        const char* bTblName = isInbound ? "delivery" : "shipment";
                        const char* fkCol = isInbound ? "inbound_transaction_id" : "outbound_transaction_id";
                        const char* pkCol = isInbound ? "delivery_id" : "shipment_id";
                        if (const Table* bTbl = db->getTable(bTblName)) {
                            for (const auto& b : bTbl->view(fkCol, Value(recordId))) {
                                std::string bSt = getStr(b, "status");
                                if (bSt != "COMPLETED" && bSt != "CANCELLED") {
                                    Record bUp;
                                    bUp.set("status", std::string("CANCELLED"));
                                    db->update(bTblName, getInt(b, pkCol), bUp);
                                }
                            }
                        }
                    }
                    return;
                }
            }

            // Bottom-up auto-promotion: active/completed child batch promotes parent PENDING -> PROCESSING
            if (tableName == "delivery" || tableName == "shipment") {
                bool isInbound = (tableName == "delivery");
                const char* activeSt = isInbound ? "RECEIVING" : "PICKING";
                const char* parentTblName = isInbound ? "inbound_transaction" : "outbound_transaction";
                for (size_t i = 0; i < cols.size(); ++i) {
                    if (cols[i] != "status") continue;
                    std::string newSt = std::holds_alternative<std::string>(vals[i]) ? std::get<std::string>(vals[i]) : "";
                    if (newSt == activeSt || newSt == "COMPLETED") {
                        int parentId = isInbound ? getInboundTxnId(oldRecord) : getOutboundTxnId(oldRecord);
                        const Table* parentTbl = db->getTable(parentTblName);
                        const Record* parentRec = (parentTbl && parentId > 0) ? parentTbl->getRecordById(parentId) : nullptr;
                        if (parentRec && getStr(parentRec, "status") == "PENDING") {
                            Record pUp;
                            pUp.set("status", std::string("PROCESSING"));
                            db->update(parentTblName, parentId, pUp);
                        }
                    }
                    return;
                }
            }
        }

        OperationResult validateOutboundUnitStatus(const std::string& outType, const std::string& sn, const std::string& curStatus)
        {
            if (outType == "SELLING" || outType == "SEL") {
                if (curStatus != "AVAILABLE") {
                    return OperationResult{false, "Linh kiện serial '" + sn + "' đang có trạng thái '" + schema_i18n::statusVi(curStatus) +
                        "', không thỏa mãn điều kiện 'Khả dụng' của đơn bán hàng.", 0};
                }
            } else if (outType == "WARRANTY_RETURN" || outType == "WRT") {
                if (curStatus != "SCRAPPED" && curStatus != "WARRANTY") {
                    return OperationResult{false, "Linh kiện serial '" + sn + "' đang có trạng thái '" + schema_i18n::statusVi(curStatus) +
                        "', không thỏa mãn điều kiện 'Lỗi/hỏng' hoặc 'Bảo hành' của đơn gửi bảo hành hãng.", 0};
                }
            } else if (outType == "WARRANTY_REPLACEMENT_TO_CUSTOMER" || outType == "WRC") {
                if (curStatus != "AVAILABLE" && curStatus != "WARRANTY") {
                    return OperationResult{false, "Linh kiện serial '" + sn + "' đang có trạng thái '" + schema_i18n::statusVi(curStatus) +
                        "', không thỏa mãn điều kiện 'Khả dụng' hoặc 'Bảo hành' của đơn đổi bảo hành khách.", 0};
                }
            } else if (curStatus == "OUT") {
                return OperationResult{false, "Linh kiện serial '" + sn + "' đã ở trạng thái 'Đã xuất'.", 0};
            }
            return OperationResult{true, "", 0};
        }

    } // anonymous namespace

    // ========================================================
    // GENERIC RECORD UPDATE & CONVENIENCE WRAPPERS
    // ========================================================

    std::string getPrimaryKeyColumn(const Table* table)
    {
        return table ? table->getPrimaryKeyColumn() : "";
    }

    OperationResult updateRecord(
        Database* db,
        const std::string& tableName,
        int recordId,
        const Vector<std::string>& modifiedColumns,
        const Vector<Value>& modifyingValues
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        const Table* table = db->getTable(tableName);
        if (!table) return OperationResult{false, "Dữ liệu yêu cầu không khả dụng.", 0};
        if (modifiedColumns.size() != modifyingValues.size()) {
            return OperationResult{false, "Số lượng cột và giá trị cần cập nhật không khớp.", 0};
        }

        std::string pkCol = getPrimaryKeyColumn(table);
        if (pkCol.empty()) return OperationResult{false, "Không tìm thấy thông tin định danh của dữ liệu.", 0};

        const Record* pOld = table->getRecordById(recordId);
        if (!pOld) return OperationResult{false, "Không tìm thấy dữ liệu tương ứng trong hệ thống.", 0};
        const Record oldRecord = *pOld;

        OperationResult cRes = validateTableConstraints(table, pkCol, recordId, modifiedColumns, modifyingValues);
        if (!cRes) return cRes;

        OperationResult dRes = validateDomainUpdate(db, tableName, recordId, oldRecord, modifiedColumns, modifyingValues);
        if (!dRes) return dRes;

        Record newValuesRecord;
        for (size_t i = 0; i < modifiedColumns.size(); ++i) {
            newValuesRecord.set(modifiedColumns[i], modifyingValues[i]);
        }

        OperationResult res = db->update(tableName, recordId, newValuesRecord);
        if (res.success) {
            applyPostUpdateSideEffects(db, tableName, recordId, oldRecord, modifiedColumns, modifyingValues);
        }
        return res;
    }

    OperationResult updateAdjustmentMovementStatus(Database* db, int adjustId, const std::string& newStatus)
    {
        if (!db || adjustId <= 0) return OperationResult{false, "Tham số không hợp lệ.", 0};
        return updateSingleColumn(db, "adjustment_movement", adjustId, "status", Value(newStatus));
    }

    OperationResult updateAdjustmentMovementNote(Database* db, int adjustId, const std::string& newNote)
    {
        if (!db || adjustId <= 0) return OperationResult{false, "Tham số không hợp lệ.", 0};
        return updateSingleColumn(db, "adjustment_movement", adjustId, "note", Value(newNote));
    }

    OperationResult updateInventoryCheckStatus(Database* db, int checkId, const std::string& newStatus)
    {
        if (!db || checkId <= 0) return OperationResult{false, "Tham số không hợp lệ.", 0};
        return updateSingleColumn(db, "inventory_check", checkId, "status", Value(newStatus));
    }

    OperationResult cancelAdjustmentMovement(Database* db, int adjustId)
    {
        return updateAdjustmentMovementStatus(db, adjustId, "CANCELLED");
    }

    OperationResult updateTransactionStatus(Database* db, const std::string& tableName, int transactionId, const std::string& newStatus)
    {
        return updateSingleColumn(db, tableName, transactionId, "status", Value(newStatus));
    }

    OperationResult updateTransactionNote(Database* db, const std::string& tableName, int transactionId, const std::string& newNote)
    {
        if (!db || transactionId <= 0) return OperationResult{false, "Tham số không hợp lệ.", 0};
        if (tableName != "inbound_transaction" && tableName != "outbound_transaction") {
            return OperationResult{false, "Loại đơn hàng không hợp lệ.", 0};
        }
        return updateSingleColumn(db, tableName, transactionId, "note", Value(newNote));
    }

    OperationResult updateLogisticsActualDate(Database* db, const std::string& tableName, int logisticsId, const std::string& actualDateStr)
    {
        if (tableName == "delivery") return updateSingleColumn(db, tableName, logisticsId, "delivery_at", Value(actualDateStr));
        if (tableName == "shipment") return updateSingleColumn(db, tableName, logisticsId, "ship_at", Value(actualDateStr));
        return OperationResult{false, "Loại đợt nhận/xuất không hợp lệ.", 0};
    }

    // ========================================================
    // PRODUCT, CUSTOMER & BRAND UPDATES
    // ========================================================

    OperationResult updateProductSellingStatus(
        Database* db,
        int productId,
        bool isSold,
        const std::string& dateStr
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        const Table* prodTable = db->getTable("product");
        if (!prodTable) return OperationResult{false, "Dữ liệu sản phẩm không khả dụng.", 0};

        const Record* pRec = prodTable->getRecordById(productId);
        if (!pRec) return OperationResult{false, "Không tìm thấy sản phẩm tương ứng trong danh mục.", 0};

        bool oldIsSold = getBool(pRec, "is_sold", true);
        if (oldIsSold == isSold) {
            return OperationResult{true, "Trạng thái kinh doanh không thay đổi.", 0};
        }

        OperationResult freezeRes = checkStockFreezeSingle(db, productId, "Tạm khóa thay đổi trạng thái kinh doanh.");
        if (!freezeRes) return freezeRes;

        if (!isSold) {
            int total = readProductStock(pRec).total();
            if (total > 0) {
                return OperationResult{false, "Không thể chuyển trạng thái sang Ngừng kinh doanh: Sản phẩm vẫn còn tồn kho (" + std::to_string(total) + " cái).", 0};
            }
        }

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        Record pUp;
        pUp.set("is_sold", isSold);
        OperationResult rUp = db->update("product", productId, pUp);
        if (!rUp) return rUp;

        OperationResult rH = logIsSoldChange(db, productId, oldIsSold, isSold, dateStr);
        if (!rH) return rH;

        tx.commit();
        return OperationResult{true, "Cập nhật trạng thái kinh doanh và ghi nhật ký lịch sử thành công!", 2};
    }

    OperationResult updateCustomerContact(
        Database* db,
        int customerId,
        const std::string& nameOrCompany,
        const std::string& phone,
        const std::string& email,
        const std::string& taxCode,
        const std::string& address
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        const Table* custTable = db->getTable("customer");
        if (!custTable) return OperationResult{false, "Dữ liệu khách hàng không khả dụng.", 0};

        const Record* cRec = custTable->getRecordById(customerId);
        if (!cRec) return OperationResult{false, "Không tìm thấy khách hàng tương ứng trong danh mục.", 0};

        if (customerId == 0 || getStr(cRec, "customer_code") == "BS-0000000") {
            return OperationResult{false, "Không thể sửa thông tin của khách hàng hệ thống mặc định (BS-0000000).", 0};
        }

        std::string custType = getStr(cRec, "type");
        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        if (!nameOrCompany.empty()) {
            Record cUp;
            cUp.set("name", nameOrCompany);
            OperationResult rName = db->update("customer", customerId, cUp);
            if (!rName) return rName;
        }

        if (custType == "individual") {
            Record iUp;
            if (!phone.empty()) iUp.set("phone_number", phone);
            iUp.set("email", nullableStr(email));
            if (!iUp.getValues().empty()) {
                OperationResult rInfo = db->update("individual_info", customerId, iUp);
                if (!rInfo) return rInfo;
            }
        } else if (custType == "business") {
            Record bUp;
            bUp.set("phone_number", nullableStr(phone));
            bUp.set("email", nullableStr(email));
            if (!taxCode.empty()) bUp.set("tax_code", taxCode);
            if (!address.empty()) bUp.set("address", address);
            if (!bUp.getValues().empty()) {
                OperationResult rInfo = db->update("business_info", customerId, bUp);
                if (!rInfo) return rInfo;
            }
        }

        tx.commit();
        return OperationResult{true, "Cập nhật thông tin khách hàng thành công.", 1};
    }

    OperationResult updateBrand(Database* db, int brandId, const std::string& newBrandName)
    {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        if (newBrandName.empty()) return OperationResult{false, "Tên thương hiệu không được để trống.", 0};
        const Table* brandTable = db->getTable("brand");
        if (!brandTable) return OperationResult{false, "Dữ liệu thương hiệu không khả dụng.", 0};
        if (!brandTable->getRecordById(brandId)) return OperationResult{false, "Không tìm thấy thương hiệu tương ứng.", 0};

        Record bUp;
        bUp.set("brand", newBrandName);
        return db->update("brand", brandId, bUp);
    }

    // ========================================================
    // SHIPMENT UNIT DISPATCHING
    // ========================================================

    static OperationResult dispatchUnitsForShipmentBatchInternal(
        Database* db,
        int shipmentId,
        const Vector<BatchDispatchUnitEntry>& entries,
        bool manageTransaction
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        if (entries.empty()) return OperationResult{false, "Danh sách serial xuất kho không được để trống.", 0};

        const Table* shipTable = db->getTable("shipment");
        const Table* shipDetTable = db->getTable("shipment_detail");
        const Table* outTxnTable = db->getTable("outbound_transaction");
        const Table* outDetTable = db->getTable("outbound_detail");
        const Table* unitTable = db->getTable("unit_inventory");
        const Table* histTable = db->getTable("status_history");
        const Table* prodTable = db->getTable("product");

        if (!shipTable || !shipDetTable || !outTxnTable || !outDetTable || !unitTable || !histTable || !prodTable) {
            return OperationResult{false, "Dữ liệu xuất kho không đầy đủ.", 0};
        }

        const Record* shipRec = shipTable->getRecordById(shipmentId);
        if (!shipRec) return OperationResult{false, "Không tìm thấy đợt xuất hàng tương ứng.", 0};

        std::string shipStatus = getStr(shipRec, "status");
        if (isTerminalStatus(shipStatus)) {
            return OperationResult{false, "Đợt xuất hàng này đã ở trạng thái Hoàn thành hoặc Đã hủy, không thể xuất thêm linh kiện.", 0};
        }

        int outTxnId = getOutboundTxnId(*shipRec);
        const Record* outTxnRec = outTxnTable->getRecordById(outTxnId);
        if (!outTxnRec) return OperationResult{false, "Không tìm thấy đơn xuất kho gốc của đợt xuất này.", 0};

        std::string outTxnSt = getStr(outTxnRec, "status");
        if (outTxnSt == "COMPLETED" || outTxnSt == "CANCELLED") {
            return OperationResult{
                false,
                "Đơn xuất kho (" + schema_i18n::statusVi(outTxnSt) + ") đã hoàn tất hoặc bị hủy. Toàn bộ các đợt xuất hàng đã bị khóa vĩnh viễn.",
                0
            };
        }

        std::string outType = getStr(outTxnRec, "type", "SELLING");

        HashMap<int, Vector<std::string>> serialsByPid;
        Vector<int> orderedPids;
        for (size_t i = 0; i < entries.size(); ++i) {
            int pid = entries[i].productId;
            if (pid <= 0 || entries[i].serial.empty()) {
                return OperationResult{false, "Thông tin sản phẩm hoặc mã serial xuất kho không hợp lệ.", 0};
            }
            if (!serialsByPid.contains(pid)) orderedPids.push_back(pid);
            serialsByPid[pid].push_back(entries[i].serial);
        }

        OperationResult freezeRes = checkStockFreeze(db, orderedPids, "Tạm khóa xuất kho cho tới khi đợt kiểm kê kết thúc.");
        if (!freezeRes) return freezeRes;

        struct DetailInfo { int detailId = -1; int planQty = 0; int actQty = 0; };
        HashMap<int, DetailInfo> shipDetailMap, outDetailMap;
        for (const auto& row : shipDetTable->view("shipment_id", Value(shipmentId))) {
            int p = getInt(row, "product_id", -1);
            if (p > 0) shipDetailMap[p] = {getInt(row, "shipment_detail_id"), getInt(row, "received_quantity"), getInt(row, "actual_quantity")};
        }
        for (const auto& row : outDetTable->view("outbound_transaction_id", Value(outTxnId))) {
            int p = getInt(row, "product_id", -1);
            if (p > 0) outDetailMap[p] = {getInt(row, "outbound_detail_id"), getInt(row, "ordered_quantity"), getInt(row, "actual_quantity")};
        }

        for (size_t pi = 0; pi < orderedPids.size(); ++pi) {
            int pid = orderedPids[pi];
            int count = static_cast<int>(serialsByPid[pid].size());
            if (!shipDetailMap.contains(pid)) {
                return OperationResult{false, "Sản phẩm [" + getProductCodeLabel(db, pid) + "] không thuộc đợt xuất hàng này.", 0};
            }
            const auto& sInfo = shipDetailMap[pid];
            if (sInfo.actQty + count > sInfo.planQty) {
                return OperationResult{
                    false,
                    "Số lượng xuất của sản phẩm [" + getProductCodeLabel(db, pid) + "] (" +
                        std::to_string(sInfo.actQty + count) + ") vượt quá số lượng ấn định (" +
                        std::to_string(sInfo.planQty) + ") của đợt xuất hàng này.",
                    0
                };
            }
            if (!outDetailMap.contains(pid)) {
                return OperationResult{false, "Sản phẩm [" + getProductCodeLabel(db, pid) + "] không thuộc đơn xuất kho gốc.", 0};
            }
            const auto& oInfo = outDetailMap[pid];
            if (oInfo.actQty + count > oInfo.planQty) {
                return OperationResult{false, "Số lượng xuất vượt quá tổng số lượng đặt hàng (" + std::to_string(oInfo.planQty) + ") của đơn xuất.", 0};
            }
        }

        TxGuard tx(db, manageTransaction);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        int totalAffected = 0;
        for (size_t pi = 0; pi < orderedPids.size(); ++pi) {
            int productId = orderedPids[pi];
            const Vector<std::string>& prodSerials = serialsByPid[productId];
            int dispatchCount = static_cast<int>(prodSerials.size());
            ProductStock stock = readProductStock(prodTable->getRecordById(productId));

            for (size_t i = 0; i < prodSerials.size(); ++i) {
                const std::string& sn = prodSerials[i];
                int unitId = -1;
                std::string curStatus;
                for (const auto& uRow : unitTable->view("serial", Value(sn))) {
                    if (getInt(uRow, "product_id", -1) == productId) {
                        unitId = getInt(uRow, "unit_id", -1);
                        curStatus = getStr(uRow, "status");
                        break;
                    }
                }
                if (unitId == -1) {
                    return OperationResult{false, "Không tìm thấy linh kiện có serial '" + sn + "' của sản phẩm [" + getProductCodeLabel(db, productId) + "].", 0};
                }

                OperationResult stRes = validateOutboundUnitStatus(outType, sn, curStatus);
                if (!stRes) return stRes;
                stock.add(curStatus, -1);

                Record uUp;
                uUp.set("status", std::string("OUT"));
                OperationResult rU = db->update("unit_inventory", unitId, uUp);
                if (!rU) return rU;
                totalAffected++;

                OperationResult rH = logStatusHistory(db, unitId, curStatus, "OUT", shipmentId, "OUTBOUND");
                if (!rH) return rH;
                totalAffected++;
            }

            OperationResult rPq = db->update("product", productId, stock.toUpdateRecord());
            if (!rPq) return rPq;
            totalAffected++;

            const auto& sInfo = shipDetailMap[productId];
            Record sdUp;
            sdUp.set("actual_quantity", sInfo.actQty + dispatchCount);
            OperationResult rSUp = db->update("shipment_detail", sInfo.detailId, sdUp);
            if (!rSUp) return rSUp;
            totalAffected++;

            const auto& oInfo = outDetailMap[productId];
            Record odUp;
            odUp.set("actual_quantity", oInfo.actQty + dispatchCount);
            OperationResult rOUp = db->update("outbound_detail", oInfo.detailId, odUp);
            if (!rOUp) return rOUp;
            totalAffected++;
        }

        if (!isCompletedStatus(shipStatus)) {
            Record shipStatusUp;
            shipStatusUp.set("status", std::string("PICKING"));
            OperationResult rShipSt = db->update("shipment", shipmentId, shipStatusUp);
            if (!rShipSt) return rShipSt;
        }
        if (!isCompletedStatus(outTxnSt)) {
            Record outTxnStatusUp;
            outTxnStatusUp.set("status", std::string("PROCESSING"));
            OperationResult rTxnSt = db->update("outbound_transaction", outTxnId, outTxnStatusUp);
            if (!rTxnSt) return rTxnSt;
        }

        tx.commit();
        return OperationResult{true, "Đã xuất " + std::to_string(entries.size()) + " linh kiện cho đợt xuất này thành công!", totalAffected};
    }

    OperationResult dispatchUnitsForShipmentBatch(Database* db, int shipmentId, const Vector<BatchDispatchUnitEntry>& entries)
    {
        return dispatchUnitsForShipmentBatchInternal(db, shipmentId, entries, true);
    }

    OperationResult dispatchUnitsForShipment(Database* db, int shipmentId, int productId, const Vector<std::string>& serials)
    {
        if (serials.empty()) return OperationResult{false, "Danh sách serial xuất kho không được để trống.", 0};
        Vector<BatchDispatchUnitEntry> entries;
        entries.reserve(serials.size());
        for (size_t i = 0; i < serials.size(); ++i) {
            entries.push_back(BatchDispatchUnitEntry{productId, serials[i]});
        }
        return dispatchUnitsForShipmentBatch(db, shipmentId, entries);
    }

    OperationResult createAndDispatchAdjustmentOutbound(
        Database* db,
        const std::string& checkCode,
        const std::string& orderDate,
        const Vector<BatchDispatchUnitEntry>& entries,
        const std::string& note
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        if (checkCode.empty()) return OperationResult{false, "Mã đợt kiểm kho tham chiếu không được để trống.", 0};
        if (orderDate.empty()) return OperationResult{false, "Ngày lập đơn xuất điều chỉnh không được để trống.", 0};
        if (entries.empty()) return OperationResult{false, "Danh sách linh kiện cần xuất điều chỉnh không được để trống.", 0};

        const Table* prodTable = db->getTable("product");
        if (!prodTable) return OperationResult{false, "Dữ liệu xuất điều chỉnh không đầy đủ.", 0};

        HashMap<int, int> qtyByPid;
        Vector<int> orderedPids;
        for (size_t i = 0; i < entries.size(); ++i) {
            int pid = entries[i].productId;
            if (pid <= 0 || !prodTable->getRecordById(pid)) {
                return OperationResult{false, "Sản phẩm không tồn tại trong danh mục.", 0};
            }
            if (entries[i].serial.empty()) {
                return OperationResult{false, "Mã serial cần xuất điều chỉnh không được để trống.", 0};
            }
            if (!qtyByPid.contains(pid)) {
                orderedPids.push_back(pid);
                qtyByPid[pid] = 0;
            }
            qtyByPid[pid] = qtyByPid[pid] + 1;
        }

        OperationResult scopeRes = validateCheckProductScope(db, checkCode, orderedPids, true, "outbound_transaction", "đơn xuất điều chỉnh");
        if (!scopeRes) return scopeRes;

        OperationResult freezeRes = checkStockFreeze(db, orderedPids, "Tạm khóa xuất điều chỉnh cho tới khi đợt kiểm kê kết thúc.");
        if (!freezeRes) return freezeRes;

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        int shipId = 0;
        std::string outCode;
        OperationResult skelRes = createAdjustmentOrderSkeleton(db, false, checkCode, orderDate, orderedPids, qtyByPid, note, shipId, outCode);
        if (!skelRes) return skelRes;

        OperationResult rDisp = dispatchUnitsForShipmentBatchInternal(db, shipId, entries, false);
        if (!rDisp) return rDisp;

        tx.commit();
        return OperationResult{
            true,
            "Đã tạo đơn xuất điều chỉnh [" + outCode + "] và tự động xuất kho thành công " + std::to_string(entries.size()) + " linh kiện!",
            rDisp.affectedCount
        };
    }

    OperationResult dispatchUnitForShipment(Database* db, int shipmentId, int productId, const std::string& serial)
    {
        Vector<std::string> serials;
        serials.push_back(serial);
        return dispatchUnitsForShipment(db, shipmentId, productId, serials);
    }

    // ========================================================
    // LOGISTICS UNIT STATUS MODIFICATION
    // ========================================================

    OperationResult changeUnitStatusInLogistics(
        Database* db,
        const std::string& logisticsCode,
        bool isInbound,
        const std::string& serial,
        const std::string& newStatus
    ) {
        if (!db) return OperationResult{false, "Hệ thống dữ liệu chưa sẵn sàng.", 0};
        if (logisticsCode.empty() || serial.empty() || newStatus.empty()) {
            return OperationResult{false, "Thông tin mã đợt, serial hoặc trạng thái mới không được để trống.", 0};
        }

        const Table* logTable = db->getTable(isInbound ? "delivery" : "shipment");
        const Table* unitTable = db->getTable("unit_inventory");
        const Table* histTable = db->getTable("status_history");
        const Table* prodTable = db->getTable("product");
        if (!logTable || !unitTable || !histTable || !prodTable) {
            return OperationResult{false, "Dữ liệu đợt nhận/xuất hoặc linh kiện không đầy đủ.", 0};
        }

        TableView logMatches = logTable->view(isInbound ? "delivery_code" : "shipment_code", Value(logisticsCode));
        if (logMatches.empty()) {
            return OperationResult{false, "Không tìm thấy đợt giao vận với mã " + logisticsCode, 0};
        }
        const Record logRec = *logMatches.begin();
        const std::string batchLabel = isInbound ? "Đợt nhận hàng" : "Đợt xuất hàng";

        std::string currentLogStatus = getStr(logRec, "status");
        if (isCompletedStatus(currentLogStatus)) {
            return OperationResult{false, batchLabel + " này đã ở trạng thái Hoàn thành. Toàn bộ thao tác thay đổi trạng thái linh kiện đã bị khóa vĩnh viễn.", 0};
        }
        if (isCancelledStatus(currentLogStatus)) {
            return OperationResult{false, batchLabel + " này đã ở trạng thái Đã hủy. Toàn bộ thao tác thay đổi trạng thái linh kiện đã bị khóa vĩnh viễn.", 0};
        }

        // Resolve parent transaction type and status
        int parentTxnId = isInbound ? getInboundTxnId(logRec) : getOutboundTxnId(logRec);
        const Table* parentTxnTable = db->getTable(isInbound ? "inbound_transaction" : "outbound_transaction");
        const Record* parentTxnRec = (parentTxnTable && parentTxnId > 0) ? parentTxnTable->getRecordById(parentTxnId) : nullptr;
        std::string txnType = getStr(parentTxnRec, "type");
        std::string txnStatus = getStr(parentTxnRec, "status");

        if (txnStatus == "COMPLETED" || txnStatus == "CANCELLED") {
            return OperationResult{
                false,
                "Đơn hàng (" + schema_i18n::statusVi(txnStatus) + ") đã hoàn thành hoặc bị hủy. Toàn bộ các " +
                    (isInbound ? "đợt nhận hàng" : "đợt xuất hàng") + " thuộc đơn đã bị khóa vĩnh viễn.",
                0
            };
        }

        // Validate permitted target status
        if (!isInbound) {
            if (newStatus != "OUT") {
                return OperationResult{false, "Đơn xuất hàng chỉ cho phép trạng thái kết thúc là 'Đã xuất'.", 0};
            }
        } else {
            if (newStatus == "OUT") {
                return OperationResult{false, "Đơn nhập kho không cho phép linh kiện có trạng thái 'Đã xuất'.", 0};
            }
            if ((txnType == "PURCHASING" || txnType == "PUR") && newStatus != "AVAILABLE" && newStatus != "SCRAPPED") {
                return OperationResult{false, "Đơn mua mới chỉ cho phép chuyển đổi giữa 'Khả dụng' và 'Lỗi/hỏng'.", 0};
            }
            if ((txnType == "WARRANTY_REPLACEMENT" || txnType == "WRP" || txnType == "WARRANTY_CHECKING" || txnType == "WCK") && newStatus != "WARRANTY") {
                return OperationResult{false, "Đơn " + schema_i18n::orderTypeVi(txnType) + " chỉ cho phép trạng thái 'Bảo hành'.", 0};
            }
            if ((txnType == "CUSTOMER_RETURN" || txnType == "CRT" || txnType == "ADJUSTMENT_IN" || txnType == "ADJ") && !isInternalUnitStatus(newStatus)) {
                return OperationResult{false, "Đơn " + schema_i18n::orderTypeVi(txnType) + " chỉ cho phép chọn trạng thái 'Khả dụng', 'Bảo hành' hoặc 'Lỗi/hỏng'.", 0};
            }
        }

        TableView matchedUnits = unitTable->view("serial", Value(serial));
        if (matchedUnits.empty()) {
            return OperationResult{false, "Không tìm thấy linh kiện với mã serial '" + serial + "' trong kho.", 0};
        }
        const Record uRec = *matchedUnits.begin();
        int unitId = getInt(uRec, "unit_id");
        int productId = getInt(uRec, "product_id");
        std::string oldStatus = getStr(uRec, "status");

        if (oldStatus == newStatus) {
            return OperationResult{true, "Linh kiện " + serial + " hiện tại đã có trạng thái '" + schema_i18n::statusVi(newStatus) + "'.", 0};
        }

        OperationResult freezeRes = checkStockFreezeSingle(db, productId, "Tạm khóa cập nhật trạng thái linh kiện cho tới khi đợt kiểm kê kết thúc.");
        if (!freezeRes) return freezeRes;

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        Record uUp;
        uUp.set("status", newStatus);
        OperationResult rU = db->update("unit_inventory", unitId, uUp);
        if (!rU) return rU;

        OperationResult rPq = shiftProductStock(db, productId, oldStatus, newStatus, 1);
        if (!rPq) return rPq;

        int existingHistId = -1;
        int logPk = getInt(logRec, isInbound ? "delivery_id" : "shipment_id");
        for (const auto& hRow : histTable->view("transaction", Value(logPk))) {
            if (getInt(hRow, "unit_id", -1) == unitId) {
                existingHistId = getInt(hRow, "history_id", -1);
                break;
            }
        }

        if (existingHistId > 0) {
            Record hUp;
            hUp.set("curr_status", newStatus);
            OperationResult rH = db->update("status_history", existingHistId, hUp);
            if (!rH) return rH;
        } else {
            OperationResult rH = logStatusHistory(db, unitId, oldStatus, newStatus, logPk, isInbound ? "INBOUND" : "OUTBOUND", getTodayDateStr());
            if (!rH) return rH;
        }

        tx.commit();
        return OperationResult{
            true,
            "Đã cập nhật trạng thái linh kiện " + serial + " từ '" + schema_i18n::statusVi(oldStatus) +
                "' sang '" + schema_i18n::statusVi(newStatus) + "' thành công!",
            3
        };
    }

    // ========================================================
    // INVENTORY CHECK UPDATES
    // ========================================================

    OperationResult updateInventoryCheckQuantity(
        Database* db,
        int checkQuantityId,
        int actualAvail,
        int actualWarr,
        int actualScrap,
        const std::string& note
    ) {
        if (!db || checkQuantityId <= 0) return OperationResult{false, "Tham số không hợp lệ.", 0};
        const Table* cqTbl = db->getTable("inventory_check_quantity");
        if (!cqTbl) return OperationResult{false, "Dữ liệu số lượng kiểm kê không khả dụng.", 0};

        const Record* cqRec = cqTbl->getRecordById(checkQuantityId);
        if (!cqRec) return OperationResult{false, "Không tìm thấy dòng số lượng kiểm kê tương ứng.", 0};

        int checkId = getInt(cqRec, "check_id", 0);
        const Table* chkTbl = db->getTable("inventory_check");
        const Record* chk = (chkTbl && checkId > 0) ? chkTbl->getRecordById(checkId) : nullptr;
        std::string chkStatus = getStr(chk, "status");
        if (isTerminalStatus(chkStatus)) {
            return OperationResult{
                false,
                "Đợt kiểm kho đã kết thúc (" + schema_i18n::statusVi(chkStatus) + "), không thể chỉnh sửa số lượng hoặc ghi chú dòng.",
                0
            };
        }

        int newAvail = std::max(0, actualAvail);
        int newWarr = std::max(0, actualWarr);
        int newScrap = std::max(0, actualScrap);
        bool changed = (newAvail != getInt(cqRec, "actual_available_quan") ||
                        newWarr != getInt(cqRec, "actual_warranty_quan") ||
                        newScrap != getInt(cqRec, "actual_scrapped_quan"));

        Record up;
        up.set("actual_available_quan", newAvail);
        up.set("actual_warranty_quan", newWarr);
        up.set("actual_scrapped_quan", newScrap);
        up.set("note", note);

        OperationResult res = db->update("inventory_check_quantity", checkQuantityId, up);
        if (res.success && changed) promoteCheckIfPending(db, checkId);
        return res;
    }

    OperationResult updateInventoryCheckUnit(Database* db, int checkUnitId, const std::string& scannedStatus)
    {
        if (!db || checkUnitId <= 0) return OperationResult{false, "Tham số không hợp lệ.", 0};
        const Table* cuTbl = db->getTable("inventory_check_unit");
        if (!cuTbl || !db->getTable("inventory_check_quantity")) {
            return OperationResult{false, "Dữ liệu kiểm kê không khả dụng.", 0};
        }

        const Record* cuRec = cuTbl->getRecordById(checkUnitId);
        if (!cuRec) return OperationResult{false, "Không tìm thấy linh kiện kiểm kê tương ứng.", 0};

        int cqId = getInt(cuRec, "check_quantity_id");
        int checkId = getInt(cuRec, "check_id", 0);

        TxGuard tx(db);
        if (!tx.begin()) return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};

        Record cuUp;
        cuUp.set("scanned_status", scannedStatus);
        OperationResult rCu = db->update("inventory_check_unit", checkUnitId, cuUp);
        if (!rCu) return rCu;

        recalcCheckQuantityActuals(db, cqId);
        promoteCheckIfPending(db, checkId);

        tx.commit();
        return OperationResult{true, "Cập nhật trạng thái quét linh kiện và đồng bộ số lượng kiểm kho thành công!", 2};
    }

    OperationResult recordSurplusCheckUnit(
        Database* db,
        int checkId,
        int checkQuantityId,
        const std::string& serial,
        const std::string& systemStatus,
        const std::string& scannedStatus
    ) {
        if (!db || checkId <= 0 || checkQuantityId <= 0 || serial.empty()) {
            return OperationResult{false, "Tham số không hợp lệ.", 0};
        }
        const Table* cuTbl = db->getTable("inventory_check_unit");
        if (!cuTbl || !db->getTable("inventory_check_quantity")) {
            return OperationResult{false, "Dữ liệu kiểm kê không khả dụng.", 0};
        }
        if (!user_create::isValidSerialFormat(serial)) {
            return OperationResult{false, "Mã serial '" + serial + "' không đúng định dạng chuẩn SN-XXXXXXX.", 0};
        }
        for (const auto& cu : cuTbl->view("serial", Value(serial))) {
            if (getInt(cu, "check_id", -1) == checkId) {
                return OperationResult{false, "Mã serial '" + serial + "' đã tồn tại trong đợt kiểm kê này rồi.", 0};
            }
        }

        TxGuard tx(db);
        if (!tx.begin()) return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};

        Record cuRec;
        cuRec.set("check_id", checkId);
        cuRec.set("check_quantity_id", checkQuantityId);
        cuRec.set("serial", serial);
        cuRec.set("system_status", nullableStr(systemStatus));
        cuRec.set("scanned_status", scannedStatus);

        OperationResult rIns = db->insertRecord("inventory_check_unit", cuRec);
        if (!rIns) return rIns;

        recalcCheckQuantityActuals(db, checkQuantityId);
        promoteCheckIfPending(db, checkId);

        tx.commit();
        return OperationResult{true, "Ghi nhận linh kiện thừa vào đợt kiểm kho thành công!", 2};
    }

    OperationResult saveInventoryCheckBatch(
        Database* db,
        int checkId,
        const Vector<BatchCheckUnitUpdate>& modifiedUnits,
        const Vector<BatchCheckUnitSurplus>& surplusUnits
    ) {
        if (!db || checkId <= 0) return OperationResult{false, "Tham số không hợp lệ.", 0};
        if (modifiedUnits.empty() && surplusUnits.empty()) {
            return OperationResult{true, "Không có dữ liệu thay đổi cần lưu.", 0};
        }

        const Table* chkTbl = db->getTable("inventory_check");
        const Table* cqTbl = db->getTable("inventory_check_quantity");
        const Table* cuTbl = db->getTable("inventory_check_unit");
        if (!chkTbl || !cqTbl || !cuTbl) {
            return OperationResult{false, "Dữ liệu kiểm kê không khả dụng.", 0};
        }

        const Record* chkRec = chkTbl->getRecordById(checkId);
        if (!chkRec) return OperationResult{false, "Không tìm thấy đợt kiểm kê tương ứng.", 0};

        std::string checkSt = getStr(chkRec, "status");
        if (checkSt == "COMPLETED") {
            return OperationResult{false, "Đợt kiểm kê đã Hoàn thành, không thể chỉnh sửa dữ liệu.", 0};
        }
        if (checkSt == "CANCELLED") {
            return OperationResult{false, "Đợt kiểm kê đã bị Hủy, không thể chỉnh sửa dữ liệu.", 0};
        }

        for (size_t i = 0; i < surplusUnits.size(); ++i) {
            if (!user_create::isValidSerialFormat(surplusUnits[i].serial)) {
                return OperationResult{false, "Mã serial '" + surplusUnits[i].serial + "' không đúng định dạng chuẩn SN-XXXXXXX.", 0};
            }
        }

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        HashMap<int, bool> affectedCqIds;
        int totalAffected = 0;

        for (size_t i = 0; i < modifiedUnits.size(); ++i) {
            const auto& m = modifiedUnits[i];
            const Record* r = cuTbl->getRecordById(m.checkUnitId);
            if (!r) continue;
            int cqId = getInt(r, "check_quantity_id", -1);
            if (cqId >= 0) affectedCqIds[cqId] = true;

            Record updatedRec;
            updatedRec.set("scanned_status", m.scannedStatus);
            if (db->update("inventory_check_unit", m.checkUnitId, updatedRec).success) {
                totalAffected++;
            }
        }

        for (size_t i = 0; i < surplusUnits.size(); ++i) {
            const auto& s = surplusUnits[i];
            affectedCqIds[s.checkQuantityId] = true;

            Record cuRec;
            cuRec.set("check_id", checkId);
            cuRec.set("check_quantity_id", s.checkQuantityId);
            cuRec.set("serial", s.serial);
            cuRec.set("system_status", nullableStr(s.systemStatus));
            cuRec.set("scanned_status", s.scannedStatus);

            if (db->insert("inventory_check_unit", cuRec)) {
                totalAffected++;
            }
        }

        // Single-pass O(N) recount for affected check_quantity rows via FK index
        Vector<int> affectedList = affectedCqIds.getKeys();
        for (size_t i = 0; i < affectedList.size(); ++i) {
            int cqId = affectedList[i];
            if (!cqTbl->getRecordById(cqId)) continue;
            int avail = 0, warr = 0, scrap = 0;
            for (const auto& u : cuTbl->view("check_quantity_id", Value(cqId))) {
                std::string st = getStr(u, "scanned_status");
                if (st == "AVAILABLE") avail++;
                else if (st == "WARRANTY") warr++;
                else if (st == "SCRAPPED") scrap++;
            }
            Record updatedCq;
            updatedCq.set("actual_available_quan", avail);
            updatedCq.set("actual_warranty_quan", warr);
            updatedCq.set("actual_scrapped_quan", scrap);
            if (db->update("inventory_check_quantity", cqId, updatedCq).success) {
                totalAffected++;
            }
        }

        if (checkSt == "PENDING") {
            promoteCheckIfPending(db, checkId);
        }

        tx.commit();
        return OperationResult{true, "Đã lưu thành công dữ liệu kiểm kê vào hệ thống!", totalAffected};
    }

    OperationResult cancelInventoryCheck(Database* db, int checkId)
    {
        return updateInventoryCheckStatus(db, checkId, "CANCELLED");
    }

    OperationResult completeInventoryCheck(Database* db, int checkId)
    {
        return updateInventoryCheckStatus(db, checkId, "COMPLETED");
    }

    // ========================================================
    // ADJUSTMENT MOVEMENT EXECUTION
    // ========================================================

    OperationResult executeAdjustmentMovement(Database* db, int adjustId)
    {
        if (!db || adjustId <= 0) return OperationResult{false, "Tham số không hợp lệ.", 0};
        const Table* adjTbl = db->getTable("adjustment_movement");
        const Table* detTbl = db->getTable("adjust_movement_detail");
        const Table* prodTbl = db->getTable("product");
        const Table* unitTbl = db->getTable("unit_inventory");
        const Table* histTbl = db->getTable("status_history");

        if (!adjTbl || !detTbl || !prodTbl || !unitTbl || !histTbl) {
            return OperationResult{false, "Dữ liệu phiếu điều chỉnh không đầy đủ.", 0};
        }

        const Record* adjRec = adjTbl->getRecordById(adjustId);
        if (!adjRec) return OperationResult{false, "Không tìm thấy phiếu điều chỉnh tương ứng.", 0};

        std::string adjStatus = getStr(adjRec, "status");
        if (adjStatus == "COMPLETED" || adjStatus == "CANCELLED") {
            return OperationResult{false, "Phiếu điều chỉnh này đã ở trạng thái " + schema_i18n::statusVi(adjStatus) + ".", 0};
        }

        TableView details = detTbl->view("adjust_id", Value(adjustId));
        if (details.empty()) return OperationResult{false, "Phiếu điều chỉnh không có mặt hàng chi tiết nào.", 0};

        Vector<int> pidsToMove;
        for (const auto& det : details) pidsToMove.push_back(getInt(det, "product_id"));
        OperationResult freezeRes = checkStockFreeze(db, pidsToMove, "Tạm khóa điều chỉnh trạng thái cho tới khi đợt kiểm kê kết thúc.");
        if (!freezeRes) return freezeRes;

        TxGuard tx(db);
        if (!tx.begin()) return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};

        std::string sourceCode = getStr(adjRec, "source_code");
        int checkId = (!sourceCode.empty()) ? findIdByUniqueCol(db->getTable("inventory_check"), "check_code", Value(sourceCode), "check_id") : 0;
        const Table* chkUnitTbl = db->getTable("inventory_check_unit");

        int totalAffected = 0;
        for (const auto& det : details) {
            int detId = getInt(det, "adjust_detail_id");
            int pid = getInt(det, "product_id");
            std::string fromSt = getStr(det, "from_status");
            std::string toSt = getStr(det, "to_status");
            int reqQty = getInt(det, "adjust_quantity");

            Vector<Record> candidates;
            HashMap<int, bool> pickedUnitIds;

            // Prioritize units recorded with this exact status shift in inventory_check_unit
            if (checkId > 0 && chkUnitTbl) {
                for (const auto& cu : chkUnitTbl->view("check_id", Value(checkId))) {
                    std::string sn = getStr(cu, "serial");
                    if (getStr(cu, "system_status") == fromSt && getStr(cu, "scanned_status") == toSt && !sn.empty()) {
                        for (const auto& uRec : unitTbl->view("serial", Value(sn))) {
                            int uId = getInt(uRec, "unit_id");
                            if (getInt(uRec, "product_id") == pid && getStr(uRec, "status") == fromSt && !pickedUnitIds.contains(uId)) {
                                candidates.push_back(uRec);
                                pickedUnitIds[uId] = true;
                            }
                            break;
                        }
                        if (static_cast<int>(candidates.size()) == reqQty) break;
                    }
                }
            }

            if (static_cast<int>(candidates.size()) < reqQty) {
                for (const auto& u : unitTbl->view("product_id", Value(pid))) {
                    int uId = getInt(u, "unit_id");
                    if (!pickedUnitIds.contains(uId) && getStr(u, "status") == fromSt) {
                        candidates.push_back(u);
                        pickedUnitIds[uId] = true;
                        if (static_cast<int>(candidates.size()) == reqQty) break;
                    }
                }
            }

            int moved = 0;
            for (size_t k = 0; k < candidates.size(); ++k) {
                OperationResult rMove = moveUnitStatus(db, getInt(candidates[k], "unit_id"), fromSt, toSt, adjustId);
                if (!rMove) return rMove;
                moved++;
                totalAffected++;
            }

            OperationResult rP = shiftProductStock(db, pid, fromSt, toSt, moved);
            if (!rP) return rP;
            if (prodTbl->getRecordById(pid)) totalAffected++;

            Record detUp;
            detUp.set("actual_quantity", moved);
            db->update("adjust_movement_detail", detId, detUp);
        }

        Record adjUp;
        adjUp.set("status", std::string("COMPLETED"));
        OperationResult rAdj = db->update("adjustment_movement", adjustId, adjUp);
        if (!rAdj) return rAdj;
        totalAffected++;

        tx.commit();
        return OperationResult{true, "Thực hiện điều chỉnh trạng thái linh kiện thành công!", totalAffected};
    }

    static OperationResult executeAdjustmentMovementUnitsInternal(
        Database* db,
        int adjustId,
        const Vector<AdjustUnitEntry>& stagedUnits,
        bool manageTransaction
    ) {
        if (!db || adjustId <= 0 || stagedUnits.empty()) {
            return OperationResult{false, "Danh sách linh kiện điều chỉnh trống hoặc tham số không hợp lệ.", 0};
        }
        const Table* adjTbl = db->getTable("adjustment_movement");
        const Table* detTbl = db->getTable("adjust_movement_detail");
        const Table* prodTbl = db->getTable("product");
        const Table* unitTbl = db->getTable("unit_inventory");
        const Table* histTbl = db->getTable("status_history");

        if (!adjTbl || !detTbl || !prodTbl || !unitTbl || !histTbl) {
            return OperationResult{false, "Dữ liệu phiếu điều chỉnh không đầy đủ.", 0};
        }

        const Record* adjRec = adjTbl->getRecordById(adjustId);
        if (!adjRec) return OperationResult{false, "Không tìm thấy phiếu điều chỉnh tương ứng.", 0};

        std::string adjStatus = getStr(adjRec, "status");
        if (adjStatus == "COMPLETED" || adjStatus == "CANCELLED") {
            return OperationResult{false, "Phiếu điều chỉnh đã ở trạng thái " + schema_i18n::statusVi(adjStatus) + ", không thể thực hiện.", 0};
        }

        HashMap<int, Vector<std::string>> unitsByDetail;
        for (size_t i = 0; i < stagedUnits.size(); ++i) {
            unitsByDetail[stagedUnits[i].adjustDetailId].push_back(stagedUnits[i].serial);
        }

        TableView allDetails = detTbl->view("adjust_id", Value(adjustId));
        Vector<int> affectedPids;
        for (const auto& det : allDetails) {
            if (unitsByDetail.contains(getInt(det, "adjust_detail_id"))) {
                affectedPids.push_back(getInt(det, "product_id"));
            }
        }

        OperationResult freezeRes = checkStockFreeze(db, affectedPids, "Tạm khóa điều chỉnh trạng thái cho tới khi đợt kiểm kê kết thúc.");
        if (!freezeRes) return freezeRes;

        TxGuard tx(db, manageTransaction);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        int totalAffected = 0;
        for (const auto& det : allDetails) {
            int detId = getInt(det, "adjust_detail_id");
            if (!unitsByDetail.contains(detId)) continue;

            const auto& serials = unitsByDetail[detId];
            int pid = getInt(det, "product_id");
            std::string fromSt = getStr(det, "from_status");
            std::string toSt = getStr(det, "to_status");
            int adjQty = getInt(det, "adjust_quantity");
            int curAct = getInt(det, "actual_quantity");

            if (curAct + static_cast<int>(serials.size()) > adjQty) {
                return OperationResult{false, "Số lượng linh kiện chuyển vượt quá kế hoạch đã khai báo cho sản phẩm [" + getProductCodeLabel(db, pid) + "].", 0};
            }

            int movedForLine = 0;
            for (size_t k = 0; k < serials.size(); ++k) {
                const std::string& sn = serials[k];
                int uId = -1, uPid = -1;
                std::string uSt;
                for (const auto& u : unitTbl->view("serial", Value(sn))) {
                    uId = getInt(u, "unit_id", -1);
                    uPid = getInt(u, "product_id", -1);
                    uSt = getStr(u, "status");
                    break;
                }
                if (uId == -1) return OperationResult{false, "Không tìm thấy linh kiện có mã serial " + sn, 0};
                if (uPid != pid) return OperationResult{false, "Linh kiện " + sn + " không thuộc sản phẩm [" + getProductCodeLabel(db, pid) + "].", 0};
                if (uSt != fromSt) {
                    return OperationResult{
                        false,
                        "Linh kiện " + sn + " hiện có trạng thái '" + schema_i18n::statusVi(uSt) +
                            "' thay vì '" + schema_i18n::statusVi(fromSt) + "'.",
                        0
                    };
                }

                OperationResult rMove = moveUnitStatus(db, uId, fromSt, toSt, adjustId);
                if (!rMove) return rMove;
                movedForLine++;
                totalAffected++;
            }

            OperationResult rP = shiftProductStock(db, pid, fromSt, toSt, movedForLine);
            if (!rP) return rP;
            if (prodTbl->getRecordById(pid)) totalAffected++;

            Record detUp;
            detUp.set("actual_quantity", curAct + movedForLine);
            OperationResult rDetUp = db->update("adjust_movement_detail", detId, detUp);
            if (!rDetUp) return rDetUp;
        }

        bool allCompleted = true;
        for (const auto& det : detTbl->view("adjust_id", Value(adjustId))) {
            if (getInt(det, "actual_quantity") < getInt(det, "adjust_quantity")) {
                allCompleted = false;
                break;
            }
        }

        Record adjUp;
        adjUp.set("status", std::string(allCompleted ? "COMPLETED" : "PROCESSING"));
        OperationResult rAdj = db->update("adjustment_movement", adjustId, adjUp);
        if (!rAdj) return rAdj;
        totalAffected++;

        tx.commit();
        return OperationResult{true, "Đã điều chỉnh trạng thái cho " + std::to_string(stagedUnits.size()) + " linh kiện thành công!", totalAffected};
    }

    OperationResult executeAdjustmentMovementUnits(Database* db, int adjustId, const Vector<AdjustUnitEntry>& stagedUnits)
    {
        return executeAdjustmentMovementUnitsInternal(db, adjustId, stagedUnits, true);
    }

    OperationResult createAndExecuteAdjustmentMovement(
        Database* db,
        const std::string& checkCode,
        const std::string& adjustedAt,
        const Vector<AdjustMovementUnitInput>& entries,
        const std::string& note
    ) {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        if (checkCode.empty()) return OperationResult{false, "Mã đợt kiểm kho tham chiếu không được để trống.", 0};
        if (adjustedAt.empty()) return OperationResult{false, "Ngày điều chỉnh không được để trống.", 0};
        if (entries.empty()) return OperationResult{false, "Danh sách linh kiện cần điều chỉnh trạng thái không được để trống.", 0};

        const Table* adjTbl = db->getTable("adjustment_movement");
        const Table* detTbl = db->getTable("adjust_movement_detail");
        const Table* prodTbl = db->getTable("product");
        if (!adjTbl || !detTbl || !prodTbl) {
            return OperationResult{false, "Dữ liệu phiếu điều chỉnh không đầy đủ.", 0};
        }

        struct MovGroup {
            int productId = 0;
            std::string fromStatus;
            std::string toStatus;
            Vector<std::string> serials;
        };
        Vector<MovGroup> groups;
        HashMap<std::string, size_t> keyToGroupIdx;
        Vector<int> orderedPids;
        HashMap<int, bool> seenPids;

        for (size_t i = 0; i < entries.size(); ++i) {
            const auto& ent = entries[i];
            if (ent.productId <= 0 || !prodTbl->getRecordById(ent.productId)) {
                return OperationResult{false, "Sản phẩm không tồn tại trong danh mục.", 0};
            }
            if (ent.fromStatus == ent.toStatus) {
                return OperationResult{false, "Trạng thái nguồn và trạng thái đích không được trùng nhau.", 0};
            }
            if (!isInternalUnitStatus(ent.fromStatus)) {
                return OperationResult{false, "Trạng thái nguồn '" + schema_i18n::statusVi(ent.fromStatus) + "' không hợp lệ.", 0};
            }
            if (!isInternalUnitStatus(ent.toStatus)) {
                return OperationResult{false, "Trạng thái đích '" + schema_i18n::statusVi(ent.toStatus) + "' không hợp lệ.", 0};
            }
            if (ent.serial.empty()) {
                return OperationResult{false, "Mã serial cần điều chỉnh không được để trống.", 0};
            }

            if (!seenPids.contains(ent.productId)) {
                seenPids[ent.productId] = true;
                orderedPids.push_back(ent.productId);
            }

            std::string gKey = std::to_string(ent.productId) + "|" + ent.fromStatus + "|" + ent.toStatus;
            if (!keyToGroupIdx.contains(gKey)) {
                keyToGroupIdx[gKey] = groups.size();
                groups.push_back(MovGroup{ent.productId, ent.fromStatus, ent.toStatus, {}});
            }
            groups[keyToGroupIdx[gKey]].serials.push_back(ent.serial);
        }

        OperationResult scopeRes = validateCheckProductScope(db, checkCode, orderedPids, true, "adjustment_movement", "phiếu điều chỉnh");
        if (!scopeRes) return scopeRes;

        OperationResult freezeRes = checkStockFreeze(db, orderedPids, "Tạm khóa điều chỉnh trạng thái cho tới khi đợt kiểm kê kết thúc.");
        if (!freezeRes) return freezeRes;

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        std::string adjCode;
        OperationResult codeRes = user_internal::consumeNextCode(
            db, "reason", "reason", "STOCKTAKE_DIFF", "code",
            "adjustment_movement", "adjust_code", "ADJ-", "STD", adjCode
        );
        if (!codeRes) return codeRes;

        Record adjRec;
        adjRec.set("adjust_code", adjCode);
        adjRec.set("source_code", checkCode);
        adjRec.set("reason", std::string("STOCKTAKE_DIFF"));
        adjRec.set("adjusted_at", adjustedAt);
        adjRec.set("status", std::string("PENDING"));
        adjRec.set("note", note);

        OperationResult rAdj = db->insertRecord("adjustment_movement", adjRec);
        if (!rAdj) return rAdj;

        int adjId = findIdByUniqueCol(adjTbl, "adjust_code", Value(adjCode), "adjust_id");
        if (adjId <= 0) {
            return OperationResult{false, "Không thể tìm lại phiếu điều chỉnh vừa tạo.", 0};
        }

        for (size_t gIdx = 0; gIdx < groups.size(); ++gIdx) {
            const auto& grp = groups[gIdx];
            Record dRec;
            dRec.set("adjust_id", adjId);
            dRec.set("product_id", grp.productId);
            dRec.set("from_status", grp.fromStatus);
            dRec.set("to_status", grp.toStatus);
            dRec.set("adjust_quantity", static_cast<int>(grp.serials.size()));
            dRec.set("actual_quantity", 0);
            OperationResult rDet = db->insertRecord("adjust_movement_detail", dRec);
            if (!rDet) return rDet;
        }

        Vector<AdjustUnitEntry> unitEntries;
        unitEntries.reserve(entries.size());
        for (const auto& det : detTbl->view("adjust_id", Value(adjId))) {
            int detId = getInt(det, "adjust_detail_id");
            std::string gKey = std::to_string(getInt(det, "product_id")) + "|" +
                               getStr(det, "from_status") + "|" + getStr(det, "to_status");
            if (keyToGroupIdx.contains(gKey)) {
                const auto& grp = groups[keyToGroupIdx[gKey]];
                for (size_t k = 0; k < grp.serials.size(); ++k) {
                    unitEntries.push_back({detId, grp.serials[k]});
                }
            }
        }

        OperationResult rExec = executeAdjustmentMovementUnitsInternal(db, adjId, unitEntries, false);
        if (!rExec) return rExec;

        tx.commit();
        return OperationResult{
            true,
            "Đã tạo phiếu điều chỉnh trạng thái [" + adjCode + "] và cập nhật kho thành công " + std::to_string(entries.size()) + " linh kiện!",
            rExec.affectedCount
        };
    }
}

#include "UserDelete.h"
#include "UserCommon.h"

namespace user_delete
{
    using user_internal::TxGuard;
    using user_internal::getStr;

    static bool isImmutableTable(const std::string& tableName)
    {
        static const char* const kImmutableTables[] = {
            "inbound_transaction", "inbound_detail",
            "delivery", "delivery_detail",
            "outbound_transaction", "outbound_detail",
            "shipment", "shipment_detail",
            "unit_inventory", "status_history",
            "category", "is_sold_changing",
            "inventory_check", "inventory_check_quantity", "inventory_check_unit",
            "adjustment_movement", "adjust_movement_detail"
        };
        for (const char* name : kImmutableTables) {
            if (tableName == name) return true;
        }
        return false;
    }

    static bool hasMatchingRecord(const Table* table, const std::string& colName, int value)
    {
        return table && table->contains(colName, Value(value));
    }

    OperationResult deleteProduct(Database* db, int productId)
    {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        const Table* prodTable = db->getTable("product");
        if (!prodTable) return OperationResult{false, "Dữ liệu sản phẩm không khả dụng.", 0};

        const Record* pRec = prodTable->getRecordById(productId);
        if (!pRec) {
            return OperationResult{false, "Không tìm thấy sản phẩm tương ứng trong danh mục.", 0};
        }

        // 1. Stock precondition check
        user_internal::ProductStock stock = user_internal::readProductStock(pRec);
        if (stock.total() > 0) {
            return OperationResult{
                false,
                "Không thể xóa sản phẩm: Vẫn còn hàng tồn trong kho (Khả dụng: " + std::to_string(stock.avail) +
                    ", Bảo hành: " + std::to_string(stock.warr) +
                    ", Lỗi/hỏng: " + std::to_string(stock.scrap) + ").",
                0
            };
        }

        // 2. Reference / history protection checks
        struct RefCheck {
            const char* tableName;
            const char* errMsg;
        };
        static const RefCheck kProductRefChecks[] = {
            {"inbound_detail", "Không thể xóa sản phẩm: Đã có lịch sử trong Đơn nhập kho."},
            {"outbound_detail", "Không thể xóa sản phẩm: Đã có lịch sử trong Đơn xuất kho."},
            {"unit_inventory", "Không thể xóa sản phẩm: Đang có linh kiện tồn tại cho sản phẩm này."},
            {"inventory_check_quantity", "Không thể xóa sản phẩm: Đã có lịch sử trong Đợt kiểm kho."},
            {"adjust_movement_detail", "Không thể xóa sản phẩm: Đã có lịch sử trong phiếu điều chỉnh."},
            {"is_sold_changing", "Không thể xóa sản phẩm: Đã có lịch sử thay đổi trạng thái kinh doanh."}
        };
        for (const auto& check : kProductRefChecks) {
            if (hasMatchingRecord(db->getTable(check.tableName), "product_id", productId)) {
                return OperationResult{false, check.errMsg, 0};
            }
        }

        // 3. Atomic multi-table deletion
        std::string specTable = user_internal::getSpecTableName(getStr(pRec, "category"));
        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        if (!specTable.empty() && db->hasTable(specTable)) {
            const Table* sTab = db->getTable(specTable);
            if (sTab) {
                std::string pkCol = sTab->getPrimaryKeyColumn();
                Vector<int> specIds;
                for (const auto& r : sTab->view("product_id", Value(productId))) {
                    int id = user_internal::getInt(r, pkCol, -1);
                    if (!pkCol.empty() && id >= 0) specIds.push_back(id);
                }
                for (size_t i = 0; i < specIds.size(); ++i) {
                    OperationResult specRes = db->remove(specTable, specIds[i]);
                    if (!specRes && specRes.message.find("tham chiếu") != std::string::npos) {
                        return specRes;
                    }
                }
            }
        }

        OperationResult prodRes = db->remove("product", productId);
        if (!prodRes) {
            return OperationResult{false, "Không thể xóa sản phẩm: " + prodRes.message, 0};
        }

        tx.commit();
        return OperationResult{true, "Xóa sản phẩm thành công!", 3};
    }

    OperationResult deleteCustomer(Database* db, int customerId)
    {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        const Table* custTable = db->getTable("customer");
        if (!custTable) return OperationResult{false, "Dữ liệu khách hàng không khả dụng.", 0};

        const Record* cRec = custTable->getRecordById(customerId);
        if (!cRec) {
            return OperationResult{false, "Không tìm thấy khách hàng tương ứng trong danh mục.", 0};
        }

        if (customerId == 0 || getStr(cRec, "customer_code") == "BS-0000000") {
            return OperationResult{false, "Không thể xóa khách hàng hệ thống mặc định (BS-0000000).", 0};
        }

        if (hasMatchingRecord(db->getTable("inbound_transaction"), "customer_id", customerId)) {
            return OperationResult{false, "Không thể xóa khách hàng: Đã có lịch sử trong Đơn nhập kho. Quy định kế toán yêu cầu bảo lưu chứng từ.", 0};
        }
        if (hasMatchingRecord(db->getTable("outbound_transaction"), "customer_id", customerId)) {
            return OperationResult{false, "Không thể xóa khách hàng: Đã có lịch sử trong Đơn xuất kho. Quy định kế toán yêu cầu bảo lưu chứng từ.", 0};
        }

        TxGuard tx(db);
        if (!tx.begin()) {
            return OperationResult{false, "Không thể khởi tạo phiên lưu dữ liệu.", 0};
        }

        const char* subTables[] = {"individual_info", "business_info"};
        for (const char* sub : subTables) {
            const Table* t = db->getTable(sub);
            if (t && t->getRecordById(customerId)) {
                db->remove(sub, customerId);
            }
        }

        OperationResult resCust = db->remove("customer", customerId);
        if (!resCust) {
            return OperationResult{false, "Lỗi khi xóa khách hàng: " + resCust.message, 0};
        }

        tx.commit();
        return OperationResult{true, "Xóa khách hàng thành công!", 2};
    }

    OperationResult deleteBrand(Database* db, int brandId)
    {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};
        const Table* brandTable = db->getTable("brand");
        if (!brandTable) return OperationResult{false, "Dữ liệu thương hiệu không khả dụng.", 0};

        const Record* bRec = brandTable->getRecordById(brandId);
        if (!bRec) {
            return OperationResult{false, "Không tìm thấy thương hiệu tương ứng.", 0};
        }

        std::string brandName = getStr(bRec, "brand");
        const Table* prodTable = db->getTable("product");
        if (prodTable && !brandName.empty() && prodTable->contains("brand", Value(brandName))) {
            return OperationResult{false, "Không thể xóa thương hiệu '" + brandName + "': Đang có sản phẩm trong danh mục thuộc thương hiệu này.", 0};
        }

        return db->remove("brand", brandId);
    }

    OperationResult deleteRecord(Database* db, const std::string& tableName, int recordId)
    {
        if (!db) return OperationResult{false, "Cơ sở dữ liệu chưa được khởi tạo.", 0};

        if (isImmutableTable(tableName)) {
            return OperationResult{false, "Dữ liệu hệ thống / chứng từ đã xác nhận không được phép xóa.", 0};
        }

        if (tableName == "product") return deleteProduct(db, recordId);
        if (tableName == "customer") return deleteCustomer(db, recordId);
        if (tableName == "brand") return deleteBrand(db, recordId);

        return db->remove(tableName, recordId);
    }
}

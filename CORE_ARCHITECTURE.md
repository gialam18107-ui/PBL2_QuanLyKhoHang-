# Kiến trúc lõi (`datastructure/`, `database/`, `query/`)

> [!IMPORTANT]
> **BẮT BUỘC ĐỌC `schema/` TRƯỚC KHI VIẾT CODE**
>
> Trước khi viết bất kỳ hàm truy vấn, CRUD, UI dialog, hay struct mới nào, **phải** đọc trước:
> - [Schema.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/schema/Schema.h) & [Schema.cpp](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/schema/Schema.cpp) — danh sách cột, kiểu dữ liệu, khóa ngoại (FK), và index có sẵn của **41 bảng lõi + 24 bảng spec**.
> - `QuanLyKhoHang_schema.json` & [project_rules.md](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/project_rules.md) — quy tắc nghiệp vụ, ràng buộc, vòng đời trạng thái.
> - [UserQuery.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/schema/UserQuery.h), `UserCreate.h`, `UserUpdate.h`, `UserDelete.h` — các hàm truy vấn & CRUD đã có sẵn.
>
> **3 nguyên tắc cứng:**
> 1. **Cấm tạo struct/DTO trùng lặp với bản ghi bảng (`Record`)**: Khi một truy vấn trả về dữ liệu của một bảng (vd `product`, `customer`, `unit_inventory`), hãy trả trực tiếp `Record` hoặc `Vector<Record>`. *(Bài học từ `PickerProductInfo` — gói lại 100% các cột vốn đã nằm sẵn trong `Record` của bảng `product`.)*
> 2. **Cấm dùng STL containers / smart pointers** (`std::vector`, `std::map`, `std::unordered_map`, `std::list`, `std::shared_ptr`, `std::unique_ptr`) trong `datastructure/`, `database/`, `query/`, `schema/` — chỉ dùng `Vector`, `HashMap`, `AvlTree`, `Pair` tự cài đặt (cho phép `std::string`, `std::variant`, và `std::sort` trên `Vector<Record>`).
> 3. **Tách biệt tầng UI (`ui/`)**: Không viết truy vấn trực tiếp hay quét thô `Table` trong `ui/*.cpp` — mọi truy vấn nghiệp vụ phải đi qua `user_query::*`.

---

## 1. Tầng `datastructure/`

| Cấu trúc | File | Cài đặt & Đặc điểm | API chính |
| :--- | :--- | :--- | :--- |
| **`Vector<T>`** | [Vector.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/datastructure/vector/Vector.h) | Mảng động tự cài đặt dùng placement-new (`::operator new`), đầy đủ Rule of 5, cấp phát gấp đôi khi đầy (mặc định 8). | `push_back`, `emplace_back`, `pop_back`, `reserve`, `resize`, `insert`, `erase`, `at`, `operator[]`, `front`, `back`, `clear`, `size`, `empty`, `begin`/`end` |
| **`Pair<T1, T2>`** | [Pair.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/datastructure/hashmap/Pair.h) | Cặp giá trị + helper `makePair(a, b)`. Hỗ trợ so sánh thứ tự từ điển (`==`, `!=`, `<`, `>`, `<=`, `>=`) và **so sánh dị kiểu trực tiếp với `T1`** (phục vụ `AVLTreeIndex::lower_bound(value)` trên `Pair<Value, size_t>`). | `first`, `second`, `makePair` |
| **`HashMap<K, V, H>`** | [HashMap.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/datastructure/hashmap/HashMap.h) | Separate chaining, load factor `0.75` (rehash ×2), băm **FNV-1a 64-bit** cho `std::string`. Có chuyên biệt hóa `Hash<int>`, `Hash<long long>`, `Hash<size_t>`, `Hash<double>`, `Hash<Value>`, `Hash<Pair<T1, T2>>`. Hàm `valueToKey(v)` mã hóa tag kiểu (`null:`, `i:`, `d:`, `s:`, `b:1`/`b:0`). | `insert`, `operator[]`, `get`, `find`, `contains`/`has`, `erase`/`remove`, `clear`, `size`, `empty`, `getKeys`, `getValues`, `getEntries`, iterators |
| **`AvlTree<K, V>`** | [AvlTree.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/datastructure/avltree/AvlTree.h), [AvlTree.cpp](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/datastructure/avltree/AvlTree.cpp) | Cây nhị phân cân bằng AVL (quay `__ll`, `__rr`, `__lr`, `__rl`). Iterator duyệt **in-order** (tăng dần) bằng stack `Vector<Node*>`. Hỗ trợ `lower_bound<TargetKey>(key)` (so sánh dị kiểu). `insert` có 4 overload copy/move và **không ghi đè** khi trùng key (trả `false`). | `insert`, `get`, `operator[]`, `contains`, `remove`, `clear`, `getSize`, `empty`, `lower_bound`, iterators |

---

## 2. Tầng `database/`

### 2.1. Giá trị, Bản ghi & Cột
- **`Value` & `Record`** ([Record.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Record.h), [Record.cpp](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Record.cpp)):
  - `using Value = std::variant<std::monostate, int, double, std::string, bool>;`
  - NULL biểu diễn bằng `std::monostate` (kiểm tra bằng `isNull(v)`).
  - `valueToString(v)`: trả `"NULL"` cho `monostate`, `"1"` / `"0"` cho `bool`.
  - `Record` bọc `HashMap<string, Value>`: `set`, `has`, `get` *(throw `runtime_error` nếu thiếu cột)*, `getValues`, `remove`, `clear`, `size`, `==`/`!=`, `print`.
- **`Column` & `DataType`** ([Column.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Column.h), [Column.cpp](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Column.cpp)):
  - `DataType::{INTEGER, VARCHAR, CHAR, TEXT, DATE, BOOLEAN}`.
  - Thuộc tính: `name`, `type`, `autoIncrement`, `defaultValue` (`Value`).

### 2.2. Ràng buộc (`Constraint`)
- File: [Constraint.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Constraint.h), [Constraint.cpp](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Constraint.cpp).
- Đa hình qua lớp trừu tượng `Constraint` (có `clone()` và `validate(value, table)`):
  - `PrimaryKeyConstraint` (không null, duy nhất)
  - `UniqueConstraint` (duy nhất khi khác null; bỏ qua chuỗi rỗng nếu cột nullable)
  - `ForeignKeyConstraint` (giá trị khác null phải tồn tại ở `referenceTable.referenceColumn`)
  - `NotNullConstraint` (cấm `monostate`)
- **Cơ chế tự tạo Index trong `Table::addConstraint`**:
  - `PRIMARY_KEY` / `UNIQUE` → tự động tạo (hoặc nâng cấp từ `HASH_TREE` lên) **`IndexType::HASH`**.
  - `FOREIGN_KEY` → tự động tạo **`IndexType::HASH_TREE`** nếu cột chưa có index.

### 2.3. Chỉ mục (`Index`)
- File: [Index.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Index.h), [Index.cpp](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Index.cpp).
- Mỗi cột có tối đa **1 index**, định danh trực tiếp bằng `columnName`:
  - **`HashIndex`** (`IndexType::HASH`): `HashMap<string, size_t>` — tra cứu 1-1 chính xác $O(1)$ (PK, mã unique, serial).
  - **`AVLTreeIndex`** (`IndexType::AVL`): `AvlTree<Pair<Value, size_t>, char>` — tra cứu chính xác và khoảng `findRange(minVal, maxVal)` $O(\log n + k)$ (các cột ngày `DATE`).
  - **`HashTreeIndex`** (`IndexType::HASH_TREE`): `HashMap<string, AvlTree<size_t, char>>` — nhóm nhiều dòng theo giá trị rời rạc, tra bucket $O(1)$ và duyệt theo `rowIndex` tăng dần (FK, `status`, `type`, `is_sold`, `category`, `brand`, thông số phần cứng).
- API: `contains(val)` & `findFirst(val, outRowIndex)` *(zero-allocation)*, `find(val)` (`Vector<size_t>`), `findRange(minVal, maxVal)`.

### 2.4. Bảng & Con trỏ đọc (`Table` & `TableView`)
- File: [Table.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Table.h), [Table.cpp](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Table.cpp), [TableView.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/TableView.h).
- Lưu trữ: `Vector<Record> rows` + mảng tombstone xóa mềm `Vector<unsigned char> deletedRows`.
- Tự dọn nén `compactIfNeeded()`: chạy khi `activeViewCount == 0` và `deletedRowCount >= rows.size() / 2`, dịch các dòng còn sống và **rebuild toàn bộ index**.
- **`TableView`**: Cursor **zero-copy** trả `const Record&`, bỏ qua dòng đã xóa, ghim `activeViewCount` khi còn tồn tại (tránh compact giữa lúc đang duyệt).
  - **Lưu ý**: `TableView` **không có `operator[]`** — luôn duyệt bằng range-for: `for (const auto& r : tbl->view(...))`.
- 3 overload `view()`:
  - `view()` — full table scan.
  - `view(col, val)` — dùng index nếu có, ngược lại fallback scan.
  - `view(col, minVal, maxVal)` — dùng `AVLTreeIndex` nếu có, ngược lại fallback scan.
- Tra cứu khóa chính nhanh $O(1)$: `getRecordById(id)`.
- Ghi dữ liệu (gọi qua `Database`): `insert(record)`, `updateById(id, newValues)` *(chỉ kiểm tra ràng buộc & cập nhật index của cột thực sự thay đổi)*, `removeById(id, allowCompact)`.

### 2.5. Cơ sở dữ liệu & Giao dịch (`Database` & `OperationResult`)
- File: [Database.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Database.h), [Database.cpp](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/Database.cpp), [OperationResult.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/database/OperationResult.h).
- Sở hữu `HashMap<string, Table*> tables` (non-copyable, movable, tự giải phóng bộ nhớ trong destructor).
- `getTable(name)` chỉ trả `const Table*` (read-only); mọi thao tác ghi phải qua `Database`:
  - `insert(tableName, record)` / `insertRecord(tableName, record)`
  - `update(tableName, recordId, newValues)`
  - `remove(tableName, recordId)` — tự động kiểm tra toàn vẹn tham chiếu `isReferenced()` trên toàn bộ bảng con trước khi xóa.
- **Transaction bằng Undo Log** (`Vector<UndoEntry>`):
  - `beginTransaction()` — bật ghi log `INSERT` / `UPDATE` (lưu `oldRecord`) / `REMOVE` (lưu `rowIndex`).
  - `commit()` — gọi `compactIfNeeded()` trên mọi bảng và xóa log.
  - `rollback()` — hoàn tác ngược từ cuối về đầu (`undoInsert` kèm `oldAutoIncrement`, `undoUpdate`, `undoRemove`).
- **`OperationResult`**: `{ bool success; std::string message; int affectedCount = 0; }` (có `operator bool()`).

---

## 3. Tầng `query/`

- File: [Query.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/query/Query.h), [Query.cpp](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/query/Query.cpp).
- `Query::sum(data, groupedCol(s), calcCol(s))` — gom nhóm bằng `HashMap`, hỗ trợ 1 hoặc 2 cột nhóm / cột tính (bỏ qua `NULL`).
- `Query::count(data, groupedCol(s), calcCol(s))` — đếm giá trị khác `NULL` theo nhóm.
- `Query::querySort(data, groupedCol(s), ascending)` — sắp xếp tại chỗ bằng `std::sort` trên `Vector<Record>&` (xử lý `NULL` nhỏ nhất, so sánh số học `int`/`double`).
- `Query::filterRecords(table, col, val)` & `Query::filterRecords(table, col, minVal, maxVal)` — bọc `table.view(...)` thành `Vector<Record>`.

---

## 4. Checklist trước khi viết code mới

- [ ] Đã đọc [Schema.cpp](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/schema/Schema.cpp) / [UserQuery.h](file:///d:/University/Term_3/PBL2/PBL2_QuanLyKhoHang-/schema/UserQuery.h) để kiểm tra cột, kiểu dữ liệu, FK và hàm sẵn có chưa?
- [ ] Có đang vô tình tạo struct DTO mới trùng với `Record` của một bảng không? Nếu trùng → trả `Record` / `Vector<Record>` trực tiếp.
- [ ] Đã tận dụng index có sẵn (`HASH` cho PK/UNIQUE, `HASH_TREE` cho FK/categorical, `AVL` cho `DATE`) trước khi nghĩ đến tạo index mới chưa?
- [ ] Code trong `datastructure/`, `database/`, `query/`, `schema/` có tuyệt đối sạch STL containers / smart pointers không?
- [ ] Mọi truy vấn từ `ui/*.cpp` có đi qua `user_query::*` thay vì quét thẳng `Table` không?

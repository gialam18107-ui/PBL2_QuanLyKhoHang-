#include "UserQuery.h"
#include "datastructure/hashmap/HashMap.h"
#include "query/Query.h"
#include <fstream>
#include <cstdio>
#include <cctype>

using namespace std;

namespace user_query {

namespace {

// Strip table prefix from column name if present (e.g. "product.is_sold" -> "is_sold")
inline string stripPrefix(const string &col, const string &prefix) {
	if (col.rfind(prefix, 0) == 0)
		return col.substr(prefix.length());
	return col;
}

// Convert UTF-8 string to lower case (ASCII + Vietnamese accented letters, preserving diacritics)
inline string toLowerStr(const string &s) {
	string out;
	out.reserve(s.size());
	size_t i = 0;
	while (i < s.size()) {
		unsigned char b0 = static_cast<unsigned char>(s[i]);
		if (b0 < 0x80u) {
			if (b0 >= 'A' && b0 <= 'Z') {
				out.push_back(static_cast<char>(b0 - 'A' + 'a'));
			} else {
				out.push_back(static_cast<char>(b0));
			}
			++i;
		} else if ((b0 & 0xE0u) == 0xC0u && i + 1 < s.size()) {
			unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
			if ((b1 & 0xC0u) == 0x80u) {
				unsigned int cp = ((b0 & 0x1Fu) << 6) | (b1 & 0x3Fu);
				if (cp >= 0x00C0u && cp <= 0x00DEu && cp != 0x00D7u) {
					cp += 0x20u;
				} else if (cp == 0x0102u || cp == 0x0110u || cp == 0x0128u ||
				           cp == 0x0168u || cp == 0x01A0u || cp == 0x01AFu) {
					cp += 1u;
				}
				out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
				out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
				i += 2;
			} else {
				out.push_back(static_cast<char>(b0));
				++i;
			}
		} else if ((b0 & 0xF0u) == 0xE0u && i + 2 < s.size()) {
			unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
			unsigned char b2 = static_cast<unsigned char>(s[i + 2]);
			if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
				unsigned int cp = ((b0 & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
				if (cp >= 0x1EA0u && cp <= 0x1EF8u && (cp & 1u) == 0u) {
					cp += 1u;
				}
				out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
				out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
				out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
				i += 3;
			} else {
				out.push_back(static_cast<char>(b0));
				++i;
			}
		} else {
			out.push_back(static_cast<char>(b0));
			++i;
		}
	}
	return out;
}

inline void splitWhitespaceTokens(const string &lowerStr, Vector<string> &tokens) {
	tokens.clear();
	size_t i = 0;
	while (i < lowerStr.size()) {
		while (i < lowerStr.size() && (lowerStr[i] == ' ' || lowerStr[i] == '\t' || lowerStr[i] == '\r' || lowerStr[i] == '\n')) {
			++i;
		}
		if (i >= lowerStr.size()) break;
		size_t start = i;
		while (i < lowerStr.size() && lowerStr[i] != ' ' && lowerStr[i] != '\t' && lowerStr[i] != '\r' && lowerStr[i] != '\n') {
			++i;
		}
		tokens.push_back(lowerStr.substr(start, i - start));
	}
}

// Extract outbound transaction ID handling possible schema typo variations
inline Value extractOtId(const Record &r) {
	if (r.has("outbound_trainsaction_id"))
		return r.get("outbound_trainsaction_id");
	if (r.has("outbound_transaction_id"))
		return r.get("outbound_transaction_id");
	return Value();
}

inline int safeGetInt(const Record &r, const string &col, int defaultVal = 0) {
	if (!r.has(col))
		return defaultVal;
	const auto &v = r.get(col);
	if (holds_alternative<int>(v))
		return get<int>(v);
	if (holds_alternative<double>(v))
		return static_cast<int>(get<double>(v));
	return defaultVal;
}

inline string safeGetString(const Record &r, const string &col, const string &defaultVal = "") {
	if (!r.has(col))
		return defaultVal;
	const auto &v = r.get(col);
	if (holds_alternative<monostate>(v))
		return defaultVal;
	return valueToString(v);
}

inline string safeGetStr(const Record &r, const string &col, const string &defaultVal = "") {
	return safeGetString(r, col, defaultVal);
}

} // anonymous namespace

// ============================================================
// 2. PRODUCT QUANTITY QUERY (Index: product.is_sold)
// ============================================================
void product_quantity_query(Database *db, Vector<Record> &results) {
	product_quantity_query(db, results, "", Value());
}

void product_quantity_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db)
		return;

	const Table* pTable = db->getTable("product");
	if (!pTable)
		return;

	string col = stripPrefix(indexedColumn, "product_quantity.");
	col = stripPrefix(col, "product.");

	Value filterVal = val;
	if (col == "is_sold" && holds_alternative<string>(val)) {
		const string& rawStr = get<string>(val);
		string s = toLowerStr(rawStr);
		if (s == "true" || s == "1" || s == "đang bán" || s == "đang kinh doanh" || rawStr == "Đang kinh doanh")
			filterVal = true;
		else if (s == "false" || s == "0" || s == "ngừng bán" || s == "ngừng kinh doanh" || rawStr == "Ngừng kinh doanh")
			filterVal = false;
	}

	TableView prodSource = !col.empty() ? pTable->view(col, filterVal) : pTable->view();

	for (const Record &p : prodSource) {
		Record out;
		if (p.has("product_id")) {
			out.set("product.product_id", p.get("product_id"));
			out.set("product_id", p.get("product_id"));
		}
		if (p.has("product_code"))
			out.set("product.product_code", p.get("product_code"));
		if (p.has("barcode"))
			out.set("product.barcode", p.get("barcode"));
		if (p.has("sku"))
			out.set("product.sku", p.get("sku"));
		if (p.has("product_name"))
			out.set("product.product_name", p.get("product_name"));
		if (p.has("brand"))
			out.set("product.brand", p.get("brand"));
		if (p.has("category"))
			out.set("product.category", p.get("category"));

		int avail = safeGetInt(p, "available_quantity");
		int warr = safeGetInt(p, "warranty_quantity");
		int scrap = safeGetInt(p, "scrapped_quantity");

		out.set("product.available_quantity", avail);
		out.set("available_quantity", avail);
		out.set("product_quantity.available_quan", avail);
		out.set("available_quan", avail);

		out.set("product.warranty_quantity", warr);
		out.set("warranty_quantity", warr);
		out.set("product_quantity.warranty_quan", warr);
		out.set("warranty_quan", warr);

		out.set("product.scrapped_quantity", scrap);
		out.set("scrapped_quantity", scrap);
		out.set("product_quantity.scrapped_quan", scrap);
		out.set("scrapped_quan", scrap);

		if (p.has("is_sold"))
			out.set("product.is_sold", p.get("is_sold"));

		results.push_back(std::move(out));
	}
}

// ============================================================
// 3. UNIT INVENTORY QUERY (Index: serial, status)
// ============================================================
void unit_inventory_query(Database *db, Vector<Record> &results) {
	unit_inventory_query(db, results, "", Value());
}

void unit_inventory_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db)
		return;

	const Table* uTable = db->getTable("unit_inventory");
	const Table* pTable = db->getTable("product");
	if (!uTable || !pTable)
		return;

	string col = stripPrefix(indexedColumn, "unit_inventory.");
	col = stripPrefix(col, "product.");

	auto processUnit = [&](const Record &u) {
		if (!u.has("product_id"))
			return;
		int pid = safeGetInt(u, "product_id");
		const Record* p = pTable->getRecordById(pid);
		if (p) {
			Record out;
			if (u.has("unit_id")) {
				out.set("unit_inventory.unit_id", u.get("unit_id"));
				out.set("unit_id", u.get("unit_id"));
			}
			if (p->has("product_name"))
				out.set("product.product_name", p->get("product_name"));
			if (u.has("serial"))
				out.set("unit_inventory.serial", u.get("serial"));
			if (u.has("status"))
				out.set("unit_inventory.status", u.get("status"));
			results.push_back(std::move(out));
		}
	};

	TableView uSource = !col.empty() ? uTable->view(col, val) : uTable->view();
	for (const auto &r : uSource) {
		processUnit(r);
	}
}

// ============================================================
// 4. STATUS HISTORY QUERY
// ============================================================
void status_history_query(Database *db, Vector<Record> &results) {
	status_history_query(db, results, "", Value(), Value());
}

void status_history_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	status_history_query(db, results, indexedColumn, val, Value());
}

void status_history_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &minVal,
	const Value &maxVal) {
	results.clear();
	if (!db)
		return;

	const Table* shTable = db->getTable("status_history");
	const Table* uTable = db->getTable("unit_inventory");
	const Table* dTable = db->getTable("delivery");
	const Table* sTable = db->getTable("shipment");
	const Table* aTable = db->getTable("adjustment_movement");
	if (!shTable || !uTable)
		return;

	const Value &val = minVal;
	bool hasRange = (minVal.index() != 0 && maxVal.index() != 0);

	string col = stripPrefix(indexedColumn, "status_history.");
	col = stripPrefix(col, "unit_inventory.");

	bool filterByTxCode = (col == "transaction");
	bool filterByDate = (col == "date");
	bool filterBySerial = (col == "serial");

	auto processSh = [&](const Record &sh) {
		if (!sh.has("unit_id"))
			return;
		int uid = safeGetInt(sh, "unit_id");
		const Record* u = uTable->getRecordById(uid);
		if (!u)
			return;

		Record out;
		if (sh.has("history_id")) {
			out.set("status_history.history_id", sh.get("history_id"));
			out.set("history_id", sh.get("history_id"));
		}
		if (u->has("serial"))
			out.set("unit_inventory.serial", u->get("serial"));
		if (sh.has("old_status"))
			out.set("status_history.old_status", sh.get("old_status"));
		if (sh.has("curr_status"))
			out.set("status_history.curr_status", sh.get("curr_status"));

		Value txCodeVal = "";
		Value dateVal;
		string t = "";
		if (sh.has("type") && holds_alternative<string>(sh.get("type"))) {
			t = get<string>(sh.get("type"));
		}
		int txId = safeGetInt(sh, "transaction");
		if (t == "INBOUND" && dTable && txId > 0) {
			const Record* d = dTable->getRecordById(txId);
			if (d) {
				if (d->has("delivery_code"))
					txCodeVal = d->get("delivery_code");
				if (d->has("delivery_at"))
					dateVal = d->get("delivery_at");
			}
		} else if (t == "OUTBOUND" && sTable && txId > 0) {
			const Record* s = sTable->getRecordById(txId);
			if (s) {
				if (s->has("shipment_code"))
					txCodeVal = s->get("shipment_code");
				if (s->has("ship_at"))
					dateVal = s->get("ship_at");
			}
		} else if (t == "ADJUSTMENT" && aTable && txId > 0) {
			const Record* a = aTable->getRecordById(txId);
			if (a) {
				if (a->has("adjust_code"))
					txCodeVal = a->get("adjust_code");
				if (a->has("adjusted_at"))
					dateVal = a->get("adjusted_at");
			}
		}

		out.set("status_history.transaction", txCodeVal);
		if (sh.has("type"))
			out.set("status_history.type", sh.get("type"));
		out.set("status_history.date", dateVal);

		results.push_back(std::move(out));
	};

	auto processByTxAndType = [&](const Value& txIdVal, const string& expectedType) {
		for (const auto& sh : shTable->view("transaction", txIdVal)) {
			if (sh.has("type") && holds_alternative<string>(sh.get("type")) &&
			    get<string>(sh.get("type")) == expectedType) {
				processSh(sh);
			}
		}
	};

	if (filterByTxCode) {
		if (dTable) {
			for (const auto& d : dTable->view("delivery_code", val)) {
				if (d.has("delivery_id"))
					processByTxAndType(d.get("delivery_id"), "INBOUND");
			}
		}
		if (sTable) {
			for (const auto& s : sTable->view("shipment_code", val)) {
				if (s.has("shipment_id"))
					processByTxAndType(s.get("shipment_id"), "OUTBOUND");
			}
		}
		if (aTable) {
			for (const auto& a : aTable->view("adjust_code", val)) {
				if (a.has("adjust_id"))
					processByTxAndType(a.get("adjust_id"), "ADJUSTMENT");
			}
		}
	} else if (filterByDate) {
		if (dTable) {
			TableView matchedD = hasRange ? dTable->view("delivery_at", minVal, maxVal) : dTable->view("delivery_at", val);
			for (const auto& d : matchedD) {
				if (d.has("delivery_id"))
					processByTxAndType(d.get("delivery_id"), "INBOUND");
			}
		}
		if (sTable) {
			TableView matchedS = hasRange ? sTable->view("ship_at", minVal, maxVal) : sTable->view("ship_at", val);
			for (const auto& s : matchedS) {
				if (s.has("shipment_id"))
					processByTxAndType(s.get("shipment_id"), "OUTBOUND");
			}
		}
		if (aTable) {
			TableView matchedA = hasRange ? aTable->view("adjusted_at", minVal, maxVal) : aTable->view("adjusted_at", val);
			for (const auto& a : matchedA) {
				if (a.has("adjust_id"))
					processByTxAndType(a.get("adjust_id"), "ADJUSTMENT");
			}
		}
	} else if (filterBySerial) {
		for (const auto& u : uTable->view("serial", val)) {
			if (u.has("unit_id")) {
				for (const auto& sh : shTable->view("unit_id", u.get("unit_id"))) {
					processSh(sh);
				}
			}
		}
	} else if (!col.empty()) {
		TableView shFiltered = hasRange ? shTable->view(col, minVal, maxVal) : shTable->view(col, val);
		for (const auto& sh : shFiltered) {
			processSh(sh);
		}
	} else {
		for (const auto &r : shTable->view()) {
			processSh(r);
		}
	}
}

// ============================================================
// 5. INBOUND TRANSACTION QUERY (Index: inbound_transaction.order_at)
// ============================================================
namespace {

void inbound_transaction_query_impl(Database *db, Vector<Record> &results,
	const string &indexedColumn, bool isRange,
	const Value &val1, const Value &val2) {
	results.clear();
	if (!db)
		return;

	const Table* itTable = db->getTable("inbound_transaction");
	const Table* cTable = db->getTable("customer");
	if (!itTable || !cTable)
		return;

	string col = stripPrefix(indexedColumn, "inbound_transaction.");
	col = stripPrefix(col, "customer.");
	col = stripPrefix(col, "inbound_type.");

	auto processIt = [&](const Record &it) {
		Record out;
		if (it.has("inbound_transaction_id")) {
			out.set("inbound_transaction.inbound_transaction_id", it.get("inbound_transaction_id"));
			out.set("inbound_transaction_id", it.get("inbound_transaction_id"));
			out.set("inbound_id", it.get("inbound_transaction_id"));
		}
		if (it.has("inbound_code"))
			out.set("inbound_transaction.inbound_code", it.get("inbound_code"));
		if (it.has("source_code") && !isNull(it.get("source_code"))) {
			out.set("inbound_transaction.source_code", it.get("source_code"));
			out.set("source_code", it.get("source_code"));
		} else {
			out.set("inbound_transaction.source_code", std::string(""));
			out.set("source_code", std::string(""));
		}

		std::string custCode = "";
		if (it.has("customer_id") && !isNull(it.get("customer_id"))) {
			int cid = safeGetInt(it, "customer_id");
			const Record* cRec = cTable->getRecordById(cid);
			if (cRec && cRec->has("customer_code")) {
				custCode = std::get<std::string>(cRec->get("customer_code"));
			}
		}
		out.set("customer.customer_code", custCode);
		out.set("customer_code", custCode);

		if (it.has("order_at"))
			out.set("inbound_transaction.order_at", it.get("order_at"));
		if (it.has("type"))
			out.set("inbound_transaction.type", it.get("type"));
		if (it.has("status"))
			out.set("inbound_transaction.status", it.get("status"));
		if (it.has("note"))
			out.set("inbound_transaction.note", it.get("note"));
		results.push_back(std::move(out));
	};

	if (!col.empty()) {
		if (col == "customer_code") {
			TableView custs = cTable->view("customer_code", val1);
			for (const auto& c : custs) {
				if (c.has("customer_id")) {
					for (const auto& it : itTable->view("customer_id", c.get("customer_id"))) {
						processIt(it);
					}
				}
			}
		} else {
			TableView itSource = isRange ? itTable->view(col, val1, val2) : itTable->view(col, val1);
			for (const auto& it : itSource) {
				processIt(it);
			}
		}
	} else {
		for (const auto &r : itTable->view()) {
			processIt(r);
		}
	}
}

} // anonymous namespace

void inbound_transaction_query(Database *db, Vector<Record> &results) {
	inbound_transaction_query_impl(db, results, "", false, Value(), Value());
}

void inbound_transaction_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	inbound_transaction_query_impl(db, results, indexedColumn, false, val, Value());
}

void inbound_transaction_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &minVal,
	const Value &maxVal) {
	inbound_transaction_query_impl(db, results, indexedColumn, true, minVal, maxVal);
}

// ============================================================
// 6. INBOUND DETAIL QUERY
// ============================================================
void inbound_detail_query(Database *db, Vector<Record> &results) {
	inbound_detail_query(db, results, "", Value());
}

void inbound_detail_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db)
		return;

	const Table* idTable = db->getTable("inbound_detail");
	const Table* itTable = db->getTable("inbound_transaction");
	const Table* pTable = db->getTable("product");
	if (!idTable || !itTable || !pTable)
		return;

	string col = stripPrefix(indexedColumn, "inbound_detail.");
	col = stripPrefix(col, "inbound_transaction.");
	col = stripPrefix(col, "product.");

	auto processId = [&](const Record &id) {
		if (!id.has("inbound_transaction_id") || !id.has("product_id"))
			return;
		int inTxnId = safeGetInt(id, "inbound_transaction_id");
		int pid = safeGetInt(id, "product_id");
		const Record* it = itTable->getRecordById(inTxnId);
		const Record* p = pTable->getRecordById(pid);
		if (it && p) {
			Record out;
			if (id.has("inbound_detail_id")) {
				out.set("inbound_detail.inbound_detail_id", id.get("inbound_detail_id"));
				out.set("inbound_detail_id", id.get("inbound_detail_id"));
			}
			if (it->has("inbound_code"))
				out.set("inbound_transaction.inbound_code", it->get("inbound_code"));
			if (id.has("product_id")) {
				out.set("inbound_detail.product_id", id.get("product_id"));
				out.set("product.product_id", id.get("product_id"));
				out.set("product_id", id.get("product_id"));
			}
			if (p->has("product_code")) {
				out.set("product.product_code", p->get("product_code"));
				out.set("product_code", p->get("product_code"));
			}
			if (p->has("product_name")) {
				out.set("product.product_name", p->get("product_name"));
				out.set("product_name", p->get("product_name"));
			}
			if (id.has("ordered_quantity")) {
				out.set("inbound_detail.ordered_quantity", id.get("ordered_quantity"));
				out.set("ordered_quantity", id.get("ordered_quantity"));
			}
			if (id.has("actual_quantity")) {
				out.set("inbound_detail.actual_quantity", id.get("actual_quantity"));
				out.set("actual_quantity", id.get("actual_quantity"));
			}
			results.push_back(std::move(out));
		}
	};

	if (!col.empty()) {
		if (col == "inbound_code") {
			for (const auto& txn : itTable->view("inbound_code", val)) {
				if (txn.has("inbound_transaction_id")) {
					for (const auto& id : idTable->view("inbound_transaction_id", txn.get("inbound_transaction_id"))) {
						processId(id);
					}
				}
			}
		} else if (col == "product_code") {
			for (const auto& prod : pTable->view("product_code", val)) {
				if (prod.has("product_id")) {
					for (const auto& id : idTable->view("product_id", prod.get("product_id"))) {
						processId(id);
					}
				}
			}
		} else {
			for (const auto& id : idTable->view(col, val)) {
				processId(id);
			}
		}
	} else {
		for (const auto &r : idTable->view()) {
			processId(r);
		}
	}
}

// ============================================================
// 7. DELIVERY QUERY (Index: delivery.delivery_at, expected_at)
// ============================================================
namespace {

void delivery_query_impl(Database *db, Vector<Record> &results,
	const string &indexedColumn, bool isRange,
	const Value &val1, const Value &val2) {
	results.clear();
	if (!db)
		return;

	const Table* dTable = db->getTable("delivery");
	const Table* itTable = db->getTable("inbound_transaction");
	if (!dTable || !itTable)
		return;

	string col = stripPrefix(indexedColumn, "delivery.");
	col = stripPrefix(col, "inbound_transaction.");

	auto processDelivery = [&](const Record &d) {
		Record out;
		if (d.has("delivery_id")) {
			out.set("delivery.delivery_id", d.get("delivery_id"));
			out.set("delivery_id", d.get("delivery_id"));
		}
		if (d.has("delivery_code"))
			out.set("delivery.delivery_code", d.get("delivery_code"));

		if (d.has("inbound_transaction_id")) {
			int inTxnId = safeGetInt(d, "inbound_transaction_id");
			const Record* inTxn = itTable->getRecordById(inTxnId);
			if (inTxn && inTxn->has("inbound_code")) {
				out.set("inbound_transaction.inbound_code", inTxn->get("inbound_code"));
			}
		}

		if (d.has("delivery_at"))
			out.set("delivery.delivery_at", d.get("delivery_at"));
		if (d.has("expected_at"))
			out.set("delivery.expected_at", d.get("expected_at"));
		if (d.has("status"))
			out.set("delivery.status", d.get("status"));

		results.push_back(std::move(out));
	};

	if (!col.empty()) {
		if (col == "inbound_code") {
			TableView txns = itTable->view("inbound_code", val1);
			for (const auto& txn : txns) {
				if (txn.has("inbound_transaction_id")) {
					for (const auto& d : dTable->view("inbound_transaction_id", txn.get("inbound_transaction_id"))) {
						processDelivery(d);
					}
				}
			}
		} else {
			TableView dSource = isRange ? dTable->view(col, val1, val2) : dTable->view(col, val1);
			for (const auto& d : dSource) {
				processDelivery(d);
			}
		}
	} else {
		for (const auto &r : dTable->view()) {
			processDelivery(r);
		}
	}
}

} // anonymous namespace

void delivery_query(Database *db, Vector<Record> &results) {
	delivery_query_impl(db, results, "", false, Value(), Value());
}

void delivery_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	delivery_query_impl(db, results, indexedColumn, false, val, Value());
}

void delivery_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &minVal,
	const Value &maxVal) {
	delivery_query_impl(db, results, indexedColumn, true, minVal, maxVal);
}

// ============================================================
// 8. DELIVERY DETAIL QUERY (Index: delivery.delivery_at, expected_at)
// ============================================================
namespace {

void delivery_detail_query_impl(Database *db, Vector<Record> &results,
	const string &indexedColumn, bool isRange,
	const Value &val1, const Value &val2) {
	results.clear();
	if (!db)
		return;

	const Table* ddTable = db->getTable("delivery_detail");
	const Table* dTable = db->getTable("delivery");
	const Table* pTable = db->getTable("product");
	if (!ddTable || !dTable || !pTable)
		return;

	string col = stripPrefix(indexedColumn, "delivery_detail.");
	col = stripPrefix(col, "delivery.");
	col = stripPrefix(col, "product.");

	auto processDd = [&](const Record &dd) {
		if (!dd.has("delivery_id") || !dd.has("product_id"))
			return;
		int delId = safeGetInt(dd, "delivery_id");
		int pid = safeGetInt(dd, "product_id");
		const Record* d = dTable->getRecordById(delId);
		const Record* p = pTable->getRecordById(pid);
		if (d && p) {
			Record out;
			if (dd.has("delivery_detail_id")) {
				out.set("delivery_detail.delivery_detail_id", dd.get("delivery_detail_id"));
				out.set("delivery_detail_id", dd.get("delivery_detail_id"));
			}
			if (d->has("delivery_code"))
				out.set("delivery.delivery_code", d->get("delivery_code"));
			if (dd.has("product_id")) {
				out.set("delivery_detail.product_id", dd.get("product_id"));
				out.set("product.product_id", dd.get("product_id"));
				out.set("product_id", dd.get("product_id"));
			}
			if (p->has("product_code")) {
				out.set("product.product_code", p->get("product_code"));
				out.set("product_code", p->get("product_code"));
			}
			if (p->has("product_name")) {
				out.set("product.product_name", p->get("product_name"));
				out.set("product_name", p->get("product_name"));
			}
			if (dd.has("received_quantity")) {
				out.set("delivery_detail.received_quantity", dd.get("received_quantity"));
				out.set("received_quantity", dd.get("received_quantity"));
			}
			if (dd.has("actual_quantity")) {
				out.set("delivery_detail.actual_quantity", dd.get("actual_quantity"));
				out.set("actual_quantity", dd.get("actual_quantity"));
			}
			results.push_back(std::move(out));
		}
	};

	if (!col.empty()) {
		if (col == "delivery_code") {
			for (const auto& deliv : dTable->view("delivery_code", val1)) {
				if (deliv.has("delivery_id")) {
					for (const auto& dd : ddTable->view("delivery_id", deliv.get("delivery_id"))) {
						processDd(dd);
					}
				}
			}
		} else if (col == "product_code") {
			for (const auto& prod : pTable->view("product_code", val1)) {
				if (prod.has("product_id")) {
					for (const auto& dd : ddTable->view("product_id", prod.get("product_id"))) {
						processDd(dd);
					}
				}
			}
		} else if (col == "delivery_at" || col == "expected_at") {
			TableView delivs = isRange ? dTable->view(col, val1, val2) : dTable->view(col, val1);
			for (const auto& deliv : delivs) {
				if (deliv.has("delivery_id")) {
					for (const auto& dd : ddTable->view("delivery_id", deliv.get("delivery_id"))) {
						processDd(dd);
					}
				}
			}
		} else {
			TableView ddSource = isRange ? ddTable->view(col, val1, val2) : ddTable->view(col, val1);
			for (const auto& dd : ddSource) {
				processDd(dd);
			}
		}
	} else {
		for (const auto &r : ddTable->view()) {
			processDd(r);
		}
	}
}

} // anonymous namespace

void delivery_detail_query(Database *db, Vector<Record> &results) {
	delivery_detail_query_impl(db, results, "", false, Value(), Value());
}

void delivery_detail_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	delivery_detail_query_impl(db, results, indexedColumn, false, val, Value());
}

void delivery_detail_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &minVal,
	const Value &maxVal) {
	delivery_detail_query_impl(db, results, indexedColumn, true, minVal, maxVal);
}

// ============================================================
// 9. OUTBOUND TRANSACTION QUERY (Index: outbound_transaction.order_at)
// ============================================================
namespace {

void outbound_transaction_query_impl(Database *db, Vector<Record> &results,
	const string &indexedColumn, bool isRange,
	const Value &val1, const Value &val2) {
	results.clear();
	if (!db)
		return;

	const Table* otTable = db->getTable("outbound_transaction");
	const Table* cTable = db->getTable("customer");
	if (!otTable || !cTable)
		return;

	string col = stripPrefix(indexedColumn, "outbound_transaction.");
	col = stripPrefix(col, "customer.");
	col = stripPrefix(col, "outbound_type.");

	auto processOt = [&](const Record &ot) {
		Record out;
		Value otId = extractOtId(ot);
		if (!holds_alternative<monostate>(otId)) {
			out.set("outbound_transaction.outbound_transaction_id", otId);
			out.set("outbound_transaction_id", otId);
			out.set("outbound_id", otId);
		}
		if (ot.has("outbound_code"))
			out.set("outbound_transaction.outbound_code", ot.get("outbound_code"));
		if (ot.has("source_code") && !isNull(ot.get("source_code"))) {
			out.set("outbound_transaction.source_code", ot.get("source_code"));
			out.set("source_code", ot.get("source_code"));
		} else {
			out.set("outbound_transaction.source_code", std::string(""));
			out.set("source_code", std::string(""));
		}

		std::string custCode = "";
		if (ot.has("customer_id") && !isNull(ot.get("customer_id"))) {
			int cid = safeGetInt(ot, "customer_id");
			const Record* cRec = cTable->getRecordById(cid);
			if (cRec && cRec->has("customer_code")) {
				custCode = std::get<std::string>(cRec->get("customer_code"));
			}
		}
		out.set("customer.customer_code", custCode);
		out.set("customer_code", custCode);

		if (ot.has("order_at"))
			out.set("outbound_transaction.order_at", ot.get("order_at"));
		if (ot.has("type"))
			out.set("outbound_transaction.type", ot.get("type"));
		if (ot.has("status"))
			out.set("outbound_transaction.status", ot.get("status"));
		if (ot.has("note"))
			out.set("outbound_transaction.note", ot.get("note"));
		results.push_back(std::move(out));
	};

	if (!col.empty()) {
		if (col == "customer_code") {
			for (const auto& c : cTable->view("customer_code", val1)) {
				if (c.has("customer_id")) {
					for (const auto& ot : otTable->view("customer_id", c.get("customer_id"))) {
						processOt(ot);
					}
				}
			}
		} else {
			TableView otSource = isRange ? otTable->view(col, val1, val2) : otTable->view(col, val1);
			for (const auto& ot : otSource) {
				processOt(ot);
			}
		}
	} else {
		for (const auto &r : otTable->view()) {
			processOt(r);
		}
	}
}

} // anonymous namespace

void outbound_transaction_query(Database *db, Vector<Record> &results) {
	outbound_transaction_query_impl(db, results, "", false, Value(), Value());
}

void outbound_transaction_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	outbound_transaction_query_impl(db, results, indexedColumn, false, val, Value());
}

void outbound_transaction_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &minVal,
	const Value &maxVal) {
	outbound_transaction_query_impl(db, results, indexedColumn, true, minVal, maxVal);
}

// ============================================================
// 10. OUTBOUND DETAIL QUERY
// ============================================================
void outbound_detail_query(Database *db, Vector<Record> &results) {
	outbound_detail_query(db, results, "", Value());
}

void outbound_detail_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db)
		return;

	const Table* odTable = db->getTable("outbound_detail");
	const Table* otTable = db->getTable("outbound_transaction");
	const Table* pTable = db->getTable("product");
	if (!odTable || !otTable || !pTable)
		return;

	string col = stripPrefix(indexedColumn, "outbound_detail.");
	col = stripPrefix(col, "outbound_transaction.");
	col = stripPrefix(col, "product.");

	auto processOd = [&](const Record &od) {
		if (!od.has("outbound_transaction_id") || !od.has("product_id"))
			return;
		int outTxnId = safeGetInt(od, "outbound_transaction_id");
		int pid = safeGetInt(od, "product_id");
		const Record* ot = otTable->getRecordById(outTxnId);
		const Record* p = pTable->getRecordById(pid);
		if (ot && p) {
			Record out;
			if (od.has("outbound_detail_id")) {
				out.set("outbound_detail.outbound_detail_id", od.get("outbound_detail_id"));
				out.set("outbound_detail_id", od.get("outbound_detail_id"));
			}
			if (ot->has("outbound_code"))
				out.set("outbound_transaction.outbound_code", ot->get("outbound_code"));
			if (od.has("product_id")) {
				out.set("outbound_detail.product_id", od.get("product_id"));
				out.set("product.product_id", od.get("product_id"));
				out.set("product_id", od.get("product_id"));
			}
			if (p->has("product_code")) {
				out.set("product.product_code", p->get("product_code"));
				out.set("product_code", p->get("product_code"));
			}
			if (p->has("product_name")) {
				out.set("product.product_name", p->get("product_name"));
				out.set("product_name", p->get("product_name"));
			}
			if (od.has("ordered_quantity")) {
				out.set("outbound_detail.ordered_quantity", od.get("ordered_quantity"));
				out.set("ordered_quantity", od.get("ordered_quantity"));
			}
			if (od.has("actual_quantity")) {
				out.set("outbound_detail.actual_quantity", od.get("actual_quantity"));
				out.set("actual_quantity", od.get("actual_quantity"));
			}
			results.push_back(std::move(out));
		}
	};

	if (!col.empty()) {
		if (col == "outbound_code") {
			for (const auto& txn : otTable->view("outbound_code", val)) {
				Value otId = extractOtId(txn);
				if (!holds_alternative<monostate>(otId)) {
					for (const auto& od : odTable->view("outbound_transaction_id", otId)) {
						processOd(od);
					}
				}
			}
		} else if (col == "product_code") {
			for (const auto& prod : pTable->view("product_code", val)) {
				if (prod.has("product_id")) {
					for (const auto& od : odTable->view("product_id", prod.get("product_id"))) {
						processOd(od);
					}
				}
			}
		} else {
			for (const auto& od : odTable->view(col, val)) {
				processOd(od);
			}
		}
	} else {
		for (const auto &r : odTable->view()) {
			processOd(r);
		}
	}
}

// ============================================================
// 11. SHIPMENT QUERY (Index: shipment.ship_at, expected_at)
// ============================================================
namespace {

void shipment_query_impl(Database *db, Vector<Record> &results,
	const string &indexedColumn, bool isRange,
	const Value &val1, const Value &val2) {
	results.clear();
	if (!db)
		return;

	const Table* sTable = db->getTable("shipment");
	const Table* otTable = db->getTable("outbound_transaction");
	if (!sTable || !otTable)
		return;

	string col = stripPrefix(indexedColumn, "shipment.");
	col = stripPrefix(col, "outbound_transaction.");

	auto processShip = [&](const Record &s) {
		Record out;
		if (s.has("shipment_id")) {
			out.set("shipment.shipment_id", s.get("shipment_id"));
			out.set("shipment_id", s.get("shipment_id"));
		}
		if (s.has("shipment_code"))
			out.set("shipment.shipment_code", s.get("shipment_code"));

		Value otId = extractOtId(s);
		if (holds_alternative<int>(otId)) {
			const Record* outTxn = otTable->getRecordById(get<int>(otId));
			if (outTxn && outTxn->has("outbound_code")) {
				out.set("outbound_transaction.outbound_code", outTxn->get("outbound_code"));
			}
		}

		if (s.has("ship_at"))
			out.set("shipment.ship_at", s.get("ship_at"));
		if (s.has("expected_at"))
			out.set("shipment.expected_at", s.get("expected_at"));
		if (s.has("status"))
			out.set("shipment.status", s.get("status"));

		results.push_back(std::move(out));
	};

	if (!col.empty()) {
		if (col == "outbound_code") {
			for (const auto& txn : otTable->view("outbound_code", val1)) {
				Value otId = extractOtId(txn);
				if (!holds_alternative<monostate>(otId)) {
					for (const auto& s : sTable->view("outbound_transaction_id", otId)) {
						processShip(s);
					}
				}
			}
		} else {
			TableView sSource = isRange ? sTable->view(col, val1, val2) : sTable->view(col, val1);
			for (const auto& s : sSource) {
				processShip(s);
			}
		}
	} else {
		for (const auto &r : sTable->view()) {
			processShip(r);
		}
	}
}

} // anonymous namespace

void shipment_query(Database *db, Vector<Record> &results) {
	shipment_query_impl(db, results, "", false, Value(), Value());
}

void shipment_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	shipment_query_impl(db, results, indexedColumn, false, val, Value());
}

void shipment_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &minVal,
	const Value &maxVal) {
	shipment_query_impl(db, results, indexedColumn, true, minVal, maxVal);
}

// ============================================================
// 12. SHIPMENT DETAIL QUERY (Index: shipment.ship_at, expected_at)
// ============================================================
namespace {

void shipment_detail_query_impl(Database *db, Vector<Record> &results,
	const string &indexedColumn, bool isRange,
	const Value &val1, const Value &val2) {
	results.clear();
	if (!db)
		return;

	const Table* sdTable = db->getTable("shipment_detail");
	const Table* sTable = db->getTable("shipment");
	const Table* pTable = db->getTable("product");
	if (!sdTable || !sTable || !pTable)
		return;

	string col = stripPrefix(indexedColumn, "shipment_detail.");
	col = stripPrefix(col, "shipment.");
	col = stripPrefix(col, "product.");

	auto processSd = [&](const Record &sd) {
		if (!sd.has("shipment_id") || !sd.has("product_id"))
			return;
		int shipId = safeGetInt(sd, "shipment_id");
		int pid = safeGetInt(sd, "product_id");
		const Record* s = sTable->getRecordById(shipId);
		const Record* p = pTable->getRecordById(pid);
		if (s && p) {
			Record out;
			if (sd.has("shipment_detail_id")) {
				out.set("shipment_detail.shipment_detail_id", sd.get("shipment_detail_id"));
				out.set("shipment_detail_id", sd.get("shipment_detail_id"));
			}
			if (s->has("shipment_code"))
				out.set("shipment.shipment_code", s->get("shipment_code"));
			if (sd.has("product_id")) {
				out.set("shipment_detail.product_id", sd.get("product_id"));
				out.set("product.product_id", sd.get("product_id"));
				out.set("product_id", sd.get("product_id"));
			}
			if (p->has("product_code")) {
				out.set("product.product_code", p->get("product_code"));
				out.set("product_code", p->get("product_code"));
			}
			if (p->has("product_name")) {
				out.set("product.product_name", p->get("product_name"));
				out.set("product_name", p->get("product_name"));
			}
			if (sd.has("received_quantity")) {
				out.set("shipment_detail.received_quantity", sd.get("received_quantity"));
				out.set("received_quantity", sd.get("received_quantity"));
			}
			if (sd.has("actual_quantity")) {
				out.set("shipment_detail.actual_quantity", sd.get("actual_quantity"));
				out.set("actual_quantity", sd.get("actual_quantity"));
			}
			results.push_back(std::move(out));
		}
	};

	if (!col.empty()) {
		if (col == "shipment_code") {
			for (const auto& ship : sTable->view("shipment_code", val1)) {
				if (ship.has("shipment_id")) {
					for (const auto& sd : sdTable->view("shipment_id", ship.get("shipment_id"))) {
						processSd(sd);
					}
				}
			}
		} else if (col == "product_code") {
			for (const auto& prod : pTable->view("product_code", val1)) {
				if (prod.has("product_id")) {
					for (const auto& sd : sdTable->view("product_id", prod.get("product_id"))) {
						processSd(sd);
					}
				}
			}
		} else if (col == "ship_at" || col == "expected_at") {
			TableView ships = isRange ? sTable->view(col, val1, val2) : sTable->view(col, val1);
			for (const auto& ship : ships) {
				if (ship.has("shipment_id")) {
					for (const auto& sd : sdTable->view("shipment_id", ship.get("shipment_id"))) {
						processSd(sd);
					}
				}
			}
		} else {
			TableView sdSource = isRange ? sdTable->view(col, val1, val2) : sdTable->view(col, val1);
			for (const auto& sd : sdSource) {
				processSd(sd);
			}
		}
	} else {
		for (const auto &r : sdTable->view()) {
			processSd(r);
		}
	}
}

} // anonymous namespace

void shipment_detail_query(Database *db, Vector<Record> &results) {
	shipment_detail_query_impl(db, results, "", false, Value(), Value());
}

void shipment_detail_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	shipment_detail_query_impl(db, results, indexedColumn, false, val, Value());
}

void shipment_detail_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &minVal,
	const Value &maxVal) {
	shipment_detail_query_impl(db, results, indexedColumn, true, minVal, maxVal);
}

// ============================================================
// 13. CÁC BẢNG PHÂN LOẠI SẢN PHẨM (CATEGORY HARDWARE QUERIES)
// ============================================================
void category_hardware_query(Database *db, const string &categoryName,
	Vector<Record> &results) {
	category_hardware_query(db, categoryName, results, "", Value());
}

void category_hardware_query(Database *db, const string &categoryName,
	Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db)
		return;

	string cat = toLowerStr(categoryName);
	const Table* catTable = db->getTable(cat);
	const Table* prodTable = db->getTable("product");
	if (!catTable || !prodTable)
		return;

	string col = stripPrefix(indexedColumn, cat + ".");
	col = stripPrefix(col, "product.");
	bool filterOnSold = (col == "is_sold");

	Value soldVal = val;
	if (filterOnSold && holds_alternative<string>(val)) {
		const string& rawStr = get<string>(val);
		string s = toLowerStr(rawStr);
		if (s == "true" || s == "1" || s == "đang bán" || s == "đang kinh doanh" || rawStr == "Đang kinh doanh")
			soldVal = true;
		else if (s == "false" || s == "0" || s == "ngừng bán" || s == "ngừng kinh doanh" || rawStr == "Ngừng kinh doanh")
			soldVal = false;
	}

	const auto &catCols = catTable->getColumns();
	auto processCatRow = [&](const Record &crow) {
		if (!crow.has("product_id"))
			return;
		int pid = safeGetInt(crow, "product_id");
		const Record* prow = prodTable->getRecordById(pid);
		if (!prow)
			return;
		if (filterOnSold) {
			if (!prow->has("is_sold") || !(prow->get("is_sold") == soldVal))
				return;
		}

		Record out;
		if (crow.has(cat + "_id")) {
			out.set(cat + "." + cat + "_id", crow.get(cat + "_id"));
			out.set(cat + "_id", crow.get(cat + "_id"));
		}
		if (prow->has("product_code"))
			out.set("product.product_code", prow->get("product_code"));
		if (prow->has("product_name"))
			out.set("product.product_name", prow->get("product_name"));

		for (const auto& entry : catCols) {
			const string &colName = entry.first;
			if (colName == cat + "_id" || colName == "id" || colName == "product_id")
				continue;
			if (cat == "case" && colName == "product_name")
				continue;
			if (crow.has(colName)) {
				out.set(cat + "." + colName, crow.get(colName));
			}
		}

		if (prow->has("is_sold"))
			out.set("product.is_sold", prow->get("is_sold"));

		results.push_back(std::move(out));
	};

	if (!col.empty() && !filterOnSold) {
		TableView catSource = catTable->view(col, val);
		for (const auto& r : catSource) {
			processCatRow(r);
		}
	} else {
		for (const auto &r : catTable->view()) {
			processCatRow(r);
		}
	}
}

void cpu_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	category_hardware_query(db, "cpu", results, indexedColumn, val);
}
void gpu_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	category_hardware_query(db, "gpu", results, indexedColumn, val);
}
void mainboard_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	category_hardware_query(db, "mainboard", results, indexedColumn, val);
}
void ram_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	category_hardware_query(db, "ram", results, indexedColumn, val);
}
void ssd_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	category_hardware_query(db, "ssd", results, indexedColumn, val);
}
void psu_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	category_hardware_query(db, "psu", results, indexedColumn, val);
}
void cooling_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	category_hardware_query(db, "cooling", results, indexedColumn, val);
}
void case_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	category_hardware_query(db, "case", results, indexedColumn, val);
}

// ============================================================
// 14. TRUY VẤN PHỤ CHO HIỂN THỊ SPECS, CATEGORY, BRAND
// ============================================================
void auxiliary_spec_query(Database *db, const string &tableName,
	Vector<Record> &results, const string &filterColumn,
	const Value &val) {
	results.clear();
	if (!db)
		return;

	string tblName = toLowerStr(tableName);
	const Table* table = db->getTable(tblName);
	if (!table)
		return;

	string col = filterColumn;
	if (col.rfind(tblName + ".", 0) == 0)
		col = col.substr(tblName.length() + 1);

	bool hasFilter = (!col.empty() && !holds_alternative<monostate>(val));
	const auto &cols = table->getColumns();
	for (const auto &r : table->view()) {
		if (hasFilter) {
			if (!r.has(col) || !(r.get(col) == val))
				continue;
		}
		Record out;
		for (const auto& entry : cols) {
			const string &colName = entry.first;
			if (r.has(colName)) {
				out.set(tblName + "." + colName, r.get(colName));
				out.set(colName, r.get(colName));
			}
		}
		results.push_back(std::move(out));
	}
}

// ============================================================
// 15. TRUY VẤN KHÁCH HÀNG (CUSTOMER QUERIES - Rule 9.4)
// ============================================================
void individual_customer_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db)
		return;

	const Table* cTable = db->getTable("customer");
	const Table* iTable = db->getTable("individual_info");
	if (!cTable || !iTable)
		return;

	string col = stripPrefix(indexedColumn, "customer.");
	col = stripPrefix(col, "individual_info.");

	bool hasFilter = !col.empty() && !holds_alternative<monostate>(val);

	auto processPair = [&](const Record& c, const Record& info) {
		if (c.has("type")) {
			string t = toLowerStr(valueToString(c.get("type")));
			if (t != "individual")
				return;
		}

		if (hasFilter && col == "name") {
			if (!c.has("name") || !(c.get("name") == val || valueToString(c.get("name")) == valueToString(val)))
				return;
		}

		Record out;
		out.set("customer.customer_id", c.get("customer_id"));
		out.set("customer_id", c.get("customer_id"));

		if (c.has("customer_code")) {
			out.set("customer.customer_code", c.get("customer_code"));
			out.set("customer_code", c.get("customer_code"));
		}
		if (c.has("name")) {
			out.set("customer.name", c.get("name"));
			out.set("name", c.get("name"));
		}
		if (info.has("phone_number")) {
			out.set("individual_info.phone_number", info.get("phone_number"));
			out.set("phone_number", info.get("phone_number"));
		}
		if (info.has("email")) {
			out.set("individual_info.email", info.get("email"));
			out.set("email", info.get("email"));
		}

		results.push_back(std::move(out));
	};

	if (hasFilter && col == "customer_code") {
		for (const auto& c : cTable->view("customer_code", val)) {
			int cid = safeGetInt(c, "customer_id");
			const Record* info = iTable->getRecordById(cid);
			if (info) processPair(c, *info);
		}
	} else if (hasFilter && col == "customer_id") {
		int cid = holds_alternative<int>(val) ? get<int>(val) : 0;
		const Record* c = cTable->getRecordById(cid);
		const Record* info = iTable->getRecordById(cid);
		if (c && info) processPair(*c, *info);
	} else if (hasFilter && (col == "phone_number" || col == "email")) {
		for (const auto& info : iTable->view(col, val)) {
			int cid = safeGetInt(info, "customer_id");
			const Record* c = cTable->getRecordById(cid);
			if (c) processPair(*c, info);
		}
	} else {
		for (const auto& info : iTable->view()) {
			int cid = safeGetInt(info, "customer_id");
			const Record* c = cTable->getRecordById(cid);
			if (c) processPair(*c, info);
		}
	}
}

void business_customer_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db)
		return;

	const Table* cTable = db->getTable("customer");
	const Table* bTable = db->getTable("business_info");
	if (!cTable || !bTable)
		return;

	string col = stripPrefix(indexedColumn, "customer.");
	col = stripPrefix(col, "business_info.");

	bool hasFilter = !col.empty() && !holds_alternative<monostate>(val);

	auto processPair = [&](const Record& c, const Record& bInfo) {
		if (c.has("type")) {
			string t = toLowerStr(valueToString(c.get("type")));
			if (t != "business")
				return;
		}

		if (hasFilter && col == "name") {
			if (!c.has("name") || !(c.get("name") == val || valueToString(c.get("name")) == valueToString(val)))
				return;
		}

		Record out;
		out.set("customer.customer_id", c.get("customer_id"));
		out.set("customer_id", c.get("customer_id"));

		if (c.has("customer_code")) {
			out.set("customer.customer_code", c.get("customer_code"));
			out.set("customer_code", c.get("customer_code"));
		}
		if (c.has("name")) {
			out.set("customer.name", c.get("name"));
			out.set("name", c.get("name"));
		}
		if (bInfo.has("tax_code")) {
			out.set("business_info.tax_code", bInfo.get("tax_code"));
			out.set("tax_code", bInfo.get("tax_code"));
		}
		if (bInfo.has("address")) {
			out.set("business_info.address", bInfo.get("address"));
			out.set("address", bInfo.get("address"));
		}
		if (bInfo.has("phone_number")) {
			out.set("business_info.phone_number", bInfo.get("phone_number"));
			out.set("phone_number", bInfo.get("phone_number"));
		}
		if (bInfo.has("email")) {
			out.set("business_info.email", bInfo.get("email"));
			out.set("email", bInfo.get("email"));
		}

		results.push_back(std::move(out));
	};

	if (hasFilter && col == "customer_code") {
		for (const auto& c : cTable->view("customer_code", val)) {
			int cid = safeGetInt(c, "customer_id");
			const Record* bInfo = bTable->getRecordById(cid);
			if (bInfo) processPair(c, *bInfo);
		}
	} else if (hasFilter && col == "customer_id") {
		int cid = holds_alternative<int>(val) ? get<int>(val) : 0;
		const Record* c = cTable->getRecordById(cid);
		const Record* bInfo = bTable->getRecordById(cid);
		if (c && bInfo) processPair(*c, *bInfo);
	} else if (hasFilter && (col == "tax_code" || col == "phone_number" || col == "email")) {
		for (const auto& bInfo : bTable->view(col, val)) {
			int cid = safeGetInt(bInfo, "customer_id");
			const Record* c = cTable->getRecordById(cid);
			if (c) processPair(*c, bInfo);
		}
	} else {
		for (const auto& bInfo : bTable->view()) {
			int cid = safeGetInt(bInfo, "customer_id");
			const Record* c = cTable->getRecordById(cid);
			if (c) processPair(*c, bInfo);
		}
	}
}

// ============================================================
// 16. BÁO CÁO XUẤT - NHẬP - TỒN ĐỊNH KỲ (PERIODIC INVENTORY REPORT)
// ============================================================
void periodic_inventory_report(Database *db, int month, int year,
	Vector<Record> &results, Record &grandTotal) {
	results.clear();
	grandTotal = Record();
	if (!db || month < 1 || month > 12 || year < 1900)
		return;

	const Table* pTable = db->getTable("product");
	const Table* delTable = db->getTable("delivery");
	const Table* delDetailTable = db->getTable("delivery_detail");
	const Table* shipTable = db->getTable("shipment");
	const Table* shipDetailTable = db->getTable("shipment_detail");
	const Table* unitTable = db->getTable("unit_inventory");
	const Table* histTable = db->getTable("status_history");
	const Table* adjTable = db->getTable("adjustment_movement");

	if (!pTable || !delTable || !delDetailTable || !shipTable || !shipDetailTable)
		return;

	char startBuf[32];
	snprintf(startBuf, sizeof(startBuf), "%04d-%02d-01", year, month);
	string startDate(startBuf);

	int daysInMonth = 31;
	if (month == 4 || month == 6 || month == 9 || month == 11) {
		daysInMonth = 30;
	} else if (month == 2) {
		bool isLeap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
		daysInMonth = isLeap ? 29 : 28;
	}
	char endBuf[32];
	snprintf(endBuf, sizeof(endBuf), "%04d-%02d-%02d", year, month, daysInMonth);
	string endDate(endBuf);

	// 1. Thu thập biến động nhập kho trước tháng và trong tháng
	HashMap<Value, int> inBeforeMap;
	HashMap<Value, int> inMonthMap;

	for (const auto &d : delTable->view()) {
		if (!d.has("delivery_id") || !d.has("delivery_at") || isNull(d.get("delivery_at")))
			continue;
		string dAt = holds_alternative<string>(d.get("delivery_at")) ? get<string>(d.get("delivery_at")) : "";
		if (dAt.empty())
			continue;
		int dId = safeGetInt(d, "delivery_id");
		bool isBefore = (dAt < startDate);
		bool isMonth = (dAt >= startDate && dAt <= endDate);
		if (!isBefore && !isMonth) continue;

		for (const auto &dd : delDetailTable->view("delivery_id", Value(dId))) {
			if (!dd.has("product_id") || !dd.has("actual_quantity"))
				continue;
			int qty = safeGetInt(dd, "actual_quantity");
			if (qty <= 0) continue;
			Value pid = dd.get("product_id");
			if (isBefore) inBeforeMap[pid] += qty;
			else if (isMonth) inMonthMap[pid] += qty;
		}
	}

	// 2. Thu thập biến động xuất kho trước tháng và trong tháng
	HashMap<Value, int> outBeforeMap;
	HashMap<Value, int> outMonthMap;

	for (const auto &s : shipTable->view()) {
		if (!s.has("shipment_id") || !s.has("ship_at") || isNull(s.get("ship_at")))
			continue;
		string sAt = holds_alternative<string>(s.get("ship_at")) ? get<string>(s.get("ship_at")) : "";
		if (sAt.empty())
			continue;
		int sId = safeGetInt(s, "shipment_id");
		bool isBefore = (sAt < startDate);
		bool isMonth = (sAt >= startDate && sAt <= endDate);
		if (!isBefore && !isMonth) continue;

		for (const auto &sd : shipDetailTable->view("shipment_id", Value(sId))) {
			if (!sd.has("product_id") || !sd.has("actual_quantity"))
				continue;
			int qty = safeGetInt(sd, "actual_quantity");
			if (qty <= 0) continue;
			Value pid = sd.get("product_id");
			if (isBefore) outBeforeMap[pid] += qty;
			else if (isMonth) outMonthMap[pid] += qty;
		}
	}

	// 3. Ánh xạ unit_id -> product_id
	HashMap<int, int> unitToProduct;
	if (unitTable) {
		for (const auto &u : unitTable->view()) {
			if (u.has("unit_id") && u.has("product_id")) {
				int uid = safeGetInt(u, "unit_id");
				int pid = safeGetInt(u, "product_id");
				unitToProduct[uid] = pid;
			}
		}
	}

	// 4. Xác định trạng thái chính xác của từng linh kiện tại thời điểm cuối kỳ (endDate)
	HashMap<int, int> monthEndAvail;
	HashMap<int, int> monthEndWarr;
	HashMap<int, int> monthEndScrap;

	if (histTable && unitTable) {
		HashMap<int, string> delDates;
		for (const auto &d : delTable->view()) {
			if (d.has("delivery_id") && d.has("delivery_at") && !isNull(d.get("delivery_at"))) {
				delDates[safeGetInt(d, "delivery_id")] = holds_alternative<string>(d.get("delivery_at")) ? get<string>(d.get("delivery_at")) : "";
			}
		}
		HashMap<int, string> shipDates;
		for (const auto &s : shipTable->view()) {
			if (s.has("shipment_id") && s.has("ship_at") && !isNull(s.get("ship_at"))) {
				shipDates[safeGetInt(s, "shipment_id")] = holds_alternative<string>(s.get("ship_at")) ? get<string>(s.get("ship_at")) : "";
			}
		}
		HashMap<int, string> adjDates;
		if (adjTable) {
			for (const auto &a : adjTable->view()) {
				if (a.has("adjust_id") && a.has("adjusted_at") && !isNull(a.get("adjusted_at"))) {
					adjDates[safeGetInt(a, "adjust_id")] = holds_alternative<string>(a.get("adjusted_at")) ? get<string>(a.get("adjusted_at")) : "";
				}
			}
		}

		struct UnitStateAtEnd {
			int maxHistoryId = -1;
			string status = "";
		};
		HashMap<int, UnitStateAtEnd> latestUnitState;

		for (const auto &h : histTable->view()) {
			if (!h.has("unit_id") || !h.has("history_id") || !h.has("type") || !h.has("transaction") || !h.has("curr_status"))
				continue;
			string type = holds_alternative<string>(h.get("type")) ? get<string>(h.get("type")) : "";
			int txnId = safeGetInt(h, "transaction");
			string txnDate = "";
			if (type == "INBOUND") {
				if (delDates.contains(txnId)) txnDate = delDates[txnId];
			} else if (type == "OUTBOUND") {
				if (shipDates.contains(txnId)) txnDate = shipDates[txnId];
			} else if (type == "ADJUSTMENT") {
				if (adjDates.contains(txnId)) txnDate = adjDates[txnId];
			}

			if (txnDate.empty() || txnDate > endDate)
				continue;

			int uid = safeGetInt(h, "unit_id");
			int hid = safeGetInt(h, "history_id");
			string currSt = holds_alternative<string>(h.get("curr_status")) ? get<string>(h.get("curr_status")) : "";

			auto &st = latestUnitState[uid];
			if (hid > st.maxHistoryId) {
				st.maxHistoryId = hid;
				st.status = currSt;
			}
		}

		Vector<int> activeUnits = latestUnitState.getKeys();
		for (size_t i = 0; i < activeUnits.size(); ++i) {
			int uid = activeUnits[i];
			const auto &st = latestUnitState[uid];
			if (st.status == "OUT" || st.status.empty())
				continue;
			if (!unitToProduct.contains(uid))
				continue;
			int pid = unitToProduct[uid];
			if (st.status == "AVAILABLE") monthEndAvail[pid]++;
			else if (st.status == "WARRANTY") monthEndWarr[pid]++;
			else if (st.status == "SCRAPPED") monthEndScrap[pid]++;
		}
	}

	// 5. Tính toán cho từng sản phẩm (Rule 10.1 & 10.2)
	int sumOpening = 0;
	int sumInbound = 0;
	int sumOutbound = 0;
	int sumClosing = 0;
	int sumAvail = 0;
	int sumWarr = 0;
	int sumScrap = 0;

	auto processProduct = [&](const Record &p) {
		Value pId = p.get("product_id");
		int pidInt = safeGetInt(p, "product_id");

		int inBefore = inBeforeMap.find(pId) != inBeforeMap.end() ? inBeforeMap[pId] : 0;
		int outBefore = outBeforeMap.find(pId) != outBeforeMap.end() ? outBeforeMap[pId] : 0;
		int inMonth = inMonthMap.find(pId) != inMonthMap.end() ? inMonthMap[pId] : 0;
		int outMonth = outMonthMap.find(pId) != outMonthMap.end() ? outMonthMap[pId] : 0;

		// Tồn đầu kỳ = Nhập trước kỳ - Xuất trước kỳ
		int openingStock = inBefore - outBefore;
		if (openingStock < 0)
			openingStock = 0;

		// Tồn cuối kỳ = Tồn đầu kỳ + Nhập trong kỳ - Xuất trong kỳ
		int closingStock = openingStock + inMonth - outMonth;
		if (closingStock < 0)
			closingStock = 0;

		// Quy tắc loại trừ (Rule 10.1):
		// Ẩn các sản phẩm mà cả đầu kỳ, trong kỳ và cuối kỳ đều bằng 0
		if (openingStock == 0 && inMonth == 0 && outMonth == 0 && closingStock == 0) {
			return;
		}

		int avail = monthEndAvail.contains(pidInt) ? monthEndAvail[pidInt] : 0;
		int warr = monthEndWarr.contains(pidInt) ? monthEndWarr[pidInt] : 0;
		int scrap = monthEndScrap.contains(pidInt) ? monthEndScrap[pidInt] : 0;
		int unitTotal = avail + warr + scrap;

		if (closingStock == 0) {
			avail = 0;
			warr = 0;
			scrap = 0;
		} else if (unitTotal == 0) {
			avail = closingStock;
			warr = 0;
			scrap = 0;
		} else if (unitTotal != closingStock) {
			avail += (closingStock - unitTotal);
			if (avail < 0) {
				avail = closingStock;
				warr = 0;
				scrap = 0;
			}
		}

		Record out;
		out.set("product_id", pId);
		if (p.has("product_code"))
			out.set("product_code", p.get("product_code"));
		if (p.has("product_name"))
			out.set("product_name", p.get("product_name"));
		out.set("opening_stock", Value(openingStock));
		out.set("inbound_quantity", Value(inMonth));
		out.set("outbound_quantity", Value(outMonth));
		out.set("closing_stock", Value(closingStock));
		out.set("available_quan", Value(avail));
		out.set("warranty_quan", Value(warr));
		out.set("scrapped_quan", Value(scrap));

		sumOpening += openingStock;
		sumInbound += inMonth;
		sumOutbound += outMonth;
		sumClosing += closingStock;
		sumAvail += avail;
		sumWarr += warr;
		sumScrap += scrap;

		results.push_back(std::move(out));
	};

	for (const auto &p : pTable->view()) {
		processProduct(p);
	}

	// 7. Dòng tổng cộng (Grand Total)
	grandTotal.set("product_id", Value(0));
	grandTotal.set("product_code", Value(string("TỔNG CỘNG")));
	grandTotal.set("product_name", Value(string("")));
	grandTotal.set("opening_stock", Value(sumOpening));
	grandTotal.set("inbound_quantity", Value(sumInbound));
	grandTotal.set("outbound_quantity", Value(sumOutbound));
	grandTotal.set("closing_stock", Value(sumClosing));
	grandTotal.set("available_quan", Value(sumAvail));
	grandTotal.set("warranty_quan", Value(sumWarr));
	grandTotal.set("scrapped_quan", Value(sumScrap));
}

// ============================================================
// 16. TRUY VẤN VÀ TỔNG KẾT LINH KIỆN GIAO VẬN (DELIVERY / SHIPMENT UNITS & LOGISTICS QUERIES)
// ============================================================

void logistics_units_history_query(Database *db, const string& logisticsCode, Vector<Record> &results) {
	results.clear();
	if (!db || logisticsCode.empty())
		return;

	const Table* shTable = db->getTable("status_history");
	const Table* uTable = db->getTable("unit_inventory");
	const Table* pTable = db->getTable("product");
	const Table* dTable = db->getTable("delivery");
	const Table* sTable = db->getTable("shipment");
	if (!shTable || !uTable || !pTable)
		return;

	// Resolve logistics ID, parent order transaction ID, and type
	int targetLogisticsId = -1;
	int parentTxnId = -1;
	string expectedType = "";

	if (dTable) {
		for (const auto& d : dTable->view("delivery_code", Value(logisticsCode))) {
			if (d.has("delivery_id")) {
				targetLogisticsId = safeGetInt(d, "delivery_id", -1);
				parentTxnId = safeGetInt(d, "inbound_transaction_id", -1);
				expectedType = "INBOUND";
				break;
			}
		}
	}
	if (targetLogisticsId <= 0 && sTable) {
		for (const auto& s : sTable->view("shipment_code", Value(logisticsCode))) {
			if (s.has("shipment_id")) {
				targetLogisticsId = safeGetInt(s, "shipment_id", -1);
				parentTxnId = safeGetInt(s, "outbound_transaction_id", -1);
				expectedType = "OUTBOUND";
				break;
			}
		}
	}

	if (targetLogisticsId <= 0)
		return;

	// Build allowed product_id scope from parent inbound_detail / outbound_detail
	HashMap<int, bool> allowedProductIds;
	if (parentTxnId > 0) {
		if (expectedType == "INBOUND") {
			if (const Table* inDetTbl = db->getTable("inbound_detail")) {
				for (const auto& r : inDetTbl->view("inbound_transaction_id", Value(parentTxnId))) {
					int prodId = safeGetInt(r, "product_id", 0);
					if (prodId > 0) allowedProductIds[prodId] = true;
				}
			}
		} else if (expectedType == "OUTBOUND") {
			if (const Table* outDetTbl = db->getTable("outbound_detail")) {
				for (const auto& r : outDetTbl->view("outbound_transaction_id", Value(parentTxnId))) {
					int prodId = safeGetInt(r, "product_id", 0);
					if (prodId > 0) allowedProductIds[prodId] = true;
				}
			}
		}
	}

	struct UnitHistoryTrack {
		int unitId = 0;
		string serial;
		string initialOldStatus;
		string latestCurrStatus;
		string type;
		string date;
		int productId = 0;
		string productName;
		string productCode;
	};

	Vector<int> unitOrder;
	HashMap<int, UnitHistoryTrack> unitTracker;

	for (const auto &r : shTable->view("transaction", Value(targetLogisticsId))) {
		if (!r.has("unit_id")) continue;

		if (!expectedType.empty() && r.has("type")) {
			string t = safeGetString(r, "type");
			if (!t.empty() && t != expectedType) continue;
		}

		int uid = safeGetInt(r, "unit_id", 0);
		if (uid <= 0) continue;

		const Record *uRec = uTable->getRecordById(uid);
		int unitPid = uRec ? safeGetInt(*uRec, "product_id", 0) : 0;
		if (!allowedProductIds.empty() && !allowedProductIds.contains(unitPid)) {
			continue;
		}

		string oldSt = safeGetString(r, "old_status", "");
		string currSt = safeGetString(r, "curr_status", "");
		string tType = safeGetString(r, "type", expectedType);
		string tDate = safeGetString(r, "date", "");

		if (!unitTracker.contains(uid)) {
			UnitHistoryTrack tr;
			tr.unitId = uid;
			tr.initialOldStatus = oldSt;
			tr.latestCurrStatus = currSt;
			tr.type = tType;
			tr.date = tDate;

			if (uRec) {
				tr.serial = safeGetString(*uRec, "serial");
				tr.productId = unitPid;
				const Record *pRec = pTable->getRecordById(tr.productId);
				if (pRec) {
					tr.productName = safeGetString(*pRec, "product_name");
					tr.productCode = safeGetString(*pRec, "product_code");
				}
			}

			unitOrder.push_back(uid);
			unitTracker[uid] = std::move(tr);
		} else {
			// Update latest status resulting from subsequent in-batch transition
			unitTracker[uid].latestCurrStatus = currSt;
			if (!tDate.empty()) unitTracker[uid].date = tDate;
		}
	}

	for (size_t i = 0; i < unitOrder.size(); ++i) {
		int uid = unitOrder[i];
		const auto &tr = unitTracker[uid];

		Record rec;
		rec.set("unit_id", Value(tr.unitId));
		rec.set("serial", Value(tr.serial));
		rec.set("product_id", Value(tr.productId));
		rec.set("product_name", Value(tr.productName));
		rec.set("product_code", Value(tr.productCode));
		rec.set("old_status", tr.initialOldStatus.empty() ? Value{} : Value(tr.initialOldStatus));
		rec.set("curr_status", Value(tr.latestCurrStatus));
		rec.set("type", Value(tr.type));
		rec.set("date", Value(tr.date));
		results.push_back(std::move(rec));
	}
}

void logistics_unit_status_summary(Database *db, const string& logisticsCode, Vector<Pair<string, int>> &summary) {
	summary.clear();
	if (!db || logisticsCode.empty()) return;

	Vector<Record> records;
	logistics_units_history_query(db, logisticsCode, records);

	int avail = 0, warr = 0, scrap = 0, out = 0, other = 0;
	for (size_t i = 0; i < records.size(); ++i) {
		string st = safeGetString(records[i], "curr_status");
		if (st == "AVAILABLE") avail++;
		else if (st == "WARRANTY") warr++;
		else if (st == "SCRAPPED") scrap++;
		else if (st == "OUT") out++;
		else other++;
	}

	summary.push_back(Pair<string, int>("AVAILABLE", avail));
	summary.push_back(Pair<string, int>("WARRANTY", warr));
	summary.push_back(Pair<string, int>("SCRAPPED", scrap));
	summary.push_back(Pair<string, int>("OUT", out));
	if (other > 0) {
		summary.push_back(Pair<string, int>("OTHER", other));
	}
}

string get_transaction_type_by_order_code(Database *db, const string& orderCode, bool isInbound) {
	if (!db || orderCode.empty()) return "";
	string tbl = isInbound ? "inbound_transaction" : "outbound_transaction";
	string codeCol = isInbound ? "inbound_code" : "outbound_code";
	const Table* t = db->getTable(tbl);
	if (!t) return "";

	for (const auto& r : t->view(codeCol, Value(orderCode))) {
		if (r.has("type")) {
			return safeGetString(r, "type");
		}
	}
	return "";
}

string get_logistics_status_by_code(Database *db, const string& logisticsCode, bool isInbound) {
	if (!db || logisticsCode.empty()) return "";
	string tbl = isInbound ? "delivery" : "shipment";
	string codeCol = isInbound ? "delivery_code" : "shipment_code";
	const Table* t = db->getTable(tbl);
	if (!t) return "";

	for (const auto& r : t->view(codeCol, Value(logisticsCode))) {
		if (r.has("status")) {
			return safeGetString(r, "status");
		}
	}
	return "";
}

bool is_logistics_completed(Database *db, const string& logisticsCode, bool isInbound) {
	string st = get_logistics_status_by_code(db, logisticsCode, isInbound);
	return (st == "COMPLETED" || st == "completed" || st == "Completed");
}

int get_product_id_by_serial(Database *db, const string& serial) {
	if (!db || serial.empty()) return -1;
	const Table* uTable = db->getTable("unit_inventory");
	if (!uTable) return -1;

	for (const auto& r : uTable->view("serial", Value(serial))) {
		if (r.has("product_id")) {
			return safeGetInt(r, "product_id", -1);
		}
	}
	return -1;
}

string get_unit_status_by_serial(Database *db, const string& serial) {
	if (!db || serial.empty()) return "";
	const Table* uTable = db->getTable("unit_inventory");
	if (!uTable) return "";

	for (const auto& r : uTable->view("serial", Value(serial))) {
		if (r.has("status")) {
			return safeGetString(r, "status");
		}
	}
	return "";
}

bool is_unit_in_inventory(Database *db, const string& serial) {
	return get_product_id_by_serial(db, serial) > 0;
}

void get_candidate_units_for_order(Database *db, const Vector<int>& productIds, Vector<Record>& results) {
	results.clear();
	if (!db || productIds.empty()) return;

	const Table* uTable = db->getTable("unit_inventory");
	const Table* pTable = db->getTable("product");
	if (!uTable || !pTable) return;

	for (size_t i = 0; i < productIds.size(); ++i) {
		int pid = productIds[i];
		const Record* pRec = pTable->getRecordById(pid);
		for (const auto &uRow : uTable->view("product_id", Value(pid))) {
			Record r;
			r.set("unit_id", uRow.get("unit_id"));
			r.set("serial", uRow.get("serial"));
			r.set("product_id", Value(pid));
			r.set("status", uRow.get("status"));
			if (pRec) {
				r.set("product_name", pRec->get("product_name"));
				r.set("product_code", pRec->get("product_code"));
			}
			results.push_back(std::move(r));
		}
	}
}

void all_customers_query(Database *db, Vector<Record> &results) {
	results.clear();
	if (!db) return;
	const Table* custTable = db->getTable("customer");
	if (!custTable) return;

	for (const auto &r : custTable->view()) {
		results.push_back(r);
	}
}

void get_all_statuses_for_table(Database *db, const string& tableName, Vector<string> &statuses) {
	statuses.clear();
	if (!db || tableName.empty()) return;
	const Table* t = db->getTable(tableName);
	if (!t) return;

	for (const auto &r : t->view()) {
		if (r.has("status") && holds_alternative<string>(r.get("status"))) {
			statuses.push_back(get<string>(r.get("status")));
		}
	}
}

void get_logistics_batch_allocation_info(Database* db, int txnId, bool isInbound, Vector<LogisticsBatchItemInfo>& items) {
	items.clear();
	if (!db || txnId <= 0) return;

	const Table* prodTable = db->getTable("product");
	if (!prodTable) return;

	auto fillProductInfo = [&](int pid, LogisticsBatchItemInfo& info) {
		const Record* p = prodTable->getRecordById(pid);
		if (p) {
			info.productCode = safeGetString(*p, "product_code");
			info.productName = safeGetString(*p, "product_name");
			info.currentStockAvail = safeGetInt(*p, "available_quantity", 0);
			info.currentStockWrt = safeGetInt(*p, "warranty_quantity", 0);
			info.currentStockScrap = safeGetInt(*p, "scrapped_quantity", 0);
		} else {
			info.productCode = to_string(pid);
			info.productName = "Product " + to_string(pid);
		}
	};

	if (isInbound) {
		const Table* inDetTable = db->getTable("inbound_detail");
		const Table* delTable = db->getTable("delivery");
		const Table* delDetTable = db->getTable("delivery_detail");
		if (!inDetTable || !delTable || !delDetTable) return;

		HashMap<int, int> allocatedMap;
		for (const auto& del : delTable->view("inbound_transaction_id", Value(txnId))) {
			int delId = safeGetInt(del, "delivery_id", 0);
			for (const auto& dd : delDetTable->view("delivery_id", Value(delId))) {
				int pid = safeGetInt(dd, "product_id", 0);
				int rq = safeGetInt(dd, "received_quantity", 0);
				allocatedMap[pid] = (allocatedMap.contains(pid) ? allocatedMap[pid] : 0) + rq;
			}
		}

		for (const auto& idet : inDetTable->view("inbound_transaction_id", Value(txnId))) {
			int pid = safeGetInt(idet, "product_id", 0);
			int ordQty = safeGetInt(idet, "ordered_quantity", 0);
			int allocated = allocatedMap.contains(pid) ? allocatedMap[pid] : 0;
			int remaining = std::max(0, ordQty - allocated);

			LogisticsBatchItemInfo info;
			info.productId = pid;
			info.orderedQty = ordQty;
			info.alreadyAllocatedQty = allocated;
			info.remainingToAllocate = remaining;
			fillProductInfo(pid, info);

			items.push_back(std::move(info));
		}
	} else {
		const Table* outDetTable = db->getTable("outbound_detail");
		const Table* shipTable = db->getTable("shipment");
		const Table* shipDetTable = db->getTable("shipment_detail");
		if (!outDetTable || !shipTable || !shipDetTable) return;

		HashMap<int, int> allocatedMap;
		for (const auto& ship : shipTable->view("outbound_transaction_id", Value(txnId))) {
			int shipId = safeGetInt(ship, "shipment_id", 0);
			for (const auto& sd : shipDetTable->view("shipment_id", Value(shipId))) {
				int pid = safeGetInt(sd, "product_id", 0);
				int rq = safeGetInt(sd, "received_quantity", 0);
				allocatedMap[pid] = (allocatedMap.contains(pid) ? allocatedMap[pid] : 0) + rq;
			}
		}

		for (const auto& odet : outDetTable->view("outbound_transaction_id", Value(txnId))) {
			int pid = safeGetInt(odet, "product_id", 0);
			int ordQty = safeGetInt(odet, "ordered_quantity", 0);
			int allocated = allocatedMap.contains(pid) ? allocatedMap[pid] : 0;
			int remaining = std::max(0, ordQty - allocated);

			LogisticsBatchItemInfo info;
			info.productId = pid;
			info.orderedQty = ordQty;
			info.alreadyAllocatedQty = allocated;
			info.remainingToAllocate = remaining;
			fillProductInfo(pid, info);

			items.push_back(std::move(info));
		}
	}
}

void logistics_product_status_summary(
	Database* db,
	const string& logisticsCode,
	bool isInbound,
	Vector<ProductLogisticsStatusSummary>& summary
) {
	summary.clear();
	if (!db || logisticsCode.empty()) return;

	Vector<Record> batchDetails;
	if (isInbound) {
		delivery_detail_query(db, batchDetails, "delivery_code", Value(logisticsCode));
	} else {
		shipment_detail_query(db, batchDetails, "shipment_code", Value(logisticsCode));
	}

	HashMap<int, size_t> pidToIndex;
	for (size_t i = 0; i < batchDetails.size(); ++i) {
		const auto& r = batchDetails[i];
		int pid = safeGetInt(r, "product_id", 0);
		if (pid <= 0) continue;

		ProductLogisticsStatusSummary item;
		item.productId = pid;
		item.productCode = safeGetString(r, "product.product_code");
		if (item.productCode.empty()) item.productCode = safeGetString(r, "product_code");
		item.productName = safeGetString(r, "product.product_name");
		if (item.productName.empty()) item.productName = safeGetString(r, "product_name");

		if (isInbound) {
			item.batchQty = safeGetInt(r, "delivery_detail.received_quantity", safeGetInt(r, "received_quantity", 0));
			item.actualQty = safeGetInt(r, "delivery_detail.actual_quantity", safeGetInt(r, "actual_quantity", 0));
		} else {
			item.batchQty = safeGetInt(r, "shipment_detail.received_quantity", safeGetInt(r, "received_quantity", 0));
			item.actualQty = safeGetInt(r, "shipment_detail.actual_quantity", safeGetInt(r, "actual_quantity", 0));
		}

		pidToIndex[pid] = summary.size();
		summary.push_back(std::move(item));
	}

	Vector<Record> unitHistories;
	logistics_units_history_query(db, logisticsCode, unitHistories);

	for (size_t i = 0; i < unitHistories.size(); ++i) {
		const auto& uRec = unitHistories[i];
		int pid = safeGetInt(uRec, "product_id", 0);
		string st = safeGetString(uRec, "curr_status");
		string oldSt = safeGetString(uRec, "old_status");

		if (pidToIndex.contains(pid)) {
			size_t idx = pidToIndex[pid];
			if (st == "AVAILABLE") summary[idx].availableQty++;
			else if (st == "WARRANTY") summary[idx].warrantyQty++;
			else if (st == "SCRAPPED") summary[idx].scrappedQty++;
			else if (st == "OUT") {
				summary[idx].outQty++;
				if (oldSt == "AVAILABLE") summary[idx].availableQty++;
				else if (oldSt == "WARRANTY") summary[idx].warrantyQty++;
				else if (oldSt == "SCRAPPED") summary[idx].scrappedQty++;
				else summary[idx].availableQty++; // Default outbound unit was available stock
			}
		}
	}
}


// ========================================================
// 17. TRUY VẤN KIỂM KHO VÀ ĐIỀU CHUYỂN
// ========================================================

void inventory_check_query(Database *db, Vector<Record> &results) {
	inventory_check_query(db, results, "", Value());
}

void inventory_check_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db) return;
	const Table* chkTable = db->getTable("inventory_check");
	if (!chkTable) return;

	string col = stripPrefix(indexedColumn, "inventory_check.");

	auto processChk = [&](const Record& r) {
		Record out = r;
		if (out.has("check_at") && !out.has("check_date")) {
			out.set("check_date", out.get("check_at"));
		} else if (out.has("check_date") && !out.has("check_at")) {
			out.set("check_at", out.get("check_date"));
		}
		results.push_back(std::move(out));
	};

	if (!col.empty()) {
		for (const auto& r : chkTable->view(col, val)) {
			processChk(r);
		}
	} else {
		for (const auto& r : chkTable->view()) {
			processChk(r);
		}
	}
}

void inventory_check_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &minVal, const Value &maxVal) {
	results.clear();
	if (!db) return;
	const Table* chkTable = db->getTable("inventory_check");
	if (!chkTable) return;

	string col = stripPrefix(indexedColumn, "inventory_check.");
	for (const auto& r : chkTable->view(col, minVal, maxVal)) {
		Record out = r;
		if (out.has("check_at") && !out.has("check_date")) {
			out.set("check_date", out.get("check_at"));
		} else if (out.has("check_date") && !out.has("check_at")) {
			out.set("check_at", out.get("check_date"));
		}
		results.push_back(std::move(out));
	}
}

void inventory_check_quantity_query(Database *db, int checkId, Vector<Record> &results) {
	results.clear();
	if (!db) return;
	const Table* cqTable = db->getTable("inventory_check_quantity");
	const Table* chkTable = db->getTable("inventory_check");
	const Table* pTable = db->getTable("product");
	if (!cqTable) return;

	auto processCq = [&](const Record& cq) {
		Record r = cq;
		int cId = safeGetInt(cq, "check_id");
		if (chkTable) {
			const Record* chk = chkTable->getRecordById(cId);
			if (chk) {
				if (chk->has("check_code")) r.set("check_code", chk->get("check_code"));
				if (chk->has("check_type")) r.set("check_type", chk->get("check_type"));
				if (chk->has("status")) r.set("check_status", chk->get("status"));
			}
		}

		int pid = safeGetInt(cq, "product_id");
		if (pTable) {
			const Record* p = pTable->getRecordById(pid);
			if (p) {
				if (p->has("product_code")) r.set("product_code", p->get("product_code"));
				if (p->has("product_name")) r.set("product_name", p->get("product_name"));
				if (p->has("category")) r.set("category", p->get("category"));
				if (p->has("brand")) r.set("brand", p->get("brand"));
			}
		}

		int sysAvail = safeGetInt(cq, "system_available_quan");
		int actAvail = safeGetInt(cq, "actual_available_quan");
		int sysWarr = safeGetInt(cq, "system_warranty_quan");
		int actWarr = safeGetInt(cq, "actual_warranty_quan");
		int sysScrap = safeGetInt(cq, "system_scrapped_quan");
		int actScrap = safeGetInt(cq, "actual_scrapped_quan");

		int totalSys = sysAvail + sysWarr + sysScrap;
		int totalAct = actAvail + actWarr + actScrap;
		int totalDiff = totalAct - totalSys;

		r.set("diff_available", actAvail - sysAvail);
		r.set("diff_warranty", actWarr - sysWarr);
		r.set("diff_scrapped", actScrap - sysScrap);

		r.set("total_system_quan", totalSys);
		r.set("total_actual_quan", totalAct);
		r.set("total_diff_quan", totalDiff);

		results.push_back(std::move(r));
	};

	if (checkId > 0) {
		for (const auto& cq : cqTable->view("check_id", Value(checkId))) {
			processCq(cq);
		}
	} else {
		for (const auto& cq : cqTable->view()) {
			processCq(cq);
		}
	}
}

void inventory_check_unit_query(Database *db, int checkId, Vector<Record> &results) {
	results.clear();
	if (!db) return;
	const Table* cuTable = db->getTable("inventory_check_unit");
	const Table* chkTable = db->getTable("inventory_check");
	const Table* cqTable = db->getTable("inventory_check_quantity");
	const Table* pTable = db->getTable("product");
	if (!cuTable) return;

	auto processCu = [&](const Record& cu) {
		Record r = cu;
		int cId = safeGetInt(cu, "check_id");
		if (chkTable) {
			const Record* chk = chkTable->getRecordById(cId);
			if (chk) {
				if (chk->has("check_code")) r.set("check_code", chk->get("check_code"));
				if (chk->has("check_type")) r.set("check_type", chk->get("check_type"));
			}
		}

		int cqId = safeGetInt(cu, "check_quantity_id");
		if (cqTable) {
			const Record* cq = cqTable->getRecordById(cqId);
			if (cq && cq->has("product_id")) {
				int pid = safeGetInt(*cq, "product_id");
				r.set("product_id", pid);
				if (pTable) {
					const Record* p = pTable->getRecordById(pid);
					if (p) {
						if (p->has("product_code")) r.set("product_code", p->get("product_code"));
						if (p->has("product_name")) r.set("product_name", p->get("product_name"));
					}
				}
			}
		}

		std::string sysSt = cu.has("system_status") && std::holds_alternative<std::string>(cu.get("system_status"))
			? std::get<std::string>(cu.get("system_status")) : "";
		std::string scanSt = cu.has("scanned_status") && std::holds_alternative<std::string>(cu.get("scanned_status"))
			? std::get<std::string>(cu.get("scanned_status")) : "";

		auto localizeUnitStatusVi = [](const std::string& st) -> std::string {
			if (st == "AVAILABLE") return "Khả dụng";
			if (st == "WARRANTY") return "Bảo hành";
			if (st == "SCRAPPED") return "Lỗi/hỏng";
			if (st == "OUT") return "Đã xuất";
			if (st == "MISSING") return "Thất thoát";
			if (st == "UNCHECKED") return "Chưa kiểm";
			return st;
		};

		if (sysSt.empty()) {
			r.set("match_result", std::string("Thừa mới (" + localizeUnitStatusVi(scanSt) + ")"));
		} else if (sysSt == "OUT") {
			r.set("match_result", std::string("Tái phát hiện (" + localizeUnitStatusVi(scanSt) + ")"));
		} else if (scanSt.empty() || scanSt == "UNCHECKED") {
			r.set("match_result", std::string("Chưa quét"));
		} else if (scanSt == "OUT") {
			r.set("match_result", std::string("Mất/Thiếu"));
		} else if (scanSt == sysSt) {
			r.set("match_result", std::string("Khớp (" + localizeUnitStatusVi(sysSt) + ")"));
		} else {
			r.set("match_result", std::string("Lệch (" + localizeUnitStatusVi(sysSt) + " -> " + localizeUnitStatusVi(scanSt) + ")"));
		}

		results.push_back(std::move(r));
	};

	if (checkId > 0) {
		for (const auto& cu : cuTable->view("check_id", Value(checkId))) {
			processCu(cu);
		}
	} else {
		for (const auto& cu : cuTable->view()) {
			processCu(cu);
		}
	}
}

void adjustment_movement_query(Database *db, Vector<Record> &results) {
	adjustment_movement_query(db, results, "", Value());
}

void adjustment_movement_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db) return;
	const Table* adjTable = db->getTable("adjustment_movement");
	if (!adjTable) return;

	string col = stripPrefix(indexedColumn, "adjustment_movement.");
	if (!col.empty()) {
		for (const auto& r : adjTable->view(col, val)) {
			results.push_back(r);
		}
	} else {
		for (const auto &r : adjTable->view()) {
			results.push_back(r);
		}
	}
}

void adjustment_movement_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &minVal, const Value &maxVal) {
	results.clear();
	if (!db) return;
	const Table* adjTable = db->getTable("adjustment_movement");
	if (!adjTable) return;

	string col = stripPrefix(indexedColumn, "adjustment_movement.");
	for (const auto& r : adjTable->view(col, minVal, maxVal)) {
		results.push_back(r);
	}
}

void adjust_movement_detail_query(Database *db, int adjustId, Vector<Record> &results) {
	results.clear();
	if (!db) return;
	const Table* amdTable = db->getTable("adjust_movement_detail");
	const Table* adjTable = db->getTable("adjustment_movement");
	const Table* pTable = db->getTable("product");
	if (!amdTable) return;

	auto processAmd = [&](const Record& amd) {
		Record r = amd;
		int aId = safeGetInt(amd, "adjust_id");
		if (adjTable) {
			const Record* adj = adjTable->getRecordById(aId);
			if (adj) {
				if (adj->has("adjust_code")) r.set("adjust_code", adj->get("adjust_code"));
				if (adj->has("source_code")) r.set("source_code", adj->get("source_code"));
				if (adj->has("status")) r.set("adjust_status", adj->get("status"));
			}
		}

		int pid = safeGetInt(amd, "product_id");
		if (pTable) {
			const Record* p = pTable->getRecordById(pid);
			if (p) {
				if (p->has("product_code")) r.set("product_code", p->get("product_code"));
				if (p->has("product_name")) r.set("product_name", p->get("product_name"));
			}
		}
		results.push_back(std::move(r));
	};

	if (adjustId > 0) {
		for (const auto& amd : amdTable->view("adjust_id", Value(adjustId))) {
			processAmd(amd);
		}
	} else {
		for (const auto& amd : amdTable->view()) {
			processAmd(amd);
		}
	}
}

void is_sold_changing_query(Database *db, Vector<Record> &results, int productId) {
	results.clear();
	if (!db) return;
	const Table* iscTable = db->getTable("is_sold_changing");
	const Table* pTable = db->getTable("product");
	if (!iscTable) return;

	auto processIsc = [&](const Record& isc) {
		Record r = isc;
		int pid = safeGetInt(r, "product_id");
		if (pTable) {
			const Record* p = pTable->getRecordById(pid);
			if (p) {
				if (p->has("product_code")) r.set("product_code", p->get("product_code"));
				if (p->has("product_name")) r.set("product_name", p->get("product_name"));
			}
		}
		results.push_back(std::move(r));
	};

	if (productId > 0) {
		for (const auto& isc : iscTable->view("product_id", Value(productId))) {
			processIsc(isc);
		}
	} else {
		for (const auto& isc : iscTable->view()) {
			processIsc(isc);
		}
	}
}

// ========================================================
// 18. CÁC HÀM TIỆN ÍCH TRUY VẤN CHO GIAO DIỆN & NGHIỆP VỤ (UI & BUSINESS HELPERS)
// ========================================================

bool resolve_order_info_by_code(
	Database* db,
	const string& orderCode,
	bool isInbound,
	int& txnId,
	string& status,
	string& orderDate,
	string& note
) {
	txnId = 0;
	status.clear();
	orderDate.clear();
	note.clear();
	if (!db || orderCode.empty()) return false;
	const Table* tbl = db->getTable(isInbound ? "inbound_transaction" : "outbound_transaction");
	if (!tbl) return false;
	string codeCol = isInbound ? "inbound_code" : "outbound_code";
	string pkCol = tbl->getPrimaryKeyColumn();
	for (const auto& r : tbl->view(codeCol, Value(orderCode))) {
		txnId = safeGetInt(r, pkCol);
		if (txnId <= 0 && !isInbound) {
			txnId = safeGetInt(r, "outbound_transaction_id");
			if (txnId <= 0) txnId = safeGetInt(r, "outbound_trainsaction_id");
		}
		status = safeGetStr(r, "status");
		orderDate = safeGetStr(r, "order_at");
		note = safeGetStr(r, "note");
		return true;
	}
	return false;
}

string get_order_status_by_code(Database* db, const string& orderCode, bool isInbound) {
	if (!db || orderCode.empty()) return "";
	const Table* tbl = db->getTable(isInbound ? "inbound_transaction" : "outbound_transaction");
	if (!tbl) return "";
	string codeCol = isInbound ? "inbound_code" : "outbound_code";
	for (const auto& r : tbl->view(codeCol, Value(orderCode))) {
		return safeGetStr(r, "status");
	}
	return "";
}

string get_order_source_code_by_code(Database* db, const string& orderCode, bool isInbound) {
	if (!db || orderCode.empty()) return "";
	const Table* tbl = db->getTable(isInbound ? "inbound_transaction" : "outbound_transaction");
	if (!tbl) return "";
	string codeCol = isInbound ? "inbound_code" : "outbound_code";
	for (const auto& r : tbl->view(codeCol, Value(orderCode))) {
		return safeGetStr(r, "source_code");
	}
	return "";
}

int resolve_logistics_id_by_code(Database* db, const string& logisticsCode, bool isInbound) {
	if (!db || logisticsCode.empty()) return 0;
	const Table* tbl = db->getTable(isInbound ? "delivery" : "shipment");
	if (!tbl) return 0;
	string codeCol = isInbound ? "delivery_code" : "shipment_code";
	string pkCol = tbl->getPrimaryKeyColumn();
	for (const auto& r : tbl->view(codeCol, Value(logisticsCode))) {
		return safeGetInt(r, pkCol);
	}
	return 0;
}



int search_single_product(Database* db, const string& keyword, bool& isSoldOut) {
	isSoldOut = false;
	if (!db || keyword.empty()) return -1;
	const Table* prodTable = db->getTable("product");
	if (!prodTable) return -1;

	// 1. O(1) Hash Index lookups: product_code, barcode, sku
	for (const auto& r : prodTable->view("product_code", Value(keyword))) {
		if (r.has("is_sold") && holds_alternative<bool>(r.get("is_sold")) && !get<bool>(r.get("is_sold"))) isSoldOut = true;
		return safeGetInt(r, "product_id");
	}
	for (const auto& r : prodTable->view("barcode", Value(keyword))) {
		if (r.has("is_sold") && holds_alternative<bool>(r.get("is_sold")) && !get<bool>(r.get("is_sold"))) isSoldOut = true;
		return safeGetInt(r, "product_id");
	}
	for (const auto& r : prodTable->view("sku", Value(keyword))) {
		if (r.has("is_sold") && holds_alternative<bool>(r.get("is_sold")) && !get<bool>(r.get("is_sold"))) isSoldOut = true;
		return safeGetInt(r, "product_id");
	}

	// 2. Case-insensitive (UTF-8, diacritic-sensitive) / Multi-token fallback in a single linear pass
	string lowerKey = toLowerStr(keyword);
	Vector<string> tokens;
	splitWhitespaceTokens(lowerKey, tokens);
	int substrPid = -1;
	bool substrSoldOut = false;

	for (const auto& r : prodTable->view()) {
		string pCode = safeGetStr(r, "product_code");
		string pName = safeGetStr(r, "product_name");
		string barcode = safeGetStr(r, "barcode");
		string sku = safeGetStr(r, "sku");
		bool sold = r.has("is_sold") && holds_alternative<bool>(r.get("is_sold")) ? get<bool>(r.get("is_sold")) : true;

		string lpCode = toLowerStr(pCode);
		string lpName = toLowerStr(pName);
		string lBarcode = toLowerStr(barcode);
		string lSku = toLowerStr(sku);

		// Exact match case-insensitive
		if (lpCode == lowerKey || lBarcode == lowerKey || lSku == lowerKey || lpName == lowerKey) {
			if (!sold) isSoldOut = true;
			return safeGetInt(r, "product_id");
		}

		// First multi-token AND match across product_name, product_code, sku, barcode
		if (substrPid == -1 && !tokens.empty()) {
			bool allMatch = true;
			for (size_t t = 0; t < tokens.size(); ++t) {
				const string& tok = tokens[t];
				if (lpName.find(tok) == string::npos &&
					lpCode.find(tok) == string::npos &&
					lSku.find(tok) == string::npos &&
					lBarcode.find(tok) == string::npos) {
					allMatch = false;
					break;
				}
			}
			if (allMatch) {
				substrPid = safeGetInt(r, "product_id");
				substrSoldOut = !sold;
			}
		}
	}

	if (substrPid != -1) {
		isSoldOut = substrSoldOut;
		return substrPid;
	}

	return -1;
}

bool get_unit_details_by_serial(
	Database* db,
	const string& serial,
	int& unitId,
	int& productId,
	string& status,
	bool& isSold
) {
	unitId = 0;
	productId = 0;
	status.clear();
	isSold = false;
	if (!db || serial.empty()) return false;
	const Table* uTable = db->getTable("unit_inventory");
	if (!uTable) return false;
	for (const auto& r : uTable->view("serial", Value(serial))) {
		unitId = safeGetInt(r, "unit_id");
		productId = safeGetInt(r, "product_id");
		status = safeGetStr(r, "status");
		if (r.has("is_sold") && holds_alternative<bool>(r.get("is_sold"))) {
			isSold = get<bool>(r.get("is_sold"));
		}
		return true;
	}
	return false;
}

bool get_product_display_info(
	Database* db,
	int productId,
	string& productCode,
	string& productName,
	bool& isSold
) {
	productCode.clear();
	productName.clear();
	isSold = true;
	if (!db || productId <= 0) return false;
	const Table* pTable = db->getTable("product");
	if (!pTable) return false;
	const Record* r = pTable->getRecordById(productId);
	if (!r) return false;
	productCode = safeGetStr(*r, "product_code");
	productName = safeGetStr(*r, "product_name");
	if (r->has("is_sold") && holds_alternative<bool>(r->get("is_sold"))) {
		isSold = get<bool>(r->get("is_sold"));
	}
	return true;
}

int resolve_product_id_by_code(Database* db, const string& productCode) {
	if (!db || productCode.empty()) return -1;
	const Table* pTable = db->getTable("product");
	if (!pTable) return -1;
	for (const auto& r : pTable->view("product_code", Value(productCode))) {
		return safeGetInt(r, "product_id");
	}
	return -1;
}

int resolve_customer_id_by_code(Database* db, const string& customerCode) {
	if (!db || customerCode.empty()) return -1;
	const Table* cTable = db->getTable("customer");
	if (!cTable) return -1;
	for (const auto& r : cTable->view("customer_code", Value(customerCode))) {
		return safeGetInt(r, "customer_id");
	}
	return -1;
}

bool is_brand_referenced_by_product(Database* db, const string& brandName) {
	if (!db || brandName.empty()) return false;
	const Table* pTable = db->getTable("product");
	if (!pTable) return false;
	for (const auto& r : pTable->view("brand", Value(brandName))) {
		(void)r;
		return true;
	}
	return false;
}

bool has_logistics_batch_progress(Database* db, int logId, bool isInbound) {
	if (!db || logId <= 0) return false;
	const Table* dTable = db->getTable(isInbound ? "delivery_detail" : "shipment_detail");
	if (!dTable) return false;
	string fkCol = isInbound ? "delivery_id" : "shipment_id";
	for (const auto& r : dTable->view(fkCol, Value(logId))) {
		int act = safeGetInt(r, "actual_quantity");
		if (act > 0) return true;
	}
	return false;
}

void get_order_progress_summary(
	Database* db,
	int txnId,
	bool isInbound,
	int& totalPlanQty,
	int& totalActQty,
	bool& hasProgress
) {
	totalPlanQty = 0;
	totalActQty = 0;
	hasProgress = false;
	if (!db || txnId <= 0) return;

	if (isInbound) {
		const Table* dTable = db->getTable("delivery");
		const Table* ddTable = db->getTable("delivery_detail");
		if (dTable) {
			for (const auto& d : dTable->view("inbound_transaction_id", Value(txnId))) {
				string dSt = safeGetStr(d, "status");
				if (dSt == "COMPLETED" || dSt == "RECEIVING") hasProgress = true;
				int dId = safeGetInt(d, "delivery_id");
				if (ddTable && dId > 0) {
					for (const auto& dd : ddTable->view("delivery_id", Value(dId))) {
						int act = safeGetInt(dd, "actual_quantity");
						totalActQty += act;
						if (act > 0) hasProgress = true;
					}
				}
			}
		}
		const Table* itmTbl = db->getTable("inbound_detail");
		if (itmTbl) {
			for (const auto& it : itmTbl->view("inbound_transaction_id", Value(txnId))) {
				totalPlanQty += safeGetInt(it, "ordered_quantity");
			}
		}
	} else {
		const Table* sTable = db->getTable("shipment");
		const Table* sdTable = db->getTable("shipment_detail");
		if (sTable) {
			for (const auto& s : sTable->view("outbound_transaction_id", Value(txnId))) {
				string sSt = safeGetStr(s, "status");
				if (sSt == "COMPLETED" || sSt == "PICKING") hasProgress = true;
				int sId = safeGetInt(s, "shipment_id");
				if (sdTable && sId > 0) {
					for (const auto& sd : sdTable->view("shipment_id", Value(sId))) {
						int act = safeGetInt(sd, "actual_quantity");
						totalActQty += act;
						if (act > 0) hasProgress = true;
					}
				}
			}
		}
		const Table* itmTbl = db->getTable("outbound_detail");
		if (itmTbl) {
			for (const auto& it : itmTbl->view("outbound_transaction_id", Value(txnId))) {
				totalPlanQty += safeGetInt(it, "ordered_quantity");
			}
		}
	}
}

int get_first_shipment_id_for_order(Database* db, const string& outboundCode) {
	if (!db || outboundCode.empty()) return 0;
	const Table* outTable = db->getTable("outbound_transaction");
	const Table* shipTable = db->getTable("shipment");
	if (!outTable || !shipTable) return 0;

	int outId = 0;
	for (const auto& o : outTable->view("outbound_code", Value(outboundCode))) {
		outId = safeGetInt(o, "outbound_transaction_id");
		if (outId <= 0) outId = safeGetInt(o, "outbound_trainsaction_id");
		break;
	}
	if (outId <= 0) return 0;

	for (const auto& s : shipTable->view("outbound_transaction_id", Value(outId))) {
		return safeGetInt(s, "shipment_id");
	}
	return 0;
}

void get_check_product_ids(Database* db, const string& checkCode, Vector<int>& productIds) {
	productIds.clear();
	if (!db || checkCode.empty()) return;
	const Table* chkTable = db->getTable("inventory_check");
	const Table* cqTable = db->getTable("inventory_check_quantity");
	if (!chkTable || !cqTable) return;

	int chkId = 0;
	for (const auto& c : chkTable->view("check_code", Value(checkCode))) {
		chkId = safeGetInt(c, "check_id");
		break;
	}
	if (chkId <= 0) return;

	for (const auto& cq : cqTable->view("check_id", Value(chkId))) {
		int pid = safeGetInt(cq, "product_id");
		if (pid > 0) productIds.push_back(pid);
	}
}

void get_candidate_units_for_adjustment(
	Database* db,
	int productId,
	const string& fromStatus,
	const string& toStatus,
	const string& sourceCheckCode,
	const Vector<string>& excludeList,
	Vector<Record>& results
) {
	results.clear();
	if (!db || productId <= 0) return;
	const Table* unitTable = db->getTable("unit_inventory");
	if (!unitTable) return;

	HashMap<string, bool> exMap;
	for (size_t i = 0; i < excludeList.size(); ++i) {
		exMap[excludeList[i]] = true;
	}

	bool hasChkFilter = (!sourceCheckCode.empty() && sourceCheckCode.rfind("CHK-", 0) == 0);
	HashMap<string, bool> chkDiscrepancySerials;

	if (hasChkFilter) {
		const Table* chkTbl = db->getTable("inventory_check");
		const Table* chkUnitTbl = db->getTable("inventory_check_unit");
		const Table* chkQuanTbl = db->getTable("inventory_check_quantity");
		if (chkTbl && chkUnitTbl) {
			int chkId = 0;
			for (const auto& c : chkTbl->view("check_code", Value(sourceCheckCode))) {
				chkId = safeGetInt(c, "check_id");
				break;
			}
			if (chkId > 0) {
				HashMap<int, int> qIdToPid;
				if (chkQuanTbl) {
					for (const auto& q : chkQuanTbl->view("check_id", Value(chkId))) {
						int qid = safeGetInt(q, "check_quantity_id");
						int pid = safeGetInt(q, "product_id");
						if (qid > 0 && pid > 0) qIdToPid[qid] = pid;
					}
				}
				for (const auto& cu : chkUnitTbl->view("check_id", Value(chkId))) {
					int qid = safeGetInt(cu, "check_quantity_id");
					int pid = safeGetInt(cu, "product_id");
					if (pid == 0 && qIdToPid.has(qid)) pid = qIdToPid[qid];

					string sysSt = safeGetStr(cu, "system_status");
					string scanSt = safeGetStr(cu, "scanned_status");
					string sn = safeGetStr(cu, "serial");

					if (pid == productId && sysSt == fromStatus && scanSt == toStatus && !sn.empty() && !exMap.has(sn)) {
						for (const auto& uRec : unitTable->view("serial", Value(sn))) {
							int uPid = safeGetInt(uRec, "product_id");
							string uSt = safeGetStr(uRec, "status");
							bool uSold = uRec.has("is_sold") && holds_alternative<bool>(uRec.get("is_sold")) ? get<bool>(uRec.get("is_sold")) : false;
							if (!uSold && uPid == productId && uSt == fromStatus) {
								chkDiscrepancySerials[sn] = true;
							}
							break;
						}
					}
				}
			}
		}
	}

	for (const auto& r : unitTable->view("product_id", Value(productId))) {
		int uid = safeGetInt(r, "unit_id");
		string sn = safeGetStr(r, "serial");
		string st = safeGetStr(r, "status");
		bool isSold = r.has("is_sold") && holds_alternative<bool>(r.get("is_sold")) ? get<bool>(r.get("is_sold")) : false;

		if (isSold || st == "OUT") continue;
		if (exMap.has(sn)) continue;
		if (st != fromStatus) continue;

		bool isDiscrepancyCandidate = hasChkFilter && chkDiscrepancySerials.has(sn);
		if (hasChkFilter && !chkDiscrepancySerials.empty() && !isDiscrepancyCandidate) {
			continue;
		}

		Record outRec;
		outRec.set("unit_id", uid);
		outRec.set("serial", sn);
		outRec.set("status", st);
		outRec.set("is_sold", isSold);
		outRec.set("is_discrepancy", isDiscrepancyCandidate);
		results.push_back(std::move(outRec));
	}
}

void adjustment_units_history_query(Database* db, int adjustId, Vector<Record>& results) {
	results.clear();
	if (!db || adjustId <= 0) return;
	const Table* histTbl = db->getTable("status_history");
	const Table* unitTbl = db->getTable("unit_inventory");
	const Table* prodTbl = db->getTable("product");
	if (!histTbl || !unitTbl || !prodTbl) return;

	for (const auto& r : histTbl->view("transaction", Value(adjustId))) {
		string typ = safeGetStr(r, "type");
		if (typ != "ADJUSTMENT") continue;

		int uid = safeGetInt(r, "unit_id");
		string oldSt = safeGetStr(r, "old_status");
		string currSt = safeGetStr(r, "curr_status");

		const Record* uRec = unitTbl->getRecordById(uid);
		if (!uRec) continue;
		int pid = safeGetInt(*uRec, "product_id");
		string sn = safeGetStr(*uRec, "serial");

		const Record* pRec = prodTbl->getRecordById(pid);
		string pCode = pRec ? safeGetStr(*pRec, "product_code") : "";
		string pName = pRec ? safeGetStr(*pRec, "product_name") : "";

		Record eu;
		eu.set("unit_id", uid);
		eu.set("product_id", pid);
		eu.set("product_code", pCode);
		eu.set("product_name", pName);
		eu.set("serial", sn);
		eu.set("from_status", oldSt);
		eu.set("to_status", currSt);
		results.push_back(std::move(eu));
	}
}

int get_first_logistics_id_for_check_source(Database* db, const string& checkCode, bool isInbound) {
	if (!db || checkCode.empty()) return 0;
	const Table* ordTbl = db->getTable(isInbound ? "inbound_transaction" : "outbound_transaction");
	const Table* logTbl = db->getTable(isInbound ? "delivery" : "shipment");
	if (!ordTbl || !logTbl) return 0;

	string fkCol = isInbound ? "inbound_transaction_id" : "outbound_transaction_id";
	string logPk = logTbl->getPrimaryKeyColumn();
	string ordPk = ordTbl->getPrimaryKeyColumn();

	for (const auto& ord : ordTbl->view("source_code", Value(checkCode))) {
		int ordId = safeGetInt(ord, ordPk);
		if (ordId <= 0 && !isInbound) ordId = safeGetInt(ord, "outbound_transaction_id");
		if (ordId > 0) {
			for (const auto& log : logTbl->view(fkCol, Value(ordId))) {
				return safeGetInt(log, logPk);
			}
		}
	}
	return 0;
}

void get_candidate_units_for_order_dispatch(
	Database* db,
	int productId,
	const string& sourceCheckCode,
	const Vector<string>& excludeList,
	Vector<Record>& results
) {
	results.clear();
	if (!db || productId <= 0) return;
	const Table* unitTable = db->getTable("unit_inventory");
	if (!unitTable) return;

	HashMap<string, bool> exMap;
	for (size_t i = 0; i < excludeList.size(); ++i) {
		exMap[excludeList[i]] = true;
	}

	bool hasChkFilter = (!sourceCheckCode.empty() && sourceCheckCode.rfind("CHK-", 0) == 0);
	HashMap<string, bool> chkMissingSerials;

	if (hasChkFilter) {
		const Table* chkTbl = db->getTable("inventory_check");
		const Table* chkUnitTbl = db->getTable("inventory_check_unit");
		const Table* chkQuanTbl = db->getTable("inventory_check_quantity");
		if (chkTbl && chkUnitTbl) {
			int chkId = 0;
			for (const auto& c : chkTbl->view("check_code", Value(sourceCheckCode))) {
				chkId = safeGetInt(c, "check_id");
				break;
			}
			if (chkId > 0) {
				HashMap<int, int> qIdToPid;
				if (chkQuanTbl) {
					for (const auto& q : chkQuanTbl->view("check_id", Value(chkId))) {
						int qid = safeGetInt(q, "check_quantity_id");
						int pid = safeGetInt(q, "product_id");
						if (qid > 0 && pid > 0) qIdToPid[qid] = pid;
					}
				}
				for (const auto& cu : chkUnitTbl->view("check_id", Value(chkId))) {
					int qid = safeGetInt(cu, "check_quantity_id");
					int pid = safeGetInt(cu, "product_id");
					if (pid == 0 && qIdToPid.has(qid)) pid = qIdToPid[qid];

					string sysSt = safeGetStr(cu, "system_status");
					string scanSt = safeGetStr(cu, "scanned_status");
					string sn = safeGetStr(cu, "serial");

					bool isMissing = (!sysSt.empty() && sysSt != "NULL" && sysSt != "OUT") &&
					                 (scanSt.empty() || scanSt == "NULL" || scanSt == "OUT" || scanSt == "MISSING" || scanSt == "UNCHECKED");
					if (isMissing && pid == productId && !sn.empty() && !exMap.has(sn)) {
						for (const auto& uRec : unitTable->view("serial", Value(sn))) {
							int uPid = safeGetInt(uRec, "product_id");
							string uSt = safeGetStr(uRec, "status");
							bool uSold = uRec.has("is_sold") && holds_alternative<bool>(uRec.get("is_sold")) ? get<bool>(uRec.get("is_sold")) : false;
							if (!uSold && uPid == productId && uSt != "OUT") {
								chkMissingSerials[sn] = true;
							}
							break;
						}
					}
				}
			}
		}
	}

	for (const auto& r : unitTable->view("product_id", Value(productId))) {
		int uid = safeGetInt(r, "unit_id");
		string sn = safeGetStr(r, "serial");
		string st = safeGetStr(r, "status");
		bool isSold = r.has("is_sold") && holds_alternative<bool>(r.get("is_sold")) ? get<bool>(r.get("is_sold")) : false;

		if (isSold || st == "OUT") continue;
		if (exMap.has(sn)) continue;

		bool isMissingCandidate = hasChkFilter && chkMissingSerials.has(sn);
		if (hasChkFilter && !chkMissingSerials.empty() && !isMissingCandidate) {
			continue;
		}

		Record outRec;
		outRec.set("unit_id", uid);
		outRec.set("serial", sn);
		outRec.set("status", st);
		outRec.set("is_sold", isSold);
		outRec.set("is_missing_from_check", isMissingCandidate);
		results.push_back(std::move(outRec));
	}
}

bool get_check_consequential_codes(
	Database* db,
	const string& checkCode,
	string& inboundCode,
	string& outboundCode,
	string& adjustCode
) {
	inboundCode.clear();
	outboundCode.clear();
	adjustCode.clear();
	if (!db || checkCode.empty()) return false;

	const Table* inTbl = db->getTable("inbound_transaction");
	if (inTbl) {
		for (const auto& r : inTbl->view("source_code", Value(checkCode))) {
			inboundCode = safeGetStr(r, "inbound_code");
			break;
		}
	}

	const Table* outTbl = db->getTable("outbound_transaction");
	if (outTbl) {
		for (const auto& r : outTbl->view("source_code", Value(checkCode))) {
			outboundCode = safeGetStr(r, "outbound_code");
			break;
		}
	}

	const Table* movTbl = db->getTable("adjustment_movement");
	if (movTbl) {
		for (const auto& r : movTbl->view("source_code", Value(checkCode))) {
			adjustCode = safeGetStr(r, "adjust_code");
			break;
		}
	}

	return (!inboundCode.empty() || !outboundCode.empty() || !adjustCode.empty());
}

string find_active_inventory_check_for_products(
	Database* db,
	const Vector<int>& productIds,
	int& outConflictProductId
) {
	outConflictProductId = 0;
	if (!db || productIds.empty()) return "";

	const Table* chkTbl = db->getTable("inventory_check");
	const Table* cqTbl = db->getTable("inventory_check_quantity");
	if (!chkTbl || !cqTbl) return "";

	HashMap<int, string> activeChecks;
	for (const auto& r : chkTbl->view("status", Value(string("PENDING")))) {
		int chkId = safeGetInt(r, "check_id", 0);
		if (chkId > 0) activeChecks[chkId] = safeGetStr(r, "check_code");
	}
	for (const auto& r : chkTbl->view("status", Value(string("PROCESSING")))) {
		int chkId = safeGetInt(r, "check_id", 0);
		if (chkId > 0) activeChecks[chkId] = safeGetStr(r, "check_code");
	}

	if (activeChecks.empty()) return "";

	HashMap<int, bool> seenPids;
	for (size_t i = 0; i < productIds.size(); ++i) {
		int pid = productIds[i];
		if (pid <= 0 || seenPids.contains(pid)) continue;
		seenPids[pid] = true;

		for (const auto& cq : cqTbl->view("product_id", Value(pid))) {
			int chkId = safeGetInt(cq, "check_id", 0);
			if (activeChecks.contains(chkId)) {
				outConflictProductId = pid;
				return activeChecks[chkId];
			}
		}
	}

	return "";
}

string find_active_inventory_check_for_product(Database* db, int productId) {
	if (productId <= 0) return "";
	Vector<int> pids;
	pids.push_back(productId);
	int conflictPid = 0;
	return find_active_inventory_check_for_products(db, pids, conflictPid);
}

bool get_unit_live_info_by_serial(
	Database* db,
	const string& serial,
	int& outProductId,
	string& outStatus
) {
	outProductId = -1;
	outStatus.clear();
	if (!db || serial.empty()) return false;

	const Table* unitTbl = db->getTable("unit_inventory");
	if (!unitTbl) return false;

	for (const auto& u : unitTbl->view("serial", Value(serial))) {
		outProductId = safeGetInt(u, "product_id", -1);
		outStatus = safeGetStr(u, "status");
		return true;
	}
	return false;
}

static string trimStr(const string& s) {
	size_t start = 0;
	while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
		++start;
	}
	size_t end = s.size();
	while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
		--end;
	}
	return s.substr(start, end - start);
}

static string toUpperStr(const string& s) {
	string out = s;
	for (size_t i = 0; i < out.size(); ++i) {
		if (out[i] >= 'a' && out[i] <= 'z') {
			out[i] = static_cast<char>(out[i] - 'a' + 'A');
		}
	}
	return out;
}

bool search_products_for_picker(
	Database* db,
	const string& keyword,
	const string& categoryFilter,
	const string& brandFilter,
	bool onlySold,
	const Vector<int>& allowedProductIds,
	Vector<Record>& results,
	bool& outExactHashMatch
) {
	results.clear();
	outExactHashMatch = false;
	if (!db) return false;

	const Table* prodTbl = db->getTable("product");
	if (!prodTbl) return false;

	const string key = trimStr(keyword);
	const string cat = trimStr(categoryFilter);
	const string br = trimStr(brandFilter);

	bool hasAllowed = !allowedProductIds.empty();
	HashMap<int, bool> allowedMap;
	if (hasAllowed) {
		for (size_t i = 0; i < allowedProductIds.size(); ++i) {
			allowedMap[allowedProductIds[i]] = true;
		}
	}

	auto passesFilters = [&](const Record& r) -> bool {
		int productId = safeGetInt(r, "product_id", 0);
		if (productId <= 0) return false;
		bool isSold = (r.has("is_sold") && holds_alternative<bool>(r.get("is_sold")))
			? get<bool>(r.get("is_sold")) : true;
		if (onlySold && !isSold) return false;
		if (!cat.empty() && toLowerStr(safeGetStr(r, "category")) != toLowerStr(cat)) return false;
		if (!br.empty() && toLowerStr(safeGetStr(r, "brand")) != toLowerStr(br)) return false;
		if (hasAllowed && !allowedMap.contains(productId)) return false;
		return true;
	};

	// Stage 1: O(1) Hash Index exact lookup on product_code, barcode, sku
	if (!key.empty()) {
		const string keyUpper = toUpperStr(key);
		auto tryExactCol = [&](const string& colName, const string& lookupVal) -> bool {
			for (const auto& r : prodTbl->view(colName, Value(lookupVal))) {
				if (passesFilters(r)) {
					results.push_back(r);
					outExactHashMatch = true;
					return true;
				}
			}
			return false;
		};

		if (tryExactCol("product_code", key)) return true;
		if (keyUpper != key && tryExactCol("product_code", keyUpper)) return true;
		if (tryExactCol("barcode", key)) return true;
		if (tryExactCol("sku", key)) return true;
		if (keyUpper != key && tryExactCol("sku", keyUpper)) return true;
	}

	// Stage 2: HashTree Index narrowing (category -> brand -> is_sold)
	TableView source = !cat.empty()
		? prodTbl->view("category", Value(cat))
		: (!br.empty()
			? prodTbl->view("brand", Value(br))
			: (onlySold
				? prodTbl->view("is_sold", Value(true))
				: prodTbl->view()));

	// Stage 3: Remaining predicates + multi-token live substring filter
	Vector<string> tokens;
	if (!key.empty()) {
		splitWhitespaceTokens(toLowerStr(key), tokens);
	}

	for (const auto& r : source) {
		if (!passesFilters(r)) continue;

		if (!tokens.empty()) {
			const string haystackName = toLowerStr(safeGetStr(r, "product_name"));
			const string haystackCode = toLowerStr(safeGetStr(r, "product_code"));
			const string haystackSku = toLowerStr(safeGetStr(r, "sku"));
			const string haystackBarcode = toLowerStr(safeGetStr(r, "barcode"));
			bool allMatch = true;
			for (size_t t = 0; t < tokens.size(); ++t) {
				const string& tok = tokens[t];
				if (haystackName.find(tok) == string::npos &&
					haystackCode.find(tok) == string::npos &&
					haystackSku.find(tok) == string::npos &&
					haystackBarcode.find(tok) == string::npos) {
					allMatch = false;
					break;
				}
			}
			if (!allMatch) continue;
		}

		results.push_back(r);
	}

	return !results.empty();
}

void get_all_category_names(Database* db, Vector<string>& categories) {
	categories.clear();
	if (!db) return;
	const Table* tbl = db->getTable("category");
	if (!tbl) return;
	for (const auto& r : tbl->view()) {
		string name = safeGetStr(r, "category_name");
		if (!name.empty()) categories.push_back(name);
	}
}

void get_all_brand_names(Database* db, Vector<string>& brands) {
	brands.clear();
	if (!db) return;
	const Table* tbl = db->getTable("brand");
	if (!tbl) return;
	for (const auto& r : tbl->view()) {
		string name = safeGetStr(r, "brand");
		if (!name.empty()) brands.push_back(name);
	}
}

} // namespace user_query

#include "UserQuery.h"
#include "UserCommon.h"
#include "SchemaLocalization.h"
#include "datastructure/hashmap/HashMap.h"
#include "query/Query.h"
#include <algorithm>
#include <cstdio>

using namespace std;

namespace user_query {

using user_internal::copyCol;
using user_internal::copyDual;
using user_internal::getInt;
using user_internal::getStr;
using user_internal::getValStr;
using user_internal::getBool;
using user_internal::getOutboundTxnIdVal;
using user_internal::getOutboundTxnId;
using user_internal::toUpperAscii;
using user_internal::trimWhitespace;

namespace {

// Strip table prefix from column name if present (e.g. "product.is_sold" -> "is_sold")
inline string stripPrefix(const string &col, const string &prefix) {
	if (col.rfind(prefix, 0) == 0)
		return col.substr(prefix.length());
	return col;
}

inline string stripPrefixes(string col, const char* p1, const char* p2 = nullptr, const char* p3 = nullptr) {
	if (p1) col = stripPrefix(col, p1);
	if (p2) col = stripPrefix(col, p2);
	if (p3) col = stripPrefix(col, p3);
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
			out.push_back((b0 >= 'A' && b0 <= 'Z') ? static_cast<char>(b0 - 'A' + 'a') : static_cast<char>(b0));
			++i;
		} else if ((b0 & 0xE0u) == 0xC0u && i + 1 < s.size()) {
			unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
			if ((b1 & 0xC0u) == 0x80u) {
				unsigned int cp = ((b0 & 0x1Fu) << 6) | (b1 & 0x3Fu);
				if (cp >= 0x00C0u && cp <= 0x00DEu && cp != 0x00D7u) cp += 0x20u;
				else if (cp == 0x0102u || cp == 0x0110u || cp == 0x0128u ||
				         cp == 0x0168u || cp == 0x01A0u || cp == 0x01AFu) cp += 1u;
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
				if (cp >= 0x1EA0u && cp <= 0x1EF8u && (cp & 1u) == 0u) cp += 1u;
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
		while (i < lowerStr.size() && (lowerStr[i] == ' ' || lowerStr[i] == '\t' || lowerStr[i] == '\r' || lowerStr[i] == '\n')) ++i;
		if (i >= lowerStr.size()) break;
		size_t start = i;
		while (i < lowerStr.size() && lowerStr[i] != ' ' && lowerStr[i] != '\t' && lowerStr[i] != '\r' && lowerStr[i] != '\n') ++i;
		tokens.push_back(lowerStr.substr(start, i - start));
	}
}

inline Value parseIsSoldFilter(const Value &val) {
	if (!holds_alternative<string>(val)) return val;
	const string &rawStr = get<string>(val);
	string s = toLowerStr(rawStr);
	if (s == "true" || s == "1" || s == "đang bán" || s == "đang kinh doanh" || rawStr == "Đang kinh doanh") return true;
	if (s == "false" || s == "0" || s == "ngừng bán" || s == "ngừng kinh doanh" || rawStr == "Ngừng kinh doanh") return false;
	return val;
}

inline bool matchesAllProductTokens(const Record &r, const Vector<string> &tokens) {
	if (tokens.empty()) return true;
	const string lName = toLowerStr(getValStr(r, "product_name"));
	const string lCode = toLowerStr(getValStr(r, "product_code"));
	const string lSku = toLowerStr(getValStr(r, "sku"));
	const string lBarcode = toLowerStr(getValStr(r, "barcode"));
	for (size_t t = 0; t < tokens.size(); ++t) {
		const string &tok = tokens[t];
		if (lName.find(tok) == string::npos && lCode.find(tok) == string::npos &&
		    lSku.find(tok) == string::npos && lBarcode.find(tok) == string::npos) {
			return false;
		}
	}
	return true;
}

inline TableView viewFiltered(const Table *tbl, const string &col, bool isRange, const Value &v1, const Value &v2) {
	if (col.empty()) return tbl->view();
	return isRange ? tbl->view(col, v1, v2) : tbl->view(col, v1);
}

inline string lookupFirstStr(Database *db, const string &tblName, const string &matchCol, const Value &matchVal, const string &outCol) {
	if (!db) return "";
	const Table *t = db->getTable(tblName);
	if (!t) return "";
	for (const auto &r : t->view(matchCol, matchVal)) {
		return getValStr(r, outCol);
	}
	return "";
}

inline int lookupFirstInt(Database *db, const string &tblName, const string &matchCol, const Value &matchVal, const string &outCol, int def = -1) {
	if (!db) return def;
	const Table *t = db->getTable(tblName);
	if (!t) return def;
	for (const auto &r : t->view(matchCol, matchVal)) {
		if (!outCol.empty()) return getInt(r, outCol, def);
		const string pkCol = t->getPrimaryKeyColumn();
		if (!pkCol.empty()) return getInt(r, pkCol, def);
	}
	return def;
}

inline HashMap<string, bool> buildExcludeMap(const Vector<string> &excludeList) {
	HashMap<string, bool> exMap;
	for (size_t i = 0; i < excludeList.size(); ++i) exMap[excludeList[i]] = true;
	return exMap;
}

inline HashMap<int, int> buildCheckQtyToProductMap(const Table *chkQuanTbl, int chkId) {
	HashMap<int, int> qIdToPid;
	if (!chkQuanTbl || chkId <= 0) return qIdToPid;
	for (const auto &q : chkQuanTbl->view("check_id", Value(chkId))) {
		int qid = getInt(q, "check_quantity_id");
		int pid = getInt(q, "product_id");
		if (qid > 0 && pid > 0) qIdToPid[qid] = pid;
	}
	return qIdToPid;
}

// ============================================================
// UNIFIED INTERNAL IMPLEMENTATIONS FOR MIRROR QUERIES
// ============================================================

void transaction_query_impl(Database *db, bool isInbound, Vector<Record> &results,
	const string &indexedColumn, bool isRange, const Value &val1, const Value &val2) {
	results.clear();
	if (!db) return;

	const char *tblName = isInbound ? "inbound_transaction" : "outbound_transaction";
	const char *codeCol = isInbound ? "inbound_code" : "outbound_code";
	const char *stdIdKey = isInbound ? "inbound_transaction_id" : "outbound_transaction_id";
	const char *shortIdKey = isInbound ? "inbound_id" : "outbound_id";
	const char *prefTbl = isInbound ? "inbound_transaction." : "outbound_transaction.";
	const char *prefType = isInbound ? "inbound_type." : "outbound_type.";

	const Table *tTable = db->getTable(tblName);
	const Table *cTable = db->getTable("customer");
	if (!tTable || !cTable) return;

	string col = stripPrefixes(indexedColumn, prefTbl, "customer.", prefType);

	auto processRow = [&](const Record &row) {
		Record out;
		Value idVal = isInbound ? (row.has("inbound_transaction_id") ? row.get("inbound_transaction_id") : Value{})
		                        : getOutboundTxnIdVal(row);
		if (!isNull(idVal)) {
			out.set(string(prefTbl) + stdIdKey, idVal);
			out.set(stdIdKey, idVal);
			out.set(shortIdKey, idVal);
		}
		copyCol(out, string(prefTbl) + codeCol, row, codeCol);
		string srcCode = (row.has("source_code") && !isNull(row.get("source_code"))) ? getValStr(row, "source_code") : "";
		out.set(string(prefTbl) + "source_code", srcCode);
		out.set("source_code", srcCode);

		string custCode;
		if (row.has("customer_id") && !isNull(row.get("customer_id"))) {
			custCode = getStr(cTable->getRecordById(getInt(row, "customer_id")), "customer_code");
		}
		out.set("customer.customer_code", custCode);
		out.set("customer_code", custCode);

		copyCol(out, string(prefTbl) + "order_at", row, "order_at");
		copyCol(out, string(prefTbl) + "type", row, "type");
		copyCol(out, string(prefTbl) + "status", row, "status");
		copyCol(out, string(prefTbl) + "note", row, "note");
		results.push_back(std::move(out));
	};

	if (col == "customer_code") {
		for (const auto &c : cTable->view("customer_code", val1)) {
			if (c.has("customer_id")) {
				for (const auto &r : tTable->view("customer_id", c.get("customer_id"))) processRow(r);
			}
		}
	} else {
		for (const auto &r : viewFiltered(tTable, col, isRange, val1, val2)) processRow(r);
	}
}

void order_detail_query_impl(Database *db, bool isInbound, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db) return;

	const char *detTblName = isInbound ? "inbound_detail" : "outbound_detail";
	const char *txnTblName = isInbound ? "inbound_transaction" : "outbound_transaction";
	const char *detPkCol = isInbound ? "inbound_detail_id" : "outbound_detail_id";
	const char *txnFkCol = isInbound ? "inbound_transaction_id" : "outbound_transaction_id";
	const char *txnCodeCol = isInbound ? "inbound_code" : "outbound_code";
	const string detPref = string(detTblName) + ".";
	const string txnPref = string(txnTblName) + ".";

	const Table *detTable = db->getTable(detTblName);
	const Table *txnTable = db->getTable(txnTblName);
	const Table *pTable = db->getTable("product");
	if (!detTable || !txnTable || !pTable) return;

	string col = stripPrefixes(indexedColumn, detPref.c_str(), txnPref.c_str(), "product.");

	auto processRow = [&](const Record &d) {
		if (!d.has(txnFkCol) || !d.has("product_id")) return;
		const Record *txn = txnTable->getRecordById(getInt(d, txnFkCol));
		const Record *p = pTable->getRecordById(getInt(d, "product_id"));
		if (!txn || !p) return;

		Record out;
		copyDual(out, detTblName, d, detPkCol);
		copyCol(out, txnPref + txnCodeCol, *txn, txnCodeCol);
		copyDual(out, detTblName, d, "product_id");
		copyCol(out, "product.product_id", d, "product_id");
		copyDual(out, "product", *p, "product_code");
		copyDual(out, "product", *p, "product_name");
		copyDual(out, detTblName, d, "ordered_quantity");
		copyDual(out, detTblName, d, "actual_quantity");
		results.push_back(std::move(out));
	};

	if (col == txnCodeCol) {
		for (const auto &txn : txnTable->view(txnCodeCol, val)) {
			Value idVal = isInbound ? (txn.has(txnFkCol) ? txn.get(txnFkCol) : Value{}) : getOutboundTxnIdVal(txn);
			if (!isNull(idVal)) {
				for (const auto &d : detTable->view(txnFkCol, idVal)) processRow(d);
			}
		}
	} else if (col == "product_code") {
		for (const auto &prod : pTable->view("product_code", val)) {
			if (prod.has("product_id")) {
				for (const auto &d : detTable->view("product_id", prod.get("product_id"))) processRow(d);
			}
		}
	} else {
		for (const auto &d : viewFiltered(detTable, col, false, val, Value())) processRow(d);
	}
}

void logistics_query_impl(Database *db, bool isInbound, Vector<Record> &results,
	const string &indexedColumn, bool isRange, const Value &val1, const Value &val2) {
	results.clear();
	if (!db) return;

	const char *logTblName = isInbound ? "delivery" : "shipment";
	const char *txnTblName = isInbound ? "inbound_transaction" : "outbound_transaction";
	const char *logPkCol = isInbound ? "delivery_id" : "shipment_id";
	const char *logCodeCol = isInbound ? "delivery_code" : "shipment_code";
	const char *txnFkCol = isInbound ? "inbound_transaction_id" : "outbound_transaction_id";
	const char *txnCodeCol = isInbound ? "inbound_code" : "outbound_code";
	const char *dateCol = isInbound ? "delivery_at" : "ship_at";
	const string logPref = string(logTblName) + ".";
	const string txnPref = string(txnTblName) + ".";

	const Table *lTable = db->getTable(logTblName);
	const Table *tTable = db->getTable(txnTblName);
	if (!lTable || !tTable) return;

	string col = stripPrefixes(indexedColumn, logPref.c_str(), txnPref.c_str());

	auto processRow = [&](const Record &l) {
		Record out;
		copyDual(out, logTblName, l, logPkCol);
		copyCol(out, logPref + logCodeCol, l, logCodeCol);

		int txnId = isInbound ? getInt(l, txnFkCol, -1) : getOutboundTxnId(l);
		if (txnId >= 0) {
			const Record *txn = tTable->getRecordById(txnId);
			if (txn) copyCol(out, txnPref + txnCodeCol, *txn, txnCodeCol);
		}

		copyCol(out, logPref + dateCol, l, dateCol);
		copyCol(out, logPref + "expected_at", l, "expected_at");
		copyCol(out, logPref + "status", l, "status");
		results.push_back(std::move(out));
	};

	if (col == txnCodeCol) {
		for (const auto &txn : tTable->view(txnCodeCol, val1)) {
			Value idVal = isInbound ? (txn.has(txnFkCol) ? txn.get(txnFkCol) : Value{}) : getOutboundTxnIdVal(txn);
			if (!isNull(idVal)) {
				for (const auto &l : lTable->view(txnFkCol, idVal)) processRow(l);
			}
		}
	} else {
		for (const auto &l : viewFiltered(lTable, col, isRange, val1, val2)) processRow(l);
	}
}

void logistics_detail_query_impl(Database *db, bool isInbound, Vector<Record> &results,
	const string &indexedColumn, bool isRange, const Value &val1, const Value &val2) {
	results.clear();
	if (!db) return;

	const char *detTblName = isInbound ? "delivery_detail" : "shipment_detail";
	const char *logTblName = isInbound ? "delivery" : "shipment";
	const char *detPkCol = isInbound ? "delivery_detail_id" : "shipment_detail_id";
	const char *logFkCol = isInbound ? "delivery_id" : "shipment_id";
	const char *logCodeCol = isInbound ? "delivery_code" : "shipment_code";
	const char *dateCol = isInbound ? "delivery_at" : "ship_at";
	const string detPref = string(detTblName) + ".";
	const string logPref = string(logTblName) + ".";

	const Table *detTable = db->getTable(detTblName);
	const Table *logTable = db->getTable(logTblName);
	const Table *pTable = db->getTable("product");
	if (!detTable || !logTable || !pTable) return;

	string col = stripPrefixes(indexedColumn, detPref.c_str(), logPref.c_str(), "product.");

	auto processRow = [&](const Record &d) {
		if (!d.has(logFkCol) || !d.has("product_id")) return;
		const Record *l = logTable->getRecordById(getInt(d, logFkCol));
		const Record *p = pTable->getRecordById(getInt(d, "product_id"));
		if (!l || !p) return;

		Record out;
		copyDual(out, detTblName, d, detPkCol);
		copyCol(out, logPref + logCodeCol, *l, logCodeCol);
		copyDual(out, detTblName, d, "product_id");
		copyCol(out, "product.product_id", d, "product_id");
		copyDual(out, "product", *p, "product_code");
		copyDual(out, "product", *p, "product_name");
		copyDual(out, detTblName, d, "received_quantity");
		copyDual(out, detTblName, d, "actual_quantity");
		results.push_back(std::move(out));
	};

	if (col == logCodeCol || col == dateCol || col == "expected_at") {
		for (const auto &l : viewFiltered(logTable, col, isRange, val1, val2)) {
			if (l.has(logFkCol)) {
				for (const auto &d : detTable->view(logFkCol, l.get(logFkCol))) processRow(d);
			}
		}
	} else if (col == "product_code") {
		for (const auto &prod : pTable->view("product_code", val1)) {
			if (prod.has("product_id")) {
				for (const auto &d : detTable->view("product_id", prod.get("product_id"))) processRow(d);
			}
		}
	} else {
		for (const auto &d : viewFiltered(detTable, col, isRange, val1, val2)) processRow(d);
	}
}

void customer_query_impl(Database *db, bool isBusiness, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db) return;

	const char *infoTblName = isBusiness ? "business_info" : "individual_info";
	const char *expectedType = isBusiness ? "business" : "individual";
	const string infoPref = string(infoTblName) + ".";

	const Table *cTable = db->getTable("customer");
	const Table *iTable = db->getTable(infoTblName);
	if (!cTable || !iTable) return;

	string col = stripPrefixes(indexedColumn, "customer.", infoPref.c_str());
	bool hasFilter = !col.empty() && !isNull(val);

	auto processPair = [&](const Record &c, const Record &info) {
		if (c.has("type") && toLowerStr(valueToString(c.get("type"))) != expectedType) return;
		if (hasFilter && col == "name") {
			if (!c.has("name") || !(c.get("name") == val || valueToString(c.get("name")) == valueToString(val))) return;
		}
		Record out;
		copyDual(out, "customer", c, "customer_id");
		copyDual(out, "customer", c, "customer_code");
		copyDual(out, "customer", c, "name");
		if (isBusiness) {
			copyDual(out, infoTblName, info, "tax_code");
			copyDual(out, infoTblName, info, "address");
		}
		copyDual(out, infoTblName, info, "phone_number");
		copyDual(out, infoTblName, info, "email");
		results.push_back(std::move(out));
	};

	if (hasFilter && col == "customer_code") {
		for (const auto &c : cTable->view("customer_code", val)) {
			const Record *info = iTable->getRecordById(getInt(c, "customer_id"));
			if (info) processPair(c, *info);
		}
	} else if (hasFilter && col == "customer_id") {
		int cid = holds_alternative<int>(val) ? get<int>(val) : 0;
		const Record *c = cTable->getRecordById(cid);
		const Record *info = iTable->getRecordById(cid);
		if (c && info) processPair(*c, *info);
	} else if (hasFilter && (col == "phone_number" || col == "email" || (isBusiness && col == "tax_code"))) {
		for (const auto &info : iTable->view(col, val)) {
			const Record *c = cTable->getRecordById(getInt(info, "customer_id"));
			if (c) processPair(*c, info);
		}
	} else {
		for (const auto &info : iTable->view()) {
			const Record *c = cTable->getRecordById(getInt(info, "customer_id"));
			if (c) processPair(*c, info);
		}
	}
}

void inventory_check_query_impl(Database *db, Vector<Record> &results,
	const string &indexedColumn, bool isRange, const Value &v1, const Value &v2) {
	results.clear();
	if (!db) return;
	const Table *chkTable = db->getTable("inventory_check");
	if (!chkTable) return;

	string col = stripPrefix(indexedColumn, "inventory_check.");
	for (const auto &r : viewFiltered(chkTable, col, isRange, v1, v2)) {
		Record out = r;
		if (out.has("check_at") && !out.has("check_date")) out.set("check_date", out.get("check_at"));
		else if (out.has("check_date") && !out.has("check_at")) out.set("check_at", out.get("check_date"));
		results.push_back(std::move(out));
	}
}

void adjustment_movement_query_impl(Database *db, Vector<Record> &results,
	const string &indexedColumn, bool isRange, const Value &v1, const Value &v2) {
	results.clear();
	if (!db) return;
	const Table *adjTable = db->getTable("adjustment_movement");
	if (!adjTable) return;

	string col = stripPrefix(indexedColumn, "adjustment_movement.");
	for (const auto &r : viewFiltered(adjTable, col, isRange, v1, v2)) {
		results.push_back(r);
	}
}

void collectLogisticsPeriodStats(
	const Table *headerTbl,
	const Table *detailTbl,
	const char *pkCol,
	const char *dateCol,
	const string &startDate,
	const string &endDate,
	HashMap<Value, int> &beforeMap,
	HashMap<Value, int> &monthMap,
	HashMap<int, string> &dateById
) {
	for (const auto &h : headerTbl->view()) {
		if (!h.has(pkCol) || !h.has(dateCol) || isNull(h.get(dateCol))) continue;
		string dAt = getStr(h, dateCol);
		if (dAt.empty()) continue;
		int id = getInt(h, pkCol);
		dateById[id] = dAt;

		bool isBefore = (dAt < startDate);
		bool isMonth = (dAt >= startDate && dAt <= endDate);
		if (!isBefore && !isMonth) continue;

		for (const auto &det : detailTbl->view(pkCol, Value(id))) {
			if (!det.has("product_id") || !det.has("actual_quantity")) continue;
			int qty = getInt(det, "actual_quantity");
			if (qty <= 0) continue;
			Value pid = det.get("product_id");
			if (isBefore) beforeMap[pid] += qty;
			else monthMap[pid] += qty;
		}
	}
}

} // anonymous namespace

// ============================================================
// 1. PRODUCT QUANTITY QUERY (Index: product.is_sold)
// ============================================================
void product_quantity_query(Database *db, Vector<Record> &results) {
	product_quantity_query(db, results, "", Value());
}

void product_quantity_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db) return;
	const Table *pTable = db->getTable("product");
	if (!pTable) return;

	string col = stripPrefixes(indexedColumn, "product_quantity.", "product.");
	Value filterVal = (col == "is_sold") ? parseIsSoldFilter(val) : val;

	for (const Record &p : viewFiltered(pTable, col, false, filterVal, Value())) {
		Record out;
		copyDual(out, "product", p, "product_id");
		copyCol(out, "product.product_code", p, "product_code");
		copyCol(out, "product.barcode", p, "barcode");
		copyCol(out, "product.sku", p, "sku");
		copyCol(out, "product.product_name", p, "product_name");
		copyCol(out, "product.brand", p, "brand");
		copyCol(out, "product.category", p, "category");

		int avail = getInt(p, "available_quantity");
		int warr = getInt(p, "warranty_quantity");
		int scrap = getInt(p, "scrapped_quantity");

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

		copyCol(out, "product.is_sold", p, "is_sold");
		results.push_back(std::move(out));
	}
}

// ============================================================
// 2. UNIT INVENTORY QUERY (Index: serial, status)
// ============================================================
void unit_inventory_query(Database *db, Vector<Record> &results) {
	unit_inventory_query(db, results, "", Value());
}

void unit_inventory_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db) return;
	const Table *uTable = db->getTable("unit_inventory");
	const Table *pTable = db->getTable("product");
	if (!uTable || !pTable) return;

	string col = stripPrefixes(indexedColumn, "unit_inventory.", "product.");
	for (const auto &u : viewFiltered(uTable, col, false, val, Value())) {
		if (!u.has("product_id")) continue;
		const Record *p = pTable->getRecordById(getInt(u, "product_id"));
		if (!p) continue;
		Record out;
		copyDual(out, "unit_inventory", u, "unit_id");
		copyCol(out, "product.product_name", *p, "product_name");
		copyCol(out, "unit_inventory.serial", u, "serial");
		copyCol(out, "unit_inventory.status", u, "status");
		results.push_back(std::move(out));
	}
}

// ============================================================
// 3. STATUS HISTORY QUERY
// ============================================================
void status_history_query(Database *db, Vector<Record> &results) {
	status_history_query(db, results, "", Value(), Value());
}

void status_history_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	status_history_query(db, results, indexedColumn, val, Value());
}

void status_history_query(Database *db, Vector<Record> &results,
	const string &indexedColumn, const Value &minVal, const Value &maxVal) {
	results.clear();
	if (!db) return;

	const Table *shTable = db->getTable("status_history");
	const Table *uTable = db->getTable("unit_inventory");
	const Table *dTable = db->getTable("delivery");
	const Table *sTable = db->getTable("shipment");
	const Table *aTable = db->getTable("adjustment_movement");
	if (!shTable || !uTable) return;

	bool hasRange = (!isNull(minVal) && !isNull(maxVal));
	string col = stripPrefixes(indexedColumn, "status_history.", "unit_inventory.");

	auto processSh = [&](const Record &sh) {
		if (!sh.has("unit_id")) return;
		const Record *u = uTable->getRecordById(getInt(sh, "unit_id"));
		if (!u) return;

		Record out;
		copyDual(out, "status_history", sh, "history_id");
		copyCol(out, "unit_inventory.serial", *u, "serial");
		copyCol(out, "status_history.old_status", sh, "old_status");
		copyCol(out, "status_history.curr_status", sh, "curr_status");

		Value txCodeVal = "";
		Value dateVal;
		string t = getStr(sh, "type");
		int txId = getInt(sh, "transaction");
		if (txId > 0) {
			const Table *srcTbl = (t == "INBOUND") ? dTable : (t == "OUTBOUND" ? sTable : (t == "ADJUSTMENT" ? aTable : nullptr));
			const char *codeCol = (t == "INBOUND") ? "delivery_code" : (t == "OUTBOUND" ? "shipment_code" : "adjust_code");
			const char *dateCol = (t == "INBOUND") ? "delivery_at" : (t == "OUTBOUND" ? "ship_at" : "adjusted_at");
			if (const Record *ref = srcTbl ? srcTbl->getRecordById(txId) : nullptr) {
				if (ref->has(codeCol)) txCodeVal = ref->get(codeCol);
				if (ref->has(dateCol)) dateVal = ref->get(dateCol);
			}
		}

		out.set("status_history.transaction", txCodeVal);
		copyCol(out, "status_history.type", sh, "type");
		out.set("status_history.date", dateVal);
		results.push_back(std::move(out));
	};

	auto processByTxAndType = [&](const Value &txIdVal, const string &expectedType) {
		for (const auto &sh : shTable->view("transaction", txIdVal)) {
			if (getStr(sh, "type") == expectedType) processSh(sh);
		}
	};

	struct SourceSpec { const Table *tbl; const char *pk; const char *code; const char *date; const char *type; };
	const SourceSpec sources[] = {
		{dTable, "delivery_id", "delivery_code", "delivery_at", "INBOUND"},
		{sTable, "shipment_id", "shipment_code", "ship_at", "OUTBOUND"},
		{aTable, "adjust_id", "adjust_code", "adjusted_at", "ADJUSTMENT"}
	};

	if (col == "transaction" || col == "date") {
		bool byCode = (col == "transaction");
		for (const auto &src : sources) {
			if (!src.tbl) continue;
			string lookupCol = byCode ? src.code : src.date;
			for (const auto &row : viewFiltered(src.tbl, lookupCol, !byCode && hasRange, minVal, maxVal)) {
				if (row.has(src.pk)) processByTxAndType(row.get(src.pk), src.type);
			}
		}
	} else if (col == "serial") {
		for (const auto &u : uTable->view("serial", minVal)) {
			if (u.has("unit_id")) {
				for (const auto &sh : shTable->view("unit_id", u.get("unit_id"))) processSh(sh);
			}
		}
	} else {
		for (const auto &sh : viewFiltered(shTable, col, hasRange, minVal, maxVal)) processSh(sh);
	}
}

// ============================================================
// 4-11. TRANSACTION & LOGISTICS QUERIES (UNIFIED WRAPPERS)
// ============================================================
void inbound_transaction_query(Database *db, Vector<Record> &results) {
	transaction_query_impl(db, true, results, "", false, Value(), Value());
}
void inbound_transaction_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	transaction_query_impl(db, true, results, indexedColumn, false, val, Value());
}
void inbound_transaction_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &minVal, const Value &maxVal) {
	transaction_query_impl(db, true, results, indexedColumn, true, minVal, maxVal);
}

void inbound_detail_query(Database *db, Vector<Record> &results) {
	order_detail_query_impl(db, true, results, "", Value());
}
void inbound_detail_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	order_detail_query_impl(db, true, results, indexedColumn, val);
}

void delivery_query(Database *db, Vector<Record> &results) {
	logistics_query_impl(db, true, results, "", false, Value(), Value());
}
void delivery_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	logistics_query_impl(db, true, results, indexedColumn, false, val, Value());
}
void delivery_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &minVal, const Value &maxVal) {
	logistics_query_impl(db, true, results, indexedColumn, true, minVal, maxVal);
}

void delivery_detail_query(Database *db, Vector<Record> &results) {
	logistics_detail_query_impl(db, true, results, "", false, Value(), Value());
}
void delivery_detail_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	logistics_detail_query_impl(db, true, results, indexedColumn, false, val, Value());
}
void delivery_detail_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &minVal, const Value &maxVal) {
	logistics_detail_query_impl(db, true, results, indexedColumn, true, minVal, maxVal);
}

void outbound_transaction_query(Database *db, Vector<Record> &results) {
	transaction_query_impl(db, false, results, "", false, Value(), Value());
}
void outbound_transaction_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	transaction_query_impl(db, false, results, indexedColumn, false, val, Value());
}
void outbound_transaction_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &minVal, const Value &maxVal) {
	transaction_query_impl(db, false, results, indexedColumn, true, minVal, maxVal);
}

void outbound_detail_query(Database *db, Vector<Record> &results) {
	order_detail_query_impl(db, false, results, "", Value());
}
void outbound_detail_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	order_detail_query_impl(db, false, results, indexedColumn, val);
}

void shipment_query(Database *db, Vector<Record> &results) {
	logistics_query_impl(db, false, results, "", false, Value(), Value());
}
void shipment_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	logistics_query_impl(db, false, results, indexedColumn, false, val, Value());
}
void shipment_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &minVal, const Value &maxVal) {
	logistics_query_impl(db, false, results, indexedColumn, true, minVal, maxVal);
}

void shipment_detail_query(Database *db, Vector<Record> &results) {
	logistics_detail_query_impl(db, false, results, "", false, Value(), Value());
}
void shipment_detail_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	logistics_detail_query_impl(db, false, results, indexedColumn, false, val, Value());
}
void shipment_detail_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &minVal, const Value &maxVal) {
	logistics_detail_query_impl(db, false, results, indexedColumn, true, minVal, maxVal);
}

// ============================================================
// 12. CATEGORY HARDWARE QUERIES
// ============================================================
void category_hardware_query(Database *db, const string &categoryName, Vector<Record> &results) {
	category_hardware_query(db, categoryName, results, "", Value());
}

void category_hardware_query(Database *db, const string &categoryName, Vector<Record> &results,
	const string &indexedColumn, const Value &val) {
	results.clear();
	if (!db) return;

	string cat = toLowerStr(categoryName);
	const Table *catTable = db->getTable(cat);
	const Table *prodTable = db->getTable("product");
	if (!catTable || !prodTable) return;

	string col = stripPrefixes(indexedColumn, (cat + ".").c_str(), "product.");
	bool filterOnSold = (col == "is_sold");
	Value soldVal = filterOnSold ? parseIsSoldFilter(val) : val;
	const auto &catCols = catTable->getColumns();

	string useCol = (!col.empty() && !filterOnSold) ? col : "";
	for (const auto &crow : viewFiltered(catTable, useCol, false, val, Value())) {
		if (!crow.has("product_id")) continue;
		const Record *prow = prodTable->getRecordById(getInt(crow, "product_id"));
		if (!prow) continue;
		if (filterOnSold && (!prow->has("is_sold") || !(prow->get("is_sold") == soldVal))) continue;

		Record out;
		copyDual(out, cat, crow, cat + "_id");
		copyCol(out, "product.product_code", *prow, "product_code");
		copyCol(out, "product.product_name", *prow, "product_name");

		for (const auto &entry : catCols) {
			const string &colName = entry.first;
			if (colName == cat + "_id" || colName == "id" || colName == "product_id") continue;
			if (cat == "case" && colName == "product_name") continue;
			copyCol(out, cat + "." + colName, crow, colName);
		}
		copyCol(out, "product.is_sold", *prow, "is_sold");
		results.push_back(std::move(out));
	}
}

void cpu_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) { category_hardware_query(db, "cpu", results, indexedColumn, val); }
void gpu_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) { category_hardware_query(db, "gpu", results, indexedColumn, val); }
void mainboard_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) { category_hardware_query(db, "mainboard", results, indexedColumn, val); }
void ram_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) { category_hardware_query(db, "ram", results, indexedColumn, val); }
void ssd_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) { category_hardware_query(db, "ssd", results, indexedColumn, val); }
void psu_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) { category_hardware_query(db, "psu", results, indexedColumn, val); }
void cooling_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) { category_hardware_query(db, "cooling", results, indexedColumn, val); }
void case_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) { category_hardware_query(db, "case", results, indexedColumn, val); }

// ============================================================
// 13. AUXILIARY SPEC QUERIES
// ============================================================
void auxiliary_spec_query(Database *db, const string &tableName, Vector<Record> &results,
	const string &filterColumn, const Value &val) {
	results.clear();
	if (!db) return;

	string tblName = toLowerStr(tableName);
	const Table *table = db->getTable(tblName);
	if (!table) return;

	string col = stripPrefix(filterColumn, tblName + ".");
	bool hasFilter = (!col.empty() && !isNull(val));
	const auto &cols = table->getColumns();

	for (const auto &r : table->view()) {
		if (hasFilter && (!r.has(col) || !(r.get(col) == val))) continue;
		Record out;
		for (const auto &entry : cols) {
			copyDual(out, tblName, r, entry.first);
		}
		results.push_back(std::move(out));
	}
}

// ============================================================
// 14. CUSTOMER QUERIES
// ============================================================
void individual_customer_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	customer_query_impl(db, false, results, indexedColumn, val);
}
void business_customer_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	customer_query_impl(db, true, results, indexedColumn, val);
}

// ============================================================
// 15. PERIODIC INVENTORY REPORT
// ============================================================
void periodic_inventory_report(Database *db, int month, int year, Vector<Record> &results, Record &grandTotal) {
	results.clear();
	grandTotal = Record();
	if (!db || month < 1 || month > 12 || year < 1900) return;

	const Table *pTable = db->getTable("product");
	const Table *delTable = db->getTable("delivery");
	const Table *delDetailTable = db->getTable("delivery_detail");
	const Table *shipTable = db->getTable("shipment");
	const Table *shipDetailTable = db->getTable("shipment_detail");
	const Table *unitTable = db->getTable("unit_inventory");
	const Table *histTable = db->getTable("status_history");
	const Table *adjTable = db->getTable("adjustment_movement");
	if (!pTable || !delTable || !delDetailTable || !shipTable || !shipDetailTable) return;

	char startBuf[32], endBuf[32];
	snprintf(startBuf, sizeof(startBuf), "%04d-%02d-01", year, month);
	int daysInMonth = (month == 4 || month == 6 || month == 9 || month == 11) ? 30 :
	                  (month == 2 ? (((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0)) ? 29 : 28) : 31);
	snprintf(endBuf, sizeof(endBuf), "%04d-%02d-%02d", year, month, daysInMonth);
	string startDate(startBuf), endDate(endBuf);

	HashMap<Value, int> inBeforeMap, inMonthMap, outBeforeMap, outMonthMap;
	HashMap<int, string> delDates, shipDates, adjDates;
	collectLogisticsPeriodStats(delTable, delDetailTable, "delivery_id", "delivery_at", startDate, endDate, inBeforeMap, inMonthMap, delDates);
	collectLogisticsPeriodStats(shipTable, shipDetailTable, "shipment_id", "ship_at", startDate, endDate, outBeforeMap, outMonthMap, shipDates);

	HashMap<int, int> monthEndAvail, monthEndWarr, monthEndScrap;
	if (histTable && unitTable) {
		HashMap<int, int> unitToProduct;
		for (const auto &u : unitTable->view()) {
			if (u.has("unit_id") && u.has("product_id")) unitToProduct[getInt(u, "unit_id")] = getInt(u, "product_id");
		}
		if (adjTable) {
			for (const auto &a : adjTable->view()) {
				if (a.has("adjust_id") && a.has("adjusted_at") && !isNull(a.get("adjusted_at"))) {
					adjDates[getInt(a, "adjust_id")] = getStr(a, "adjusted_at");
				}
			}
		}

		struct UnitState { int maxHistoryId = -1; string status; };
		HashMap<int, UnitState> latestUnitState;
		for (const auto &h : histTable->view()) {
			if (!h.has("unit_id") || !h.has("history_id") || !h.has("type") || !h.has("transaction") || !h.has("curr_status")) continue;
			string type = getStr(h, "type");
			int txnId = getInt(h, "transaction");
			const auto &dateMap = (type == "INBOUND") ? delDates : (type == "OUTBOUND" ? shipDates : adjDates);
			if (!dateMap.contains(txnId)) continue;
			const string &txnDate = dateMap.get(txnId);
			if (txnDate.empty() || txnDate > endDate) continue;

			int uid = getInt(h, "unit_id");
			int hid = getInt(h, "history_id");
			auto &st = latestUnitState[uid];
			if (hid > st.maxHistoryId) {
				st.maxHistoryId = hid;
				st.status = getStr(h, "curr_status");
			}
		}

		Vector<int> activeUnits = latestUnitState.getKeys();
		for (size_t i = 0; i < activeUnits.size(); ++i) {
			int uid = activeUnits[i];
			const string &st = latestUnitState[uid].status;
			if (st.empty() || st == "OUT" || !unitToProduct.contains(uid)) continue;
			int pid = unitToProduct[uid];
			if (st == "AVAILABLE") monthEndAvail[pid]++;
			else if (st == "WARRANTY") monthEndWarr[pid]++;
			else if (st == "SCRAPPED") monthEndScrap[pid]++;
		}
	}

	int sumOpening = 0, sumInbound = 0, sumOutbound = 0, sumClosing = 0;
	int sumAvail = 0, sumWarr = 0, sumScrap = 0;

	for (const auto &p : pTable->view()) {
		Value pId = p.get("product_id");
		int pidInt = getInt(p, "product_id");

		int inBefore = inBeforeMap.contains(pId) ? inBeforeMap[pId] : 0;
		int outBefore = outBeforeMap.contains(pId) ? outBeforeMap[pId] : 0;
		int inMonth = inMonthMap.contains(pId) ? inMonthMap[pId] : 0;
		int outMonth = outMonthMap.contains(pId) ? outMonthMap[pId] : 0;

		int openingStock = std::max(0, inBefore - outBefore);
		int closingStock = std::max(0, openingStock + inMonth - outMonth);
		if (openingStock == 0 && inMonth == 0 && outMonth == 0 && closingStock == 0) continue;

		int avail = monthEndAvail.contains(pidInt) ? monthEndAvail[pidInt] : 0;
		int warr = monthEndWarr.contains(pidInt) ? monthEndWarr[pidInt] : 0;
		int scrap = monthEndScrap.contains(pidInt) ? monthEndScrap[pidInt] : 0;
		int unitTotal = avail + warr + scrap;

		if (closingStock == 0) {
			avail = warr = scrap = 0;
		} else if (unitTotal == 0) {
			avail = closingStock; warr = scrap = 0;
		} else if (unitTotal != closingStock) {
			avail += (closingStock - unitTotal);
			if (avail < 0) { avail = closingStock; warr = scrap = 0; }
		}

		Record out;
		out.set("product_id", pId);
		copyCol(out, "product_code", p, "product_code");
		copyCol(out, "product_name", p, "product_name");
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
	}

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
// 16. LOGISTICS UNITS & SUMMARY QUERIES
// ============================================================
void logistics_units_history_query(Database *db, const string &logisticsCode, Vector<Record> &results) {
	results.clear();
	if (!db || logisticsCode.empty()) return;

	const Table *shTable = db->getTable("status_history");
	const Table *uTable = db->getTable("unit_inventory");
	const Table *pTable = db->getTable("product");
	const Table *dTable = db->getTable("delivery");
	const Table *sTable = db->getTable("shipment");
	if (!shTable || !uTable || !pTable) return;

	int targetLogisticsId = -1, parentTxnId = -1;
	string expectedType;
	if (dTable) {
		for (const auto &d : dTable->view("delivery_code", Value(logisticsCode))) {
			if (d.has("delivery_id")) {
				targetLogisticsId = getInt(d, "delivery_id", -1);
				parentTxnId = getInt(d, "inbound_transaction_id", -1);
				expectedType = "INBOUND";
				break;
			}
		}
	}
	if (targetLogisticsId <= 0 && sTable) {
		for (const auto &s : sTable->view("shipment_code", Value(logisticsCode))) {
			if (s.has("shipment_id")) {
				targetLogisticsId = getInt(s, "shipment_id", -1);
				parentTxnId = getOutboundTxnId(s);
				expectedType = "OUTBOUND";
				break;
			}
		}
	}
	if (targetLogisticsId <= 0) return;

	HashMap<int, bool> allowedProductIds;
	if (parentTxnId > 0) {
		const bool isIn = (expectedType == "INBOUND");
		if (const Table *detTbl = db->getTable(isIn ? "inbound_detail" : "outbound_detail")) {
			for (const auto &r : detTbl->view(isIn ? "inbound_transaction_id" : "outbound_transaction_id", Value(parentTxnId))) {
				int prodId = getInt(r, "product_id", 0);
				if (prodId > 0) allowedProductIds[prodId] = true;
			}
		}
	}

	struct UnitHistoryTrack {
		int unitId = 0; string serial; string initialOldStatus; string latestCurrStatus;
		string type; string date; int productId = 0; string productName; string productCode;
	};
	Vector<int> unitOrder;
	HashMap<int, UnitHistoryTrack> unitTracker;

	for (const auto &r : shTable->view("transaction", Value(targetLogisticsId))) {
		if (!r.has("unit_id")) continue;
		string t = getValStr(r, "type");
		if (!expectedType.empty() && !t.empty() && t != expectedType) continue;

		int uid = getInt(r, "unit_id", 0);
		if (uid <= 0) continue;
		const Record *uRec = uTable->getRecordById(uid);
		int unitPid = uRec ? getInt(*uRec, "product_id", 0) : 0;
		if (!allowedProductIds.empty() && !allowedProductIds.contains(unitPid)) continue;

		string currSt = getValStr(r, "curr_status");
		string tDate = getValStr(r, "date");
		if (!unitTracker.contains(uid)) {
			UnitHistoryTrack tr;
			tr.unitId = uid;
			tr.initialOldStatus = getValStr(r, "old_status");
			tr.latestCurrStatus = currSt;
			tr.type = t.empty() ? expectedType : t;
			tr.date = tDate;
			if (uRec) {
				tr.serial = getValStr(*uRec, "serial");
				tr.productId = unitPid;
				if (const Record *pRec = pTable->getRecordById(unitPid)) {
					tr.productName = getValStr(*pRec, "product_name");
					tr.productCode = getValStr(*pRec, "product_code");
				}
			}
			unitOrder.push_back(uid);
			unitTracker[uid] = std::move(tr);
		} else {
			unitTracker[uid].latestCurrStatus = currSt;
			if (!tDate.empty()) unitTracker[uid].date = tDate;
		}
	}

	for (size_t i = 0; i < unitOrder.size(); ++i) {
		const auto &tr = unitTracker[unitOrder[i]];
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

void logistics_unit_status_summary(Database *db, const string &logisticsCode, Vector<Pair<string, int>> &summary) {
	summary.clear();
	if (!db || logisticsCode.empty()) return;

	Vector<Record> records;
	logistics_units_history_query(db, logisticsCode, records);

	int avail = 0, warr = 0, scrap = 0, out = 0, other = 0;
	for (size_t i = 0; i < records.size(); ++i) {
		string st = getValStr(records[i], "curr_status");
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
	if (other > 0) summary.push_back(Pair<string, int>("OTHER", other));
}

string get_transaction_type_by_order_code(Database *db, const string &orderCode, bool isInbound) {
	if (orderCode.empty()) return "";
	return lookupFirstStr(db, isInbound ? "inbound_transaction" : "outbound_transaction",
		isInbound ? "inbound_code" : "outbound_code", Value(orderCode), "type");
}

string get_logistics_status_by_code(Database *db, const string &logisticsCode, bool isInbound) {
	if (logisticsCode.empty()) return "";
	return lookupFirstStr(db, isInbound ? "delivery" : "shipment",
		isInbound ? "delivery_code" : "shipment_code", Value(logisticsCode), "status");
}

bool is_logistics_completed(Database *db, const string &logisticsCode, bool isInbound) {
	string st = get_logistics_status_by_code(db, logisticsCode, isInbound);
	return (st == "COMPLETED" || st == "completed" || st == "Completed");
}

int get_product_id_by_serial(Database *db, const string &serial) {
	if (serial.empty()) return -1;
	return lookupFirstInt(db, "unit_inventory", "serial", Value(serial), "product_id", -1);
}

string get_unit_status_by_serial(Database *db, const string &serial) {
	if (serial.empty()) return "";
	return lookupFirstStr(db, "unit_inventory", "serial", Value(serial), "status");
}

bool is_unit_in_inventory(Database *db, const string &serial) {
	return get_product_id_by_serial(db, serial) > 0;
}

void get_candidate_units_for_order(Database *db, const Vector<int> &productIds, Vector<Record> &results) {
	results.clear();
	if (!db || productIds.empty()) return;
	const Table *uTable = db->getTable("unit_inventory");
	const Table *pTable = db->getTable("product");
	if (!uTable || !pTable) return;

	for (size_t i = 0; i < productIds.size(); ++i) {
		int pid = productIds[i];
		const Record *pRec = pTable->getRecordById(pid);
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
	const Table *custTable = db ? db->getTable("customer") : nullptr;
	if (!custTable) return;
	for (const auto &r : custTable->view()) results.push_back(r);
}

void get_all_statuses_for_table(Database *db, const string &tableName, Vector<string> &statuses) {
	statuses.clear();
	if (!db || tableName.empty()) return;
	const Table *t = db->getTable(tableName);
	if (!t) return;
	for (const auto &r : t->view()) {
		if (r.has("status") && holds_alternative<string>(r.get("status"))) statuses.push_back(get<string>(r.get("status")));
	}
}

void get_logistics_batch_allocation_info(Database *db, int txnId, bool isInbound, Vector<LogisticsBatchItemInfo> &items) {
	items.clear();
	if (!db || txnId <= 0) return;

	const Table *prodTable = db->getTable("product");
	const Table *ordDetTable = db->getTable(isInbound ? "inbound_detail" : "outbound_detail");
	const Table *logTable = db->getTable(isInbound ? "delivery" : "shipment");
	const Table *logDetTable = db->getTable(isInbound ? "delivery_detail" : "shipment_detail");
	if (!prodTable || !ordDetTable || !logTable || !logDetTable) return;

	const char *txnFkCol = isInbound ? "inbound_transaction_id" : "outbound_transaction_id";
	const char *logPkCol = isInbound ? "delivery_id" : "shipment_id";

	HashMap<int, int> allocatedMap;
	for (const auto &l : logTable->view(txnFkCol, Value(txnId))) {
		int logId = getInt(l, logPkCol, 0);
		for (const auto &ld : logDetTable->view(logPkCol, Value(logId))) {
			int pid = getInt(ld, "product_id", 0);
			allocatedMap[pid] = (allocatedMap.contains(pid) ? allocatedMap[pid] : 0) + getInt(ld, "received_quantity", 0);
		}
	}

	for (const auto &odet : ordDetTable->view(txnFkCol, Value(txnId))) {
		int pid = getInt(odet, "product_id", 0);
		int ordQty = getInt(odet, "ordered_quantity", 0);
		int allocated = allocatedMap.contains(pid) ? allocatedMap[pid] : 0;

		LogisticsBatchItemInfo info;
		info.productId = pid;
		info.orderedQty = ordQty;
		info.alreadyAllocatedQty = allocated;
		info.remainingToAllocate = std::max(0, ordQty - allocated);
		if (const Record *p = prodTable->getRecordById(pid)) {
			info.productCode = getValStr(*p, "product_code");
			info.productName = getValStr(*p, "product_name");
			info.currentStockAvail = getInt(*p, "available_quantity", 0);
			info.currentStockWrt = getInt(*p, "warranty_quantity", 0);
			info.currentStockScrap = getInt(*p, "scrapped_quantity", 0);
		} else {
			info.productCode = to_string(pid);
			info.productName = "Product " + to_string(pid);
		}
		items.push_back(std::move(info));
	}
}

void logistics_product_status_summary(Database *db, const string &logisticsCode, bool isInbound,
	Vector<ProductLogisticsStatusSummary> &summary) {
	summary.clear();
	if (!db || logisticsCode.empty()) return;

	Vector<Record> batchDetails;
	if (isInbound) delivery_detail_query(db, batchDetails, "delivery_code", Value(logisticsCode));
	else shipment_detail_query(db, batchDetails, "shipment_code", Value(logisticsCode));

	const string detPref = isInbound ? "delivery_detail." : "shipment_detail.";
	HashMap<int, size_t> pidToIndex;
	for (size_t i = 0; i < batchDetails.size(); ++i) {
		const auto &r = batchDetails[i];
		int pid = getInt(r, "product_id", 0);
		if (pid <= 0) continue;

		ProductLogisticsStatusSummary item;
		item.productId = pid;
		item.productCode = getValStr(r, "product.product_code");
		if (item.productCode.empty()) item.productCode = getValStr(r, "product_code");
		item.productName = getValStr(r, "product.product_name");
		if (item.productName.empty()) item.productName = getValStr(r, "product_name");
		item.batchQty = getInt(r, detPref + "received_quantity", getInt(r, "received_quantity", 0));
		item.actualQty = getInt(r, detPref + "actual_quantity", getInt(r, "actual_quantity", 0));

		pidToIndex[pid] = summary.size();
		summary.push_back(std::move(item));
	}

	Vector<Record> unitHistories;
	logistics_units_history_query(db, logisticsCode, unitHistories);
	for (size_t i = 0; i < unitHistories.size(); ++i) {
		const auto &uRec = unitHistories[i];
		int pid = getInt(uRec, "product_id", 0);
		if (!pidToIndex.contains(pid)) continue;
		auto &dst = summary[pidToIndex[pid]];
		string st = getValStr(uRec, "curr_status");
		string oldSt = getValStr(uRec, "old_status");

		if (st == "AVAILABLE") dst.availableQty++;
		else if (st == "WARRANTY") dst.warrantyQty++;
		else if (st == "SCRAPPED") dst.scrappedQty++;
		else if (st == "OUT") {
			dst.outQty++;
			if (oldSt == "WARRANTY") dst.warrantyQty++;
			else if (oldSt == "SCRAPPED") dst.scrappedQty++;
			else dst.availableQty++;
		}
	}
}

// ========================================================
// 17. INVENTORY CHECK & ADJUSTMENT QUERIES
// ========================================================
void inventory_check_query(Database *db, Vector<Record> &results) {
	inventory_check_query_impl(db, results, "", false, Value(), Value());
}
void inventory_check_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	inventory_check_query_impl(db, results, indexedColumn, false, val, Value());
}
void inventory_check_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &minVal, const Value &maxVal) {
	inventory_check_query_impl(db, results, indexedColumn, true, minVal, maxVal);
}

void inventory_check_quantity_query(Database *db, int checkId, Vector<Record> &results) {
	results.clear();
	if (!db) return;
	const Table *cqTable = db->getTable("inventory_check_quantity");
	const Table *chkTable = db->getTable("inventory_check");
	const Table *pTable = db->getTable("product");
	if (!cqTable) return;

	string filterCol = (checkId > 0) ? "check_id" : "";
	for (const auto &cq : viewFiltered(cqTable, filterCol, false, Value(checkId), Value())) {
		Record r = cq;
		if (const Record *chk = chkTable ? chkTable->getRecordById(getInt(cq, "check_id")) : nullptr) {
			copyCol(r, "check_code", *chk, "check_code");
			copyCol(r, "check_type", *chk, "check_type");
			copyCol(r, "check_status", *chk, "status");
		}
		if (const Record *p = pTable ? pTable->getRecordById(getInt(cq, "product_id")) : nullptr) {
			copyCol(r, "product_code", *p, "product_code");
			copyCol(r, "product_name", *p, "product_name");
			copyCol(r, "category", *p, "category");
			copyCol(r, "brand", *p, "brand");
		}

		int sysAvail = getInt(cq, "system_available_quan"), actAvail = getInt(cq, "actual_available_quan");
		int sysWarr = getInt(cq, "system_warranty_quan"), actWarr = getInt(cq, "actual_warranty_quan");
		int sysScrap = getInt(cq, "system_scrapped_quan"), actScrap = getInt(cq, "actual_scrapped_quan");
		int totalSys = sysAvail + sysWarr + sysScrap;
		int totalAct = actAvail + actWarr + actScrap;

		r.set("diff_available", actAvail - sysAvail);
		r.set("diff_warranty", actWarr - sysWarr);
		r.set("diff_scrapped", actScrap - sysScrap);
		r.set("total_system_quan", totalSys);
		r.set("total_actual_quan", totalAct);
		r.set("total_diff_quan", totalAct - totalSys);
		results.push_back(std::move(r));
	}
}

void inventory_check_unit_query(Database *db, int checkId, Vector<Record> &results) {
	results.clear();
	if (!db) return;
	const Table *cuTable = db->getTable("inventory_check_unit");
	const Table *chkTable = db->getTable("inventory_check");
	const Table *cqTable = db->getTable("inventory_check_quantity");
	const Table *pTable = db->getTable("product");
	if (!cuTable) return;

	auto unitStatusVi = [](const string &st) -> string {
		if (st == "MISSING") return "Thất thoát";
		if (st == "UNCHECKED") return "Chưa kiểm";
		return schema_i18n::statusVi(st);
	};

	string filterCol = (checkId > 0) ? "check_id" : "";
	for (const auto &cu : viewFiltered(cuTable, filterCol, false, Value(checkId), Value())) {
		Record r = cu;
		if (const Record *chk = chkTable ? chkTable->getRecordById(getInt(cu, "check_id")) : nullptr) {
			copyCol(r, "check_code", *chk, "check_code");
			copyCol(r, "check_type", *chk, "check_type");
		}
		if (const Record *cq = cqTable ? cqTable->getRecordById(getInt(cu, "check_quantity_id")) : nullptr) {
			if (cq->has("product_id")) {
				int pid = getInt(*cq, "product_id");
				r.set("product_id", pid);
				if (const Record *p = pTable ? pTable->getRecordById(pid) : nullptr) {
					copyCol(r, "product_code", *p, "product_code");
					copyCol(r, "product_name", *p, "product_name");
				}
			}
		}

		string sysSt = getStr(cu, "system_status");
		string scanSt = getStr(cu, "scanned_status");
		if (sysSt.empty()) r.set("match_result", "Thừa mới (" + unitStatusVi(scanSt) + ")");
		else if (sysSt == "OUT") r.set("match_result", "Tái phát hiện (" + unitStatusVi(scanSt) + ")");
		else if (scanSt.empty() || scanSt == "UNCHECKED") r.set("match_result", string("Chưa quét"));
		else if (scanSt == "OUT") r.set("match_result", string("Mất/Thiếu"));
		else if (scanSt == sysSt) r.set("match_result", "Khớp (" + unitStatusVi(sysSt) + ")");
		else r.set("match_result", "Lệch (" + unitStatusVi(sysSt) + " -> " + unitStatusVi(scanSt) + ")");

		results.push_back(std::move(r));
	}
}

void adjustment_movement_query(Database *db, Vector<Record> &results) {
	adjustment_movement_query_impl(db, results, "", false, Value(), Value());
}
void adjustment_movement_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &val) {
	adjustment_movement_query_impl(db, results, indexedColumn, false, val, Value());
}
void adjustment_movement_query(Database *db, Vector<Record> &results, const string &indexedColumn, const Value &minVal, const Value &maxVal) {
	adjustment_movement_query_impl(db, results, indexedColumn, true, minVal, maxVal);
}

void adjust_movement_detail_query(Database *db, int adjustId, Vector<Record> &results) {
	results.clear();
	if (!db) return;
	const Table *amdTable = db->getTable("adjust_movement_detail");
	const Table *adjTable = db->getTable("adjustment_movement");
	const Table *pTable = db->getTable("product");
	if (!amdTable) return;

	string filterCol = (adjustId > 0) ? "adjust_id" : "";
	for (const auto &amd : viewFiltered(amdTable, filterCol, false, Value(adjustId), Value())) {
		Record r = amd;
		if (const Record *adj = adjTable ? adjTable->getRecordById(getInt(amd, "adjust_id")) : nullptr) {
			copyCol(r, "adjust_code", *adj, "adjust_code");
			copyCol(r, "source_code", *adj, "source_code");
			copyCol(r, "adjust_status", *adj, "status");
		}
		if (const Record *p = pTable ? pTable->getRecordById(getInt(amd, "product_id")) : nullptr) {
			copyCol(r, "product_code", *p, "product_code");
			copyCol(r, "product_name", *p, "product_name");
		}
		results.push_back(std::move(r));
	}
}

void is_sold_changing_query(Database *db, Vector<Record> &results, int productId) {
	results.clear();
	if (!db) return;
	const Table *iscTable = db->getTable("is_sold_changing");
	const Table *pTable = db->getTable("product");
	if (!iscTable) return;

	string filterCol = (productId > 0) ? "product_id" : "";
	for (const auto &isc : viewFiltered(iscTable, filterCol, false, Value(productId), Value())) {
		Record r = isc;
		if (const Record *p = pTable ? pTable->getRecordById(getInt(r, "product_id")) : nullptr) {
			copyCol(r, "product_code", *p, "product_code");
			copyCol(r, "product_name", *p, "product_name");
		}
		results.push_back(std::move(r));
	}
}

// ========================================================
// 18. UI & BUSINESS HELPERS
// ========================================================
bool resolve_order_info_by_code(Database *db, const string &orderCode, bool isInbound,
	int &txnId, string &status, string &orderDate, string &note) {
	txnId = 0; status.clear(); orderDate.clear(); note.clear();
	if (!db || orderCode.empty()) return false;
	const Table *tbl = db->getTable(isInbound ? "inbound_transaction" : "outbound_transaction");
	if (!tbl) return false;
	string codeCol = isInbound ? "inbound_code" : "outbound_code";
	string pkCol = tbl->getPrimaryKeyColumn();
	for (const auto &r : tbl->view(codeCol, Value(orderCode))) {
		txnId = getInt(r, pkCol);
		if (txnId <= 0 && !isInbound) txnId = getOutboundTxnId(r);
		status = getValStr(r, "status");
		orderDate = getValStr(r, "order_at");
		note = getValStr(r, "note");
		return true;
	}
	return false;
}

string get_order_status_by_code(Database *db, const string &orderCode, bool isInbound) {
	if (orderCode.empty()) return "";
	return lookupFirstStr(db, isInbound ? "inbound_transaction" : "outbound_transaction",
		isInbound ? "inbound_code" : "outbound_code", Value(orderCode), "status");
}

string get_order_source_code_by_code(Database *db, const string &orderCode, bool isInbound) {
	if (orderCode.empty()) return "";
	return lookupFirstStr(db, isInbound ? "inbound_transaction" : "outbound_transaction",
		isInbound ? "inbound_code" : "outbound_code", Value(orderCode), "source_code");
}

int resolve_logistics_id_by_code(Database *db, const string &logisticsCode, bool isInbound) {
	if (logisticsCode.empty()) return 0;
	return lookupFirstInt(db, isInbound ? "delivery" : "shipment",
		isInbound ? "delivery_code" : "shipment_code", Value(logisticsCode), "", 0);
}

int search_single_product(Database *db, const string &keyword, bool &isSoldOut) {
	isSoldOut = false;
	if (!db || keyword.empty()) return -1;
	const Table *prodTable = db->getTable("product");
	if (!prodTable) return -1;

	const char *hashCols[] = {"product_code", "barcode", "sku"};
	for (const char *col : hashCols) {
		for (const auto &r : prodTable->view(col, Value(keyword))) {
			if (!getBool(r, "is_sold", true)) isSoldOut = true;
			return getInt(r, "product_id");
		}
	}

	string lowerKey = toLowerStr(keyword);
	Vector<string> tokens;
	splitWhitespaceTokens(lowerKey, tokens);
	int substrPid = -1;
	bool substrSoldOut = false;

	for (const auto &r : prodTable->view()) {
		bool sold = getBool(r, "is_sold", true);
		string lpCode = toLowerStr(getValStr(r, "product_code"));
		string lpName = toLowerStr(getValStr(r, "product_name"));
		string lBarcode = toLowerStr(getValStr(r, "barcode"));
		string lSku = toLowerStr(getValStr(r, "sku"));

		if (lpCode == lowerKey || lBarcode == lowerKey || lSku == lowerKey || lpName == lowerKey) {
			if (!sold) isSoldOut = true;
			return getInt(r, "product_id");
		}
		if (substrPid == -1 && !tokens.empty() && matchesAllProductTokens(r, tokens)) {
			substrPid = getInt(r, "product_id");
			substrSoldOut = !sold;
		}
	}
	if (substrPid != -1) isSoldOut = substrSoldOut;
	return substrPid;
}

bool get_unit_details_by_serial(Database *db, const string &serial,
	int &unitId, int &productId, string &status, bool &isSold) {
	unitId = 0; productId = 0; status.clear(); isSold = false;
	if (!db || serial.empty()) return false;
	const Table *uTable = db->getTable("unit_inventory");
	if (!uTable) return false;
	for (const auto &r : uTable->view("serial", Value(serial))) {
		unitId = getInt(r, "unit_id");
		productId = getInt(r, "product_id");
		status = getValStr(r, "status");
		isSold = getBool(r, "is_sold", false);
		return true;
	}
	return false;
}

bool get_product_display_info(Database *db, int productId, string &productCode, string &productName, bool &isSold) {
	productCode.clear(); productName.clear(); isSold = true;
	if (!db || productId <= 0) return false;
	const Table *pTable = db->getTable("product");
	const Record *r = pTable ? pTable->getRecordById(productId) : nullptr;
	if (!r) return false;
	productCode = getValStr(*r, "product_code");
	productName = getValStr(*r, "product_name");
	isSold = getBool(*r, "is_sold", true);
	return true;
}

int resolve_product_id_by_code(Database *db, const string &productCode) {
	if (productCode.empty()) return -1;
	return lookupFirstInt(db, "product", "product_code", Value(productCode), "product_id", -1);
}

int resolve_customer_id_by_code(Database *db, const string &customerCode) {
	if (customerCode.empty()) return -1;
	return lookupFirstInt(db, "customer", "customer_code", Value(customerCode), "customer_id", -1);
}

bool is_brand_referenced_by_product(Database *db, const string &brandName) {
	if (!db || brandName.empty()) return false;
	const Table *pTable = db->getTable("product");
	return pTable && !pTable->view("brand", Value(brandName)).empty();
}

bool has_logistics_batch_progress(Database *db, int logId, bool isInbound) {
	if (!db || logId <= 0) return false;
	const Table *dTable = db->getTable(isInbound ? "delivery_detail" : "shipment_detail");
	if (!dTable) return false;
	for (const auto &r : dTable->view(isInbound ? "delivery_id" : "shipment_id", Value(logId))) {
		if (getInt(r, "actual_quantity") > 0) return true;
	}
	return false;
}

void get_order_progress_summary(Database *db, int txnId, bool isInbound,
	int &totalPlanQty, int &totalActQty, bool &hasProgress) {
	totalPlanQty = 0; totalActQty = 0; hasProgress = false;
	if (!db || txnId <= 0) return;

	const char *logTblName = isInbound ? "delivery" : "shipment";
	const char *logDetTblName = isInbound ? "delivery_detail" : "shipment_detail";
	const char *ordDetTblName = isInbound ? "inbound_detail" : "outbound_detail";
	const char *txnFkCol = isInbound ? "inbound_transaction_id" : "outbound_transaction_id";
	const char *logPkCol = isInbound ? "delivery_id" : "shipment_id";
	const char *activeSt = isInbound ? "RECEIVING" : "PICKING";

	const Table *lTable = db->getTable(logTblName);
	const Table *ldTable = db->getTable(logDetTblName);
	if (lTable) {
		for (const auto &l : lTable->view(txnFkCol, Value(txnId))) {
			string st = getValStr(l, "status");
			if (st == "COMPLETED" || st == activeSt) hasProgress = true;
			int lId = getInt(l, logPkCol);
			if (ldTable && lId > 0) {
				for (const auto &ld : ldTable->view(logPkCol, Value(lId))) {
					int act = getInt(ld, "actual_quantity");
					totalActQty += act;
					if (act > 0) hasProgress = true;
				}
			}
		}
	}
	if (const Table *itmTbl = db->getTable(ordDetTblName)) {
		for (const auto &it : itmTbl->view(txnFkCol, Value(txnId))) {
			totalPlanQty += getInt(it, "ordered_quantity");
		}
	}
}

int get_first_shipment_id_for_order(Database *db, const string &outboundCode) {
	if (!db || outboundCode.empty()) return 0;
	const Table *outTable = db->getTable("outbound_transaction");
	const Table *shipTable = db->getTable("shipment");
	if (!outTable || !shipTable) return 0;

	int outId = 0;
	for (const auto &o : outTable->view("outbound_code", Value(outboundCode))) {
		outId = getOutboundTxnId(o);
		break;
	}
	if (outId <= 0) return 0;
	for (const auto &s : shipTable->view("outbound_transaction_id", Value(outId))) {
		return getInt(s, "shipment_id");
	}
	return 0;
}

void get_check_product_ids(Database *db, const string &checkCode, Vector<int> &productIds) {
	productIds.clear();
	if (!db || checkCode.empty()) return;
	int chkId = lookupFirstInt(db, "inventory_check", "check_code", Value(checkCode), "check_id", 0);
	const Table *cqTable = db->getTable("inventory_check_quantity");
	if (chkId <= 0 || !cqTable) return;
	for (const auto &cq : cqTable->view("check_id", Value(chkId))) {
		int pid = getInt(cq, "product_id");
		if (pid > 0) productIds.push_back(pid);
	}
}

void get_candidate_units_for_adjustment(Database *db, int productId, const string &fromStatus,
	const string &toStatus, const string &sourceCheckCode, const Vector<string> &excludeList, Vector<Record> &results) {
	results.clear();
	if (!db || productId <= 0) return;
	const Table *unitTable = db->getTable("unit_inventory");
	if (!unitTable) return;

	HashMap<string, bool> exMap = buildExcludeMap(excludeList);
	bool hasChkFilter = (!sourceCheckCode.empty() && sourceCheckCode.rfind("CHK-", 0) == 0);
	HashMap<string, bool> chkDiscrepancySerials;

	if (hasChkFilter) {
		int chkId = lookupFirstInt(db, "inventory_check", "check_code", Value(sourceCheckCode), "check_id", 0);
		const Table *chkUnitTbl = db->getTable("inventory_check_unit");
		if (chkId > 0 && chkUnitTbl) {
			HashMap<int, int> qIdToPid = buildCheckQtyToProductMap(db->getTable("inventory_check_quantity"), chkId);
			for (const auto &cu : chkUnitTbl->view("check_id", Value(chkId))) {
				int pid = getInt(cu, "product_id");
				if (pid == 0) {
					int qid = getInt(cu, "check_quantity_id");
					if (qIdToPid.has(qid)) pid = qIdToPid[qid];
				}
				string sn = getValStr(cu, "serial");
				if (pid == productId && getValStr(cu, "system_status") == fromStatus &&
				    getValStr(cu, "scanned_status") == toStatus && !sn.empty() && !exMap.has(sn)) {
					for (const auto &uRec : unitTable->view("serial", Value(sn))) {
						if (!getBool(uRec, "is_sold", false) && getInt(uRec, "product_id") == productId && getValStr(uRec, "status") == fromStatus) {
							chkDiscrepancySerials[sn] = true;
						}
						break;
					}
				}
			}
		}
	}

	for (const auto &r : unitTable->view("product_id", Value(productId))) {
		string sn = getValStr(r, "serial");
		string st = getValStr(r, "status");
		bool isSold = getBool(r, "is_sold", false);
		if (isSold || st == "OUT" || exMap.has(sn) || st != fromStatus) continue;

		bool isDiscrepancyCandidate = hasChkFilter && chkDiscrepancySerials.has(sn);
		if (hasChkFilter && !chkDiscrepancySerials.empty() && !isDiscrepancyCandidate) continue;

		Record outRec;
		outRec.set("unit_id", getInt(r, "unit_id"));
		outRec.set("serial", sn);
		outRec.set("status", st);
		outRec.set("is_sold", isSold);
		outRec.set("is_discrepancy", isDiscrepancyCandidate);
		results.push_back(std::move(outRec));
	}
}

void adjustment_units_history_query(Database *db, int adjustId, Vector<Record> &results) {
	results.clear();
	if (!db || adjustId <= 0) return;
	const Table *histTbl = db->getTable("status_history");
	const Table *unitTbl = db->getTable("unit_inventory");
	const Table *prodTbl = db->getTable("product");
	if (!histTbl || !unitTbl || !prodTbl) return;

	for (const auto &r : histTbl->view("transaction", Value(adjustId))) {
		if (getValStr(r, "type") != "ADJUSTMENT") continue;
		int uid = getInt(r, "unit_id");
		const Record *uRec = unitTbl->getRecordById(uid);
		if (!uRec) continue;
		int pid = getInt(*uRec, "product_id");
		const Record *pRec = prodTbl->getRecordById(pid);

		Record eu;
		eu.set("unit_id", uid);
		eu.set("product_id", pid);
		eu.set("product_code", pRec ? getValStr(*pRec, "product_code") : "");
		eu.set("product_name", pRec ? getValStr(*pRec, "product_name") : "");
		eu.set("serial", getValStr(*uRec, "serial"));
		eu.set("from_status", getValStr(r, "old_status"));
		eu.set("to_status", getValStr(r, "curr_status"));
		results.push_back(std::move(eu));
	}
}

int get_first_logistics_id_for_check_source(Database *db, const string &checkCode, bool isInbound) {
	if (!db || checkCode.empty()) return 0;
	const Table *ordTbl = db->getTable(isInbound ? "inbound_transaction" : "outbound_transaction");
	const Table *logTbl = db->getTable(isInbound ? "delivery" : "shipment");
	if (!ordTbl || !logTbl) return 0;

	string fkCol = isInbound ? "inbound_transaction_id" : "outbound_transaction_id";
	string logPk = logTbl->getPrimaryKeyColumn();
	string ordPk = ordTbl->getPrimaryKeyColumn();
	for (const auto &ord : ordTbl->view("source_code", Value(checkCode))) {
		int ordId = getInt(ord, ordPk);
		if (ordId <= 0 && !isInbound) ordId = getOutboundTxnId(ord);
		if (ordId > 0) {
			for (const auto &log : logTbl->view(fkCol, Value(ordId))) return getInt(log, logPk);
		}
	}
	return 0;
}

void get_candidate_units_for_order_dispatch(Database *db, int productId, const string &sourceCheckCode,
	const Vector<string> &excludeList, Vector<Record> &results) {
	results.clear();
	if (!db || productId <= 0) return;
	const Table *unitTable = db->getTable("unit_inventory");
	if (!unitTable) return;

	HashMap<string, bool> exMap = buildExcludeMap(excludeList);
	bool hasChkFilter = (!sourceCheckCode.empty() && sourceCheckCode.rfind("CHK-", 0) == 0);
	HashMap<string, bool> chkMissingSerials;

	if (hasChkFilter) {
		int chkId = lookupFirstInt(db, "inventory_check", "check_code", Value(sourceCheckCode), "check_id", 0);
		const Table *chkUnitTbl = db->getTable("inventory_check_unit");
		if (chkId > 0 && chkUnitTbl) {
			HashMap<int, int> qIdToPid = buildCheckQtyToProductMap(db->getTable("inventory_check_quantity"), chkId);
			for (const auto &cu : chkUnitTbl->view("check_id", Value(chkId))) {
				int pid = getInt(cu, "product_id");
				if (pid == 0) {
					int qid = getInt(cu, "check_quantity_id");
					if (qIdToPid.has(qid)) pid = qIdToPid[qid];
				}
				string sysSt = getValStr(cu, "system_status");
				string scanSt = getValStr(cu, "scanned_status");
				string sn = getValStr(cu, "serial");

				bool isMissing = (!sysSt.empty() && sysSt != "NULL" && sysSt != "OUT") &&
				                 (scanSt.empty() || scanSt == "NULL" || scanSt == "OUT" || scanSt == "MISSING" || scanSt == "UNCHECKED");
				if (isMissing && pid == productId && !sn.empty() && !exMap.has(sn)) {
					for (const auto &uRec : unitTable->view("serial", Value(sn))) {
						if (!getBool(uRec, "is_sold", false) && getInt(uRec, "product_id") == productId && getValStr(uRec, "status") != "OUT") {
							chkMissingSerials[sn] = true;
						}
						break;
					}
				}
			}
		}
	}

	for (const auto &r : unitTable->view("product_id", Value(productId))) {
		string sn = getValStr(r, "serial");
		string st = getValStr(r, "status");
		bool isSold = getBool(r, "is_sold", false);
		if (isSold || st == "OUT" || exMap.has(sn)) continue;

		bool isMissingCandidate = hasChkFilter && chkMissingSerials.has(sn);
		if (hasChkFilter && !chkMissingSerials.empty() && !isMissingCandidate) continue;

		Record outRec;
		outRec.set("unit_id", getInt(r, "unit_id"));
		outRec.set("serial", sn);
		outRec.set("status", st);
		outRec.set("is_sold", isSold);
		outRec.set("is_missing_from_check", isMissingCandidate);
		results.push_back(std::move(outRec));
	}
}

bool get_check_consequential_codes(Database *db, const string &checkCode,
	string &inboundCode, string &outboundCode, string &adjustCode) {
	inboundCode.clear(); outboundCode.clear(); adjustCode.clear();
	if (!db || checkCode.empty()) return false;
	inboundCode = lookupFirstStr(db, "inbound_transaction", "source_code", Value(checkCode), "inbound_code");
	outboundCode = lookupFirstStr(db, "outbound_transaction", "source_code", Value(checkCode), "outbound_code");
	adjustCode = lookupFirstStr(db, "adjustment_movement", "source_code", Value(checkCode), "adjust_code");
	return (!inboundCode.empty() || !outboundCode.empty() || !adjustCode.empty());
}

string find_active_inventory_check_for_products(Database *db, const Vector<int> &productIds, int &outConflictProductId) {
	outConflictProductId = 0;
	if (!db || productIds.empty()) return "";
	const Table *chkTbl = db->getTable("inventory_check");
	const Table *cqTbl = db->getTable("inventory_check_quantity");
	if (!chkTbl || !cqTbl) return "";

	HashMap<int, string> activeChecks;
	const char *openStatuses[] = {"PENDING", "PROCESSING"};
	for (const char *st : openStatuses) {
		for (const auto &r : chkTbl->view("status", Value(string(st)))) {
			int chkId = getInt(r, "check_id", 0);
			if (chkId > 0) activeChecks[chkId] = getValStr(r, "check_code");
		}
	}
	if (activeChecks.empty()) return "";

	HashMap<int, bool> seenPids;
	for (size_t i = 0; i < productIds.size(); ++i) {
		int pid = productIds[i];
		if (pid <= 0 || seenPids.contains(pid)) continue;
		seenPids[pid] = true;
		for (const auto &cq : cqTbl->view("product_id", Value(pid))) {
			int chkId = getInt(cq, "check_id", 0);
			if (activeChecks.contains(chkId)) {
				outConflictProductId = pid;
				return activeChecks[chkId];
			}
		}
	}
	return "";
}

string find_active_inventory_check_for_product(Database *db, int productId) {
	if (productId <= 0) return "";
	Vector<int> pids;
	pids.push_back(productId);
	int conflictPid = 0;
	return find_active_inventory_check_for_products(db, pids, conflictPid);
}

bool get_unit_live_info_by_serial(Database *db, const string &serial, int &outProductId, string &outStatus) {
	outProductId = -1; outStatus.clear();
	if (!db || serial.empty()) return false;
	const Table *unitTbl = db->getTable("unit_inventory");
	if (!unitTbl) return false;
	for (const auto &u : unitTbl->view("serial", Value(serial))) {
		outProductId = getInt(u, "product_id", -1);
		outStatus = getValStr(u, "status");
		return true;
	}
	return false;
}

bool search_products_for_picker(Database *db, const string &keyword, const string &categoryFilter,
	const string &brandFilter, bool onlySold, const Vector<int> &allowedProductIds,
	Vector<Record> &results, bool &outExactHashMatch) {
	results.clear();
	outExactHashMatch = false;
	if (!db) return false;
	const Table *prodTbl = db->getTable("product");
	if (!prodTbl) return false;

	const string key = trimWhitespace(keyword);
	const string cat = trimWhitespace(categoryFilter);
	const string br = trimWhitespace(brandFilter);

	bool hasAllowed = !allowedProductIds.empty();
	HashMap<int, bool> allowedMap;
	for (size_t i = 0; i < allowedProductIds.size(); ++i) allowedMap[allowedProductIds[i]] = true;

	auto passesFilters = [&](const Record &r) -> bool {
		int productId = getInt(r, "product_id", 0);
		if (productId <= 0) return false;
		if (onlySold && !getBool(r, "is_sold", true)) return false;
		if (!cat.empty() && toLowerStr(getValStr(r, "category")) != toLowerStr(cat)) return false;
		if (!br.empty() && toLowerStr(getValStr(r, "brand")) != toLowerStr(br)) return false;
		if (hasAllowed && !allowedMap.contains(productId)) return false;
		return true;
	};

	// Stage 1: O(1) Hash Index exact lookup
	if (!key.empty()) {
		const string keyUpper = toUpperAscii(key);
		auto tryExactCol = [&](const string &colName, const string &lookupVal) -> bool {
			for (const auto &r : prodTbl->view(colName, Value(lookupVal))) {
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

	// Stage 2: HashTree Index narrowing
	TableView source = !cat.empty() ? prodTbl->view("category", Value(cat)) :
	                   (!br.empty() ? prodTbl->view("brand", Value(br)) :
	                   (onlySold ? prodTbl->view("is_sold", Value(true)) : prodTbl->view()));

	// Stage 3: Remaining predicates + multi-token live substring filter
	Vector<string> tokens;
	if (!key.empty()) splitWhitespaceTokens(toLowerStr(key), tokens);
	for (const auto &r : source) {
		if (passesFilters(r) && matchesAllProductTokens(r, tokens)) results.push_back(r);
	}
	return !results.empty();
}

void get_all_category_names(Database *db, Vector<string> &categories) {
	categories.clear();
	const Table *tbl = db ? db->getTable("category") : nullptr;
	if (!tbl) return;
	for (const auto &r : tbl->view()) {
		string name = getValStr(r, "category_name");
		if (!name.empty()) categories.push_back(name);
	}
}

void get_all_brand_names(Database *db, Vector<string> &brands) {
	brands.clear();
	const Table *tbl = db ? db->getTable("brand") : nullptr;
	if (!tbl) return;
	for (const auto &r : tbl->view()) {
		string name = getValStr(r, "brand");
		if (!name.empty()) brands.push_back(name);
	}
}

} // namespace user_query

#ifndef PRODUCT_PICKER_WIDGET_H
#define PRODUCT_PICKER_WIDGET_H

#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QWidget>

#include <functional>

#include "database/Database.h"
#include "database/Record.h"
#include "schema/UserQuery.h"
#include "ui/TableClipboardHelper.h"

/**
 * @brief Reusable catalog picker for OrderDialog (Inbound/Outbound) and AdjustmentMovementCreateDialog.
 * Uses user_query::search_products_for_picker (Hash O(1) exact lookup -> HashTree category/brand/is_sold
 * narrowing -> multi-token live name filter), returning authentic product table Record entries.
 */
class ProductPickerWidget : public QWidget {
public:
    static int recInt(const Record& r, const std::string& col, int def = 0) {
        return (r.has(col) && std::holds_alternative<int>(r.get(col))) ? std::get<int>(r.get(col)) : def;
    }
    static QString recQStr(const Record& r, const std::string& col) {
        return (r.has(col) && std::holds_alternative<std::string>(r.get(col)))
            ? QString::fromStdString(std::get<std::string>(r.get(col))) : QString();
    }
    static bool recBool(const Record& r, const std::string& col, bool def = true) {
        return (r.has(col) && std::holds_alternative<bool>(r.get(col))) ? std::get<bool>(r.get(col)) : def;
    }

    explicit ProductPickerWidget(Database* database, bool onlySoldProducts, QWidget* parent = nullptr)
        : QWidget(parent), db(database), onlySold(onlySoldProducts) {
        setupUI();
        populateFilterCombos();
        refreshCatalog();
    }

    ~ProductPickerWidget() override = default;

    std::function<void(const Record&)> onSelectionChanged;
    std::function<void(const Record&, bool exactHashHit)> onQuickAddRequested;

    void setAllowedProductIds(const Vector<int>& pids) {
        allowedProductIds = pids;
        refreshCatalog();
    }

    void refreshCatalog() {
        if (!db || !catalogTable) return;

        const QString kw = searchInput ? searchInput->text().trimmed() : QString();
        const QString cat = categoryCombo ? categoryCombo->currentData().toString().trimmed() : QString();
        const QString br = brandCombo ? brandCombo->currentData().toString().trimmed() : QString();

        bool exactMatch = false;
        user_query::search_products_for_picker(
            db,
            kw.toStdString(),
            cat.toStdString(),
            br.toStdString(),
            onlySold,
            allowedProductIds,
            items,
            exactMatch
        );

        renderCatalog();
    }

    bool selectProductById(int productId) {
        if (!catalogTable || productId <= 0) return false;
        for (size_t i = 0; i < items.size(); ++i) {
            if (recInt(items[i], "product_id", 0) == productId) {
                catalogTable->selectRow(static_cast<int>(i));
                catalogTable->scrollToItem(catalogTable->item(static_cast<int>(i), 0));
                return true;
            }
        }
        return false;
    }

    bool hasSelection() const {
        if (!catalogTable) return false;
        int row = catalogTable->currentRow();
        return row >= 0 && static_cast<size_t>(row) < items.size();
    }

    Record getSelectedProduct() const {
        if (!hasSelection()) return Record{};
        return items[static_cast<size_t>(catalogTable->currentRow())];
    }

    int rowCount() const {
        return static_cast<int>(items.size());
    }

    void clearSearch(bool keepFocus = false) {
        if (!searchInput) return;
        searchInput->clear();
        if (keepFocus) {
            searchInput->setFocus();
        }
    }

    QLineEdit* getSearchInput() const { return searchInput; }
    QTableWidget* getCatalogTable() const { return catalogTable; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == searchInput && event && event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Down) {
                moveSelection(1);
                return true;
            }
            if (ke->key() == Qt::Key_Up) {
                moveSelection(-1);
                return true;
            }
            if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
                handleEnterKey();
                return true;
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    void setupUI() {
        auto* rootLayout = new QVBoxLayout(this);
        rootLayout->setContentsMargins(0, 0, 0, 0);
        rootLayout->setSpacing(6);

        // Top filter & omnibox row
        auto* topRow = new QHBoxLayout();
        topRow->setContentsMargins(0, 0, 0, 0);
        topRow->setSpacing(8);

        categoryCombo = new QComboBox(this);
        categoryCombo->setMinimumWidth(145);
        categoryCombo->setMinimumHeight(32);
        categoryCombo->setStyleSheet(
            "QComboBox { font-size: 12px; padding: 3px 8px; border: 1px solid #cbd5e1; border-radius: 5px; background: #ffffff; color: #0f172a; }"
            "QComboBox:focus { border: 1px solid #2563eb; }"
        );
        connect(categoryCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
            refreshCatalog();
        });

        brandCombo = new QComboBox(this);
        brandCombo->setMinimumWidth(135);
        brandCombo->setMinimumHeight(32);
        brandCombo->setStyleSheet(
            "QComboBox { font-size: 12px; padding: 3px 8px; border: 1px solid #cbd5e1; border-radius: 5px; background: #ffffff; color: #0f172a; }"
            "QComboBox:focus { border: 1px solid #2563eb; }"
        );
        connect(brandCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
            refreshCatalog();
        });

        searchInput = new QLineEdit(this);
        searchInput->setObjectName("productPickerSearch");
        searchInput->setPlaceholderText("🔍 Tìm theo tên SP, hoặc quét Mã SP / Barcode / SKU...");
        searchInput->setClearButtonEnabled(true);
        searchInput->setMinimumWidth(280);
        searchInput->setMinimumHeight(32);
        searchInput->setStyleSheet(
            "QLineEdit { font-size: 13px; padding: 4px 10px; border: 1.5px solid #94a3b8; border-radius: 5px; background: #ffffff; color: #0f172a; }"
            "QLineEdit:focus { border: 1.5px solid #2563eb; }"
        );
        searchInput->installEventFilter(this);
        connect(searchInput, &QLineEdit::textChanged, this, [this](const QString&) {
            refreshCatalog();
        });

        resultCountLabel = new QLabel("0 SP", this);
        resultCountLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        resultCountLabel->setStyleSheet("font-size: 12px; font-weight: 600; color: #64748b; padding: 0 4px;");

        topRow->addWidget(categoryCombo);
        topRow->addWidget(brandCombo);
        topRow->addWidget(searchInput, 1);
        topRow->addWidget(resultCountLabel);
        rootLayout->addLayout(topRow);

        // Catalog table (Top pane)
        catalogTable = new QTableWidget(this);
        catalogTable->setObjectName("productPickerTable");
        catalogTable->setColumnCount(6);
        catalogTable->setHorizontalHeaderLabels({
            "Tên sản phẩm", "Mã SP", "Danh mục", "Khả dụng", "Bảo hành", "Lỗi/hỏng"
        });
        catalogTable->setAlternatingRowColors(true);
        catalogTable->setSelectionMode(QAbstractItemView::SingleSelection);
        catalogTable->setSelectionBehavior(QAbstractItemView::SelectRows);
        catalogTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
        catalogTable->verticalHeader()->setVisible(false);
        catalogTable->verticalHeader()->setDefaultSectionSize(30);
        catalogTable->horizontalHeader()->setHighlightSections(false);
        catalogTable->horizontalHeader()->setStretchLastSection(false);
        catalogTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        catalogTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
        catalogTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
        catalogTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
        catalogTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Interactive);
        catalogTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Interactive);
        catalogTable->setColumnWidth(1, 185);
        catalogTable->setColumnWidth(2, 100);
        catalogTable->setColumnWidth(3, 88);
        catalogTable->setColumnWidth(4, 88);
        catalogTable->setColumnWidth(5, 88);
        catalogTable->setMinimumHeight(165);
        catalogTable->setStyleSheet(
            "QTableWidget {"
            "  background-color: #ffffff;"
            "  alternate-background-color: #f8fafc;"
            "  border: 1px solid #cbd5e1;"
            "  border-radius: 6px;"
            "  font-size: 12.5px;"
            "  color: #0f172a;"
            "}"
            "QTableWidget::item { padding: 3px 8px; }"
            "QTableWidget::item:selected { background-color: #dbeafe; color: #0f172a; }"
            "QHeaderView::section {"
            "  background-color: #f1f5f9;"
            "  color: #334155;"
            "  font-weight: 600;"
            "  font-size: 12px;"
            "  padding: 6px 8px;"
            "  border: none;"
            "  border-bottom: 1px solid #cbd5e1;"
            "}"
        );
        TableClipboardHelper::setupClipboardForTable(catalogTable);

        connect(catalogTable, &QTableWidget::itemSelectionChanged, this, [this]() {
            if (onSelectionChanged) {
                onSelectionChanged(getSelectedProduct());
            }
        });
        connect(catalogTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
            if (row >= 0 && static_cast<size_t>(row) < items.size() && onQuickAddRequested) {
                onQuickAddRequested(items[static_cast<size_t>(row)], false);
            }
        });

        rootLayout->addWidget(catalogTable, 1);
    }

    void populateFilterCombos() {
        if (!db) return;

        if (categoryCombo) {
            categoryCombo->blockSignals(true);
            categoryCombo->clear();
            categoryCombo->addItem("Danh mục: Tất cả", "");
            Vector<string> cats;
            user_query::get_column_values(db, "category", "category_name", cats);
            for (size_t i = 0; i < cats.size(); ++i) {
                QString c = QString::fromStdString(cats[i]);
                categoryCombo->addItem(c, c);
            }
            categoryCombo->blockSignals(false);
        }

        if (brandCombo) {
            brandCombo->blockSignals(true);
            brandCombo->clear();
            brandCombo->addItem("Hãng: Tất cả", "");
            Vector<string> brands;
            user_query::get_column_values(db, "brand", "brand", brands);
            for (size_t i = 0; i < brands.size(); ++i) {
                QString b = QString::fromStdString(brands[i]);
                brandCombo->addItem(b, b);
            }
            brandCombo->blockSignals(false);
        }
    }

    void renderCatalog() {
        if (!catalogTable) return;

        catalogTable->setUpdatesEnabled(false);
        catalogTable->blockSignals(true);
        catalogTable->setRowCount(static_cast<int>(items.size()));

        QFont nameFont = font();
        nameFont.setWeight(QFont::DemiBold);

        for (int r = 0; r < static_cast<int>(items.size()); ++r) {
            const Record& rec = items[static_cast<size_t>(r)];

            auto* itName = new QTableWidgetItem(recQStr(rec, "product_name"));
            itName->setFont(nameFont);
            itName->setForeground(QColor("#0f172a"));

            auto* itCode = new QTableWidgetItem(recQStr(rec, "product_code"));
            itCode->setForeground(QColor("#1d4ed8"));

            auto* itCat = new QTableWidgetItem(recQStr(rec, "category"));
            itCat->setTextAlignment(Qt::AlignCenter);
            itCat->setForeground(QColor("#475569"));

            auto makeQtyItem = [](int val, const char* activeHex) {
                auto* it = new QTableWidgetItem(QString::number(val));
                it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
                it->setForeground(QColor(val > 0 ? activeHex : "#94a3b8"));
                if (val > 0) {
                    QFont bf = it->font();
                    bf.setBold(true);
                    it->setFont(bf);
                }
                return it;
            };

            catalogTable->setItem(r, 0, itName);
            catalogTable->setItem(r, 1, itCode);
            catalogTable->setItem(r, 2, itCat);
            catalogTable->setItem(r, 3, makeQtyItem(recInt(rec, "available_quantity", 0), "#15803d"));
            catalogTable->setItem(r, 4, makeQtyItem(recInt(rec, "warranty_quantity", 0), "#b45309"));
            catalogTable->setItem(r, 5, makeQtyItem(recInt(rec, "scrapped_quantity", 0), "#dc2626"));
        }

        catalogTable->blockSignals(false);
        catalogTable->setUpdatesEnabled(true);

        if (resultCountLabel) {
            resultCountLabel->setText(QString("%1 SP").arg(items.size()));
        }

        if (!items.empty()) {
            catalogTable->selectRow(0);
        }
        if (onSelectionChanged) {
            onSelectionChanged(getSelectedProduct());
        }
    }

    void moveSelection(int delta) {
        if (!catalogTable || items.empty()) return;
        int cur = catalogTable->currentRow();
        if (cur < 0) cur = 0;
        else cur += delta;
        if (cur < 0) cur = 0;
        if (cur >= static_cast<int>(items.size())) cur = static_cast<int>(items.size()) - 1;
        catalogTable->selectRow(cur);
        if (auto* it = catalogTable->item(cur, 0)) {
            catalogTable->scrollToItem(it);
        }
    }

    void handleEnterKey() {
        if (!db) return;
        const QString kw = searchInput ? searchInput->text().trimmed() : QString();
        const QString cat = categoryCombo ? categoryCombo->currentData().toString().trimmed() : QString();
        const QString br = brandCombo ? brandCombo->currentData().toString().trimmed() : QString();

        // Check O(1) Hash exact lookup first when keyword is non-empty
        if (!kw.isEmpty()) {
            Vector<Record> exactResults;
            bool exactHit = false;
            user_query::search_products_for_picker(
                db,
                kw.toStdString(),
                cat.toStdString(),
                br.toStdString(),
                onlySold,
                allowedProductIds,
                exactResults,
                exactHit
            );
            if (exactHit && !exactResults.empty()) {
                selectProductById(recInt(exactResults[0], "product_id", 0));
                if (onQuickAddRequested) {
                    onQuickAddRequested(exactResults[0], true);
                }
                return;
            }
        }

        if (hasSelection() && onQuickAddRequested) {
            onQuickAddRequested(getSelectedProduct(), false);
        }
    }

    Database* db = nullptr;
    bool onlySold = true;
    Vector<int> allowedProductIds;
    Vector<Record> items;

    QComboBox* categoryCombo = nullptr;
    QComboBox* brandCombo = nullptr;
    QLineEdit* searchInput = nullptr;
    QLabel* resultCountLabel = nullptr;
    QTableWidget* catalogTable = nullptr;
};

#endif // PRODUCT_PICKER_WIDGET_H

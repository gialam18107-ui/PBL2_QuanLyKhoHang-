#include "OrderDialog.h"
#include "CustomerDialog.h"
#include "InventoryCheckDialog.h"
#include "SearchableComboHelper.h"
#include "SearchMatchHelper.h"
#include "TableClipboardHelper.h"
#include "UiLocalization.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QSplitter>
#include <QCompleter>
#include <QMessageBox>
#include <QInputDialog>
#include <QDate>
#include <QRegularExpression>
#include <QScrollBar>
#include <QKeyEvent>
#include <QAbstractItemView>
#include <algorithm>
#include <unordered_set>

#include "schema/UserCreate.h"
#include "schema/UserUpdate.h"
#include "schema/UserQuery.h"
#include "query/Query.h"


#include <QStackedWidget>
#include <QRadioButton>
#include <QButtonGroup>
#include <QStyle>

static QString translateUnitStatus(const QString& st)
{
    return UiLocalization::localizeStatus(st);
}

static QString commonDialogStyleSheet()
{
    return
        "QDialog { background-color: #f8fafc; font-family: 'Segoe UI', sans-serif; }"
        "QGroupBox {"
        "  font-weight: 600;"
        "  font-size: 13px;"
        "  color: #1e293b;"
        "  border: 1px solid #cbd5e1;"
        "  border-radius: 6px;"
        "  margin-top: 8px;"
        "  padding: 10px 10px 8px 10px;"
        "  background-color: #ffffff;"
        "}"
        "QGroupBox::title {"
        "  subcontrol-origin: margin;"
        "  subcontrol-position: top left;"
        "  padding: 0 6px;"
        "  color: #2563eb;"
        "}"
        "QLabel { color: #334155; font-size: 12px; }"
        "QLineEdit, QComboBox, QSpinBox, QDateEdit {"
        "  background-color: #ffffff;"
        "  border: 1px solid #cbd5e1;"
        "  border-radius: 6px;"
        "  padding: 6px 10px;"
        "  font-size: 12px;"
        "  color: #0f172a;"
        "}"
        "QComboBox:disabled { color: #64748b; background-color: #f1f5f9; }"
        "QComboBox QAbstractItemView {"
        "  background-color: #ffffff;"
        "  color: #0f172a;"
        "  border: 1px solid #cbd5e1;"
        "  selection-background-color: #2563eb;"
        "  selection-color: #ffffff;"
        "}"
        "QComboBox QAbstractItemView::item { color: #0f172a; background-color: #ffffff; padding: 5px 10px; }"
        "QComboBox QAbstractItemView::item:hover { background-color: #eff6ff; color: #1e40af; }"
        "QComboBox QAbstractItemView::item:selected { background-color: #2563eb; color: #ffffff; }"
        "QMenu { background-color: #ffffff; color: #0f172a; border: 1px solid #cbd5e1; border-radius: 6px; padding: 4px; }"
        "QMenu::item { color: #0f172a; background-color: transparent; padding: 6px 20px; border-radius: 4px; }"
        "QMenu::item:selected { background-color: #eff6ff; color: #1d4ed8; font-weight: 600; }"
        "QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDateEdit:focus { border: 1.5px solid #2563eb; }"
        "QPushButton#saveBtn {"
        "  background-color: #16a34a;"
        "  color: #ffffff;"
        "  font-weight: 600;"
        "  font-size: 13px;"
        "  padding: 8px 22px;"
        "  border: none;"
        "  border-radius: 6px;"
        "}"
        "QPushButton#saveBtn:hover { background-color: #15803d; }"
        "QPushButton#nextBtn {"
        "  background-color: #2563eb;"
        "  color: #ffffff;"
        "  font-weight: 600;"
        "  font-size: 13px;"
        "  padding: 8px 20px;"
        "  border: none;"
        "  border-radius: 6px;"
        "}"
        "QPushButton#nextBtn:hover { background-color: #1d4ed8; }"
        "QPushButton#prevBtn {"
        "  background-color: #f1f5f9;"
        "  color: #334155;"
        "  font-weight: 600;"
        "  font-size: 13px;"
        "  padding: 8px 18px;"
        "  border: 1px solid #cbd5e1;"
        "  border-radius: 6px;"
        "}"
        "QPushButton#prevBtn:hover { background-color: #e2e8f0; }"
        "QPushButton#cancelBtn {"
        "  background-color: #f1f5f9;"
        "  color: #64748b;"
        "  font-size: 13px;"
        "  padding: 8px 18px;"
        "  border: 1px solid #cbd5e1;"
        "  border-radius: 6px;"
        "}"
        "QPushButton#cancelBtn:hover { background-color: #e2e8f0; color: #0f172a; }"
        "QPushButton#auxBtn {"
        "  background-color: #e0e7ff;"
        "  color: #3730a3;"
        "  font-size: 12px;"
        "  font-weight: 600;"
        "  padding: 6px 12px;"
        "  border: 1px solid #c7d2fe;"
        "  border-radius: 6px;"
        "}"
        "QPushButton#auxBtn:hover { background-color: #c7d2fe; }"
        "QPushButton#stepBtnActive {"
        "  background-color: #2563eb;"
        "  color: #ffffff;"
        "  font-size: 12px;"
        "  font-weight: 700;"
        "  padding: 6px 16px;"
        "  border: 1px solid #1d4ed8;"
        "  border-radius: 16px;"
        "}"
        "QPushButton#stepBtnInactive {"
        "  background-color: #f8fafc;"
        "  color: #64748b;"
        "  font-size: 12px;"
        "  font-weight: 600;"
        "  padding: 6px 16px;"
        "  border: 1px solid #cbd5e1;"
        "  border-radius: 16px;"
        "}"
        "QPushButton#stepBtnInactive:hover { background-color: #e2e8f0; color: #1e293b; }"
        "QRadioButton { font-size: 13px; font-weight: 600; color: #1e293b; spacing: 8px; }"
        "QRadioButton::indicator { width: 16px; height: 16px; }";
}

// ============================================================================
// 1. OrderDialog (Wizard-based Coupled Creation - Rule 4.3, 4.4, 6.3.1)
// ============================================================================

OrderDialog::OrderDialog(HubType type, Database* database, QWidget* parent)
    : QDialog(parent), hubType(type), db(database), auxCustomerCreated(false),
      stepStack(nullptr), step1Btn(nullptr), step2Btn(nullptr), step3Btn(nullptr),
      prevBtn(nullptr), nextBtn(nullptr), saveBtn(nullptr), cancelBtn(nullptr),
      typeCombo(nullptr), customerCombo(nullptr), addCustomerBtn(nullptr),
      orderDateEdit(nullptr), expectedDateEdit(nullptr), noteEdit(nullptr),
      productPicker(nullptr), quantitySpin(nullptr), addItemBtn(nullptr),
      productStockHintLabel(nullptr),
      itemsTable(nullptr), itemsSummaryLabel(nullptr),
      singleBatchRadio(nullptr), multiBatchRadio(nullptr),
      singleBatchContainer(nullptr), singleBatchSummaryLabel(nullptr),
      multiBatchContainer(nullptr), multiBatchTable(nullptr),
      addBatchBtn(nullptr), removeBatchBtn(nullptr),
      multiBatchStatusLabel(nullptr)
{
    setWindowTitle(hubType == HubType::INBOUND
        ? "Tạo Đơn Nhập Kho & Đợt Nhận Hàng"
        : "Tạo Đơn Xuất Kho & Đợt Xuất Hàng");
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint | Qt::WindowMinimizeButtonHint);
    setWindowState(Qt::WindowMaximized);
    if (parent) {
        resize(parent->size());
    } else {
        resize(1120, 740);
    }
    setMinimumSize(960, 620);

    setupUI();
    populateOrderTypes();
    populateCustomers();
    onOrderTypeChanged(typeCombo->currentIndex());
    populateActiveProducts();
    renderLineItems();
    goToStep(0);
}

void OrderDialog::setupUI()
{
    setStyleSheet(commonDialogStyleSheet());

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 10, 10, 10);
    mainLayout->setSpacing(8);

    // 1. Header Title & Description
    auto* titleLbl = new QLabel(
        hubType == HubType::INBOUND
            ? "📥 Tạo Đơn Nhập Kho Kèm Đợt Nhận Hàng"
            : "📤 Tạo Đơn Xuất Kho Kèm Đợt Xuất Hàng",
        this
    );
    titleLbl->setStyleSheet("font-size: 18px; font-weight: 700; color: #0f172a;");

    auto* descLbl = new QLabel(
        hubType == HubType::INBOUND
            ? "Quy trình 3 bước: Thông tin đơn ➔ Chọn mặt hàng ➔ Lập đợt nhận hàng."
            : "Quy trình 3 bước: Thông tin đơn ➔ Chọn mặt hàng (xem tồn khả dụng) ➔ Lập đợt xuất hàng.",
        this
    );
    descLbl->setStyleSheet("font-size: 12px; color: #64748b;");
    mainLayout->addWidget(titleLbl);
    mainLayout->addWidget(descLbl);

    // 2. Stepper Navigation Bar
    auto* stepBarLayout = new QHBoxLayout();
    stepBarLayout->setSpacing(10);

    step1Btn = new QPushButton("1. Thông tin chung", this);
    step1Btn->setCursor(Qt::PointingHandCursor);
    connect(step1Btn, &QPushButton::clicked, [this]() { goToStep(0); });

    step2Btn = new QPushButton("2. Chọn mặt hàng", this);
    step2Btn->setCursor(Qt::PointingHandCursor);
    connect(step2Btn, &QPushButton::clicked, [this]() { goToStep(1); });

    step3Btn = new QPushButton("3. Lịch giao nhận hàng", this);
    step3Btn->setCursor(Qt::PointingHandCursor);
    connect(step3Btn, &QPushButton::clicked, [this]() { goToStep(2); });

    stepBarLayout->addWidget(step1Btn);
    stepBarLayout->addWidget(step2Btn);
    stepBarLayout->addWidget(step3Btn);
    mainLayout->addLayout(stepBarLayout);

    // 3. Multi-page Stack
    stepStack = new QStackedWidget(this);
    stepStack->addWidget(createStep1Widget());
    stepStack->addWidget(createStep2Widget());
    stepStack->addWidget(createStep3Widget());
    mainLayout->addWidget(stepStack, 1);

    // 4. Bottom Action Bar
    auto* btnLayout = new QHBoxLayout();
    btnLayout->setSpacing(10);

    cancelBtn = new QPushButton("Hủy bỏ", this);
    cancelBtn->setObjectName("cancelBtn");
    cancelBtn->setCursor(Qt::PointingHandCursor);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(cancelBtn);

    btnLayout->addStretch();

    prevBtn = new QPushButton("⬅ Quay lại", this);
    prevBtn->setObjectName("prevBtn");
    prevBtn->setCursor(Qt::PointingHandCursor);
    connect(prevBtn, &QPushButton::clicked, [this]() {
        goToStep(stepStack->currentIndex() - 1);
    });
    btnLayout->addWidget(prevBtn);

    nextBtn = new QPushButton("Tiếp theo ➔", this);
    nextBtn->setObjectName("nextBtn");
    nextBtn->setCursor(Qt::PointingHandCursor);
    connect(nextBtn, &QPushButton::clicked, [this]() {
        goToStep(stepStack->currentIndex() + 1);
    });
    btnLayout->addWidget(nextBtn);

    saveBtn = new QPushButton(
        hubType == HubType::INBOUND ? "💾 Xác nhận tạo Đơn Nhập" : "💾 Xác nhận tạo Đơn Xuất",
        this
    );
    saveBtn->setObjectName("saveBtn");
    saveBtn->setCursor(Qt::PointingHandCursor);
    connect(saveBtn, &QPushButton::clicked, [this]() {
        onSaveOrder();
    });
    btnLayout->addWidget(saveBtn);

    mainLayout->addLayout(btnLayout);

    // Ngăn Enter trong các trường nhập (Step 2) tự kích hoạt nút điều hướng bước trước/sau
    for (auto* btn : findChildren<QPushButton*>()) {
        btn->setAutoDefault(false);
        btn->setDefault(false);
    }
}

bool OrderDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (event && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            QLineEdit* spinEdit = quantitySpin ? quantitySpin->findChild<QLineEdit*>() : nullptr;
            bool isStep2Spin = (watched == quantitySpin) || (spinEdit && watched == spinEdit);
            if (isStep2Spin) {
                onAddLineItem();
                return true;
            }
        }
    }
    return QDialog::eventFilter(watched, event);
}

QWidget* OrderDialog::createStep1Widget()
{
    auto* page = new QWidget(this);
    auto* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 4, 0, 0);
    pageLayout->setSpacing(12);

    auto* headerGroup = new QGroupBox("1. Thông tin chung của đơn hàng", page);
    auto* grid = new QGridLayout(headerGroup);
    grid->setContentsMargins(16, 18, 16, 16);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(12);

    typeCombo = new QComboBox(headerGroup);
    connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &OrderDialog::onOrderTypeChanged);
    grid->addWidget(new QLabel("Loại giao dịch (*):", headerGroup), 0, 0);
    grid->addWidget(typeCombo, 0, 1, 1, 3);

    customerLabel = new QLabel(hubType == HubType::INBOUND ? "Đối tác / KH (*):" : "Khách hàng (*):", headerGroup);
    customerCombo = new QComboBox(headerGroup);
    customerCombo->setEditable(true);
    customerCombo->setInsertPolicy(QComboBox::NoInsert);
    if (customerCombo->lineEdit()) {
        customerCombo->lineEdit()->setPlaceholderText("Gõ mã hoặc tên khách hàng/đối tác để tìm...");
        customerCombo->lineEdit()->setClearButtonEnabled(true);
    }

    addCustomerBtn = new QPushButton("➕ Thêm KH mới", headerGroup);
    addCustomerBtn->setObjectName("auxBtn");
    addCustomerBtn->setCursor(Qt::PointingHandCursor);
    connect(addCustomerBtn, &QPushButton::clicked, [this]() {
        onQuickAddCustomer();
    });

    customerContainer = new QWidget(headerGroup);
    auto* custLayout = new QHBoxLayout(customerContainer);
    custLayout->setContentsMargins(0, 0, 0, 0);
    custLayout->setSpacing(8);
    custLayout->addWidget(customerCombo, 1);
    custLayout->addWidget(addCustomerBtn);

    grid->addWidget(customerLabel, 1, 0);
    grid->addWidget(customerContainer, 1, 1, 1, 3);

    sourceCodeLabel = new QLabel("Đợt kiểm kho gốc (*):", headerGroup);
    sourceCodeCombo = new QComboBox(headerGroup);
    sourceCodeCombo->setEditable(true);
    sourceCodeCombo->setInsertPolicy(QComboBox::NoInsert);
    if (sourceCodeCombo->lineEdit()) {
        sourceCodeCombo->lineEdit()->setPlaceholderText("Chọn hoặc nhập mã đợt kiểm kho (CHK-...)...");
        sourceCodeCombo->lineEdit()->setClearButtonEnabled(true);
    }
    if (db) {
        const Table* chkTable = db->getTable("inventory_check");
        if (chkTable) {
            for (const auto& r : chkTable->view()) {
                std::string code = r.has("check_code") && std::holds_alternative<std::string>(r.get("check_code")) ? std::get<std::string>(r.get("check_code")) : "";
                std::string type = r.has("check_type") && std::holds_alternative<std::string>(r.get("check_type")) ? std::get<std::string>(r.get("check_type")) : "";
                std::string status = r.has("status") && std::holds_alternative<std::string>(r.get("status")) ? std::get<std::string>(r.get("status")) : "";
                if (!code.empty()) {
                    QString display = QString("%1 [%2 - %3]")
                        .arg(QString::fromStdString(code),
                             UiLocalization::localizeCheckType(QString::fromStdString(type)),
                             UiLocalization::localizeStatus(QString::fromStdString(status)));
                    sourceCodeCombo->addItem(display, QString::fromStdString(code));
                }
            }
        }
    }
    sourceCodeLabel->setVisible(false);
    sourceCodeCombo->setVisible(false);
    SearchableCombo::configureSearchableCombo(sourceCodeCombo, 10, 420);

    connect(sourceCodeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), [this](int) {
        populateActiveProducts();
    });
    connect(sourceCodeCombo, &QComboBox::currentTextChanged, [this](const QString&) {
        populateActiveProducts();
    });

    viewCheckBtn = new QPushButton("👁️ Xem chi tiết đợt kiểm", headerGroup);
    viewCheckBtn->setStyleSheet("background-color: #f1f5f9; color: #0f172a; border: 1px solid #cbd5e1; font-weight: 600; padding: 4px 12px; border-radius: 4px;");
    viewCheckBtn->setVisible(false);

    auto* srcRow = new QHBoxLayout();
    srcRow->addWidget(sourceCodeCombo, 1);
    srcRow->addWidget(viewCheckBtn);

    grid->addWidget(sourceCodeLabel, 2, 0);
    grid->addLayout(srcRow, 2, 1, 1, 3);

    connect(viewCheckBtn, &QPushButton::clicked, [this]() {
        QString srcCode = sourceCodeCombo ? sourceCodeCombo->currentData().toString().trimmed() : "";
        if (srcCode.isEmpty() && sourceCodeCombo) srcCode = sourceCodeCombo->currentText().trimmed();
        int sep = srcCode.indexOf(" ");
        if (sep > 0) srcCode = srcCode.left(sep).trimmed();
        if (srcCode.isEmpty()) {
            QMessageBox::warning(this, "Chưa chọn đợt kiểm", "Vui lòng chọn hoặc nhập mã đợt kiểm kho (CHK-...) để xem chi tiết.");
            return;
        }
        InventoryCheckInspectDialog::openInspector(db, srcCode, this, [this](int pid, int diffAvail, int diffWarr, int diffScrap) {
            if (productPicker) {
                productPicker->selectProductById(pid);
            }
            int absDiff = std::max({std::abs(diffAvail), std::abs(diffWarr), std::abs(diffScrap)});
            if (absDiff > 0 && quantitySpin) {
                quantitySpin->setValue(absDiff);
            }
        }, hubType == HubType::INBOUND ? "INBOUND" : "OUTBOUND");
    });

    QDate today = QDate::currentDate();
    orderDateEdit = new QDateEdit(today, headerGroup);
    orderDateEdit->setCalendarPopup(true);
    orderDateEdit->setDisplayFormat("yyyy-MM-dd");

    grid->addWidget(new QLabel("Ngày đặt đơn (*):", headerGroup), 3, 0);
    grid->addWidget(orderDateEdit, 3, 1, 1, 3);

    noteEdit = new QLineEdit(headerGroup);
    noteEdit->setPlaceholderText("Nhập ghi chú chứng từ / lý do nhập xuất (không bắt buộc)...");
    grid->addWidget(new QLabel("Ghi chú đơn:", headerGroup), 4, 0);
    grid->addWidget(noteEdit, 4, 1, 1, 3);

    pageLayout->addWidget(headerGroup);

    // Helpful rule banner
    auto* noteBox = new QLabel(
        hubType == HubType::INBOUND
            ? "ℹ️ <b>Lưu ý nhập kho:</b> Đơn nhập kho sẽ được tạo ở trạng thái <code>Chờ xử lý</code>. Đợt nhận hàng đầu tiên sẽ được thiết lập tự động hoặc chia nhiều đợt ở Bước 3."
            : "ℹ️ <b>Lưu ý xuất kho:</b> Đơn xuất kho sẽ được tạo ở trạng thái <code>Chờ xử lý</code>. Hệ thống sẽ hiển thị tồn kho khả dụng và cảnh báo nếu số lượng đặt vượt tồn ở Bước 2.",
        page
    );
    noteBox->setStyleSheet(
        "background-color: #eff6ff; border: 1px solid #bfdbfe; border-left: 4px solid #2563eb; border-radius: 6px; padding: 10px 14px; font-size: 12px; color: #1e40af;"
    );
    noteBox->setWordWrap(true);
    pageLayout->addWidget(noteBox);

    pageLayout->addStretch();
    return page;
}

QWidget* OrderDialog::createStep2Widget()
{
    auto* page = new QWidget(this);
    auto* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 2, 0, 0);
    pageLayout->setSpacing(6);

    auto* sectionHdr = new QLabel("<b>2. Chọn sản phẩm cần thêm vào đơn</b> <span style='color:#64748b; font-weight:normal;'>(Chỉ sản phẩm đang kinh doanh — nhấn Enter hoặc nhấp đúp để thêm nhanh)</span>", page);
    sectionHdr->setStyleSheet("font-size: 13px; color: #2563eb;");
    pageLayout->addWidget(sectionHdr);

    auto* splitter = new QSplitter(Qt::Vertical, page);
    splitter->setChildrenCollapsible(false);

    // Top Pane: Catalog picker + Middle action strip
    auto* topContainer = new QWidget(splitter);
    auto* topLayout = new QVBoxLayout(topContainer);
    topLayout->setContentsMargins(0, 0, 0, 4);
    topLayout->setSpacing(6);

    productPicker = new ProductPickerWidget(db, true, topContainer);
    topLayout->addWidget(productPicker, 1);

    auto* actionBar = new QFrame(topContainer);
    actionBar->setObjectName("orderStep2ActionBar");
    actionBar->setStyleSheet(
        "QFrame#orderStep2ActionBar {"
        "  background-color: #f8fafc;"
        "  border: 1px solid #cbd5e1;"
        "  border-radius: 6px;"
        "}"
        "QFrame#orderStep2ActionBar QLabel { border: none; background: transparent; }"
    );
    auto* actionLayout = new QHBoxLayout(actionBar);
    actionLayout->setContentsMargins(12, 8, 12, 8);
    actionLayout->setSpacing(10);

    productStockHintLabel = new QLabel("Chọn một sản phẩm ở danh sách trên để xem tồn kho và thêm vào đơn.", actionBar);
    productStockHintLabel->setStyleSheet("font-size: 12.5px; color: #475569;");
    productStockHintLabel->setWordWrap(true);
    actionLayout->addWidget(productStockHintLabel, 1);

    auto* qtyLbl = new QLabel("Số lượng đặt (*):", actionBar);
    qtyLbl->setStyleSheet("font-size: 13px; font-weight: 600; color: #334155;");

    quantitySpin = new QSpinBox(actionBar);
    quantitySpin->setRange(1, 99999);
    quantitySpin->setValue(1);
    quantitySpin->setMinimumWidth(95);
    quantitySpin->setMaximumWidth(115);
    quantitySpin->setMinimumHeight(34);
    quantitySpin->setAlignment(Qt::AlignCenter);
    quantitySpin->setStyleSheet("font-size: 13px; font-weight: 600; padding: 2px 6px; border: 1.5px solid #94a3b8; border-radius: 6px;");
    quantitySpin->installEventFilter(this);
    if (auto* spinEdit = quantitySpin->findChild<QLineEdit*>()) {
        spinEdit->installEventFilter(this);
    }

    addItemBtn = new QPushButton("➕ Thêm vào đơn", actionBar);
    addItemBtn->setCursor(Qt::PointingHandCursor);
    addItemBtn->setMinimumHeight(34);
    addItemBtn->setStyleSheet(
        "QPushButton { background-color: #2563eb; color: #ffffff; border: none; border-radius: 6px; padding: 6px 18px; font-size: 13px; font-weight: 600; }"
        "QPushButton:hover { background-color: #1d4ed8; }"
        "QPushButton:pressed { background-color: #1e40af; }"
    );
    connect(addItemBtn, &QPushButton::clicked, [this]() {
        onAddLineItem();
    });

    actionLayout->addWidget(qtyLbl);
    actionLayout->addWidget(quantitySpin);
    actionLayout->addWidget(addItemBtn);
    topLayout->addWidget(actionBar, 0);

    productPicker->onSelectionChanged = [this](const Record& rec) {
        updateProductStockHint(rec);
    };
    productPicker->onQuickAddRequested = [this](const Record&, bool) {
        onAddLineItem();
    };

    // Bottom Pane: Order line items table
    auto* bottomContainer = new QWidget(splitter);
    auto* bottomLayout = new QVBoxLayout(bottomContainer);
    bottomLayout->setContentsMargins(0, 4, 0, 0);
    bottomLayout->setSpacing(6);

    auto* listHdr = new QLabel("📋 <b>Danh sách mặt hàng trong đơn</b>", bottomContainer);
    listHdr->setStyleSheet("font-size: 13px; color: #1e293b;");
    bottomLayout->addWidget(listHdr);

    itemsTable = new QTableWidget(bottomContainer);
    itemsTable->setObjectName("orderItemsTable");
    itemsTable->setColumnCount(5);
    itemsTable->setHorizontalHeaderLabels({
        "Mã sản phẩm", "Tên sản phẩm", "Tồn kho hiện tại", "Số lượng đặt", "Thao tác"
    });
    itemsTable->setAlternatingRowColors(true);
    itemsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    itemsTable->verticalHeader()->setVisible(false);
    itemsTable->verticalHeader()->setDefaultSectionSize(34);
    itemsTable->horizontalHeader()->setStretchLastSection(false);
    itemsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    itemsTable->setColumnWidth(0, 185);
    itemsTable->setColumnWidth(2, 220);
    itemsTable->setColumnWidth(3, 130);
    itemsTable->setColumnWidth(4, 90);
    itemsTable->setStyleSheet(
        "QTableWidget {"
        "  background-color: #ffffff;"
        "  alternate-background-color: #f8fafc;"
        "  border: 1px solid #cbd5e1;"
        "  border-radius: 6px;"
        "  font-size: 13px;"
        "}"
        "QHeaderView::section {"
        "  background-color: #f1f5f9;"
        "  color: #334155;"
        "  font-weight: 600;"
        "  padding: 7px 10px;"
        "  border: none;"
        "  border-bottom: 1px solid #cbd5e1;"
        "}"
    );
    bottomLayout->addWidget(itemsTable, 1);

    itemsSummaryLabel = new QLabel("Tổng cộng: 0 mặt hàng | 0 đơn vị sản phẩm", bottomContainer);
    itemsSummaryLabel->setStyleSheet("font-weight: 600; color: #1d4ed8; font-size: 13px;");
    bottomLayout->addWidget(itemsSummaryLabel);

    splitter->addWidget(topContainer);
    splitter->addWidget(bottomContainer);
    splitter->setStretchFactor(0, 5);
    splitter->setStretchFactor(1, 4);

    pageLayout->addWidget(splitter, 1);

    return page;
}

QWidget* OrderDialog::createStep3Widget()
{
    auto* page = new QWidget(this);
    auto* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 2, 0, 0);
    pageLayout->setSpacing(8);

    auto* sectionHdr = new QLabel(
        hubType == HubType::INBOUND
            ? "<b>3. Kế hoạch đợt nhận hàng</b>"
            : "<b>3. Kế hoạch đợt xuất hàng</b>",
        page
    );
    sectionHdr->setStyleSheet("color: #2563eb; font-size: 13px;");
    pageLayout->addWidget(sectionHdr);

    auto* explainLbl = new QLabel(
        hubType == HubType::INBOUND
            ? "Mỗi đơn hàng bắt buộc phải có ít nhất một đợt nhận hàng. Tổng số lượng các đợt phải khớp số lượng đặt."
            : "Mỗi đơn hàng bắt buộc phải có ít nhất một đợt xuất hàng. Tổng số lượng các đợt phải khớp số lượng đặt.",
        page
    );
    explainLbl->setStyleSheet("color: #64748b; font-size: 12px;");
    pageLayout->addWidget(explainLbl);

    // Radio choice: Single batch vs Multi-batch
    auto* radioLayout = new QHBoxLayout();
    radioLayout->setSpacing(24);

    singleBatchRadio = new QRadioButton(
        hubType == HubType::INBOUND
            ? "⚡ Nhận trọn gói 1 đợt duy nhất (Mặc định)"
            : "⚡ Xuất trọn gói 1 đợt duy nhất (Mặc định)",
        page
    );
    singleBatchRadio->setChecked(true);
    singleBatchRadio->setCursor(Qt::PointingHandCursor);

    multiBatchRadio = new QRadioButton(
        hubType == HubType::INBOUND
            ? "📋 Lập kế hoạch chia làm nhiều đợt nhận hàng"
            : "📋 Lập kế hoạch chia làm nhiều đợt xuất hàng",
        page
    );
    multiBatchRadio->setCursor(Qt::PointingHandCursor);

    radioLayout->addWidget(singleBatchRadio);
    radioLayout->addWidget(multiBatchRadio);
    radioLayout->addStretch();
    pageLayout->addLayout(radioLayout);

    // Container 1: Single Batch
    singleBatchContainer = new QWidget(page);
    auto* sbLayout = new QVBoxLayout(singleBatchContainer);
    sbLayout->setContentsMargins(0, 6, 0, 0);
    sbLayout->setSpacing(8);

    auto* dateRow = new QHBoxLayout();
    dateRow->setSpacing(10);
    dateRow->addWidget(new QLabel(hubType == HubType::INBOUND ? "Ngày dự kiến nhận hàng *:" : "Ngày dự kiến xuất hàng *:", singleBatchContainer));

    expectedDateEdit = new QDateEdit(QDate::currentDate().addDays(2), singleBatchContainer);
    expectedDateEdit->setCalendarPopup(true);
    expectedDateEdit->setDisplayFormat("yyyy-MM-dd");
    dateRow->addWidget(expectedDateEdit);
    dateRow->addStretch();
    sbLayout->addLayout(dateRow);

    singleBatchSummaryLabel = new QLabel(singleBatchContainer);
    singleBatchSummaryLabel->setStyleSheet(
        "background-color: #ecfdf5; border: 1px solid #a7f3d0; border-left: 4px solid #10b981; border-radius: 6px; padding: 10px 14px; font-size: 13px; color: #065f46; font-weight: 500;"
    );
    singleBatchSummaryLabel->setWordWrap(true);
    sbLayout->addWidget(singleBatchSummaryLabel);
    sbLayout->addStretch();

    pageLayout->addWidget(singleBatchContainer);

    // Container 2: Multi-Batch Table
    setupMultiBatchUI(pageLayout);

    connect(singleBatchRadio, &QRadioButton::toggled, [this](bool checked) {
        onToggleMultiBatch(!checked);
    });
    connect(multiBatchRadio, &QRadioButton::toggled, [this](bool checked) {
        onToggleMultiBatch(checked);
    });

    connect(expectedDateEdit, &QDateEdit::dateChanged, [this](const QDate& d) {
        int totalUnits = 0;
        for (const auto& item : lineItems) totalUnits += item.orderedQty;
        singleBatchSummaryLabel->setText(
            QString("📦 Toàn bộ %1 mặt hàng (tổng cộng %2 đơn vị sản phẩm) sẽ được tự động tạo trong %3 đầu tiên (%4) dự kiến vào ngày %5.")
                .arg(lineItems.size())
                .arg(totalUnits)
                .arg(hubType == HubType::INBOUND ? "đợt nhận hàng" : "đợt xuất hàng")
                .arg(hubType == HubType::INBOUND ? "D01" : "S01")
                .arg(d.toString("yyyy-MM-dd"))
        );
    });

    return page;
}

void OrderDialog::goToStep(int stepIndex)
{
    if (stepIndex < 0 || stepIndex > 2) return;
    int current = stepStack->currentIndex();

    if (stepIndex > current) {
        for (int s = current; s < stepIndex; ++s) {
            stepStack->setCurrentIndex(s);
            if (!validateCurrentStep()) {
                updateStepBar();
                return;
            }
        }
    }

    stepStack->setCurrentIndex(stepIndex);

    if (stepIndex == 2) {
        int totalUnits = 0;
        for (const auto& item : lineItems) {
            totalUnits += item.orderedQty;
        }
        singleBatchSummaryLabel->setText(
            QString("📦 Toàn bộ %1 mặt hàng (tổng cộng %2 đơn vị sản phẩm) sẽ được tự động tạo trong %3 đầu tiên (%4) dự kiến vào ngày %5.")
                .arg(lineItems.size())
                .arg(totalUnits)
                .arg(hubType == HubType::INBOUND ? "đợt nhận hàng" : "đợt xuất hàng")
                .arg(hubType == HubType::INBOUND ? "D01" : "S01")
                .arg(expectedDateEdit->date().toString("yyyy-MM-dd"))
        );

        if (multiBatchRadio->isChecked()) {
            renderMultiBatchTable();
        }
    }

    updateStepBar();
}

bool OrderDialog::validateCurrentStep()
{
    int current = stepStack->currentIndex();
    if (current == 0) {
        QString txnType = typeCombo ? typeCombo->currentData().toString() : "";
        bool isAdj = (txnType == "ADJUSTMENT_IN" || txnType == "ADJUSTMENT_OUT");

        if (isAdj) {
            QString srcCode = sourceCodeCombo ? sourceCodeCombo->currentData().toString().trimmed() : "";
            if (srcCode.isEmpty() && sourceCodeCombo) {
                srcCode = sourceCodeCombo->currentText().trimmed();
                int sep = srcCode.indexOf(" ");
                if (sep > 0) srcCode = srcCode.left(sep).trimmed();
            }
            if (srcCode.isEmpty()) {
                QMessageBox::warning(this, "Thiếu đợt kiểm kho gốc",
                    "Đơn điều chỉnh kiểm kê bắt buộc phải gắn với mã đợt kiểm kê gốc.");
                if (sourceCodeCombo) sourceCodeCombo->setFocus();
                return false;
            }
        } else {
            QString custCode;
            int custIdx = customerCombo->currentIndex();
            QString custText = customerCombo->currentText().trimmed();
            if (custIdx >= 0 && customerCombo->itemText(custIdx) == custText) {
                custCode = customerCombo->itemData(custIdx).toString();
            } else if (!custText.isEmpty()) {
                int sepIdx = custText.indexOf(" — ");
                custCode = (sepIdx > 0) ? custText.left(sepIdx).trimmed() : custText;
            }

            if (custCode.isEmpty()) {
                QMessageBox::warning(this, "Thiếu thông tin đối tác/khách hàng",
                    "Vui lòng chọn hoặc tạo mới khách hàng / đối tác cho đơn hàng.");
                customerCombo->setFocus();
                return false;
            }
        }
        return true;
    } else if (current == 1) {
        if (lineItems.empty()) {
            QMessageBox::warning(this, "Đơn hàng trống",
                "Vui lòng thêm ít nhất một mặt hàng vào danh sách đơn hàng trước khi tiếp tục.");
            if (productPicker && productPicker->getSearchInput()) {
                productPicker->getSearchInput()->setFocus();
            }
            return false;
        }
        return true;
    }
    return true;
}

void OrderDialog::updateStepBar()
{
    int cur = stepStack->currentIndex();
    step1Btn->setObjectName(cur == 0 ? "stepBtnActive" : "stepBtnInactive");
    step2Btn->setObjectName(cur == 1 ? "stepBtnActive" : "stepBtnInactive");
    step3Btn->setObjectName(cur == 2 ? "stepBtnActive" : "stepBtnInactive");

    step1Btn->style()->unpolish(step1Btn);
    step1Btn->style()->polish(step1Btn);
    step2Btn->style()->unpolish(step2Btn);
    step2Btn->style()->polish(step2Btn);
    step3Btn->style()->unpolish(step3Btn);
    step3Btn->style()->polish(step3Btn);

    prevBtn->setVisible(cur > 0);
    nextBtn->setVisible(cur < 2);
    saveBtn->setVisible(cur == 2);

    if (cur == 0) {
        nextBtn->setText("Tiếp theo: Chọn mặt hàng ➔");
    } else if (cur == 1) {
        prevBtn->setText("⬅ Quay lại Bước 1");
        nextBtn->setText("Tiếp theo: Lịch giao nhận ➔");
    } else if (cur == 2) {
        prevBtn->setText("⬅ Quay lại: Chọn hàng");
    }
}

void OrderDialog::setupMultiBatchUI(QVBoxLayout* parentLayout)
{
    multiBatchContainer = new QWidget(this);
    auto* mbLayout = new QVBoxLayout(multiBatchContainer);
    mbLayout->setContentsMargins(0, 8, 0, 0);
    mbLayout->setSpacing(8);

    auto* mbHeaderLayout = new QHBoxLayout();
    auto* mbTip = new QLabel("Thiết lập ngày dự kiến và số lượng phân bổ cho từng đợt (tổng SL phân bổ <= tổng SL đặt hàng):", multiBatchContainer);
    mbTip->setStyleSheet("color: #64748b; font-size: 12px;");
    mbHeaderLayout->addWidget(mbTip);
    mbHeaderLayout->addStretch();

    addBatchBtn = new QPushButton("➕ Thêm đợt", multiBatchContainer);
    addBatchBtn->setObjectName("auxBtn");
    addBatchBtn->setCursor(Qt::PointingHandCursor);
    connect(addBatchBtn, &QPushButton::clicked, this, &OrderDialog::onAddScheduleBatch);

    removeBatchBtn = new QPushButton("✖ Xóa đợt cuối", multiBatchContainer);
    removeBatchBtn->setObjectName("cancelBtn");
    removeBatchBtn->setCursor(Qt::PointingHandCursor);
    connect(removeBatchBtn, &QPushButton::clicked, this, &OrderDialog::onRemoveScheduleBatch);

    mbHeaderLayout->addWidget(addBatchBtn);
    mbHeaderLayout->addWidget(removeBatchBtn);
    mbLayout->addLayout(mbHeaderLayout);

    multiBatchTable = new QTableWidget(multiBatchContainer);
    multiBatchTable->setAlternatingRowColors(true);
    multiBatchTable->setStyleSheet(
        "QTableWidget { background-color: #ffffff; alternate-background-color: #f8fafc; border: 1px solid #cbd5e1; border-radius: 6px; font-size: 12px; }"
        "QHeaderView::section { background-color: #f1f5f9; color: #334155; font-weight: 600; padding: 5px 8px; border: none; border-bottom: 1px solid #cbd5e1; }"
    );
    mbLayout->addWidget(multiBatchTable, 1);

    multiBatchStatusLabel = new QLabel(multiBatchContainer);
    multiBatchStatusLabel->setStyleSheet("font-size: 12px; font-weight: 500; color: #0369a1;");
    mbLayout->addWidget(multiBatchStatusLabel);

    multiBatchContainer->hide();
    parentLayout->addWidget(multiBatchContainer, 1);
}

void OrderDialog::onToggleMultiBatch(bool checked)
{
    singleBatchContainer->setVisible(!checked);
    multiBatchContainer->setVisible(checked);

    if (checked && scheduleBatches.empty()) {
        MultiBatchDef b1;
        b1.expectedDate = expectedDateEdit->date().toString("yyyy-MM-dd");
        b1.allocatedQuantities.resize(lineItems.size(), 0);
        for (size_t i = 0; i < lineItems.size(); ++i) {
            b1.allocatedQuantities[i] = (lineItems[i].orderedQty + 1) / 2;
        }
        scheduleBatches.push_back(b1);

        MultiBatchDef b2;
        b2.expectedDate = expectedDateEdit->date().addDays(3).toString("yyyy-MM-dd");
        b2.allocatedQuantities.resize(lineItems.size(), 0);
        for (size_t i = 0; i < lineItems.size(); ++i) {
            b2.allocatedQuantities[i] = lineItems[i].orderedQty - b1.allocatedQuantities[i];
        }
        scheduleBatches.push_back(b2);
    }
    if (checked) {
        renderMultiBatchTable();
    }
}

void OrderDialog::onAddScheduleBatch()
{
    MultiBatchDef b;
    QDate baseDate = expectedDateEdit->date();
    if (!scheduleBatches.empty()) {
        QDate lastD = QDate::fromString(scheduleBatches.back().expectedDate, "yyyy-MM-dd");
        if (lastD.isValid()) baseDate = lastD.addDays(2);
    }
    b.expectedDate = baseDate.toString("yyyy-MM-dd");
    b.allocatedQuantities.resize(lineItems.size(), 0);
    scheduleBatches.push_back(b);
    renderMultiBatchTable();
}

void OrderDialog::onRemoveScheduleBatch()
{
    if (scheduleBatches.size() > 1) {
        scheduleBatches.pop_back();
        renderMultiBatchTable();
    }
}

void OrderDialog::renderMultiBatchTable()
{
    if (!multiBatchContainer->isVisible()) return;

    int cols = 2 + static_cast<int>(lineItems.size());
    multiBatchTable->setColumnCount(cols);

    QStringList headers;
    headers << (hubType == HubType::INBOUND ? "Đợt nhận hàng" : "Đợt xuất hàng") << "Ngày dự kiến (*)";
    for (const auto& li : lineItems) {
        headers << QString("[%1] (Đặt %2)").arg(li.productCode).arg(li.orderedQty);
    }
    multiBatchTable->setHorizontalHeaderLabels(headers);
    multiBatchTable->setRowCount(static_cast<int>(scheduleBatches.size()));

    for (int r = 0; r < static_cast<int>(scheduleBatches.size()); ++r) {
        auto& batch = scheduleBatches[r];
        if (batch.allocatedQuantities.size() != lineItems.size()) {
            batch.allocatedQuantities.resize(lineItems.size(), 0);
        }

        QString bName = (hubType == HubType::INBOUND)
            ? QString("Đợt D%1").arg(r + 1, 2, 10, QChar('0'))
            : QString("Đợt S%1").arg(r + 1, 2, 10, QChar('0'));
        auto* itName = new QTableWidgetItem(bName);
        itName->setFlags(itName->flags() & ~Qt::ItemIsEditable);
        itName->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        multiBatchTable->setItem(r, 0, itName);

        auto* dEdit = new QDateEdit(multiBatchTable);
        dEdit->setCalendarPopup(true);
        dEdit->setDisplayFormat("yyyy-MM-dd");
        QDate dVal = QDate::fromString(batch.expectedDate, "yyyy-MM-dd");
        dEdit->setDate(dVal.isValid() ? dVal : QDate::currentDate());
        dEdit->setMinimumDate(orderDateEdit->date());
        connect(dEdit, &QDateEdit::dateChanged, [this, r](const QDate& d) {
            if (r < static_cast<int>(scheduleBatches.size())) {
                scheduleBatches[r].expectedDate = d.toString("yyyy-MM-dd");
            }
        });
        multiBatchTable->setCellWidget(r, 1, dEdit);

        for (int c = 0; c < static_cast<int>(lineItems.size()); ++c) {
            auto* spin = new QSpinBox(multiBatchTable);
            spin->setRange(0, lineItems[c].orderedQty);
            spin->setValue(batch.allocatedQuantities[c]);
            connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), [this, r, c](int val) {
                if (r < static_cast<int>(scheduleBatches.size()) && c < static_cast<int>(scheduleBatches[r].allocatedQuantities.size())) {
                    scheduleBatches[r].allocatedQuantities[c] = val;
                    // Update status label
                    QString summary = "Tiến độ phân bổ: ";
                    for (size_t i = 0; i < lineItems.size(); ++i) {
                        int totAlloc = 0;
                        for (const auto& b : scheduleBatches) {
                            if (i < b.allocatedQuantities.size()) totAlloc += b.allocatedQuantities[i];
                        }
                        summary += QString("%1: %2/%3 | ").arg(lineItems[i].productCode).arg(totAlloc).arg(lineItems[i].orderedQty);
                    }
                    multiBatchStatusLabel->setText(summary);
                }
            });
            multiBatchTable->setCellWidget(r, 2 + c, spin);
        }
    }
    multiBatchTable->resizeColumnsToContents();
}

void OrderDialog::onOrderTypeChanged(int)
{
    if (!typeCombo) return;
    QString t = typeCombo->currentData().toString();
    bool isAdj = (t == "ADJUSTMENT_IN" || t == "ADJUSTMENT_OUT");

    if (customerLabel) customerLabel->setVisible(!isAdj);
    if (customerContainer) customerContainer->setVisible(!isAdj);
    if (sourceCodeLabel) sourceCodeLabel->setVisible(isAdj);
    if (sourceCodeCombo) sourceCodeCombo->setVisible(isAdj);
    if (viewCheckBtn) viewCheckBtn->setVisible(isAdj);

    populateActiveProducts();
    if (productPicker) {
        updateProductStockHint(productPicker->getSelectedProduct());
    }
}

void OrderDialog::populateOrderTypes()
{
    typeCombo->clear();
    if (hubType == HubType::INBOUND) {
        typeCombo->addItem("Mua mới", "PURCHASING");
        typeCombo->addItem("Khách trả hàng", "CUSTOMER_RETURN");
        typeCombo->addItem("Nhận bảo hành", "WARRANTY_CHECKING");
        typeCombo->addItem("Đổi BH hãng", "WARRANTY_REPLACEMENT");
        typeCombo->addItem("Nhập điều chỉnh", "ADJUSTMENT_IN");
    } else {
        typeCombo->addItem("Bán hàng", "SELLING");
        typeCombo->addItem("Gửi BH hãng", "WARRANTY_RETURN");
        typeCombo->addItem("Đổi BH khách", "WARRANTY_REPLACEMENT_TO_CUSTOMER");
        typeCombo->addItem("Xuất điều chỉnh", "ADJUSTMENT_OUT");
    }
}

void OrderDialog::populateCustomers(const QString& selectCode)
{
    customerCombo->clear();
    if (!db) return;

    Vector<Record> rows;
    user_query::auxiliary_spec_query(db, "customer", rows);

    int targetIdx = -1;
    for (size_t i = 0; i < rows.size(); ++i) {
        const Record& r = rows[i];
        QString code = (r.has("customer_code") && holds_alternative<std::string>(r.get("customer_code")))
            ? QString::fromStdString(get<std::string>(r.get("customer_code"))) : "";
        QString name = (r.has("name") && holds_alternative<std::string>(r.get("name")))
            ? QString::fromStdString(get<std::string>(r.get("name"))) : "";
        QString type = (r.has("type") && holds_alternative<std::string>(r.get("type")))
            ? QString::fromStdString(get<std::string>(r.get("type"))) : "";

        if (code.isEmpty()) continue;
        QString typeTag = (type == "business") ? "Doanh nghiệp" : "Cá nhân";
        if (code == "BS-0000000") typeTag = "Đối tác kiểm kê nội bộ";
        QString label = QString("%1 — %2 (%3)").arg(code, name, typeTag);
        customerCombo->addItem(label, code);
        if (!selectCode.isEmpty() && code == selectCode) {
            targetIdx = customerCombo->count() - 1;
        }
    }

    if (targetIdx >= 0) {
        customerCombo->setCurrentIndex(targetIdx);
    }

    // Configure unified styled dropdown + QCompleter popup AFTER items are inserted
    SearchableCombo::configureSearchableCombo(customerCombo, 10, 420);
}

void OrderDialog::populateActiveProducts()
{
    if (!productPicker || !db) return;

    QString t = typeCombo ? typeCombo->currentData().toString() : "";
    bool isAdj = (t == "ADJUSTMENT_IN" || t == "ADJUSTMENT_OUT");
    Vector<int> allowedPids;

    if (isAdj && sourceCodeCombo) {
        QString srcCode = sourceCodeCombo->currentData().toString().trimmed();
        if (srcCode.isEmpty()) {
            srcCode = sourceCodeCombo->currentText().trimmed();
            int sep = srcCode.indexOf(" ");
            if (sep > 0) srcCode = srcCode.left(sep).trimmed();
        }
        if (!srcCode.isEmpty()) {
            user_query::get_check_product_ids(db, srcCode.toStdString(), allowedPids);
        }
    }

    productPicker->setAllowedProductIds(allowedPids);
    updateProductStockHint(productPicker->getSelectedProduct());
}

void OrderDialog::updateProductStockHint(const Record& productRec)
{
    if (!productStockHintLabel) return;
    if (ProductPickerWidget::recInt(productRec, "product_id", 0) <= 0) {
        productStockHintLabel->setText("Chọn một sản phẩm ở danh sách trên để xem tồn kho và thêm vào đơn.");
        productStockHintLabel->setStyleSheet("font-size: 12.5px; color: #64748b;");
        return;
    }

    const int avail = ProductPickerWidget::recInt(productRec, "available_quantity", 0);
    const int wrt = ProductPickerWidget::recInt(productRec, "warranty_quantity", 0);
    const int scr = ProductPickerWidget::recInt(productRec, "scrapped_quantity", 0);
    const QString nameHtml = QString("<b>%1</b>").arg(ProductPickerWidget::recQStr(productRec, "product_name"));

    QString txnType = typeCombo ? typeCombo->currentData().toString() : "";
    bool isAdjOut = (txnType == "ADJUSTMENT_OUT" || txnType == "ADJ");
    bool isWrtReturn = (txnType == "WARRANTY_RETURN" || txnType == "WRT");

    if (hubType == HubType::OUTBOUND) {
        if (isAdjOut) {
            int totalStock = avail + wrt + scr;
            if (totalStock <= 0) {
                productStockHintLabel->setText(QString("%1  —  ⚠️ Hết tồn để điều chỉnh giảm (KD: 0 | BH: 0 | Lỗi: 0)").arg(nameHtml));
                productStockHintLabel->setStyleSheet("font-size: 12.5px; color: #dc2626;");
            } else {
                productStockHintLabel->setText(
                    QString("%1  —  Tổng tồn: <b>%2</b> (KD: %3 | BH: %4 | Lỗi: %5)")
                        .arg(nameHtml).arg(totalStock).arg(avail).arg(wrt).arg(scr)
                );
                productStockHintLabel->setStyleSheet("font-size: 12.5px; color: #15803d;");
            }
        } else if (isWrtReturn) {
            int wrtStock = wrt + scr;
            if (wrtStock <= 0) {
                productStockHintLabel->setText(QString("%1  —  ⚠️ Hết hàng BH/Lỗi (KD: %2)").arg(nameHtml).arg(avail));
                productStockHintLabel->setStyleSheet("font-size: 12.5px; color: #dc2626;");
            } else {
                productStockHintLabel->setText(
                    QString("%1  —  BH: <b>%2</b> | Lỗi: <b>%3</b> | KD: %4").arg(nameHtml).arg(wrt).arg(scr).arg(avail)
                );
                productStockHintLabel->setStyleSheet("font-size: 12.5px; color: #1e40af;");
            }
        } else {
            if (avail <= 0) {
                productStockHintLabel->setText(QString("%1  —  ⚠️ Hết hàng khả dụng (BH: %2 | Lỗi: %3)").arg(nameHtml).arg(wrt).arg(scr));
                productStockHintLabel->setStyleSheet("font-size: 12.5px; color: #dc2626;");
            } else {
                productStockHintLabel->setText(
                    QString("%1  —  KD: <b>%2</b> | BH: %3 | Lỗi: %4").arg(nameHtml).arg(avail).arg(wrt).arg(scr)
                );
                productStockHintLabel->setStyleSheet("font-size: 12.5px; color: #1e40af;");
            }
        }
    } else {
        productStockHintLabel->setText(
            QString("%1  —  Tồn hiện tại: KD: <b>%2</b> | BH: %3 | Lỗi: %4").arg(nameHtml).arg(avail).arg(wrt).arg(scr)
        );
        productStockHintLabel->setStyleSheet("font-size: 12.5px; color: #1e40af;");
    }
}

void OrderDialog::onQuickAddCustomer()
{
    CustomerDialog::CustomerKind defaultKind = (hubType == HubType::INBOUND)
        ? CustomerDialog::CustomerKind::BUSINESS
        : CustomerDialog::CustomerKind::INDIVIDUAL;

    CustomerDialog dlg(db, defaultKind, true, this);
    if (dlg.exec() == QDialog::Accepted) {
        auxCustomerCreated = true;
        populateCustomers(dlg.getCreatedCustomerCode());
    }
}

void OrderDialog::onAddLineItem()
{
    if (!db || !productPicker) return;

    if (!productPicker->hasSelection()) {
        QString kw = productPicker->getSearchInput() ? productPicker->getSearchInput()->text().trimmed() : QString();
        if (!kw.isEmpty()) {
            bool isSoldOut = false;
            int matchedPid = user_query::search_single_product(db, kw.toStdString(), isSoldOut);
            if (matchedPid > 0 && isSoldOut) {
                QMessageBox::warning(this, "Sản phẩm ngừng kinh doanh",
                    QString("Sản phẩm '%1' đã ngừng kinh doanh, không thể thêm vào đơn.").arg(kw));
                return;
            }
        }
        QMessageBox::warning(this, "Chưa chọn sản phẩm",
            "Vui lòng chọn một sản phẩm đang kinh doanh trong danh sách để thêm vào đơn.");
        return;
    }

    const Record rec = productPicker->getSelectedProduct();
    int pid = ProductPickerWidget::recInt(rec, "product_id", 0);
    int addQty = quantitySpin->value();
    if (pid <= 0 || addQty <= 0) return;

    QString pCode = ProductPickerWidget::recQStr(rec, "product_code");
    if (!ProductPickerWidget::recBool(rec, "is_sold", true)) {
        QMessageBox::warning(this, "Sản phẩm ngừng kinh doanh",
            QString("Sản phẩm [%1] đã ngừng kinh doanh, không thể thêm vào đơn.").arg(pCode));
        return;
    }

    QString pName = ProductPickerWidget::recQStr(rec, "product_name");
    int avail = ProductPickerWidget::recInt(rec, "available_quantity", 0);
    int wrt = ProductPickerWidget::recInt(rec, "warranty_quantity", 0);
    int scr = ProductPickerWidget::recInt(rec, "scrapped_quantity", 0);

    int existingIdx = -1;
    for (size_t i = 0; i < lineItems.size(); ++i) {
        if (lineItems[i].productId == pid) {
            existingIdx = static_cast<int>(i);
            break;
        }
    }

    int newTotalQty = addQty + (existingIdx >= 0 ? lineItems[existingIdx].orderedQty : 0);

    // Rule 4.3: Outbound order quantity is permitted to exceed current stock (backorders / pre-orders).
    // Physical availability is enforced when attaching serials in shipments.

    if (existingIdx >= 0) {
        lineItems[existingIdx].orderedQty = newTotalQty;
    } else {
        lineItems.push_back(OrderLineItem{pid, pCode, pName, avail, wrt, scr, addQty});
    }

    if (hubType == HubType::OUTBOUND) {
        QString curType = typeCombo ? typeCombo->currentData().toString() : "";
        int eligibleStock = avail;
        if (curType == "WARRANTY_RETURN") eligibleStock = wrt + scr;
        else if (curType == "WARRANTY_REPLACEMENT_TO_CUSTOMER") eligibleStock = avail + wrt;
        else if (curType == "ADJUSTMENT_OUT") eligibleStock = avail + wrt + scr;

        if (newTotalQty > eligibleStock) {
            QMessageBox::warning(this, "Cảnh báo vượt tồn kho",
                QString("⚠️ Cảnh báo: [%1] đặt xuất %2 vượt quá tồn kho khả dụng (%3).\n"
                        "Hệ thống vẫn ghi nhận đơn hàng theo yêu cầu, nhưng khi xuất kho thực tế cần có đủ hàng.")
                    .arg(pCode).arg(newTotalQty).arg(eligibleStock));
        }
    }

    quantitySpin->setValue(1);
    renderLineItems();
    renderMultiBatchTable();
    if (productPicker->getSearchInput() && !productPicker->getSearchInput()->text().isEmpty()) {
        productPicker->clearSearch(true);
    }
}

void OrderDialog::removeLineItem(int row)
{
    if (row < 0 || row >= static_cast<int>(lineItems.size())) return;
    lineItems.erase(lineItems.begin() + row);
    renderLineItems();
    renderMultiBatchTable();
}

void OrderDialog::renderLineItems()
{
    itemsTable->setRowCount(static_cast<int>(lineItems.size()));
    int totalUnits = 0;

    for (int r = 0; r < static_cast<int>(lineItems.size()); ++r) {
        const auto& item = lineItems[r];
        totalUnits += item.orderedQty;

        auto* itCode = new QTableWidgetItem(item.productCode);
        auto* itName = new QTableWidgetItem(item.productName);
        auto* itStock = new QTableWidgetItem(
            QString("KD: %1 | BH: %2 | Lỗi/hỏng: %3").arg(item.availQty).arg(item.warrantyQty).arg(item.scrappedQty)
        );
        QString qtyStr = QString::number(item.orderedQty);

        QString curType = typeCombo ? typeCombo->currentData().toString() : "";
        int eligibleStock = item.availQty;
        if (curType == "WARRANTY_RETURN") eligibleStock = item.warrantyQty + item.scrappedQty;
        else if (curType == "WARRANTY_REPLACEMENT_TO_CUSTOMER") eligibleStock = item.availQty + item.warrantyQty;
        else if (curType == "ADJUSTMENT_OUT") eligibleStock = item.availQty + item.warrantyQty + item.scrappedQty;

        bool isOverStock = (hubType == HubType::OUTBOUND && item.orderedQty > eligibleStock);
        if (isOverStock) {
            qtyStr += QString(" ⚠️ (Vượt tồn: %1 > %2)").arg(item.orderedQty).arg(eligibleStock);
        }

        auto* itQty = new QTableWidgetItem(qtyStr);
        itQty->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        itQty->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        if (isOverStock) {
            itQty->setForeground(QColor("#dc2626"));
            itQty->setToolTip(QString("Cảnh báo: Số lượng đặt xuất (%1) vượt quá tồn kho cho phép (%2)!").arg(item.orderedQty).arg(eligibleStock));
        }

        itemsTable->setItem(r, 0, itCode);
        itemsTable->setItem(r, 1, itName);
        itemsTable->setItem(r, 2, itStock);
        itemsTable->setItem(r, 3, itQty);

        auto* delBtn = new QPushButton("✖ Xóa", itemsTable);
        delBtn->setCursor(Qt::PointingHandCursor);
        delBtn->setStyleSheet(
            "QPushButton {"
            "  background-color: #fef2f2;"
            "  color: #dc2626;"
            "  border: 1px solid #fca5a5;"
            "  border-radius: 4px;"
            "  padding: 2px 6px;"
            "  font-size: 11px;"
            "  font-weight: 600;"
            "}"
            "QPushButton:hover { background-color: #fee2e2; }"
        );
        connect(delBtn, &QPushButton::clicked, [this, r]() {
            removeLineItem(r);
        });
        itemsTable->setCellWidget(r, 4, delBtn);
    }

    itemsSummaryLabel->setText(
        QString("Tổng cộng: %1 mặt hàng | %2 đơn vị sản phẩm").arg(lineItems.size()).arg(totalUnits)
    );
}

void OrderDialog::onSaveOrder()
{
    if (!db) return;

    QString txnType = typeCombo->currentData().toString();
    bool isAdj = (txnType == "ADJUSTMENT_IN" || txnType == "ADJUSTMENT_OUT");
    QString custCode = "";
    QString sourceCode = "";

    if (isAdj) {
        if (sourceCodeCombo) {
            sourceCode = sourceCodeCombo->currentData().toString().trimmed();
            if (sourceCode.isEmpty()) {
                sourceCode = sourceCodeCombo->currentText().trimmed();
                int sep = sourceCode.indexOf(" ");
                if (sep > 0) sourceCode = sourceCode.left(sep).trimmed();
            }
        }
        if (sourceCode.isEmpty()) {
            QMessageBox::critical(this, "Thiếu đợt kiểm kho gốc", "Đơn điều chỉnh kiểm kê bắt buộc phải có mã đợt kiểm kho gốc.");
            goToStep(0);
            if (sourceCodeCombo) sourceCodeCombo->setFocus();
            return;
        }
    } else {
        int custIdx = customerCombo->currentIndex();
        QString custText = customerCombo->currentText().trimmed();
        if (custIdx >= 0 && customerCombo->itemText(custIdx) == custText) {
            custCode = customerCombo->itemData(custIdx).toString();
        } else if (!custText.isEmpty()) {
            int sepIdx = custText.indexOf(" — ");
            custCode = (sepIdx > 0) ? custText.left(sepIdx).trimmed() : custText;
        }

        if (custCode.isEmpty()) {
            QMessageBox::critical(this, "Thiếu thông tin đối tác/khách hàng", "Vui lòng chọn hoặc tạo mới khách hàng / đối tác cho đơn hàng.");
            goToStep(0);
            customerCombo->setFocus();
            return;
        }
    }

    if (lineItems.empty()) {
        QMessageBox::critical(this, "Đơn hàng trống", "Vui lòng thêm ít nhất một mặt hàng vào danh sách đơn hàng.");
        goToStep(1);
        if (productPicker && productPicker->getSearchInput()) {
            productPicker->getSearchInput()->setFocus();
        }
        return;
    }

    if (hubType == HubType::OUTBOUND) {
        QStringList overWarnings;
        for (const auto& item : lineItems) {
            int eligibleStock = item.availQty;
            if (txnType == "WARRANTY_RETURN") eligibleStock = item.warrantyQty + item.scrappedQty;
            else if (txnType == "WARRANTY_REPLACEMENT_TO_CUSTOMER") eligibleStock = item.availQty + item.warrantyQty;
            else if (txnType == "ADJUSTMENT_OUT") eligibleStock = item.availQty + item.warrantyQty + item.scrappedQty;

            if (item.orderedQty > eligibleStock) {
                overWarnings.append(QString("• <b>[%1] %2</b>: Đặt xuất %3 > Tồn kho cho phép %4")
                    .arg(item.productCode, item.productName)
                    .arg(item.orderedQty).arg(eligibleStock));
            }
        }
        if (!overWarnings.isEmpty()) {
            auto ans = QMessageBox::warning(
                this, "Cảnh báo vượt tồn kho",
                QString("<b>CẢNH BÁO:</b> Có sản phẩm trong đơn xuất lớn hơn tồn kho cho phép trong kho:<br><br>%1<br><br>"
                        "Bạn có chắc chắn vẫn muốn tiếp tục lưu đơn xuất này không?")
                    .arg(overWarnings.join("<br>")),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes
            );
            if (ans != QMessageBox::Yes) return;
        }
    }

    QString orderDate = orderDateEdit->date().toString("yyyy-MM-dd");
    QString note = noteEdit->text().trimmed();

    Vector<Pair<int, int>> items;
    for (const auto& li : lineItems) {
        items.push_back(Pair<int, int>(li.productId, li.orderedQty));
    }

    OperationResult res;

    // Check if user selected multi-batch scheduling (Rule 4.3)
    if (multiBatchRadio && multiBatchRadio->isChecked()) {
        if (scheduleBatches.empty()) {
            QMessageBox::warning(this,
                hubType == HubType::INBOUND ? "Chưa thiết lập đợt nhận hàng" : "Chưa thiết lập đợt xuất hàng",
                hubType == HubType::INBOUND ? "Vui lòng thêm ít nhất một đợt nhận hàng trong lịch trình phân bổ."
                                            : "Vui lòng thêm ít nhất một đợt xuất hàng trong lịch trình phân bổ.");
            return;
        }

        Vector<user_create::LogisticsBatchInput> batchInputs;
        for (size_t b = 0; b < scheduleBatches.size(); ++b) {
            const auto& def = scheduleBatches[b];
            if (def.expectedDate.isEmpty() || def.expectedDate < orderDate) {
                QMessageBox::critical(this, "Lỗi ngày giao nhận",
                    QString("Ngày dự kiến của Đợt %1 (%2) không được sớm hơn ngày đặt đơn (%3).").arg(b + 1).arg(def.expectedDate, orderDate));
                return;
            }

            user_create::LogisticsBatchInput bi;
            bi.expectedDate = def.expectedDate.toStdString();
            for (size_t i = 0; i < lineItems.size(); ++i) {
                int q = (i < def.allocatedQuantities.size()) ? def.allocatedQuantities[i] : 0;
                if (q > 0) {
                    bi.items.push_back(Pair<int, int>(lineItems[i].productId, q));
                }
            }
            if (bi.items.empty()) {
                QMessageBox::warning(this,
                    hubType == HubType::INBOUND ? "Đợt nhận hàng rỗng" : "Đợt xuất hàng rỗng",
                    QString("Đợt %1 chưa được phân bổ số lượng cho bất kỳ mặt hàng nào.").arg(b + 1));
                return;
            }
            batchInputs.push_back(bi);
        }

        // Validate sum of allocated quantities == ordered_quantity (Rule 4.3)
        for (size_t i = 0; i < lineItems.size(); ++i) {
            int totAlloc = 0;
            for (const auto& b : scheduleBatches) {
                if (i < b.allocatedQuantities.size()) totAlloc += b.allocatedQuantities[i];
            }
            if (totAlloc != lineItems[i].orderedQty) {
                QMessageBox::critical(this, "Số lượng phân bổ không khớp",
                    QString("Tổng số lượng của các đợt %1 (%2) phải bằng đúng số lượng đặt của đơn hàng (%3) cho sản phẩm [%4].")
                        .arg(hubType == HubType::INBOUND ? "nhận hàng" : "xuất hàng")
                        .arg(totAlloc).arg(lineItems[i].orderedQty).arg(lineItems[i].productCode));
                return;
            }
        }

        res = (hubType == HubType::INBOUND)
            ? user_create::createInboundOrderWithDeliveries(db, txnType.toStdString(), custCode.toStdString(), items, batchInputs, orderDate.toStdString(), note.toStdString(), sourceCode.toStdString())
            : user_create::createOutboundOrderWithShipments(db, txnType.toStdString(), custCode.toStdString(), items, batchInputs, orderDate.toStdString(), note.toStdString(), sourceCode.toStdString());
    } else {
        QString expectedDate = expectedDateEdit->date().toString("yyyy-MM-dd");
        if (expectedDate < orderDate) {
            QMessageBox::critical(this, "Lỗi thứ tự thời gian",
                QString("Ngày dự kiến (%1) không được sớm hơn ngày đặt đơn (%2)!").arg(expectedDate, orderDate));
            expectedDateEdit->setFocus();
            return;
        }

        res = (hubType == HubType::INBOUND)
            ? user_create::createInboundOrder(db, txnType.toStdString(), custCode.toStdString(), items, orderDate.toStdString(), expectedDate.toStdString(), note.toStdString(), sourceCode.toStdString())
            : user_create::createOutboundOrder(db, txnType.toStdString(), custCode.toStdString(), items, orderDate.toStdString(), expectedDate.toStdString(), note.toStdString(), sourceCode.toStdString());
    }

    if (!res.success) {
        QMessageBox::critical(this, "Không thể tạo đơn hàng", QString::fromStdString(res.message));
        return;
    }

    size_t pos = res.message.rfind(": ");
    if (pos != std::string::npos) {
        createdOrderCode = QString::fromStdString(res.message.substr(pos + 2)).trimmed();
    }
    if (createdOrderCode.isEmpty() && db && res.affectedCount > 0) {
        const Table* tbl = db->getTable(hubType == HubType::INBOUND ? "inbound_transaction" : "outbound_transaction");
        if (tbl) {
            const Record* r = tbl->getRecordById(res.affectedCount);
            if (r) {
                std::string col = (hubType == HubType::INBOUND) ? "inbound_code" : "outbound_code";
                if (r->has(col) && holds_alternative<std::string>(r->get(col))) {
                    createdOrderCode = QString::fromStdString(get<std::string>(r->get(col)));
                }
            }
        }
    }

    QMessageBox::information(this, "Thành công", QString::fromStdString(res.message));
    accept();
}


// ============================================================================
// 2. TransactionStatusDialog (Update Order Status - Rule 5.3)
// ============================================================================

TransactionStatusDialog::TransactionStatusDialog(
    HubType type,
    Database* database,
    int transactionId,
    const QString& orderCode,
    const QString& customerCode,
    const QString& orderDate,
    const QString& currentStatus,
    QWidget* parent)
    : QDialog(parent), hubType(type), db(database), txnId(transactionId),
      orderCodeStr(orderCode), initialStatus(currentStatus.trimmed()), statusCombo(nullptr)
{
    setWindowTitle("Cập Nhật Trạng Thái Đơn Hàng");
    setMinimumWidth(500);
    setStyleSheet(commonDialogStyleSheet());

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(18, 16, 18, 16);
    mainLayout->setSpacing(12);

    auto* titleLbl = new QLabel(
        hubType == HubType::INBOUND ? "✏️ Cập Nhật Trạng Thái Đơn Nhập Kho" : "✏️ Cập Nhật Trạng Thái Đơn Xuất Kho",
        this
    );
    titleLbl->setStyleSheet("font-size: 16px; font-weight: 700; color: #0f172a;");
    mainLayout->addWidget(titleLbl);

    auto* infoGroup = new QGroupBox("Thông tin đơn hàng (Chỉ cho phép cập nhật trạng thái)", this);
    auto* grid = new QGridLayout(infoGroup);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(8);

    auto makeReadOnlyVal = [infoGroup](const QString& txt) {
        auto* lbl = new QLabel(txt.isEmpty() ? "-" : txt, infoGroup);
        lbl->setStyleSheet("font-weight: 600; color: #0f172a; font-size: 13px;");
        return lbl;
    };

    grid->addWidget(new QLabel("Mã đơn hàng:", infoGroup), 0, 0);
    grid->addWidget(makeReadOnlyVal(orderCode), 0, 1);

    grid->addWidget(new QLabel("Mã đối tác / KH:", infoGroup), 1, 0);
    grid->addWidget(makeReadOnlyVal(customerCode), 1, 1);

    grid->addWidget(new QLabel("Ngày đặt đơn:", infoGroup), 2, 0);
    grid->addWidget(makeReadOnlyVal(orderDate), 2, 1);

    statusCombo = new QComboBox(infoGroup);
    statusCombo->setMinimumHeight(34);
    statusCombo->setStyleSheet(
        "QComboBox { font-size: 13px; font-weight: 600; padding: 2px 8px; background-color: #ffffff; color: #0f172a; border: 1.5px solid #94a3b8; border-radius: 6px; }"
        "QComboBox QAbstractItemView { background-color: #ffffff; color: #0f172a; selection-background-color: #2563eb; selection-color: #ffffff; }"
        "QComboBox QAbstractItemView::item { color: #0f172a; background-color: #ffffff; padding: 5px 10px; }"
        "QComboBox QAbstractItemView::item:hover { background-color: #eff6ff; color: #1e40af; }"
        "QComboBox QAbstractItemView::item:selected { background-color: #2563eb; color: #ffffff; }"
    );
    std::string statusTbl = (hubType == HubType::INBOUND) ? "inbound_status" : "outbound_status";
    QStringList statuses;

    const Table* tTable = db ? db->getTable(hubType == HubType::INBOUND ? "inbound_transaction" : "outbound_transaction") : nullptr;
    const Record* tRec = tTable ? tTable->getRecordById(txnId) : nullptr;
    std::string oType = (tRec && tRec->has("type") && std::holds_alternative<std::string>(tRec->get("type")))
                      ? std::get<std::string>(tRec->get("type")) : "";
    bool isAdj = (oType == "ADJUSTMENT_IN" || oType == "ADJUSTMENT_OUT" || oType == "ADJ");

    bool hasProgress = false;
    totalActQty = 0;
    totalPlanQty = 0;

    if (db) {
        user_query::get_order_progress_summary(db, txnId, hubType == HubType::INBOUND, totalPlanQty, totalActQty, hasProgress);
    }

    int openBatchCount = 0;
    if (db) {
        if (hubType == HubType::INBOUND) {
            const Table* dTbl = db->getTable("delivery");
            if (dTbl) {
                for (const auto& d : dTbl->view("inbound_transaction_id", Value(txnId))) {
                    std::string dSt = d.has("status") && std::holds_alternative<std::string>(d.get("status"))
                                    ? std::get<std::string>(d.get("status")) : "";
                    if (dSt != "COMPLETED" && dSt != "DELIVERED" && dSt != "CANCELLED") {
                        openBatchCount++;
                    }
                }
            }
        } else {
            const Table* sTbl = db->getTable("shipment");
            if (sTbl) {
                for (const auto& s : sTbl->view("outbound_transaction_id", Value(txnId))) {
                    std::string sSt = s.has("status") && std::holds_alternative<std::string>(s.get("status"))
                                    ? std::get<std::string>(s.get("status")) : "";
                    if (sSt != "COMPLETED" && sSt != "SHIPPED" && sSt != "CANCELLED") {
                        openBatchCount++;
                    }
                }
            }
        }
    }

    if (initialStatus == "PENDING") {
        if (!hasProgress) {
            statuses = {"PENDING", "PROCESSING", "CANCELLED"};
        } else {
            statuses = {"PENDING", "PROCESSING"};
        }
    } else if (initialStatus == "PROCESSING") {
        if (openBatchCount > 0) {
            statuses = {"PROCESSING"};
        } else {
            statuses = {"PROCESSING", "COMPLETED"};
        }
    } else {
        statuses = {initialStatus};
    }

    statusCombo->setMinimumWidth(160);
    for (const QString& st : statuses) {
        statusCombo->addItem(UiLocalization::localizeStatus(st), st);
    }
    int curIdx = statusCombo->findData(initialStatus);
    if (curIdx >= 0) {
        statusCombo->setCurrentIndex(curIdx);
    } else if (!initialStatus.isEmpty()) {
        statusCombo->addItem(UiLocalization::localizeStatus(initialStatus), initialStatus);
        statusCombo->setCurrentIndex(statusCombo->count() - 1);
    }

    grid->addWidget(new QLabel("Trạng thái mới (*):", infoGroup), 3, 0);
    grid->addWidget(statusCombo, 3, 1);

    mainLayout->addWidget(infoGroup);

    QString tipText;
    QString batchWord = (hubType == HubType::INBOUND) ? "đợt nhận hàng" : "đợt xuất hàng";
    QString actionVerb = (hubType == HubType::INBOUND) ? "nhận hàng" : "xuất hàng";
    if (initialStatus == "PENDING") {
        if (!hasProgress) {
            tipText = isAdj
                ? "ℹ️ <b>Lưu ý đơn điều chỉnh:</b> Đơn đang ở trạng thái Chờ xử lý và chưa phát sinh nhận/xuất thực tế nên có thể chuyển sang <b>Đang xử lý</b> hoặc <b>Đã hủy</b>."
                : QString("ℹ️ <b>Quy trình chuyển trạng thái:</b> Đơn đang ở trạng thái Chờ xử lý và chưa phát sinh %1 thực tế. Có thể chọn <b>Đang xử lý</b> để bắt đầu hoặc <b>Đã hủy</b> để hủy bỏ đơn hàng.").arg(actionVerb);
        } else {
            tipText = isAdj
                ? "ℹ️ <b>Lưu ý đơn điều chỉnh:</b> Đơn đã phát sinh ghi nhận linh kiện, không thể chuyển sang Đã hủy."
                : QString("ℹ️ <b>Quy trình chuyển trạng thái:</b> Đơn đã phát sinh %1 thực tế, không thể chuyển sang Đã hủy. Chỉ có thể chọn <b>Đang xử lý</b>.").arg(actionVerb);
        }
    } else if (initialStatus == "PROCESSING") {
        if (openBatchCount > 0) {
            tipText = QString("⚠️ <b>Chưa thể hoàn thành đơn hàng:</b> Hiện còn <b>%1</b> %2 chưa kết thúc. Vui lòng hoàn thành hoặc hủy toàn bộ các đợt này trước khi hoàn thành đơn hàng.").arg(openBatchCount).arg(batchWord);
        } else if (totalPlanQty > 0 && totalActQty >= totalPlanQty) {
            tipText = QString("✅ <b>Quy trình chuyển trạng thái:</b> Toàn bộ các %1 đã kết thúc và đã xử lý đủ 100% (%2/%3 cái). Có thể xác nhận <b>Hoàn thành</b>.").arg(batchWord).arg(totalActQty).arg(totalPlanQty);
        } else {
            tipText = QString("⏳ <b>Quy trình chuyển trạng thái:</b> Toàn bộ các %1 đã kết thúc (%2/%3 cái). Có thể chọn <b>Hoàn thành</b> để đóng đơn (yêu cầu xác nhận lại do chưa đủ số lượng kế hoạch).").arg(batchWord).arg(totalActQty).arg(totalPlanQty);
        }
    }
    if (!tipText.isEmpty()) {
        auto* tipLbl = new QLabel(tipText, this);
        QString tipStyle = (initialStatus == "PROCESSING" && openBatchCount > 0)
            ? "background-color: #fffbeb; border: 1px solid #fde68a; border-left: 4px solid #f59e0b; border-radius: 6px; padding: 8px 12px; font-size: 12px; color: #92400e;"
            : "background-color: #eff6ff; border: 1px solid #bfdbfe; border-left: 4px solid #3b82f6; border-radius: 6px; padding: 8px 12px; font-size: 12px; color: #1e40af;";
        tipLbl->setStyleSheet(tipStyle);
        tipLbl->setWordWrap(true);
        mainLayout->addWidget(tipLbl);
    }

    bool isCompleted = (initialStatus == "COMPLETED" || initialStatus == "CANCELLED");
    bool cannotChangeNow = isCompleted || (initialStatus == "PROCESSING" && openBatchCount > 0);
    if (isCompleted) {
        auto* warnLbl = new QLabel(
            QString("🔒 <b>Đơn hàng đã ở trạng thái [%1].</b><br>Toàn bộ thông tin đơn và trạng thái đã bị khóa vĩnh viễn.")
                .arg(UiLocalization::localizeStatus(initialStatus)),
            this
        );
        warnLbl->setStyleSheet("background-color: #fef2f2; border: 1px solid #fecaca; border-left: 4px solid #ef4444; border-radius: 6px; padding: 8px 12px; font-size: 12px; color: #991b1b;");
        warnLbl->setWordWrap(true);
        mainLayout->addWidget(warnLbl);

        statusCombo->setEnabled(false);
    } else if (cannotChangeNow) {
        statusCombo->setEnabled(false);
    }

    auto* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();
    auto* cancelBtn = new QPushButton("Hủy bỏ", this);
    cancelBtn->setObjectName("cancelBtn");
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    auto* saveBtn = new QPushButton("💾 Lưu trạng thái", this);
    saveBtn->setObjectName("saveBtn");
    if (cannotChangeNow) {
        saveBtn->setEnabled(false);
    }
    connect(saveBtn, &QPushButton::clicked, [this]() { onSave(); });

    btnLayout->addWidget(cancelBtn);
    btnLayout->addWidget(saveBtn);
    mainLayout->addLayout(btnLayout);

    for (auto* btn : findChildren<QPushButton*>()) {
        btn->setAutoDefault(false);
        btn->setDefault(false);
    }
}

void TransactionStatusDialog::onSave()
{
    std::string tableName = (hubType == HubType::INBOUND) ? "inbound_transaction" : "outbound_transaction";
    std::string newStatus = statusCombo->currentData().toString().trimmed().toStdString();
    std::string oldStatus = initialStatus.trimmed().toStdString();

    if (newStatus == oldStatus) {
        accept();
        return;
    }

    if (newStatus == "CANCELLED" && oldStatus != newStatus) {
        CancellationConfirmationDialog cancelDlg(
            !orderCodeStr.isEmpty() ? orderCodeStr : QString::number(txnId),
            (hubType == HubType::INBOUND ? "đơn nhập kho" : "đơn xuất kho"),
            this
        );
        if (cancelDlg.exec() != QDialog::Accepted) {
            return;
        }
    }

    if (newStatus == "COMPLETED" && oldStatus != newStatus) {
        bool isUnder = (totalPlanQty > 0 && totalActQty < totalPlanQty);
        CompletionConfirmationDialog confirmDlg(
            !orderCodeStr.isEmpty() ? orderCodeStr : QString::number(txnId),
            (hubType == HubType::INBOUND ? "đơn nhập kho" : "đơn xuất kho"),
            this,
            isUnder,
            totalActQty,
            totalPlanQty
        );
        if (confirmDlg.exec() != QDialog::Accepted) {
            return;
        }
    }

    OperationResult res = user_update::updateStatus(db, tableName, txnId, newStatus);
    if (!res.success) {
        QMessageBox::critical(this, "Không thể cập nhật trạng thái", QString::fromStdString(res.message));
        return;
    }

    QMessageBox::information(this, "Thành công", "Đã cập nhật trạng thái đơn hàng thành công.");
    accept();
}

std::string TransactionStatusDialog::getSelectedStatus() const
{
    return statusCombo ? statusCombo->currentData().toString().trimmed().toStdString() : "";
}

// ============================================================================
// 2b. CompletionConfirmationDialog (Rule 4.5 & Rule 5.6)
// ============================================================================

CompletionConfirmationDialog::CompletionConfirmationDialog(
    const QString& itemCode,
    const QString& itemDescription,
    QWidget* parent,
    bool isUnderFulfilled,
    int actualQuantity,
    int plannedQuantity)
    : QDialog(parent)
{
    QString descLower = itemDescription.toLower();
    bool isParentInbound = descLower.contains("đơn nhập");
    bool isParentOutbound = descLower.contains("đơn xuất");
    bool isDeliveryBatch = descLower.contains("đợt nhận") || descLower.contains("đợt giao nhận");
    bool isShipmentBatch = descLower.contains("đợt xuất");
    bool isInventoryCheck = descLower.contains("kiểm kê") || descLower.contains("kiểm kho");
    bool isAdjustment = descLower.contains("điều chỉnh") || descLower.contains("điều chuyển");

    setWindowTitle(isUnderFulfilled ? "⚠️ Cảnh Báo Chưa Đủ Số Lượng: " + itemCode : "Xác Nhận Hoàn Thành: " + itemCode);
    setMinimumWidth(isUnderFulfilled ? 780 : 540);
    setStyleSheet(commonDialogStyleSheet());

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(14);

    if (isUnderFulfilled) {
        auto* warnIconLabel = new QLabel(
            isInventoryCheck
                ? "⚠️ CẢNH BÁO: CHƯA KIỂM ĐẾM ĐỦ 100% SỐ LƯỢNG"
                : "⚠️ CẢNH BÁO: CHƯA ĐẠT 100% SỐ LƯỢNG KẾ HOẠCH",
            this
        );
        warnIconLabel->setStyleSheet("font-size: 15px; font-weight: bold; color: #dc2626;");
        layout->addWidget(warnIconLabel);

        int missingQuantity = std::max(0, plannedQuantity - actualQuantity);
        QString notesHtml;
        QString checkText;
        if (isParentInbound) {
            notesHtml = "• Sau khi hoàn thành, đơn nhập kho sẽ được đóng lại vĩnh viễn.<br>"
                        "• Toàn bộ các đợt nhận hàng thuộc đơn sẽ <b>BỊ KHÓA VĨNH VIỄN</b>: không thể nhận thêm hoặc chỉnh sửa trạng thái linh kiện nữa.";
            checkText = "Tôi xác nhận và đồng ý hoàn thành đơn nhập kho này dù chưa đủ số lượng kế hoạch (đóng đơn và khóa các đợt nhận hàng).";
        } else if (isParentOutbound) {
            notesHtml = "• Sau khi hoàn thành, đơn xuất kho sẽ được đóng lại vĩnh viễn.<br>"
                        "• Toàn bộ các đợt xuất hàng thuộc đơn sẽ <b>BỊ KHÓA VĨNH VIỄN</b>: không thể xuất thêm hoặc chỉnh sửa thông tin nữa.";
            checkText = "Tôi xác nhận và đồng ý hoàn thành đơn xuất kho này dù chưa đủ số lượng kế hoạch (đóng đơn và khóa các đợt xuất hàng).";
        } else if (isInventoryCheck) {
            notesHtml = "• Các linh kiện chưa kiểm đếm sẽ giữ nguyên trạng thái hiện có trên hệ thống.<br>"
                        "• Sau khi hoàn thành, đợt kiểm kê này sẽ bị <b>KHÓA VĨNH VIỄN</b> (không thể quét thêm hay sửa ghi chú) và mở khóa tồn kho cho các sản phẩm thuộc đợt.";
            checkText = "Tôi xác nhận và đồng ý hoàn thành đợt kiểm kê này dù chưa kiểm đếm đủ toàn bộ số lượng.";
        } else if (isAdjustment) {
            notesHtml = "• Sau khi hoàn thành, phiếu điều chỉnh trạng thái sẽ bị <b>KHÓA VĨNH VIỄN</b>.<br>"
                        "• Bạn sẽ không thể chuyển đổi thêm linh kiện hoặc sửa ghi chú của phiếu này nữa.";
            checkText = "Tôi xác nhận và đồng ý hoàn thành phiếu điều chỉnh này dù chưa đủ số lượng kế hoạch.";
        } else if (isDeliveryBatch) {
            notesHtml = "• Sau khi hoàn thành, đợt nhận hàng này sẽ bị <b>KHÓA VĨNH VIỄN</b>.<br>"
                        "• Bạn sẽ không thể nhận thêm hoặc chỉnh sửa trạng thái linh kiện trong đợt này nữa.";
            checkText = "Tôi xác nhận và đồng ý hoàn thành đợt nhận hàng này dù chưa đủ số lượng kế hoạch.";
        } else if (isShipmentBatch) {
            notesHtml = "• Sau khi hoàn thành, đợt xuất hàng này sẽ bị <b>KHÓA VĨNH VIỄN</b>.<br>"
                        "• Bạn sẽ không thể xuất thêm linh kiện hoặc thay đổi thông tin của đợt xuất này nữa.";
            checkText = "Tôi xác nhận và đồng ý hoàn thành đợt xuất hàng này dù chưa đủ số lượng kế hoạch.";
        } else {
            notesHtml = "• Sau khi hoàn thành, mục này sẽ bị <b>KHÓA VĨNH VIỄN</b> và không thể chỉnh sửa thêm.";
            checkText = "Tôi xác nhận và đồng ý hoàn thành dù chưa đủ số lượng kế hoạch.";
        }

        QString doneLabel = isInventoryCheck ? "Số lượng đã kiểm đếm:" : "Số lượng đã thực tế xử lý:";
        QString planLabel = isInventoryCheck ? "Tổng số lượng cần kiểm:" : "Số lượng kế hoạch đặt ra:";
        QString missLabel = isInventoryCheck ? "Số lượng chưa kiểm:" : "Số lượng còn thiếu:";

        auto* msgLabel = new QLabel(
            QString("Bạn đang yêu cầu chuyển %1 <b>[%2]</b> sang trạng thái <b>HOÀN THÀNH</b> khi chưa đạt 100% số lượng:<br><br>"
                    "• <b>%3</b> <span style='color:#16a34a; font-weight:bold;'>%4</span> cái<br>"
                    "• <b>%5</b> <span style='color:#2563eb; font-weight:bold;'>%6</span> cái<br>"
                    "• <b>%7</b> <span style='color:#dc2626; font-weight:bold;'>%8</span> cái<br><br>"
                    "<b>Lưu ý quan trọng:</b><br>%9")
                .arg(itemDescription, itemCode)
                .arg(doneLabel).arg(actualQuantity)
                .arg(planLabel).arg(plannedQuantity)
                .arg(missLabel).arg(missingQuantity)
                .arg(notesHtml),
            this
        );
        msgLabel->setWordWrap(true);
        msgLabel->setStyleSheet("font-size: 13px; color: #1e293b; line-height: 1.4;");
        layout->addWidget(msgLabel);

        confirmCheck = new QCheckBox(checkText, this);
        confirmCheck->setStyleSheet("font-weight: 600; font-size: 13px; color: #b91c1c; padding: 6px 0;");
        layout->addWidget(confirmCheck);
    } else {
        auto* warnIconLabel = new QLabel("⚠️ XÁC NHẬN CHUYỂN TRẠNG THÁI HOÀN THÀNH", this);
        warnIconLabel->setStyleSheet("font-size: 15px; font-weight: bold; color: #b45309;");
        layout->addWidget(warnIconLabel);

        QString notesHtml;
        QString checkText;
        if (isParentInbound) {
            notesHtml = "• Sau khi hoàn thành, đơn nhập kho và toàn bộ các đợt nhận hàng thuộc đơn sẽ bị <b>KHÓA VĨNH VIỄN</b>.<br>"
                        "• Bạn sẽ <b>KHÔNG THỂ</b> nhận thêm hoặc thay đổi trạng thái bất kỳ linh kiện nào nữa.";
            checkText = "Tôi xác nhận đơn nhập kho đã hoàn tất đầy đủ và đồng ý hoàn thành.";
        } else if (isParentOutbound) {
            notesHtml = "• Sau khi hoàn thành, đơn xuất kho và toàn bộ các đợt xuất hàng thuộc đơn sẽ bị <b>KHÓA VĨNH VIỄN</b>.<br>"
                        "• Bạn sẽ <b>KHÔNG THỂ</b> xuất thêm hoặc thay đổi thông tin các đợt xuất thuộc đơn nữa.";
            checkText = "Tôi xác nhận đơn xuất kho đã hoàn tất đầy đủ và đồng ý hoàn thành.";
        } else if (isDeliveryBatch) {
            notesHtml = "• Sau khi hoàn thành, đợt nhận hàng này sẽ bị <b>KHÓA VĨNH VIỄN</b>.<br>"
                        "• Bạn sẽ <b>KHÔNG THỂ</b> nhận thêm linh kiện hoặc thay đổi trạng thái linh kiện trong đợt này nữa.";
            checkText = "Tôi xác nhận đợt nhận hàng đã được kiểm đếm đầy đủ và đồng ý hoàn thành.";
        } else if (isShipmentBatch) {
            notesHtml = "• Sau khi hoàn thành, đợt xuất hàng này sẽ bị <b>KHÓA VĨNH VIỄN</b>.<br>"
                        "• Bạn sẽ <b>KHÔNG THỂ</b> xuất thêm linh kiện hoặc thay đổi thông tin của đợt xuất này nữa.";
            checkText = "Tôi xác nhận đợt xuất hàng đã được kiểm đếm đầy đủ và đồng ý hoàn thành.";
        } else if (isInventoryCheck) {
            notesHtml = "• Sau khi hoàn thành, đợt kiểm kê này sẽ bị <b>KHÓA VĨNH VIỄN</b> (không thể quét thêm hay sửa ghi chú).<br>"
                        "• Khóa tạm thời đối với các sản phẩm thuộc đợt kiểm kê sẽ được gỡ bỏ.";
            checkText = "Tôi xác nhận đợt kiểm kê đã hoàn tất và đồng ý chốt kết quả.";
        } else if (isAdjustment) {
            notesHtml = "• Sau khi hoàn thành, phiếu điều chỉnh trạng thái này sẽ bị <b>KHÓA VĨNH VIỄN</b>.<br>"
                        "• Bạn sẽ <b>KHÔNG THỂ</b> chuyển đổi thêm linh kiện hoặc sửa ghi chú của phiếu nữa.";
            checkText = "Tôi xác nhận phiếu điều chỉnh đã hoàn tất và đồng ý hoàn thành.";
        } else {
            notesHtml = "• Sau khi hoàn thành, mục này sẽ bị <b>KHÓA VĨNH VIỄN</b> và không thể chỉnh sửa thêm.";
            checkText = "Tôi xác nhận thông tin đã đầy đủ và đồng ý hoàn thành.";
        }

        auto* msgLabel = new QLabel(
            QString("Bạn có chắc chắn muốn chuyển %1 <b>[%2]</b> sang trạng thái <b>HOÀN THÀNH</b>?<br><br>"
                    "<b>Lưu ý quan trọng:</b><br>%3")
                .arg(itemDescription, itemCode, notesHtml),
            this
        );
        msgLabel->setWordWrap(true);
        msgLabel->setStyleSheet("font-size: 13px; color: #1e293b; line-height: 1.4;");
        layout->addWidget(msgLabel);

        confirmCheck = new QCheckBox(checkText, this);
        confirmCheck->setStyleSheet("font-weight: 600; font-size: 13px; color: #0f172a; padding: 6px 0;");
        layout->addWidget(confirmCheck);
    }

    auto* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();

    cancelBtn = new QPushButton("Hủy bỏ / Quay lại", this);
    cancelBtn->setObjectName("cancelBtn");
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(cancelBtn);

    confirmBtn = new QPushButton(isUnderFulfilled ? "⚠️ Đồng ý hoàn tất (Thiếu số lượng)" : "✓ Xác nhận hoàn thành", this);
    confirmBtn->setObjectName("saveBtn");
    if (isUnderFulfilled) {
        confirmBtn->setStyleSheet("background-color: #dc2626; color: white; font-weight: bold; padding: 8px 16px; border-radius: 6px;");
    }
    confirmBtn->setEnabled(false);
    connect(confirmCheck, &QCheckBox::toggled, confirmBtn, &QPushButton::setEnabled);
    connect(confirmBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnLayout->addWidget(confirmBtn);

    layout->addLayout(btnLayout);
}

// ============================================================================
// 2c. CancellationConfirmationDialog (Rule 5.6)
// ============================================================================

CancellationConfirmationDialog::CancellationConfirmationDialog(
    const QString& itemCode,
    const QString& itemDescription,
    QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle("⚠️ Xác Nhận Hủy: " + itemCode);
    setMinimumWidth(650);
    setStyleSheet(commonDialogStyleSheet());

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(14);

    QString descLower = itemDescription.toLower();
    bool isParentOrder = descLower.contains("đơn nhập") || descLower.contains("đơn xuất");
    bool isInbound = descLower.contains("nhập") || descLower.contains("đợt nhận") || descLower.contains("đợt giao nhận");
    QString batchWord = isInbound ? "đợt nhận hàng" : "đợt xuất hàng";

    QString bannerText;
    QString bodyNotes;
    QString checkText;
    if (isParentOrder) {
        bannerText = "⚠️ CẢNH BÁO: HỦY ĐƠN HÀNG VĨNH VIỄN";
        bodyNotes = QString(
            "• Đơn hàng sau khi hủy sẽ bị <b>KHÓA VĨNH VIỄN</b>, không thể mở lại hay chuyển ngược trạng thái.<br>"
            "• Toàn bộ các %1 chưa kết thúc thuộc đơn này cũng sẽ tự động chuyển sang trạng thái <b>ĐÃ HỦY</b>.<br>"
            "• Thao tác này chỉ được phép thực hiện khi đơn chưa có phát sinh %2 thực tế nào."
        ).arg(batchWord, isInbound ? "nhận hàng" : "xuất hàng");
        checkText = QString("Tôi hiểu rõ và xác nhận muốn hủy vĩnh viễn đơn hàng này cùng các %1 liên quan.").arg(batchWord);
    } else {
        bannerText = isInbound
            ? "⚠️ CẢNH BÁO: HỦY ĐỢT NHẬN HÀNG VĨNH VIỄN"
            : "⚠️ CẢNH BÁO: HỦY ĐỢT XUẤT HÀNG VĨNH VIỄN";
        bodyNotes =
            "• Đợt này sau khi hủy sẽ bị <b>KHÓA VĨNH VIỄN</b>, không thể mở lại hay chuyển ngược trạng thái.<br>"
            "• Thao tác này chỉ được phép thực hiện khi đợt đang ở trạng thái Chờ xử lý và chưa ghi nhận linh kiện nào.";
        checkText = isInbound
            ? "Tôi hiểu rõ và xác nhận muốn hủy vĩnh viễn đợt nhận hàng này."
            : "Tôi hiểu rõ và xác nhận muốn hủy vĩnh viễn đợt xuất hàng này.";
    }

    auto* warnIconLabel = new QLabel(bannerText, this);
    warnIconLabel->setStyleSheet("font-size: 15px; font-weight: bold; color: #dc2626;");
    layout->addWidget(warnIconLabel);

    auto* msgLabel = new QLabel(
        QString("Bạn đang yêu cầu chuyển %1 <b>[%2]</b> sang trạng thái <b>ĐÃ HỦY</b>.<br><br>"
                "<b>Lưu ý quan trọng:</b><br>%3")
            .arg(itemDescription, itemCode, bodyNotes),
        this
    );
    msgLabel->setWordWrap(true);
    msgLabel->setStyleSheet("font-size: 13px; color: #1e293b; line-height: 1.4;");
    layout->addWidget(msgLabel);

    confirmCheck = new QCheckBox(checkText, this);
    confirmCheck->setStyleSheet("font-weight: 600; font-size: 13px; color: #b91c1c; padding: 6px 0;");
    layout->addWidget(confirmCheck);

    auto* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();

    cancelBtn = new QPushButton("Hủy bỏ / Quay lại", this);
    cancelBtn->setObjectName("cancelBtn");
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(cancelBtn);

    confirmBtn = new QPushButton("⚠️ Xác nhận hủy vĩnh viễn", this);
    confirmBtn->setObjectName("saveBtn");
    confirmBtn->setStyleSheet("background-color: #dc2626; color: white; font-weight: bold; padding: 8px 16px; border-radius: 6px;");
    confirmBtn->setEnabled(false);
    connect(confirmCheck, &QCheckBox::toggled, confirmBtn, &QPushButton::setEnabled);
    connect(confirmBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnLayout->addWidget(confirmBtn);

    layout->addLayout(btnLayout);
}

// ============================================================================
// 3. LogisticsUpdateDialog (Update Delivery / Shipment Batch - Rule 5.3)
// ============================================================================

LogisticsUpdateDialog::LogisticsUpdateDialog(
    HubType type,
    Database* database,
    int logisticsId,
    const QString& batchCode,
    const QString& parentOrderCode,
    const QString& expectedDate,
    const QString& currentActualDate,
    const QString& currentStatus,
    QWidget* parent)
    : QDialog(parent), hubType(type), db(database), logId(logisticsId),
      batchCodeStr(batchCode), initialStatusStr(currentStatus),
      statusCombo(nullptr), hasActualDateCheck(nullptr), actualDateEdit(nullptr),
      saveBtn(nullptr)
{
    setWindowTitle(hubType == HubType::INBOUND
        ? "Cập Nhật Đợt Nhận Hàng"
        : "Cập Nhật Đợt Xuất Hàng");
    setMinimumWidth(480);
    setStyleSheet(commonDialogStyleSheet());

    if (db && !parentOrderCode.isEmpty()) {
        Record ord;
        if (user_query::get_order_by_code(db, parentOrderCode.toStdString(), hubType == HubType::INBOUND, ord)) {
            orderDateStr = QString::fromStdString(std::get<std::string>(ord.get("order_at")));
        }
    }

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(18, 16, 18, 16);
    mainLayout->setSpacing(12);

    auto* titleLbl = new QLabel(
        hubType == HubType::INBOUND
            ? "🚚 Cập Nhật Tiến Độ Đợt Nhận Hàng"
            : "🚚 Cập Nhật Tiến Độ Đợt Xuất Hàng",
        this
    );
    titleLbl->setStyleSheet("font-size: 16px; font-weight: 700; color: #0f172a;");
    mainLayout->addWidget(titleLbl);

    auto* group = new QGroupBox(
        hubType == HubType::INBOUND
            ? "Thông tin đợt nhận hàng && thời gian thực tế"
            : "Thông tin đợt xuất hàng && thời gian thực tế",
        this
    );
    auto* grid = new QGridLayout(group);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(9);

    auto makeBoldLbl = [this](const QString& txt) {
        auto* l = new QLabel(txt.isEmpty() ? "-" : txt, this);
        l->setStyleSheet("font-weight: 600; color: #0f172a;");
        return l;
    };

    grid->addWidget(new QLabel(hubType == HubType::INBOUND ? "Mã đợt nhận:" : "Mã đợt xuất:", this), 0, 0);
    grid->addWidget(makeBoldLbl(batchCode), 0, 1);

    grid->addWidget(new QLabel("Thuộc mã đơn:", this), 1, 0);
    grid->addWidget(makeBoldLbl(parentOrderCode), 1, 1);

    grid->addWidget(new QLabel("Ngày đặt đơn gốc:", this), 2, 0);
    grid->addWidget(makeBoldLbl(orderDateStr.isEmpty() ? "(Không rõ)" : orderDateStr), 2, 1);

    grid->addWidget(new QLabel("Ngày dự kiến:", this), 3, 0);
    grid->addWidget(makeBoldLbl(expectedDate), 3, 1);

    statusCombo = new QComboBox(this);
    QString activeSt = (hubType == HubType::INBOUND) ? "RECEIVING" : "PICKING";
    bool hasActualLogisticsProgress = db ? user_query::has_logistics_batch_progress(db, logId, hubType == HubType::INBOUND) : false;

    QStringList statuses;
    if (currentStatus == "PENDING") {
        statuses << "PENDING" << activeSt;
        if (!hasActualLogisticsProgress) {
            statuses << "CANCELLED";
        }
    } else if (currentStatus == activeSt) {
        statuses << activeSt << "COMPLETED";
    } else {
        statuses << currentStatus;
    }

    statusCombo->setMinimumWidth(160);
    for (const QString& st : statuses) {
        statusCombo->addItem(UiLocalization::localizeStatus(st), st);
    }
    int sIdx = statusCombo->findData(currentStatus);
    if (sIdx >= 0) statusCombo->setCurrentIndex(sIdx);

    grid->addWidget(new QLabel("Trạng thái đợt (*):", this), 4, 0);
    grid->addWidget(statusCombo, 4, 1);

    QString cleanActual = (currentActualDate == "-" ? "" : currentActualDate.trimmed());
    hasActualDateCheck = new QCheckBox(
        hubType == HubType::INBOUND
            ? "Đã ghi nhận ngày nhận thực tế"
            : "Đã ghi nhận ngày xuất thực tế",
        this
    );
    hasActualDateCheck->setChecked(!cleanActual.isEmpty());

    actualDateEdit = new QDateEdit(this);
    actualDateEdit->setCalendarPopup(true);
    actualDateEdit->setDisplayFormat("yyyy-MM-dd");

    QDate initDate = QDate::fromString(cleanActual, "yyyy-MM-dd");
    if (!initDate.isValid()) {
        QDate expD = QDate::fromString(expectedDate, "yyyy-MM-dd");
        QDate ordD = QDate::fromString(orderDateStr, "yyyy-MM-dd");
        initDate = expD.isValid() ? expD : QDate::currentDate();
        if (ordD.isValid() && initDate < ordD) initDate = ordD;
    }
    actualDateEdit->setDate(initDate);
    actualDateEdit->setEnabled(hasActualDateCheck->isChecked());

    connect(hasActualDateCheck, &QCheckBox::toggled, [this](bool checked) {
        actualDateEdit->setEnabled(checked);
    });

    connect(statusCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), [this](int idx) {
        QString st = statusCombo->itemData(idx).toString();
        if (st == "COMPLETED" && !hasActualDateCheck->isChecked()) {
            hasActualDateCheck->setChecked(true);
        }
    });

    grid->addWidget(hasActualDateCheck, 5, 0);
    grid->addWidget(actualDateEdit, 5, 1);

    mainLayout->addWidget(group);

    bool isCompleted = (initialStatusStr == "COMPLETED" || initialStatusStr == "CANCELLED");
    if (initialStatusStr == "PENDING") {
        QString pendingTip = (hubType == HubType::INBOUND)
            ? "ℹ️ Đợt đang ở trạng thái Chờ xử lý. Vui lòng chuyển sang <b>Đang nhận hàng</b> (hoặc quét nhận linh kiện) trước khi hoàn thành, hoặc chọn <b>Đã hủy</b> nếu không thực hiện."
            : "ℹ️ Đợt đang ở trạng thái Chờ xử lý. Vui lòng chuyển sang <b>Đang lấy hàng</b> (hoặc xuất linh kiện) trước khi hoàn thành, hoặc chọn <b>Đã hủy</b> nếu không thực hiện.";
        auto* infoLbl = new QLabel(pendingTip, this);
        infoLbl->setStyleSheet("background-color: #eff6ff; border: 1px solid #bfdbfe; border-left: 4px solid #3b82f6; border-radius: 6px; padding: 8px 12px; font-size: 12px; color: #1e40af;");
        infoLbl->setWordWrap(true);
        mainLayout->addWidget(infoLbl);
    } else if (isCompleted) {
        QString batchLabel = (hubType == HubType::INBOUND) ? "Đợt nhận hàng" : "Đợt xuất hàng";
        auto* warnLbl = new QLabel(
            QString("🔒 <b>%1 đã ở trạng thái [%2].</b><br>Toàn bộ thông tin và trạng thái đợt này đã bị khóa vĩnh viễn.")
                .arg(batchLabel, UiLocalization::localizeStatus(initialStatusStr)),
            this
        );
        warnLbl->setStyleSheet("background-color: #fef2f2; border: 1px solid #fecaca; border-left: 4px solid #ef4444; border-radius: 6px; padding: 8px 12px; font-size: 12px; color: #991b1b;");
        warnLbl->setWordWrap(true);
        mainLayout->addWidget(warnLbl);

        statusCombo->setEnabled(false);
        hasActualDateCheck->setEnabled(false);
        actualDateEdit->setEnabled(false);
    }

    auto* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();
    auto* cancelBtn = new QPushButton("Hủy bỏ", this);
    cancelBtn->setObjectName("cancelBtn");
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    saveBtn = new QPushButton("💾 Lưu cập nhật", this);
    saveBtn->setObjectName("saveBtn");
    if (isCompleted) {
        saveBtn->setEnabled(false);
    }
    connect(saveBtn, &QPushButton::clicked, [this]() { onSave(); });

    btnLayout->addWidget(cancelBtn);
    btnLayout->addWidget(saveBtn);
    mainLayout->addLayout(btnLayout);

    for (auto* btn : findChildren<QPushButton*>()) {
        btn->setAutoDefault(false);
        btn->setDefault(false);
    }
}

void LogisticsUpdateDialog::onSave()
{
    if (initialStatusStr == "COMPLETED" || initialStatusStr == "CANCELLED") {
        QString batchLabel = (hubType == HubType::INBOUND) ? "Đợt nhận hàng" : "Đợt xuất hàng";
        QMessageBox::critical(this, "Không thể cập nhật",
            QString("%1 đã hoàn thành hoặc bị hủy, không thể thay đổi trạng thái nữa.").arg(batchLabel));
        return;
    }

    std::string tableName = (hubType == HubType::INBOUND) ? "delivery" : "shipment";
    std::string dateCol = (hubType == HubType::INBOUND) ? "delivery_at" : "ship_at";
    std::string newStatus = statusCombo->currentData().toString().trimmed().toStdString();

    // Rule 4.5: Prompt confirmation popup before transitioning to COMPLETED
    if (newStatus == "COMPLETED") {
        int batchPlanQty = 0;
        int batchActQty = 0;
        if (db) {
            const Table* detTbl = db->getTable(hubType == HubType::INBOUND ? "delivery_detail" : "shipment_detail");
            std::string fkCol = (hubType == HubType::INBOUND) ? "delivery_id" : "shipment_id";
            if (detTbl) {
                for (const auto& dr : detTbl->view(fkCol, Value(logId))) {
                    if (dr.has("quantity") && std::holds_alternative<int>(dr.get("quantity"))) {
                        batchPlanQty += std::get<int>(dr.get("quantity"));
                    }
                    if (dr.has("actual_quantity") && std::holds_alternative<int>(dr.get("actual_quantity"))) {
                        batchActQty += std::get<int>(dr.get("actual_quantity"));
                    }
                }
            }
        }
        bool isUnder = (batchPlanQty > 0 && batchActQty < batchPlanQty);
        CompletionConfirmationDialog confirmDlg(
            batchCodeStr,
            (hubType == HubType::INBOUND ? "đợt nhận hàng" : "đợt xuất hàng"),
            this,
            isUnder,
            batchActQty,
            batchPlanQty
        );
        if (confirmDlg.exec() != QDialog::Accepted) {
            return;
        }
    }

    if (newStatus == "CANCELLED") {
        CancellationConfirmationDialog cancelDlg(
            batchCodeStr,
            (hubType == HubType::INBOUND ? "đợt nhận hàng" : "đợt xuất hàng"),
            this
        );
        if (cancelDlg.exec() != QDialog::Accepted) {
            return;
        }
    }

    Vector<std::string> cols;
    Vector<Value> vals;
    cols.push_back("status");
    vals.push_back(Value(newStatus));

    cols.push_back(dateCol);
    if (hasActualDateCheck->isChecked()) {
        vals.push_back(Value(actualDateEdit->date().toString("yyyy-MM-dd").toStdString()));
    } else {
        vals.push_back(Value{});
    }

    OperationResult res = user_update::updateRecord(db, tableName, logId, cols, vals);
    if (!res.success) {
        QMessageBox::critical(this,
            hubType == HubType::INBOUND ? "Không thể cập nhật đợt nhận hàng" : "Không thể cập nhật đợt xuất hàng",
            QString::fromStdString(res.message));
        return;
    }

    QMessageBox::information(this, "Thành công",
        hubType == HubType::INBOUND ? "Đã cập nhật thông tin đợt nhận hàng thành công."
                                    : "Đã cập nhật thông tin đợt xuất hàng thành công.");
    accept();
}

std::string LogisticsUpdateDialog::getSelectedStatus() const
{
    return statusCombo ? statusCombo->currentData().toString().trimmed().toStdString() : "";
}

std::string LogisticsUpdateDialog::getSelectedActualDate() const
{
    if (hasActualDateCheck && hasActualDateCheck->isChecked() && actualDateEdit) {
        return actualDateEdit->date().toString("yyyy-MM-dd").toStdString();
    }
    return "";
}

// ============================================================================
// 3b. LogisticsProductStatusSummaryDialog (Rule 6.2, Rule 6.3)
// ============================================================================

LogisticsProductStatusSummaryDialog::LogisticsProductStatusSummaryDialog(
    HubType type,
    Database* database,
    const QString& batchCode,
    QWidget* parent)
    : QDialog(parent), hubType(type), db(database), batchCodeStr(batchCode),
      summaryTable(nullptr), totalCountLabel(nullptr)
{
    setWindowTitle(QString("Chi Tiết Số Lượng Từng Đợt - %1").arg(batchCodeStr));
    resize(1020, 500);
    setMinimumSize(900, 380);
    setStyleSheet(commonDialogStyleSheet());

    setupUI();
    loadData();
}

void LogisticsProductStatusSummaryDialog::setupUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(18, 16, 18, 16);
    mainLayout->setSpacing(12);

    auto* titleLbl = new QLabel(
        QString("📊 CHI TIẾT SỐ LƯỢNG THEO TRẠNG THÁI — ĐỢT [%1]").arg(batchCodeStr),
        this
    );
    titleLbl->setStyleSheet("font-size: 15px; font-weight: 700; color: #0f172a;");
    mainLayout->addWidget(titleLbl);

    auto* subTitleLbl = new QLabel(
        hubType == HubType::INBOUND
            ? "Bảng thống kê số lượng theo từng trạng thái linh kiện của từng sản phẩm trong đợt nhận hàng này."
            : "Bảng thống kê số lượng theo từng trạng thái linh kiện của từng sản phẩm trong đợt xuất hàng này.",
        this
    );
    subTitleLbl->setStyleSheet("font-size: 12px; color: #64748b;");
    mainLayout->addWidget(subTitleLbl);

    summaryTable = new QTableWidget(this);
    QStringList headers = {
        "Mã sản phẩm", "Tên sản phẩm", "SL Đợt này",
        (hubType == HubType::INBOUND ? "Thực nhận" : "Thực xuất"),
        "Khả dụng", "Bảo hành", "Lỗi/hỏng", "Tổng số lượng"
    };
    summaryTable->setColumnCount(8);
    summaryTable->setHorizontalHeaderLabels(headers);
    summaryTable->setAlternatingRowColors(true);
    summaryTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    summaryTable->verticalHeader()->setVisible(false);
    summaryTable->horizontalHeader()->setHighlightSections(false);
    summaryTable->horizontalHeader()->setMinimumSectionSize(75);
    summaryTable->horizontalHeader()->setStretchLastSection(false);
    summaryTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    summaryTable->setStyleSheet(
        "QTableWidget {"
        "  background-color: #ffffff;"
        "  alternate-background-color: #f8fafc;"
        "  border: 1px solid #e2e8f0;"
        "  border-radius: 6px;"
        "  font-size: 12px;"
        "}"
        "QHeaderView::section {"
        "  background-color: #f1f5f9;"
        "  color: #334155;"
        "  font-weight: 600;"
        "  padding: 6px 8px;"
        "  border: none;"
        "  border-bottom: 1px solid #cbd5e1;"
        "}"
    );
    TableClipboardHelper::setupClipboardForTable(summaryTable);
    mainLayout->addWidget(summaryTable, 1);

    auto* bottomLayout = new QHBoxLayout();
    totalCountLabel = new QLabel(this);
    totalCountLabel->setStyleSheet("font-size: 13px; font-weight: 600; color: #1e40af;");
    bottomLayout->addWidget(totalCountLabel);
    bottomLayout->addStretch();

    auto* closeBtn = new QPushButton("Đóng", this);
    closeBtn->setObjectName("cancelBtn");
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    bottomLayout->addWidget(closeBtn);

    mainLayout->addLayout(bottomLayout);
}

void LogisticsProductStatusSummaryDialog::loadData()
{
    if (!db || !summaryTable) return;

    Vector<Record> summary;
    user_query::logistics_product_status_summary(
        db, batchCodeStr.toStdString(), hubType == HubType::INBOUND, summary
    );

    auto getRecInt = [](const Record& r, const char* key) {
        return (r.has(key) && std::holds_alternative<int>(r.get(key))) ? std::get<int>(r.get(key)) : 0;
    };
    auto getRecStr = [](const Record& r, const char* key) {
        return (r.has(key) && std::holds_alternative<std::string>(r.get(key))) ? QString::fromStdString(std::get<std::string>(r.get(key))) : QString();
    };

    int count = static_cast<int>(summary.size());
    summaryTable->setRowCount(count);

    int totalBatch = 0, totalActual = 0, totalUnits = 0;
    int totalAvail = 0, totalWrt = 0, totalScrap = 0;

    for (int i = 0; i < count; ++i) {
        const auto& r = summary[i];
        int batchQty = getRecInt(r, "batch_qty");
        int actualQty = getRecInt(r, "actual_qty");
        int availQty = getRecInt(r, "available_qty");
        int wrtQty = getRecInt(r, "warranty_qty");
        int scrapQty = getRecInt(r, "scrapped_qty");
        int outQty = getRecInt(r, "out_qty");

        int itemTotal = availQty + wrtQty + scrapQty;
        if (itemTotal == 0 && outQty > 0) itemTotal = outQty;

        totalBatch += batchQty;
        totalActual += actualQty;
        totalUnits += itemTotal;
        totalAvail += availQty;
        totalWrt += wrtQty;
        totalScrap += scrapQty;

        auto makeItem = [](const QString& txt, Qt::Alignment align = Qt::AlignLeft | Qt::AlignVCenter) {
            auto* it = new QTableWidgetItem(txt);
            it->setTextAlignment(align);
            return it;
        };

        summaryTable->setItem(i, 0, makeItem(getRecStr(r, "product_code")));
        summaryTable->setItem(i, 1, makeItem(getRecStr(r, "product_name")));
        summaryTable->setItem(i, 2, makeItem(QString::number(batchQty), Qt::AlignRight | Qt::AlignVCenter));
        summaryTable->setItem(i, 3, makeItem(QString::number(actualQty), Qt::AlignRight | Qt::AlignVCenter));

        auto* itAvail = makeItem(QString::number(availQty), Qt::AlignRight | Qt::AlignVCenter);
        if (availQty > 0) itAvail->setForeground(QColor(22, 163, 74));
        summaryTable->setItem(i, 4, itAvail);

        auto* itWrt = makeItem(QString::number(wrtQty), Qt::AlignRight | Qt::AlignVCenter);
        if (wrtQty > 0) itWrt->setForeground(QColor(37, 99, 235));
        summaryTable->setItem(i, 5, itWrt);

        auto* itScrap = makeItem(QString::number(scrapQty), Qt::AlignRight | Qt::AlignVCenter);
        if (scrapQty > 0) itScrap->setForeground(QColor(220, 38, 38));
        summaryTable->setItem(i, 6, itScrap);

        auto* itTot = makeItem(QString::number(itemTotal), Qt::AlignRight | Qt::AlignVCenter);
        itTot->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        summaryTable->setItem(i, 7, itTot);
    }

    summaryTable->setColumnWidth(0, 185);
    summaryTable->setColumnWidth(2, 88);
    summaryTable->setColumnWidth(3, 88);
    summaryTable->setColumnWidth(4, 85);
    summaryTable->setColumnWidth(5, 85);
    summaryTable->setColumnWidth(6, 85);
    summaryTable->setColumnWidth(7, 110);

    if (totalCountLabel) {
        totalCountLabel->setText(
            QString("Tổng kết: %1 mặt hàng | SL Đợt: %2 | %3: %4 | Khả dụng: %5 | Bảo hành: %6 | Lỗi: %7")
                .arg(count).arg(totalBatch).arg(hubType == HubType::INBOUND ? "Thực nhận" : "Thực xuất")
                .arg(totalActual).arg(totalAvail).arg(totalWrt).arg(totalScrap)
        );
    }
}

// ============================================================================
// 4. DetailInspectionDialog (Dedicated Detail Sub-window - Rule 7.2)
// ============================================================================

DetailInspectionDialog::DetailInspectionDialog(
    InspectionMode mode,
    Database* database,
    const QString& targetCode,
    const QString& extraSummary,
    QWidget* parent)
    : QDialog(parent)
{
    setStyleSheet(commonDialogStyleSheet());
    resize(840, 480);
    setMinimumSize(640, 380);

    QString winTitle;
    QString headerTitle;
    QStringList colHeaders;
    std::vector<std::string> colKeys;
    Vector<Record> records;

    std::string codeStd = targetCode.toStdString();

    switch (mode) {
    case InspectionMode::INBOUND_ORDER:
        winTitle = "Chi Tiết Mặt Hàng Đơn Nhập Kho - " + targetCode;
        headerTitle = "📋 Chi Tiết Các Mặt Hàng Trong Đơn Nhập: " + targetCode;
        colHeaders = {"Mã đơn nhập", "Mã sản phẩm", "Tên sản phẩm", "SL Đặt", "SL Thực nhận"};
        colKeys = {"inbound_transaction.inbound_code", "product.product_code", "product.product_name", "inbound_detail.ordered_quantity", "inbound_detail.actual_quantity"};
        if (database) user_query::inbound_detail_query(database, records, "inbound_code", Value(codeStd));
        break;

    case InspectionMode::OUTBOUND_ORDER:
        winTitle = "Chi Tiết Mặt Hàng Đơn Xuất Kho - " + targetCode;
        headerTitle = "📋 Chi Tiết Các Mặt Hàng Trong Đơn Xuất: " + targetCode;
        colHeaders = {"Mã đơn xuất", "Mã sản phẩm", "Tên sản phẩm", "SL Yêu cầu", "SL Thực xuất"};
        colKeys = {"outbound_transaction.outbound_code", "product.product_code", "product.product_name", "outbound_detail.ordered_quantity", "outbound_detail.actual_quantity"};
        if (database) user_query::outbound_detail_query(database, records, "outbound_code", Value(codeStd));
        break;

    case InspectionMode::DELIVERY_BATCH:
        winTitle = "Chi Tiết Mặt Hàng Đợt Nhận - " + targetCode;
        headerTitle = "📦 Chi Tiết Mặt Hàng Đợt Nhận Hàng: " + targetCode;
        colHeaders = {"Mã đợt nhận", "Mã sản phẩm", "Tên sản phẩm", "SL Chứng từ", "SL Thực tế"};
        colKeys = {"delivery.delivery_code", "product.product_code", "product.product_name", "delivery_detail.received_quantity", "delivery_detail.actual_quantity"};
        if (database) user_query::delivery_detail_query(database, records, "delivery_code", Value(codeStd));
        break;

    case InspectionMode::SHIPMENT_BATCH:
        winTitle = "Chi Tiết Mặt Hàng Đợt Xuất - " + targetCode;
        headerTitle = "📦 Chi Tiết Mặt Hàng Đợt Xuất Kiện: " + targetCode;
        colHeaders = {"Mã kiện xuất", "Mã sản phẩm", "Tên sản phẩm", "SL Kế hoạch", "SL Thực tế"};
        colKeys = {"shipment.shipment_code", "product.product_code", "product.product_name", "shipment_detail.received_quantity", "shipment_detail.actual_quantity"};
        if (database) user_query::shipment_detail_query(database, records, "shipment_code", Value(codeStd));
        break;
    }

    setWindowTitle(winTitle);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(18, 16, 18, 16);
    mainLayout->setSpacing(10);

    auto* titleLbl = new QLabel(headerTitle, this);
    titleLbl->setStyleSheet("font-size: 16px; font-weight: 700; color: #0f172a;");
    mainLayout->addWidget(titleLbl);

    if (!extraSummary.isEmpty()) {
        auto* subLbl = new QLabel(extraSummary, this);
        subLbl->setStyleSheet("font-size: 12px; color: #475569; font-weight: 500;");
        mainLayout->addWidget(subLbl);
    }

    auto* table = new QTableWidget(this);
    table->setColumnCount(colHeaders.size());
    table->setHorizontalHeaderLabels(colHeaders);
    table->setAlternatingRowColors(true);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setStyleSheet(
        "QTableWidget {"
        "  background-color: #ffffff;"
        "  alternate-background-color: #f8fafc;"
        "  border: 1px solid #cbd5e1;"
        "  border-radius: 6px;"
        "  font-size: 13px;"
        "  color: #0f172a;"
        "}"
        "QHeaderView::section {"
        "  background-color: #f1f5f9;"
        "  color: #334155;"
        "  font-weight: 600;"
        "  padding: 7px 10px;"
        "  border: none;"
        "  border-bottom: 2px solid #cbd5e1;"
        "}"
    );
    TableClipboardHelper::setupClipboardForTable(table);

    int rowCount = static_cast<int>(records.size());
    table->setRowCount(rowCount);

    for (int r = 0; r < rowCount; ++r) {
        const Record& rec = records[r];
        for (int c = 0; c < static_cast<int>(colKeys.size()); ++c) {
            QString text = "-";
            if (rec.has(colKeys[c])) {
                const Value& v = rec.get(colKeys[c]);
                if (holds_alternative<int>(v)) text = QString::number(get<int>(v));
                else if (holds_alternative<std::string>(v)) text = QString::fromStdString(get<std::string>(v));
            }
            auto* it = new QTableWidgetItem(text);
            if (c >= 3) it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            table->setItem(r, c, it);
        }
    }
    table->resizeColumnsToContents();
    table->horizontalHeader()->setStretchLastSection(false);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->setColumnWidth(0, 145);
    table->setColumnWidth(1, 185);
    table->setColumnWidth(3, 105);
    table->setColumnWidth(4, 105);

    mainLayout->addWidget(table, 1);

    auto* bottomLayout = new QHBoxLayout();
    auto* countLbl = new QLabel(QString("Tổng số dòng chi tiết: %1 mặt hàng").arg(rowCount), this);
    countLbl->setStyleSheet("font-weight: 600; color: #334155;");
    bottomLayout->addWidget(countLbl);
    bottomLayout->addStretch();

    auto* closeBtn = new QPushButton("Đóng cửa sổ", this);
    closeBtn->setObjectName("saveBtn");
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    bottomLayout->addWidget(closeBtn);

    mainLayout->addLayout(bottomLayout);
}

// ============================================================================
// 5. LogisticsBatchDialog (Create Additional Delivery/Shipment Batch - Rule 4.3)
// ============================================================================

LogisticsBatchDialog::LogisticsBatchDialog(
    HubType type,
    Database* database,
    int transactionId,
    const QString& orderCode,
    const QString& orderDate,
    QWidget* parent)
    : QDialog(parent), hubType(type), db(database), txnId(transactionId),
      orderCodeStr(orderCode), orderDateStr(orderDate),
      expectedDateEdit(nullptr), itemsTable(nullptr)
{
    setWindowTitle(hubType == HubType::INBOUND
        ? "Tạo Đợt Nhận Hàng Mới"
        : "Tạo Đợt Xuất Hàng Mới");
    resize(840, 500);
    setStyleSheet(commonDialogStyleSheet());

    if (db) {
        std::string txnTbl = (hubType == HubType::INBOUND) ? "inbound_transaction" : "outbound_transaction";
        const Table* t = db->getTable(txnTbl);
        if (t) {
            const Record* r = t->getRecordById(txnId);
            if (r && r->has("type") && std::holds_alternative<std::string>(r->get("type"))) {
                transactionType = std::get<std::string>(r->get("type"));
            }
        }
    }

    setupUI();
    loadOrderProducts();
    renderItems();
}

void LogisticsBatchDialog::setupUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(18, 16, 18, 16);
    mainLayout->setSpacing(12);

    auto* titleLbl = new QLabel(
        hubType == HubType::INBOUND
            ? "➕ Thêm Đợt Nhận Hàng Bổ Sung Cho Đơn Nhập: " + orderCodeStr
            : "➕ Thêm Đợt Xuất Hàng Bổ Sung Cho Đơn Xuất: " + orderCodeStr,
        this
    );
    titleLbl->setStyleSheet("font-size: 16px; font-weight: 700; color: #0f172a;");
    mainLayout->addWidget(titleLbl);

    auto* topGroup = new QGroupBox(
        hubType == HubType::INBOUND ? "Thiết lập đợt nhận hàng" : "Thiết lập đợt xuất hàng",
        this
    );
    auto* topForm = new QFormLayout(topGroup);
    topForm->setSpacing(10);

    auto* orderDateLbl = new QLabel(orderDateStr.isEmpty() ? "(Không rõ)" : orderDateStr, this);
    orderDateLbl->setStyleSheet("font-weight: 600; color: #0f172a;");
    topForm->addRow("Ngày đặt hàng gốc:", orderDateLbl);

    expectedDateEdit = new QDateEdit(QDate::currentDate().addDays(2), this);
    expectedDateEdit->setCalendarPopup(true);
    expectedDateEdit->setDisplayFormat("yyyy-MM-dd");
    if (!orderDateStr.isEmpty()) {
        QDate od = QDate::fromString(orderDateStr, "yyyy-MM-dd");
        if (od.isValid()) expectedDateEdit->setMinimumDate(od);
    }
    topForm->addRow("Ngày dự kiến giao/xuất (*):", expectedDateEdit);

    mainLayout->addWidget(topGroup);

    itemsTable = new QTableWidget(this);
    if (hubType == HubType::INBOUND) {
        itemsTable->setColumnCount(6);
        itemsTable->setHorizontalHeaderLabels({
            "Mã SP", "Tên sản phẩm", "SL Đặt hàng", "Đã ấn định", "Còn lại chưa giao", "SL Đợt này (*)"
        });
    } else {
        itemsTable->setColumnCount(7);
        itemsTable->setHorizontalHeaderLabels({
            "Mã SP", "Tên sản phẩm", "Tồn kho thực tế", "SL Đặt hàng", "Đã ấn định", "Còn lại chưa xuất", "SL Đợt này (*)"
        });
    }
    itemsTable->setAlternatingRowColors(true);
    itemsTable->verticalHeader()->setVisible(false);
    itemsTable->horizontalHeader()->setStretchLastSection(true);
    itemsTable->setStyleSheet(
        "QTableWidget { background-color: #ffffff; alternate-background-color: #f8fafc; border: 1px solid #cbd5e1; border-radius: 6px; font-size: 13px; }"
        "QHeaderView::section { background-color: #f1f5f9; color: #334155; font-weight: 600; padding: 7px 10px; border: none; border-bottom: 2px solid #cbd5e1; }"
    );
    mainLayout->addWidget(itemsTable, 1);

    auto* bottomLayout = new QHBoxLayout();
    bottomLayout->addStretch();
    auto* cancelBtn = new QPushButton("Hủy bỏ", this);
    cancelBtn->setObjectName("cancelBtn");
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    auto* saveBtn = new QPushButton(
        hubType == HubType::INBOUND ? "💾 Tạo đợt nhận hàng" : "💾 Tạo đợt xuất hàng",
        this
    );
    saveBtn->setObjectName("saveBtn");
    connect(saveBtn, &QPushButton::clicked, this, &LogisticsBatchDialog::onSave);

    bottomLayout->addWidget(cancelBtn);
    bottomLayout->addWidget(saveBtn);
    mainLayout->addLayout(bottomLayout);
}

void LogisticsBatchDialog::loadOrderProducts()
{
    if (!db) return;
    lineItems.clear();

    Vector<Record> allocItems;
    user_query::get_logistics_batch_allocation_info(db, txnId, hubType == HubType::INBOUND, allocItems);

    auto getRecInt = [](const Record& r, const char* key) {
        return (r.has(key) && std::holds_alternative<int>(r.get(key))) ? std::get<int>(r.get(key)) : 0;
    };
    auto getRecStr = [](const Record& r, const char* key) {
        return (r.has(key) && std::holds_alternative<std::string>(r.get(key))) ? QString::fromStdString(std::get<std::string>(r.get(key))) : QString();
    };

    for (size_t i = 0; i < allocItems.size(); ++i) {
        const auto& r = allocItems[i];
        BatchLineItem item;
        item.productId = getRecInt(r, "product_id");
        item.productCode = getRecStr(r, "product_code");
        item.productName = getRecStr(r, "product_name");
        item.orderedQty = getRecInt(r, "ordered_qty");
        item.alreadyAllocatedQty = getRecInt(r, "already_allocated_qty");
        item.remainingToAllocate = getRecInt(r, "remaining_to_allocate");
        item.currentStockAvail = getRecInt(r, "current_stock_avail");
        item.currentStockWrt = getRecInt(r, "current_stock_wrt");
        item.currentStockScrap = getRecInt(r, "current_stock_scrap");
        item.thisBatchQty = item.remainingToAllocate;
        lineItems.push_back(item);
    }
}

void LogisticsBatchDialog::renderItems()
{
    itemsTable->setRowCount(static_cast<int>(lineItems.size()));
    for (int r = 0; r < static_cast<int>(lineItems.size()); ++r) {
        const auto& item = lineItems[r];
        auto* itCode = new QTableWidgetItem(item.productCode);
        auto* itName = new QTableWidgetItem(item.productName);

        if (hubType == HubType::INBOUND) {
            auto* itOrd = new QTableWidgetItem(QString::number(item.orderedQty));
            itOrd->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            auto* itAlloc = new QTableWidgetItem(QString::number(item.alreadyAllocatedQty));
            itAlloc->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            auto* itRem = new QTableWidgetItem(QString::number(item.remainingToAllocate));
            itRem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            itRem->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));

            itemsTable->setItem(r, 0, itCode);
            itemsTable->setItem(r, 1, itName);
            itemsTable->setItem(r, 2, itOrd);
            itemsTable->setItem(r, 3, itAlloc);
            itemsTable->setItem(r, 4, itRem);

            auto* spin = new QSpinBox(itemsTable);
            spin->setRange(0, item.remainingToAllocate);
            spin->setValue(item.thisBatchQty);
            connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), [this, r](int val) {
                lineItems[r].thisBatchQty = val;
            });
            itemsTable->setCellWidget(r, 5, spin);
        } else {
            auto* itStock = new QTableWidgetItem(
                QString("KD: %1 | BH: %2 | Lỗi: %3").arg(item.currentStockAvail).arg(item.currentStockWrt).arg(item.currentStockScrap)
            );
            auto* itOrd = new QTableWidgetItem(QString::number(item.orderedQty));
            itOrd->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            auto* itAlloc = new QTableWidgetItem(QString::number(item.alreadyAllocatedQty));
            itAlloc->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            auto* itRem = new QTableWidgetItem(QString::number(item.remainingToAllocate));
            itRem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            itRem->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));

            itemsTable->setItem(r, 0, itCode);
            itemsTable->setItem(r, 1, itName);
            itemsTable->setItem(r, 2, itStock);
            itemsTable->setItem(r, 3, itOrd);
            itemsTable->setItem(r, 4, itAlloc);
            itemsTable->setItem(r, 5, itRem);

            auto* spin = new QSpinBox(itemsTable);
            spin->setRange(0, item.remainingToAllocate);
            spin->setValue(item.thisBatchQty);
            connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), [this, r](int val) {
                lineItems[r].thisBatchQty = val;
            });
            itemsTable->setCellWidget(r, 6, spin);
        }
    }
    itemsTable->resizeColumnsToContents();
}

void LogisticsBatchDialog::onSave()
{
    QString expDate = expectedDateEdit->date().toString("yyyy-MM-dd");
    if (!orderDateStr.isEmpty() && expDate < orderDateStr) {
        QMessageBox::critical(this, "Lỗi ngày giao nhận", "Ngày dự kiến (" + expDate + ") không được sớm hơn ngày đặt hàng (" + orderDateStr + ").");
        return;
    }

    Vector<Pair<int, int>> batchItems;
    for (const auto& it : lineItems) {
        if (it.thisBatchQty > 0) {
            // Rule 4.3: Outbound shipment batch quantity is permitted to exceed current stock.
            // Physical eligibility is verified when dispatching units with serials.
            batchItems.push_back(Pair<int, int>(it.productId, it.thisBatchQty));
        }
    }

    if (batchItems.empty()) {
        QMessageBox::warning(this, "Chưa chọn số lượng", "Vui lòng nhập số lượng ấn định (> 0) cho ít nhất một mặt hàng trong đợt này.");
        return;
    }

    OperationResult res = (hubType == HubType::INBOUND)
        ? user_create::createDeliveryBatch(db, txnId, expDate.toStdString(), batchItems)
        : user_create::createShipmentBatch(db, txnId, expDate.toStdString(), batchItems);

    if (!res.success) {
        QMessageBox::critical(this,
            hubType == HubType::INBOUND ? "Không thể tạo đợt nhận hàng" : "Không thể tạo đợt xuất hàng",
            QString::fromStdString(res.message));
        return;
    }

    size_t pos = res.message.rfind(": ");
    if (pos != std::string::npos) {
        createdBatchCode = QString::fromStdString(res.message.substr(pos + 2)).trimmed();
    }
    if (createdBatchCode.isEmpty() && db && res.affectedCount > 0) {
        const Table* tbl = db->getTable(hubType == HubType::INBOUND ? "delivery" : "shipment");
        if (tbl) {
            const Record* r = tbl->getRecordById(res.affectedCount);
            if (r) {
                std::string col = (hubType == HubType::INBOUND) ? "delivery_code" : "shipment_code";
                if (r->has(col) && holds_alternative<std::string>(r->get(col))) {
                    createdBatchCode = QString::fromStdString(get<std::string>(r->get(col)));
                }
            }
        }
    }

    QMessageBox::information(this, "Thành công", QString::fromStdString(res.message));
    accept();
}

// ============================================================================
// 5a. OutboundProductUnitPickerDialog (Pick Units per Product for Outbound)
// ============================================================================

OutboundProductUnitPickerDialog::OutboundProductUnitPickerDialog(
    Database* database,
    int productId,
    const QString& productCode,
    const QString& productName,
    int targetQuantity,
    const std::string& transactionType,
    const std::vector<std::string>& excludedSerials,
    QWidget* parent,
    const std::string& srcCode
)
    : QDialog(parent), db(database), prodId(productId), prodCode(productCode), prodName(productName), targetQty(targetQuantity),
      txnType(transactionType), excludeList(excludedSerials), sourceCode(srcCode)
{
    setWindowTitle(QString("Chọn đơn vị xuất kho: [%1] %2").arg(prodCode, prodName));
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint | Qt::WindowMinimizeButtonHint);
    if (parent) resize(parent->size() * 0.85);
    else resize(850, 560);
    setStyleSheet(commonDialogStyleSheet());

    setupUI();
    loadCandidates();
}

void OutboundProductUnitPickerDialog::setupUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 10, 10, 10);
    mainLayout->setSpacing(8);

    auto* headerBox = new QFrame(this);
    headerBox->setObjectName("pickerHeaderBox");
    headerBox->setStyleSheet(
        "QFrame#pickerHeaderBox { background-color: #eff6ff; border: 1px solid #bfdbfe; border-radius: 6px; padding: 6px 10px; }"
        "QFrame#pickerHeaderBox QLabel { border: none; padding: 0; background: transparent; }"
    );
    auto* hLayout = new QHBoxLayout(headerBox);
    hLayout->setContentsMargins(6, 2, 6, 2);

    QString headerText = QString("📦 <b>Sản phẩm:</b> [%1] %2").arg(prodCode, prodName);
    if (targetQty > 0) {
        headerText += QString(" &nbsp;&nbsp;|&nbsp;&nbsp; <b>Cần chọn:</b> <span style='color: #2563eb;'>%1 đơn vị</span>").arg(targetQty);
    }
    if (!sourceCode.empty() && sourceCode.rfind("CHK-", 0) == 0) {
        headerText += QString(" &nbsp;&nbsp;|&nbsp;&nbsp; <b>Đợt kiểm kê:</b> <span style='color: #dc2626;'>%1 (Chỉ hiển thị linh kiện hao hụt)</span>").arg(QString::fromStdString(sourceCode));
    }
    auto* titleLbl = new QLabel(headerText, headerBox);
    titleLbl->setStyleSheet("font-size: 13px; color: #1e3a8a;");
    hLayout->addWidget(titleLbl);
    hLayout->addStretch();
    mainLayout->addWidget(headerBox);

    auto* filterBar = new QHBoxLayout();
    filterBar->setSpacing(8);

    searchInput = new QLineEdit(this);
    searchInput->setPlaceholderText("🔍 Tìm theo số Serial (SN)...");
    searchInput->setClearButtonEnabled(true);
    filterBar->addWidget(searchInput, 1);

    if (targetQty > 0) {
        quickSelectBtn = new QPushButton(QString("✓ Chọn nhanh %1 đơn vị").arg(targetQty), this);
        quickSelectBtn->setCursor(Qt::PointingHandCursor);
        quickSelectBtn->setStyleSheet("QPushButton { background-color: #f0fdf4; border: 1px solid #86efac; border-radius: 4px; padding: 5px 12px; font-weight: 600; color: #166534; } QPushButton:hover { background-color: #dcfce7; }");
        filterBar->addWidget(quickSelectBtn);
    } else {
        quickSelectBtn = nullptr;
    }

    selectAllBtn = new QPushButton("Chọn tất cả", this);
    deselectAllBtn = new QPushButton("Bỏ chọn", this);
    filterBar->addWidget(selectAllBtn);
    filterBar->addWidget(deselectAllBtn);
    mainLayout->addLayout(filterBar);

    unitsTable = new QTableWidget(this);
    unitsTable->setColumnCount(4);
    unitsTable->setHorizontalHeaderLabels({"STT", "Số Serial (SN)", "Trạng thái", "Tình trạng"});
    unitsTable->setAlternatingRowColors(true);
    unitsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    unitsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    unitsTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    unitsTable->verticalHeader()->setVisible(false);
    unitsTable->verticalHeader()->setDefaultSectionSize(32);
    unitsTable->setColumnWidth(0, 50);
    unitsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    unitsTable->setColumnWidth(2, 140);
    unitsTable->setColumnWidth(3, 160);
    mainLayout->addWidget(unitsTable, 1);

    selectionCountLabel = new QLabel("Đã chọn: 0 đơn vị (Kéo chuột hoặc nhấn Shift/Ctrl để chọn nhiều dòng).", this);
    selectionCountLabel->setStyleSheet("font-weight: 600; color: #1e40af; font-size: 12px;");
    mainLayout->addWidget(selectionCountLabel);

    auto* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();

    cancelBtn = new QPushButton("Hủy bỏ", this);
    cancelBtn->setObjectName("cancelBtn");
    confirmBtn = new QPushButton("🚀 Xác nhận chọn", this);
    confirmBtn->setStyleSheet("QPushButton { background-color: #2563eb; color: #ffffff; border: none; border-radius: 6px; padding: 7px 18px; font-size: 13px; font-weight: 600; } QPushButton:hover { background-color: #1d4ed8; }");

    btnLayout->addWidget(cancelBtn);
    btnLayout->addWidget(confirmBtn);
    mainLayout->addLayout(btnLayout);

    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(confirmBtn, &QPushButton::clicked, [this]() {
        selectedSerials.clear();
        QModelIndexList selectedRows = unitsTable->selectionModel()->selectedRows();
        for (const auto& idx : selectedRows) {
            int r = idx.row();
            if (r >= 0 && r < unitsTable->rowCount()) {
                auto* it = unitsTable->item(r, 1);
                if (it) selectedSerials.push_back(it->text().trimmed().toStdString());
            }
        }
        if (selectedSerials.empty()) {
            QMessageBox::warning(this, "Chưa chọn linh kiện", "Vui lòng kéo chuột hoặc chọn ít nhất một linh kiện trong bảng.");
            return;
        }
        if (targetQty > 0 && static_cast<int>(selectedSerials.size()) > targetQty) {
            auto ans = QMessageBox::question(this, "Xác nhận số lượng",
                QString("Bạn đã chọn %1 cái, nhiều hơn số lượng cần xuất (%2 cái).\nBạn có chắc chắn muốn tiếp tục không?")
                    .arg(selectedSerials.size()).arg(targetQty),
                QMessageBox::Yes | QMessageBox::No);
            if (ans != QMessageBox::Yes) return;
        }
        accept();
    });

    if (quickSelectBtn) {
        connect(quickSelectBtn, &QPushButton::clicked, [this]() {
            unitsTable->blockSignals(true);
            unitsTable->setUpdatesEnabled(false);
            unitsTable->clearSelection();
            int limit = targetQty;
            QItemSelection selection;
            for (int r = 0; r < unitsTable->rowCount() && limit > 0; ++r) {
                if (!unitsTable->isRowHidden(r)) {
                    selection.select(unitsTable->model()->index(r, 0), unitsTable->model()->index(r, unitsTable->columnCount() - 1));
                    limit--;
                }
            }
            unitsTable->selectionModel()->select(selection, QItemSelectionModel::Select);
            unitsTable->blockSignals(false);
            unitsTable->setUpdatesEnabled(true);
            updateSelectionCount();
        });
    }

    connect(selectAllBtn, &QPushButton::clicked, [this]() {
        unitsTable->blockSignals(true);
        unitsTable->setUpdatesEnabled(false);
        unitsTable->selectAll();
        unitsTable->blockSignals(false);
        unitsTable->setUpdatesEnabled(true);
        updateSelectionCount();
    });

    connect(deselectAllBtn, &QPushButton::clicked, [this]() {
        unitsTable->blockSignals(true);
        unitsTable->setUpdatesEnabled(false);
        unitsTable->clearSelection();
        unitsTable->blockSignals(false);
        unitsTable->setUpdatesEnabled(true);
        updateSelectionCount();
    });

    connect(searchInput, &QLineEdit::textChanged, [this](const QString&) {
        filterTable();
    });
}

void OutboundProductUnitPickerDialog::loadCandidates()
{
    if (!db || prodId <= 0) return;
    candidateList.clear();

    Vector<string> exVec;
    for (const auto& s : excludeList) exVec.push_back(s);
    Vector<Record> candRecs;
    user_query::get_candidate_units_for_order_dispatch(db, prodId, sourceCode, exVec, candRecs);

    for (size_t i = 0; i < candRecs.size(); ++i) {
        const auto& r = candRecs[i];
        std::string st = r.has("status") && std::holds_alternative<std::string>(r.get("status")) ? std::get<std::string>(r.get("status")) : "";
        std::string sn = r.has("serial") && std::holds_alternative<std::string>(r.get("serial")) ? std::get<std::string>(r.get("serial")) : "";
        int uid = r.has("unit_id") && std::holds_alternative<int>(r.get("unit_id")) ? std::get<int>(r.get("unit_id")) : 0;

        bool eligible = false;
        if (txnType == "SELLING" || txnType == "SEL") {
            eligible = (st == "AVAILABLE");
        } else if (txnType == "WARRANTY_RETURN" || txnType == "WRT") {
            eligible = (st == "WARRANTY" || st == "SCRAPPED");
        } else if (txnType == "WARRANTY_REPLACEMENT_TO_CUSTOMER" || txnType == "WRC") {
            eligible = (st == "AVAILABLE" || st == "WARRANTY");
        } else if (txnType == "ADJUSTMENT_OUT" || txnType == "ADJ") {
            eligible = (st != "OUT");
        } else {
            eligible = (st != "OUT");
        }

        if (!eligible) continue;

        candidateList.push_back({uid, sn, st});
    }

    filterTable();

    connect(unitsTable->selectionModel(), &QItemSelectionModel::selectionChanged, [this]() {
        updateSelectionCount();
    });

    // Auto quick-select if targetQty is specified
    if (targetQty > 0 && !candidateList.empty()) {
        int limit = std::min(targetQty, static_cast<int>(candidateList.size()));
        if (limit > 0) {
            unitsTable->blockSignals(true);
            unitsTable->setUpdatesEnabled(false);
            QItemSelection selection;
            selection.select(unitsTable->model()->index(0, 0), unitsTable->model()->index(limit - 1, unitsTable->columnCount() - 1));
            unitsTable->selectionModel()->select(selection, QItemSelectionModel::Select);
            unitsTable->blockSignals(false);
            unitsTable->setUpdatesEnabled(true);
            updateSelectionCount();
        }
    }
}

void OutboundProductUnitPickerDialog::filterTable()
{
    const QStringList tokens = SearchMatch::tokenize(searchInput ? searchInput->text() : QString());
    std::vector<const CandidateRow*> visible;
    for (const auto& c : candidateList) {
        if (!SearchMatch::matchesTokens(tokens, {QString::fromStdString(c.serial)})) continue;
        visible.push_back(&c);
    }

    unitsTable->blockSignals(true);
    unitsTable->setUpdatesEnabled(false);
    unitsTable->setRowCount(static_cast<int>(visible.size()));
    for (int r = 0; r < static_cast<int>(visible.size()); ++r) {
        const auto* c = visible[r];
        auto* itStt = new QTableWidgetItem(QString::number(r + 1));
        itStt->setTextAlignment(Qt::AlignCenter);

        auto* itSn = new QTableWidgetItem(QString::fromStdString(c->serial));
        itSn->setFont(QFont("Consolas", font().pointSize(), QFont::Bold));

        auto* itSt = new QTableWidgetItem(translateUnitStatus(QString::fromStdString(c->status)));
        itSt->setTextAlignment(Qt::AlignCenter);
        itSt->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        if (c->status == "AVAILABLE") itSt->setForeground(QColor("#16a34a"));
        else if (c->status == "WARRANTY") itSt->setForeground(QColor("#d97706"));
        else if (c->status == "SCRAPPED") itSt->setForeground(QColor("#dc2626"));

        QString noteStr = "Sẵn sàng xuất kho";
        if (c->status == "WARRANTY") noteStr = "Hàng bảo hành";
        else if (c->status == "SCRAPPED") noteStr = "Lỗi/hỏng";
        auto* itNote = new QTableWidgetItem(noteStr);
        if (c->status == "AVAILABLE") itNote->setForeground(QColor("#15803d"));
        else if (c->status == "WARRANTY") itNote->setForeground(QColor("#b45309"));
        else if (c->status == "SCRAPPED") itNote->setForeground(QColor("#b91c1c"));

        unitsTable->setItem(r, 0, itStt);
        unitsTable->setItem(r, 1, itSn);
        unitsTable->setItem(r, 2, itSt);
        unitsTable->setItem(r, 3, itNote);
    }
    unitsTable->blockSignals(false);
    unitsTable->setUpdatesEnabled(true);
    updateSelectionCount();
}

void OutboundProductUnitPickerDialog::updateSelectionCount()
{
    int count = unitsTable->selectionModel() ? unitsTable->selectionModel()->selectedRows().size() : 0;
    QString txt = QString("Đã chọn: %1 / %2 cái tồn kho").arg(count).arg(candidateList.size());
    if (targetQty > 0) {
        txt += QString(" (Cần xuất: %1 cái)").arg(targetQty);
    }
    txt += " (Kéo chuột hoặc nhấn Shift/Ctrl để chọn nhiều dòng).";
    selectionCountLabel->setText(txt);
}

// ============================================================================
// 5b. SimulationToolDialog (Testing Tools & Hardware Simulator - Rule 7.2)
// ============================================================================

SimulationToolDialog::SimulationToolDialog(
    HubType type,
    Database* database,
    int logisticsId,
    const QString& batchCode,
    const std::string& txnType,
    const std::vector<std::pair<int, QString>>& orderProducts,
    UnitEntryDialog* entryDialog,
    QWidget* parent
)
    : QDialog(parent),
      hubType(type),
      db(database),
      logId(logisticsId),
      batchCodeStr(batchCode),
      transactionType(txnType),
      products(orderProducts),
      entryDlg(entryDialog),
      productFilterCombo(nullptr),
      onlyEligibleCheck(nullptr),
      searchSerialInput(nullptr),
      selectAllBtn(nullptr),
      deselectAllBtn(nullptr),
      unitsTable(nullptr),
      selectionSummaryLabel(nullptr),
      confirmBtn(nullptr),
      generatedSerialDisplay(nullptr),
      genSingleSerialBtn(nullptr),
      fillToEntryBtn(nullptr),
      recordNowBtn(nullptr),
      batchMissingSummaryLabel(nullptr),
      batchAutoReceiveBtn(nullptr)
{
    setWindowTitle("🧪 Bộ Công Cụ Giả Lập & Kiểm Thử Nghiệp Vụ - Đợt: " + batchCodeStr);
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint | Qt::WindowMinimizeButtonHint);
    if (parent) {
        resize(parent->size() * 0.9);
    } else {
        resize(920, 600);
    }
    setMinimumSize(820, 480);
    setStyleSheet(commonDialogStyleSheet());

    setupUI();
    loadCandidateUnits();
    updateMissingSummary();
}

bool SimulationToolDialog::isUnitEligible(const std::string& status) const
{
    if (hubType == HubType::OUTBOUND) {
        if (status == "OUT") return false;
        if (transactionType == "SELLING" || transactionType == "SEL") return (status == "AVAILABLE");
        if (transactionType == "WARRANTY_RETURN" || transactionType == "WRT") return (status == "SCRAPPED" || status == "WARRANTY");
        if (transactionType == "WARRANTY_REPLACEMENT_TO_CUSTOMER" || transactionType == "WRC") return (status == "AVAILABLE" || status == "WARRANTY");
        return (status != "OUT");
    } else {
        if (transactionType == "ADJUSTMENT_IN" || transactionType == "ADJ") return (status == "OUT");
        bool isNew = (transactionType == "PURCHASING" || transactionType == "PUR" ||
                      transactionType == "WARRANTY_REPLACEMENT" || transactionType == "WRP");
        if (isNew) return false;
        return (status == "OUT");
    }
}

QString SimulationToolDialog::getEligibilityReason(const std::string& status) const
{
    if (hubType == HubType::OUTBOUND) {
        if (status == "OUT") return "❌ Đã ở trạng thái Đã xuất kho";
        if (transactionType == "SELLING" || transactionType == "SEL")
            return (status == "AVAILABLE") ? "✅ Hợp lệ (Khả dụng)" : "❌ Cần trạng thái Khả dụng";
        if (transactionType == "WARRANTY_RETURN" || transactionType == "WRT")
            return (status == "SCRAPPED" || status == "WARRANTY") ? "✅ Hợp lệ (Bảo hành / Lỗi/hỏng)" : "❌ Cần Bảo hành hoặc Lỗi/hỏng";
        if (transactionType == "WARRANTY_REPLACEMENT_TO_CUSTOMER" || transactionType == "WRC")
            return (status == "AVAILABLE" || status == "WARRANTY") ? "✅ Hợp lệ (Khả dụng / Bảo hành)" : "❌ Cần Khả dụng hoặc Bảo hành";
        return (status != "OUT") ? "✅ Hợp lệ" : "❌ Không thể xuất";
    } else {
        if (transactionType == "ADJUSTMENT_IN" || transactionType == "ADJ")
            return (status == "OUT") ? "✅ Hợp lệ tái phát hiện (Đang ở ngoài kho)" : "❌ Đang trong kho (Chỉ nhận lại linh kiện đã xuất)";
        bool isNew = (transactionType == "PURCHASING" || transactionType == "PUR" ||
                      transactionType == "WARRANTY_REPLACEMENT" || transactionType == "WRP");
        if (isNew) return "ℹ️ Đơn mua mới yêu cầu Serial mới (Không xuất/nhập lại)";
        return (status == "OUT") ? "✅ Hợp lệ để nhận lại (Đang ở ngoài kho)" : "❌ Chưa xuất khỏi kho";
    }
}

void SimulationToolDialog::setupUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 10, 10, 10);
    mainLayout->setSpacing(8);

    auto* headerBox = new QFrame(this);
    headerBox->setObjectName("simHeaderBox");
    headerBox->setStyleSheet(
        "QFrame#simHeaderBox { background-color: #f5f3ff; border: 1px solid #ddd6fe; border-radius: 6px; padding: 6px 10px; }"
        "QFrame#simHeaderBox QLabel { border: none; padding: 0; background: transparent; }"
    );
    auto* headerLayout = new QHBoxLayout(headerBox);
    headerLayout->setContentsMargins(6, 2, 6, 2);

    auto* titleLbl = new QLabel(
        "🧪 <b>BỘ CÔNG CỤ GIẢ LẬP & KIỂM THỬ NGHIỆP VỤ</b> &nbsp;&nbsp;|&nbsp;&nbsp; "
        "<span style='color: #6d28d9;'>Dành cho kiểm thử viên / Test không cần máy quét</span>",
        headerBox
    );
    titleLbl->setStyleSheet("font-size: 13px; color: #4c1d95; border: none; padding: 0; background: transparent;");
    headerLayout->addWidget(titleLbl);
    headerLayout->addStretch();
    mainLayout->addWidget(headerBox);

    auto* tabWidget = new QTabWidget(this);
    tabWidget->setStyleSheet(
        "QTabWidget::pane { border: none; border-top: 1px solid #cbd5e1; background: transparent; padding-top: 4px; }"
        "QTabBar::tab { background-color: #f1f5f9; color: #475569; font-weight: 600; font-size: 12px; padding: 7px 18px; border-top-left-radius: 6px; border-top-right-radius: 6px; margin-right: 2px; }"
        "QTabBar::tab:selected { background-color: #ffffff; color: #7c3aed; border-bottom: 2px solid #7c3aed; }"
    );

    // ==========================================
    // TAB 1: 📦 Chọn từ kho (Linh kiện tồn kho)
    // ==========================================
    auto* tab1 = new QWidget(tabWidget);
    auto* tab1Layout = new QVBoxLayout(tab1);
    tab1Layout->setContentsMargins(6, 8, 6, 4);
    tab1Layout->setSpacing(8);

    bool isNewAcquisition = (hubType == HubType::INBOUND &&
        (transactionType == "PURCHASING" || transactionType == "PUR" ||
         transactionType == "WARRANTY_REPLACEMENT" || transactionType == "WRP"));
    if (isNewAcquisition) {
        auto* infoBanner = new QLabel(
            "ℹ️ <b>Lưu ý nghiệp vụ:</b> Đơn mua hàng mới (PUR) / đổi mới BH (WRP) yêu cầu các mã Serial mới chưa từng có trong kho.<br>"
            "Để tạo linh kiện mới, hãy chuyển sang tab <b>'⚡ Sinh Mã & Tạo Hàng Loạt'</b>.",
            tab1
        );
        infoBanner->setStyleSheet(
            "background-color: #eff6ff; border: 1px solid #bfdbfe; border-radius: 6px; padding: 8px 12px; color: #1e40af; font-size: 12px;"
        );
        tab1Layout->addWidget(infoBanner);
    }

    auto* filterLayout = new QHBoxLayout();
    filterLayout->setSpacing(8);

    auto* prodLbl = new QLabel("Lọc sản phẩm:", tab1);
    prodLbl->setStyleSheet("font-weight: 600; color: #334155;");
    filterLayout->addWidget(prodLbl);

    productFilterCombo = new QComboBox(tab1);
    productFilterCombo->addItem("Tất cả sản phẩm trong đợt", -1);
    for (const auto& p : products) {
        productFilterCombo->addItem(p.second, p.first);
    }
    connect(productFilterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), [this](int) { filterTable(); });
    filterLayout->addWidget(productFilterCombo, 1);

    searchSerialInput = new QLineEdit(tab1);
    searchSerialInput->setPlaceholderText("🔍 Tìm mã serial...");
    searchSerialInput->setClearButtonEnabled(true);
    searchSerialInput->setMaximumWidth(180);
    connect(searchSerialInput, &QLineEdit::textChanged, [this](const QString&) { filterTable(); });
    filterLayout->addWidget(searchSerialInput);

    onlyEligibleCheck = new QCheckBox("Chỉ hợp lệ", tab1);
    onlyEligibleCheck->setChecked(!isNewAcquisition);
    onlyEligibleCheck->setStyleSheet("font-weight: 600; color: #334155;");
    connect(onlyEligibleCheck, &QCheckBox::toggled, [this](bool) { filterTable(); });
    filterLayout->addWidget(onlyEligibleCheck);

    selectAllBtn = new QPushButton("✓ Chọn tất cả hợp lệ", tab1);
    selectAllBtn->setCursor(Qt::PointingHandCursor);
    selectAllBtn->setStyleSheet(
        "QPushButton { background-color: #f1f5f9; border: 1px solid #cbd5e1; border-radius: 4px; padding: 5px 12px; font-weight: 600; color: #0f172a; }"
        "QPushButton:hover { background-color: #e2e8f0; }"
    );
    connect(selectAllBtn, &QPushButton::clicked, this, &SimulationToolDialog::onSelectAllEligible);
    filterLayout->addWidget(selectAllBtn);

    deselectAllBtn = new QPushButton("Bỏ chọn", tab1);
    deselectAllBtn->setCursor(Qt::PointingHandCursor);
    deselectAllBtn->setStyleSheet(
        "QPushButton { background-color: #f8fafc; border: 1px solid #e2e8f0; border-radius: 4px; padding: 5px 10px; font-weight: 500; color: #64748b; }"
        "QPushButton:hover { background-color: #f1f5f9; }"
    );
    connect(deselectAllBtn, &QPushButton::clicked, this, &SimulationToolDialog::onDeselectAll);
    filterLayout->addWidget(deselectAllBtn);

    tab1Layout->addLayout(filterLayout);

    unitsTable = new QTableWidget(tab1);
    unitsTable->setColumnCount(5);
    unitsTable->setHorizontalHeaderLabels({"Mã Serial", "Tên sản phẩm", "Mã sản phẩm", "Trạng thái", "Điều kiện"});
    unitsTable->setAlternatingRowColors(true);
    unitsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    unitsTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    unitsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    unitsTable->verticalHeader()->setVisible(false);
    unitsTable->verticalHeader()->setDefaultSectionSize(32);
    unitsTable->horizontalHeader()->setStretchLastSection(true);
    unitsTable->setColumnWidth(0, 140);
    unitsTable->setColumnWidth(1, 220);
    unitsTable->setColumnWidth(2, 185);
    unitsTable->setColumnWidth(3, 110);
    unitsTable->setStyleSheet(
        "QTableWidget { background-color: #ffffff; alternate-background-color: #f8fafc; border: 1px solid #cbd5e1; border-radius: 6px; font-size: 13px; }"
        "QHeaderView::section { background-color: #f1f5f9; color: #334155; font-weight: 600; padding: 7px 10px; border: none; border-bottom: 2px solid #cbd5e1; }"
    );
    connect(unitsTable, &QTableWidget::itemSelectionChanged, this, &SimulationToolDialog::onSelectionChanged);
    tab1Layout->addWidget(unitsTable, 1);

    auto* tab1Bottom = new QHBoxLayout();
    selectionSummaryLabel = new QLabel("👉 Đã chọn 0 linh kiện", tab1);
    selectionSummaryLabel->setStyleSheet("font-weight: 600; color: #64748b;");
    tab1Bottom->addWidget(selectionSummaryLabel);
    tab1Bottom->addStretch();

    confirmBtn = new QPushButton("✓ Đưa các linh kiện đã chọn vào đợt", tab1);
    confirmBtn->setObjectName("saveBtn");
    confirmBtn->setCursor(Qt::PointingHandCursor);
    confirmBtn->setEnabled(false);
    connect(confirmBtn, &QPushButton::clicked, this, &SimulationToolDialog::onConfirmCandidates);
    tab1Bottom->addWidget(confirmBtn);

    tab1Layout->addLayout(tab1Bottom);
    tabWidget->addTab(tab1, "📦 Chọn Từ Kho (Linh kiện có sẵn)");

    // ==========================================
    // TAB 2: ⚡ Sinh mã & Hàng loạt (Testing Tools)
    // ==========================================
    auto* tab2 = new QWidget(tabWidget);
    auto* tab2Layout = new QVBoxLayout(tab2);
    tab2Layout->setContentsMargins(14, 14, 14, 14);
    tab2Layout->setSpacing(14);

    // Group 1: Single random serial generator
    auto* genBox = new QGroupBox("🎲 Sinh 1 mã Serial ngẫu nhiên (Chuẩn SN-XXXXXXX)", tab2);
    genBox->setStyleSheet("QGroupBox { font-weight: bold; color: #1e293b; }");
    auto* genLayout = new QVBoxLayout(genBox);
    genLayout->setContentsMargins(12, 12, 12, 12);
    genLayout->setSpacing(10);

    auto* genRow = new QHBoxLayout();
    generatedSerialDisplay = new QLineEdit(genBox);
    generatedSerialDisplay->setReadOnly(true);
    generatedSerialDisplay->setPlaceholderText("Bấm 'Sinh mã mới' để tạo serial hợp lệ...");
    generatedSerialDisplay->setFont(QFont("Consolas", 12, QFont::Bold));
    generatedSerialDisplay->setStyleSheet("padding: 6px 10px; background-color: #f8fafc; border: 1.5px solid #cbd5e1; border-radius: 5px; color: #1e293b;");
    genRow->addWidget(generatedSerialDisplay, 1);

    genSingleSerialBtn = new QPushButton("🎲 Sinh mã mới", genBox);
    genSingleSerialBtn->setCursor(Qt::PointingHandCursor);
    genSingleSerialBtn->setStyleSheet(
        "QPushButton { background-color: #f1f5f9; border: 1px solid #cbd5e1; border-radius: 5px; padding: 7px 16px; font-weight: 600; color: #1e293b; }"
        "QPushButton:hover { background-color: #e2e8f0; }"
    );
    connect(genSingleSerialBtn, &QPushButton::clicked, this, &SimulationToolDialog::onGenerateSingleRandomSerial);
    genRow->addWidget(genSingleSerialBtn);

    fillToEntryBtn = new QPushButton("➡️ Điền sang ô quét mã", genBox);
    fillToEntryBtn->setCursor(Qt::PointingHandCursor);
    fillToEntryBtn->setEnabled(false);
    fillToEntryBtn->setStyleSheet(
        "QPushButton { background-color: #eff6ff; border: 1px solid #93c5fd; border-radius: 5px; padding: 7px 16px; font-weight: 600; color: #1d4ed8; }"
        "QPushButton:hover { background-color: #dbeafe; }"
    );
    connect(fillToEntryBtn, &QPushButton::clicked, this, &SimulationToolDialog::onFillSerialToEntry);
    genRow->addWidget(fillToEntryBtn);

    recordNowBtn = new QPushButton("⚡ Giả lập quét vào đợt (Nhập mềm)", genBox);
    recordNowBtn->setCursor(Qt::PointingHandCursor);
    recordNowBtn->setToolTip("Đưa mã Serial này vào danh sách chờ lưu của đợt nhập (chưa ghi vào hệ thống)");
    recordNowBtn->setEnabled(false);
    recordNowBtn->setStyleSheet(
        "QPushButton { background-color: #16a34a; border: none; border-radius: 5px; padding: 7px 16px; font-weight: 600; color: #ffffff; }"
        "QPushButton:hover { background-color: #15803d; }"
    );
    connect(recordNowBtn, &QPushButton::clicked, this, &SimulationToolDialog::onDirectRecordGeneratedSerial);
    genRow->addWidget(recordNowBtn);

    genLayout->addLayout(genRow);
    tab2Layout->addWidget(genBox);

    // Group 2: Batch auto-generator
    auto* batchBox = new QGroupBox("⚡ Sinh hàng loạt linh kiện mới (Tự động nhận đủ số lượng đợt)", tab2);
    batchBox->setStyleSheet("QGroupBox { font-weight: bold; color: #1e293b; }");
    auto* batchLayout = new QVBoxLayout(batchBox);
    batchLayout->setContentsMargins(12, 12, 12, 12);
    batchLayout->setSpacing(10);

    batchMissingSummaryLabel = new QLabel(batchBox);
    batchMissingSummaryLabel->setWordWrap(true);
    batchMissingSummaryLabel->setStyleSheet("font-size: 13px; color: #334155; line-height: 1.4;");
    batchLayout->addWidget(batchMissingSummaryLabel);

    batchAutoReceiveBtn = new QPushButton("⚡ Sinh && Nhận đủ toàn bộ số lượng còn thiếu", batchBox);
    batchAutoReceiveBtn->setCursor(Qt::PointingHandCursor);
    batchAutoReceiveBtn->setStyleSheet(
        "QPushButton { background-color: #7c3aed; border: none; border-radius: 6px; padding: 9px 20px; font-size: 13px; font-weight: 600; color: #ffffff; }"
        "QPushButton:hover { background-color: #6d28d9; }"
        "QPushButton:pressed { background-color: #5b21b6; }"
    );
    connect(batchAutoReceiveBtn, &QPushButton::clicked, this, &SimulationToolDialog::onBatchAutoGenerate);
    batchLayout->addWidget(batchAutoReceiveBtn);

    tab2Layout->addWidget(batchBox);
    tab2Layout->addStretch();
    tabWidget->addTab(tab2, "⚡ Sinh Mã && Tạo Hàng Loạt (Công cụ kiểm thử)");

    mainLayout->addWidget(tabWidget, 1);

    auto* closeRow = new QHBoxLayout();
    closeRow->addStretch();
    auto* closeBtn = new QPushButton("Đóng cửa sổ test", this);
    closeBtn->setObjectName("cancelBtn");
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::hide);
    closeRow->addWidget(closeBtn);
    mainLayout->addLayout(closeRow);
}

void SimulationToolDialog::loadCandidateUnits()
{
    if (!db) return;
    candidates.clear();

    Vector<int> pids;
    for (const auto& p : products) {
        if (p.first > 0) {
            pids.push_back(p.first);
        }
    }
    Vector<Record> recs;
    user_query::get_candidate_units_for_order(db, pids, recs);

    for (size_t i = 0; i < recs.size(); ++i) {
        const auto& r = recs[i];
        CandidateUnit c;
        c.unitId = r.has("unit_id") && std::holds_alternative<int>(r.get("unit_id")) ? std::get<int>(r.get("unit_id")) : 0;
        c.serial = r.has("serial") && std::holds_alternative<std::string>(r.get("serial")) ? std::get<std::string>(r.get("serial")) : "";
        c.productId = r.has("product_id") && std::holds_alternative<int>(r.get("product_id")) ? std::get<int>(r.get("product_id")) : 0;
        c.productName = r.has("product_name") && std::holds_alternative<std::string>(r.get("product_name")) ? std::get<std::string>(r.get("product_name")) : "";
        c.productCode = r.has("product_code") && std::holds_alternative<std::string>(r.get("product_code")) ? std::get<std::string>(r.get("product_code")) : "";
        c.status = r.has("status") && std::holds_alternative<std::string>(r.get("status")) ? std::get<std::string>(r.get("status")) : "";
        c.isEligible = isUnitEligible(c.status);
        c.reason = getEligibilityReason(c.status);
        if (entryDlg && entryDlg->isSerialInPendingOutbound(c.serial)) {
            c.isEligible = false;
            c.reason = "⏳ Đã chọn chờ xuất";
        }
        candidates.push_back(std::move(c));
    }

    filterTable();
}

void SimulationToolDialog::filterTable()
{
    int filterPid = productFilterCombo ? productFilterCombo->currentData().toInt() : -1;
    bool onlyEligible = onlyEligibleCheck && onlyEligibleCheck->isChecked();
    const QStringList tokens = SearchMatch::tokenize(searchSerialInput ? searchSerialInput->text() : QString());

    std::vector<const CandidateUnit*> displayList;
    for (const auto& c : candidates) {
        if (filterPid > 0 && c.productId != filterPid) continue;
        if (onlyEligible && !c.isEligible) continue;
        if (!SearchMatch::matchesTokens(tokens, {
                QString::fromStdString(c.serial),
                QString::fromStdString(c.productCode),
                QString::fromStdString(c.productName)
            })) continue;
        displayList.push_back(&c);
    }

    unitsTable->blockSignals(true);
    unitsTable->setUpdatesEnabled(false);
    unitsTable->setRowCount(static_cast<int>(displayList.size()));
    for (int r = 0; r < static_cast<int>(displayList.size()); ++r) {
        const auto* c = displayList[r];

        auto* itSn = new QTableWidgetItem(QString::fromStdString(c->serial));
        itSn->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        itSn->setData(Qt::UserRole, c->productId);
        itSn->setData(Qt::UserRole + 1, c->isEligible);

        auto* itPn = new QTableWidgetItem(QString::fromStdString(c->productName));
        auto* itPc = new QTableWidgetItem(QString::fromStdString(c->productCode));

        auto* itSt = new QTableWidgetItem(translateUnitStatus(QString::fromStdString(c->status)));
        itSt->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        if (c->status == "AVAILABLE") itSt->setForeground(QBrush(QColor("#16a34a")));
        else if (c->status == "WARRANTY") itSt->setForeground(QBrush(QColor("#d97706")));
        else if (c->status == "SCRAPPED") itSt->setForeground(QBrush(QColor("#9333ea")));
        else if (c->status == "OUT") itSt->setForeground(QBrush(QColor("#dc2626")));

        auto* itRe = new QTableWidgetItem(c->reason);
        if (c->isEligible) {
            itRe->setForeground(QBrush(QColor("#15803d")));
            itRe->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        } else {
            itRe->setForeground(QBrush(QColor("#64748b")));
        }

        unitsTable->setItem(r, 0, itSn);
        unitsTable->setItem(r, 1, itPn);
        unitsTable->setItem(r, 2, itPc);
        unitsTable->setItem(r, 3, itSt);
        unitsTable->setItem(r, 4, itRe);
    }
    unitsTable->blockSignals(false);
    unitsTable->setUpdatesEnabled(true);
    onSelectionChanged();
}

void SimulationToolDialog::onSelectionChanged()
{
    auto selectedItems = unitsTable->selectedItems();
    std::unordered_set<int> rowSet;
    for (const auto* it : selectedItems) {
        rowSet.insert(it->row());
    }

    int eligibleCount = 0;
    for (int r : rowSet) {
        auto* it = unitsTable->item(r, 0);
        if (it && it->data(Qt::UserRole + 1).toBool()) {
            eligibleCount++;
        }
    }

    selectionSummaryLabel->setText(
        eligibleCount > 0
            ? QString("👉 Đã chọn <b>%1</b> linh kiện hợp lệ").arg(eligibleCount)
            : "👉 Chưa chọn linh kiện hợp lệ nào"
    );
    selectionSummaryLabel->setStyleSheet(eligibleCount > 0 ? "font-weight: 600; color: #16a34a;" : "font-weight: 500; color: #64748b;");
    confirmBtn->setEnabled(eligibleCount > 0);
}

void SimulationToolDialog::onSelectAllEligible()
{
    unitsTable->blockSignals(true);
    unitsTable->setUpdatesEnabled(false);
    unitsTable->clearSelection();
    QItemSelection selection;
    for (int r = 0; r < unitsTable->rowCount(); ++r) {
        auto* it = unitsTable->item(r, 0);
        if (it && it->data(Qt::UserRole + 1).toBool()) {
            selection.select(unitsTable->model()->index(r, 0), unitsTable->model()->index(r, unitsTable->columnCount() - 1));
        }
    }
    unitsTable->selectionModel()->select(selection, QItemSelectionModel::Select);
    unitsTable->blockSignals(false);
    unitsTable->setUpdatesEnabled(true);
    onSelectionChanged();
}

void SimulationToolDialog::onDeselectAll()
{
    unitsTable->clearSelection();
    onSelectionChanged();
}

void SimulationToolDialog::onConfirmCandidates()
{
    if (!entryDlg) return;
    Vector<std::string> serials;
    auto selectedItems = unitsTable->selectedItems();
    std::unordered_set<int> rowSet;
    for (const auto* it : selectedItems) rowSet.insert(it->row());

    for (int r : rowSet) {
        auto* it = unitsTable->item(r, 0);
        if (it && it->data(Qt::UserRole + 1).toBool()) {
            serials.push_back(it->text().trimmed().toStdString());
        }
    }

    if (serials.empty()) return;
    entryDlg->onCandidateSerialsSelected(serials);
    loadCandidateUnits();
    updateMissingSummary();
}

void SimulationToolDialog::onGenerateSingleRandomSerial()
{
    if (!db) return;
    std::string sn = user_create::generateUniqueSerial(db);
    generatedSerialDisplay->setText(QString::fromStdString(sn));
    fillToEntryBtn->setEnabled(true);
    recordNowBtn->setEnabled(true);
}

void SimulationToolDialog::onFillSerialToEntry()
{
    QString sn = generatedSerialDisplay ? generatedSerialDisplay->text().trimmed() : "";
    if (sn.isEmpty() || !entryDlg) return;
    entryDlg->fillSerialInput(sn);
    entryDlg->showToast("➡️ Đã điền mã vào ô quét mã");
}

void SimulationToolDialog::onDirectRecordGeneratedSerial()
{
    QString sn = generatedSerialDisplay ? generatedSerialDisplay->text().trimmed() : "";
    if (sn.isEmpty() || !entryDlg) return;

    QString errMsg;
    bool ok = entryDlg->recordCustomSerial(sn, errMsg);
    if (ok) {
        onGenerateSingleRandomSerial(); // Generate the next one automatically
        updateMissingSummary();
    } else {
        QMessageBox::warning(this, "Không thể ghi nhận", errMsg);
    }
}

void SimulationToolDialog::onBatchAutoGenerate()
{
    if (!entryDlg) return;
    entryDlg->onBatchAutoGenerateUnits();
    updateMissingSummary();
}

void SimulationToolDialog::updateMissingSummary()
{
    if (!entryDlg) return;
    const auto& items = entryDlg->getBatchItems();
    int totalNeeded = 0;
    QStringList lines;
    for (const auto& itm : items) {
        int needed = itm.batchQty - itm.actualQty;
        if (needed > 0) {
            totalNeeded += needed;
            lines << QString(" • <b>[%1] %2</b>: Cần thêm <b>%3</b> cái (Đã có: %4 / %5)")
                .arg(itm.productCode, itm.productName)
                .arg(needed).arg(itm.actualQty).arg(itm.batchQty);
        }
    }

    if (totalNeeded > 0) {
        batchMissingSummaryLabel->setText(
            QString("Tiến độ: Còn thiếu tổng cộng <b>%1</b> cái theo định mức đợt:<br>%2")
                .arg(totalNeeded).arg(lines.join("<br>"))
        );
        batchAutoReceiveBtn->setEnabled(true);
    } else {
        batchMissingSummaryLabel->setText("✅ <b>Tuyệt vời!</b> Tất cả các mặt hàng trong đợt này đã ghi nhận đủ 100% số lượng.");
        batchAutoReceiveBtn->setEnabled(false);
    }
}

void SimulationToolDialog::refreshCandidateList()
{
    products = entryDlg ? entryDlg->getOrderProductsList() : products;
    if (productFilterCombo) {
        int cur = productFilterCombo->currentIndex();
        productFilterCombo->blockSignals(true);
        productFilterCombo->clear();
        productFilterCombo->addItem("Tất cả sản phẩm trong đợt", -1);
        for (const auto& p : products) {
            productFilterCombo->addItem(p.second, p.first);
        }
        if (cur >= 0 && cur < productFilterCombo->count()) productFilterCombo->setCurrentIndex(cur);
        productFilterCombo->blockSignals(false);
    }
    loadCandidateUnits();
    updateMissingSummary();
}

// ============================================================================
// 6. UnitEntryDialog (Physical Unit Management - Rule 4.4, 4.5, 7.2)
// ============================================================================

UnitEntryDialog::UnitEntryDialog(
    HubType type,
    Database* database,
    int logisticsId,
    const QString& batchCode,
    const QString& parentOrderCode,
    QWidget* parent)
    : QDialog(parent), hubType(type), db(database), logId(logisticsId),
      batchCodeStr(batchCode), parentOrderCodeStr(parentOrderCode),
      isLogisticsCompleted(false), hasModifiedUnits(false),
      toastOverlayLabel(nullptr), toastTimer(nullptr),
      mainTabWidget(nullptr), tabBatchOverview(nullptr),
      unifiedSerialInput(nullptr), recordDirectSerialBtn(nullptr),
      openSimulationToolsBtn(nullptr), batchOverviewTable(nullptr),
      batchUnitsTable(nullptr), batchUnitsCountLabel(nullptr),
      statusSummaryLabel(nullptr), saveChangesBtn(nullptr), closeBtn(nullptr),
      simulationDialog(nullptr)
{
    setWindowTitle(hubType == HubType::INBOUND
        ? "Quản Lý Nhận Hàng - Đợt: " + batchCodeStr
        : "Quản Lý Xuất Hàng - Đợt: " + batchCodeStr);
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint | Qt::WindowMinimizeButtonHint);
    setWindowState(Qt::WindowMaximized);
    if (parent) {
        resize(parent->size());
    } else {
        resize(1200, 800);
    }
    setMinimumSize(1020, 680);
    setStyleSheet(commonDialogStyleSheet());

    std::string initialSrcCode;
    if (db) {
        Record ord;
        if (user_query::get_order_by_code(db, parentOrderCodeStr.toStdString(), hubType == HubType::INBOUND, ord)) {
            transactionType = std::get<std::string>(ord.get("type"));
            parentOrderStatus = std::get<std::string>(ord.get("status"));
            initialSrcCode = std::get<std::string>(ord.get("source_code"));
        }
        isLogisticsCompleted = user_query::is_logistics_completed(
            db, batchCodeStr.toStdString(), hubType == HubType::INBOUND
        );
        if (parentOrderStatus == "COMPLETED" || parentOrderStatus == "CANCELLED") {
            isLogisticsCompleted = true;
        }
    }
    if (transactionType.empty()) {
        transactionType = (hubType == HubType::INBOUND) ? "PURCHASING" : "SELLING";
    }

    setupUI();
    loadBatchData();
    loadAllUnitsData();
    refreshAllViews(false);

    // Auto-preload verified units from check if this is an adjustment order
    if (db && !isLogisticsCompleted && stagedUnits.empty() && pendingInboundUnits.empty() && pendingOutboundUnits.empty()) {
        std::string srcCode = initialSrcCode;

        if (!srcCode.empty() && srcCode.rfind("CHK-", 0) == 0) {
            const Table* chkTbl = db->getTable("inventory_check");
            int chkId = 0;
            if (chkTbl) {
                for (const auto& c : chkTbl->view("check_code", Value(srcCode))) {
                    chkId = c.has("check_id") && holds_alternative<int>(c.get("check_id")) ? get<int>(c.get("check_id")) : 0;
                    break;
                }
            }
            if (chkId > 0) {
                Vector<Record> chkUnits;
                user_query::inventory_check_unit_query(db, chkId, chkUnits);
                    if (hubType == HubType::INBOUND) {
                        int preloadedCount = 0;
                        for (size_t i = 0; i < chkUnits.size(); ++i) {
                            const auto& cu = chkUnits[i];
                            int pid = cu.has("product_id") && std::holds_alternative<int>(cu.get("product_id"))
                                      ? std::get<int>(cu.get("product_id")) : 0;

                            std::string sysSt = cu.has("system_status") && !isNull(cu.get("system_status")) && std::holds_alternative<std::string>(cu.get("system_status"))
                                                ? std::get<std::string>(cu.get("system_status")) : "";
                            std::string scannedSt = cu.has("scanned_status") && !isNull(cu.get("scanned_status")) && std::holds_alternative<std::string>(cu.get("scanned_status"))
                                                    ? std::get<std::string>(cu.get("scanned_status")) : "";
                            std::string sn = cu.has("serial") && std::holds_alternative<std::string>(cu.get("serial"))
                                             ? std::get<std::string>(cu.get("serial")) : "";

                            bool isSurplus = (sysSt.empty() || sysSt == "OUT") &&
                                             (!scannedSt.empty() && scannedSt != "OUT" && scannedSt != "MISSING" && scannedSt != "UNCHECKED");
                            if (isSurplus && pid > 0 && !sn.empty()) {
                                QString errMsg;
                                if (recordPendingInboundSerial(pid, QString::fromStdString(sn), QString::fromStdString(scannedSt), errMsg, false)) {
                                    preloadedCount++;
                                }
                            }
                        }
                        if (preloadedCount > 0) {
                            showToast(QString("⚡ Tự động nạp %1 linh kiện thừa từ đợt kiểm kê %2 vào danh sách chờ lưu.")
                                      .arg(preloadedCount).arg(QString::fromStdString(srcCode)), true);
                        }
                    } else { // OUTBOUND
                        int preloadedCount = 0;
                        for (size_t i = 0; i < chkUnits.size(); ++i) {
                            const auto& cu = chkUnits[i];
                            int pid = cu.has("product_id") && std::holds_alternative<int>(cu.get("product_id"))
                                      ? std::get<int>(cu.get("product_id")) : 0;

                            std::string sysSt = cu.has("system_status") && !isNull(cu.get("system_status")) && std::holds_alternative<std::string>(cu.get("system_status"))
                                                ? std::get<std::string>(cu.get("system_status")) : "";
                            std::string scannedSt = cu.has("scanned_status") && !isNull(cu.get("scanned_status")) && std::holds_alternative<std::string>(cu.get("scanned_status"))
                                                    ? std::get<std::string>(cu.get("scanned_status")) : "";
                            std::string sn = cu.has("serial") && std::holds_alternative<std::string>(cu.get("serial"))
                                             ? std::get<std::string>(cu.get("serial")) : "";

                            bool isMissing = (!sysSt.empty() && sysSt != "OUT") &&
                                             (scannedSt.empty() || scannedSt == "OUT" || scannedSt == "MISSING" || scannedSt == "UNCHECKED");
                            if (isMissing && pid > 0 && !sn.empty()) {
                                QString errMsg;
                                if (recordPendingOutboundSerial(pid, QString::fromStdString(sn), errMsg)) {
                                    preloadedCount++;
                                }
                            }
                        }
                        if (preloadedCount > 0) {
                            showToast(QString("⚡ Tự động nạp %1 linh kiện hao hụt từ đợt kiểm kê %2 vào danh sách chờ xuất kho.")
                                      .arg(preloadedCount).arg(QString::fromStdString(srcCode)), true);
                        }
                    }
                }
            }
        }

    refreshAllViews(false);
    mainTabWidget->setCurrentIndex(0);
    updateSaveButtonState();
}

UnitEntryDialog::~UnitEntryDialog()
{
    if (simulationDialog) {
        simulationDialog->close();
        delete simulationDialog;
        simulationDialog = nullptr;
    }
}

void UnitEntryDialog::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);
    if (toastOverlayLabel && toastOverlayLabel->isVisible()) {
        toastOverlayLabel->move(width() - toastOverlayLabel->width() - 24, 20);
    }
}

void UnitEntryDialog::closeEvent(QCloseEvent* event)
{
    if (!pendingInboundUnits.empty()) {
        auto reply = QMessageBox::warning(
            this, "Cảnh báo thoát",
            QString("Bạn đang có <b>%1</b> linh kiện vừa nhập đang ở trạng thái <i>Chờ lưu</i>.<br><br>"
                    "Nếu thoát bây giờ, các linh kiện này sẽ <b>bị hủy bỏ và không được lưu vào hệ thống</b>.<br><br>"
                    "Bạn có chắc chắn muốn thoát và hủy bỏ không?")
                .arg(pendingInboundUnits.size()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No
        );
        if (reply != QMessageBox::Yes) {
            event->ignore();
            return;
        }
    }
    if (!pendingOutboundUnits.empty()) {
        auto reply = QMessageBox::warning(
            this, "Cảnh báo thoát",
            QString("Bạn đang có <b>%1</b> linh kiện vừa chọn đang ở trạng thái <i>Chờ xuất</i>.<br><br>"
                    "Nếu thoát bây giờ, các linh kiện đã chọn này sẽ <b>bị hủy bỏ và không được ghi nhận xuất kho</b>.<br><br>"
                    "Bạn có chắc chắn muốn thoát và hủy bỏ không?")
                .arg(pendingOutboundUnits.size()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No
        );
        if (reply != QMessageBox::Yes) {
            event->ignore();
            return;
        }
    }
    event->accept();
}

void UnitEntryDialog::reject()
{
    if (!pendingInboundUnits.empty()) {
        auto reply = QMessageBox::warning(
            this, "Cảnh báo thoát",
            QString("Bạn đang có <b>%1</b> linh kiện vừa nhập đang ở trạng thái <i>Chờ lưu</i>.<br><br>"
                    "Nếu thoát bây giờ, các linh kiện này sẽ <b>bị hủy bỏ và không được lưu vào hệ thống</b>.<br><br>"
                    "Bạn có chắc chắn muốn thoát và hủy bỏ không?")
                .arg(pendingInboundUnits.size()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No
        );
        if (reply != QMessageBox::Yes) {
            return;
        }
    }
    if (!pendingOutboundUnits.empty()) {
        auto reply = QMessageBox::warning(
            this, "Cảnh báo thoát",
            QString("Bạn đang có <b>%1</b> linh kiện vừa chọn đang ở trạng thái <i>Chờ xuất</i>.<br><br>"
                    "Nếu thoát bây giờ, các linh kiện đã chọn này sẽ <b>bị hủy bỏ và không được ghi nhận xuất kho</b>.<br><br>"
                    "Bạn có chắc chắn muốn thoát và hủy bỏ không?")
                .arg(pendingOutboundUnits.size()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No
        );
        if (reply != QMessageBox::Yes) {
            return;
        }
    }
    QDialog::reject();
}

void UnitEntryDialog::showToast(const QString& message, bool isSuccess)
{
    if (!toastOverlayLabel) {
        toastOverlayLabel = new QLabel(this);
        toastOverlayLabel->setWordWrap(true);
        toastOverlayLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }
    if (!toastTimer) {
        toastTimer = new QTimer(this);
        toastTimer->setSingleShot(true);
        connect(toastTimer, &QTimer::timeout, this, [this]() {
            if (toastOverlayLabel) toastOverlayLabel->hide();
        });
    }

    QString bgColor = isSuccess ? "#16a34a" : "#dc2626";
    toastOverlayLabel->setStyleSheet(
        QString("QLabel { background-color: %1; color: #ffffff; font-weight: 600; font-size: 13px; "
                "border-radius: 8px; padding: 10px 16px; border: 1px solid rgba(255,255,255,0.25); }").arg(bgColor)
    );
    toastOverlayLabel->setText(message);
    toastOverlayLabel->adjustSize();
    toastOverlayLabel->move(width() - toastOverlayLabel->width() - 24, 20);
    toastOverlayLabel->raise();
    toastOverlayLabel->show();

    toastTimer->start(2800);
}

QStringList UnitEntryDialog::getAllowedStatusOptions() const
{
    if (hubType == HubType::OUTBOUND) {
        return QStringList{"OUT"};
    }

    if (transactionType == "PURCHASING" || transactionType == "PUR") {
        return QStringList{"AVAILABLE", "SCRAPPED"};
    }
    if (transactionType == "WARRANTY_CHECKING" || transactionType == "WCK") {
        return QStringList{"WARRANTY"};
    }
    if (transactionType == "WARRANTY_REPLACEMENT" || transactionType == "WRP") {
        return QStringList{"WARRANTY"};
    }
    return QStringList{"AVAILABLE", "WARRANTY", "SCRAPPED"};
}

void UnitEntryDialog::setupUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 8, 10, 8);
    mainLayout->setSpacing(8);

    // Header info banner (thu nhỏ gọn gàng 1 dòng)
    auto* headerBox = new QFrame(this);
    headerBox->setObjectName("entryHeaderBox");
    headerBox->setStyleSheet("QFrame#entryHeaderBox { background-color: #f8fafc; border: 1px solid #e2e8f0; border-radius: 6px; padding: 4px 8px; } QFrame#entryHeaderBox QLabel { border: none; padding: 0; }");
    auto* headerLayout = new QHBoxLayout(headerBox);
    headerLayout->setContentsMargins(6, 2, 6, 2);
    headerLayout->setSpacing(8);

    QString viTxnType = UiLocalization::localizeOrderType(QString::fromStdString(transactionType));

    auto* titleText = new QLabel(
        QString("<b>Đợt:</b> %1 &nbsp;|&nbsp; <b>Mã đơn:</b> %2 &nbsp;|&nbsp; <b>Loại:</b> %3")
            .arg(batchCodeStr, parentOrderCodeStr, viTxnType),
        headerBox
    );
    titleText->setStyleSheet("font-size: 12px; color: #1e293b;");
    headerLayout->addWidget(titleText);

    std::string chkSrcCode;
    if (db) {
        Record ord;
        if (user_query::get_order_by_code(db, parentOrderCodeStr.toStdString(), hubType == HubType::INBOUND, ord)) {
            chkSrcCode = std::get<std::string>(ord.get("source_code"));
        }
    }

    if (!chkSrcCode.empty() && chkSrcCode.rfind("CHK-", 0) == 0) {
        orderSourceCode = chkSrcCode;
        auto* chkEyeBtn = new QPushButton(QString("👁️ Xem đợt kiểm (%1)").arg(QString::fromStdString(chkSrcCode)), headerBox);
        chkEyeBtn->setStyleSheet("background-color: #ffffff; color: #1e293b; border: 1px solid #cbd5e1; font-weight: 600; padding: 4px 10px; border-radius: 4px; font-size: 11px;");
        connect(chkEyeBtn, &QPushButton::clicked, [this, chkSrcCode]() {
            InventoryCheckInspectDialog::openInspector(db, QString::fromStdString(chkSrcCode), this, nullptr, hubType == HubType::INBOUND ? "INBOUND" : "OUTBOUND");
        });
        headerLayout->addWidget(chkEyeBtn);
    }

    headerLayout->addStretch();

    if (isLogisticsCompleted) {
        QString lockText = (parentOrderStatus == "COMPLETED" || parentOrderStatus == "CANCELLED")
                         ? QString("🔒 ĐÃ KHÓA THEO ĐƠN (%1)").arg(UiLocalization::localizeStatus(QString::fromStdString(parentOrderStatus)))
                         : "🔒 ĐÃ HOÀN THÀNH";
        auto* lockBadge = new QLabel(lockText, headerBox);
        lockBadge->setStyleSheet("background-color: #fee2e2; color: #991b1b; font-weight: bold; border-radius: 4px; padding: 3px 8px; font-size: 11px;");
        headerLayout->addWidget(lockBadge);
    }
    mainLayout->addWidget(headerBox);

    if (isLogisticsCompleted) {
        QString batchWord = (hubType == HubType::INBOUND) ? "đợt nhận hàng" : "đợt xuất hàng";
        QString bannerText = (parentOrderStatus == "COMPLETED" || parentOrderStatus == "CANCELLED")
            ? QString("ℹ️ <b>Chế độ chỉ xem:</b> Đơn hàng [%1] đã ở trạng thái <code>%2</code>. "
                      "Toàn bộ các %3 thuộc đơn đã bị khóa vĩnh viễn. Bạn có thể xem danh sách và lịch sử nhưng không thể quét thêm hoặc chỉnh sửa linh kiện.")
                .arg(parentOrderCodeStr, UiLocalization::localizeStatus(QString::fromStdString(parentOrderStatus)), batchWord)
            : QString("ℹ️ <b>Chế độ chỉ xem:</b> %1 này đã hoàn thành. "
                      "Toàn bộ dữ liệu linh kiện đã bị khóa vĩnh viễn. Bạn có thể xem danh sách và lịch sử nhưng không thể chỉnh sửa.")
                .arg(hubType == HubType::INBOUND ? "Đợt nhận hàng" : "Đợt xuất hàng");

        auto* warnBanner = new QLabel(bannerText, this);
        warnBanner->setStyleSheet("background-color: #eff6ff; border: 1px solid #bfdbfe; border-left: 4px solid #2563eb; border-radius: 6px; padding: 8px 12px; font-size: 12px; color: #1e40af;");
        warnBanner->setWordWrap(true);
        mainLayout->addWidget(warnBanner);
    }

    mainTabWidget = new QTabWidget(this);
    mainTabWidget->setStyleSheet(
        "QTabWidget::pane { border: none; border-top: 1px solid #cbd5e1; background: transparent; padding-top: 6px; }"
        "QTabBar::tab { background-color: #f1f5f9; color: #475569; font-weight: 600; font-size: 12px; padding: 6px 16px; border-top-left-radius: 6px; border-top-right-radius: 6px; margin-right: 2px; }"
        "QTabBar::tab:selected { background-color: #ffffff; color: #2563eb; border-bottom: 2px solid #2563eb; }"
    );

    // ==========================================
    // TAB: Tiến độ & Số lượng đợt
    // ==========================================
    tabBatchOverview = new QWidget(mainTabWidget);
    auto* tab2Layout = new QVBoxLayout(tabBatchOverview);
    tab2Layout->setContentsMargins(4, 6, 4, 4);
    tab2Layout->setSpacing(8);

    // Top: Production barcode scanning bar
    auto* scanBox = new QGroupBox("⚡ Nhập / Quét mã Serial nhanh", tabBatchOverview);
    auto* scanLayout = new QHBoxLayout(scanBox);
    scanLayout->setContentsMargins(10, 8, 10, 8);
    scanLayout->setSpacing(8);

    unifiedSerialInput = new QLineEdit(scanBox);
    unifiedSerialInput->setPlaceholderText("Nhập mã Serial (SN-XXXXXXX) hoặc dùng đầu đọc mã vạch rồi nhấn Enter...");
    unifiedSerialInput->setClearButtonEnabled(true);
    connect(unifiedSerialInput, &QLineEdit::returnPressed, this, &UnitEntryDialog::onDirectSerialEntered);

    recordDirectSerialBtn = new QPushButton("⚡ Ghi nhận Serial", scanBox);
    recordDirectSerialBtn->setCursor(Qt::PointingHandCursor);
    recordDirectSerialBtn->setStyleSheet(
        "QPushButton { background-color: #16a34a; border: none; border-radius: 5px; padding: 7px 16px; font-size: 12px; font-weight: 600; color: #ffffff; }"
        "QPushButton:hover { background-color: #15803d; }"
        "QPushButton:pressed { background-color: #166534; }"
    );
    connect(recordDirectSerialBtn, &QPushButton::clicked, this, &UnitEntryDialog::onDirectSerialEntered);

    openSimulationToolsBtn = new QPushButton("🧪", scanBox);
    openSimulationToolsBtn->setObjectName("simHelperBtn");
    openSimulationToolsBtn->setFixedSize(28, 28);
    openSimulationToolsBtn->setCursor(Qt::PointingHandCursor);
    openSimulationToolsBtn->setFocusPolicy(Qt::NoFocus);
    openSimulationToolsBtn->setToolTip("Công cụ giả lập máy quét barcode");
    openSimulationToolsBtn->setStyleSheet(
        "QPushButton { background-color: transparent; border: 1px solid transparent; border-radius: 5px; color: #94a3b8; font-size: 13px; padding: 0px; }"
        "QPushButton:hover { background-color: #f1f5f9; border: 1px solid #cbd5e1; color: #475569; }"
        "QPushButton:pressed { background-color: #e2e8f0; }"
        "QPushButton:disabled { color: #cbd5e1; }"
    );
    connect(openSimulationToolsBtn, &QPushButton::clicked, this, &UnitEntryDialog::onOpenSimulationToolsDialog);

    scanLayout->addWidget(new QLabel("Mã Serial:", scanBox));
    scanLayout->addWidget(unifiedSerialInput, 1);
    scanLayout->addWidget(recordDirectSerialBtn);
    scanLayout->addWidget(openSimulationToolsBtn);
    tab2Layout->addWidget(scanBox, 0);

    // Middle: Batch Overview Table (Expands to fill vertical room)
    auto* overviewLbl = new QLabel("📊 Tiến độ số lượng theo từng mặt hàng trong đợt:", tabBatchOverview);
    overviewLbl->setStyleSheet("font-size: 13px; font-weight: 600; color: #1e293b;");

    auto* prodSearchRow = new QHBoxLayout();
    prodSearchRow->addWidget(overviewLbl, 1);

    auto* batchProductSearchInput = new QLineEdit(tabBatchOverview);
    batchProductSearchInput->setPlaceholderText("🔍 Tìm mặt hàng theo mã hoặc tên...");
    batchProductSearchInput->setClearButtonEnabled(true);
    batchProductSearchInput->setMinimumWidth(250);
    batchProductSearchInput->setMaximumWidth(320);
    connect(batchProductSearchInput, &QLineEdit::textChanged, [this](const QString& text) {
        const QStringList tokens = SearchMatch::tokenize(text);
        for (int r = 0; r < batchOverviewTable->rowCount(); ++r) {
            batchOverviewTable->setRowHidden(r, !SearchMatch::rowMatchesColumns(batchOverviewTable, r, tokens, {0, 1}));
        }
    });
    prodSearchRow->addWidget(batchProductSearchInput);
    tab2Layout->addLayout(prodSearchRow);

    batchOverviewTable = new QTableWidget(tabBatchOverview);
    batchOverviewTable->setColumnCount(7);

    QString col3Title = (hubType == HubType::INBOUND) ? "Thực nhận" : "Thực xuất";
    QString col5Title = (hubType == HubType::OUTBOUND)
        ? "Trạng thái ban đầu (Khả dụng / BH / Lỗi)"
        : "Trạng thái đợt (Khả dụng / BH / Lỗi)";

    QStringList batchHeaders = {
        "Mã sản phẩm", "Tên sản phẩm", "SL Đợt này", col3Title, "Còn thiếu",
        col5Title,
        "Tồn kho chung (Khả dụng / BH / Lỗi)"
    };
    batchOverviewTable->setHorizontalHeaderLabels(batchHeaders);
    batchOverviewTable->setAlternatingRowColors(true);
    batchOverviewTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    batchOverviewTable->verticalHeader()->setVisible(false);
    batchOverviewTable->verticalHeader()->setDefaultSectionSize(36);
    batchOverviewTable->horizontalHeader()->setHighlightSections(false);
    batchOverviewTable->horizontalHeader()->setStretchLastSection(false);

    // Căn lề tiêu đề cột: Cột 1 (Tên SP) căn trái, tất cả cột còn lại căn giữa
    for (int c = 0; c < batchOverviewTable->columnCount(); ++c) {
        if (auto* item = batchOverviewTable->horizontalHeaderItem(c)) {
            if (c == 1) {
                item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            } else {
                item->setTextAlignment(Qt::AlignCenter);
            }
        }
    }
    if (auto* it5 = batchOverviewTable->horizontalHeaderItem(5)) {
        it5->setToolTip("Số lượng theo trạng thái: Khả dụng / Bảo hành / Lỗi/hỏng");
    }
    if (auto* it6 = batchOverviewTable->horizontalHeaderItem(6)) {
        it6->setToolTip("Tồn kho chung trong hệ thống: Khả dụng / Bảo hành / Lỗi/hỏng");
    }

    batchOverviewTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    batchOverviewTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    batchOverviewTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
    batchOverviewTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
    batchOverviewTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Interactive);
    batchOverviewTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Interactive);
    batchOverviewTable->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Interactive);

    batchOverviewTable->setColumnWidth(0, 185); // Mã SP
    batchOverviewTable->setColumnWidth(2, 95);  // SL Đợt này
    batchOverviewTable->setColumnWidth(3, 105); // Thực nhận / Thực xuất
    batchOverviewTable->setColumnWidth(4, 90);  // Còn thiếu
    batchOverviewTable->setColumnWidth(5, 275); // Trạng thái ban đầu / Trạng thái đợt (Khả dụng / BH / Lỗi)
    batchOverviewTable->setColumnWidth(6, 250); // Tồn kho chung
    batchOverviewTable->setStyleSheet(
        "QTableWidget { background-color: #ffffff; alternate-background-color: #f8fafc; border: 1px solid #e2e8f0; border-radius: 6px; font-size: 13px; }"
        "QHeaderView::section { background-color: #f1f5f9; color: #334155; font-weight: 600; padding: 7px 10px; border: none; border-bottom: 1px solid #cbd5e1; }"
    );
    TableClipboardHelper::setupClipboardForTable(batchOverviewTable);
    tab2Layout->addWidget(batchOverviewTable, 1);

    // Bottom: All Units in Batch Panel (Synchronized with Inbound/Outbound)
    auto* bHeaderRow = new QHBoxLayout();
    bHeaderRow->setContentsMargins(0, 2, 0, 0);
    bHeaderRow->setSpacing(8);
    auto* bTitleLbl = new QLabel(
        hubType == HubType::INBOUND
            ? "📋 Danh sách linh kiện đã ghi nhận trong đợt (Đã lưu & Chờ lưu)"
            : "📋 Danh sách linh kiện đã ghi nhận trong đợt (Đã lưu & Chờ xuất)",
        tabBatchOverview
    );
    bTitleLbl->setStyleSheet("font-size: 13px; font-weight: 700; color: #0f172a;");
    bHeaderRow->addWidget(bTitleLbl);

    auto* batchUnitSearchInput = new QLineEdit(tabBatchOverview);
    batchUnitSearchInput->setPlaceholderText("🔍 Tìm Serial, Mã SP, Tên sản phẩm...");
    batchUnitSearchInput->setClearButtonEnabled(true);
    batchUnitSearchInput->setMaximumWidth(280);
    connect(batchUnitSearchInput, &QLineEdit::textChanged, [this](const QString& text) {
        const QStringList tokens = SearchMatch::tokenize(text);
        for (int r = 0; r < batchUnitsTable->rowCount(); ++r) {
            batchUnitsTable->setRowHidden(r, !SearchMatch::rowMatchesColumns(batchUnitsTable, r, tokens, {1, 2, 3}));
        }
    });
    bHeaderRow->addWidget(batchUnitSearchInput);
    bHeaderRow->addStretch();
    batchUnitsCountLabel = new QLabel("(0 linh kiện)", tabBatchOverview);
    batchUnitsCountLabel->setStyleSheet("font-size: 12px; color: #64748b; font-weight: 500;");
    bHeaderRow->addWidget(batchUnitsCountLabel);
    tab2Layout->addLayout(bHeaderRow);

    batchUnitsTable = new QTableWidget(tabBatchOverview);
    batchUnitsTable->setColumnCount(8);
    batchUnitsTable->setHorizontalHeaderLabels({
        "STT", "Mã Serial", "Mã SP", "Tên sản phẩm", "Trạng thái ban đầu", "Trạng thái mới (*)", "Phân loại", "Thao tác"
    });
    batchUnitsTable->setAlternatingRowColors(true);
    batchUnitsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    batchUnitsTable->verticalHeader()->setVisible(false);
    batchUnitsTable->verticalHeader()->setDefaultSectionSize(32);
    batchUnitsTable->horizontalHeader()->setHighlightSections(false);
    batchUnitsTable->horizontalHeader()->setStretchLastSection(false);
    batchUnitsTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    batchUnitsTable->setColumnWidth(0, 45);
    batchUnitsTable->setColumnWidth(1, 150);
    batchUnitsTable->setColumnWidth(2, 185);
    batchUnitsTable->setColumnWidth(4, 130);
    batchUnitsTable->setColumnWidth(5, 145);
    batchUnitsTable->setColumnWidth(6, 125);
    batchUnitsTable->setColumnWidth(7, 95);
    batchUnitsTable->setMinimumHeight(180);
    batchUnitsTable->setStyleSheet(
        "QTableWidget { background-color: #ffffff; alternate-background-color: #f8fafc; border: 1px solid #cbd5e1; border-radius: 6px; font-size: 12px; }"
        "QHeaderView::section { background-color: #f1f5f9; color: #334155; font-weight: 600; padding: 5px 8px; border: none; border-bottom: 1px solid #cbd5e1; }"
    );
    TableClipboardHelper::setupClipboardForTable(batchUnitsTable);
    connect(batchUnitsTable, &QTableWidget::cellClicked, this, [this](int row, int col) {
        if (isLogisticsCompleted || row < 0 || row >= batchUnitsTable->rowCount()) return;
        auto* snItem = batchUnitsTable->item(row, 1);
        if (!snItem) return;
        std::string sn = snItem->text().trimmed().toStdString();

        if (col == 7) {
            if (isSerialInPending(sn)) {
                removePendingUnitBySerial(sn);
            } else if (isSerialInPendingOutbound(sn)) {
                removePendingOutboundUnitBySerial(sn);
            }
        } else if (col == 5) {
            QStringList opts = getAllowedStatusOptions();
            if (opts.isEmpty()) return;

            QMenu menu(this);
            menu.setStyleSheet(
                "QMenu { background-color: #ffffff; color: #0f172a; border: 1px solid #cbd5e1; border-radius: 6px; padding: 4px; }"
                "QMenu::item { background-color: transparent; color: #0f172a; padding: 6px 18px; border-radius: 4px; }"
                "QMenu::item:selected { background-color: #eff6ff; color: #1d4ed8; font-weight: 600; }"
            );
            for (const auto& opt : opts) {
                auto* act = menu.addAction(translateUnitStatus(opt));
                connect(act, &QAction::triggered, [this, sn, opt]() {
                    for (auto& pending : pendingInboundUnits) {
                        if (pending.serial == sn) {
                            pending.status = opt.toStdString();
                            hasModifiedUnits = true;
                            refreshAllViews(false);
                            return;
                        }
                    }
                    for (auto& u : stagedUnits) {
                        if (u.serial == sn) {
                            onUnitStatusChanged(u.unitId, opt);
                            return;
                        }
                    }
                });
            }
            menu.exec(QCursor::pos());
        }
    });
    tab2Layout->addWidget(batchUnitsTable, 1);

    if (hubType == HubType::INBOUND) {
        setupProductEntryTab();
        mainTabWidget->addTab(tabProductEntry, "📥 1. Nhập linh kiện theo Sản phẩm (*)");
        mainTabWidget->addTab(tabBatchOverview, "📊 2. Tiến độ && Số lượng đợt");
    } else {
        mainTabWidget->addTab(tabBatchOverview, "📊 Tiến độ && Số lượng đợt");
    }

    mainLayout->addWidget(mainTabWidget, 1);

    // Bottom action row
    auto* bottomRow = new QHBoxLayout();
    statusSummaryLabel = new QLabel(this);
    statusSummaryLabel->setStyleSheet("font-size: 13px; font-weight: 500; color: #475569;");
    bottomRow->addWidget(statusSummaryLabel);
    bottomRow->addStretch();

    saveChangesBtn = new QPushButton(hubType == HubType::INBOUND ? "💾 Xác nhận lưu kết quả" : "💾 Xác nhận xuất kho", this);
    saveChangesBtn->setObjectName("saveBtn");
    saveChangesBtn->setEnabled(false);
    saveChangesBtn->setCursor(Qt::PointingHandCursor);
    saveChangesBtn->setStyleSheet(
        "QPushButton { background-color: #2563eb; border: none; border-radius: 6px; padding: 7px 18px; font-size: 13px; font-weight: 600; color: #ffffff; }"
        "QPushButton:hover { background-color: #1d4ed8; }"
        "QPushButton:pressed { background-color: #1e40af; }"
        "QPushButton:disabled { background-color: #94a3b8; }"
    );
    connect(saveChangesBtn, &QPushButton::clicked, this, &UnitEntryDialog::onSaveChanges);

    closeBtn = new QPushButton("Đóng", this);
    closeBtn->setObjectName("cancelBtn");
    connect(closeBtn, &QPushButton::clicked, this, &UnitEntryDialog::reject);

    bottomRow->addWidget(saveChangesBtn);
    bottomRow->addWidget(closeBtn);
    mainLayout->addLayout(bottomRow);

    if (isLogisticsCompleted) {
        unifiedSerialInput->setEnabled(false);
        recordDirectSerialBtn->setEnabled(false);
        if (openSimulationToolsBtn) openSimulationToolsBtn->setEnabled(false);
        saveChangesBtn->setVisible(false);
    }

    // Ngăn phím Enter khi quét Serial / tìm SP tự kích nhầm nút khác
    for (auto* btn : findChildren<QPushButton*>()) {
        btn->setAutoDefault(false);
        btn->setDefault(false);
    }
}

void UnitEntryDialog::loadBatchData()
{
    batchItems.clear();
    if (!db) return;

    Vector<Record> detailRecs;
    if (hubType == HubType::INBOUND) {
        user_query::delivery_detail_query(db, detailRecs, "delivery_code", Value(batchCodeStr.toStdString()));
    } else {
        user_query::shipment_detail_query(db, detailRecs, "shipment_code", Value(batchCodeStr.toStdString()));
    }

    for (size_t i = 0; i < detailRecs.size(); ++i) {
        const auto& r = detailRecs[i];
        BatchItemOverview item;
        item.productId = 0;
        if (r.has("product_id") && holds_alternative<int>(r.get("product_id"))) {
            item.productId = get<int>(r.get("product_id"));
        } else if (r.has("delivery_detail.product_id") && holds_alternative<int>(r.get("delivery_detail.product_id"))) {
            item.productId = get<int>(r.get("delivery_detail.product_id"));
        } else if (r.has("shipment_detail.product_id") && holds_alternative<int>(r.get("shipment_detail.product_id"))) {
            item.productId = get<int>(r.get("shipment_detail.product_id"));
        } else if (r.has("product.product_id") && holds_alternative<int>(r.get("product.product_id"))) {
            item.productId = get<int>(r.get("product.product_id"));
        }

        item.productCode = (r.has("product.product_code") && holds_alternative<string>(r.get("product.product_code")))
            ? QString::fromStdString(get<string>(r.get("product.product_code")))
            : ((r.has("product_code") && holds_alternative<string>(r.get("product_code")))
                ? QString::fromStdString(get<string>(r.get("product_code"))) : "");
        item.productName = (r.has("product.product_name") && holds_alternative<string>(r.get("product.product_name")))
            ? QString::fromStdString(get<string>(r.get("product.product_name")))
            : ((r.has("product_name") && holds_alternative<string>(r.get("product_name")))
                ? QString::fromStdString(get<string>(r.get("product_name"))) : "");

        item.batchQty = 0;
        if (r.has("received_quantity") && holds_alternative<int>(r.get("received_quantity"))) {
            item.batchQty = get<int>(r.get("received_quantity"));
        } else if (r.has("delivery_detail.received_quantity") && holds_alternative<int>(r.get("delivery_detail.received_quantity"))) {
            item.batchQty = get<int>(r.get("delivery_detail.received_quantity"));
        } else if (r.has("shipment_detail.received_quantity") && holds_alternative<int>(r.get("shipment_detail.received_quantity"))) {
            item.batchQty = get<int>(r.get("shipment_detail.received_quantity"));
        }

        item.actualQty = 0;
        if (r.has("actual_quantity") && holds_alternative<int>(r.get("actual_quantity"))) {
            item.actualQty = get<int>(r.get("actual_quantity"));
        } else if (r.has("delivery_detail.actual_quantity") && holds_alternative<int>(r.get("delivery_detail.actual_quantity"))) {
            item.actualQty = get<int>(r.get("delivery_detail.actual_quantity"));
        } else if (r.has("shipment_detail.actual_quantity") && holds_alternative<int>(r.get("shipment_detail.actual_quantity"))) {
            item.actualQty = get<int>(r.get("shipment_detail.actual_quantity"));
        }

        Vector<Record> pqRows;
        user_query::product_quantity_query(db, pqRows, "product_id", Value(item.productId));
        if (!pqRows.empty()) {
            const auto& pq = pqRows[0];
            if (pq.has("available_quan") && holds_alternative<int>(pq.get("available_quan"))) {
                item.stockAvail = get<int>(pq.get("available_quan"));
            } else if (pq.has("product_quantity.available_quan") && holds_alternative<int>(pq.get("product_quantity.available_quan"))) {
                item.stockAvail = get<int>(pq.get("product_quantity.available_quan"));
            }
            if (pq.has("warranty_quan") && holds_alternative<int>(pq.get("warranty_quan"))) {
                item.stockWrt = get<int>(pq.get("warranty_quan"));
            } else if (pq.has("product_quantity.warranty_quan") && holds_alternative<int>(pq.get("product_quantity.warranty_quan"))) {
                item.stockWrt = get<int>(pq.get("product_quantity.warranty_quan"));
            }
            if (pq.has("scrapped_quan") && holds_alternative<int>(pq.get("scrapped_quan"))) {
                item.stockScrap = get<int>(pq.get("scrapped_quan"));
            } else if (pq.has("product_quantity.scrapped_quan") && holds_alternative<int>(pq.get("product_quantity.scrapped_quan"))) {
                item.stockScrap = get<int>(pq.get("product_quantity.scrapped_quan"));
            }
        }

        batchItems.push_back(item);
    }
}

void UnitEntryDialog::loadAllUnitsData()
{
    Vector<Record> historyUnits;
    user_query::logistics_units_history_query(db, batchCodeStr.toStdString(), historyUnits);

    std::map<std::string, std::string> modifiedMap;
    for (const auto& u : stagedUnits) {
        if (u.isModified) {
            modifiedMap[u.serial] = u.currentStatus;
        }
    }

    stagedUnits.clear();
    for (size_t i = 0; i < historyUnits.size(); ++i) {
        const auto& r = historyUnits[i];
        StagedUnit u;
        u.unitId = (r.has("unit_id") && holds_alternative<int>(r.get("unit_id")))
            ? get<int>(r.get("unit_id")) : 0;
        u.serial = (r.has("serial") && holds_alternative<string>(r.get("serial")))
            ? get<string>(r.get("serial")) : "";
        u.productId = (r.has("product_id") && holds_alternative<int>(r.get("product_id")))
            ? get<int>(r.get("product_id")) : 0;
        u.productCode = (r.has("product_code") && holds_alternative<string>(r.get("product_code")))
            ? QString::fromStdString(get<string>(r.get("product_code"))) : "";
        u.productName = (r.has("product_name") && holds_alternative<string>(r.get("product_name")))
            ? QString::fromStdString(get<string>(r.get("product_name"))) : "";
        u.originalStatus = (r.has("old_status") && holds_alternative<string>(r.get("old_status")))
            ? get<string>(r.get("old_status")) : "";
        u.savedStatus = (r.has("curr_status") && holds_alternative<string>(r.get("curr_status")))
            ? get<string>(r.get("curr_status")) : "";

        auto itMod = modifiedMap.find(u.serial);
        if (itMod != modifiedMap.end()) {
            u.currentStatus = itMod->second;
            u.isModified = (u.currentStatus != u.savedStatus);
        } else {
            u.currentStatus = u.savedStatus;
            u.isModified = false;
        }

        stagedUnits.push_back(u);
    }

    syncCache();

    // Calculate actual counts of each status in the current batch in a single pass O(N)
    struct Breakdown { int avail = 0; int wrt = 0; int scrap = 0; int out = 0; };
    std::unordered_map<int, Breakdown> stagedMap;
    for (const auto& su : stagedUnits) {
        auto& b = stagedMap[su.productId];
        if (su.currentStatus == "AVAILABLE") b.avail++;
        else if (su.currentStatus == "WARRANTY") b.wrt++;
        else if (su.currentStatus == "SCRAPPED") b.scrap++;
        else if (su.currentStatus == "OUT") {
            b.out++;
            if (su.originalStatus == "AVAILABLE") b.avail++;
            else if (su.originalStatus == "WARRANTY") b.wrt++;
            else if (su.originalStatus == "SCRAPPED") b.scrap++;
            else b.avail++;
        }
    }
    for (auto& item : batchItems) {
        auto it = stagedMap.find(item.productId);
        if (it != stagedMap.end()) {
            item.batchAvail = it->second.avail;
            item.batchWrt = it->second.wrt;
            item.batchScrap = it->second.scrap;
            item.batchOut = it->second.out;
        } else {
            item.batchAvail = item.batchWrt = item.batchScrap = item.batchOut = 0;
        }
    }

    if (recentUnitIds.empty() && !stagedUnits.empty()) {
        for (int i = static_cast<int>(stagedUnits.size()) - 1; i >= 0 && recentUnitIds.size() < 3; --i) {
            recentUnitIds.push_back(stagedUnits[i].unitId);
        }
    }

    if (simulationDialog && simulationDialog->isVisible()) {
        simulationDialog->updateMissingSummary();
    }
}

void UnitEntryDialog::refreshBatchOverviewTable()
{
    if (!batchOverviewTable) return;

    // Recalculate status breakdown per item in a single pass O(N)
    struct Breakdown { int avail = 0; int wrt = 0; int scrap = 0; int out = 0; };
    std::unordered_map<int, Breakdown> countMap;

    for (const auto& su : stagedUnits) {
        auto& b = countMap[su.productId];
        if (su.currentStatus == "AVAILABLE") b.avail++;
        else if (su.currentStatus == "WARRANTY") b.wrt++;
        else if (su.currentStatus == "SCRAPPED") b.scrap++;
        else if (su.currentStatus == "OUT") {
            b.out++;
            if (su.originalStatus == "AVAILABLE") b.avail++;
            else if (su.originalStatus == "WARRANTY") b.wrt++;
            else if (su.originalStatus == "SCRAPPED") b.scrap++;
            else b.avail++;
        }
    }

    for (const auto& pu : pendingInboundUnits) {
        auto& b = countMap[pu.productId];
        if (pu.status == "AVAILABLE") b.avail++;
        else if (pu.status == "WARRANTY") b.wrt++;
        else if (pu.status == "SCRAPPED") b.scrap++;
        else b.avail++;
    }

    for (const auto& po : pendingOutboundUnits) {
        auto& b = countMap[po.productId];
        b.out++;
        if (po.currentStatus == "AVAILABLE") b.avail++;
        else if (po.currentStatus == "WARRANTY") b.wrt++;
        else if (po.currentStatus == "SCRAPPED") b.scrap++;
        else b.avail++;
    }

    for (auto& item : batchItems) {
        auto it = countMap.find(item.productId);
        if (it != countMap.end()) {
            item.batchAvail = it->second.avail;
            item.batchWrt = it->second.wrt;
            item.batchScrap = it->second.scrap;
            item.batchOut = it->second.out;
        } else {
            item.batchAvail = item.batchWrt = item.batchScrap = item.batchOut = 0;
        }
    }

    int prevScroll = batchOverviewTable->verticalScrollBar() ? batchOverviewTable->verticalScrollBar()->value() : 0;

    batchOverviewTable->setSortingEnabled(false);
    batchOverviewTable->setUpdatesEnabled(false);
    batchOverviewTable->blockSignals(true);
    batchOverviewTable->setRowCount(0);

    int count = static_cast<int>(batchItems.size());
    batchOverviewTable->setRowCount(count);

    for (int i = 0; i < count; ++i) {
        const auto& itm = batchItems[i];
        int pendingCnt = (hubType == HubType::INBOUND)
            ? getPendingCountForProduct(itm.productId)
            : getPendingOutboundCountForProduct(itm.productId);
        int totalRecorded = itm.actualQty + pendingCnt;
        int rem = itm.batchQty - totalRecorded;
        if (rem < 0) rem = 0;

        auto* it0 = new QTableWidgetItem(itm.productCode);
        it0->setTextAlignment(Qt::AlignCenter);
        it0->setFont(QFont("Consolas", font().pointSize()));

        auto* it1 = new QTableWidgetItem(itm.productName);
        it1->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);

        auto* it2 = new QTableWidgetItem(QString::number(itm.batchQty));
        it2->setTextAlignment(Qt::AlignCenter);
        it2->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));

        QString actualStr = QString::number(itm.actualQty);
        if (pendingCnt > 0) {
            actualStr += QString(" (+%1 %2)").arg(pendingCnt).arg(hubType == HubType::INBOUND ? "chờ lưu" : "chờ xuất");
        }
        auto* it3 = new QTableWidgetItem(actualStr);
        it3->setTextAlignment(Qt::AlignCenter);
        it3->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        if (pendingCnt > 0) {
            it3->setForeground(QColor(hubType == HubType::INBOUND ? "#2563eb" : "#ea580c"));
        }

        auto* it4 = new QTableWidgetItem(rem == 0 ? "✅ Đủ" : QString::number(rem));
        it4->setTextAlignment(Qt::AlignCenter);

        QString batchBreakdown = QString("%1 / %2 / %3").arg(itm.batchAvail).arg(itm.batchWrt).arg(itm.batchScrap);
        auto* it5 = new QTableWidgetItem(batchBreakdown);

        auto* it6 = new QTableWidgetItem(QString("%1 / %2 / %3").arg(itm.stockAvail).arg(itm.stockWrt).arg(itm.stockScrap));

        it4->setTextAlignment(Qt::AlignCenter);
        it5->setTextAlignment(Qt::AlignCenter);
        it6->setTextAlignment(Qt::AlignCenter);

        if (rem == 0) {
            it4->setForeground(QColor(22, 163, 74));
            it4->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        } else {
            it4->setForeground(QColor(234, 88, 12));
            it4->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        }

        batchOverviewTable->setItem(i, 0, it0);
        batchOverviewTable->setItem(i, 1, it1);
        batchOverviewTable->setItem(i, 2, it2);
        batchOverviewTable->setItem(i, 3, it3);
        batchOverviewTable->setItem(i, 4, it4);
        batchOverviewTable->setItem(i, 5, it5);
        batchOverviewTable->setItem(i, 6, it6);
    }

    batchOverviewTable->blockSignals(false);
    batchOverviewTable->viewport()->update();
    batchOverviewTable->setUpdatesEnabled(true);
    if (batchOverviewTable->verticalScrollBar()) {
        batchOverviewTable->verticalScrollBar()->setValue(prevScroll);
    }
}

void UnitEntryDialog::updateSaveButtonState()
{
    if (!saveChangesBtn) return;
    if (isLogisticsCompleted) {
        saveChangesBtn->setEnabled(false);
        saveChangesBtn->setVisible(false);
        return;
    }

    int modCount = 0;
    for (const auto& u : stagedUnits) {
        if (u.isModified) modCount++;
    }

    int pendingInCount = static_cast<int>(pendingInboundUnits.size());
    int pendingOutCount = static_cast<int>(pendingOutboundUnits.size());
    int totalPending = (hubType == HubType::INBOUND) ? pendingInCount : pendingOutCount;

    bool hasWork = (modCount > 0 || totalPending > 0);
    saveChangesBtn->setEnabled(hasWork);

    if (hubType == HubType::INBOUND) {
        if (pendingInCount > 0) {
            saveChangesBtn->setText(QString("💾 Xác nhận lưu kết quả (%1 cái chờ lưu)").arg(pendingInCount));
        } else if (modCount > 0) {
            saveChangesBtn->setText(QString("💾 Xác nhận lưu kết quả (%1 thay đổi)").arg(modCount));
        } else {
            saveChangesBtn->setText("💾 Xác nhận lưu kết quả");
        }
    } else {
        if (pendingOutCount > 0) {
            saveChangesBtn->setText(QString("💾 Xác nhận xuất kho (%1 cái chờ xuất)").arg(pendingOutCount));
        } else if (modCount > 0) {
            saveChangesBtn->setText(QString("💾 Xác nhận xuất kho (%1 thay đổi)").arg(modCount));
        } else {
            saveChangesBtn->setText("💾 Xác nhận xuất kho");
        }
    }

    if (hasWork) {
        saveChangesBtn->setStyleSheet(
            "QPushButton {"
            "  background-color: #2563eb;"
            "  color: #ffffff;"
            "  font-weight: bold;"
            "  padding: 7px 20px;"
            "  border-radius: 6px;"
            "  border: none;"
            "  font-size: 13px;"
            "}"
            "QPushButton:hover { background-color: #1d4ed8; }"
            "QPushButton:pressed { background-color: #1e40af; }"
        );
        saveChangesBtn->setCursor(Qt::PointingHandCursor);
    } else {
        saveChangesBtn->setStyleSheet(
            "QPushButton {"
            "  background-color: #e2e8f0;"
            "  color: #94a3b8;"
            "  font-weight: bold;"
            "  padding: 7px 20px;"
            "  border-radius: 6px;"
            "  border: 1px solid #cbd5e1;"
            "  font-size: 13px;"
            "}"
        );
        saveChangesBtn->setCursor(Qt::ArrowCursor);
    }

    if (statusSummaryLabel) {
        if (hasWork) {
            QString actionWord = (hubType == HubType::INBOUND) ? "lưu kết quả" : "xuất kho";
            QStringList parts;
            if (totalPending > 0) {
                parts << QString("<b>%1</b> linh kiện chờ %2").arg(totalPending).arg(hubType == HubType::INBOUND ? "lưu" : "xuất");
            }
            if (modCount > 0) {
                parts << QString("<b>%1</b> cập nhật trạng thái").arg(modCount);
            }
            statusSummaryLabel->setText(
                QString("⚠️ Có %1 (chưa lưu). Bấm <b>Xác nhận %2</b> để ghi nhận.")
                    .arg(parts.join(" và ")).arg(actionWord)
            );
            statusSummaryLabel->setStyleSheet("color: #b45309; font-weight: 600; font-size: 13px;");
        } else {
            statusSummaryLabel->setText(
                QString("Tổng cộng: %1 linh kiện đã ghi nhận chính thức trong đợt này.").arg(stagedUnits.size())
            );
            statusSummaryLabel->setStyleSheet("color: #475569; font-weight: 500; font-size: 13px;");
        }
    }
}

void UnitEntryDialog::onOpenProductUnitPicker(int productId, const QString& pCode, const QString& pName, int missingQty)
{
    if (!db || isLogisticsCompleted) return;

    std::vector<std::string> excludedSerials;
    for (const auto& u : stagedUnits) excludedSerials.push_back(u.serial);
    for (const auto& pu : pendingOutboundUnits) excludedSerials.push_back(pu.serial);

    OutboundProductUnitPickerDialog dlg(db, productId, pCode, pName, missingQty, transactionType, excludedSerials, this, orderSourceCode);
    if (dlg.exec() == QDialog::Accepted) {
        std::vector<std::string> chosenSerials = dlg.getSelectedSerials();
        if (chosenSerials.empty()) return;

        int addedCount = 0;
        QString lastErr;
        for (const auto& s : chosenSerials) {
            QString errMsg;
            if (recordPendingOutboundSerial(productId, QString::fromStdString(s), errMsg)) {
                addedCount++;
            } else {
                lastErr = errMsg;
            }
        }

        if (addedCount > 0) {
            hasModifiedUnits = true;
        
            refreshAllViews(true);
            showToast(QString("✅ Đã chọn mềm %1 cái chờ xuất cho [%2]! (Nhớ bấm 'Xác nhận xuất kho')").arg(addedCount).arg(pCode), true);
        } else if (!lastErr.isEmpty()) {
            showToast(QString("❌ Không thể chọn: %1").arg(lastErr), false);
        }
    }
}

void UnitEntryDialog::syncCache()
{
    stagedSerialSet.clear();
    for (const auto& su : stagedUnits) {
        stagedSerialSet.insert(su.serial);
    }
    pendingInboundSerialSet.clear();
    pendingInboundCountMap.clear();
    for (const auto& pu : pendingInboundUnits) {
        pendingInboundSerialSet.insert(pu.serial);
        pendingInboundCountMap[pu.productId]++;
    }
    pendingOutboundSerialSet.clear();
    pendingOutboundCountMap.clear();
    for (const auto& po : pendingOutboundUnits) {
        pendingOutboundSerialSet.insert(po.serial);
        pendingOutboundCountMap[po.productId]++;
    }
}

int UnitEntryDialog::getPendingCountForProduct(int productId) const
{
    auto it = pendingInboundCountMap.find(productId);
    return (it != pendingInboundCountMap.end()) ? it->second : 0;
}

bool UnitEntryDialog::isSerialInPending(const std::string& sn) const
{
    return pendingInboundSerialSet.find(sn) != pendingInboundSerialSet.end();
}

void UnitEntryDialog::removePendingUnitBySerial(const std::string& sn)
{
    auto it = std::find_if(pendingInboundUnits.begin(), pendingInboundUnits.end(), [&](const PendingInboundUnit& u) {
        return u.serial == sn;
    });
    if (it != pendingInboundUnits.end()) {
        pendingInboundSerialSet.erase(sn);
        pendingInboundCountMap[it->productId]--;
        pendingInboundUnits.erase(it);
        refreshAllViews(false);
        showToast(QString("🗑️ Đã xóa linh kiện [%1] khỏi danh sách chờ lưu.").arg(QString::fromStdString(sn)), true);
        if (inboundFeedbackLabel) {
            inboundFeedbackLabel->setText(QString("🗑️ Đã xóa [%1] khỏi danh sách chờ lưu.").arg(QString::fromStdString(sn)));
            inboundFeedbackLabel->setStyleSheet("font-size: 12px; color: #ea580c; font-weight: 500;");
        }
    }
}

bool UnitEntryDialog::recordPendingInboundSerial(int productId, const QString& serial, const QString& status, QString& outErrMsg, bool refreshViews)
{
    if (!db || isLogisticsCompleted) {
        outErrMsg = hubType == HubType::INBOUND
            ? "Đợt nhận hàng đã hoàn thành hoặc dữ liệu hệ thống chưa sẵn sàng."
            : "Đợt xuất hàng đã hoàn thành hoặc dữ liệu hệ thống chưa sẵn sàng.";
        return false;
    }

    int itemIdx = -1;
    for (size_t i = 0; i < batchItems.size(); ++i) {
        if (batchItems[i].productId == productId) {
            itemIdx = static_cast<int>(i);
            break;
        }
    }
    if (itemIdx < 0) {
        outErrMsg = hubType == HubType::INBOUND
            ? "Sản phẩm không thuộc đợt nhận hàng này."
            : "Sản phẩm không thuộc đợt xuất hàng này.";
        return false;
    }

    const auto& itm = batchItems[itemIdx];
    int curPending = getPendingCountForProduct(productId);
    if (itm.actualQty + curPending >= itm.batchQty) {
        outErrMsg = QString("Sản phẩm '%1' đã đủ số lượng kế hoạch (%2/%3)!").arg(itm.productName).arg(itm.actualQty + curPending).arg(itm.batchQty);
        return false;
    }

    QString sn = serial.trimmed().toUpper();
    std::string snStd = sn.toStdString();
    if (!user_create::isValidSerialFormat(snStd)) {
        outErrMsg = QString("Mã '%1' sai định dạng chuẩn SN-XXXXXXX.").arg(sn);
        return false;
    }

    bool allowExistingOutUnit = (transactionType == "ADJUSTMENT_IN" || transactionType == "ADJ" ||
                                 transactionType == "CUSTOMER_RETURN" || transactionType == "CRT" ||
                                 transactionType == "WARRANTY_CHECKING" || transactionType == "WCK");

    if (!user_create::isSerialUnique(db, snStd)) {
        if (allowExistingOutUnit) {
            int existUid = 0;
            int existPid = 0;
            std::string curStatus;
            bool existSold = false;
            if (user_query::get_unit_details_by_serial(db, snStd, existUid, existPid, curStatus, existSold) && !curStatus.empty()) {
                if (existPid != productId) {
                    outErrMsg = QString("Mã serial '%1' đã tồn tại nhưng thuộc về sản phẩm khác.")
                                .arg(sn);
                    return false;
                }
                if (curStatus != "OUT") {
                    outErrMsg = QString("Mã serial '%1' đã tồn tại trong kho với trạng thái '%2' (chỉ chấp nhận linh kiện 'Đã xuất' khi nhập trả/điều chỉnh).")
                                .arg(sn, translateUnitStatus(QString::fromStdString(curStatus)));
                    return false;
                }
            } else {
                outErrMsg = QString("Mã serial '%1' đã tồn tại trong hệ thống kho hàng.").arg(sn);
                return false;
            }
        } else {
            outErrMsg = QString("Mã serial '%1' đã tồn tại trong hệ thống kho hàng.").arg(sn);
            return false;
        }
    }

    if (stagedSerialSet.count(snStd) > 0) {
        outErrMsg = QString("Mã serial '%1' đã có trong đợt này rồi.").arg(sn);
        return false;
    }

    if (isSerialInPending(snStd)) {
        outErrMsg = QString("Mã serial '%1' đã nằm trong danh sách chờ lưu.").arg(sn);
        return false;
    }

    PendingInboundUnit pending;
    pending.productId = productId;
    pending.productCode = itm.productCode;
    pending.productName = itm.productName;
    pending.serial = snStd;
    pending.status = status.trimmed().isEmpty() ? "AVAILABLE" : status.toStdString();
    pending.addedTime = QDateTime::currentDateTime().toString("HH:mm:ss");

    pendingInboundUnits.push_back(pending);
    pendingInboundSerialSet.insert(snStd);
    pendingInboundCountMap[productId]++;
    hasModifiedUnits = true;

    if (refreshViews) {
        refreshAllViews(true);
        showToast(QString("⚡ Đã thêm [%1] vào danh sách chờ lưu cho '%2'!").arg(sn, itm.productName), true);
        if (inboundFeedbackLabel) {
            inboundFeedbackLabel->setText(QString("✅ Đã thêm [%1] vào danh sách chờ lưu. (Nhớ bấm 'Xác nhận lưu kết quả' để lưu vào hệ thống)").arg(sn));
            inboundFeedbackLabel->setStyleSheet("font-size: 12px; color: #2563eb; font-weight: 600;");
        }
    }

    return true;
}

int UnitEntryDialog::getPendingOutboundCountForProduct(int productId) const
{
    auto it = pendingOutboundCountMap.find(productId);
    return (it != pendingOutboundCountMap.end()) ? it->second : 0;
}

bool UnitEntryDialog::isSerialInPendingOutbound(const std::string& sn) const
{
    return pendingOutboundSerialSet.find(sn) != pendingOutboundSerialSet.end();
}

void UnitEntryDialog::removePendingOutboundUnitBySerial(const std::string& sn)
{
    auto it = std::find_if(pendingOutboundUnits.begin(), pendingOutboundUnits.end(), [&](const PendingOutboundUnit& u) {
        return u.serial == sn;
    });
    if (it != pendingOutboundUnits.end()) {
        pendingOutboundSerialSet.erase(sn);
        pendingOutboundCountMap[it->productId]--;
        pendingOutboundUnits.erase(it);
        hasModifiedUnits = true;
        refreshAllViews(false);
        showToast(QString("🗑️ Đã bỏ chọn linh kiện [%1]").arg(QString::fromStdString(sn)), true);
    }
}

bool UnitEntryDialog::recordPendingOutboundSerial(int productId, const QString& serial, QString& outErrMsg)
{
    if (!db || hubType != HubType::OUTBOUND || isLogisticsCompleted) {
        outErrMsg = "Đợt xuất hàng đã hoàn thành hoặc trạng thái không hợp lệ.";
        return false;
    }

    QString snClean = serial.trimmed().toUpper();
    if (snClean.isEmpty()) {
        outErrMsg = "Mã Serial không được để trống.";
        return false;
    }

    std::string snStd = snClean.toStdString();
    if (!user_create::isValidSerialFormat(snStd)) {
        outErrMsg = QString("Mã '%1' sai định dạng chuẩn SN-XXXXXXX.").arg(snClean);
        return false;
    }

    // 1. Check if already dispatched in DB
    if (stagedSerialSet.count(snStd) > 0) {
        outErrMsg = QString("Mã Serial [%1] đã có trong danh sách xuất của đợt này.").arg(snClean);
        return false;
    }

    // 2. Check if already in pendingOutboundUnits
    if (isSerialInPendingOutbound(snStd)) {
        outErrMsg = QString("Mã Serial [%1] đã được chọn chờ xuất rồi.").arg(snClean);
        return false;
    }

    // 3. Must exist in warehouse and resolve product id
    int unitId = 0, snPid = 0;
    std::string unitSt;
    bool unitSold = false;
    if (!user_query::get_unit_details_by_serial(db, snStd, unitId, snPid, unitSt, unitSold)) {
        outErrMsg = QString("Linh kiện '%1' không tồn tại trong kho để xuất!").arg(snClean);
        return false;
    }
    if (snPid <= 0) {
        outErrMsg = QString("Không tìm thấy thông tin sản phẩm của serial '%1'.").arg(snClean);
        return false;
    }
    if (productId > 0 && snPid != productId) {
        outErrMsg = QString("Mã serial [%1] không thuộc sản phẩm đang chọn!").arg(snClean);
        return false;
    }
    int effPid = snPid;

    // 5. Check if effPid in batchItems
    int itemIdx = -1;
    for (size_t i = 0; i < batchItems.size(); ++i) {
        if (batchItems[i].productId == effPid) {
            itemIdx = static_cast<int>(i);
            break;
        }
    }
    if (itemIdx < 0) {
        outErrMsg = QString("Sản phẩm của [%1] không có trong danh mục đợt xuất này!").arg(snClean);
        return false;
    }

    const auto& itm = batchItems[itemIdx];

    // 6. Check quota
    int curPending = getPendingOutboundCountForProduct(effPid);
    if (itm.actualQty + curPending >= itm.batchQty) {
        outErrMsg = QString("Sản phẩm '%1' đã chọn đủ số lượng kế hoạch (%2/%3)!").arg(itm.productName).arg(itm.actualQty + curPending).arg(itm.batchQty);
        return false;
    }

    // 7. Check status eligibility
    int uid = 0, uProdId = 0; std::string curStatus; bool isSold = false;
    if (!user_query::get_unit_details_by_serial(db, snStd, uid, uProdId, curStatus, isSold)) {
        outErrMsg = QString("Không tìm thấy bản ghi cho serial '%1'.").arg(snClean);
        return false;
    }

    if (isSold || curStatus == "OUT") {
        outErrMsg = QString("Linh kiện [%1] đã xuất kho hoặc đã bán.").arg(snClean);
        return false;
    }

    if (transactionType == "SELLING" || transactionType == "SEL") {
        if (curStatus != "AVAILABLE") {
            outErrMsg = QString("Đơn bán hàng chỉ cho phép xuất linh kiện Khả dụng (Hiện tại: %1).").arg(translateUnitStatus(QString::fromStdString(curStatus)));
            return false;
        }
    } else if (transactionType == "WARRANTY_RETURN" || transactionType == "WRT") {
        if (curStatus != "WARRANTY" && curStatus != "SCRAPPED") {
            outErrMsg = QString("Đơn xuất trả bảo hành yêu cầu linh kiện Bảo hành hoặc Lỗi/hỏng (Hiện tại: %1).").arg(translateUnitStatus(QString::fromStdString(curStatus)));
            return false;
        }
    } else if (transactionType == "WARRANTY_REPLACEMENT_TO_CUSTOMER" || transactionType == "WRC") {
        if (curStatus != "AVAILABLE" && curStatus != "WARRANTY") {
            outErrMsg = QString("Đơn đổi trả bảo hành cho khách yêu cầu linh kiện Khả dụng hoặc Bảo hành (Hiện tại: %1).").arg(translateUnitStatus(QString::fromStdString(curStatus)));
            return false;
        }
    } else if (transactionType == "ADJUSTMENT_OUT" || transactionType == "ADJ") {
        if (curStatus == "OUT") {
            outErrMsg = "Linh kiện đã ở trạng thái Đã xuất, không thể điều chỉnh giảm.";
            return false;
        }
    }

    // 8. Add to pendingOutboundUnits
    PendingOutboundUnit pu;
    pu.unitId = uid;
    pu.productId = effPid;
    pu.productCode = itm.productCode;
    pu.productName = itm.productName;
    pu.serial = snStd;
    pu.currentStatus = curStatus;
    pu.addedTime = QDateTime::currentDateTime().toString("HH:mm:ss");
    pendingOutboundUnits.push_back(pu);
    pendingOutboundSerialSet.insert(snStd);
    pendingOutboundCountMap[effPid]++;

    hasModifiedUnits = true;
    return true;
}

void UnitEntryDialog::setupProductEntryTab()
{
    tabProductEntry = new QWidget(mainTabWidget);
    auto* mainLayout = new QVBoxLayout(tabProductEntry);
    mainLayout->setContentsMargins(6, 8, 6, 4);
    mainLayout->setSpacing(6);

    auto* splitter = new QSplitter(Qt::Horizontal, tabProductEntry);
    splitter->setChildrenCollapsible(false);

    // ========================================================
    // LEFT PANE: Searchable product list in this delivery batch
    // ========================================================
    auto* leftPane = new QWidget(splitter);
    auto* leftLayout = new QVBoxLayout(leftPane);
    leftLayout->setContentsMargins(0, 0, 6, 0);
    leftLayout->setSpacing(6);

    auto* leftTitle = new QLabel("📦 <b>1. Sản phẩm trong đợt nhận</b>", leftPane);
    leftTitle->setStyleSheet("font-size: 13px; color: #1e293b;");
    leftLayout->addWidget(leftTitle);

    auto* filterRow = new QHBoxLayout();
    filterRow->setSpacing(8);

    inboundProductSearchInput = new QLineEdit(leftPane);
    inboundProductSearchInput->setObjectName("inboundProductSearch");
    inboundProductSearchInput->setPlaceholderText("🔍 Tìm tên SP, Mã SP, Barcode...");
    inboundProductSearchInput->setClearButtonEnabled(true);
    inboundProductSearchInput->setMinimumWidth(250);
    inboundProductSearchInput->setMinimumHeight(32);
    inboundProductSearchInput->setStyleSheet(
        "QLineEdit { font-size: 12.5px; padding: 4px 10px; border: 1.5px solid #94a3b8; border-radius: 5px; background: #ffffff; color: #0f172a; }"
        "QLineEdit:focus { border: 1.5px solid #2563eb; }"
    );
    filterRow->addWidget(inboundProductSearchInput, 1);

    inboundOnlyRemainingCheck = new QCheckBox("Chỉ còn thiếu", leftPane);
    inboundOnlyRemainingCheck->setStyleSheet("font-size: 12px; font-weight: 600; color: #334155;");
    filterRow->addWidget(inboundOnlyRemainingCheck);
    leftLayout->addLayout(filterRow);

    inboundProductTable = new QTableWidget(leftPane);
    inboundProductTable->setObjectName("inboundProductTable");
    inboundProductTable->setColumnCount(5);
    inboundProductTable->setHorizontalHeaderLabels({"Tên sản phẩm", "Mã SP", "SL", "Đã nhận", "Thiếu"});
    inboundProductTable->setAlternatingRowColors(true);
    inboundProductTable->setSelectionMode(QAbstractItemView::SingleSelection);
    inboundProductTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    inboundProductTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    inboundProductTable->verticalHeader()->setVisible(false);
    inboundProductTable->verticalHeader()->setDefaultSectionSize(32);
    inboundProductTable->horizontalHeader()->setHighlightSections(false);
    inboundProductTable->horizontalHeader()->setStretchLastSection(false);
    inboundProductTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    inboundProductTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    inboundProductTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
    inboundProductTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
    inboundProductTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Interactive);
    inboundProductTable->setColumnWidth(1, 185);
    inboundProductTable->setColumnWidth(2, 55);
    inboundProductTable->setColumnWidth(3, 76);
    inboundProductTable->setColumnWidth(4, 64);
    inboundProductTable->setStyleSheet(
        "QTableWidget { background-color: #ffffff; alternate-background-color: #f8fafc; border: 1px solid #cbd5e1; border-radius: 6px; font-size: 12.5px; color: #0f172a; }"
        "QTableWidget::item { padding: 3px 6px; }"
        "QTableWidget::item:selected { background-color: #dbeafe; color: #0f172a; }"
        "QHeaderView::section { background-color: #f1f5f9; color: #334155; font-weight: 600; font-size: 12px; padding: 6px 6px; border: none; border-bottom: 1px solid #cbd5e1; }"
    );
    TableClipboardHelper::setupClipboardForTable(inboundProductTable);
    leftLayout->addWidget(inboundProductTable, 1);

    overallBatchProgressLabel = new QLabel("Tổng tiến độ toàn đợt nhận: Đã nhận 0 / 0 cái.", leftPane);
    overallBatchProgressLabel->setWordWrap(true);
    overallBatchProgressLabel->setStyleSheet("font-size: 11.5px; color: #475569; padding: 2px 2px;");
    leftLayout->addWidget(overallBatchProgressLabel);

    connect(inboundProductSearchInput, &QLineEdit::textChanged, this, [this](const QString&) {
        filterInboundProductTable();
    });
    connect(inboundOnlyRemainingCheck, &QCheckBox::toggled, this, [this](bool) {
        filterInboundProductTable();
    });
    connect(inboundProductSearchInput, &QLineEdit::returnPressed, this, [this]() {
        filterInboundProductTable();
        if (inboundProductTable) {
            int curRow = inboundProductTable->currentRow();
            if (curRow < 0 || inboundProductTable->isRowHidden(curRow)) {
                for (int r = 0; r < inboundProductTable->rowCount(); ++r) {
                    if (!inboundProductTable->isRowHidden(r)) {
                        inboundProductTable->selectRow(r);
                        break;
                    }
                }
            }
        }
        if (inboundSerialInput && inboundSerialInput->isEnabled()) {
            inboundSerialInput->setFocus();
        }
    });
    connect(inboundProductTable, &QTableWidget::itemSelectionChanged, this, [this]() {
        if (!inboundProductTable) return;
        int row = inboundProductTable->currentRow();
        if (row < 0) {
            onInboundProductSelected(0);
            return;
        }
        if (auto* it = inboundProductTable->item(row, 0)) {
            onInboundProductSelected(it->data(Qt::UserRole).toInt());
        }
    });

    // ========================================================
    // RIGHT PANE: Selected Product Progress, Serial Scan & Units
    // ========================================================
    auto* rightPane = new QWidget(splitter);
    auto* rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(6, 0, 0, 0);
    rightLayout->setSpacing(8);

    // 1. Selected Product & Progress Card
    prodProgressCard = new QFrame(rightPane);
    prodProgressCard->setObjectName("prodProgressCard");
    prodProgressCard->setStyleSheet(
        "QFrame#prodProgressCard {"
        "  background-color: #f8fafc;"
        "  border: 1.5px solid #cbd5e1;"
        "  border-radius: 8px;"
        "}"
        "QFrame#prodProgressCard QLabel { border: none; background: transparent; }"
    );
    auto* cardLayout = new QVBoxLayout(prodProgressCard);
    cardLayout->setContentsMargins(12, 8, 12, 8);
    cardLayout->setSpacing(6);

    auto* cardHeaderRow = new QHBoxLayout();
    cardHeaderRow->setSpacing(8);
    selectedProdTitleLabel = new QLabel("<b>Chọn một sản phẩm ở danh sách bên trái</b>", prodProgressCard);
    selectedProdTitleLabel->setWordWrap(true);
    selectedProdTitleLabel->setStyleSheet("font-size: 13.5px; color: #0f172a;");
    cardHeaderRow->addWidget(selectedProdTitleLabel, 1);

    prodProgressBadge = new QLabel("ĐANG NHẬP HÀNG", prodProgressCard);
    prodProgressBadge->setStyleSheet("background-color: #eff6ff; color: #2563eb; font-weight: bold; border-radius: 4px; padding: 3px 10px; font-size: 11px; border: 1px solid #bfdbfe;");
    cardHeaderRow->addWidget(prodProgressBadge);
    cardLayout->addLayout(cardHeaderRow);

    auto* statRow = new QHBoxLayout();
    statRow->setSpacing(12);

    prodTargetQtyLabel = new QLabel("Kế hoạch: <b>0</b>", prodProgressCard);
    prodTargetQtyLabel->setStyleSheet("font-size: 12px; color: #334155;");
    prodActualQtyLabel = new QLabel("Đã nhận: <b style='color:#16a34a;'>0</b>", prodProgressCard);
    prodActualQtyLabel->setStyleSheet("font-size: 12px; color: #334155;");
    prodRemQtyLabel = new QLabel("Còn thiếu: <b style='color:#ea580c;'>0</b>", prodProgressCard);
    prodRemQtyLabel->setStyleSheet("font-size: 12px; color: #334155;");

    statRow->addWidget(prodTargetQtyLabel);
    statRow->addWidget(new QLabel("|", prodProgressCard));
    statRow->addWidget(prodActualQtyLabel);
    statRow->addWidget(new QLabel("|", prodProgressCard));
    statRow->addWidget(prodRemQtyLabel);
    statRow->addStretch();
    cardLayout->addLayout(statRow);

    prodProgressBar = new QProgressBar(prodProgressCard);
    prodProgressBar->setRange(0, 100);
    prodProgressBar->setValue(0);
    prodProgressBar->setTextVisible(true);
    prodProgressBar->setFormat("%p% (%v / %m cái)");
    prodProgressBar->setMinimumHeight(20);
    prodProgressBar->setStyleSheet(
        "QProgressBar {"
        "  border: 1px solid #cbd5e1;"
        "  border-radius: 5px;"
        "  text-align: center;"
        "  font-weight: 600;"
        "  font-size: 11px;"
        "  color: #1e293b;"
        "  background-color: #f1f5f9;"
        "}"
        "QProgressBar::chunk {"
        "  background-color: #16a34a;"
        "  border-radius: 4px;"
        "}"
    );
    cardLayout->addWidget(prodProgressBar);
    rightLayout->addWidget(prodProgressCard, 0);

    // 2. Serial Input & Target Status Box
    auto* scanGroup = new QGroupBox("⚡ 2. Quét hoặc nhập mã Serial", rightPane);
    auto* scanLayout = new QVBoxLayout(scanGroup);
    scanLayout->setContentsMargins(10, 8, 10, 8);
    scanLayout->setSpacing(8);

    auto* statusRow = new QHBoxLayout();
    statusRow->setSpacing(8);
    auto* stLbl = new QLabel("Trạng thái khi nhập (*):", scanGroup);
    stLbl->setStyleSheet("font-weight: 600; font-size: 12.5px; color: #1e293b;");
    statusRow->addWidget(stLbl);

    inboundTargetStatusCombo = new QComboBox(scanGroup);
    inboundTargetStatusCombo->setMinimumWidth(195);
    inboundTargetStatusCombo->setMinimumHeight(32);
    inboundTargetStatusCombo->addItem("Khả dụng (Mới 100%)", "AVAILABLE");
    inboundTargetStatusCombo->addItem("Đang bảo hành", "WARRANTY");
    inboundTargetStatusCombo->addItem("Lỗi/hỏng", "SCRAPPED");
    inboundTargetStatusCombo->setStyleSheet(
        "QComboBox { font-size: 12.5px; font-weight: 600; padding: 3px 10px; color: #0f172a; background-color: #ffffff; border: 1.5px solid #94a3b8; border-radius: 5px; }"
        "QComboBox:disabled { color: #64748b; background-color: #f1f5f9; }"
    );
    if (transactionType == "WARRANTY_CHECKING" || transactionType == "WCK" ||
        transactionType == "WARRANTY_REPLACEMENT" || transactionType == "WRP") {
        inboundTargetStatusCombo->setCurrentIndex(1);
    }
    inboundTargetStatusCombo->setEnabled(!isLogisticsCompleted);
    statusRow->addWidget(inboundTargetStatusCombo);
    statusRow->addStretch(1);

    openSimFromTab1Btn = new QPushButton("🧪", scanGroup);
    openSimFromTab1Btn->setObjectName("simHelperBtn");
    openSimFromTab1Btn->setFixedSize(28, 28);
    openSimFromTab1Btn->setCursor(Qt::PointingHandCursor);
    openSimFromTab1Btn->setFocusPolicy(Qt::NoFocus);
    openSimFromTab1Btn->setToolTip("Công cụ giả lập máy quét barcode");
    openSimFromTab1Btn->setStyleSheet(
        "QPushButton { background-color: transparent; border: 1px solid transparent; border-radius: 5px; color: #94a3b8; font-size: 13px; padding: 0px; }"
        "QPushButton:hover { background-color: #f1f5f9; border: 1px solid #cbd5e1; color: #475569; }"
        "QPushButton:pressed { background-color: #e2e8f0; }"
        "QPushButton:disabled { color: #cbd5e1; }"
    );
    connect(openSimFromTab1Btn, &QPushButton::clicked, this, &UnitEntryDialog::onOpenSimulationToolsDialog);
    statusRow->addWidget(openSimFromTab1Btn);
    scanLayout->addLayout(statusRow);

    auto* inputRow = new QHBoxLayout();
    inputRow->setSpacing(6);

    inboundSerialInput = new QLineEdit(scanGroup);
    inboundSerialInput->setPlaceholderText("Quét mã Serial (SN-XXXXXXX) rồi nhấn Enter...");
    inboundSerialInput->setClearButtonEnabled(true);
    inboundSerialInput->setMinimumHeight(34);
    inboundSerialInput->setStyleSheet("font-size: 12.5px; font-weight: 600; padding: 3px 10px; border: 1.5px solid #94a3b8; border-radius: 5px;");
    inboundSerialInput->setEnabled(!isLogisticsCompleted);
    connect(inboundSerialInput, &QLineEdit::returnPressed, this, &UnitEntryDialog::onRecordInboundSerial);
    inputRow->addWidget(inboundSerialInput, 1);

    recordInboundSerialBtn = new QPushButton("➕ Ghi nhận", scanGroup);
    recordInboundSerialBtn->setCursor(Qt::PointingHandCursor);
    recordInboundSerialBtn->setMinimumHeight(34);
    recordInboundSerialBtn->setStyleSheet(
        "QPushButton { background-color: #16a34a; border: none; border-radius: 5px; padding: 4px 16px; font-size: 12.5px; font-weight: 600; color: #ffffff; }"
        "QPushButton:hover { background-color: #15803d; }"
        "QPushButton:disabled { background-color: #94a3b8; }"
    );
    recordInboundSerialBtn->setEnabled(!isLogisticsCompleted);
    connect(recordInboundSerialBtn, &QPushButton::clicked, this, &UnitEntryDialog::onRecordInboundSerial);
    inputRow->addWidget(recordInboundSerialBtn);

    batchPasteSerialsBtn = new QPushButton("📋 Dán nhiều...", scanGroup);
    batchPasteSerialsBtn->setCursor(Qt::PointingHandCursor);
    batchPasteSerialsBtn->setMinimumHeight(34);
    batchPasteSerialsBtn->setStyleSheet(
        "QPushButton { background-color: #f8fafc; border: 1px solid #cbd5e1; border-radius: 5px; padding: 4px 12px; font-size: 12px; font-weight: 600; color: #334155; }"
        "QPushButton:hover { background-color: #e2e8f0; }"
        "QPushButton:disabled { background-color: #f1f5f9; color: #94a3b8; border-color: #cbd5e1; }"
    );
    batchPasteSerialsBtn->setEnabled(!isLogisticsCompleted);
    connect(batchPasteSerialsBtn, &QPushButton::clicked, this, &UnitEntryDialog::onBatchPasteSerials);
    inputRow->addWidget(batchPasteSerialsBtn);
    scanLayout->addLayout(inputRow);

    inboundFeedbackLabel = new QLabel("⚪ Sẵn sàng quét mã...", scanGroup);
    inboundFeedbackLabel->setWordWrap(true);
    inboundFeedbackLabel->setStyleSheet("font-size: 11.5px; color: #64748b; font-weight: 500;");
    scanLayout->addWidget(inboundFeedbackLabel);
    rightLayout->addWidget(scanGroup, 0);

    // 3. Units Table for this selected product
    auto* tableHeaderRow = new QHBoxLayout();
    auto* tblTitle = new QLabel("📋 <b>Danh sách linh kiện đã nhận của sản phẩm này:</b>", rightPane);
    tblTitle->setStyleSheet("font-size: 13px; color: #1e293b;");
    tableHeaderRow->addWidget(tblTitle);
    tableHeaderRow->addStretch();

    prodUnitsCountLabel = new QLabel("(0 cái)", rightPane);
    prodUnitsCountLabel->setStyleSheet("font-size: 12px; color: #64748b; font-weight: 600;");
    tableHeaderRow->addWidget(prodUnitsCountLabel);
    rightLayout->addLayout(tableHeaderRow);

    prodUnitsTable = new QTableWidget(rightPane);
    prodUnitsTable->setColumnCount(6);
    prodUnitsTable->setHorizontalHeaderLabels({"STT", "Số Serial (SN)", "Trạng thái", "Thời gian ghi nhận", "Phân loại", "Thao tác"});
    prodUnitsTable->setAlternatingRowColors(true);
    prodUnitsTable->verticalHeader()->setVisible(false);
    prodUnitsTable->verticalHeader()->setDefaultSectionSize(32);
    prodUnitsTable->setColumnWidth(0, 45);
    prodUnitsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    prodUnitsTable->setColumnWidth(2, 140);
    prodUnitsTable->setColumnWidth(3, 150);
    prodUnitsTable->setColumnWidth(4, 115);
    prodUnitsTable->setColumnWidth(5, 90);
    prodUnitsTable->setStyleSheet(
        "QTableWidget { background-color: #ffffff; alternate-background-color: #f8fafc; border: 1px solid #e2e8f0; border-radius: 6px; font-size: 12px; }"
        "QHeaderView::section { background-color: #f1f5f9; color: #334155; font-weight: 600; padding: 6px 8px; border: none; border-bottom: 1px solid #cbd5e1; }"
    );
    TableClipboardHelper::setupClipboardForTable(prodUnitsTable);
    rightLayout->addWidget(prodUnitsTable, 1);

    splitter->addWidget(leftPane);
    splitter->addWidget(rightPane);
    splitter->setStretchFactor(0, 44);
    splitter->setStretchFactor(1, 56);
    splitter->setSizes({640, 820});
    mainLayout->addWidget(splitter, 1);

    connect(prodUnitsTable, &QTableWidget::cellClicked, this, [this](int row, int col) {
        if (isLogisticsCompleted || row < 0 || row >= prodUnitsTable->rowCount()) return;
        auto* snItem = prodUnitsTable->item(row, 1);
        if (!snItem) return;
        std::string sn = snItem->text().trimmed().toStdString();

        if (col == 5) {
            if (isSerialInPending(sn)) {
                removePendingUnitBySerial(sn);
            }
        } else if (col == 2) {
            QStringList opts = getAllowedStatusOptions();
            if (opts.isEmpty()) return;

            QMenu menu(this);
            menu.setStyleSheet(
                "QMenu { background-color: #ffffff; color: #0f172a; border: 1px solid #cbd5e1; border-radius: 6px; padding: 4px; }"
                "QMenu::item { background-color: transparent; color: #0f172a; padding: 6px 18px; border-radius: 4px; }"
                "QMenu::item:selected { background-color: #eff6ff; color: #1d4ed8; font-weight: 600; }"
            );
            for (const auto& opt : opts) {
                auto* act = menu.addAction(translateUnitStatus(opt));
                connect(act, &QAction::triggered, [this, sn, opt]() {
                    for (auto& pending : pendingInboundUnits) {
                        if (pending.serial == sn) {
                            pending.status = opt.toStdString();
                            hasModifiedUnits = true;
                            refreshAllViews(false);
                            return;
                        }
                    }
                    for (auto& u : stagedUnits) {
                        if (u.serial == sn) {
                            onUnitStatusChanged(u.unitId, opt);
                            return;
                        }
                    }
                });
            }
            menu.exec(QCursor::pos());
        }
    });
}

int UnitEntryDialog::findBatchItemIndexByProductId(int productId) const
{
    if (productId <= 0) return -1;
    for (size_t i = 0; i < batchItems.size(); ++i) {
        if (batchItems[i].productId == productId) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void UnitEntryDialog::filterInboundProductTable()
{
    if (!inboundProductTable) return;

    const QString kw = inboundProductSearchInput ? inboundProductSearchInput->text().trimmed() : QString();
    const bool onlyRem = inboundOnlyRemainingCheck && inboundOnlyRemainingCheck->isChecked();

    std::unordered_set<int> matchedPids;
    bool useSearchFilter = !kw.isEmpty();

    if (useSearchFilter && db) {
        Vector<int> batchPids;
        for (const auto& itm : batchItems) {
            batchPids.push_back(itm.productId);
        }
        Vector<Record> found;
        bool exactHash = false;
        user_query::search_products_for_picker(
            db, kw.toStdString(), "", "", false, batchPids, found, exactHash
        );
        for (size_t i = 0; i < found.size(); ++i) {
            matchedPids.insert(ProductPickerWidget::recInt(found[i], "product_id", 0));
        }
    }

    int firstVisibleRow = -1;
    int selectedRow = inboundProductTable->currentRow();
    bool selectedVisible = false;

    for (int r = 0; r < inboundProductTable->rowCount(); ++r) {
        auto* itName = inboundProductTable->item(r, 0);
        if (!itName) continue;
        int pid = itName->data(Qt::UserRole).toInt();
        int rem = itName->data(Qt::UserRole + 1).toInt();

        bool visible = true;
        if (onlyRem && rem <= 0) visible = false;
        if (visible && useSearchFilter && matchedPids.find(pid) == matchedPids.end()) {
            visible = false;
        }
        inboundProductTable->setRowHidden(r, !visible);
        if (visible) {
            if (firstVisibleRow < 0) firstVisibleRow = r;
            if (r == selectedRow) selectedVisible = true;
        }
    }

    if (!selectedVisible && firstVisibleRow >= 0) {
        inboundProductTable->selectRow(firstVisibleRow);
    } else if (!selectedVisible && firstVisibleRow < 0) {
        onInboundProductSelected(0);
    }
}

void UnitEntryDialog::refreshProductEntryTab(bool scrollToBottom)
{
    if (hubType != HubType::INBOUND || !inboundProductTable) return;

    int totalBatchUnits = 0;
    int totalActualUnits = 0;
    int prevPid = selectedInboundProductId;

    inboundProductTable->setUpdatesEnabled(false);
    inboundProductTable->blockSignals(true);
    inboundProductTable->setRowCount(static_cast<int>(batchItems.size()));

    QFont boldNameFont = font();
    boldNameFont.setWeight(QFont::DemiBold);

    int restoreRow = -1;
    for (int r = 0; r < static_cast<int>(batchItems.size()); ++r) {
        const auto& itm = batchItems[static_cast<size_t>(r)];
        int pendingForItm = getPendingCountForProduct(itm.productId);
        int effActual = itm.actualQty + pendingForItm;
        int rem = std::max(0, itm.batchQty - effActual);

        totalBatchUnits += itm.batchQty;
        totalActualUnits += effActual;

        auto* itName = new QTableWidgetItem(itm.productName);
        itName->setFont(boldNameFont);
        itName->setData(Qt::UserRole, itm.productId);
        itName->setData(Qt::UserRole + 1, rem);

        auto* itCode = new QTableWidgetItem(itm.productCode);
        itCode->setForeground(QColor("#1d4ed8"));

        auto* itPlan = new QTableWidgetItem(QString::number(itm.batchQty));
        itPlan->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        auto* itAct = new QTableWidgetItem(QString::number(effActual));
        itAct->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        itAct->setForeground(QColor(effActual > 0 ? "#16a34a" : "#64748b"));
        if (effActual > 0) {
            QFont bf = itAct->font();
            bf.setBold(true);
            itAct->setFont(bf);
        }

        auto* itRem = new QTableWidgetItem(rem == 0 ? "✓" : QString::number(rem));
        itRem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        itRem->setForeground(QColor(rem == 0 ? "#16a34a" : "#ea580c"));
        QFont rf = itRem->font();
        rf.setBold(true);
        itRem->setFont(rf);

        inboundProductTable->setItem(r, 0, itName);
        inboundProductTable->setItem(r, 1, itCode);
        inboundProductTable->setItem(r, 2, itPlan);
        inboundProductTable->setItem(r, 3, itAct);
        inboundProductTable->setItem(r, 4, itRem);

        if (prevPid > 0 && itm.productId == prevPid) {
            restoreRow = r;
        }
    }

    if (restoreRow < 0 && !batchItems.empty()) {
        restoreRow = 0;
    }
    if (restoreRow >= 0) {
        inboundProductTable->selectRow(restoreRow);
        selectedInboundProductId = batchItems[static_cast<size_t>(restoreRow)].productId;
    } else {
        selectedInboundProductId = 0;
    }

    inboundProductTable->blockSignals(false);
    inboundProductTable->setUpdatesEnabled(true);

    filterInboundProductTable();

    if (overallBatchProgressLabel) {
        int totalPending = static_cast<int>(pendingInboundUnits.size());
        QString progText = QString("Tổng tiến độ toàn đợt: Đã nhận <b>%1 / %2</b> cái")
            .arg(totalActualUnits).arg(totalBatchUnits);
        if (totalPending > 0) {
            progText += QString(" <span style='color: #2563eb;'>(+%1 chờ lưu)</span>").arg(totalPending);
        }
        progText += QString(" | Còn thiếu: <b>%1</b> cái.").arg(std::max(0, totalBatchUnits - totalActualUnits));
        overallBatchProgressLabel->setText(progText);
    }

    int prevScroll = prodUnitsTable && prodUnitsTable->verticalScrollBar() ? prodUnitsTable->verticalScrollBar()->value() : 0;
    onInboundProductSelected(selectedInboundProductId);

    if (prodUnitsTable) {
        if (scrollToBottom) {
            prodUnitsTable->scrollToBottom();
        } else if (prodUnitsTable->verticalScrollBar()) {
            prodUnitsTable->verticalScrollBar()->setValue(prevScroll);
        }
    }
}

void UnitEntryDialog::onInboundProductSelected(int productId)
{
    int index = findBatchItemIndexByProductId(productId);
    selectedInboundProductId = (index >= 0) ? productId : 0;

    if (index < 0) {
        if (selectedProdTitleLabel) {
            selectedProdTitleLabel->setText("<b>Chọn một sản phẩm ở danh sách bên trái</b>");
        }
        if (prodProgressBar) {
            prodProgressBar->setMaximum(1);
            prodProgressBar->setValue(0);
        }
        if (prodUnitsTable) prodUnitsTable->setRowCount(0);
        if (inboundSerialInput) inboundSerialInput->setEnabled(false);
        if (recordInboundSerialBtn) recordInboundSerialBtn->setEnabled(false);
        if (batchPasteSerialsBtn) batchPasteSerialsBtn->setEnabled(false);
        return;
    }

    const auto& itm = batchItems[static_cast<size_t>(index)];
    if (selectedProdTitleLabel) {
        selectedProdTitleLabel->setText(
            QString("<b>%1</b> <span style='color:#1d4ed8; font-size:12px; font-weight:600;'>[%2]</span>")
                .arg(itm.productName, itm.productCode)
        );
    }
    int pid = itm.productId;
    int target = itm.batchQty;
    int pendingCount = getPendingCountForProduct(pid);
    int totalActual = itm.actualQty + pendingCount;
    int rem = std::max(0, target - totalActual);

    if (prodTargetQtyLabel) {
        prodTargetQtyLabel->setText(QString("Kế hoạch: <b>%1</b> cái").arg(target));
    }
    if (prodActualQtyLabel) {
        if (pendingCount > 0) {
            prodActualQtyLabel->setText(QString("Đã nhận: <b style='color:#16a34a;'>%1</b> <span style='color:#2563eb;'>(+%2 chờ lưu)</span> cái")
                .arg(totalActual).arg(pendingCount));
        } else {
            prodActualQtyLabel->setText(QString("Đã nhận: <b style='color:#16a34a;'>%1</b> cái").arg(totalActual));
        }
    }
    if (prodRemQtyLabel) {
        prodRemQtyLabel->setText(QString("Còn thiếu: <b style='color:%1;'>%2</b> cái")
            .arg(rem == 0 ? "#16a34a" : "#ea580c").arg(rem));
    }

    if (prodProgressBar) {
        prodProgressBar->setMaximum(target > 0 ? target : 1);
        prodProgressBar->setValue(totalActual);
        if (rem == 0) {
            prodProgressBar->setStyleSheet(
                "QProgressBar { border: 1px solid #86efac; border-radius: 6px; text-align: center; font-weight: bold; font-size: 11px; color: #166534; background-color: #f0fdf4; }"
                "QProgressBar::chunk { background-color: #22c55e; border-radius: 5px; }"
            );
        } else {
            prodProgressBar->setStyleSheet(
                "QProgressBar { border: 1px solid #cbd5e1; border-radius: 6px; text-align: center; font-weight: bold; font-size: 11px; color: #1e293b; background-color: #f1f5f9; }"
                "QProgressBar::chunk { background-color: #16a34a; border-radius: 5px; }"
            );
        }
    }

    bool isDone = (rem == 0);
    if (prodProgressBadge) {
        if (isDone) {
            if (pendingCount > 0) {
                prodProgressBadge->setText("✅ ĐÃ ĐỦ SỐ LƯỢNG (Chờ lưu)");
                prodProgressBadge->setStyleSheet("background-color: #fef3c7; color: #b45309; font-weight: bold; border-radius: 4px; padding: 3px 10px; font-size: 11px; border: 1px solid #fde68a;");
            } else {
                prodProgressBadge->setText("✅ ĐÃ ĐỦ SỐ LƯỢNG");
                prodProgressBadge->setStyleSheet("background-color: #dcfce7; color: #15803d; font-weight: bold; border-radius: 4px; padding: 3px 10px; font-size: 11px; border: 1px solid #86efac;");
            }
        } else {
            prodProgressBadge->setText("ĐANG NHẬP HÀNG");
            prodProgressBadge->setStyleSheet("background-color: #eff6ff; color: #2563eb; font-weight: bold; border-radius: 4px; padding: 3px 10px; font-size: 11px; border: 1px solid #bfdbfe;");
        }
    }

    if (prodProgressCard) {
        if (isDone) {
            prodProgressCard->setStyleSheet("QFrame#prodProgressCard { background-color: #f0fdf4; border: 1.5px solid #86efac; border-radius: 8px; padding: 10px 14px; }");
        } else {
            prodProgressCard->setStyleSheet("QFrame#prodProgressCard { background-color: #f8fafc; border: 1.5px solid #cbd5e1; border-radius: 8px; padding: 10px 14px; }");
        }
    }

    if (inboundSerialInput) {
        inboundSerialInput->setEnabled(!isLogisticsCompleted && !isDone);
        if (isDone) {
            inboundSerialInput->setPlaceholderText("✅ Sản phẩm này đã nhận đủ số lượng.");
        } else {
            inboundSerialInput->setPlaceholderText(QString("Quét mã vạch hoặc nhập Serial cho [%1] rồi nhấn Enter...").arg(itm.productCode));
        }
    }
    if (recordInboundSerialBtn) recordInboundSerialBtn->setEnabled(!isLogisticsCompleted && !isDone);
    if (batchPasteSerialsBtn) batchPasteSerialsBtn->setEnabled(!isLogisticsCompleted && !isDone);

    // Refresh units table for this product
    if (prodUnitsTable) {
        prodUnitsTable->setUpdatesEnabled(false);
        prodUnitsTable->blockSignals(true);
        prodUnitsTable->setRowCount(0);

        // 1. Units already in DB
        std::vector<const StagedUnit*> pUnits;
        for (const auto& u : stagedUnits) {
            if (u.productId == pid) {
                pUnits.push_back(&u);
            }
        }

        // 2. Units in pending staging
        std::vector<const PendingInboundUnit*> pPending;
        for (const auto& pu : pendingInboundUnits) {
            if (pu.productId == pid) {
                pPending.push_back(&pu);
            }
        }

        int totalRows = static_cast<int>(pUnits.size() + pPending.size());
        prodUnitsTable->setRowCount(totalRows);

        int rowIdx = 0;
        // Render DB units
        for (const auto* u : pUnits) {
            auto* itStt = new QTableWidgetItem(QString::number(rowIdx + 1));
            itStt->setTextAlignment(Qt::AlignCenter);

            auto* itSn = new QTableWidgetItem(QString::fromStdString(u->serial));
            itSn->setFont(QFont("Consolas", font().pointSize(), QFont::Bold));

            QString curSt = QString::fromStdString(u->currentStatus);
            QString dispCurSt = translateUnitStatus(curSt);
            auto* itSt = new QTableWidgetItem(isLogisticsCompleted ? dispCurSt : dispCurSt + " ▾");
            itSt->setTextAlignment(Qt::AlignCenter);
            itSt->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
            if (!isLogisticsCompleted) {
                itSt->setToolTip("Nhấn để thay đổi trạng thái");
            }
            if (curSt == "AVAILABLE") itSt->setForeground(QColor(22, 163, 74));
            else if (curSt == "WARRANTY") itSt->setForeground(QColor(37, 99, 235));
            else if (curSt == "SCRAPPED") itSt->setForeground(QColor(220, 38, 38));
            else if (curSt == "OUT") itSt->setForeground(QColor(234, 88, 12));
            else itSt->setForeground(QColor(71, 85, 105));
            prodUnitsTable->setItem(rowIdx, 2, itSt);

            auto* itTime = new QTableWidgetItem("Đã lưu");
            itTime->setTextAlignment(Qt::AlignCenter);
            itTime->setForeground(QColor("#64748b"));

            QTableWidgetItem* itClass = nullptr;
            if (!u->originalStatus.empty() && u->originalStatus != u->savedStatus) {
                itClass = new QTableWidgetItem("Đã lưu");
                itClass->setForeground(QColor("#16a34a"));
                itClass->setToolTip(QString("Đã đổi trạng thái và lưu (%1 -> %2)")
                    .arg(translateUnitStatus(QString::fromStdString(u->originalStatus)), translateUnitStatus(QString::fromStdString(u->savedStatus))));
            } else if (u->isModified) {
                itClass = new QTableWidgetItem("Chưa lưu");
                itClass->setForeground(QColor("#d97706"));
            } else {
                itClass = new QTableWidgetItem("Đã lưu");
                itClass->setForeground(QColor("#15803d"));
            }
            itClass->setTextAlignment(Qt::AlignCenter);
            itClass->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));

            auto* itAct = new QTableWidgetItem("-");
            itAct->setTextAlignment(Qt::AlignCenter);
            itAct->setForeground(QColor("#94a3b8"));

            prodUnitsTable->setItem(rowIdx, 0, itStt);
            prodUnitsTable->setItem(rowIdx, 1, itSn);
            prodUnitsTable->setItem(rowIdx, 3, itTime);
            prodUnitsTable->setItem(rowIdx, 4, itClass);
            prodUnitsTable->setItem(rowIdx, 5, itAct);

            rowIdx++;
        }

        // Render Pending units
        for (const auto* pu : pPending) {
            auto* itStt = new QTableWidgetItem(QString::number(rowIdx + 1));
            itStt->setTextAlignment(Qt::AlignCenter);

            auto* itSn = new QTableWidgetItem(QString::fromStdString(pu->serial));
            itSn->setFont(QFont("Consolas", font().pointSize(), QFont::Bold));
            itSn->setForeground(QColor("#1e40af"));

            QString curSt = QString::fromStdString(pu->status);
            QString dispCurSt = translateUnitStatus(curSt);
            auto* itSt = new QTableWidgetItem(isLogisticsCompleted ? dispCurSt : dispCurSt + " ▾");
            itSt->setTextAlignment(Qt::AlignCenter);
            itSt->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
            itSt->setForeground(QColor("#1e40af"));
            if (!isLogisticsCompleted) {
                itSt->setToolTip("Nhấn để thay đổi trạng thái");
            }
            prodUnitsTable->setItem(rowIdx, 2, itSt);

            auto* itTime = new QTableWidgetItem(pu->addedTime.isEmpty() ? "Mới quét" : pu->addedTime);
            itTime->setTextAlignment(Qt::AlignCenter);
            itTime->setForeground(QColor("#2563eb"));

            auto* itClass = new QTableWidgetItem("Chưa lưu");
            itClass->setTextAlignment(Qt::AlignCenter);
            itClass->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
            itClass->setForeground(QColor("#2563eb"));

            auto* itAct = new QTableWidgetItem(isLogisticsCompleted ? "-" : "🗑️ Xóa");
            itAct->setTextAlignment(Qt::AlignCenter);
            itAct->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
            if (!isLogisticsCompleted) {
                itAct->setForeground(QColor("#dc2626"));
                itAct->setToolTip("Nhấn để xóa khỏi danh sách chờ lưu");
            } else {
                itAct->setForeground(QColor("#94a3b8"));
            }

            prodUnitsTable->setItem(rowIdx, 0, itStt);
            prodUnitsTable->setItem(rowIdx, 1, itSn);
            prodUnitsTable->setItem(rowIdx, 3, itTime);
            prodUnitsTable->setItem(rowIdx, 4, itClass);
            prodUnitsTable->setItem(rowIdx, 5, itAct);

            rowIdx++;
        }

        prodUnitsTable->blockSignals(false);
        prodUnitsTable->viewport()->update();
        prodUnitsTable->setUpdatesEnabled(true);

        if (prodUnitsCountLabel) {
            if (pPending.size() > 0) {
                prodUnitsCountLabel->setText(
                    QString("(%1 đã lưu + <b style='color:#2563eb;'>%2 chờ lưu</b>)").arg(pUnits.size()).arg(pPending.size())
                );
            } else {
                prodUnitsCountLabel->setText(QString("(%1 cái)").arg(pUnits.size()));
            }
        }
    }
}

void UnitEntryDialog::onRecordInboundSerial()
{
    if (!db || hubType != HubType::INBOUND || isLogisticsCompleted) return;
    int curIdx = findBatchItemIndexByProductId(selectedInboundProductId);
    if (curIdx < 0 || curIdx >= static_cast<int>(batchItems.size())) return;

    const auto& itm = batchItems[curIdx];
    int pid = itm.productId;

    QString inputSn = inboundSerialInput ? inboundSerialInput->text().trimmed().toUpper() : "";
    if (inputSn.isEmpty()) {
        showToast("⚠️ Vui lòng nhập hoặc quét mã Serial.", false);
        if (inboundSerialInput) inboundSerialInput->setFocus();
        return;
    }

    QString targetSt = inboundTargetStatusCombo ? inboundTargetStatusCombo->currentData().toString() : "AVAILABLE";
    if (targetSt.isEmpty()) targetSt = "AVAILABLE";

    QString errMsg;
    bool ok = recordPendingInboundSerial(pid, inputSn, targetSt, errMsg);
    if (!ok) {
        showToast(QString("❌ %1").arg(errMsg), false);
        if (inboundFeedbackLabel) {
            inboundFeedbackLabel->setText(QString("❌ %1").arg(errMsg));
            inboundFeedbackLabel->setStyleSheet("font-size: 12px; color: #dc2626; font-weight: 600;");
        }
        if (inboundSerialInput) {
            inboundSerialInput->selectAll();
            inboundSerialInput->setFocus();
        }
        return;
    }

    if (inboundSerialInput) {
        inboundSerialInput->clear();
        inboundSerialInput->setFocus();
    }
}

void UnitEntryDialog::onBatchPasteSerials()
{
    if (!db || hubType != HubType::INBOUND || isLogisticsCompleted) return;
    int curIdx = findBatchItemIndexByProductId(selectedInboundProductId);
    if (curIdx < 0 || curIdx >= static_cast<int>(batchItems.size())) return;

    const auto& itm = batchItems[curIdx];
    int pid = itm.productId;
    int curPending = getPendingCountForProduct(pid);
    int rem = itm.batchQty - (itm.actualQty + curPending);
    if (rem <= 0) {
        QMessageBox::information(this, "Thông báo", "Sản phẩm này đã nhận đủ số lượng kế hoạch.");
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(QString("Dán Nhiều Serial Cho Sản Phẩm: [%1] %2").arg(itm.productCode, itm.productName));
    dlg.resize(500, 400);

    auto* layout = new QVBoxLayout(&dlg);
    layout->addWidget(new QLabel(QString("Nhập danh sách mã Serial cho sản phẩm <b>[%1] %2</b><br>"
                                        "(Còn thiếu <b>%3</b> cái. Mỗi dòng một mã hoặc cách nhau bằng dấu phẩy):")
                                        .arg(itm.productCode, itm.productName).arg(rem)));

    auto* textEdit = new QTextEdit(&dlg);
    textEdit->setPlaceholderText("SN-0010001\nSN-0010002\nSN-0010003...");
    layout->addWidget(textEdit);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto* cancelBtn = new QPushButton("Hủy bỏ", &dlg);
    auto* okBtn = new QPushButton("🚀 Đưa vào danh sách chờ lưu", &dlg);
    okBtn->setStyleSheet("background-color: #2563eb; color: #ffffff; font-weight: 600; padding: 6px 14px; border-radius: 4px;");
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(okBtn);
    layout->addLayout(btnRow);

    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

    if (dlg.exec() != QDialog::Accepted) return;

    QString text = textEdit->toPlainText();
    QStringList rawList = text.split(QRegularExpression("[\\r\\n,;\\s]+"), Qt::SkipEmptyParts);

    if (rawList.empty()) return;

    QString targetSt = inboundTargetStatusCombo ? inboundTargetStatusCombo->currentData().toString() : "AVAILABLE";
    int successCount = 0;
    QString lastError = "";

    for (const auto& raw : rawList) {
        QString sn = raw.trimmed().toUpper();
        if (sn.isEmpty()) continue;

        QString errMsg;
        if (recordPendingInboundSerial(pid, sn, targetSt, errMsg, false)) {
            successCount++;
        } else {
            lastError = errMsg;
        }
    }

    if (successCount > 0) {
        refreshAllViews(true);
        QMessageBox::information(this, "Kết quả nhập hàng",
            QString("Đã thêm thành công <b>%1 / %2</b> mã Serial vào danh sách chờ lưu cho sản phẩm [%3]!<br><br>"
                    "<i>Lưu ý:</i> Các mã này đang ở trạng thái <b>Chờ lưu</b> trên giao diện. "
                    "Bạn có thể kiểm tra, xóa bỏ nếu nhập nhầm, hoặc bấm nút <b>'Xác nhận lưu kết quả'</b> để lưu vào hệ thống.")
                .arg(successCount).arg(rawList.size()).arg(itm.productCode));
    } else {
        QMessageBox::warning(this, "Không thể ghi nhận",
            QString("Không thêm được Serial nào vào danh sách chờ lưu.\nLỗi: %1").arg(lastError));
    }
}

void UnitEntryDialog::refreshBatchUnitsTable(bool scrollToBottom)
{
    if (!batchUnitsTable) return;

    int prevScroll = batchUnitsTable->verticalScrollBar() ? batchUnitsTable->verticalScrollBar()->value() : 0;

    batchUnitsTable->setSortingEnabled(false);
    batchUnitsTable->setUpdatesEnabled(false);
    batchUnitsTable->blockSignals(true);
    batchUnitsTable->setRowCount(0);

    QStringList allowedStatuses = getAllowedStatusOptions();

    int totalRows = static_cast<int>(stagedUnits.size() + pendingInboundUnits.size() + pendingOutboundUnits.size());
    batchUnitsTable->setRowCount(totalRows);

    int pendingTotal = static_cast<int>(pendingInboundUnits.size() + pendingOutboundUnits.size());
    if (batchUnitsCountLabel) {
        if (pendingTotal > 0) {
            batchUnitsCountLabel->setText(QString("(%1 đã lưu + <b style='color:#2563eb;'>%2 chờ lưu/xuất</b>)")
                .arg(stagedUnits.size()).arg(pendingTotal));
        } else {
            batchUnitsCountLabel->setText(QString("(%1 linh kiện)").arg(stagedUnits.size()));
        }
    }

    int rowIdx = 0;

    // 1. Render DB staged units
    for (const auto& u : stagedUnits) {
        auto* itStt = new QTableWidgetItem(QString::number(rowIdx + 1));
        itStt->setTextAlignment(Qt::AlignCenter);

        auto* itSn = new QTableWidgetItem(QString::fromStdString(u.serial));
        itSn->setFont(QFont("Consolas", font().pointSize()));

        auto* itCode = new QTableWidgetItem(u.productCode);
        auto* itName = new QTableWidgetItem(u.productName);

        QString origSt = QString::fromStdString(u.originalStatus);
        if (origSt.isEmpty()) origSt = "(Tạo mới)";
        else origSt = translateUnitStatus(origSt);
        auto* itOrig = new QTableWidgetItem(origSt);
        itOrig->setTextAlignment(Qt::AlignCenter);
        itOrig->setForeground(QColor(100, 116, 139));

        batchUnitsTable->setItem(rowIdx, 0, itStt);
        batchUnitsTable->setItem(rowIdx, 1, itSn);
        batchUnitsTable->setItem(rowIdx, 2, itCode);
        batchUnitsTable->setItem(rowIdx, 3, itName);
        batchUnitsTable->setItem(rowIdx, 4, itOrig);

        QString curStatusStr = QString::fromStdString(u.currentStatus);
        QString dispCurStatus = translateUnitStatus(curStatusStr);
        auto* itSt = new QTableWidgetItem(isLogisticsCompleted ? dispCurStatus : dispCurStatus + " ▾");
        itSt->setTextAlignment(Qt::AlignCenter);
        itSt->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        if (!isLogisticsCompleted) {
            itSt->setToolTip("Nhấn để thay đổi trạng thái");
        }
        if (curStatusStr == "AVAILABLE") itSt->setForeground(QColor(22, 163, 74));
        else if (curStatusStr == "WARRANTY") itSt->setForeground(QColor(37, 99, 235));
        else if (curStatusStr == "SCRAPPED") itSt->setForeground(QColor(220, 38, 38));
        else if (curStatusStr == "OUT") itSt->setForeground(QColor(234, 88, 12));
        else itSt->setForeground(QColor(71, 85, 105));
        batchUnitsTable->setItem(rowIdx, 5, itSt);

        QTableWidgetItem* itClass = nullptr;
        if (!u.originalStatus.empty() && u.originalStatus != u.savedStatus) {
            itClass = new QTableWidgetItem("Đã lưu");
            itClass->setForeground(QColor("#16a34a"));
            itClass->setToolTip(QString("Đã đổi trạng thái — Ban đầu: %1 -> Hiện tại: %2")
                .arg(translateUnitStatus(QString::fromStdString(u.originalStatus)), translateUnitStatus(QString::fromStdString(u.savedStatus))));
        } else if (u.isModified) {
            itClass = new QTableWidgetItem("Chưa lưu");
            itClass->setForeground(QColor("#d97706"));
            itClass->setToolTip("Chờ lưu thay đổi");
        } else {
            itClass = new QTableWidgetItem("Đã lưu");
            itClass->setForeground(QColor("#64748b"));
        }
        itClass->setTextAlignment(Qt::AlignCenter);
        itClass->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        batchUnitsTable->setItem(rowIdx, 6, itClass);

        auto* itAct = new QTableWidgetItem("-");
        itAct->setTextAlignment(Qt::AlignCenter);
        itAct->setForeground(QColor("#94a3b8"));
        batchUnitsTable->setItem(rowIdx, 7, itAct);

        rowIdx++;
    }

    // 2. Render Pending Inbound units
    for (const auto& pu : pendingInboundUnits) {
        auto* itStt = new QTableWidgetItem(QString::number(rowIdx + 1));
        itStt->setTextAlignment(Qt::AlignCenter);

        auto* itSn = new QTableWidgetItem(QString::fromStdString(pu.serial));
        itSn->setFont(QFont("Consolas", font().pointSize(), QFont::Bold));
        itSn->setForeground(QColor("#1e40af"));

        auto* itCode = new QTableWidgetItem(pu.productCode);
        auto* itName = new QTableWidgetItem(pu.productName);

        auto* itOrig = new QTableWidgetItem(pu.addedTime.isEmpty() ? "Mới quét" : pu.addedTime);
        itOrig->setTextAlignment(Qt::AlignCenter);
        itOrig->setForeground(QColor(100, 116, 139));

        batchUnitsTable->setItem(rowIdx, 0, itStt);
        batchUnitsTable->setItem(rowIdx, 1, itSn);
        batchUnitsTable->setItem(rowIdx, 2, itCode);
        batchUnitsTable->setItem(rowIdx, 3, itName);
        batchUnitsTable->setItem(rowIdx, 4, itOrig);

        QString curStatusStr = QString::fromStdString(pu.status);
        QString dispCurStatus = translateUnitStatus(curStatusStr);
        auto* itSt = new QTableWidgetItem(isLogisticsCompleted ? dispCurStatus : dispCurStatus + " ▾");
        itSt->setTextAlignment(Qt::AlignCenter);
        itSt->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        itSt->setForeground(QColor("#1e40af"));
        if (!isLogisticsCompleted) {
            itSt->setToolTip("Nhấn để thay đổi trạng thái");
        }
        batchUnitsTable->setItem(rowIdx, 5, itSt);

        auto* itStatus = new QTableWidgetItem("Chưa lưu");
        itStatus->setToolTip("Chờ lưu mới");
        itStatus->setTextAlignment(Qt::AlignCenter);
        itStatus->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        itStatus->setForeground(QColor("#2563eb"));
        batchUnitsTable->setItem(rowIdx, 6, itStatus);

        auto* itAct = new QTableWidgetItem(isLogisticsCompleted ? "-" : "🗑️ Xóa");
        itAct->setTextAlignment(Qt::AlignCenter);
        itAct->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        if (!isLogisticsCompleted) {
            itAct->setForeground(QColor("#dc2626"));
            itAct->setToolTip("Nhấn để xóa khỏi danh sách chờ lưu");
        } else {
            itAct->setForeground(QColor("#94a3b8"));
        }
        batchUnitsTable->setItem(rowIdx, 7, itAct);

        rowIdx++;
    }

    // 3. Render Pending Outbound units
    for (const auto& pu : pendingOutboundUnits) {
        auto* itStt = new QTableWidgetItem(QString::number(rowIdx + 1));
        itStt->setTextAlignment(Qt::AlignCenter);

        auto* itSn = new QTableWidgetItem(QString::fromStdString(pu.serial));
        itSn->setFont(QFont("Consolas", font().pointSize(), QFont::Bold));
        itSn->setForeground(QColor("#ea580c"));

        auto* itCode = new QTableWidgetItem(pu.productCode);
        auto* itName = new QTableWidgetItem(pu.productName);

        auto* itOrigStatus = new QTableWidgetItem(translateUnitStatus(QString::fromStdString(pu.currentStatus)));
        itOrigStatus->setTextAlignment(Qt::AlignCenter);
        itOrigStatus->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        if (pu.currentStatus == "AVAILABLE") itOrigStatus->setForeground(QColor("#16a34a"));
        else if (pu.currentStatus == "WARRANTY") itOrigStatus->setForeground(QColor("#d97706"));
        else if (pu.currentStatus == "SCRAPPED") itOrigStatus->setForeground(QColor("#dc2626"));

        auto* itTargetStatus = new QTableWidgetItem("Đã xuất kho");
        itTargetStatus->setTextAlignment(Qt::AlignCenter);
        itTargetStatus->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        itTargetStatus->setForeground(QColor("#ea580c"));

        auto* itStatus = new QTableWidgetItem("Chưa lưu");
        itStatus->setToolTip("Chờ xuất kho");
        itStatus->setTextAlignment(Qt::AlignCenter);
        itStatus->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        itStatus->setForeground(QColor("#ea580c"));

        batchUnitsTable->setItem(rowIdx, 0, itStt);
        batchUnitsTable->setItem(rowIdx, 1, itSn);
        batchUnitsTable->setItem(rowIdx, 2, itCode);
        batchUnitsTable->setItem(rowIdx, 3, itName);
        batchUnitsTable->setItem(rowIdx, 4, itOrigStatus);
        batchUnitsTable->setItem(rowIdx, 5, itTargetStatus);
        batchUnitsTable->setItem(rowIdx, 6, itStatus);

        auto* itAct = new QTableWidgetItem(isLogisticsCompleted ? "-" : "🗑️ Bỏ chọn");
        itAct->setTextAlignment(Qt::AlignCenter);
        itAct->setFont(QFont(font().family(), font().pointSize(), QFont::Bold));
        if (!isLogisticsCompleted) {
            itAct->setForeground(QColor("#dc2626"));
            itAct->setToolTip("Nhấn để bỏ chọn linh kiện này khỏi danh sách chờ xuất");
        } else {
            itAct->setForeground(QColor("#94a3b8"));
        }
        batchUnitsTable->setItem(rowIdx, 7, itAct);

        rowIdx++;
    }

    batchUnitsTable->blockSignals(false);
    batchUnitsTable->viewport()->update();
    batchUnitsTable->setUpdatesEnabled(true);

    if (scrollToBottom) {
        batchUnitsTable->scrollToBottom();
    } else if (batchUnitsTable->verticalScrollBar()) {
        batchUnitsTable->verticalScrollBar()->setValue(prevScroll);
    }
}

void UnitEntryDialog::onUnitStatusChanged(int unitId, const QString& newStatus)
{
    std::string newStStd = newStatus.toStdString();
    bool changed = false;

    for (auto& u : stagedUnits) {
        if (u.unitId == unitId) {
            if (u.currentStatus == newStStd) return;
            u.currentStatus = newStStd;
            u.isModified = (u.currentStatus != u.savedStatus);
            changed = true;
            break;
        }
    }

    if (!changed) return;

    auto itRec = std::find(recentUnitIds.begin(), recentUnitIds.end(), unitId);
    if (itRec != recentUnitIds.end()) {
        recentUnitIds.erase(itRec);
    }
    recentUnitIds.insert(recentUnitIds.begin(), unitId);
    if (recentUnitIds.size() > 3) recentUnitIds.resize(3);

    refreshAllViews(false);
}

void UnitEntryDialog::refreshAllViews(bool scrollToBottom)
{
    refreshBatchOverviewTable();
    refreshBatchUnitsTable(scrollToBottom);
    if (hubType == HubType::INBOUND) {
        refreshProductEntryTab(scrollToBottom);
    }
    updateSaveButtonState();
}

void UnitEntryDialog::onSaveChanges()
{
    if (isLogisticsCompleted) {
        QMessageBox::warning(this, "Đợt đã hoàn thành",
            hubType == HubType::INBOUND
                ? "Đợt nhận hàng này đã hoàn thành, không thể lưu thay đổi trạng thái linh kiện nữa."
                : "Đợt xuất hàng này đã hoàn thành, không thể lưu thay đổi trạng thái linh kiện nữa.");
        return;
    }

    int modCount = 0;
    for (const auto& u : stagedUnits) {
        if (u.isModified) modCount++;
    }

    int pendingInCount = static_cast<int>(pendingInboundUnits.size());
    int pendingOutCount = static_cast<int>(pendingOutboundUnits.size());

    if (modCount == 0 && pendingInCount == 0 && pendingOutCount == 0) {
        QMessageBox::information(this, "Thông báo", "Không có linh kiện mới hoặc thay đổi trạng thái nào cần lưu.");
        return;
    }

    // Confirmation popup with clear warning
    QString confirmMsg = QString(
        "<div style='font-size: 13px; line-height: 1.5;'>"
        "<p>Bạn có chắc chắn muốn xác nhận lưu dữ liệu vào hệ thống không?</p>"
        "<ul style='margin-left: -15px; margin-top: 4px; margin-bottom: 8px;'>"
    );
    if (pendingInCount > 0) {
        confirmMsg += QString("<li>Ghi nhận chính thức <b>%1</b> linh kiện mới vào kho hàng.</li>").arg(pendingInCount);
    }
    if (pendingOutCount > 0) {
        confirmMsg += QString("<li>Xuất chính thức <b>%1</b> linh kiện đã chọn ra khỏi kho cho đợt xuất này.</li>").arg(pendingOutCount);
    }
    if (modCount > 0) {
        confirmMsg += QString("<li>Cập nhật trạng thái cho <b>%1</b> linh kiện hiện có trong đợt.</li>").arg(modCount);
    }
    confirmMsg += QString(
        "</ul>"
        "<div style='background-color: #fffbeb; border: 1px solid #fde68a; border-left: 4px solid #f59e0b; padding: 8px 12px; margin-top: 8px; border-radius: 4px; color: #92400e;'>"
        "⚠️ <b>CẢNH BÁO QUAN TRỌNG:</b><br>"
        "Sau khi xác nhận, toàn bộ linh kiện sẽ được ghi nhận vào hệ thống, cập nhật số lượng tồn kho và ghi nhận lịch sử đợt. "
        "Bạn sẽ <b>không thể xóa nhanh</b> các linh kiện này trên giao diện nữa."
        "</div>"
        "</div>"
    );

    QMessageBox confirmBox(QMessageBox::Question, "Xác nhận lưu kết quả", confirmMsg, QMessageBox::Yes | QMessageBox::No, this);
    confirmBox.setDefaultButton(QMessageBox::No);
    auto* yesBtn = confirmBox.button(QMessageBox::Yes);
    if (yesBtn) {
        yesBtn->setText(hubType == HubType::INBOUND ? "Xác nhận lưu" : "Xác nhận xuất kho");
        yesBtn->setStyleSheet("background-color: #2563eb; color: #ffffff; font-weight: bold; padding: 6px 14px; border-radius: 4px;");
    }
    auto* noBtn = confirmBox.button(QMessageBox::No);
    if (noBtn) {
        noBtn->setText("Kiểm tra lại");
    }

    if (confirmBox.exec() != QMessageBox::Yes) {
        return;
    }

    int savedPendingInCount = 0;
    if (pendingInCount > 0) {
        Vector<user_create::BatchReceiveUnitEntry> entries;
        entries.reserve(pendingInboundUnits.size());
        for (const auto& u : pendingInboundUnits) {
            entries.push_back({u.productId, u.status, u.serial});
        }

        OperationResult res = user_create::receiveUnitsForDeliveryBatch(db, logId, entries);
        if (!res.success) {
            QMessageBox::critical(
                this, "Lỗi lưu linh kiện mới",
                QString("Không thể lưu danh sách linh kiện mới:<br><b>%1</b><br><br>"
                        "Toàn bộ thao tác nhập trong lần lưu này đã được hoàn tác tự động. Vui lòng kiểm tra lại danh sách chờ lưu.")
                    .arg(QString::fromStdString(res.message))
            );
            loadBatchData();
            loadAllUnitsData();
            refreshProductEntryTab();
            return;
        }

        savedPendingInCount = static_cast<int>(entries.size());
        pendingInboundUnits.clear();
    }

    int savedPendingOutCount = 0;
    if (pendingOutCount > 0) {
        Vector<Record> entries;
        entries.reserve(pendingOutboundUnits.size());
        for (const auto& u : pendingOutboundUnits) {
            Record e;
            e.set("product_id", u.productId);
            e.set("serial", u.serial);
            entries.push_back(std::move(e));
        }

        OperationResult res = user_update::dispatchUnitsForShipmentBatch(db, logId, entries);
        if (!res.success) {
            QMessageBox::critical(
                this, "Lỗi xuất linh kiện",
                QString("Không thể xuất danh sách linh kiện:<br><b>%1</b><br><br>"
                        "Toàn bộ thao tác xuất trong lần lưu này đã được hoàn tác tự động. Vui lòng kiểm tra lại danh sách chờ xuất.")
                    .arg(QString::fromStdString(res.message))
            );
            loadBatchData();
            loadAllUnitsData();
            refreshBatchOverviewTable();
            return;
        }

        savedPendingOutCount = static_cast<int>(entries.size());
        pendingOutboundUnits.clear();
    }

    for (auto& u : stagedUnits) {
        if (u.isModified) {
            OperationResult res = user_update::changeUnitStatusInLogistics(
                db, batchCodeStr.toStdString(), hubType == HubType::INBOUND, u.serial, u.currentStatus
            );
            if (!res.success) {
                QMessageBox::critical(
                    this, "Lỗi lưu trạng thái",
                    QString("Lỗi khi cập nhật linh kiện [%1]: %2")
                        .arg(QString::fromStdString(u.serial), QString::fromStdString(res.message))
                );
                return;
            }
            u.savedStatus = u.currentStatus;
            u.isModified = false;
        }
    }

    hasModifiedUnits = true;
    loadBatchData();
    loadAllUnitsData();
    refreshAllViews(false);

    updateSaveButtonState();

    QString successMsg = "✅ Đã lưu thành công ";
    if (savedPendingInCount > 0 && modCount > 0) {
        successMsg += QString("<b>%1</b> linh kiện mới và <b>%2</b> cập nhật trạng thái vào hệ thống!").arg(savedPendingInCount).arg(modCount);
    } else if (savedPendingInCount > 0) {
        successMsg += QString("<b>%1</b> linh kiện mới vào hệ thống!").arg(savedPendingInCount);
    } else if (savedPendingOutCount > 0) {
        successMsg += QString("xuất <b>%1</b> linh kiện!").arg(savedPendingOutCount);
    } else {
        successMsg += QString("trạng thái của <b>%1</b> linh kiện vào hệ thống!").arg(modCount);
    }

    QMessageBox::information(this, "Lưu thành công", successMsg);

    statusSummaryLabel->setText(
        QString("Tổng cộng: %1 linh kiện đã ghi nhận trong đợt này.").arg(stagedUnits.size())
    );
    statusSummaryLabel->setStyleSheet("color: #15803d; font-weight: 600; font-size: 13px;");
}

void UnitEntryDialog::onDirectSerialEntered()
{
    if (!db) return;
    if (isLogisticsCompleted) {
        showToast(hubType == HubType::INBOUND
            ? "⚠️ Đợt nhận hàng này đã hoàn thành. Thao tác đã bị khóa."
            : "⚠️ Đợt xuất hàng này đã hoàn thành. Thao tác đã bị khóa.", false);
        return;
    }

    QString inputSn = unifiedSerialInput ? unifiedSerialInput->text().trimmed().toUpper() : "";
    if (inputSn.isEmpty()) {
        showToast("⚠️ Vui lòng nhập hoặc quét mã Serial.", false);
        return;
    }

    if (!user_create::isValidSerialFormat(inputSn.toStdString())) {
        showToast(QString("⚠️ Mã '%1' sai định dạng chuẩn SN-XXXXXXX").arg(inputSn), false);
        return;
    }

    std::string serialStd = inputSn.toStdString();

    // Check if unit is already recorded in this delivery/shipment
    for (const auto& u : stagedUnits) {
        if (u.serial == serialStd) {
            auto itRec = std::find(recentUnitIds.begin(), recentUnitIds.end(), u.unitId);
            if (itRec != recentUnitIds.end()) recentUnitIds.erase(itRec);
            recentUnitIds.insert(recentUnitIds.begin(), u.unitId);
            if (recentUnitIds.size() > 3) recentUnitIds.resize(3);
            refreshBatchUnitsTable(false);

            showToast(QString("⚠️ [%1] đã có trong đợt này!").arg(inputSn), false);
            if (unifiedSerialInput) {
                unifiedSerialInput->clear();
                unifiedSerialInput->setFocus();
            }
            return;
        }
    }

    int unitId = 0, pid = 0;
    std::string unitSt;
    bool unitSold = false;
    bool existsInWarehouse = user_query::get_unit_details_by_serial(db, serialStd, unitId, pid, unitSt, unitSold);

    if (existsInWarehouse) {

        int itemIdx = -1;
        for (size_t i = 0; i < batchItems.size(); ++i) {
            if (batchItems[i].productId == pid) {
                itemIdx = static_cast<int>(i);
                break;
            }
        }

        if (itemIdx < 0) {
            showToast(QString("❌ [%1] không thuộc bất kỳ sản phẩm nào trong đợt này!").arg(inputSn), false);
            return;
        }

        int curPending = (hubType == HubType::INBOUND) ? getPendingCountForProduct(pid) : getPendingOutboundCountForProduct(pid);
        if (batchItems[itemIdx].actualQty + curPending >= batchItems[itemIdx].batchQty) {
            showToast(QString("⚠️ Sản phẩm '%1' đã đủ số lượng (%2/%3)!").arg(batchItems[itemIdx].productName).arg(batchItems[itemIdx].actualQty + curPending).arg(batchItems[itemIdx].batchQty), false);
            return;
        }

        if (hubType == HubType::OUTBOUND) {
            QString errMsg;
            bool ok = recordPendingOutboundSerial(pid, inputSn, errMsg);
            if (!ok) {
                showToast(QString("❌ %1").arg(errMsg), false);
                return;
            }
            unifiedSerialInput->clear();
            unifiedSerialInput->setFocus();
        
            refreshAllViews(true);
            showToast(QString("✅ Đã chọn mềm [%1] cho '%2' (Chờ xác nhận xuất kho)").arg(inputSn, batchItems[itemIdx].productName), true);
            return;
        }

        QString targetSt = "AVAILABLE";
        if (transactionType == "WARRANTY_CHECKING" || transactionType == "WCK" ||
            transactionType == "WARRANTY_REPLACEMENT" || transactionType == "WRP") {
            targetSt = "WARRANTY";
        }

        QString errMsg;
        if (!recordPendingInboundSerial(pid, inputSn, targetSt, errMsg, false)) {
            showToast(QString("❌ %1").arg(errMsg), false);
            return;
        }

        unifiedSerialInput->clear();
        unifiedSerialInput->setFocus();
    
        refreshAllViews(true);
        showToast(QString("✅ Đã ghi nhận mềm [%1] cho '%2' (Chờ xác nhận lưu)").arg(inputSn, batchItems[itemIdx].productName), true);
    } else {
        if (hubType == HubType::OUTBOUND) {
            showToast(QString("❌ Mã '%1' không tồn tại trong kho để xuất!").arg(inputSn), false);
            return;
        }

        // Inbound: determine product for this new unit
        int itemIdx = -1;
        std::vector<int> candidates;
        for (size_t i = 0; i < batchItems.size(); ++i) {
            int pCount = getPendingCountForProduct(batchItems[i].productId);
            if (batchItems[i].actualQty + pCount < batchItems[i].batchQty) {
                candidates.push_back(static_cast<int>(i));
            }
        }

        if (candidates.empty()) {
            showToast("⚠️ Tất cả các mặt hàng trong đợt này đã được nhận đủ số lượng.", false);
            return;
        }

        if (candidates.size() == 1) {
            itemIdx = candidates[0];
        } else {
            QDialog promptDlg(this);
            promptDlg.setWindowTitle("Chọn sản phẩm cho Serial mới");
            promptDlg.resize(860, 520);
            promptDlg.setMinimumSize(760, 460);
            promptDlg.setStyleSheet(commonDialogStyleSheet());

            auto* pLayout = new QVBoxLayout(&promptDlg);
            pLayout->setContentsMargins(12, 12, 12, 12);
            pLayout->setSpacing(10);

            auto* pLabel = new QLabel(
                QString("Mã Serial mới <b>[%1]</b> chưa tồn tại trong hệ thống kho. "
                        "Vui lòng chọn sản phẩm thuộc đợt nhận hàng này (chỉ hiển thị sản phẩm còn thiếu số lượng):")
                    .arg(inputSn),
                &promptDlg
            );
            pLabel->setWordWrap(true);
            pLabel->setStyleSheet("font-size: 13px; color: #1e293b;");
            pLayout->addWidget(pLabel);

            auto* prodPicker = new ProductPickerWidget(db, false, &promptDlg);
            Vector<int> allowedPids;
            for (int cIdx : candidates) {
                allowedPids.push_back(batchItems[cIdx].productId);
            }
            prodPicker->setAllowedProductIds(allowedPids);
            pLayout->addWidget(prodPicker, 1);

            auto* batchHintLbl = new QLabel(&promptDlg);
            batchHintLbl->setWordWrap(true);
            batchHintLbl->setStyleSheet(
                "background-color: #f8fafc; border: 1px solid #cbd5e1; border-radius: 6px;"
                "padding: 7px 12px; font-size: 12.5px; color: #334155;"
            );
            pLayout->addWidget(batchHintLbl);

            auto updateBatchHint = [this, batchHintLbl, &candidates](const Record& rec) {
                int pid = ProductPickerWidget::recInt(rec, "product_id", 0);
                for (int cIdx : candidates) {
                    if (batchItems[cIdx].productId == pid) {
                        const auto& bi = batchItems[cIdx];
                        int curDone = bi.actualQty + getPendingCountForProduct(bi.productId);
                        int missing = std::max(0, bi.batchQty - curDone);
                        batchHintLbl->setText(
                            QString("📦 <b>[%1] %2</b> &nbsp;|&nbsp; Kế hoạch đợt: <b>%3</b> &nbsp;|&nbsp; "
                                    "Đã nhận & chờ lưu: <b>%4</b> &nbsp;|&nbsp; Còn thiếu: <b style='color:#dc2626;'>%5</b>")
                                .arg(bi.productCode, bi.productName)
                                .arg(bi.batchQty).arg(curDone).arg(missing)
                        );
                        return;
                    }
                }
                batchHintLbl->setText("Chọn một sản phẩm ở danh sách trên để xem tiến độ trong đợt nhận hàng.");
            };
            prodPicker->onSelectionChanged = updateBatchHint;
            prodPicker->onQuickAddRequested = [&promptDlg, prodPicker](const Record&, bool) {
                if (prodPicker->hasSelection()) promptDlg.accept();
            };
            updateBatchHint(prodPicker->getSelectedProduct());

            auto* btnRow = new QHBoxLayout();
            btnRow->addStretch();
            auto* btnOk = new QPushButton("✅ Chọn sản phẩm này", &promptDlg);
            btnOk->setCursor(Qt::PointingHandCursor);
            btnOk->setStyleSheet("background-color: #2563eb; color: #ffffff; font-weight: 600; padding: 7px 16px; border-radius: 6px; border: none;");
            btnOk->setAutoDefault(false);
            btnOk->setDefault(false);
            auto* btnCancel = new QPushButton("Hủy", &promptDlg);
            btnCancel->setCursor(Qt::PointingHandCursor);
            btnCancel->setStyleSheet("background-color: #f1f5f9; color: #334155; font-weight: 500; padding: 7px 16px; border-radius: 6px; border: 1px solid #cbd5e1;");
            btnCancel->setAutoDefault(false);
            btnCancel->setDefault(false);
            btnRow->addWidget(btnOk);
            btnRow->addWidget(btnCancel);
            pLayout->addLayout(btnRow);

            connect(btnOk, &QPushButton::clicked, &promptDlg, [&promptDlg, prodPicker]() {
                if (prodPicker->hasSelection()) promptDlg.accept();
            });
            connect(btnCancel, &QPushButton::clicked, &promptDlg, &QDialog::reject);

            if (promptDlg.exec() != QDialog::Accepted || !prodPicker->hasSelection()) return;

            int chosenPid = ProductPickerWidget::recInt(prodPicker->getSelectedProduct(), "product_id", 0);
            for (int cIdx : candidates) {
                if (batchItems[cIdx].productId == chosenPid) {
                    itemIdx = cIdx;
                    break;
                }
            }
        }

        if (itemIdx < 0 || itemIdx >= static_cast<int>(batchItems.size())) return;

        int pid = batchItems[itemIdx].productId;
        QString targetSt = "AVAILABLE";
        if (transactionType == "WARRANTY_REPLACEMENT" || transactionType == "WRP") {
            targetSt = "WARRANTY";
        }

        QString errMsg;
        if (!recordPendingInboundSerial(pid, inputSn, targetSt, errMsg, false)) {
            showToast(QString("❌ %1").arg(errMsg), false);
            return;
        }

        unifiedSerialInput->clear();
        unifiedSerialInput->setFocus();
        refreshAllViews(true);
        showToast(QString("✅ Đã ghi nhận mềm [%1] cho '%2' (Chờ xác nhận lưu)").arg(inputSn, batchItems[itemIdx].productName), true);
    }
}

void UnitEntryDialog::onOpenSimulationToolsDialog()
{
    if (!simulationDialog) {
        simulationDialog = new SimulationToolDialog(
            hubType, db, logId, batchCodeStr, transactionType,
            getOrderProductsList(), this, this
        );
        simulationDialog->setWindowModality(Qt::NonModal);
    }

    simulationDialog->show();
    simulationDialog->raise();
    simulationDialog->activateWindow();
    simulationDialog->refreshCandidateList();
    simulationDialog->updateMissingSummary();
}

void UnitEntryDialog::fillSerialInput(const QString& serial)
{
    if (hubType == HubType::INBOUND && inboundSerialInput) {
        inboundSerialInput->setText(serial);
        inboundSerialInput->setFocus();
        inboundSerialInput->selectAll();
    } else if (unifiedSerialInput) {
        unifiedSerialInput->setText(serial);
        unifiedSerialInput->setFocus();
        unifiedSerialInput->selectAll();
    }
}

bool UnitEntryDialog::recordCustomSerial(const QString& serial, QString& outErrMsg)
{
    if (!db) {
        outErrMsg = "Hệ thống dữ liệu chưa sẵn sàng.";
        return false;
    }
    if (isLogisticsCompleted) {
        outErrMsg = hubType == HubType::INBOUND
            ? "Đợt nhận hàng này đã hoàn thành. Thao tác đã bị khóa."
            : "Đợt xuất hàng này đã hoàn thành. Thao tác đã bị khóa.";
        return false;
    }

    if (hubType == HubType::INBOUND) {
        int curIdx = findBatchItemIndexByProductId(selectedInboundProductId);
        if (curIdx < 0 && !batchItems.empty()) curIdx = 0;
        if (curIdx < 0 || curIdx >= static_cast<int>(batchItems.size())) {
            outErrMsg = "Chưa chọn sản phẩm để nhập.";
            return false;
        }
        int pid = batchItems[curIdx].productId;
        QString targetSt = inboundTargetStatusCombo ? inboundTargetStatusCombo->currentData().toString() : "AVAILABLE";
        return recordPendingInboundSerial(pid, serial, targetSt, outErrMsg);
    }

    QString inputSn = serial.trimmed().toUpper();
    if (inputSn.isEmpty()) {
        outErrMsg = "Mã Serial rỗng.";
        return false;
    }

    if (!user_create::isValidSerialFormat(inputSn.toStdString())) {
        outErrMsg = QString("Mã Serial '%1' không đúng định dạng chuẩn SN-XXXXXXX.").arg(inputSn);
        return false;
    }

    std::string serialStd = inputSn.toStdString();

    for (const auto& u : stagedUnits) {
        if (u.serial == serialStd) {
            outErrMsg = QString("Linh kiện [%1] đã có trong đợt này rồi!").arg(inputSn);
            return false;
        }
    }

    int unitId = 0, pid = 0;
    std::string unitSt;
    bool unitSold = false;
    bool existsInWarehouse = user_query::get_unit_details_by_serial(db, serialStd, unitId, pid, unitSt, unitSold);

    if (existsInWarehouse) {

        int itemIdx = -1;
        for (size_t i = 0; i < batchItems.size(); ++i) {
            if (batchItems[i].productId == pid) {
                itemIdx = static_cast<int>(i);
                break;
            }
        }

        if (itemIdx < 0) {
            outErrMsg = QString("Linh kiện [%1] không thuộc các sản phẩm trong đợt!").arg(inputSn);
            return false;
        }

        if (batchItems[itemIdx].actualQty >= batchItems[itemIdx].batchQty) {
            outErrMsg = QString("Sản phẩm '%1' đã đủ số lượng (%2/%3)!").arg(batchItems[itemIdx].productName).arg(batchItems[itemIdx].actualQty).arg(batchItems[itemIdx].batchQty);
            return false;
        }

        if (hubType == HubType::OUTBOUND) {
            QString errMsg;
            bool ok = recordPendingOutboundSerial(pid, inputSn, errMsg);
            if (!ok) {
                outErrMsg = errMsg;
                return false;
            }
            if (unifiedSerialInput) {
                unifiedSerialInput->clear();
                unifiedSerialInput->setFocus();
            }
        
            showToast(QString("✅ Đã chọn mềm [%1] cho '%2' (Chờ xác nhận xuất kho)").arg(inputSn, batchItems[itemIdx].productName), true);
            return true;
        }

        QString targetSt = "AVAILABLE";
        if (transactionType == "WARRANTY_CHECKING" || transactionType == "WCK" ||
            transactionType == "WARRANTY_REPLACEMENT" || transactionType == "WRP") {
            targetSt = "WARRANTY";
        }
        OperationResult res = user_create::receiveUnitsForDelivery(db, logId, pid, targetSt.toStdString(), 1, {serialStd});

        if (!res.success) {
            outErrMsg = QString::fromStdString(res.message);
            return false;
        }

        hasModifiedUnits = true;
        loadBatchData();
        loadAllUnitsData();

        for (const auto& u : stagedUnits) {
            if (u.serial == serialStd) {
                auto itRec = std::find(recentUnitIds.begin(), recentUnitIds.end(), u.unitId);
                if (itRec != recentUnitIds.end()) recentUnitIds.erase(itRec);
                recentUnitIds.insert(recentUnitIds.begin(), u.unitId);
                if (recentUnitIds.size() > 3) recentUnitIds.resize(3);
                break;
            }
        }

    

        refreshAllViews(true);
        showToast(QString("✅ Đã ghi nhận [%1] cho '%2'").arg(inputSn, batchItems[itemIdx].productName), true);
        return true;
    } else {
        if (hubType == HubType::OUTBOUND) {
            outErrMsg = QString("Linh kiện '%1' không tồn tại trong kho để xuất!").arg(inputSn);
            return false;
        }

        int itemIdx = -1;
        for (size_t i = 0; i < batchItems.size(); ++i) {
            if (batchItems[i].actualQty < batchItems[i].batchQty) {
                itemIdx = static_cast<int>(i);
                break;
            }
        }

        if (itemIdx < 0) {
            outErrMsg = "Tất cả sản phẩm trong đợt đã được nhận đủ số lượng.";
            return false;
        }

        int pid = batchItems[itemIdx].productId;
        QString targetSt = "AVAILABLE";
        if (transactionType == "WARRANTY_REPLACEMENT" || transactionType == "WRP") {
            targetSt = "WARRANTY";
        }

        OperationResult res = user_create::receiveUnitsForDelivery(
            db, logId, pid, targetSt.toStdString(), 1, {serialStd}
        );
        if (!res.success) {
            outErrMsg = QString::fromStdString(res.message);
            return false;
        }

        hasModifiedUnits = true;
        loadBatchData();
        loadAllUnitsData();

        for (const auto& u : stagedUnits) {
            if (u.serial == serialStd) {
                auto itRec = std::find(recentUnitIds.begin(), recentUnitIds.end(), u.unitId);
                if (itRec != recentUnitIds.end()) recentUnitIds.erase(itRec);
                recentUnitIds.insert(recentUnitIds.begin(), u.unitId);
                if (recentUnitIds.size() > 3) recentUnitIds.resize(3);
                break;
            }
        }

    

        refreshAllViews(true);
        showToast(QString("✅ Đã tạo mới và nhận [%1] cho '%2'").arg(inputSn, batchItems[itemIdx].productName), true);
        return true;
    }
}

void UnitEntryDialog::onCandidateSerialsSelected(const Vector<std::string>& serials)
{
    if (!db || serials.empty()) return;
    if (isLogisticsCompleted) {
        showToast(hubType == HubType::INBOUND
            ? "⚠️ Đợt nhận hàng này đã hoàn thành. Thao tác đã bị khóa."
            : "⚠️ Đợt xuất hàng này đã hoàn thành. Thao tác đã bị khóa.", false);
        return;
    }

    if (hubType == HubType::OUTBOUND) {
        int added = 0;
        QString lastErr;
        for (size_t s = 0; s < serials.size(); ++s) {
            QString err;
            if (recordPendingOutboundSerial(-1, QString::fromStdString(serials[s]), err)) {
                added++;
            } else {
                lastErr = err;
            }
        }
        if (added > 0) {
            hasModifiedUnits = true;
        
            refreshAllViews(true);
            showToast(QString("✅ Đã chọn mềm %1 linh kiện chờ xuất kho!").arg(added), true);
        } else if (!lastErr.isEmpty()) {
            showToast(QString("❌ %1").arg(lastErr), false);
        }
        return;
    }

    int successCount = 0;
    std::string errMsg;

    for (size_t s = 0; s < serials.size(); ++s) {
        const std::string& sn = serials[s];
        if (stagedSerialSet.count(sn) > 0) continue;

        int unitId = 0, pid = 0;
        std::string unitSt;
        bool unitSold = false;
        if (!user_query::get_unit_details_by_serial(db, sn, unitId, pid, unitSt, unitSold) || pid <= 0) continue;

        if (hubType == HubType::OUTBOUND) {
            QString recErr;
            if (recordPendingOutboundSerial(pid, QString::fromStdString(sn), recErr)) {
                successCount++;
            } else {
                errMsg = recErr.toStdString();
            }
        } else {
            QString targetSt = "AVAILABLE";
            if (transactionType == "WARRANTY_CHECKING" || transactionType == "WCK" ||
                transactionType == "WARRANTY_REPLACEMENT" || transactionType == "WRP") {
                targetSt = "WARRANTY";
            }
            QString recErr;
            if (recordPendingInboundSerial(pid, QString::fromStdString(sn), targetSt, recErr, false)) {
                successCount++;
            } else {
                errMsg = recErr.toStdString();
            }
        }
    }

    if (successCount > 0) {
        hasModifiedUnits = true;
    
        refreshAllViews(true);
        showToast(QString("✅ Đã chọn mềm thành công %1 linh kiện! (Nhớ bấm 'Xác nhận lưu kết quả')").arg(successCount), true);
    } else if (!errMsg.empty()) {
        showToast(QString("❌ Lỗi: %1").arg(QString::fromStdString(errMsg)), false);
    }
}

void UnitEntryDialog::onBatchAutoGenerateUnits()
{
    if (!db) return;
    if (isLogisticsCompleted) {
        showToast(hubType == HubType::INBOUND
            ? "⚠️ Đợt nhận hàng này đã hoàn thành. Thao tác đã bị khóa."
            : "⚠️ Đợt xuất hàng này đã hoàn thành. Thao tác đã bị khóa.", false);
        return;
    }

    int totalNeeded = 0;
    QStringList breakdown;
    for (const auto& item : batchItems) {
        int effActual = item.actualQty + (hubType == HubType::INBOUND ? getPendingCountForProduct(item.productId) : getPendingOutboundCountForProduct(item.productId));
        int needed = item.batchQty - effActual;
        if (needed > 0) {
            totalNeeded += needed;
            breakdown << QString(" • [%1] %2: cần thêm <b>%3</b> cái").arg(item.productCode, item.productName).arg(needed);
        }
    }

    if (totalNeeded <= 0) {
        showToast("ℹ️ Tất cả các sản phẩm trong đợt này đã đủ số lượng!", true);
        return;
    }

    QString msg = QString("Bạn có chắc chắn muốn giả lập tạo hàng loạt <b>%1</b> linh kiện cho đợt này không?<br><br>%2")
        .arg(totalNeeded).arg(breakdown.join("<br>"));
    auto reply = QMessageBox::question(this, "Xác nhận tạo hàng loạt linh kiện", msg, QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (reply != QMessageBox::Yes) return;

    QString targetSt = "AVAILABLE";
    if (transactionType == "WARRANTY_CHECKING" || transactionType == "WCK" ||
        transactionType == "WARRANTY_REPLACEMENT" || transactionType == "WRP") {
        targetSt = "WARRANTY";
    }

    if (hubType == HubType::INBOUND) {
        int totalCreated = 0;
        QString nowTime = QDateTime::currentDateTime().toString("HH:mm:ss");
        for (const auto& item : batchItems) {
            int effActual = item.actualQty + getPendingCountForProduct(item.productId);
            int needed = item.batchQty - effActual;
            if (needed <= 0) continue;

            for (int k = 0; k < needed; ++k) {
                std::string sn = user_create::generateUniqueSerial(db);
                while (isSerialInPending(sn)) {
                    sn = user_create::generateUniqueSerial(db);
                }
                PendingInboundUnit pending;
                pending.productId = item.productId;
                pending.productCode = item.productCode;
                pending.productName = item.productName;
                pending.serial = sn;
                pending.status = targetSt.toStdString();
                pending.addedTime = nowTime;
                pendingInboundUnits.push_back(pending);
                pendingInboundSerialSet.insert(sn);
                pendingInboundCountMap[item.productId]++;
                hasModifiedUnits = true;
                totalCreated++;
            }
        }

        if (totalCreated > 0) {
            syncCache();
            refreshAllViews(true);
            showToast(QString("⚡ Đã giả lập tạo %1 linh kiện mới vào danh sách chờ lưu!").arg(totalCreated), true);
        }
        return;
    }

    if (hubType == HubType::OUTBOUND) {
        int totalPicked = 0;
        if (!db) return;

        Vector<string> exVec;
        exVec.reserve(stagedUnits.size() + pendingOutboundUnits.size());
        for (const auto& u : stagedUnits) exVec.push_back(u.serial);
        for (const auto& p : pendingOutboundUnits) exVec.push_back(p.serial);

        for (const auto& item : batchItems) {
            int effActual = item.actualQty + getPendingOutboundCountForProduct(item.productId);
            int needed = item.batchQty - effActual;
            if (needed <= 0) continue;

            Vector<Record> candRecs;
            user_query::get_candidate_units_for_order_dispatch(db, item.productId, orderSourceCode, exVec, candRecs);

            for (size_t i = 0; i < candRecs.size() && needed > 0; ++i) {
                const auto& r = candRecs[i];
                std::string sn = r.has("serial") && std::holds_alternative<std::string>(r.get("serial")) ? std::get<std::string>(r.get("serial")) : "";
                std::string st = r.has("status") && std::holds_alternative<std::string>(r.get("status")) ? std::get<std::string>(r.get("status")) : "";

                bool eligible = false;
                if (transactionType == "SELLING" || transactionType == "SEL") eligible = (st == "AVAILABLE");
                else if (transactionType == "WARRANTY_RETURN" || transactionType == "WRT") eligible = (st == "WARRANTY" || st == "SCRAPPED");
                else if (transactionType == "WARRANTY_REPLACEMENT_TO_CUSTOMER" || transactionType == "WRC") eligible = (st == "AVAILABLE" || st == "WARRANTY");
                else if (transactionType == "ADJUSTMENT_OUT" || transactionType == "ADJ") eligible = (st != "OUT");
                else eligible = (st != "OUT");

                if (eligible) {
                    QString err;
                    if (recordPendingOutboundSerial(item.productId, QString::fromStdString(sn), err)) {
                        exVec.push_back(sn);
                        totalPicked++;
                        needed--;
                    }
                }
            }
        }

        if (totalPicked > 0) {
            hasModifiedUnits = true;
        
            refreshAllViews(true);
            showToast(QString("⚡ Đã tự động chọn mềm %1 linh kiện từ kho vào danh sách chờ xuất!").arg(totalPicked), true);
        } else {
            showToast("⚠️ Không tìm thấy đủ linh kiện hợp lệ trong kho để tự động chọn.", false);
        }
        return;
    }
}

std::vector<std::pair<int, QString>> UnitEntryDialog::getOrderProductsList() const
{
    std::vector<std::pair<int, QString>> result;
    for (const auto& itm : batchItems) {
        result.push_back({itm.productId, QString("[%1] %2").arg(itm.productCode, itm.productName)});
    }
    return result;
}

#ifndef SEARCHABLE_COMBO_HELPER_H
#define SEARCHABLE_COMBO_HELPER_H

#include <QAbstractItemView>
#include <QAbstractProxyModel>
#include <QComboBox>
#include <QCompleter>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QString>
#include <QStyledItemDelegate>

#include <algorithm>

namespace SearchableCombo {

enum ItemRoles {
    RoleCode = Qt::UserRole + 10,
    RoleName = Qt::UserRole + 11,
    RoleSku = Qt::UserRole + 12,
    RoleAvail = Qt::UserRole + 13,
    RoleWarr = Qt::UserRole + 14,
    RoleScrap = Qt::UserRole + 15,
    RoleHasStock = Qt::UserRole + 16
};

inline QString sharedPopupStyleSheet() {
    return
        "QAbstractItemView {"
        "  background-color: #ffffff;"
        "  color: #0f172a;"
        "  border: 1px solid #cbd5e1;"
        "  outline: 0;"
        "  padding: 2px 0px;"
        "  selection-background-color: #dbeafe;"
        "  selection-color: #0f172a;"
        "}"
        "QAbstractItemView::item {"
        "  padding: 0px;"
        "  border: none;"
        "}"
        "QScrollBar:vertical {"
        "  background: #f8fafc;"
        "  width: 8px;"
        "  margin: 2px 0px 2px 0px;"
        "}"
        "QScrollBar::handle:vertical {"
        "  background: #cbd5e1;"
        "  border-radius: 4px;"
        "  min-height: 24px;"
        "}"
        "QScrollBar::handle:vertical:hover {"
        "  background: #94a3b8;"
        "}"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {"
        "  height: 0px;"
        "}";
}

class ProductComboDelegate : public QStyledItemDelegate {
public:
    explicit ProductComboDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        bool hasStock = index.data(RoleHasStock).toBool();
        int w = std::max(option.rect.width(), 320);
        return QSize(w, hasStock ? 46 : 34);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const QRect r = option.rect;
        const bool isSelected = option.state & QStyle::State_Selected;
        const bool isHovered = option.state & QStyle::State_MouseOver;

        // Background
        if (isSelected) {
            painter->fillRect(r, QColor("#dbeafe"));
            painter->fillRect(QRect(r.left(), r.top(), 3, r.height()), QColor("#2563eb"));
        } else if (isHovered) {
            painter->fillRect(r, QColor("#f1f5f9"));
        } else {
            painter->fillRect(r, (index.row() % 2 == 1) ? QColor("#f8fafc") : QColor("#ffffff"));
        }

        // Subtle row divider
        painter->setPen(QColor("#e2e8f0"));
        painter->drawLine(r.left() + 8, r.bottom(), r.right() - 8, r.bottom());

        const QString code = index.data(RoleCode).toString().trimmed();
        const QString name = index.data(RoleName).toString().trimmed();
        const bool hasStock = index.data(RoleHasStock).toBool();

        const int leftPad = 12;
        const int rightPad = 12;

        if (!code.isEmpty()) {
            const QString badgeText = QString("[%1]").arg(code);

            QFont codeFont = option.font;
            codeFont.setPointSizeF(9.5);
            codeFont.setBold(true);
            QFontMetrics codeFm(codeFont);

            QFont nameFont = option.font;
            nameFont.setPointSizeF(9.5);
            nameFont.setWeight(QFont::DemiBold);
            QFontMetrics nameFm(nameFont);

            if (hasStock) {
                // Row 1: [CODE]  Name
                const int row1Y = r.top() + 5;
                const int row1H = 19;
                const int badgeW = codeFm.horizontalAdvance(badgeText);

                painter->setFont(codeFont);
                painter->setPen(QColor("#1d4ed8"));
                painter->drawText(QRect(r.left() + leftPad, row1Y, badgeW + 2, row1H),
                                  Qt::AlignLeft | Qt::AlignVCenter, badgeText);

                const int nameX = r.left() + leftPad + badgeW + 8;
                const int nameW = std::max(0, r.right() - rightPad - nameX);
                painter->setFont(nameFont);
                painter->setPen(QColor("#0f172a"));
                const QString elidedName = nameFm.elidedText(name, Qt::ElideRight, nameW);
                painter->drawText(QRect(nameX, row1Y, nameW, row1H),
                                  Qt::AlignLeft | Qt::AlignVCenter, elidedName);

                // Row 2: SKU left | colored stock summary right
                const int row2Y = r.top() + 25;
                const int row2H = 16;
                QFont subFont = option.font;
                subFont.setPointSizeF(8.5);
                subFont.setBold(false);
                QFontMetrics subFm(subFont);
                painter->setFont(subFont);

                const int avail = index.data(RoleAvail).toInt();
                const int warr = index.data(RoleWarr).toInt();
                const int scrap = index.data(RoleScrap).toInt();
                const QString sku = index.data(RoleSku).toString().trimmed();

                const QString sAvail = QString("Khả dụng: %1").arg(avail);
                const QString sSep = "  •  ";
                const QString sWarr = QString("BH: %1").arg(warr);
                const QString sScrap = QString("Lỗi: %1").arg(scrap);

                const int wAvail = subFm.horizontalAdvance(sAvail);
                const int wSep = subFm.horizontalAdvance(sSep);
                const int wWarr = subFm.horizontalAdvance(sWarr);
                const int wScrap = subFm.horizontalAdvance(sScrap);
                const int totalStockW = wAvail + wSep + wWarr + wSep + wScrap;

                int stockX = r.right() - rightPad - totalStockW;
                const int minStockX = r.left() + leftPad;
                if (stockX < minStockX) stockX = minStockX;

                // Draw SKU on the left if room allows
                if (!sku.isEmpty() && stockX > r.left() + leftPad + 70) {
                    const QString skuText = QString("SKU: %1").arg(sku);
                    const int skuAvailW = stockX - (r.left() + leftPad) - 12;
                    painter->setPen(QColor("#64748b"));
                    painter->drawText(QRect(r.left() + leftPad, row2Y, skuAvailW, row2H),
                                      Qt::AlignLeft | Qt::AlignVCenter,
                                      subFm.elidedText(skuText, Qt::ElideRight, skuAvailW));
                }

                // Draw colored stock segments
                int x = stockX;
                painter->setPen(avail > 0 ? QColor("#15803d") : QColor("#dc2626"));
                painter->drawText(QRect(x, row2Y, wAvail + 2, row2H), Qt::AlignLeft | Qt::AlignVCenter, sAvail);
                x += wAvail;

                painter->setPen(QColor("#cbd5e1"));
                painter->drawText(QRect(x, row2Y, wSep + 2, row2H), Qt::AlignLeft | Qt::AlignVCenter, sSep);
                x += wSep;

                painter->setPen(warr > 0 ? QColor("#b45309") : QColor("#94a3b8"));
                painter->drawText(QRect(x, row2Y, wWarr + 2, row2H), Qt::AlignLeft | Qt::AlignVCenter, sWarr);
                x += wWarr;

                painter->setPen(QColor("#cbd5e1"));
                painter->drawText(QRect(x, row2Y, wSep + 2, row2H), Qt::AlignLeft | Qt::AlignVCenter, sSep);
                x += wSep;

                painter->setPen(scrap > 0 ? QColor("#dc2626") : QColor("#94a3b8"));
                painter->drawText(QRect(x, row2Y, wScrap + 2, row2H), Qt::AlignLeft | Qt::AlignVCenter, sScrap);
            } else {
                // Single-line: [CODE]  Name
                const int badgeW = codeFm.horizontalAdvance(badgeText);
                painter->setFont(codeFont);
                painter->setPen(QColor("#1d4ed8"));
                painter->drawText(QRect(r.left() + leftPad, r.top(), badgeW + 2, r.height()),
                                  Qt::AlignLeft | Qt::AlignVCenter, badgeText);

                const int nameX = r.left() + leftPad + badgeW + 8;
                const int nameW = std::max(0, r.right() - rightPad - nameX);
                painter->setFont(nameFont);
                painter->setPen(QColor("#0f172a"));
                const QString elidedName = nameFm.elidedText(name, Qt::ElideRight, nameW);
                painter->drawText(QRect(nameX, r.top(), nameW, r.height()),
                                  Qt::AlignLeft | Qt::AlignVCenter, elidedName);
            }
        } else {
            // Fallback single-line display (customers, checks, etc.)
            const QString text = index.data(Qt::DisplayRole).toString();
            QFont f = option.font;
            f.setPointSizeF(9.5);
            QFontMetrics fm(f);
            painter->setFont(f);
            painter->setPen(QColor("#0f172a"));
            const int availW = std::max(0, r.width() - leftPad - rightPad);
            painter->drawText(QRect(r.left() + leftPad, r.top(), availW, r.height()),
                              Qt::AlignLeft | Qt::AlignVCenter,
                              fm.elidedText(text, Qt::ElideRight, availW));
        }

        painter->restore();
    }
};

class PopupWidthSyncFilter : public QObject {
public:
    PopupWidthSyncFilter(QComboBox* comboBox, QAbstractItemView* popupView, int minW, QObject* parent = nullptr)
        : QObject(parent), combo(comboBox), view(popupView), minWidth(minW) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == view && event && event->type() == QEvent::Show && combo && view) {
            const int targetW = std::max(combo->width(), minWidth);
            view->setMinimumWidth(targetW);
            if (QWidget* win = view->window(); win && win != combo->window()) {
                win->setMinimumWidth(targetW);
                if (win->width() < targetW) {
                    win->resize(targetW, win->height());
                }
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QComboBox* combo;
    QAbstractItemView* view;
    int minWidth;
};

inline void applyViewStyling(QComboBox* combo, QAbstractItemView* view, int minPopupWidth) {
    if (!combo || !view) return;
    view->setStyleSheet(sharedPopupStyleSheet());
    view->setMouseTracking(true);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setTextElideMode(Qt::ElideRight);
    if (auto* lv = qobject_cast<QListView*>(view)) {
        lv->setUniformItemSizes(false);
    }
    view->setItemDelegate(new ProductComboDelegate(view));
    view->installEventFilter(new PopupWidthSyncFilter(combo, view, minPopupWidth, view));
}

inline void configureSearchableCombo(QComboBox* combo, int maxVisibleItems = 10, int minPopupWidth = 0) {
    if (!combo) return;

    applyViewStyling(combo, combo->view(), minPopupWidth);
    combo->setMaxVisibleItems(maxVisibleItems);

    auto* completer = new QCompleter(combo->model(), combo);
    completer->setFilterMode(Qt::MatchContains);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    completer->setMaxVisibleItems(maxVisibleItems);

    if (QAbstractItemView* popup = completer->popup()) {
        applyViewStyling(combo, popup, minPopupWidth);
    }

    combo->setCompleter(completer);

    QObject::connect(completer, QOverload<const QModelIndex&>::of(&QCompleter::activated),
                     combo, [combo](const QModelIndex& idx) {
        if (!idx.isValid()) return;
        int sourceRow = -1;
        if (const auto* proxy = qobject_cast<const QAbstractProxyModel*>(idx.model())) {
            const QModelIndex srcIdx = proxy->mapToSource(idx);
            if (srcIdx.isValid()) sourceRow = srcIdx.row();
        }
        if (sourceRow < 0) {
            sourceRow = combo->findText(idx.data(Qt::DisplayRole).toString(), Qt::MatchExactly);
        }
        if (sourceRow >= 0 && sourceRow < combo->count()) {
            combo->setCurrentIndex(sourceRow);
        }
    });
}

} // namespace SearchableCombo

#endif // SEARCHABLE_COMBO_HELPER_H

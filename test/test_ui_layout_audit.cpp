#include <QAbstractItemView>
#include <QAbstractProxyModel>
#include <QAbstractScrollArea>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDir>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QHeaderView>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QObject>
#include <QPalette>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyleFactory>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>

#include <algorithm>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "database/Database.h"
#include "schema/Schema.h"
#include "schema/UserCreate.h"
#include "schema/UserUpdate.h"
#include "ui/AdjustmentMovementDialog.h"
#include "ui/CustomerDialog.h"
#include "ui/InventoryCheckDialog.h"
#include "ui/MainWindow.h"
#include "ui/OrderDialog.h"
#include "ui/ProductDialog.h"

namespace {

struct AuditFinding {
    QString severity; // "ISSUE" or "WARN"
    QString category;
    QString screen;
    QString widgetDesc;
    QString detail;
};

struct AuditContext {
    QString outDir;
    QList<AuditFinding> findings;
    int screenCount = 0;
    int issueCount = 0;
    int warnCount = 0;
    QString reportBuffer;

    void log(const QString& line) {
        reportBuffer += line + "\n";
        std::cout << line.toStdString() << std::endl;
    }

    void addFinding(const QString& severity, const QString& category, const QString& screen,
                    const QString& widgetDesc, const QString& detail) {
        findings.push_back({severity, category, screen, widgetDesc, detail});
        if (severity == "ISSUE") {
            ++issueCount;
        } else {
            ++warnCount;
        }
        log(QString("  [%1][%2] %3 | %4").arg(severity, category, widgetDesc, detail));
    }
};

class AutoModalDismisser : public QObject {
public:
    explicit AutoModalDismisser(QObject* parent = nullptr) : QObject(parent) {}

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override {
        if (ev->type() == QEvent::Show) {
            if (auto* mb = qobject_cast<QMessageBox*>(obj)) {
                QString txt = mb->text();
                QTimer::singleShot(0, mb, [mb, txt]() {
                    std::cout << "    [AUTO-DISMISS QMessageBox] " << txt.left(120).replace('\n', ' ').toStdString() << std::endl;
                    if (auto* noBtn = mb->button(QMessageBox::No)) {
                        noBtn->click();
                    } else if (auto* okBtn = mb->button(QMessageBox::Ok)) {
                        okBtn->click();
                    } else if (auto* cancelBtn = mb->button(QMessageBox::Cancel)) {
                        cancelBtn->click();
                    } else {
                        mb->reject();
                    }
                });
            }
        }
        return QObject::eventFilter(obj, ev);
    }
};

class NoWheelEventFilter : public QObject {
public:
    explicit NoWheelEventFilter(QObject* parent = nullptr) : QObject(parent) {}
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Wheel) {
            if (qobject_cast<QComboBox*>(watched) || qobject_cast<QAbstractSpinBox*>(watched)) {
                return true;
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

QString stripHtml(const QString& text) {
    QString s = text;
    s.remove(QRegularExpression("<[^>]*>"));
    s.replace("&nbsp;", " ");
    s.replace("&amp;", "&");
    s.replace("&lt;", "<");
    s.replace("&gt;", ">");
    return s.simplified();
}

QString stripMnemonic(const QString& text) {
    QString s = text;
    s.replace("&&", "\x01");
    s.remove('&');
    s.replace("\x01", "&");
    return s;
}

bool isInternalCompositeLineEdit(QWidget* w) {
    if (!qobject_cast<QLineEdit*>(w)) return false;
    if (w->objectName() == "qt_spinbox_lineedit") return true;
    if (qobject_cast<QAbstractSpinBox*>(w->parentWidget())) return true;
    if (qobject_cast<QComboBox*>(w->parentWidget())) return true;
    return false;
}

bool isInsideHeaderOrTabBar(QWidget* w) {
    QWidget* p = w->parentWidget();
    while (p) {
        if (qobject_cast<QHeaderView*>(p) || qobject_cast<QTabBar*>(p)) return true;
        p = p->parentWidget();
    }
    return false;
}

bool isInsideTableCellViewport(QWidget* w) {
    QWidget* p = w->parentWidget();
    return p && p->objectName() == "qt_scrollarea_viewport";
}

QString widgetLabelDesc(QWidget* w) {
    QString cls = w->metaObject()->className();
    QString extra;
    if (!w->objectName().isEmpty()) {
        extra = "#" + w->objectName();
    }
    if (auto* le = qobject_cast<QLineEdit*>(w)) {
        QString hint = !le->placeholderText().isEmpty() ? le->placeholderText() : le->text();
        if (!hint.isEmpty()) extra += QString("(\"%1\")").arg(hint.left(32));
    } else if (auto* cb = qobject_cast<QComboBox*>(w)) {
        if (!cb->currentText().isEmpty()) extra += QString("(\"%1\")").arg(cb->currentText().left(32));
    } else if (auto* btn = qobject_cast<QAbstractButton*>(w)) {
        QString t = stripMnemonic(btn->text()).simplified();
        if (!t.isEmpty()) extra += QString("(\"%1\")").arg(t.left(32));
    } else if (auto* lbl = qobject_cast<QLabel*>(w)) {
        QString t = stripHtml(lbl->text());
        if (!t.isEmpty()) extra += QString("(\"%1\")").arg(t.left(32));
    } else if (auto* de = qobject_cast<QDateEdit*>(w)) {
        extra += QString("(\"%1\")").arg(de->text());
    }
    return cls + extra;
}

bool isRichMultiLineHtml(const QString& text) {
    QString lower = text.toLower();
    return lower.contains("<br") || lower.contains("<div") || lower.contains("<p") ||
           lower.contains("<table") || lower.contains("<ul") || lower.contains("<li") ||
           lower.contains("<h1") || lower.contains("<h2") || lower.contains("<h3");
}

bool isNonContentContainer(QWidget* w) {
    QString cls = w->metaObject()->className();
    if (cls == "QWidget" || cls == "QFrame" || cls == "QGroupBox" ||
        cls == "QStackedWidget" || cls == "QScrollArea" || cls == "QSplitter" ||
        cls == "QSplitterHandle" || cls == "QTabWidget" || cls == "QMenuBar" ||
        cls == "QStatusBar") {
        return true;
    }
    return false;
}

bool isIgnoredOverlapWidget(QWidget* w) {
    if (!w) return true;
    if (w->objectName() == "qt_scrollarea_viewport" ||
        w->objectName() == "qt_scrollarea_hcontainer" ||
        w->objectName() == "qt_scrollarea_vcontainer") {
        return true;
    }
    if (qobject_cast<QSplitterHandle*>(w)) return true;
    if (auto* lbl = qobject_cast<QLabel*>(w)) {
        // Ignore toast overlays (hidden usually, or floating overlay with translucent/dark bg)
        if (lbl->styleSheet().contains("rgba(") && lbl->testAttribute(Qt::WA_TransparentForMouseEvents)) {
            return true;
        }
    }
    return false;
}

QString getStrVal(const Record& r, const std::string& col, const QString& fallback = "") {
    if (!r.has(col)) return fallback;
    const Value& v = r.get(col);
    if (std::holds_alternative<std::string>(v)) return QString::fromStdString(std::get<std::string>(v));
    if (std::holds_alternative<int>(v)) return QString::number(std::get<int>(v));
    return fallback;
}

int getIntVal(const Record& r, const std::string& col, int fallback = 0) {
    if (!r.has(col)) return fallback;
    const Value& v = r.get(col);
    if (std::holds_alternative<int>(v)) return std::get<int>(v);
    return fallback;
}

bool getBoolVal(const Record& r, const std::string& col, bool fallback = false) {
    if (!r.has(col)) return fallback;
    const Value& v = r.get(col);
    if (std::holds_alternative<bool>(v)) return std::get<bool>(v);
    return fallback;
}

void auditScreen(QWidget* root, const QString& tag, AuditContext& ctx, const QSize& targetSize = QSize()) {
    if (!root) return;
    ++ctx.screenCount;
    if (targetSize.isValid()) {
        root->resize(targetSize);
    }
    root->show();
    QApplication::processEvents();
    if (root->layout()) {
        root->layout()->activate();
    }
    QApplication::processEvents();

    int beforeIssues = ctx.issueCount;
    int beforeWarns = ctx.warnCount;
    ctx.log(QString("\n=== SCREEN: %1 (%2x%3) ===").arg(tag).arg(root->width()).arg(root->height()));

    if (!ctx.outDir.isEmpty()) {
        QString filePath = ctx.outDir + "/" + tag + ".png";
        bool ok = root->grab().save(filePath, "PNG");
        if (!ok) {
            ctx.log(QString("  [SAVE_FAIL] Could not save %1").arg(filePath));
        }
    }

    auto allWidgets = root->findChildren<QWidget*>();
    std::set<std::pair<QWidget*, QWidget*>> checkedPairs;

    for (QWidget* w : allWidgets) {
        if (!w || !w->isVisibleTo(root)) continue;
        if (w->width() <= 0 || w->height() <= 0) continue;
        if (isInternalCompositeLineEdit(w)) continue;
        if (isInsideHeaderOrTabBar(w)) continue;

        // Avoid auditing widgets inside a scrolled-out viewport only? Still audit them for width/height!
        QFontMetrics fm(w->font());

        // 1. QLineEdit
        if (auto* le = qobject_cast<QLineEdit*>(w)) {
            int pad = 16 + (le->isClearButtonEnabled() ? 22 : 0);
            int availW = le->contentsRect().width();
            QString txt = le->text();
            QString ph = le->placeholderText();
            int textW = fm.horizontalAdvance(txt);
            int phW = fm.horizontalAdvance(ph);
            int reqTextW = std::max(textW, phW);

            if (!le->isReadOnly() && le->width() < 70 && !isInsideTableCellViewport(le)) {
                ctx.addFinding("ISSUE", "LINEEDIT_NARROW", tag, widgetLabelDesc(le),
                               QString("editable QLineEdit too narrow: %1x%2 (min ~70px)").arg(le->width()).arg(le->height()));
            }
            if (reqTextW > 0 && le->width() < reqTextW + pad) {
                QString which = (textW >= phW) ? "text" : "placeholder";
                QString sample = (textW >= phW) ? txt : ph;
                // Only ISSUE if clipped strongly or short/medium text, WARN if very long placeholder
                QString sev = (sample.size() <= 35 || availW < textW) ? "ISSUE" : "WARN";
                ctx.addFinding(sev, "LINEEDIT_CLIP", tag, widgetLabelDesc(le),
                               QString("%1 clipped: actual=%2px (contents=%3px), need~%4px for \"%5\"")
                                   .arg(which).arg(le->width()).arg(availW).arg(reqTextW + pad).arg(sample.left(50)));
            }
            if (le->height() < fm.height() + 8 || le->contentsRect().height() < fm.height()) {
                ctx.addFinding("ISSUE", "LINEEDIT_HEIGHT", tag, widgetLabelDesc(le),
                               QString("height cramped: actual=%1px (contents=%2px), fontH=%3px, need>=%4px")
                                   .arg(le->height()).arg(le->contentsRect().height()).arg(fm.height()).arg(fm.height() + 8));
            }
        }
        // 2. QDateEdit
        else if (auto* de = qobject_cast<QDateEdit*>(w)) {
            int needW = fm.horizontalAdvance(de->text()) + 34;
            int needH = fm.height() + 8;
            if (de->width() < needW) {
                ctx.addFinding("ISSUE", "DATEEDIT_WIDTH", tag, widgetLabelDesc(de),
                               QString("width=%1px < need~%2px for \"%3\"").arg(de->width()).arg(needW).arg(de->text()));
            }
            if (de->height() < needH) {
                ctx.addFinding("ISSUE", "DATEEDIT_HEIGHT", tag, widgetLabelDesc(de),
                               QString("height=%1px < need>=%2px (fontH=%3)").arg(de->height()).arg(needH).arg(fm.height()));
            }
        }
        // 3. QSpinBox / QDoubleSpinBox
        else if (auto* sb = qobject_cast<QSpinBox*>(w)) {
            int digits = std::min(6, std::max(4, static_cast<int>(QString::number(std::max(std::abs(sb->minimum()), std::abs(sb->maximum()))).size())));
            QString sample = sb->prefix() + QString(digits, '9') + sb->suffix();
            int needW = fm.horizontalAdvance(sample) + 28;
            int needH = fm.height() + 8;
            if (sb->width() < needW) {
                ctx.addFinding("ISSUE", "SPINBOX_WIDTH", tag, widgetLabelDesc(sb),
                               QString("width=%1px < need~%2px for \"%3\"").arg(sb->width()).arg(needW).arg(sample));
            }
            if (sb->height() < needH) {
                ctx.addFinding("ISSUE", "SPINBOX_HEIGHT", tag, widgetLabelDesc(sb),
                               QString("height=%1px < need>=%2px (fontH=%3)").arg(sb->height()).arg(needH).arg(fm.height()));
            }
        } else if (auto* dsb = qobject_cast<QDoubleSpinBox*>(w)) {
            QString sample = dsb->prefix() + "99999.99" + dsb->suffix();
            int needW = fm.horizontalAdvance(sample) + 28;
            int needH = fm.height() + 8;
            if (dsb->width() < needW) {
                ctx.addFinding("ISSUE", "DSPINBOX_WIDTH", tag, widgetLabelDesc(dsb),
                               QString("width=%1px < need~%2px for \"%3\"").arg(dsb->width()).arg(needW).arg(sample));
            }
            if (dsb->height() < needH) {
                ctx.addFinding("ISSUE", "DSPINBOX_HEIGHT", tag, widgetLabelDesc(dsb),
                               QString("height=%1px < need>=%2px (fontH=%3)").arg(dsb->height()).arg(needH).arg(fm.height()));
            }
        }
        // 4. QComboBox
        else if (auto* cb = qobject_cast<QComboBox*>(w)) {
            QString txt = cb->currentText();
            int needW = fm.horizontalAdvance(txt) + 30;
            int needH = fm.height() + 8;
            if (cb->height() < needH) {
                ctx.addFinding("ISSUE", "COMBO_HEIGHT", tag, widgetLabelDesc(cb),
                               QString("height=%1px < need>=%2px (fontH=%3)").arg(cb->height()).arg(needH).arg(fm.height()));
            }
            if (!txt.isEmpty() && cb->width() < needW) {
                bool isShort = (txt.size() <= 30) || (cb->width() < 110);
                QString sev = isShort ? "ISSUE" : "WARN";
                ctx.addFinding(sev, "COMBO_WIDTH", tag, widgetLabelDesc(cb),
                               QString("width=%1px < need~%2px for \"%3\" (len=%4)")
                                   .arg(cb->width()).arg(needW).arg(txt.left(50)).arg(txt.size()));
            }
        }
        // 5. QPushButton
        else if (auto* btn = qobject_cast<QPushButton*>(w)) {
            QString clean = stripMnemonic(btn->text());
            if (!clean.isEmpty()) {
                int iconW = btn->icon().isNull() ? 0 : (btn->iconSize().width() + 4);
                int hPad = (clean.size() <= 2) ? 4 : 14;
                int needW = fm.horizontalAdvance(clean) + iconW + hPad;
                int needH = fm.height() + 6;
                if (btn->width() < needW) {
                    ctx.addFinding("ISSUE", "BUTTON_WIDTH", tag, widgetLabelDesc(btn),
                                   QString("width=%1px < need~%2px for \"%3\"").arg(btn->width()).arg(needW).arg(clean));
                }
                if (btn->height() < needH) {
                    ctx.addFinding("ISSUE", "BUTTON_HEIGHT", tag, widgetLabelDesc(btn),
                                   QString("height=%1px < need>=%2px (fontH=%3)").arg(btn->height()).arg(needH).arg(fm.height()));
                }
            }
        }
        // 6. QCheckBox / QRadioButton
        else if (auto* chk = qobject_cast<QCheckBox*>(w)) {
            QString clean = stripMnemonic(chk->text());
            if (!clean.isEmpty()) {
                int needW = fm.horizontalAdvance(clean) + 24;
                if (chk->width() < needW) {
                    ctx.addFinding("ISSUE", "CHECKBOX_WIDTH", tag, widgetLabelDesc(chk),
                                   QString("width=%1px < need~%2px for \"%3\"").arg(chk->width()).arg(needW).arg(clean));
                }
            }
        } else if (auto* rb = qobject_cast<QRadioButton*>(w)) {
            QString clean = stripMnemonic(rb->text());
            if (!clean.isEmpty()) {
                int needW = fm.horizontalAdvance(clean) + 24;
                if (rb->width() < needW) {
                    ctx.addFinding("ISSUE", "RADIO_WIDTH", tag, widgetLabelDesc(rb),
                                   QString("width=%1px < need~%2px for \"%3\"").arg(rb->width()).arg(needW).arg(clean));
                }
            }
        }
        // 7. QLabel
        else if (auto* lbl = qobject_cast<QLabel*>(w)) {
            QString raw = lbl->text();
            if (!raw.isEmpty() && !lbl->styleSheet().contains("rgba(")) {
                if (!lbl->wordWrap() && !isRichMultiLineHtml(raw) && !raw.contains('\n')) {
                    QString plain = stripHtml(raw);
                    if (!plain.isEmpty()) {
                        int availW = lbl->contentsRect().width();
                        int textW = fm.horizontalAdvance(plain);
                        if (availW < textW - 2) {
                            QString sev = (plain.size() <= 45) ? "ISSUE" : "WARN";
                            ctx.addFinding(sev, "LABEL_CLIP", tag, widgetLabelDesc(lbl),
                                           QString("contentsW=%1px (w=%2px) < textW=%3px for \"%4\"")
                                               .arg(availW).arg(lbl->width()).arg(textW).arg(plain.left(50)));
                        }
                    }
                } else if (lbl->wordWrap() && lbl->hasHeightForWidth()) {
                    int reqH = lbl->heightForWidth(lbl->width());
                    if (reqH > 0 && lbl->height() < reqH - 2) {
                        ctx.addFinding("ISSUE", "LABEL_WRAP_HEIGHT", tag, widgetLabelDesc(lbl),
                                       QString("height=%1px < heightForWidth(%2)=%3px for \"%4\"")
                                           .arg(lbl->height()).arg(lbl->width()).arg(reqH).arg(stripHtml(raw).left(50)));
                    }
                }
            }
        }
        // 8. QTableWidget
        else if (auto* tbl = qobject_cast<QTableWidget*>(w)) {
            QHeaderView* hh = tbl->horizontalHeader();
            bool isCustomGroupedHeader = (hh && QString(hh->metaObject()->className()) == "GroupedReconcileHeaderView");
            if (hh && hh->isVisibleTo(tbl) && !isCustomGroupedHeader) {
                QFontMetrics hfm(hh->font());
                for (int c = 0; c < tbl->columnCount(); ++c) {
                    if (tbl->isColumnHidden(c)) continue;
                    QTableWidgetItem* hi = tbl->horizontalHeaderItem(c);
                    if (!hi) continue;
                    QString hText = hi->text();
                    if (hText.isEmpty()) continue;
                    int maxLineW = 0;
                    for (const QString& line : hText.split('\n')) {
                        maxLineW = std::max(maxLineW, hfm.horizontalAdvance(line));
                    }
                    int colW = tbl->columnWidth(c);
                    if (colW < maxLineW + 16) {
                        ctx.addFinding("ISSUE", "TABLE_HEADER_CLIP", tag, widgetLabelDesc(tbl),
                                       QString("col %1 (\"%2\"): colW=%3px < need~%4px")
                                           .arg(c).arg(hText.replace('\n', '/')).arg(colW).arg(maxLineW + 16));
                    }
                }
            }

            int maxRows = std::min(100, tbl->rowCount());
            QFontMetrics ifm(tbl->font());
            std::set<int> reportedCols;
            std::set<int> reportedRowH;
            for (int r = 0; r < maxRows; ++r) {
                if (tbl->isRowHidden(r)) continue;
                int rowH = tbl->rowHeight(r);
                for (int c = 0; c < tbl->columnCount(); ++c) {
                    if (tbl->isColumnHidden(c)) continue;
                    int colW = tbl->columnWidth(c);
                    if (QWidget* cw = tbl->cellWidget(r, c)) {
                        QSize sh = cw->sizeHint();
                        QSize msh = cw->minimumSizeHint();
                        if (rowH < sh.height() - 1 && reportedRowH.insert(r).second) {
                            ctx.addFinding("ISSUE", "CELL_WIDGET_CRAMPED", tag, widgetLabelDesc(tbl),
                                           QString("row %1 col %2 (%3): rowH=%4px < cellWidget sizeHint.h=%5px")
                                               .arg(r).arg(c).arg(widgetLabelDesc(cw)).arg(rowH).arg(sh.height()));
                        }
                        if (colW < msh.width() - 1 && reportedCols.insert(c).second) {
                            ctx.addFinding("ISSUE", "CELL_WIDGET_CRAMPED", tag, widgetLabelDesc(tbl),
                                           QString("row %1 col %2 (%3): colW=%4px < cellWidget minSizeHint.w=%5px")
                                               .arg(r).arg(c).arg(widgetLabelDesc(cw)).arg(colW).arg(msh.width()));
                        }
                    } else if (QTableWidgetItem* it = tbl->item(r, c)) {
                        QString txt = it->text();
                        if (!txt.isEmpty() && txt.size() <= 28 && !txt.contains('\n')) {
                            int needW = ifm.horizontalAdvance(txt) + 12;
                            if (colW < needW && reportedCols.insert(c).second) {
                                QString hName = tbl->horizontalHeaderItem(c) ? tbl->horizontalHeaderItem(c)->text().replace('\n', '/') : QString::number(c);
                                ctx.addFinding("WARN", "TABLE_CELL_CLIP", tag, widgetLabelDesc(tbl),
                                               QString("col %1 (\"%2\"): colW=%3px < need~%4px for \"%5\"")
                                                   .arg(c).arg(hName).arg(colW).arg(needW).arg(txt));
                            }
                        }
                    }
                }
            }
        }

        // 9. Parent clipping check
        QWidget* parent = w->parentWidget();
        if (parent && parent != nullptr && !isIgnoredOverlapWidget(w)) {
            bool skipParentClip =
                w->isWindow() ||
                (QString(w->metaObject()->className()) == "QComboBoxPrivateContainer") ||
                (parent->objectName() == "qt_scrollarea_viewport") ||
                qobject_cast<QAbstractScrollArea*>(parent) ||
                qobject_cast<QTabBar*>(parent) ||
                qobject_cast<QHeaderView*>(parent) ||
                qobject_cast<QSplitter*>(parent) ||
                qobject_cast<QStackedWidget*>(parent) ||
                qobject_cast<QMenu*>(parent) ||
                qobject_cast<QToolButton*>(w);
            if (!skipParentClip && !isNonContentContainer(w)) {
                QRect pr = parent->rect();
                QRect gr = w->geometry();
                if (gr.right() > pr.right() + 3 || gr.bottom() > pr.bottom() + 3 ||
                    gr.left() < pr.left() - 3 || gr.top() < pr.top() - 3) {
                    ctx.addFinding("ISSUE", "PARENT_CLIP", tag, widgetLabelDesc(w),
                                   QString("geom=(%1,%2 %3x%4) exceeds parent %5 rect=(%6x%7)")
                                       .arg(gr.x()).arg(gr.y()).arg(gr.width()).arg(gr.height())
                                       .arg(parent->metaObject()->className()).arg(pr.width()).arg(pr.height()));
                }
            }
        }

        // 10. Sibling overlap check (only for leaf/content widgets sharing same parent)
        if (parent && !isNonContentContainer(w) && !isIgnoredOverlapWidget(w)) {
            bool skipSiblingParent =
                qobject_cast<QStackedWidget*>(parent) ||
                qobject_cast<QAbstractScrollArea*>(parent) ||
                (parent->objectName() == "qt_scrollarea_viewport") ||
                qobject_cast<QSplitter*>(parent) ||
                qobject_cast<QTabBar*>(parent) ||
                qobject_cast<QHeaderView*>(parent);
            if (!skipSiblingParent) {
                for (QObject* sibObj : parent->children()) {
                    auto* sib = qobject_cast<QWidget*>(sibObj);
                    if (!sib || sib == w || !sib->isVisibleTo(root)) continue;
                    if (isNonContentContainer(sib) || isIgnoredOverlapWidget(sib)) continue;
                    if (isInternalCompositeLineEdit(sib)) continue;
                    auto key = std::minmax(w, sib);
                    if (!checkedPairs.insert(key).second) continue;
                    QRect inter = w->geometry().intersected(sib->geometry());
                    if (inter.width() > 4 && inter.height() > 4) {
                        ctx.addFinding("ISSUE", "SIBLING_OVERLAP", tag, widgetLabelDesc(w),
                                       QString("overlaps %1 by %2x%3px")
                                           .arg(widgetLabelDesc(sib)).arg(inter.width()).arg(inter.height()));
                    }
                }
            }
        }
    }

    int dIssues = ctx.issueCount - beforeIssues;
    int dWarns = ctx.warnCount - beforeWarns;
    ctx.log(QString("  --> %1 summary: %2 ISSUE, %3 WARN").arg(tag).arg(dIssues).arg(dWarns));
}

QPushButton* findBtnByTextContains(QWidget* root, const QString& sub) {
    for (QPushButton* b : root->findChildren<QPushButton*>()) {
        if (b->text().contains(sub, Qt::CaseInsensitive)) return b;
    }
    return nullptr;
}

void triggerMenuActionContaining(QPushButton* btn, const QString& sub) {
    if (!btn || !btn->menu()) return;
    for (QAction* a : btn->menu()->actions()) {
        if (a->text().contains(sub, Qt::CaseInsensitive)) {
            a->trigger();
            QApplication::processEvents();
            return;
        }
    }
}

void selectFirstRowIfAny(QWidget* root) {
    for (QTableWidget* tbl : root->findChildren<QTableWidget*>()) {
        if (tbl->isVisibleTo(root) && tbl->rowCount() > 0) {
            tbl->selectRow(0);
            tbl->setCurrentCell(0, 0);
            QApplication::processEvents();
            break;
        }
    }
}

int getFirstActiveProductId(Database& db, QString& outCode, QString& outName) {
    const Table* tbl = db.getTable("product");
    if (!tbl) return 0;
    for (const auto& r : tbl->view()) {
        if (getBoolVal(r, "is_sold", false)) {
            outCode = getStrVal(r, "product_code");
            outName = getStrVal(r, "product_name");
            return getIntVal(r, "product_id", 0);
        }
    }
    for (const auto& r : tbl->view()) {
        outCode = getStrVal(r, "product_code");
        outName = getStrVal(r, "product_name");
        return getIntVal(r, "product_id", 0);
    }
    return 0;
}

void tryAddOneItemInOrderDialog(OrderDialog& dlg) {
    // Switch to step 2 if button exists
    if (auto* step2 = findBtnByTextContains(&dlg, "2.")) {
        step2->click();
        QApplication::processEvents();
    } else if (auto* next = findBtnByTextContains(&dlg, "Tiếp")) {
        next->click();
        QApplication::processEvents();
    }
    // Find product combo and add item button
    if (auto* addBtn = findBtnByTextContains(&dlg, "Thêm sản phẩm")) {
        addBtn->click();
        QApplication::processEvents();
    } else if (auto* addBtn2 = findBtnByTextContains(&dlg, "Thêm")) {
        addBtn2->click();
        QApplication::processEvents();
    }
}

} // namespace

int main(int argc, char* argv[]) {
    bool strictMode = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--strict") strictMode = true;
    }

    QApplication app(argc, argv);
    NoWheelEventFilter wheelFilter(&app);
    AutoModalDismisser modalDismisser(&app);
    app.installEventFilter(&wheelFilter);
    app.installEventFilter(&modalDismisser);

    // Mirror main.cpp styling verbatim
    app.setStyle(QStyleFactory::create("Fusion"));

    QPalette palette;
    palette.setColor(QPalette::Window, QColor(248, 250, 252));
    palette.setColor(QPalette::WindowText, QColor(15, 23, 42));
    palette.setColor(QPalette::Base, QColor(255, 255, 255));
    palette.setColor(QPalette::AlternateBase, QColor(241, 245, 249));
    palette.setColor(QPalette::ToolTipBase, QColor(255, 255, 255));
    palette.setColor(QPalette::ToolTipText, QColor(15, 23, 42));
    palette.setColor(QPalette::Text, QColor(15, 23, 42));
    palette.setColor(QPalette::Button, QColor(241, 245, 249));
    palette.setColor(QPalette::ButtonText, QColor(15, 23, 42));
    palette.setColor(QPalette::BrightText, Qt::red);
    palette.setColor(QPalette::Link, QColor(37, 99, 235));
    palette.setColor(QPalette::Highlight, QColor(37, 99, 235));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::PlaceholderText, QColor(148, 163, 184));
    app.setPalette(palette);

    QFont font("Segoe UI", 10);
    app.setFont(font);

    app.setStyleSheet(
        "QComboBox { combobox-popup: 0; color: #0f172a; background-color: #ffffff; }"
        "QComboBox:disabled { color: #64748b; background-color: #f1f5f9; }"
        "QComboBox QAbstractItemView {"
        "  background-color: #ffffff;"
        "  color: #0f172a;"
        "  border: 1px solid #cbd5e1;"
        "  selection-background-color: #2563eb;"
        "  selection-color: #ffffff;"
        "  outline: 0;"
        "}"
        "QComboBox QAbstractItemView::item {"
        "  color: #0f172a;"
        "  background-color: #ffffff;"
        "  padding: 5px 10px;"
        "  min-height: 22px;"
        "}"
        "QComboBox QAbstractItemView::item:hover {"
        "  background-color: #eff6ff;"
        "  color: #1e40af;"
        "}"
        "QComboBox QAbstractItemView::item:selected {"
        "  background-color: #2563eb;"
        "  color: #ffffff;"
        "}"
        "QMenu {"
        "  background-color: #ffffff;"
        "  color: #0f172a;"
        "  border: 1px solid #cbd5e1;"
        "  border-radius: 6px;"
        "  padding: 4px;"
        "}"
        "QMenu::item {"
        "  color: #0f172a;"
        "  background-color: transparent;"
        "  padding: 6px 20px;"
        "  border-radius: 4px;"
        "}"
        "QMenu::item:selected {"
        "  background-color: #eff6ff;"
        "  color: #1d4ed8;"
        "  font-weight: 600;"
        "}"
        "QMenu::item:disabled { color: #94a3b8; }"
    );

    AuditContext ctx;
    QByteArray envOut = qgetenv("UI_AUDIT_OUT_DIR");
    if (!envOut.isEmpty()) {
        ctx.outDir = QString::fromLocal8Bit(envOut);
        QDir().mkpath(ctx.outDir);
    }

    ctx.log("=================================================================");
    ctx.log("  QT6 UI LAYOUT & SIZING AUDIT");
    ctx.log(QString("  Platform: %1 | Font: %2 %3pt | OutDir: %4")
                .arg(QGuiApplication::platformName())
                .arg(app.font().family())
                .arg(app.font().pointSize())
                .arg(ctx.outDir.isEmpty() ? "(none - screenshots skipped)" : ctx.outDir));
    ctx.log("=================================================================");

    Database db("warehouse_db");
    bool loaded = Schema::loadDatabase(db, "data", false);
    if (!loaded) {
        ctx.log("[WARN] Schema::loadDatabase returned false/partial.");
    }

    QString firstProdCode, firstProdName;
    int firstProdId = getFirstActiveProductId(db, firstProdCode, firstProdName);

    // Fetch real inbound/outbound/delivery/shipment records
    int inTxnId = 0, delivId = 0, shipId = 0;
    QString inOrderCode, inCustCode, inOrderDate, inStatus;
    QString outOrderCode, outCustCode, outOrderDate, outStatus;
    QString delivCode, delivExpected, delivActual, delivStatus;
    QString shipCode, shipExpected, shipActual, shipStatus;

    if (const Table* t = db.getTable("inbound_transaction"); t && t->getRowCount() > 0) {
        for (const auto& r : t->view()) {
            inTxnId = getIntVal(r, "inbound_id", 0);
            inOrderCode = getStrVal(r, "inbound_code");
            inOrderDate = getStrVal(r, "order_at");
            inStatus = getStrVal(r, "status");
            int cid = getIntVal(r, "customer_id", 0);
            if (const Table* ct = db.getTable("customer")) {
                if (const Record* cr = ct->getRecordById(cid)) inCustCode = getStrVal(*cr, "customer_code");
            }
            break;
        }
    }
    if (const Table* t = db.getTable("outbound_transaction"); t && t->getRowCount() > 0) {
        for (const auto& r : t->view()) {
            outOrderCode = getStrVal(r, "outbound_code");
            outOrderDate = getStrVal(r, "order_at");
            outStatus = getStrVal(r, "status");
            int cid = getIntVal(r, "customer_id", 0);
            if (const Table* ct = db.getTable("customer")) {
                if (const Record* cr = ct->getRecordById(cid)) outCustCode = getStrVal(*cr, "customer_code");
            }
            break;
        }
    }
    if (const Table* t = db.getTable("delivery"); t && t->getRowCount() > 0) {
        // Prefer an in-progress delivery if available so editable inputs show up
        const Record* chosen = nullptr;
        for (const auto& r : t->view()) {
            if (!chosen) chosen = &r;
            if (getStrVal(r, "status") != "COMPLETED" && getStrVal(r, "status") != "CANCELLED") {
                chosen = &r;
                break;
            }
        }
        if (chosen) {
            delivId = getIntVal(*chosen, "delivery_id", 0);
            delivCode = getStrVal(*chosen, "delivery_code");
            delivExpected = getStrVal(*chosen, "expected_at");
            delivActual = getStrVal(*chosen, "delivery_at");
            delivStatus = getStrVal(*chosen, "status");
        }
    }
    if (const Table* t = db.getTable("shipment"); t && t->getRowCount() > 0) {
        const Record* chosen = nullptr;
        for (const auto& r : t->view()) {
            if (!chosen) chosen = &r;
            if (getStrVal(r, "status") != "COMPLETED" && getStrVal(r, "status") != "CANCELLED") {
                chosen = &r;
                break;
            }
        }
        if (chosen) {
            shipId = getIntVal(*chosen, "shipment_id", 0);
            shipCode = getStrVal(*chosen, "shipment_code");
            shipExpected = getStrVal(*chosen, "expected_at");
            shipActual = getStrVal(*chosen, "ship_at");
            shipStatus = getStrVal(*chosen, "status");
        }
    }

    // Ensure at least one inventory_check and adjustment_movement exist in-memory
    int checkId = 0;
    QString checkCode;
    if (const Table* t = db.getTable("inventory_check"); t && t->getRowCount() > 0) {
        for (const auto& r : t->view()) {
            checkId = getIntVal(r, "check_id", 0);
            checkCode = getStrVal(r, "check_code");
        }
    } else if (firstProdId > 0) {
        auto res = user_create::createInventoryCheck(&db, "UNIT", "2026-12-20", {firstProdId}, "Audit temporary check");
        if (res.success) {
            if (const Table* nt = db.getTable("inventory_check")) {
                for (const auto& r : nt->view()) {
                    checkId = getIntVal(r, "check_id", 0);
                    checkCode = getStrVal(r, "check_code");
                }
            }
        }
    }

    int adjustId = 0;
    if (const Table* t = db.getTable("adjustment_movement"); t && t->getRowCount() > 0) {
        for (const auto& r : t->view()) {
            adjustId = getIntVal(r, "adjust_id", 0);
        }
    } else if (firstProdId > 0) {
        auto res = user_create::createAdjustmentMovement(
            &db, "", "OTHER", "2026-12-20", {{firstProdId, "AVAILABLE", "WARRANTY", 1}}, "Audit temporary movement");
        if (res.success) {
            if (const Table* nt = db.getTable("adjustment_movement")) {
                for (const auto& r : nt->view()) {
                    adjustId = getIntVal(r, "adjust_id", 0);
                }
            }
        }
    }

    // ------------------------------------------------------------------------
    // 1. MainWindow (1280x720)
    // ------------------------------------------------------------------------
    {
        MainWindow mw(&db);
        auditScreen(&mw, "01_main_warehouse", ctx, QSize(1280, 720));

        if (auto* b = findBtnByTextContains(&mw, "Đơn nhập")) {
            b->click();
            QApplication::processEvents();
            selectFirstRowIfAny(&mw);
            auditScreen(&mw, "02_main_inbound_hub", ctx, QSize(1280, 720));
        }
        if (auto* b = findBtnByTextContains(&mw, "Đơn xuất")) {
            b->click();
            QApplication::processEvents();
            selectFirstRowIfAny(&mw);
            auditScreen(&mw, "03_main_outbound_hub", ctx, QSize(1280, 720));
        }
        if (auto* b = findBtnByTextContains(&mw, "Sản phẩm")) {
            triggerMenuActionContaining(b, "CPU");
            auditScreen(&mw, "04_main_products_cpu", ctx, QSize(1280, 720));
            triggerMenuActionContaining(b, "Tản nhiệt");
            auditScreen(&mw, "04b_main_products_cooling", ctx, QSize(1280, 720));
        }
        if (auto* b = findBtnByTextContains(&mw, "☰")) {
            triggerMenuActionContaining(b, "Quản lý Serial linh kiện");
            auditScreen(&mw, "01b_main_unit_inventory", ctx, QSize(1280, 720));
        }
        if (auto* b = findBtnByTextContains(&mw, "Khách hàng")) {
            triggerMenuActionContaining(b, "Cá nhân");
            auditScreen(&mw, "05_main_customers", ctx, QSize(1280, 720));
        }
        if (auto* b = findBtnByTextContains(&mw, "Kiểm kê")) {
            b->click();
            QApplication::processEvents();
            auditScreen(&mw, "06_main_inventory_check", ctx, QSize(1280, 720));
        }
        if (auto* b = findBtnByTextContains(&mw, "Điều chỉnh")) {
            b->click();
            QApplication::processEvents();
            auditScreen(&mw, "07_main_adjustment", ctx, QSize(1280, 720));
        }
        if (auto* b = findBtnByTextContains(&mw, "Báo cáo")) {
            b->click();
            QApplication::processEvents();
            auditScreen(&mw, "08_main_report", ctx, QSize(1280, 720));
        }
        mw.close();
    }

    // ------------------------------------------------------------------------
    // 2. ProductDialog
    // ------------------------------------------------------------------------
    {
        ProductDialog dlg(&db, "CPU");
        auditScreen(&dlg, "09_product_create_cpu", ctx);
        dlg.close();
    }
    {
        ProductDialog dlg(&db, "Mainboard");
        auditScreen(&dlg, "10_product_create_mainboard", ctx);
        dlg.close();
    }
    {
        ProductDialog dlg(&db, "RAM");
        auditScreen(&dlg, "11_product_create_ram", ctx);
        dlg.close();
    }
    if (firstProdId > 0) {
        ProductDialog dlg(&db, firstProdId, nullptr);
        auditScreen(&dlg, "12_product_edit", ctx);
        dlg.close();
    }

    // ------------------------------------------------------------------------
    // 3. CustomerDialog
    // ------------------------------------------------------------------------
    {
        CustomerDialog dlg(&db, CustomerDialog::CustomerKind::INDIVIDUAL, true);
        auditScreen(&dlg, "13_customer_individual", ctx);
        dlg.close();
    }
    {
        CustomerDialog dlg(&db, CustomerDialog::CustomerKind::BUSINESS, true);
        auditScreen(&dlg, "14_customer_business", ctx);
        dlg.close();
    }

    // ------------------------------------------------------------------------
    // 4. OrderDialog (Inbound & Outbound, Steps 1, 2, 3)
    // ------------------------------------------------------------------------
    {
        OrderDialog dlg(HubType::INBOUND, &db);
        auditScreen(&dlg, "15_order_in_step1", ctx);
        tryAddOneItemInOrderDialog(dlg);
        auditScreen(&dlg, "16_order_in_step2", ctx);
        if (auto* stack = dlg.findChild<QStackedWidget*>()) {
            if (QWidget* step2 = stack->widget(1)) {
                if (auto* prodCombo = step2->findChild<QComboBox*>()) {
                    // 16b: Dropdown click popup
                    prodCombo->showPopup();
                    QApplication::processEvents();
                    if (!ctx.outDir.isEmpty() && prodCombo->view()) {
                        prodCombo->view()->grab().save(ctx.outDir + "/16b_order_product_dropdown_popup.png", "PNG");
                    }
                    prodCombo->hidePopup();
                    QApplication::processEvents();

                    // 16c: Completer typing search popup + proxy index mapping verification
                    if (prodCombo->lineEdit() && prodCombo->completer()) {
                        prodCombo->lineEdit()->setText("ASUS-COOL");
                        prodCombo->completer()->setCompletionPrefix("ASUS-COOL");
                        prodCombo->completer()->complete();
                        QApplication::processEvents();
                        if (auto* popup = prodCombo->completer()->popup()) {
                            if (!ctx.outDir.isEmpty()) {
                                popup->grab().save(ctx.outDir + "/16c_order_product_search_popup.png", "PNG");
                            }
                            if (auto* pModel = prodCombo->completer()->completionModel(); pModel && pModel->rowCount() > 0) {
                                QModelIndex firstIdx = pModel->index(0, 0);
                                QMetaObject::invokeMethod(prodCombo->completer(), "activated",
                                                          Q_ARG(QModelIndex, firstIdx));
                                QApplication::processEvents();
                                if (!prodCombo->currentText().contains("ASUS-COOL", Qt::CaseInsensitive)) {
                                    ctx.addFinding("ISSUE", "COMPLETER_INDEX_BUG", "16c_order_product_search_popup",
                                                   widgetLabelDesc(prodCombo),
                                                   QString("Expected ASUS-COOL selected, got: %1").arg(prodCombo->currentText().left(40)));
                                } else {
                                    ctx.log("  [OK] QCompleter proxy activation selected: " + prodCombo->currentText().left(48));
                                }
                            }
                            popup->hide();
                        }
                        QApplication::processEvents();
                    }
                }
            }
        }
        if (auto* step3 = findBtnByTextContains(&dlg, "3.")) {
            step3->click();
            QApplication::processEvents();
        } else if (auto* next = findBtnByTextContains(&dlg, "Tiếp")) {
            next->click();
            QApplication::processEvents();
        }
        for (QRadioButton* rb : dlg.findChildren<QRadioButton*>()) {
            if (rb->text().contains("Nhiều", Qt::CaseInsensitive) || rb->text().contains("nhiều", Qt::CaseInsensitive)) {
                rb->setChecked(true);
                QApplication::processEvents();
                break;
            }
        }
        auditScreen(&dlg, "17_order_in_step3_multi", ctx);
        dlg.close();
    }
    {
        OrderDialog dlg(HubType::OUTBOUND, &db);
        auditScreen(&dlg, "18_order_out_step1", ctx);
        tryAddOneItemInOrderDialog(dlg);
        auditScreen(&dlg, "19_order_out_step2", ctx);
        if (findBtnByTextContains(&dlg, "Chọn đơn vị từ kho")) {
            ctx.addFinding("ISSUE", "REMOVED_BUTTON_PRESENT", "19_order_out_step2",
                           "QPushButton", "pickUnitsBtn ('Chọn đơn vị từ kho') should be removed");
        } else {
            ctx.log("  [OK] Outbound Step 2 pickUnitsBtn cleanly removed.");
        }
        if (auto* step3 = findBtnByTextContains(&dlg, "3.")) {
            step3->click();
            QApplication::processEvents();
        } else if (auto* next = findBtnByTextContains(&dlg, "Tiếp")) {
            next->click();
            QApplication::processEvents();
        }
        for (QRadioButton* rb : dlg.findChildren<QRadioButton*>()) {
            if (rb->text().contains("Nhiều", Qt::CaseInsensitive) || rb->text().contains("nhiều", Qt::CaseInsensitive)) {
                rb->setChecked(true);
                QApplication::processEvents();
                break;
            }
        }
        auditScreen(&dlg, "20_order_out_step3_multi", ctx);
        dlg.close();
    }

    // ------------------------------------------------------------------------
    // 5. Order / Logistics supporting dialogs
    // ------------------------------------------------------------------------
    if (inTxnId > 0) {
        TransactionStatusDialog dlg(HubType::INBOUND, &db, inTxnId, inOrderCode, inCustCode, inOrderDate, inStatus);
        auditScreen(&dlg, "21_txn_status_dialog", ctx);
        dlg.close();
    }
    if (delivId > 0) {
        LogisticsUpdateDialog dlg(HubType::INBOUND, &db, delivId, delivCode, inOrderCode, delivExpected, delivActual, delivStatus);
        auditScreen(&dlg, "22_logistics_update_dialog", ctx);
        dlg.close();
    }
    if (!inOrderCode.isEmpty()) {
        DetailInspectionDialog dlg(DetailInspectionDialog::InspectionMode::INBOUND_ORDER, &db, inOrderCode);
        auditScreen(&dlg, "23_detail_inspection_dialog", ctx);
        dlg.close();
    }
    if (!delivCode.isEmpty()) {
        LogisticsProductStatusSummaryDialog dlg(HubType::INBOUND, &db, delivCode);
        auditScreen(&dlg, "24_logistics_summary_dialog", ctx);
        dlg.close();
    }
    {
        CompletionConfirmationDialog dlg(delivCode.isEmpty() ? "IN-PUR-000001-D01" : delivCode,
                                         "đợt giao vận", nullptr, true, 1, 3);
        auditScreen(&dlg, "25_completion_confirm_dialog", ctx);
        dlg.close();
    }
    {
        CancellationConfirmationDialog dlg(inOrderCode.isEmpty() ? "IN-PUR-000001" : inOrderCode,
                                           "đơn hàng", nullptr);
        auditScreen(&dlg, "26_cancel_confirm_dialog", ctx);
        dlg.close();
    }
    if (delivId > 0) {
        // Resolve exact parent order code for this delivery
        QString parentCode = inOrderCode;
        if (const Table* dt = db.getTable("delivery")) {
            if (const Record* dr = dt->getRecordById(delivId)) {
                int iid = getIntVal(*dr, "inbound_id", 0);
                if (const Table* it = db.getTable("inbound_transaction")) {
                    if (const Record* ir = it->getRecordById(iid)) parentCode = getStrVal(*ir, "inbound_code");
                }
            }
        }
        UnitEntryDialog dlg(HubType::INBOUND, &db, delivId, delivCode, parentCode);
        if (auto* tw = dlg.findChild<QTabWidget*>()) {
            tw->setCurrentIndex(0);
            QApplication::processEvents();
            auditScreen(&dlg, "27_unit_entry_inbound_tab1", ctx);
            if (tw->count() > 1) {
                tw->setCurrentIndex(1);
                QApplication::processEvents();
                auditScreen(&dlg, "28_unit_entry_inbound_tab2", ctx);
            }
        } else {
            auditScreen(&dlg, "27_unit_entry_inbound_tab1", ctx);
        }
        dlg.close();
    }
    if (shipId > 0) {
        QString parentCode = outOrderCode;
        if (const Table* st = db.getTable("shipment")) {
            if (const Record* sr = st->getRecordById(shipId)) {
                int oid = getIntVal(*sr, "outbound_id", 0);
                if (const Table* ot = db.getTable("outbound_transaction")) {
                    if (const Record* orr = ot->getRecordById(oid)) parentCode = getStrVal(*orr, "outbound_code");
                }
            }
        }
        UnitEntryDialog dlg(HubType::OUTBOUND, &db, shipId, shipCode, parentCode);
        if (auto* tw = dlg.findChild<QTabWidget*>()) {
            tw->setCurrentIndex(0);
            QApplication::processEvents();
            auditScreen(&dlg, "29_unit_entry_outbound_tab1", ctx);
            if (tw->count() > 1) {
                tw->setCurrentIndex(1);
                QApplication::processEvents();
                auditScreen(&dlg, "30_unit_entry_outbound_tab2", ctx);
            }
        } else {
            auditScreen(&dlg, "29_unit_entry_outbound_tab1", ctx);
        }
        dlg.close();
    }
    if (firstProdId > 0) {
        OutboundProductUnitPickerDialog dlg(&db, firstProdId, firstProdCode, firstProdName, 3, "SELLING");
        auditScreen(&dlg, "31_outbound_unit_picker", ctx);
        dlg.close();
    }

    // ------------------------------------------------------------------------
    // 6. InventoryCheckDialog suite
    // ------------------------------------------------------------------------
    {
        InventoryCheckCreateDialog dlg(&db);
        auditScreen(&dlg, "32_invcheck_create", ctx);
        dlg.close();
    }
    if (checkId > 0) {
        InventoryCheckDetailDialog dlg(&db, checkId);
        auditScreen(&dlg, "33_invcheck_detail", ctx);
        dlg.close();

        InventoryCheckReconciliationDialog rdlg(&db, checkId);
        auditScreen(&rdlg, "34_invcheck_reconcile", ctx);
        rdlg.close();

        InventoryCheckInspectDialog idlg(&db, checkCode);
        auditScreen(&idlg, "35_invcheck_inspect", ctx);
        idlg.close();

        std::vector<std::pair<int, QString>> prods;
        if (firstProdId > 0) prods.push_back({firstProdId, firstProdCode + " - " + firstProdName});
        UnrecordedSurplusDialog sdlg(&db, checkId, prods, firstProdId);
        auditScreen(&sdlg, "36_unrecorded_surplus", ctx);
        sdlg.close();
    }

    // ------------------------------------------------------------------------
    // 7. AdjustmentMovementDialog suite
    // ------------------------------------------------------------------------
    {
        AdjustmentMovementCreateDialog dlg(&db);
        if (auto* addBtn = findBtnByTextContains(&dlg, "Thêm")) {
            addBtn->click();
            QApplication::processEvents();
        }
        auditScreen(&dlg, "37_adj_create", ctx);
        dlg.close();
    }
    if (adjustId > 0) {
        AdjustmentMovementDetailDialog dlg(&db, adjustId);
        auditScreen(&dlg, "38_adj_detail", ctx);
        dlg.close();
    }
    if (firstProdId > 0) {
        AdjustmentProductUnitPickerDialog dlg(&db, firstProdId, firstProdCode, firstProdName, "AVAILABLE", "WARRANTY", 2);
        auditScreen(&dlg, "39_adj_unit_picker", ctx);
        dlg.close();
    }

    ctx.log("\n=================================================================");
    ctx.log(QString("  AUDIT SUMMARY: %1 screens | %2 ISSUE | %3 WARN")
                .arg(ctx.screenCount).arg(ctx.issueCount).arg(ctx.warnCount));
    ctx.log("=================================================================");

    if (!ctx.outDir.isEmpty()) {
        QFile rf(ctx.outDir + "/report.txt");
        if (rf.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            QTextStream out(&rf);
            out.setEncoding(QStringConverter::Utf8);
            out << ctx.reportBuffer;
            rf.close();
            std::cout << "[+] Saved report to " << (ctx.outDir + "/report.txt").toStdString() << std::endl;
        }
    }

    if (strictMode && ctx.issueCount > 0) {
        return 1;
    }
    return 0;
}

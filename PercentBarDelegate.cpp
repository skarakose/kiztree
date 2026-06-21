#include "PercentBarDelegate.h"
#include <QApplication>

PercentBarDelegate::PercentBarDelegate(QObject *parent)
    : QStyledItemDelegate(parent) {}

void PercentBarDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                                const QModelIndex &index) const {
    // Get the percentage value from the model
    QVariant data = index.data(Qt::UserRole); // We store the raw double in UserRole
    if (!data.isValid()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    double percent = data.toDouble();
    QString text = index.data(Qt::DisplayRole).toString();

    painter->save();

    // Draw selection/hover background
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);

    // Draw the base background
    if (opt.state & QStyle::State_Selected) {
        painter->fillRect(opt.rect, opt.palette.highlight());
    } else if (opt.state & QStyle::State_MouseOver) {
        QColor hover = opt.palette.color(QPalette::Highlight);
        hover.setAlpha(40);
        painter->fillRect(opt.rect, hover);
    } else {
        // Alternate row coloring
        if (opt.features & QStyleOptionViewItem::Alternate) {
            painter->fillRect(opt.rect, opt.palette.alternateBase());
        } else {
            painter->fillRect(opt.rect, opt.palette.base());
        }
    }

    // Draw the percentage bar
    QRect barRect = opt.rect.adjusted(4, 3, -4, -3);

    if (percent > 0.0 && barRect.width() > 0) {
        // Bar background (dark)
        QColor barBg(40, 40, 50);
        painter->fillRect(barRect, barBg);

        // Bar fill — WizTree-style golden yellow gradient
        int fillWidth = static_cast<int>(barRect.width() * std::min(percent, 100.0) / 100.0);
        if (fillWidth > 0) {
            QRect fillRect(barRect.left(), barRect.top(), fillWidth, barRect.height());

            QLinearGradient gradient(fillRect.topLeft(), fillRect.bottomLeft());
            gradient.setColorAt(0.0, QColor(220, 190, 50));   // Gold top
            gradient.setColorAt(0.5, QColor(200, 170, 30));   // Darker middle
            gradient.setColorAt(1.0, QColor(180, 150, 20));   // Darker bottom

            painter->fillRect(fillRect, gradient);

            // Subtle border on the fill
            painter->setPen(QColor(160, 140, 20));
            painter->drawRect(fillRect.adjusted(0, 0, -1, -1));
        }

        // Bar border
        painter->setPen(QColor(60, 60, 70));
        painter->drawRect(barRect.adjusted(0, 0, -1, -1));
    }

    // Draw text over the bar
    QColor textColor = (opt.state & QStyle::State_Selected)
        ? opt.palette.color(QPalette::HighlightedText)
        : opt.palette.color(QPalette::Text);
    painter->setPen(textColor);

    QRect textRect = opt.rect.adjusted(6, 0, -6, 0);
    painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, text);

    painter->restore();
}

QSize PercentBarDelegate::sizeHint(const QStyleOptionViewItem &option,
                                    const QModelIndex &index) const {
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(std::max(size.height(), 22));
    return size;
}

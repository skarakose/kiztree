#ifndef KIZTREE_PERCENTBARDELEGATE_H
#define KIZTREE_PERCENTBARDELEGATE_H

#include <QStyledItemDelegate>
#include <QPainter>

/**
 * @brief Custom delegate that renders a visual percentage bar in table/tree cells.
 * Matches WizTree's characteristic yellow progress bar style.
 */
class PercentBarDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit PercentBarDelegate(QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;

    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override;
};

#endif //KIZTREE_PERCENTBARDELEGATE_H

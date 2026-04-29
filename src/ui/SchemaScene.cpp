#include "ui/SchemaScene.h"

#include <algorithm>
#include <QBrush>
#include <QFont>
#include <QGraphicsDropShadowEffect>
#include <QGraphicsRectItem>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsSimpleTextItem>
#include <QPainter>
#include <QPen>

namespace {
constexpr qreal kTableWidth = 240.0;
constexpr qreal kHeaderHeight = 34.0;
constexpr qreal kRowHeight = 24.0;
constexpr qreal kGridStep = 32.0;

bool isForeignKeyColumn(const Schema &schema, const Table &table, const Column &column)
{
    for (const Relationship &relationship : schema.relationships) {
        if (relationship.fromTableId == table.id && relationship.fromColumnId == column.id) {
            return true;
        }
    }
    return false;
}

QColor badgeColor(const QString &badge)
{
    if (badge == "PK") {
        return QColor(219, 68, 55);
    }
    if (badge == "FK") {
        return QColor(66, 133, 244);
    }
    if (badge == "UQ") {
        return QColor(244, 180, 0);
    }
    return QColor(15, 157, 88);
}

class TableNodeItem final : public QGraphicsRectItem {
public:
    explicit TableNodeItem(const Schema &schema, const Table &table)
        : QGraphicsRectItem(0,
                            0,
                            kTableWidth,
                            kHeaderHeight + std::max<qsizetype>(1, table.columns.size()) * kRowHeight)
        , m_tableId(table.id)
    {
        setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsScenePositionChanges);
        setBrush(QColor(255, 255, 255));
        setPen(QPen(QColor(190, 198, 214), 1.0));
        setPos(table.position);

        auto *shadow = new QGraphicsDropShadowEffect;
        shadow->setBlurRadius(18.0);
        shadow->setOffset(0.0, 6.0);
        shadow->setColor(QColor(31, 41, 55, 35));
        setGraphicsEffect(shadow);

        auto *header = new QGraphicsRectItem(0, 0, kTableWidth, kHeaderHeight, this);
        header->setPen(Qt::NoPen);
        header->setBrush(QColor(37, 99, 235));

        auto *title = new QGraphicsSimpleTextItem(table.name, header);
        QFont titleFont;
        titleFont.setBold(true);
        titleFont.setPointSize(10);
        title->setFont(titleFont);
        title->setBrush(Qt::white);
        title->setPos(10.0, 7.0);

        for (int i = 0; i < table.columns.size(); ++i) {
            const Column &column = table.columns.at(i);
            const qreal y = kHeaderHeight + i * kRowHeight;

            if (i > 0) {
                auto *separator = new QGraphicsRectItem(10.0, y, kTableWidth - 20.0, 1.0, this);
                separator->setPen(Qt::NoPen);
                separator->setBrush(QColor(236, 239, 244));
            }

            auto *nameItem = new QGraphicsSimpleTextItem(column.name, this);
            QFont nameFont;
            nameFont.setPointSize(9);
            nameFont.setBold(column.primaryKey);
            nameItem->setFont(nameFont);
            nameItem->setBrush(QColor(17, 24, 39));
            nameItem->setPos(12.0, y + 4.0);

            auto *typeItem = new QGraphicsSimpleTextItem(column.type, this);
            QFont typeFont;
            typeFont.setPointSize(8);
            typeItem->setFont(typeFont);
            typeItem->setBrush(QColor(107, 114, 128));
            typeItem->setPos(110.0, y + 6.0);

            QStringList badges;
            if (column.primaryKey) {
                badges << "PK";
            }
            if (isForeignKeyColumn(schema, table, column)) {
                badges << "FK";
            }
            if (column.unique) {
                badges << "UQ";
            }
            if (!column.nullable) {
                badges << "NN";
            }

            qreal badgeX = kTableWidth - 12.0;
            for (int badgeIndex = badges.size() - 1; badgeIndex >= 0; --badgeIndex) {
                const QString badge = badges.at(badgeIndex);
                const qreal badgeWidth = badge == "NN" ? 26.0 : 24.0;
                badgeX -= badgeWidth;

                auto *badgeRect = new QGraphicsRectItem(badgeX, y + 4.0, badgeWidth, 16.0, this);
                badgeRect->setPen(Qt::NoPen);
                badgeRect->setBrush(badgeColor(badge));

                auto *badgeText = new QGraphicsSimpleTextItem(badge, badgeRect);
                QFont badgeFont;
                badgeFont.setPointSize(7);
                badgeFont.setBold(true);
                badgeText->setFont(badgeFont);
                badgeText->setBrush(Qt::white);
                badgeText->setPos((badgeWidth - badgeText->boundingRect().width()) / 2.0, 2.0);

                badgeX -= 6.0;
            }
        }
    }

    QString tableId() const
    {
        return m_tableId;
    }

private:
    QString m_tableId;
};

QPointF anchorForTable(const Table &table)
{
    const qreal height = kHeaderHeight + std::max<qsizetype>(1, table.columns.size()) * kRowHeight;
    return table.position + QPointF(kTableWidth / 2.0, height / 2.0);
}
}

SchemaScene::SchemaScene(QObject *parent)
    : QGraphicsScene(parent)
{
    setSceneRect(-2000, -2000, 4000, 4000);
    setBackgroundBrush(QColor(247, 249, 252));

    connect(this, &QGraphicsScene::selectionChanged, this, [this]() {
        const QList<QGraphicsItem *> selectedItemsList = selectedItems();
        if (selectedItemsList.isEmpty()) {
            return;
        }
        if (auto *tableItem = dynamic_cast<TableNodeItem *>(selectedItemsList.first())) {
            emit tableSelected(tableItem->tableId());
        }
    });
}

void SchemaScene::drawBackground(QPainter *painter, const QRectF &rect)
{
    QGraphicsScene::drawBackground(painter, rect);

    painter->save();
    painter->setPen(QPen(QColor(232, 236, 241), 1.0));

    const qreal startX = std::floor(rect.left() / kGridStep) * kGridStep;
    const qreal startY = std::floor(rect.top() / kGridStep) * kGridStep;

    for (qreal x = startX; x < rect.right(); x += kGridStep) {
        painter->drawLine(QLineF(x, rect.top(), x, rect.bottom()));
    }
    for (qreal y = startY; y < rect.bottom(); y += kGridStep) {
        painter->drawLine(QLineF(rect.left(), y, rect.right(), y));
    }

    painter->restore();
}

void SchemaScene::setSchema(const Schema &schema)
{
    m_schema = schema;
    refresh();
}

void SchemaScene::refresh()
{
    clear();

    for (const Relationship &relationship : m_schema.relationships) {
        const Table *fromTable = m_schema.findTable(relationship.fromTableId);
        const Table *toTable = m_schema.findTable(relationship.toTableId);
        if (!fromTable || !toTable) {
            continue;
        }

        QPen pen(QColor(114, 124, 139), 2.0);
        addLine(QLineF(anchorForTable(*fromTable), anchorForTable(*toTable)), pen);
    }

    for (const Table &table : m_schema.tables) {
        addItem(new TableNodeItem(m_schema, table));
    }
}

void SchemaScene::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    QGraphicsScene::mouseReleaseEvent(event);

    for (QGraphicsItem *item : items()) {
        auto *tableItem = dynamic_cast<TableNodeItem *>(item);
        if (!tableItem) {
            continue;
        }

        const QPointF currentPosition = tableItem->pos();
        Table *table = m_schema.findTable(tableItem->tableId());
        if (table && table->position != currentPosition) {
            table->position = currentPosition;
            emit tableMoved(table->id, currentPosition);
        }
    }
}

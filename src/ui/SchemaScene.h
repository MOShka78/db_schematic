#pragma once

#include "model/Schema.h"

#include <QGraphicsScene>

class SchemaScene : public QGraphicsScene {
    Q_OBJECT

public:
    explicit SchemaScene(QObject *parent = nullptr);

    void setSchema(const Schema &schema);
    void refresh();

signals:
    void tableSelected(const QString &tableId);
    void tableMoved(const QString &tableId, const QPointF &position);

protected:
    void drawBackground(QPainter *painter, const QRectF &rect) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;

private:
    Schema m_schema;
};

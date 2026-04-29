#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QPointF>
#include <QString>
#include <QVector>

struct Column {
    QString id;
    QString name;
    QString type;
    bool nullable = true;
    bool primaryKey = false;
    bool unique = false;
    QString defaultValue;

    QJsonObject toJson() const;
    static Column fromJson(const QJsonObject &object);
};

struct Table {
    QString id;
    QString name;
    QPointF position;
    QVector<Column> columns;

    QJsonObject toJson() const;
    static Table fromJson(const QJsonObject &object);
};

struct Relationship {
    QString id;
    QString name;
    QString fromTableId;
    QString fromColumnId;
    QString toTableId;
    QString toColumnId;
    QString onDeleteAction = "NO ACTION";
    QString onUpdateAction = "NO ACTION";

    QJsonObject toJson() const;
    static Relationship fromJson(const QJsonObject &object);
};

class Schema {
public:
    QString name = "Untitled";
    QVector<Table> tables;
    QVector<Relationship> relationships;

    QJsonObject toJson() const;
    static Schema fromJson(const QJsonObject &object);

    Table *findTable(const QString &tableId);
    const Table *findTable(const QString &tableId) const;
    Column *findColumn(const QString &tableId, const QString &columnId);
    const Column *findColumn(const QString &tableId, const QString &columnId) const;

    void upsertTable(const Table &table);
    void removeTable(const QString &tableId);
    void upsertRelationship(const Relationship &relationship);
    void removeRelationship(const QString &relationshipId);
};

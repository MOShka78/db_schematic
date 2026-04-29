#include "model/Schema.h"

#include <algorithm>
#include <QJsonValue>

QJsonObject Column::toJson() const
{
    return {
        {"id", id},
        {"name", name},
        {"type", type},
        {"nullable", nullable},
        {"primaryKey", primaryKey},
        {"unique", unique},
        {"defaultValue", defaultValue},
    };
}

Column Column::fromJson(const QJsonObject &object)
{
    Column column;
    column.id = object.value("id").toString();
    column.name = object.value("name").toString();
    column.type = object.value("type").toString();
    column.nullable = object.value("nullable").toBool(true);
    column.primaryKey = object.value("primaryKey").toBool(false);
    column.unique = object.value("unique").toBool(false);
    column.defaultValue = object.value("defaultValue").toString();
    return column;
}

QJsonObject Table::toJson() const
{
    QJsonArray columnsJson;
    for (const Column &column : columns) {
        columnsJson.append(column.toJson());
    }

    return {
        {"id", id},
        {"name", name},
        {"x", position.x()},
        {"y", position.y()},
        {"columns", columnsJson},
    };
}

Table Table::fromJson(const QJsonObject &object)
{
    Table table;
    table.id = object.value("id").toString();
    table.name = object.value("name").toString();
    table.position = QPointF(object.value("x").toDouble(), object.value("y").toDouble());

    const QJsonArray columnsJson = object.value("columns").toArray();
    table.columns.reserve(columnsJson.size());
    for (const QJsonValue &value : columnsJson) {
        table.columns.push_back(Column::fromJson(value.toObject()));
    }

    return table;
}

QJsonObject Relationship::toJson() const
{
    return {
        {"id", id},
        {"name", name},
        {"fromTableId", fromTableId},
        {"fromColumnId", fromColumnId},
        {"toTableId", toTableId},
        {"toColumnId", toColumnId},
        {"onDeleteAction", onDeleteAction},
        {"onUpdateAction", onUpdateAction},
    };
}

Relationship Relationship::fromJson(const QJsonObject &object)
{
    Relationship relationship;
    relationship.id = object.value("id").toString();
    relationship.name = object.value("name").toString();
    relationship.fromTableId = object.value("fromTableId").toString();
    relationship.fromColumnId = object.value("fromColumnId").toString();
    relationship.toTableId = object.value("toTableId").toString();
    relationship.toColumnId = object.value("toColumnId").toString();
    relationship.onDeleteAction = object.value("onDeleteAction").toString("NO ACTION");
    relationship.onUpdateAction = object.value("onUpdateAction").toString("NO ACTION");
    return relationship;
}

QJsonObject Schema::toJson() const
{
    QJsonArray tablesJson;
    for (const Table &table : tables) {
        tablesJson.append(table.toJson());
    }

    QJsonArray relationshipsJson;
    for (const Relationship &relationship : relationships) {
        relationshipsJson.append(relationship.toJson());
    }

    return {
        {"name", name},
        {"tables", tablesJson},
        {"relationships", relationshipsJson},
    };
}

Schema Schema::fromJson(const QJsonObject &object)
{
    Schema schema;
    schema.name = object.value("name").toString("Untitled");

    const QJsonArray tablesJson = object.value("tables").toArray();
    schema.tables.reserve(tablesJson.size());
    for (const QJsonValue &value : tablesJson) {
        schema.tables.push_back(Table::fromJson(value.toObject()));
    }

    const QJsonArray relationshipsJson = object.value("relationships").toArray();
    schema.relationships.reserve(relationshipsJson.size());
    for (const QJsonValue &value : relationshipsJson) {
        schema.relationships.push_back(Relationship::fromJson(value.toObject()));
    }

    return schema;
}

Table *Schema::findTable(const QString &tableId)
{
    for (Table &table : tables) {
        if (table.id == tableId) {
            return &table;
        }
    }
    return nullptr;
}

const Table *Schema::findTable(const QString &tableId) const
{
    for (const Table &table : tables) {
        if (table.id == tableId) {
            return &table;
        }
    }
    return nullptr;
}

Column *Schema::findColumn(const QString &tableId, const QString &columnId)
{
    if (Table *table = findTable(tableId)) {
        for (Column &column : table->columns) {
            if (column.id == columnId) {
                return &column;
            }
        }
    }
    return nullptr;
}

const Column *Schema::findColumn(const QString &tableId, const QString &columnId) const
{
    if (const Table *table = findTable(tableId)) {
        for (const Column &column : table->columns) {
            if (column.id == columnId) {
                return &column;
            }
        }
    }
    return nullptr;
}

void Schema::upsertTable(const Table &table)
{
    if (Table *existing = findTable(table.id)) {
        *existing = table;
        return;
    }
    tables.push_back(table);
}

void Schema::removeTable(const QString &tableId)
{
    tables.erase(std::remove_if(tables.begin(), tables.end(), [&](const Table &table) {
                     return table.id == tableId;
                 }),
                 tables.end());

    relationships.erase(std::remove_if(relationships.begin(), relationships.end(), [&](const Relationship &relationship) {
                             return relationship.fromTableId == tableId || relationship.toTableId == tableId;
                         }),
                         relationships.end());
}

void Schema::upsertRelationship(const Relationship &relationship)
{
    for (Relationship &existing : relationships) {
        if (existing.id == relationship.id) {
            existing = relationship;
            return;
        }
    }
    relationships.push_back(relationship);
}

void Schema::removeRelationship(const QString &relationshipId)
{
    relationships.erase(std::remove_if(relationships.begin(), relationships.end(), [&](const Relationship &relationship) {
                             return relationship.id == relationshipId;
                         }),
                         relationships.end());
}

#include "import/PostgresImporter.h"

#include <QMap>
#include <QRandomGenerator>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>

namespace {
QString newId(const QString &prefix)
{
    return prefix + "-" + QString::number(QRandomGenerator::global()->generate64(), 16);
}
}

bool PostgresImporter::importSchema(const ConnectionOptions &options, Schema *schema, QString *errorMessage)
{
    const QString connectionName = newId("postgres-import");
    QSqlDatabase db = QSqlDatabase::addDatabase("QPSQL", connectionName);
    db.setHostName(options.host);
    db.setPort(options.port);
    db.setDatabaseName(options.databaseName);
    db.setUserName(options.userName);
    db.setPassword(options.password);

    if (!db.open()) {
        if (errorMessage) {
            *errorMessage = db.lastError().text();
        }
        QSqlDatabase::removeDatabase(connectionName);
        return false;
    }

    Schema importedSchema;
    importedSchema.name = options.databaseName;

    QSqlQuery tablesQuery(db);
    tablesQuery.prepare(R"(
        SELECT table_name
        FROM information_schema.tables
        WHERE table_schema = :schema_name
          AND table_type = 'BASE TABLE'
        ORDER BY table_name
    )");
    tablesQuery.bindValue(":schema_name", options.schemaName);
    if (!tablesQuery.exec()) {
        if (errorMessage) {
            *errorMessage = tablesQuery.lastError().text();
        }
        db.close();
        QSqlDatabase::removeDatabase(connectionName);
        return false;
    }

    int tableIndex = 0;
    QMap<QString, QString> tableIdsByName;
    QMap<QString, QMap<QString, QString>> columnIdsByName;
    while (tablesQuery.next()) {
        Table table;
        table.id = newId("table");
        table.name = tablesQuery.value(0).toString();
        table.position = QPointF((tableIndex % 4) * 320.0, (tableIndex / 4) * 240.0);
        importedSchema.tables.push_back(table);
        tableIdsByName.insert(table.name, table.id);
        ++tableIndex;
    }

    for (Table &table : importedSchema.tables) {
        QSqlQuery columnsQuery(db);
        columnsQuery.prepare(R"(
            SELECT
                c.column_name,
                c.data_type,
                c.is_nullable,
                c.column_default,
                EXISTS (
                    SELECT 1
                    FROM information_schema.table_constraints tc
                    JOIN information_schema.key_column_usage kcu
                      ON tc.constraint_name = kcu.constraint_name
                     AND tc.table_schema = kcu.table_schema
                    WHERE tc.table_schema = c.table_schema
                      AND tc.table_name = c.table_name
                      AND tc.constraint_type = 'PRIMARY KEY'
                      AND kcu.column_name = c.column_name
                ) AS is_primary_key
            FROM information_schema.columns c
            WHERE c.table_schema = :schema_name
              AND c.table_name = :table_name
            ORDER BY c.ordinal_position
        )");
        columnsQuery.bindValue(":schema_name", options.schemaName);
        columnsQuery.bindValue(":table_name", table.name);
        if (!columnsQuery.exec()) {
            if (errorMessage) {
                *errorMessage = columnsQuery.lastError().text();
            }
            db.close();
            QSqlDatabase::removeDatabase(connectionName);
            return false;
        }

        while (columnsQuery.next()) {
            Column column;
            column.id = newId("column");
            column.name = columnsQuery.value(0).toString();
            column.type = columnsQuery.value(1).toString();
            column.nullable = columnsQuery.value(2).toString() == "YES";
            column.defaultValue = columnsQuery.value(3).toString();
            column.primaryKey = columnsQuery.value(4).toBool();
            table.columns.push_back(column);
            columnIdsByName[table.name].insert(column.name, column.id);
        }
    }

    QSqlQuery relationQuery(db);
    relationQuery.prepare(R"(
        SELECT
            tc.constraint_name,
            kcu.table_name AS from_table,
            kcu.column_name AS from_column,
            ccu.table_name AS to_table,
            ccu.column_name AS to_column,
            rc.update_rule,
            rc.delete_rule
        FROM information_schema.table_constraints tc
        JOIN information_schema.key_column_usage kcu
          ON tc.constraint_name = kcu.constraint_name
         AND tc.table_schema = kcu.table_schema
        JOIN information_schema.constraint_column_usage ccu
          ON ccu.constraint_name = tc.constraint_name
         AND ccu.table_schema = tc.table_schema
        JOIN information_schema.referential_constraints rc
          ON rc.constraint_name = tc.constraint_name
         AND rc.constraint_schema = tc.table_schema
        WHERE tc.constraint_type = 'FOREIGN KEY'
          AND tc.table_schema = :schema_name
        ORDER BY kcu.table_name, kcu.ordinal_position
    )");
    relationQuery.bindValue(":schema_name", options.schemaName);
    if (!relationQuery.exec()) {
        if (errorMessage) {
            *errorMessage = relationQuery.lastError().text();
        }
        db.close();
        QSqlDatabase::removeDatabase(connectionName);
        return false;
    }

    while (relationQuery.next()) {
        const QString fromTable = relationQuery.value("from_table").toString();
        const QString toTable = relationQuery.value("to_table").toString();
        const QString fromColumn = relationQuery.value("from_column").toString();
        const QString toColumn = relationQuery.value("to_column").toString();
        if (!tableIdsByName.contains(fromTable) || !tableIdsByName.contains(toTable)) {
            continue;
        }

        Relationship relationship;
        relationship.id = newId("rel");
        relationship.name = relationQuery.value("constraint_name").toString();
        relationship.fromTableId = tableIdsByName.value(fromTable);
        relationship.toTableId = tableIdsByName.value(toTable);
        relationship.fromColumnId = columnIdsByName.value(fromTable).value(fromColumn);
        relationship.toColumnId = columnIdsByName.value(toTable).value(toColumn);
        relationship.onUpdateAction = relationQuery.value("update_rule").toString();
        relationship.onDeleteAction = relationQuery.value("delete_rule").toString();
        importedSchema.relationships.push_back(relationship);
    }

    db.close();
    QSqlDatabase::removeDatabase(connectionName);
    *schema = importedSchema;
    return true;
}

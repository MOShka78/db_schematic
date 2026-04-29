#include "export/SqlExporter.h"

#include <QStringList>

namespace {
QString quoteIdent(const QString &value)
{
    QString quoted = value;
    quoted.replace('"', "\"\"");
    return "\"" + quoted + "\"";
}

QString formatColumn(const Column &column)
{
    QStringList parts;
    parts << quoteIdent(column.name) << column.type;
    if (!column.nullable) {
        parts << "NOT NULL";
    }
    if (column.unique) {
        parts << "UNIQUE";
    }
    if (!column.defaultValue.trimmed().isEmpty()) {
        parts << "DEFAULT" << column.defaultValue.trimmed();
    }
    return parts.join(' ');
}
}

QString SqlExporter::exportSchema(const Schema &schema)
{
    QStringList statements;

    for (const Table &table : schema.tables) {
        QStringList lines;
        lines.reserve(table.columns.size() + 4);

        QStringList primaryKeys;
        for (const Column &column : table.columns) {
            lines << "    " + formatColumn(column);
            if (column.primaryKey) {
                primaryKeys << quoteIdent(column.name);
            }
        }

        if (!primaryKeys.isEmpty()) {
            lines << "    PRIMARY KEY (" + primaryKeys.join(", ") + ")";
        }

        for (const Relationship &relationship : schema.relationships) {
            if (relationship.fromTableId != table.id) {
                continue;
            }
            const Column *fromColumn = schema.findColumn(relationship.fromTableId, relationship.fromColumnId);
            const Table *toTable = schema.findTable(relationship.toTableId);
            const Column *toColumn = schema.findColumn(relationship.toTableId, relationship.toColumnId);
            if (!fromColumn || !toTable || !toColumn) {
                continue;
            }

            QString constraintName = relationship.name.trimmed();
            if (constraintName.isEmpty()) {
                constraintName = table.name + "_" + fromColumn->name + "_fk";
            }

            lines << QString("    CONSTRAINT %1 FOREIGN KEY (%2) REFERENCES %3 (%4) ON UPDATE %5 ON DELETE %6")
                         .arg(quoteIdent(constraintName),
                              quoteIdent(fromColumn->name),
                              quoteIdent(toTable->name),
                              quoteIdent(toColumn->name),
                              relationship.onUpdateAction,
                              relationship.onDeleteAction);
        }

        statements << QString("CREATE TABLE %1 (\n%2\n);").arg(quoteIdent(table.name), lines.join(",\n"));
    }

    return statements.join("\n\n");
}

#pragma once

#include "model/Schema.h"

#include <QString>

class PostgresImporter {
public:
    struct ConnectionOptions {
        QString host = "localhost";
        int port = 5432;
        QString databaseName;
        QString schemaName = "public";
        QString userName;
        QString password;
    };

    static bool importSchema(const ConnectionOptions &options, Schema *schema, QString *errorMessage = nullptr);
};

#pragma once

#include "model/Schema.h"

#include <QString>

class DocxExporter {
public:
    static bool exportSchema(const Schema &schema, const QString &filePath, QString *errorMessage = nullptr);
};

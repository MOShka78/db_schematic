#pragma once

#include "model/Schema.h"

#include <QString>

class ProjectSerializer {
public:
    static bool save(const QString &filePath, const Schema &schema, QString *errorMessage = nullptr);
    static bool load(const QString &filePath, Schema *schema, QString *errorMessage = nullptr);
};

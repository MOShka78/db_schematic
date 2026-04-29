#pragma once

#include "model/Schema.h"

#include <QString>

class SqlExporter {
public:
    static QString exportSchema(const Schema &schema);
};

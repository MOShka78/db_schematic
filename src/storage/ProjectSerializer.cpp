#include "storage/ProjectSerializer.h"

#include <QFile>
#include <QJsonDocument>

bool ProjectSerializer::save(const QString &filePath, const Schema &schema, QString *errorMessage)
{
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorMessage) {
            *errorMessage = file.errorString();
        }
        return false;
    }

    const QJsonDocument document(schema.toJson());
    file.write(document.toJson(QJsonDocument::Indented));
    return true;
}

bool ProjectSerializer::load(const QString &filePath, Schema *schema, QString *errorMessage)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage) {
            *errorMessage = file.errorString();
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (errorMessage) {
            *errorMessage = parseError.errorString();
        }
        return false;
    }

    if (!document.isObject()) {
        if (errorMessage) {
            *errorMessage = "Project file root is not an object.";
        }
        return false;
    }

    *schema = Schema::fromJson(document.object());
    return true;
}

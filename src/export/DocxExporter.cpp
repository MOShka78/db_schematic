#include "export/DocxExporter.h"

#include <QByteArray>
#include <QFile>
#include <QList>
#include <QTextStream>

namespace {
class ZipStoreWriter {
public:
    bool open(const QString &filePath, QString *errorMessage)
    {
        m_file.setFileName(filePath);
        if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (errorMessage) {
                *errorMessage = m_file.errorString();
            }
            return false;
        }
        return true;
    }

    bool addFile(const QString &name, const QByteArray &data)
    {
        CentralEntry entry;
        entry.name = name.toUtf8();
        entry.crc32 = crc32(data);
        entry.uncompressedSize = data.size();
        entry.compressedSize = data.size();
        entry.localHeaderOffset = m_file.pos();

        write32(0x04034b50);
        write16(20);
        write16(0);
        write16(0);
        write16(0);
        write16(0);
        write32(entry.crc32);
        write32(entry.compressedSize);
        write32(entry.uncompressedSize);
        write16(entry.name.size());
        write16(0);
        m_file.write(entry.name);
        m_file.write(data);

        m_entries.push_back(entry);
        return m_file.error() == QFileDevice::NoError;
    }

    bool close(QString *errorMessage)
    {
        const quint32 centralDirectoryOffset = m_file.pos();
        for (const CentralEntry &entry : std::as_const(m_entries)) {
            write32(0x02014b50);
            write16(20);
            write16(20);
            write16(0);
            write16(0);
            write16(0);
            write16(0);
            write32(entry.crc32);
            write32(entry.compressedSize);
            write32(entry.uncompressedSize);
            write16(entry.name.size());
            write16(0);
            write16(0);
            write16(0);
            write16(0);
            write32(0);
            write32(entry.localHeaderOffset);
            m_file.write(entry.name);
        }

        const quint32 centralDirectorySize = m_file.pos() - centralDirectoryOffset;
        write32(0x06054b50);
        write16(0);
        write16(0);
        write16(m_entries.size());
        write16(m_entries.size());
        write32(centralDirectorySize);
        write32(centralDirectoryOffset);
        write16(0);

        const bool ok = m_file.flush();
        m_file.close();
        if (!ok && errorMessage) {
            *errorMessage = m_file.errorString();
        }
        return ok;
    }

private:
    struct CentralEntry {
        QByteArray name;
        quint32 crc32 = 0;
        quint32 compressedSize = 0;
        quint32 uncompressedSize = 0;
        quint32 localHeaderOffset = 0;
    };

    static quint32 crc32(const QByteArray &data)
    {
        quint32 crc = 0xffffffffu;
        for (const unsigned char ch : data) {
            crc ^= ch;
            for (int i = 0; i < 8; ++i) {
                const bool bit = crc & 1u;
                crc >>= 1u;
                if (bit) {
                    crc ^= 0xedb88320u;
                }
            }
        }
        return crc ^ 0xffffffffu;
    }

    void write16(quint16 value)
    {
        char bytes[2] = {
            static_cast<char>(value & 0xff),
            static_cast<char>((value >> 8) & 0xff),
        };
        m_file.write(bytes, sizeof(bytes));
    }

    void write32(quint32 value)
    {
        char bytes[4] = {
            static_cast<char>(value & 0xff),
            static_cast<char>((value >> 8) & 0xff),
            static_cast<char>((value >> 16) & 0xff),
            static_cast<char>((value >> 24) & 0xff),
        };
        m_file.write(bytes, sizeof(bytes));
    }

    QFile m_file;
    QList<CentralEntry> m_entries;
};

QString xmlEscape(QString value)
{
    value.replace('&', "&amp;");
    value.replace('<', "&lt;");
    value.replace('>', "&gt;");
    value.replace('"', "&quot;");
    value.replace('\'', "&apos;");
    return value;
}

QString docHeader()
{
    return QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<w:document xmlns:wpc=\"http://schemas.microsoft.com/office/word/2010/wordprocessingCanvas\" "
        "xmlns:mc=\"http://schemas.openxmlformats.org/markup-compatibility/2006\" "
        "xmlns:o=\"urn:schemas-microsoft-com:office:office\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" "
        "xmlns:m=\"http://schemas.openxmlformats.org/officeDocument/2006/math\" "
        "xmlns:v=\"urn:schemas-microsoft-com:vml\" "
        "xmlns:wp14=\"http://schemas.microsoft.com/office/word/2010/wordprocessingDrawing\" "
        "xmlns:wp=\"http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing\" "
        "xmlns:w10=\"urn:schemas-microsoft-com:office:word\" "
        "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" "
        "xmlns:w14=\"http://schemas.microsoft.com/office/word/2010/wordml\" "
        "xmlns:wpg=\"http://schemas.microsoft.com/office/word/2010/wordprocessingGroup\" "
        "xmlns:wpi=\"http://schemas.microsoft.com/office/word/2010/wordprocessingInk\" "
        "xmlns:wne=\"http://schemas.microsoft.com/office/word/2006/wordml\" "
        "xmlns:wps=\"http://schemas.microsoft.com/office/word/2010/wordprocessingShape\" "
        "mc:Ignorable=\"w14 wp14\">"
        "<w:body>");
}

QString paragraph(const QString &text, const QString &style = QString())
{
    QString styleXml;
    if (!style.isEmpty()) {
        styleXml = QString("<w:pPr><w:pStyle w:val=\"%1\"/></w:pPr>").arg(style);
    }
    return QString("<w:p>%1<w:r><w:t xml:space=\"preserve\">%2</w:t></w:r></w:p>")
        .arg(styleXml, xmlEscape(text));
}

QByteArray buildDocumentXml(const Schema &schema)
{
    QString xml = docHeader();
    xml += paragraph("Database schema: " + schema.name, "Heading1");

    for (const Table &table : schema.tables) {
        xml += paragraph("Table: " + table.name, "Heading2");

        if (table.columns.isEmpty()) {
            xml += paragraph("No columns defined.");
            continue;
        }

        for (const Column &column : table.columns) {
            QStringList parts;
            parts << column.name << "(" + column.type + ")";
            if (column.primaryKey) {
                parts << "PK";
            }
            if (!column.nullable) {
                parts << "NOT NULL";
            }
            if (column.unique) {
                parts << "UNIQUE";
            }
            if (!column.defaultValue.trimmed().isEmpty()) {
                parts << "DEFAULT " + column.defaultValue.trimmed();
            }
            xml += paragraph(" - " + parts.join(", "));
        }

        const QList<Relationship> outgoing = [&schema, &table]() {
            QList<Relationship> list;
            for (const Relationship &relationship : schema.relationships) {
                if (relationship.fromTableId == table.id) {
                    list.push_back(relationship);
                }
            }
            return list;
        }();

        if (!outgoing.isEmpty()) {
            xml += paragraph("Relationships", "Heading3");
            for (const Relationship &relationship : outgoing) {
                const Column *fromColumn = schema.findColumn(relationship.fromTableId, relationship.fromColumnId);
                const Table *toTable = schema.findTable(relationship.toTableId);
                const Column *toColumn = schema.findColumn(relationship.toTableId, relationship.toColumnId);
                if (!fromColumn || !toTable || !toColumn) {
                    continue;
                }
                xml += paragraph(QString(" - %1.%2 -> %3.%4 [UPDATE %5, DELETE %6]")
                                     .arg(table.name,
                                          fromColumn->name,
                                          toTable->name,
                                          toColumn->name,
                                          relationship.onUpdateAction,
                                          relationship.onDeleteAction));
            }
        }
    }

    xml += "<w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/><w:pgMar w:top=\"1440\" w:right=\"1440\" w:bottom=\"1440\" w:left=\"1440\"/></w:sectPr>";
    xml += "</w:body></w:document>";
    return xml.toUtf8();
}
}

bool DocxExporter::exportSchema(const Schema &schema, const QString &filePath, QString *errorMessage)
{
    ZipStoreWriter writer;
    if (!writer.open(filePath, errorMessage)) {
        return false;
    }

    const QByteArray contentTypes =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/word/document.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
        "<Override PartName=\"/word/styles.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
        "</Types>";

    const QByteArray rootRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" "
        "Target=\"word/document.xml\"/>"
        "</Relationships>";

    const QByteArray documentRels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" "
        "Target=\"styles.xml\"/>"
        "</Relationships>";

    const QByteArray styles =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
        "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\">"
        "<w:name w:val=\"Normal\"/></w:style>"
        "<w:style w:type=\"paragraph\" w:styleId=\"Heading1\">"
        "<w:name w:val=\"heading 1\"/><w:basedOn w:val=\"Normal\"/><w:qFormat/>"
        "<w:rPr><w:b/><w:sz w:val=\"32\"/></w:rPr></w:style>"
        "<w:style w:type=\"paragraph\" w:styleId=\"Heading2\">"
        "<w:name w:val=\"heading 2\"/><w:basedOn w:val=\"Normal\"/><w:qFormat/>"
        "<w:rPr><w:b/><w:sz w:val=\"26\"/></w:rPr></w:style>"
        "<w:style w:type=\"paragraph\" w:styleId=\"Heading3\">"
        "<w:name w:val=\"heading 3\"/><w:basedOn w:val=\"Normal\"/><w:qFormat/>"
        "<w:rPr><w:b/><w:sz w:val=\"22\"/></w:rPr></w:style>"
        "</w:styles>";

    const bool ok = writer.addFile("[Content_Types].xml", contentTypes)
        && writer.addFile("_rels/.rels", rootRels)
        && writer.addFile("word/document.xml", buildDocumentXml(schema))
        && writer.addFile("word/_rels/document.xml.rels", documentRels)
        && writer.addFile("word/styles.xml", styles)
        && writer.close(errorMessage);

    if (!ok && errorMessage && errorMessage->isEmpty()) {
        *errorMessage = "Failed to write DOCX package.";
    }

    return ok;
}

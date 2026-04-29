#include "ui/MainWindow.h"

#include "export/DocxExporter.h"
#include "export/SqlExporter.h"
#include "storage/ProjectSerializer.h"
#include "ui/SchemaScene.h"

#include <algorithm>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGraphicsView>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QToolBar>
#include <QVBoxLayout>

namespace {
QStringList defaultTypeOptions()
{
    return {"integer", "bigint", "varchar(255)", "text", "boolean", "date", "timestamp", "numeric(10,2)", "uuid"};
}

QStringList validateSchema(const Schema &schema)
{
    QStringList issues;

    for (const Table &table : schema.tables) {
        bool hasPrimaryKey = false;
        QStringList seenColumns;
        bool hasDuplicateColumns = false;

        if (table.columns.isEmpty()) {
            issues << QString("Table '%1' has no columns.").arg(table.name);
        }

        for (const Column &column : table.columns) {
            if (column.primaryKey) {
                hasPrimaryKey = true;
            }

            const QString normalizedName = column.name.trimmed().toLower();
            if (seenColumns.contains(normalizedName)) {
                hasDuplicateColumns = true;
            } else {
                seenColumns << normalizedName;
            }
        }

        if (!hasPrimaryKey) {
            issues << QString("Table '%1' has no primary key.").arg(table.name);
        }
        if (hasDuplicateColumns) {
            issues << QString("Table '%1' has duplicate column names.").arg(table.name);
        }
    }

    for (const Relationship &relationship : schema.relationships) {
        const Table *fromTable = schema.findTable(relationship.fromTableId);
        const Table *toTable = schema.findTable(relationship.toTableId);
        const Column *fromColumn = schema.findColumn(relationship.fromTableId, relationship.fromColumnId);
        const Column *toColumn = schema.findColumn(relationship.toTableId, relationship.toColumnId);
        if (!fromTable || !toTable || !fromColumn || !toColumn) {
            issues << "A relationship references a missing table or column.";
            continue;
        }

        if (fromColumn->type.trimmed().toLower() != toColumn->type.trimmed().toLower()) {
            issues << QString("Relationship %1.%2 -> %3.%4 uses different data types.")
                          .arg(fromTable->name, fromColumn->name, toTable->name, toColumn->name);
        }
    }

    if (schema.tables.isEmpty()) {
        issues << "Schema is empty. Add your first table to start designing.";
    }

    return issues;
}

class PostgresImportDialog final : public QDialog {
public:
    explicit PostgresImportDialog(QWidget *parent = nullptr)
        : QDialog(parent)
    {
        setWindowTitle("Import from PostgreSQL");

        auto *layout = new QFormLayout(this);

        m_host = new QLineEdit("localhost", this);
        m_port = new QSpinBox(this);
        m_port->setRange(1, 65535);
        m_port->setValue(5432);
        m_database = new QLineEdit(this);
        m_schema = new QLineEdit("public", this);
        m_user = new QLineEdit(this);
        m_password = new QLineEdit(this);
        m_password->setEchoMode(QLineEdit::Password);

        layout->addRow("Host", m_host);
        layout->addRow("Port", m_port);
        layout->addRow("Database", m_database);
        layout->addRow("Schema", m_schema);
        layout->addRow("User", m_user);
        layout->addRow("Password", m_password);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addRow(buttons);
    }

    PostgresImporter::ConnectionOptions options() const
    {
        PostgresImporter::ConnectionOptions options;
        options.host = m_host->text().trimmed();
        options.port = m_port->value();
        options.databaseName = m_database->text().trimmed();
        options.schemaName = m_schema->text().trimmed();
        options.userName = m_user->text().trimmed();
        options.password = m_password->text();
        return options;
    }

private:
    QLineEdit *m_host = nullptr;
    QSpinBox *m_port = nullptr;
    QLineEdit *m_database = nullptr;
    QLineEdit *m_schema = nullptr;
    QLineEdit *m_user = nullptr;
    QLineEdit *m_password = nullptr;
};
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    m_schema.name = "Untitled";
    buildUi();
    buildMenus();
    setStyleSheet(
        "QMainWindow { background: #f4f7fb; }"
        "QGroupBox { border: 1px solid #d8e1ec; border-radius: 10px; margin-top: 10px; padding-top: 10px; background: white; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: #1f2937; font-weight: 600; }"
        "QLineEdit, QComboBox, QSpinBox, QListWidget, QTableWidget, QPlainTextEdit {"
        " border: 1px solid #d5ddea; border-radius: 8px; background: white; padding: 6px; }"
        "QPushButton { background: #2563eb; color: white; border: none; border-radius: 8px; padding: 8px 12px; font-weight: 600; }"
        "QPushButton:hover { background: #1d4ed8; }"
        "QPushButton:pressed { background: #1e40af; }"
        "QLabel { color: #334155; font-weight: 600; }"
        "QToolBar { background: white; border-bottom: 1px solid #d8e1ec; spacing: 6px; padding: 6px; }"
        "QDockWidget::title { background: #eff4fb; padding: 8px; border-bottom: 1px solid #d8e1ec; }");
    refreshScene();
    statusBar()->showMessage("Ready");
    setWindowTitle("DB Schematic[*]");
    resize(1440, 900);
}

void MainWindow::buildUi()
{
    auto *splitter = new QSplitter(this);
    setCentralWidget(splitter);

    auto *leftPanel = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(12, 12, 12, 12);
    leftLayout->setSpacing(10);

    leftLayout->addWidget(new QLabel("Tables", leftPanel));
    m_tableFilterEdit = new QLineEdit(leftPanel);
    m_tableFilterEdit->setPlaceholderText("Search tables...");
    leftLayout->addWidget(m_tableFilterEdit);
    m_tableList = new QListWidget(leftPanel);
    leftLayout->addWidget(m_tableList);

    auto *tableButtons = new QWidget(leftPanel);
    auto *tableButtonsLayout = new QHBoxLayout(tableButtons);
    auto *addTableButton = new QPushButton("Add table", tableButtons);
    auto *removeTableButton = new QPushButton("Remove table", tableButtons);
    tableButtonsLayout->addWidget(addTableButton);
    tableButtonsLayout->addWidget(removeTableButton);
    leftLayout->addWidget(tableButtons);

    leftLayout->addWidget(new QLabel("Relationships", leftPanel));
    m_relationshipList = new QListWidget(leftPanel);
    leftLayout->addWidget(m_relationshipList);

    auto *relationButtons = new QWidget(leftPanel);
    auto *relationButtonsLayout = new QHBoxLayout(relationButtons);
    auto *addRelationButton = new QPushButton("Add relation", relationButtons);
    auto *removeRelationButton = new QPushButton("Remove relation", relationButtons);
    relationButtonsLayout->addWidget(addRelationButton);
    relationButtonsLayout->addWidget(removeRelationButton);
    leftLayout->addWidget(relationButtons);

    leftLayout->addWidget(new QLabel("Problems", leftPanel));
    m_problemsList = new QListWidget(leftPanel);
    m_problemsList->setAlternatingRowColors(true);
    leftLayout->addWidget(m_problemsList);

    m_scene = new SchemaScene(this);
    m_view = new QGraphicsView(m_scene, splitter);
    m_view->setRenderHint(QPainter::Antialiasing, true);
    m_view->setDragMode(QGraphicsView::RubberBandDrag);

    auto *inspectorDock = new QDockWidget("Inspector", this);
    inspectorDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    addDockWidget(Qt::RightDockWidgetArea, inspectorDock);
    buildInspector();
    inspectorDock->setWidget(findChild<QWidget *>("inspectorRoot"));

    splitter->addWidget(leftPanel);
    splitter->addWidget(m_view);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);

    connect(addTableButton, &QPushButton::clicked, this, &MainWindow::createTable);
    connect(removeTableButton, &QPushButton::clicked, this, &MainWindow::removeSelectedTable);
    connect(addRelationButton, &QPushButton::clicked, this, &MainWindow::createRelationship);
    connect(removeRelationButton, &QPushButton::clicked, this, &MainWindow::removeSelectedRelationship);
    connect(m_tableList, &QListWidget::currentRowChanged, this, &MainWindow::onTableSelectionChanged);
    connect(m_columnsTable, &QTableWidget::currentCellChanged, this, [this](int, int, int, int) { onColumnSelectionChanged(); });
    connect(m_scene, &SchemaScene::tableSelected, this, &MainWindow::onSceneTableSelected);
    connect(m_scene, &SchemaScene::tableMoved, this, &MainWindow::onTableMoved);
    connect(m_tableFilterEdit, &QLineEdit::textChanged, this, [this](const QString &) { refreshTableList(); });
    connect(m_problemsList, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        if (!item) {
            return;
        }
        const QString tableId = item->data(Qt::UserRole).toString();
        if (!tableId.isEmpty()) {
            setCurrentTable(tableId);
            selectTableInSidebar(tableId);
        }
    });
}

void MainWindow::buildMenus()
{
    auto *fileMenu = menuBar()->addMenu("&File");
    auto *schemaMenu = menuBar()->addMenu("&Schema");
    auto *importMenu = menuBar()->addMenu("&Import");
    auto *exportMenu = menuBar()->addMenu("&Export");

    auto *toolbar = addToolBar("Main");
    toolbar->setMovable(false);

    auto *newTableAction = new QAction("New table", this);
    auto *saveAction = new QAction("Save project", this);
    auto *loadAction = new QAction("Open project", this);
    auto *importPgAction = new QAction("Import PostgreSQL", this);
    auto *exportSqlAction = new QAction("Export SQL", this);
    auto *exportDocxAction = new QAction("Export DOCX", this);

    connect(newTableAction, &QAction::triggered, this, &MainWindow::createTable);
    connect(saveAction, &QAction::triggered, this, &MainWindow::saveProject);
    connect(loadAction, &QAction::triggered, this, &MainWindow::loadProject);
    connect(importPgAction, &QAction::triggered, this, &MainWindow::importFromPostgres);
    connect(exportSqlAction, &QAction::triggered, this, &MainWindow::exportSql);
    connect(exportDocxAction, &QAction::triggered, this, &MainWindow::exportDocx);

    fileMenu->addAction(loadAction);
    fileMenu->addAction(saveAction);
    schemaMenu->addAction(newTableAction);
    importMenu->addAction(importPgAction);
    exportMenu->addAction(exportSqlAction);
    exportMenu->addAction(exportDocxAction);

    toolbar->addAction(newTableAction);
    toolbar->addAction(importPgAction);
    toolbar->addAction(exportSqlAction);
    toolbar->addAction(exportDocxAction);
    toolbar->addAction(saveAction);
}

void MainWindow::buildInspector()
{
    auto *root = new QWidget(this);
    root->setObjectName("inspectorRoot");
    auto *layout = new QVBoxLayout(root);

    auto *tableGroup = new QGroupBox("Table", root);
    auto *tableLayout = new QFormLayout(tableGroup);
    m_tableNameEdit = new QLineEdit(tableGroup);
    tableLayout->addRow("Name", m_tableNameEdit);
    auto *applyTableButton = new QPushButton("Apply table", tableGroup);
    tableLayout->addRow(applyTableButton);
    layout->addWidget(tableGroup);

    auto *columnsGroup = new QGroupBox("Columns", root);
    auto *columnsLayout = new QVBoxLayout(columnsGroup);
    m_columnsTable = new QTableWidget(0, 4, columnsGroup);
    m_columnsTable->setHorizontalHeaderLabels({"Name", "Type", "Null", "PK"});
    m_columnsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_columnsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    columnsLayout->addWidget(m_columnsTable);

    auto *columnForm = new QFormLayout();
    m_columnNameEdit = new QLineEdit(columnsGroup);
    m_columnTypeCombo = new QComboBox(columnsGroup);
    m_columnTypeCombo->setEditable(true);
    m_columnTypeCombo->addItems(defaultTypeOptions());
    m_nullableCheck = new QCheckBox("Nullable", columnsGroup);
    m_primaryKeyCheck = new QCheckBox("Primary key", columnsGroup);
    m_uniqueCheck = new QCheckBox("Unique", columnsGroup);
    m_defaultValueEdit = new QLineEdit(columnsGroup);
    columnForm->addRow("Name", m_columnNameEdit);
    columnForm->addRow("Type", m_columnTypeCombo);
    columnForm->addRow("", m_nullableCheck);
    columnForm->addRow("", m_primaryKeyCheck);
    columnForm->addRow("", m_uniqueCheck);
    columnForm->addRow("Default", m_defaultValueEdit);
    columnsLayout->addLayout(columnForm);

    auto *columnButtons = new QWidget(columnsGroup);
    auto *columnButtonsLayout = new QHBoxLayout(columnButtons);
    auto *addColumnButton = new QPushButton("Add column", columnButtons);
    auto *removeColumnButton = new QPushButton("Remove column", columnButtons);
    auto *applyColumnButton = new QPushButton("Apply column", columnButtons);
    columnButtonsLayout->addWidget(addColumnButton);
    columnButtonsLayout->addWidget(removeColumnButton);
    columnButtonsLayout->addWidget(applyColumnButton);
    columnsLayout->addWidget(columnButtons);
    layout->addWidget(columnsGroup);

    auto *sqlGroup = new QGroupBox("SQL preview", root);
    auto *sqlLayout = new QVBoxLayout(sqlGroup);
    m_sqlPreview = new QPlainTextEdit(sqlGroup);
    m_sqlPreview->setReadOnly(true);
    sqlLayout->addWidget(m_sqlPreview);
    layout->addWidget(sqlGroup, 1);

    connect(addColumnButton, &QPushButton::clicked, this, &MainWindow::addColumn);
    connect(removeColumnButton, &QPushButton::clicked, this, &MainWindow::removeSelectedColumn);
    connect(applyColumnButton, &QPushButton::clicked, this, &MainWindow::applyColumnEdits);
    connect(applyTableButton, &QPushButton::clicked, this, &MainWindow::applyTableEdits);
}

void MainWindow::refreshScene()
{
    refreshTableList();
    refreshRelationshipList();
    refreshColumnTable();
    refreshProblemsList();
    m_scene->setSchema(m_schema);
    m_sqlPreview->setPlainText(SqlExporter::exportSchema(m_schema));
}

void MainWindow::refreshTableList()
{
    m_tableList->clear();
    const QString filter = m_tableFilterEdit ? m_tableFilterEdit->text().trimmed().toLower() : QString();
    for (const Table &table : m_schema.tables) {
        if (!filter.isEmpty() && !table.name.toLower().contains(filter)) {
            continue;
        }
        auto *item = new QListWidgetItem(table.name, m_tableList);
        item->setData(Qt::UserRole, table.id);
    }

    selectTableInSidebar(m_currentTableId);
}

void MainWindow::refreshRelationshipList()
{
    m_relationshipList->clear();
    for (const Relationship &relationship : m_schema.relationships) {
        const Table *fromTable = m_schema.findTable(relationship.fromTableId);
        const Table *toTable = m_schema.findTable(relationship.toTableId);
        const Column *fromColumn = m_schema.findColumn(relationship.fromTableId, relationship.fromColumnId);
        const Column *toColumn = m_schema.findColumn(relationship.toTableId, relationship.toColumnId);
        QString caption = relationship.name;
        if (caption.trimmed().isEmpty() && fromTable && toTable && fromColumn && toColumn) {
            caption = QString("%1.%2 -> %3.%4").arg(fromTable->name, fromColumn->name, toTable->name, toColumn->name);
        }
        auto *item = new QListWidgetItem(caption, m_relationshipList);
        item->setData(Qt::UserRole, relationship.id);
    }
}

void MainWindow::refreshColumnTable()
{
    m_columnsTable->setRowCount(0);
    Table *table = currentTable();
    if (!table) {
        m_tableNameEdit->clear();
        m_currentColumnId.clear();
        m_columnNameEdit->clear();
        m_defaultValueEdit->clear();
        return;
    }

    m_tableNameEdit->setText(table->name);
    m_columnsTable->setRowCount(table->columns.size());

    for (int row = 0; row < table->columns.size(); ++row) {
        const Column &column = table->columns.at(row);
        auto *nameItem = new QTableWidgetItem(column.name);
        nameItem->setData(Qt::UserRole, column.id);
        m_columnsTable->setItem(row, 0, nameItem);
        m_columnsTable->setItem(row, 1, new QTableWidgetItem(column.type));
        m_columnsTable->setItem(row, 2, new QTableWidgetItem(column.nullable ? "YES" : "NO"));
        m_columnsTable->setItem(row, 3, new QTableWidgetItem(column.primaryKey ? "YES" : "NO"));
    }
}

void MainWindow::refreshProblemsList()
{
    if (!m_problemsList) {
        return;
    }

    m_problemsList->clear();
    const QStringList issues = validateSchema(m_schema);
    if (issues.isEmpty()) {
        auto *item = new QListWidgetItem("No structural problems found.", m_problemsList);
        item->setForeground(QBrush(QColor(22, 163, 74)));
        return;
    }

    for (const QString &issue : issues) {
        auto *item = new QListWidgetItem(issue, m_problemsList);
        item->setForeground(QBrush(QColor(180, 83, 9)));
        for (const Table &table : m_schema.tables) {
            if (issue.contains("'" + table.name + "'")) {
                item->setData(Qt::UserRole, table.id);
                break;
            }
        }
    }
}

void MainWindow::setCurrentTable(const QString &tableId)
{
    m_currentTableId = tableId;
    m_currentColumnId.clear();
    refreshColumnTable();
}

Table *MainWindow::currentTable()
{
    return m_schema.findTable(m_currentTableId);
}

Column *MainWindow::currentColumn()
{
    return m_schema.findColumn(m_currentTableId, m_currentColumnId);
}

void MainWindow::markWindowModified(bool modified)
{
    setWindowModified(modified);
}

QString MainWindow::generateId(const QString &prefix) const
{
    return prefix + "-" + QString::number(QRandomGenerator::global()->generate64(), 16);
}

QString MainWindow::selectedRelationshipId() const
{
    QListWidgetItem *item = m_relationshipList->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void MainWindow::selectTableInSidebar(const QString &tableId)
{
    if (tableId.isEmpty()) {
        return;
    }

    for (int i = 0; i < m_tableList->count(); ++i) {
        QListWidgetItem *item = m_tableList->item(i);
        if (item->data(Qt::UserRole).toString() == tableId) {
            m_tableList->setCurrentItem(item);
            m_tableList->scrollToItem(item);
            break;
        }
    }
}

void MainWindow::createTable()
{
    bool accepted = false;
    const QString name = QInputDialog::getText(this, "Create table", "Table name", QLineEdit::Normal, "new_table", &accepted).trimmed();
    if (!accepted || name.isEmpty()) {
        return;
    }

    Table table;
    table.id = generateId("table");
    table.name = name;
    table.position = QPointF(m_schema.tables.size() * 40.0, m_schema.tables.size() * 30.0);
    table.columns.push_back(Column{generateId("column"), "id", "bigint", false, true, true, ""});
    m_schema.upsertTable(table);
    setCurrentTable(table.id);
    refreshScene();
    markWindowModified();
}

void MainWindow::removeSelectedTable()
{
    if (m_currentTableId.isEmpty()) {
        return;
    }
    m_schema.removeTable(m_currentTableId);
    m_currentTableId.clear();
    m_currentColumnId.clear();
    refreshScene();
    markWindowModified();
}

void MainWindow::addColumn()
{
    Table *table = currentTable();
    if (!table) {
        QMessageBox::information(this, "No table selected", "Select a table before adding a column.");
        return;
    }

    Column column;
    column.id = generateId("column");
    column.name = QString("column_%1").arg(table->columns.size() + 1);
    column.type = "varchar(255)";
    table->columns.push_back(column);
    m_currentColumnId = column.id;
    refreshScene();
    markWindowModified();
}

void MainWindow::removeSelectedColumn()
{
    Table *table = currentTable();
    if (!table || m_currentColumnId.isEmpty()) {
        return;
    }

    table->columns.erase(std::remove_if(table->columns.begin(), table->columns.end(), [&](const Column &column) {
                            return column.id == m_currentColumnId;
                        }),
                        table->columns.end());

    m_schema.relationships.erase(std::remove_if(m_schema.relationships.begin(), m_schema.relationships.end(), [&](const Relationship &relationship) {
                                     return relationship.fromColumnId == m_currentColumnId || relationship.toColumnId == m_currentColumnId;
                                 }),
                                 m_schema.relationships.end());

    m_currentColumnId.clear();
    refreshScene();
    markWindowModified();
}

void MainWindow::createRelationship()
{
    if (m_schema.tables.size() < 2) {
        QMessageBox::information(this, "Not enough tables", "Create at least two tables before adding relationships.");
        return;
    }

    QStringList choices;
    QList<QPair<QString, QString>> mapping;
    for (const Table &fromTable : m_schema.tables) {
        for (const Column &fromColumn : fromTable.columns) {
            for (const Table &toTable : m_schema.tables) {
                if (fromTable.id == toTable.id) {
                    continue;
                }
                for (const Column &toColumn : toTable.columns) {
                    const QString label = QString("%1.%2 -> %3.%4")
                                              .arg(fromTable.name, fromColumn.name, toTable.name, toColumn.name);
                    choices << label;
                    mapping.push_back({fromTable.id + "|" + fromColumn.id, toTable.id + "|" + toColumn.id});
                }
            }
        }
    }

    bool accepted = false;
    const QString selected = QInputDialog::getItem(this, "Create relationship", "Foreign key", choices, 0, false, &accepted);
    if (!accepted || selected.isEmpty()) {
        return;
    }

    const int index = choices.indexOf(selected);
    if (index < 0) {
        return;
    }

    const QStringList fromParts = mapping.at(index).first.split('|');
    const QStringList toParts = mapping.at(index).second.split('|');
    if (fromParts.size() != 2 || toParts.size() != 2) {
        return;
    }

    Relationship relationship;
    relationship.id = generateId("rel");
    relationship.fromTableId = fromParts.at(0);
    relationship.fromColumnId = fromParts.at(1);
    relationship.toTableId = toParts.at(0);
    relationship.toColumnId = toParts.at(1);
    relationship.name = "fk_" + QString::number(m_schema.relationships.size() + 1);
    relationship.onDeleteAction = "NO ACTION";
    relationship.onUpdateAction = "NO ACTION";
    m_schema.upsertRelationship(relationship);
    refreshScene();
    markWindowModified();
}

void MainWindow::removeSelectedRelationship()
{
    const QString relationshipId = selectedRelationshipId();
    if (relationshipId.isEmpty()) {
        return;
    }
    m_schema.removeRelationship(relationshipId);
    refreshScene();
    markWindowModified();
}

void MainWindow::saveProject()
{
    QString path = m_currentProjectPath;
    if (path.isEmpty()) {
        path = QFileDialog::getSaveFileName(this, "Save project", QString(), "DB schematic (*.json)");
    }
    if (path.isEmpty()) {
        return;
    }

    QString error;
    if (!ProjectSerializer::save(path, m_schema, &error)) {
        QMessageBox::critical(this, "Save failed", error);
        return;
    }

    m_currentProjectPath = path;
    statusBar()->showMessage("Project saved", 3000);
    markWindowModified(false);
}

void MainWindow::loadProject()
{
    const QString path = QFileDialog::getOpenFileName(this, "Open project", QString(), "DB schematic (*.json)");
    if (path.isEmpty()) {
        return;
    }

    QString error;
    Schema loaded;
    if (!ProjectSerializer::load(path, &loaded, &error)) {
        QMessageBox::critical(this, "Open failed", error);
        return;
    }

    m_schema = loaded;
    m_currentProjectPath = path;
    if (!m_schema.tables.isEmpty()) {
        setCurrentTable(m_schema.tables.first().id);
    }
    refreshScene();
    statusBar()->showMessage("Project loaded", 3000);
    markWindowModified(false);
}

void MainWindow::importFromPostgres()
{
    PostgresImportDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    QString error;
    Schema imported;
    if (!PostgresImporter::importSchema(dialog.options(), &imported, &error)) {
        QMessageBox::critical(this, "Import failed", error);
        return;
    }

    m_schema = imported;
    if (!m_schema.tables.isEmpty()) {
        setCurrentTable(m_schema.tables.first().id);
    }
    refreshScene();
    statusBar()->showMessage("Schema imported from PostgreSQL", 5000);
    markWindowModified();
}

void MainWindow::exportSql()
{
    const QString path = QFileDialog::getSaveFileName(this, "Export SQL", QString(), "SQL files (*.sql)");
    if (path.isEmpty()) {
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::critical(this, "Export failed", file.errorString());
        return;
    }
    file.write(SqlExporter::exportSchema(m_schema).toUtf8());
    statusBar()->showMessage("SQL exported", 3000);
}

void MainWindow::exportDocx()
{
    const QString path = QFileDialog::getSaveFileName(this, "Export DOCX", QString(), "Word document (*.docx)");
    if (path.isEmpty()) {
        return;
    }

    QString error;
    if (!DocxExporter::exportSchema(m_schema, path, &error)) {
        QMessageBox::critical(this, "Export failed", error);
        return;
    }

    statusBar()->showMessage("DOCX exported", 3000);
}

void MainWindow::onSceneTableSelected(const QString &tableId)
{
    setCurrentTable(tableId);
    refreshTableList();
    refreshColumnTable();
}

void MainWindow::onTableMoved(const QString &tableId, const QPointF &position)
{
    if (Table *table = m_schema.findTable(tableId)) {
        table->position = position;
        markWindowModified();
    }
}

void MainWindow::onTableSelectionChanged()
{
    QListWidgetItem *item = m_tableList->currentItem();
    setCurrentTable(item ? item->data(Qt::UserRole).toString() : QString());
}

void MainWindow::onColumnSelectionChanged()
{
    Table *table = currentTable();
    if (!table) {
        return;
    }

    const int row = m_columnsTable->currentRow();
    if (row < 0 || row >= table->columns.size()) {
        return;
    }

    const Column &column = table->columns.at(row);
    m_currentColumnId = column.id;
    m_columnNameEdit->setText(column.name);
    m_columnTypeCombo->setCurrentText(column.type);
    m_nullableCheck->setChecked(column.nullable);
    m_primaryKeyCheck->setChecked(column.primaryKey);
    m_uniqueCheck->setChecked(column.unique);
    m_defaultValueEdit->setText(column.defaultValue);
}

void MainWindow::applyTableEdits()
{
    Table *table = currentTable();
    if (!table) {
        return;
    }
    table->name = m_tableNameEdit->text().trimmed();
    refreshScene();
    markWindowModified();
}

void MainWindow::applyColumnEdits()
{
    Column *column = currentColumn();
    if (!column) {
        return;
    }

    column->name = m_columnNameEdit->text().trimmed();
    column->type = m_columnTypeCombo->currentText().trimmed();
    column->nullable = m_nullableCheck->isChecked();
    column->primaryKey = m_primaryKeyCheck->isChecked();
    column->unique = m_uniqueCheck->isChecked();
    column->defaultValue = m_defaultValueEdit->text().trimmed();
    refreshScene();
    markWindowModified();
}

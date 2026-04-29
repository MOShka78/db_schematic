#pragma once

#include "import/PostgresImporter.h"
#include "model/Schema.h"

#include <QMainWindow>

class QCheckBox;
class QComboBox;
class QGraphicsView;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QSpinBox;
class QTableWidget;
class SchemaScene;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void createTable();
    void removeSelectedTable();
    void addColumn();
    void removeSelectedColumn();
    void createRelationship();
    void removeSelectedRelationship();
    void saveProject();
    void loadProject();
    void importFromPostgres();
    void exportSql();
    void exportDocx();
    void onSceneTableSelected(const QString &tableId);
    void onTableMoved(const QString &tableId, const QPointF &position);
    void onTableSelectionChanged();
    void onColumnSelectionChanged();
    void applyTableEdits();
    void applyColumnEdits();

private:
    void buildUi();
    void buildMenus();
    void buildInspector();
    void refreshScene();
    void refreshTableList();
    void refreshRelationshipList();
    void refreshColumnTable();
    void refreshProblemsList();
    void setCurrentTable(const QString &tableId);
    Table *currentTable();
    Column *currentColumn();
    void markWindowModified(bool modified = true);
    QString generateId(const QString &prefix) const;
    QString selectedRelationshipId() const;
    void selectTableInSidebar(const QString &tableId);

    Schema m_schema;
    QString m_currentProjectPath;
    QString m_currentTableId;
    QString m_currentColumnId;

    SchemaScene *m_scene = nullptr;
    QGraphicsView *m_view = nullptr;
    QLineEdit *m_tableFilterEdit = nullptr;
    QListWidget *m_tableList = nullptr;
    QListWidget *m_relationshipList = nullptr;
    QListWidget *m_problemsList = nullptr;
    QLineEdit *m_tableNameEdit = nullptr;
    QTableWidget *m_columnsTable = nullptr;
    QLineEdit *m_columnNameEdit = nullptr;
    QComboBox *m_columnTypeCombo = nullptr;
    QCheckBox *m_nullableCheck = nullptr;
    QCheckBox *m_primaryKeyCheck = nullptr;
    QCheckBox *m_uniqueCheck = nullptr;
    QLineEdit *m_defaultValueEdit = nullptr;
    QPlainTextEdit *m_sqlPreview = nullptr;
};

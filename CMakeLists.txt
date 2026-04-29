cmake_minimum_required(VERSION 3.21)

project(DbSchematic VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Sql)

qt_standard_project_setup()

qt_add_executable(db_schematic
    src/main.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/ui/SchemaScene.h
    src/ui/SchemaScene.cpp
    src/model/Schema.h
    src/model/Schema.cpp
    src/import/PostgresImporter.h
    src/import/PostgresImporter.cpp
    src/export/SqlExporter.h
    src/export/SqlExporter.cpp
    src/export/DocxExporter.h
    src/export/DocxExporter.cpp
    src/storage/ProjectSerializer.h
    src/storage/ProjectSerializer.cpp
)

target_include_directories(db_schematic PRIVATE src)

target_link_libraries(db_schematic
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Sql
)

install(TARGETS db_schematic
    RUNTIME DESTINATION bin
)

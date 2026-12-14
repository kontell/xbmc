set(SOURCES TestDatabaseTransactions.cpp
            TestLibraryIds.cpp
            TestMysqlDataset.cpp
            TestSqliteDatabase.cpp
            TestVPrepare.cpp)

core_add_test_library(utils_db_test)

# Test of the user data folder, see README.md
QT = core testlib
CONFIG += testcase console
CONFIG -= app_bundle
TARGET = tst_userdata
INCLUDEPATH += ../../mainApp
SOURCES += tst_userdata.cpp ../../mainApp/userdatafolder.cpp
HEADERS += ../../mainApp/userdatafolder.h

QT += core gui widgets sql printsupport serialport charts
CONFIG += c++17

SOURCES += \
    employe.cpp \
    main.cpp \
    smartweather.cpp \
    alerte.cpp \
    predictiongel.cpp \
    statsview.cpp \
    logindialog.cpp \
    connection.cpp \
    modulealerteswidget.cpp \
    qrcodegen.cpp \
    arduino.cpp \
    stationmeteo.cpp \
    modulearduinowidget.cpp \
    equipement.cpp \
    equipementwindow.cpp \
    terrain.cpp \
    terrainwidget.cpp \
    ventpluiewidget.cpp

HEADERS += \
    employe.h \
    smartweather.h \
    alerte.h \
    predictiongel.h \
    statsview.h \
    logindialog.h \
    connection.h \
    modulealerteswidget.h \
    qrcodegen.hpp \
    arduino.h \
    stationmeteo.h \
    modulearduinowidget.h \
    equipement.h \
    equipementwindow.h \
    terrain.h \
    terrainwidget.h \
    ventpluiewidget.h \
    uicommun.h

FORMS += \
    smartweather.ui \
    logindialog.ui \
    modulealerteswidget.ui

RESOURCES += \
    resources.qrc

DISTFILES += \
    gitignore \
    style.qss \
    schema_employe.sql \
    schema_equipement.sql \
    schema_terrain.sql \
    donnees_demo.sql

qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

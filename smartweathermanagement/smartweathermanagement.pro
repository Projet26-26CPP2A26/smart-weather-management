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
    ventpluiewidget.cpp \
    releveswidget.cpp \
    attestationdialog.cpp \
    maintenance_window.cpp \
    stationswidget.cpp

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
    releveswidget.h \
    attestationdialog.h \
    maintenance_window.h \
    intervention_dialog.h \
    predictive_dialog.h \
    santestation.h \
    stationswidget.h \
    uicommun.h

FORMS += \
    smartweather.ui \
    logindialog.ui \
    modulealerteswidget.ui \
    maintenance_window.ui \
    intervention_dialog.ui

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

QT       += core gui sql serialport


greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11 release precompile_header
#TARGET = iNanoPlusPer_V1.5.7.2 #before swaping
#TARGET = iNanoPlusPer_V1.5.7.2.0 #before the bug fixing
#TARGET = iNanoPlusPer_V1.5.7.2.2 #after fixing bug
#TARGET = iNanoPlusPer_V1.5.7.2.3 #before swaping
#TARGET = iNanoPlusPer_V1.5.7.2.5
#TARGET = iNanoPlusPer_V1.5.7.2.6 BEFORE swaping the base addres of stepper motor
#TARGET = iNanoPlusPer_V1.5.7.2.6
#TARGET = iNanoPlusPer_V1.5.7.2.7
#TARGET = iNanoPlusPer_V1.5.7.2.8    #modified by abhi and 12/08/2025
#TARGET = iNanoPlusPer_V1.5.7.2.11
#TARGET = iNanoPlusPer_V1.5.7.2.12
#TARGET = iNanoPlusPer_V1.5.7.2.13
#TARGET = iNanoPlusPer_V1.5.7.2.14   #changed for new sensor
#TARGET = iNanoPlusPer_V1.5.7.2.16   #chnaged for motor reverse control (line 7122)
#TARGET = iNanoPlusPer_V1.5.7.2.17    #added a logic to rotate the motor in reverse when pinchvalve2 were opens
#TARGET = iNanoPlusPer_V1.5.7.2.18     #To change timing of pinchvalve2 were (500 & 200 to 100)
#TARGET = iNanoPlusPer_V1.5.7.2.20
#TARGET = iNanoPlusPer_V1.5.7.2.21
#TARGET = iNanoPlusPer_V1.5.7.2.22
#TARGET = iNanoPlusPer_V1.5.7.2.23
#TARGET = iNanoPlusPer_V1.5.7.2.24
#TARGET = iNanoPlusPer_V1.6.6.1
#TARGET = iNanoPlusPer_V1.6.6.2
#TARGET = iNanoPlusPer_V1.6.6.5
TARGET = iNanoPlusPer_V1.6.6.16




QMAKE_CXXFLAGS_RELEASE += -O3 -g0 -DNDEBUG

# The following define makes your compiler emit warnings if you use
# any Qt feature that has been marked deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS

# You can also make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    doctor.cpp \
    footpedal.cpp \
    footswitch.cpp \
    ivpole.cpp \
    keypad.cpp \
    main.cpp \
    mainwindow.cpp \
    movablehook.cpp \
    prime.cpp \
    tuning.cpp

HEADERS += \
    doctor.h \
    footlib.h \
    footpedal.h \
    footswitch.h \
    hwhandler.h \
    ivpole.h \
    keypad.h \
    ltc2614.h \
    mainwindow.h \
    movablehook.h \
    prime.h \
    tuning.h \
    vaccum.h

FORMS += \
    doctor.ui \
    footpedal.ui \
    footswitch.ui \
    ivpole.ui \
    keypad.ui \
    mainwindow.ui \
    prime.ui \
    tuning.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

RESOURCES += \
    img.qrc



win32:CONFIG(release, debug|release): LIBS += -L$$PWD/./release/ -lfootlib
else:win32:CONFIG(debug, debug|release): LIBS += -L$$PWD/./debug/ -lfootlib
else:unix: LIBS += -L$$PWD/./ -lfootlib

INCLUDEPATH += $$PWD/.
DEPENDPATH += $$PWD/.

win32-g++:CONFIG(release, debug|release): PRE_TARGETDEPS += $$PWD/./release/libfootlib.a
else:win32-g++:CONFIG(debug, debug|release): PRE_TARGETDEPS += $$PWD/./debug/libfootlib.a
else:win32:!win32-g++:CONFIG(release, debug|release): PRE_TARGETDEPS += $$PWD/./release/footlib.lib
else:win32:!win32-g++:CONFIG(debug, debug|release): PRE_TARGETDEPS += $$PWD/./debug/footlib.lib
else:unix: PRE_TARGETDEPS += $$PWD/./libfootlib.a

win32:CONFIG(release, debug|release): LIBS += -L$$PWD/./release/ -lhwhandler
else:win32:CONFIG(debug, debug|release): LIBS += -L$$PWD/./debug/ -lhwhandler
else:unix: LIBS += -L$$PWD/./ -lhwhandler

INCLUDEPATH += $$PWD/.
DEPENDPATH += $$PWD/.

win32-g++:CONFIG(release, debug|release): PRE_TARGETDEPS += $$PWD/./release/libhwhandler.a
else:win32-g++:CONFIG(debug, debug|release): PRE_TARGETDEPS += $$PWD/./debug/libhwhandler.a
else:win32:!win32-g++:CONFIG(release, debug|release): PRE_TARGETDEPS += $$PWD/./release/hwhandler.lib
else:win32:!win32-g++:CONFIG(debug, debug|release): PRE_TARGETDEPS += $$PWD/./debug/hwhandler.lib
else:unix: PRE_TARGETDEPS += $$PWD/./libhwhandler.a

win32:CONFIG(release, debug|release): LIBS += -L$$PWD/./release/ -lvaccum
else:win32:CONFIG(debug, debug|release): LIBS += -L$$PWD/./debug/ -lvaccum
else:unix: LIBS += -L$$PWD/./ -lvaccum

INCLUDEPATH += $$PWD/.
DEPENDPATH += $$PWD/.

win32-g++:CONFIG(release, debug|release): PRE_TARGETDEPS += $$PWD/./release/libvaccum.a
else:win32-g++:CONFIG(debug, debug|release): PRE_TARGETDEPS += $$PWD/./debug/libvaccum.a
else:win32:!win32-g++:CONFIG(release, debug|release): PRE_TARGETDEPS += $$PWD/./release/vaccum.lib
else:win32:!win32-g++:CONFIG(debug, debug|release): PRE_TARGETDEPS += $$PWD/./debug/vaccum.lib
else:unix: PRE_TARGETDEPS += $$PWD/./libvaccum.a

DISTFILES += \
    verision

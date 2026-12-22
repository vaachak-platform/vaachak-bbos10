APP_NAME = VaachakLeisure

CONFIG += qt warn_on cascades10

# QImage decodes covers, book pictures and comic pages. The cascades10 feature
# takes QtGui out of QT, so it is named here instead.
INCLUDEPATH += $$quote($$(QNX_TARGET)/usr/include/qt4/QtGui)
LIBS += -lQtGui

LIBS += -lbbsystem -lbbdata -lbbdevice -lbbmultimedia -lbb

# Reading engine: C API header plus a self-contained shared library built by
# scripts/build-engine-bb10.sh (GCC 9, static libstdc++ inside).
INCLUDEPATH += $$quote($$_PRO_FILE_PWD_/../engine/include)
LIBS += -L$$quote($$_PRO_FILE_PWD_/lib/armle-v7) -lvaachak_engine

include(config.pri)

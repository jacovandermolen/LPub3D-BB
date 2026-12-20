# LPub3D QMake project
#
# This fork renders exclusively with the built-in (LeoCAD based) Native
# renderer. The LDView, LDGLite and POV-Ray renderers and the LDView
# libraries (ldvlib) have been removed.
#
# LPub3D QMake directory and project file structure
# ------------------------------------------
# /LPub3D
#  |--- LPub3D.pro                 Subdirs project file - consumes common.pri
#  |--- gitversion.pri             Construct project version
#  |--- common.pri                 Common project declarations and directives
#  |
#  `--- /lclib                     LeoCAD library - Native renderer and Visual Editor
#  `--- /ldrawini                  LDraw.ini search directory support
#  `--- /quazip                    Zip archive support
#  `--- /waitingspinner            Busy indicator widget
#  `--- /qslog                     Logging (included by mainApp)
#  `--- /qsimpleupdater            Update checker (included by mainApp)
#  `--- /mainApp                   LPub3D application

TEMPLATE    = subdirs

CONFIG     += ordered # This tells Qt to compile the following SUBDIRS in order

# common directives
include(common.pri)

# build, type and opengl - postfix
CONFIG(debug, debug|release) {
    BUILD   = $$upper($${BUILD}) DEBUG BUILD
    LPUB3D  = LPub3Dd
} else {
    BUILD   = $$upper($${BUILD}) RELEASE BUILD
    LPUB3D  = LPub3D
}
msys {
    BUILD   = MSYS $${BUILD}
}
static|staticlib {
    TYPE    = STATIC
} else {
    TYPE    = SHARED
}

message("~~~ $$upper($${LPUB3D}) $$upper($$BUILD_ARCH) $${TYPE} $${BUILD} ON $$upper($$HOST) ~~~")

SUBDIRS                   += ldrawini
ldrawini.subdir            = ldrawini
ldrawini.makefile          = Makefile.ldrawini
ldrawini.target            = sub-ldrawini
ldrawini.depends           =

SUBDIRS                   += quazip
quazip.subdir              = quazip
quazip.makefile            = Makefile.quazip
quazip.target              = sub-quazip
quazip.depends             =

SUBDIRS                   += lclib
lclib.subdir               = lclib
lclib.makefile             = Makefile.lclib
lclib.target               = sub-lclib
lclib.depends              =

SUBDIRS                   += waitingspinner
waitingspinner.subdir      = waitingspinner
waitingspinner.makefile    = Makefile.waitingspinner
waitingspinner.target      = sub-waitingspinner
waitingspinner.depends     =

SUBDIRS                   += mainApp
mainApp.subdir             = mainApp
mainApp.makefile           = Makefile.mainapp
mainApp.target             = sub-mainapp
mainApp.depends            = quazip \
                             ldrawini \
                             lclib \
                             waitingspinner

RESOURCES                 += \
                             qsimpleupdater/etc/resources/qsimpleupdater.qrc \
                             mainApp/lpub3d.qrc

msys: message("~~~ $$upper($${LPUB3D}) MSYS2 SYSTEM_PREFIX $${PREFIX} ~~~ ")

/********************************************************************************
** Form generated from reading UI file 'ivpole.ui'
**
** Created by: Qt User Interface Compiler version 5.15.4
**
** WARNING! All changes made in this file will be lost when recompiling UI file!
********************************************************************************/

#ifndef UI_IVPOLE_H
#define UI_IVPOLE_H

#include <QtCore/QVariant>
#include <QtWidgets/QApplication>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QWidget>

QT_BEGIN_NAMESPACE

class Ui_ivpole
{
public:
    QMenuBar *menubar;
    QWidget *centralwidget;
    QStatusBar *statusbar;

    void setupUi(QMainWindow *ivpole)
    {
        if (ivpole->objectName().isEmpty())
            ivpole->setObjectName(QString::fromUtf8("ivpole"));
        ivpole->resize(800, 600);
        menubar = new QMenuBar(ivpole);
        menubar->setObjectName(QString::fromUtf8("menubar"));
        ivpole->setMenuBar(menubar);
        centralwidget = new QWidget(ivpole);
        centralwidget->setObjectName(QString::fromUtf8("centralwidget"));
        ivpole->setCentralWidget(centralwidget);
        statusbar = new QStatusBar(ivpole);
        statusbar->setObjectName(QString::fromUtf8("statusbar"));
        ivpole->setStatusBar(statusbar);

        retranslateUi(ivpole);

        QMetaObject::connectSlotsByName(ivpole);
    } // setupUi

    void retranslateUi(QMainWindow *ivpole)
    {
        ivpole->setWindowTitle(QCoreApplication::translate("ivpole", "MainWindow", nullptr));
    } // retranslateUi

};

namespace Ui {
    class ivpole: public Ui_ivpole {};
} // namespace Ui

QT_END_NAMESPACE

#endif // UI_IVPOLE_H

#include <QApplication>
#include "widget.h"

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);


    Widget w;
    w.show();
    w.setMaximumSize(800, 448);
    w.setFixedSize(800, 440);
    return a.exec();
}

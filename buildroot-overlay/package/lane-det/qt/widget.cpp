//  widget.cpp
#include "widget.h"
#include "ui_widget.h"
#include <QGuiApplication>
#include <QScreen>
#include <QTouchEvent>
#include "../isp_channels.h"
#include <QPixmap>
#include <QBuffer>
#include <QFileDialog>
#include "camera.h"
#include <cmath>

Widget::Widget(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::Widget)
{
    ui->setupUi(this);
    this->setWindowTitle("基于嵌入式linux和opencv的车道线监测系统");
    layoutInit();
    scanCameraDevice();
}

Widget::~Widget() {
    delete videoCapture;
    delete ui;
}

void Widget::layoutInit() {
    QList<QScreen *> list_screen = QGuiApplication::screens();
#if __arm__
    this->resize(list_screen.at(0)->geometry().width(), list_screen.at(0)->geometry().height());
#else
    this->resize(800, 480);
#endif

    ui->pushButton0->setEnabled(false);
    ui->pushButton1->setCheckable(true);

    // Keep a contact on the preview independent of taps on the controls.
    ui->displayLabel->setAttribute(Qt::WA_AcceptTouchEvents);
    ui->displayLabel->installEventFilter(this);
    for (auto *button : findChildren<QPushButton *>()) {
        button->setAttribute(Qt::WA_AcceptTouchEvents);
        button->installEventFilter(this);
    }

    camera = new Camera(this);
    videoCapture = new cv::VideoCapture();
    videoTimer = new QTimer(this);

    connect(camera, SIGNAL(readyImage(QImage)), this, SLOT(showImage(QImage)));
    connect(videoTimer, SIGNAL(timeout()), this, SLOT(showFrame()));
}

bool Widget::eventFilter(QObject *object, QEvent *event) {
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        break;
    default:
        return QWidget::eventFilter(object, event);
    }

    event->accept();
    auto *button = qobject_cast<QPushButton *>(object);
    if (!button)
        return true;

    const auto &points = static_cast<QTouchEvent *>(event)->touchPoints();
    if (event->type() == QEvent::TouchCancel || points.size() != 1) {
        button->setDown(false);
        return true;
    }

    const bool inside = button->rect().contains(points.first().pos().toPoint());
    if (event->type() == QEvent::TouchEnd) {
        const bool activate = button->isDown() && inside;
        button->setDown(false);
        if (activate)
            button->click();
    } else {
        button->setDown(inside);
    }
    return true;
}

void Widget::scanCameraDevice() {
    for (const int device : findIspChannels()) {
        if (device >= 0)
            ui->comboBox->addItem(QStringLiteral("/dev/video%1").arg(device), device);
    }
    if (ui->comboBox->count() == 0) {
        ui->displayLabel->setText("无摄像头设备");
        ui->pushButton1->setEnabled(false);
        return;
    }

    connect(ui->comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
        if (ui->pushButton1->isChecked())
            on_pushButton1_clicked(true);
    });
    QTimer::singleShot(0, ui->pushButton1, &QPushButton::click);
}

void Widget::showImage(const QImage &image) {
    if (!image.isNull()) {
        ui->displayLabel->setPixmap(QPixmap::fromImage(image));
        saveImage = image;
        ui->pushButton0->setEnabled(true);
    } else {
        ui->pushButton0->setEnabled(false);
    }
}

void Widget::showFrame() {
    if (videoCapture->isOpened()) {
        cv::Mat currentFrame;
        if (videoCapture->read(currentFrame)) {
            QMutexLocker locker(&bufferMutex);
            frameBuffer.enqueue(currentFrame);
        } else {
            videoTimer->stop();
            videoCapture->release();
        }
    }

    if (!isBuffering) {
        processNextFrame();  // 如果不在缓冲中，处理缓存中的下一帧
    }
}

void Widget::processNextFrame() {
    QMutexLocker locker(&bufferMutex);
    if (!frameBuffer.isEmpty()) {
        cv::Mat frame = frameBuffer.dequeue();

        if (!frame.empty()) {
            emit camera->newFrameCaptured(frame);
        }
    }

    // 修复：只有缓存不为空时才继续触发，避免无限循环
    if (!frameBuffer.isEmpty()) {
        QTimer::singleShot(0, this, &Widget::processNextFrame);
    }
}

void Widget::on_pushButton1_clicked(bool checked) {
    if (checked) {
        videoTimer->stop();
        videoCapture->release();
        if (!camera->start(ui->comboBox->currentData().toInt())) {
            ui->pushButton1->setChecked(false);
            ui->pushButton1->setText("开始");
            ui->lineEdit_log->setText("Cannot open " + ui->comboBox->currentText());
            return;
        }
        ui->lineEdit_log->setText("camera is playing");
        ui->pushButton1->setText("关闭");
    } else {
        camera->stop();
        ui->pushButton0->setEnabled(false);
        ui->pushButton1->setText("开始");
    }
}

void Widget::on_pushButton0_clicked() {
    if (!saveImage.isNull()) {
        QString fileName = QCoreApplication::applicationDirPath() + "/test.png";
        saveImage.save(fileName, "PNG", -1);
        ui->saveLabel->setPixmap(QPixmap::fromImage(QImage(fileName)).scaled(ui->saveLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
}

void Widget::on_pushButton_open_clicked() {
    QString videoPath = QFileDialog::getOpenFileName(this, "打开视频文件",
                                                     QCoreApplication::applicationDirPath(),
                                                     "AllFile(*.*);;"
                                                     "MP3(*.mp3);;"
                                                     "MP4(*.mp4);;"
                                                     "MKV(*.mkv);;"
                                                     "AVI(*.AVI)");
    ui->lineEdit_path->setText(videoPath);
    ui->lineEdit_log->setText("video is loaded");
}

void Widget::on_pushButton_play_clicked() {
    ui->displayLabel->clear();
    QString videoPath = ui->lineEdit_path->text();
    if (!videoCapture->open(videoPath.toStdString())) {
        ui->lineEdit_log->setText("Cannot open video");
        return;
    }
    camera->stop();
    ui->pushButton1->setChecked(false);
    ui->pushButton1->setText("开始");
    const double rate = videoCapture->get(cv::CAP_PROP_FPS);
    const int delay = std::isfinite(rate) && rate >= 1.0 ? qMax(1, qRound(1000.0 / rate)) : 40;
    videoTimer->start(delay);
}

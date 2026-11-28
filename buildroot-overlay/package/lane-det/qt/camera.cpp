// camera.cpp
#include "camera.h"
#include <QMetaType>
#include <QImage>
#include <QDebug>

Q_DECLARE_METATYPE(cv::Mat)

Camera::Camera(QObject *parent) :
    QObject(parent)
{
    qRegisterMetaType<cv::Mat>("cv::Mat");

    capture = new cv::VideoCapture();
    timer = new QTimer(this);
    imageProcessor = new ImageProcessor();
    imageProcessor->moveToThread(&processorThread);

    connect(timer, SIGNAL(timeout()), this, SLOT(timerTimeOut()));
    connect(this, &Camera::newFrameCaptured, imageProcessor, &ImageProcessor::processFrame);
    connect(imageProcessor, &ImageProcessor::frameProcessed, this, &Camera::handleProcessedFrame);

    connect(&processorThread, &QThread::finished, imageProcessor, &QObject::deleteLater);
    processorThread.start();
}

Camera::~Camera(){
    processorThread.quit();
    processorThread.wait();
    delete capture;
    capture = NULL;
}

bool Camera::start(int index) {
    stop();
    const int nv12 = cv::VideoWriter::fourcc('N', 'V', '1', '2');
    if (!capture->open(index, cv::CAP_V4L2) ||
        !capture->set(cv::CAP_PROP_FOURCC, nv12) ||
        !capture->set(cv::CAP_PROP_CONVERT_RGB, 0)) {
        qWarning() << "Cannot capture NV12 on" << QString("/dev/video%1").arg(index);
        stop();
        return false;
    }
    qInfo() << "Capturing NV12 on" << QString("/dev/video%1").arg(index);
    timer->start(250);
    return true;
}

void Camera::stop() {
    timer->stop();
    capture->release();
}

void Camera::timerTimeOut() {
    cv::Mat nv12;
    if (capture->read(nv12) && !nv12.empty()) {
        cv::Mat bgr;
        cv::cvtColor(nv12, bgr, cv::COLOR_YUV2BGR_NV12);
        emit newFrameCaptured(bgr);
    }
}
void Camera::handleProcessedFrame(const cv::Mat &frame) {
    if (!frame.empty()) {
        emit readyImage(matToQImage(frame));  // 将处理后的图像发送到 UI 进行显示
    }
}

QImage Camera::matToQImage(const cv::Mat &img) {
    if (img.empty()) return QImage();

    QImage qImg;
    if (img.type() == CV_8UC3) {
        qImg = QImage((const uchar*)img.data,
		      img.cols,img.rows, img.step,
		      QImage::Format_BGR888);
    }
    else {
        qWarning() << "Unsupported image format:" << img.type();
        return QImage();
    }
    return qImg.copy();
}

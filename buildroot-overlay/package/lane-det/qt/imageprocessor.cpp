#include "imageprocessor.h"
#include <opencv2/imgproc.hpp>

ImageProcessor::ImageProcessor(QObject *parent) : QObject(parent) {}

ImageProcessor::~ImageProcessor() {}

void ImageProcessor::processFrame(const cv::Mat &frame) {
    if (frame.empty()) return;

    // 关键修改1：创建frame的副本，避免修改const原数据
    cv::Mat frameCopy = frame.clone();

    cv::Mat gaussionFrame, grayFrame, cannyFrame;
    // 高斯模糊（使用副本处理）
    cv::GaussianBlur(frameCopy, gaussionFrame, cv::Size(5, 5), 1, 0);
    // 灰度变换
    cv::cvtColor(gaussionFrame, grayFrame, cv::COLOR_BGR2GRAY);
    // Canny 边缘检测
    cv::Canny(grayFrame, cannyFrame, 50, 100);

    cv::Mat resultFrame;
    cv::Mat maskFrame = cv::Mat::zeros(cannyFrame.size(), cannyFrame.type());

    // 提取感兴趣区域
    auto point = [&](int x, int y) {
        return cv::Point(x * frame.cols / 640, y * frame.rows / 480);
    };
    const std::vector<cv::Point> roi = {
        point(50, 270), point(300, 200), point(330, 200), point(639, 270)
    };
    cv::fillPoly(maskFrame, {roi}, cv::Scalar(255));
    cv::bitwise_and(cannyFrame, maskFrame, resultFrame);

    std::vector<cv::Vec4i> lines;
    cv::HoughLinesP(resultFrame, lines, 1, CV_PI / 180, 5, 40, 20);

    for (const auto &line : lines) {
        if (line[1] != line[3])
            cv::line(frameCopy, {line[0], line[1]}, {line[2], line[3]},
                     cv::Scalar(0, 255, 255), 5, cv::LINE_AA);
    }

    // 发送副本而非原const帧
    emit frameProcessed(frameCopy);
}

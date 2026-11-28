#include "isp_channels.h"
#include <cstring>
#include <condition_variable>
#include <iostream>
#include <linux/videodev2.h>
#include <mutex>
#include <cerrno>
#include <cstdio>
#include <sys/time.h>
#include <thread>
#include <atomic>
#include <unistd.h>
#include <fcntl.h>
#include <vector>
#include <opencv2/imgproc.hpp>
#include <display.h>
#include <v4l2-drm.h>
#include <thead.h>

using namespace std;

#define IMG_COLS      640
#define IMG_ROWS      480
#define DISPLAY_DEVICE 0

static mutex lane_result_mutex;
static vector<cv::Vec4i> lane_lines;
static atomic<bool> ai_stop(false);
static atomic<unsigned> detection_frame_count{0};
static atomic<bool> detection_failed{false};
static struct display* display = nullptr;
static struct display_buffer* draw_buffer = nullptr;
static int display_width = 0;
static int display_height = 0;
static mutex display_init_mutex;
static condition_variable display_init_cv;
static bool display_init_ok = false;

void nv12_to_bgr(const uint8_t* nv12_data, int width, int height, cv::Mat& bgr_out) {
    cv::Mat nv12_frame(height * 3 / 2, width, CV_8UC1, (void*)nv12_data);
    cv::cvtColor(nv12_frame, bgr_out, cv::COLOR_YUV2BGR_NV12);
}

void lane_detect_process(cv::Mat &frame) {
    if (frame.empty()) return;

    int frame_width = frame.cols;
    int frame_height = frame.rows;

    cv::Mat gaussionFrame, grayFrame, cannyFrame;
    cv::GaussianBlur(frame, gaussionFrame, cv::Size(3, 3), 0.5, 0);
    cv::cvtColor(gaussionFrame, grayFrame, cv::COLOR_BGR2GRAY);

    double thresh = cv::mean(grayFrame)[0] * 0.6;
    cv::Canny(grayFrame, cannyFrame, thresh, thresh * 2, 3);

    cv::Mat resultFrame;
    cv::Mat maskFrame = cv::Mat::zeros(cannyFrame.size(), cannyFrame.type());

    std::vector<cv::Point> polyPoints = {
        cv::Point(0, frame_height),
        cv::Point(0, 0),
        cv::Point(frame_width, 0),
        cv::Point(frame_width, frame_height)
    };
    cv::fillPoly(maskFrame, {polyPoints}, cv::Scalar(255));
    cv::bitwise_and(cannyFrame, maskFrame, resultFrame);

    std::vector<cv::Vec4i> lines;
    cv::HoughLinesP(resultFrame, lines, 1, CV_PI/180, 50, 40, 20);

    lock_guard<mutex> lock(lane_result_mutex);
    lane_lines = std::move(lines);
}

// ========== AI采集线程（缓存帧数据） ==========
static void ai_proc_dmabuf(int video_device) {
    struct v4l2_drm_context context;
    {
        unique_lock<mutex> lock(display_init_mutex);
        display_init_cv.wait(lock, [] { return display_init_ok || ai_stop.load(); });
        if (ai_stop)
            return;
    }

    // 初始化v4l2-drm
    v4l2_drm_default_context(&context);
    context.device = video_device;
    context.display = false;
    context.width = IMG_COLS;
    context.height = IMG_ROWS;
    context.video_format = v4l2_fourcc('N', 'V', '1', '2'); // 标准NV12
    context.buffer_num = 3;

    if (v4l2_drm_setup(&context, 1, NULL)) {
        cerr << "v4l2_drm_setup error" << endl;
        detection_failed = true;
        ai_stop = true;
        return;
    }
    if (v4l2_drm_start(&context)) {
        cerr << "v4l2_drm_start error" << endl;
        detection_failed = true;
        ai_stop = true;
        v4l2_drm_stop(&context);
        return;
    }

    // 循环采集
    while (!ai_stop) {
        int ret = v4l2_drm_dump(&context, 1000);
        if (ret) {
            perror("v4l2_drm_dump error");
            continue;
        }

        // 转换NV12到BGR
        cv::Mat bgr_frame;
        nv12_to_bgr((uint8_t*)context.buffers[context.vbuffer.index].mmap, IMG_COLS, IMG_ROWS, bgr_frame);

        // 车道线检测
        lane_detect_process(bgr_frame);

        ++detection_frame_count;
        v4l2_drm_dump_release(&context);
    }

    v4l2_drm_stop(&context);
}

// ========== 显示绘制回调（核心：先画摄像头画面，再叠加车道线） ==========
static struct timeval tv, tv2;
int frame_handler(struct v4l2_drm_context *context, bool displayed) {
    if (ai_stop)
        return -1;

    static unsigned response = 0, display_frame_count = 0;
    response += 1;

    // 绘制逻辑：先画摄像头画面，再叠加车道线
    if (displayed && draw_buffer && draw_buffer->map) {
        if (context[0].buffer_hold[context[0].wp] >= 0) {
            cv::Mat overlay(display_height, display_width, CV_8UC4,
                            draw_buffer->map, draw_buffer->stride);
            overlay.setTo(cv::Scalar(0, 0, 0, 0));

            {
                lock_guard<mutex> lock(lane_result_mutex);
                for (const auto &line : lane_lines) {
                    auto display_point = [&](int x, int y) {
                        if (context[0].drm_rotation == rotation_90)
                            return cv::Point(display_width - 1 - y * display_width / IMG_ROWS,
                                             x * display_height / IMG_COLS);
                        return cv::Point(x * display_width / IMG_COLS,
                                         y * display_height / IMG_ROWS);
                    };
                    cv::line(overlay, display_point(line[0], line[1]),
                             display_point(line[2], line[3]), cv::Scalar(0, 255, 0, 255), 2);
                }
            }

            thead_csi_dcache_clean_invalid_range(draw_buffer->map, draw_buffer->size);
            display_update_buffer(draw_buffer, 0, 0);
            display_frame_count += 1;
        }
    }

    // 帧率统计
    gettimeofday(&tv2, NULL);
    uint64_t duration = 1000000 * (tv2.tv_sec - tv.tv_sec) + tv2.tv_usec - tv.tv_usec;
    if (duration >= 1000000) {
        fprintf(stderr,
                "poll: %.2f, display: %.2f, camera: %.2f, lane_detect: %.2f \r",
                response * 1000000. / duration,
                display_frame_count * 1000000. / duration,
                context[0].frame_count * 1000000. / duration,
                detection_frame_count.exchange(0) * 1000000. / duration);
        fflush(stderr);

        response = 0;
        display_frame_count = 0;
        context[0].frame_count = 0;
        gettimeofday(&tv, NULL);
    }

    // 按键退出
    char c;
    ssize_t n = read(STDIN_FILENO, &c, 1);
    if ((n > 0) && (c == 'q')) {
        ai_stop.store(true);
        return -1;
    }
    if ((n < 0) && (errno != EAGAIN)) {
        return -1;
    }
    return 0;
}

// ========== 显示线程 ==========
static bool display_proc(int video_device) {
    struct v4l2_drm_context context;
    v4l2_drm_default_context(&context);
    context.device = video_device;

    // 获取实际显示分辨率
    display_width = display->width;
    display_height = display->height;
    printf("Display resolution: %dx%d\n", display_width, display_height);

    // 适配显示参数（关键：匹配摄像头帧格式）
    if(display_width > display_height) {
        // 横屏：不旋转，保持原始比例
        context.width = display_width;
        context.height = (display_width * IMG_ROWS / IMG_COLS) & 0xfff8;
        context.video_format = V4L2_PIX_FMT_NV12;
        context.display_format = 0; // auto（驱动识别旋转的关键）
        context.drm_rotation = rotation_0;
    } else {
        // 竖屏：驱动层旋转90度（和人脸识别代码逻辑完全一致）
        context.width = display_height;
        context.height = display_width;
        context.video_format = V4L2_PIX_FMT_NV12;
        context.display_format = 0; // auto（驱动识别旋转的关键）
        context.drm_rotation = rotation_90; // 驱动层旋转90度
    }

    // 初始化显示上下文
    if (v4l2_drm_setup(&context, 1, &display)) {
        cerr << "v4l2_drm_setup(display) error" << endl;
        return false;
    }

    // 分配显示缓冲区（匹配显示分辨率）
    struct display_plane* plane = display_get_plane(display, DRM_FORMAT_ARGB8888);
    if (!plane) {
        cerr << "display_get_plane error" << endl;
        return false;
    }
    draw_buffer = display_allocate_buffer(plane, display_width, display_height);
    if (!draw_buffer) {
        cerr << "display_allocate_buffer error" << endl;
        return false;
    }
    display_commit_buffer(draw_buffer, 0, 0);

    {
        lock_guard<mutex> lock(display_init_mutex);
        display_init_ok = true;
        display_init_cv.notify_one();
    }

    cout << "=== 车道线检测程序启动（屏幕显示模式） ===" << endl;
    cout << "press 'q' to exit" << endl;
    gettimeofday(&tv, NULL);

    // 运行显示循环
    v4l2_drm_run(&context, 1, frame_handler);

    // 释放资源
    if (draw_buffer) display_free_buffer(draw_buffer);
    if (plane) display_free_plane(plane);
    if (display) display_exit(display);
    display = nullptr;
    return true;
}

// ========== 主函数 ==========
int main(int argc, char *argv[])
{
    (void)argc;
    cout << "lane_det " << argv[0] << " built at " << __DATE__ << " " << __TIME__ << endl;

    const auto channels = findIspChannels();
    if (channels[1] < 0 || channels[2] < 0) {
        cerr << "ISP 0 preview channel 1 and detection channel 2 are required" << endl;
        return 1;
    }
    cout << "Preview /dev/video" << channels[1] << ", detection /dev/video" << channels[2] << endl;

    // 初始化显示设备
    display = display_init(DISPLAY_DEVICE);
    if (!display) {
        cerr << "display_init error, disable display" << endl;
        return -1;
    }

    // 设置标准输入非阻塞
    const int flags = fcntl(STDIN_FILENO, F_GETFL);
    if (flags < 0 || fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK) < 0) {
        perror("set stdin non-blocking");
        display_exit(display);
        return 1;
    }

    bool display_ok = false;
    thread display_thread([&] {
        display_ok = display_proc(channels[1]);
        {
            lock_guard<mutex> lock(display_init_mutex);
            ai_stop = true;
        }
        display_init_cv.notify_one();
    });
    thread detection_thread(ai_proc_dmabuf, channels[2]);

    detection_thread.join();
    display_thread.join();
    if (display)
        display_exit(display);
    fcntl(STDIN_FILENO, F_SETFL, flags);
    return display_ok && !detection_failed ? 0 : 1;
}

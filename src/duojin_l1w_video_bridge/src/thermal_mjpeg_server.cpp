#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <mutex>
#include <poll.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>
#include <arpa/inet.h>
#include <jpeglib.h>

using namespace std::chrono_literals;

namespace {

constexpr int kWidth = 256;
constexpr int kCaptureHeight = 384;
constexpr int kImageHeight = 192;
constexpr std::size_t kFrameBytes = kWidth * kCaptureHeight * 2;

bool sendAll(int fd, const void *data, std::size_t size)
{
    const auto *bytes = static_cast<const std::uint8_t *>(data);
    for (std::size_t sent = 0; sent < size;) {
        const auto result = ::send(fd, bytes + sent, size - sent, MSG_NOSIGNAL);
        if (result > 0) {
            sent += static_cast<std::size_t>(result);
            continue;
        }
        if (result < 0 && errno == EINTR)
            continue;
        return false;
    }
    return true;
}

bool sendText(int fd, const std::string &text)
{
    return sendAll(fd, text.data(), text.size());
}

bool xioctl(int fd, unsigned long request, void *argument)
{
    int result = 0;
    do {
        result = ::ioctl(fd, request, argument);
    } while (result < 0 && errno == EINTR);
    return result == 0;
}

bool encodeJpeg(const std::vector<std::uint8_t> &rgb, int quality,
                std::vector<std::uint8_t> *jpeg)
{
    jpeg_compress_struct compressor{};
    jpeg_error_mgr error{};
    compressor.err = jpeg_std_error(&error);
    jpeg_create_compress(&compressor);
    unsigned char *buffer = nullptr;
    unsigned long size = 0;
    jpeg_mem_dest(&compressor, &buffer, &size);
    compressor.image_width = kWidth;
    compressor.image_height = kImageHeight;
    compressor.input_components = 3;
    compressor.in_color_space = JCS_RGB;
    jpeg_set_defaults(&compressor);
    jpeg_set_quality(&compressor, quality, TRUE);
    jpeg_start_compress(&compressor, TRUE);
    while (compressor.next_scanline < compressor.image_height) {
        JSAMPROW row = const_cast<JSAMPROW>(
            rgb.data() + compressor.next_scanline * kWidth * 3);
        jpeg_write_scanlines(&compressor, &row, 1);
    }
    jpeg_finish_compress(&compressor);
    jpeg->assign(buffer, buffer + size);
    jpeg_destroy_compress(&compressor);
    std::free(buffer);
    return !jpeg->empty();
}

std::array<std::uint8_t, 3> ironColor(std::uint8_t value)
{
    struct Stop { int level; std::array<int, 3> color; };
    static constexpr std::array<Stop, 5> stops{{
        {0, {8, 0, 18}},
        {70, {65, 0, 90}},
        {135, {190, 25, 20}},
        {200, {255, 145, 10}},
        {255, {255, 245, 170}},
    }};
    for (std::size_t index = 1; index < stops.size(); ++index) {
        if (value > stops[index].level)
            continue;
        const auto &left = stops[index - 1];
        const auto &right = stops[index];
        const int numerator = value - left.level;
        const int denominator = right.level - left.level;
        std::array<std::uint8_t, 3> result{};
        for (int channel = 0; channel < 3; ++channel) {
            result[channel] = static_cast<std::uint8_t>(
                left.color[channel]
                + (right.color[channel] - left.color[channel]) * numerator / denominator);
        }
        return result;
    }
    return {255, 245, 170};
}

bool convertIron(const std::uint8_t *frame, std::size_t size,
                 std::vector<std::uint8_t> *rgb)
{
    if (!frame || size < kFrameBytes)
        return false;

    std::array<std::uint32_t, 256> histogram{};
    std::uint64_t horizontalDifference = 0;
    std::size_t differenceCount = 0;
    for (int y = 0; y < kImageHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const auto value = frame[(y * kWidth + x) * 2];
            ++histogram[value];
            if (x > 0) {
                const auto previous = frame[(y * kWidth + x - 1) * 2];
                horizontalDifference += std::abs(static_cast<int>(value) - previous);
                ++differenceCount;
            }
        }
    }

    std::uint32_t nonBlack = kWidth * kImageHeight - histogram[0];
    const double meanDifference = differenceCount == 0
        ? 255.0 : static_cast<double>(horizontalDifference) / differenceCount;
    if (nonBlack < kWidth * kImageHeight / 3 || meanDifference > 18.0)
        return false;

    const std::uint32_t lowTarget = nonBlack / 50;
    const std::uint32_t highTarget = nonBlack - lowTarget;
    std::uint32_t accumulated = 0;
    int low = 1;
    int high = 255;
    for (int value = 1; value < 256; ++value) {
        accumulated += histogram[value];
        if (accumulated >= lowTarget) {
            low = value;
            break;
        }
    }
    accumulated = 0;
    for (int value = 1; value < 256; ++value) {
        accumulated += histogram[value];
        if (accumulated >= highTarget) {
            high = value;
            break;
        }
    }
    if (high - low < 4)
        return false;

    rgb->resize(kWidth * kImageHeight * 3);
    for (int index = 0; index < kWidth * kImageHeight; ++index) {
        const int value = frame[index * 2];
        const int normalized = std::clamp((value - low) * 255 / (high - low), 0, 255);
        const auto color = ironColor(static_cast<std::uint8_t>(normalized));
        (*rgb)[index * 3] = color[0];
        (*rgb)[index * 3 + 1] = color[1];
        (*rgb)[index * 3 + 2] = color[2];
    }
    return true;
}

} // namespace

class ThermalMjpegServer final
{
public:
    ThermalMjpegServer(std::string device, std::uint16_t port)
        : m_device(std::move(device)), m_port(port)
    {
    }

    ~ThermalMjpegServer()
    {
        stop();
    }

    bool start()
    {
        m_running = true;
        m_captureThread = std::thread(&ThermalMjpegServer::captureLoop, this);
        m_serverThread = std::thread(&ThermalMjpegServer::serverLoop, this);
        return true;
    }

    void wait()
    {
        if (m_serverThread.joinable())
            m_serverThread.join();
    }

private:
    struct MappedBuffer {
        void *data = MAP_FAILED;
        std::size_t size = 0;
    };

    struct Camera {
        int fd = -1;
        std::vector<MappedBuffer> buffers;
    };

    void stop()
    {
        if (!m_running.exchange(false))
            return;
        m_demand.notify_all();
        m_frameReady.notify_all();
        const int listener = m_listener.exchange(-1);
        if (listener >= 0)
            ::shutdown(listener, SHUT_RDWR);
        {
            std::lock_guard lock(m_clientsMutex);
            for (const int client : m_clients)
                if (client >= 0)
                    ::shutdown(client, SHUT_RDWR);
        }
        if (m_captureThread.joinable())
            m_captureThread.join();
        if (m_serverThread.joinable())
            m_serverThread.join();
        for (auto &thread : m_clientThreads)
            if (thread.joinable())
                thread.join();
        if (listener >= 0)
            ::close(listener);
    }

    bool openCamera(Camera *camera)
    {
        camera->fd = ::open(m_device.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (camera->fd < 0)
            return false;

        v4l2_capability capability{};
        v4l2_format format{};
        format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        format.fmt.pix.width = kWidth;
        format.fmt.pix.height = kCaptureHeight;
        format.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
        format.fmt.pix.field = V4L2_FIELD_NONE;
        v4l2_streamparm parameters{};
        parameters.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        parameters.parm.capture.timeperframe.numerator = 1;
        parameters.parm.capture.timeperframe.denominator = 25;
        v4l2_requestbuffers request{};
        request.count = 4;
        request.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        request.memory = V4L2_MEMORY_MMAP;
        if (!xioctl(camera->fd, VIDIOC_QUERYCAP, &capability)
            || !(capability.capabilities & V4L2_CAP_VIDEO_CAPTURE)
            || !xioctl(camera->fd, VIDIOC_S_FMT, &format)
            || format.fmt.pix.width != kWidth || format.fmt.pix.height != kCaptureHeight
            || format.fmt.pix.pixelformat != V4L2_PIX_FMT_YUYV
            || !xioctl(camera->fd, VIDIOC_S_PARM, &parameters)
            || !xioctl(camera->fd, VIDIOC_REQBUFS, &request)
            || request.count < 2) {
            closeCamera(camera);
            return false;
        }

        camera->buffers.resize(request.count);
        for (std::uint32_t index = 0; index < request.count; ++index) {
            v4l2_buffer buffer{};
            buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buffer.memory = V4L2_MEMORY_MMAP;
            buffer.index = index;
            if (!xioctl(camera->fd, VIDIOC_QUERYBUF, &buffer)) {
                closeCamera(camera);
                return false;
            }
            camera->buffers[index].size = buffer.length;
            camera->buffers[index].data = ::mmap(nullptr, buffer.length,
                                                  PROT_READ | PROT_WRITE, MAP_SHARED,
                                                  camera->fd, buffer.m.offset);
            if (camera->buffers[index].data == MAP_FAILED
                || !xioctl(camera->fd, VIDIOC_QBUF, &buffer)) {
                closeCamera(camera);
                return false;
            }
        }
        v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (!xioctl(camera->fd, VIDIOC_STREAMON, &type)) {
            closeCamera(camera);
            return false;
        }
        return true;
    }

    void closeCamera(Camera *camera)
    {
        if (camera->fd >= 0) {
            v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            ::ioctl(camera->fd, VIDIOC_STREAMOFF, &type);
        }
        for (const auto &buffer : camera->buffers)
            if (buffer.data != MAP_FAILED)
                ::munmap(buffer.data, buffer.size);
        camera->buffers.clear();
        if (camera->fd >= 0)
            ::close(camera->fd);
        camera->fd = -1;
    }

    void captureLoop()
    {
        Camera camera;
        int consecutiveTimeouts = 0;
        while (m_running) {
            if (m_viewers.load(std::memory_order_relaxed) == 0) {
                closeCamera(&camera);
                std::unique_lock lock(m_demandMutex);
                m_demand.wait_for(lock, 500ms, [this] {
                    return !m_running || m_viewers.load(std::memory_order_relaxed) > 0;
                });
                continue;
            }
            if (camera.fd < 0) {
                if (!openCamera(&camera)) {
                    std::this_thread::sleep_for(1s);
                    continue;
                }
                consecutiveTimeouts = 0;
            }
            pollfd descriptor{camera.fd, POLLIN, 0};
            if (::poll(&descriptor, 1, 1200) <= 0) {
                if (++consecutiveTimeouts >= 3)
                    closeCamera(&camera);
                continue;
            }
            consecutiveTimeouts = 0;
            v4l2_buffer buffer{};
            buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buffer.memory = V4L2_MEMORY_MMAP;
            if (!xioctl(camera.fd, VIDIOC_DQBUF, &buffer))
                continue;
            if (buffer.index < camera.buffers.size()) {
                std::vector<std::uint8_t> rgb;
                std::vector<std::uint8_t> jpeg;
                const auto *data = static_cast<const std::uint8_t *>(camera.buffers[buffer.index].data);
                if (convertIron(data, std::min<std::size_t>(buffer.bytesused, camera.buffers[buffer.index].size), &rgb)
                    && encodeJpeg(rgb, 82, &jpeg)) {
                    std::lock_guard lock(m_frameMutex);
                    m_jpeg = std::move(jpeg);
                    ++m_generation;
                    m_lastFrame = std::chrono::steady_clock::now();
                    m_frameReady.notify_all();
                }
            }
            xioctl(camera.fd, VIDIOC_QBUF, &buffer);
        }
        closeCamera(&camera);
    }

    void serverLoop()
    {
        const int listener = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (listener < 0)
            return;
        m_listener = listener;
        int reuse = 1;
        ::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_ANY);
        address.sin_port = htons(m_port);
        if (::bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0
            || ::listen(listener, 8) != 0) {
            return;
        }
        std::fprintf(stderr, "Thermal MJPEG ready on :%u/thermal.mjpg\n", m_port);
        while (m_running) {
            pollfd descriptor{listener, POLLIN, 0};
            if (::poll(&descriptor, 1, 250) <= 0)
                continue;
            const int client = ::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC);
            if (client < 0)
                continue;
            timeval timeout{3, 0};
            ::setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
            ::setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
            {
                std::lock_guard lock(m_clientsMutex);
                m_clients.push_back(client);
            }
            m_clientThreads.emplace_back([this, client] {
                handleClient(client);
                ::shutdown(client, SHUT_RDWR);
                ::close(client);
                std::lock_guard lock(m_clientsMutex);
                const auto found = std::find(m_clients.begin(), m_clients.end(), client);
                if (found != m_clients.end())
                    *found = -1;
            });
        }
    }

    void handleClient(int client)
    {
        char requestBuffer[2048]{};
        const auto size = ::recv(client, requestBuffer, sizeof(requestBuffer) - 1, 0);
        if (size <= 0)
            return;
        const std::string request(requestBuffer, static_cast<std::size_t>(size));
        if (request.rfind("GET /health ", 0) == 0) {
            long long age = -1;
            {
                std::lock_guard lock(m_frameMutex);
                if (m_lastFrame.time_since_epoch().count() != 0) {
                    age = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - m_lastFrame).count();
                }
            }
            const std::string body = "{\"viewers\":" + std::to_string(m_viewers.load())
                + ",\"frame_age_ms\":" + std::to_string(age) + "}\n";
            sendText(client, "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                     + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
            return;
        }
        if (request.rfind("GET /thermal.mjpg ", 0) != 0) {
            sendText(client, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n");
            return;
        }

        m_viewers.fetch_add(1, std::memory_order_relaxed);
        m_demand.notify_one();
        struct ViewerGuard {
            std::atomic<std::uint32_t> &viewers;
            ~ViewerGuard() { viewers.fetch_sub(1, std::memory_order_relaxed); }
        } guard{m_viewers};
        if (!sendText(client, "HTTP/1.1 200 OK\r\nContent-Type: multipart/x-mixed-replace; boundary=l1w-frame\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"))
            return;

        std::uint64_t sent = 0;
        {
            std::lock_guard lock(m_frameMutex);
            sent = m_generation;
        }
        while (m_running) {
            std::vector<std::uint8_t> image;
            {
                std::unique_lock lock(m_frameMutex);
                m_frameReady.wait_for(lock, 750ms, [this, sent] {
                    return !m_running || m_generation != sent;
                });
                if (!m_running)
                    return;
                if (m_generation == sent || m_jpeg.empty())
                    continue;
                sent = m_generation;
                image = m_jpeg;
            }
            const std::string header = "--l1w-frame\r\nContent-Type: image/jpeg\r\nContent-Length: "
                + std::to_string(image.size()) + "\r\n\r\n";
            if (!sendText(client, header) || !sendAll(client, image.data(), image.size())
                || !sendText(client, "\r\n"))
                return;
        }
    }

    const std::string m_device;
    const std::uint16_t m_port;
    std::atomic<bool> m_running{false};
    std::atomic<std::uint32_t> m_viewers{0};
    std::atomic<int> m_listener{-1};
    std::mutex m_demandMutex;
    std::condition_variable m_demand;
    std::mutex m_frameMutex;
    std::condition_variable m_frameReady;
    std::vector<std::uint8_t> m_jpeg;
    std::uint64_t m_generation = 0;
    std::chrono::steady_clock::time_point m_lastFrame{};
    std::thread m_captureThread;
    std::thread m_serverThread;
    std::mutex m_clientsMutex;
    std::vector<int> m_clients;
    std::vector<std::thread> m_clientThreads;
};

int main(int argc, char **argv)
{
    const std::string device = argc > 1 ? argv[1]
        : "/dev/v4l/by-id/usb-Generic_USB_Camera_200901010001-video-index0";
    const int port = argc > 2 ? std::atoi(argv[2]) : 46022;
    if (port < 1 || port > 65535) {
        std::fprintf(stderr, "Invalid listen port\n");
        return 2;
    }
    ThermalMjpegServer server(device, static_cast<std::uint16_t>(port));
    server.start();
    server.wait();
    return 0;
}

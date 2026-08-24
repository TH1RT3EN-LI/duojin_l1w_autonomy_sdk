#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/image_encodings.hpp>
#include <sensor_msgs/msg/image.hpp>
#include <jpeglib.h>
#include <arpa/inet.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>
#ifdef DUOJIN_HAS_REALSENSE2
#include <librealsense2/rs.hpp>
#endif

using namespace std::chrono_literals;
namespace {
enum class Stream : std::size_t { Color, Depth, Infra1, Infra2, PointCloud, Count };
constexpr std::size_t N = static_cast<std::size_t>(Stream::Count);
std::size_t ix(Stream s) { return static_cast<std::size_t>(s); }
const char *path(Stream s) { switch (s) {
case Stream::Color: return "/color.mjpg"; case Stream::Depth: return "/depth.mjpg";
case Stream::Infra1: return "/infra1.mjpg"; case Stream::Infra2: return "/infra2.mjpg";
case Stream::PointCloud: return "/pointcloud.mjpg";
default: return ""; } }
std::int64_t nowNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool sendAll(int fd, const void *data, std::size_t size) { const auto *p = static_cast<const std::uint8_t *>(data); for (std::size_t n = 0; n < size;) { const auto sent = ::send(fd, p + n, size - n, MSG_NOSIGNAL); if (sent > 0) { n += static_cast<std::size_t>(sent); continue; } if (sent < 0 && errno == EINTR) continue; return false; } return true; }
bool sendText(int fd, const std::string &s) { return sendAll(fd, s.data(), s.size()); }
bool encode(const std::vector<std::uint8_t> &rgb, int w, int h, int quality, std::vector<std::uint8_t> *out) {
    if (!out || w <= 0 || h <= 0 || rgb.size() != static_cast<std::size_t>(w * h * 3)) return false;
    jpeg_compress_struct c{}; jpeg_error_mgr e{}; c.err = jpeg_std_error(&e); jpeg_create_compress(&c); unsigned char *buf = nullptr; unsigned long len = 0; jpeg_mem_dest(&c, &buf, &len); c.image_width = w; c.image_height = h; c.input_components = 3; c.in_color_space = JCS_RGB; jpeg_set_defaults(&c); jpeg_set_quality(&c, quality, TRUE); jpeg_start_compress(&c, TRUE); while (c.next_scanline < c.image_height) { JSAMPROW row = const_cast<JSAMPROW>(rgb.data() + c.next_scanline * w * 3); jpeg_write_scanlines(&c, &row, 1); } jpeg_finish_compress(&c); out->assign(buf, buf + len); jpeg_destroy_compress(&c); std::free(buf); return !out->empty();
}
void depthColor(double v, std::uint8_t *p) { v = std::clamp(v, 0.0, 1.0); const double h = (1.0 - v) * 4.0; const int s = std::min(3, static_cast<int>(h)); const double f = h - s; const auto b = [](double x) { return static_cast<std::uint8_t>(std::clamp(x, 0.0, 1.0) * 255.0); }; switch (s) { case 0: p[0]=255;p[1]=b(f);p[2]=0;break; case 1:p[0]=b(1-f);p[1]=255;p[2]=0;break; case 2:p[0]=0;p[1]=255;p[2]=b(f);break; default:p[0]=0;p[1]=b(1-f);p[2]=255; } }
}

class DepthMjpegServer final : public rclcpp::Node {
public:
    DepthMjpegServer() : Node("l1w_d435_mjpeg_server") {
        m_depthTopic=declare_parameter<std::string>("depth_topic","/camera/camera/aligned_depth_to_color/image_raw"); m_colorTopic=declare_parameter<std::string>("color_topic","/camera/camera/color/image_raw"); m_infra1Topic=declare_parameter<std::string>("infra1_topic","/camera/camera/infra1/image_rect_raw"); m_infra2Topic=declare_parameter<std::string>("infra2_topic","/camera/camera/infra2/image_rect_raw"); m_direct=declare_parameter<bool>("direct_realsense",true); m_addr=declare_parameter<std::string>("listen_address","0.0.0.0"); const auto port=declare_parameter<std::int64_t>("listen_port",46020); m_min=declare_parameter<double>("minimum_depth",.2); m_max=declare_parameter<double>("maximum_depth",5.); m_fps=declare_parameter<double>("maximum_fps",15.); m_width=declare_parameter<int>("maximum_width",1280); m_cw=declare_parameter<int>("capture_width",1280); m_ch=declare_parameter<int>("capture_height",720); m_cf=declare_parameter<int>("capture_fps",6); m_quality=declare_parameter<int>("jpeg_quality",78); if(port<1||port>65535||m_fps<=0||m_width<160||m_cw<160||m_ch<120||m_cf<1||m_cf>90) throw std::invalid_argument("invalid D435 stream parameters"); m_port=static_cast<std::uint16_t>(port); m_period=std::chrono::duration<double>(1./m_fps); m_running=true;
#ifdef DUOJIN_HAS_REALSENSE2
        if(m_direct) { m_pipeline=std::make_unique<rs2::pipeline>(); rs2::config c; c.enable_stream(RS2_STREAM_DEPTH,m_cw,m_ch,RS2_FORMAT_Z16,m_cf); c.enable_stream(RS2_STREAM_COLOR,m_cw,m_ch,RS2_FORMAT_RGB8,m_cf); c.enable_stream(RS2_STREAM_INFRARED,1,m_cw,m_ch,RS2_FORMAT_Y8,m_cf); c.enable_stream(RS2_STREAM_INFRARED,2,m_cw,m_ch,RS2_FORMAT_Y8,m_cf); auto p=m_pipeline->start(c); m_scale=p.get_device().first<rs2::depth_sensor>().get_depth_scale(); m_capture=std::thread(&DepthMjpegServer::capture,this); }
#else
        if(m_direct) throw std::runtime_error("librealsense2 unavailable at build time");
#endif
        if(!m_direct) { auto qos=rclcpp::SensorDataQoS().keep_last(1); m_depthSub=create_subscription<sensor_msgs::msg::Image>(m_depthTopic,qos,[this](sensor_msgs::msg::Image::ConstSharedPtr x){onDepth(*x,.001);}); m_colorSub=create_subscription<sensor_msgs::msg::Image>(m_colorTopic,qos,[this](sensor_msgs::msg::Image::ConstSharedPtr x){onColor(*x);}); m_i1Sub=create_subscription<sensor_msgs::msg::Image>(m_infra1Topic,qos,[this](sensor_msgs::msg::Image::ConstSharedPtr x){onMono(*x,Stream::Infra1);}); m_i2Sub=create_subscription<sensor_msgs::msg::Image>(m_infra2Topic,qos,[this](sensor_msgs::msg::Image::ConstSharedPtr x){onMono(*x,Stream::Infra2);}); }
        m_server=std::thread(&DepthMjpegServer::serve,this); RCLCPP_INFO(get_logger(),"D435i MJPEG streams available on port %u",m_port);
    }
    ~DepthMjpegServer() override { m_running=false; for(auto &f:m_frames) f.cv.notify_all();
#ifdef DUOJIN_HAS_REALSENSE2
        if(m_pipeline) { try { m_pipeline->stop(); } catch(...) {} } if(m_capture.joinable()) m_capture.join();
#endif
        const int fd=m_listener.exchange(-1); if(fd>=0) ::shutdown(fd,SHUT_RDWR); if(m_server.joinable()) m_server.join();
        { std::lock_guard lock(m_clientsMutex); for(const int client:m_clientSockets) if(client>=0) ::shutdown(client,SHUT_RDWR); }
        for(auto &thread:m_clientThreads) if(thread.joinable()) thread.join(); if(fd>=0) ::close(fd); }
private:
    struct Frame { std::mutex mutex; std::condition_variable cv; std::vector<std::uint8_t> jpeg; std::uint64_t generation=0; };
    struct ViewerGuard {
        explicit ViewerGuard(std::atomic<std::uint32_t> &viewers) : m_viewers(viewers) {
            m_viewers.fetch_add(1, std::memory_order_relaxed);
        }
        ~ViewerGuard() { m_viewers.fetch_sub(1, std::memory_order_relaxed); }
        std::atomic<std::uint32_t> &m_viewers;
    };
    bool wanted(Stream s) const { return m_viewers[ix(s)].load(std::memory_order_relaxed) != 0; }
    void publish(Stream s,const std::vector<std::uint8_t> &rgb,int w,int h) { if(!wanted(s))return; const auto t=std::chrono::steady_clock::now(); auto &last=m_last[ix(s)]; if(last.time_since_epoch().count()&&t-last<m_period)return; std::vector<std::uint8_t> data; if(!wanted(s)||!encode(rgb,w,h,m_quality,&data)||!wanted(s))return; auto &f=m_frames[ix(s)]; {std::lock_guard lock(f.mutex);f.jpeg=std::move(data);++f.generation;} last=t; f.cv.notify_all(); }
    void publishColor(const std::vector<std::uint8_t> &rgb,int w,int h) { publish(Stream::Color,rgb,w,h); }
    void publishDepth(const std::vector<std::uint8_t> &rgb,int w,int h) { publish(Stream::Depth,rgb,w,h); }
    void onColor(const sensor_msgs::msg::Image &im) { if(!wanted(Stream::Color)||im.width==0||im.height==0||im.step<im.width*3||im.data.size()<static_cast<std::size_t>(im.step)*im.height)return; const bool bgr=im.encoding==sensor_msgs::image_encodings::BGR8; if(im.encoding!=sensor_msgs::image_encodings::RGB8&&!bgr)return; std::vector<std::uint8_t> rgb(static_cast<std::size_t>(im.width*im.height*3)); for(std::uint32_t y=0;y<im.height;++y)for(std::uint32_t x=0;x<im.width;++x){const auto *s=im.data.data()+y*im.step+x*3;auto *p=rgb.data()+(y*im.width+x)*3;p[0]=s[bgr?2:0];p[1]=s[1];p[2]=s[bgr?0:2];} publishColor(rgb,im.width,im.height); }
    void onMono(const sensor_msgs::msg::Image &im,Stream s) { if(!wanted(s)||im.width==0||im.height==0||im.step<im.width||im.data.size()<static_cast<std::size_t>(im.step)*im.height)return; std::vector<std::uint8_t> rgb(static_cast<std::size_t>(im.width*im.height*3)); for(std::uint32_t y=0;y<im.height;++y)for(std::uint32_t x=0;x<im.width;++x){auto *p=rgb.data()+(y*im.width+x)*3;p[0]=p[1]=p[2]=im.data[y*im.step+x];} publish(s,rgb,im.width,im.height); }
    void onDepth(const sensor_msgs::msg::Image &im,double scale) { if(!wanted(Stream::Depth))return; const bool u16=im.encoding==sensor_msgs::image_encodings::TYPE_16UC1||im.encoding==sensor_msgs::image_encodings::MONO16, f32=im.encoding==sensor_msgs::image_encodings::TYPE_32FC1; const std::size_t bpp=u16?2:4; if((!u16&&!f32)||im.width==0||im.height==0||im.step<im.width*bpp||im.data.size()<static_cast<std::size_t>(im.step)*im.height)return; const int w=std::min(static_cast<int>(im.width),m_width),h=std::max(1,static_cast<int>(std::lround(static_cast<double>(im.height)*w/im.width))); std::vector<std::uint8_t> rgb(static_cast<std::size_t>(w*h*3)); for(int y=0;y<h;++y)for(int x=0;x<w;++x){const auto sx=static_cast<std::uint32_t>(static_cast<std::uint64_t>(x)*im.width/w),sy=static_cast<std::uint32_t>(static_cast<std::uint64_t>(y)*im.height/h);const auto *p=im.data.data()+sy*im.step+sx*bpp;std::uint32_t u=0;float z=0;std::memcpy(u16?reinterpret_cast<void*>(&u):reinterpret_cast<void*>(&z),p,bpp);const double d=u16?u*scale:z;if(std::isfinite(d)&&d>=m_min&&d<=m_max)depthColor((d-m_min)/(m_max-m_min),rgb.data()+(y*w+x)*3);} publishDepth(rgb,w,h); }
#ifdef DUOJIN_HAS_REALSENSE2
    void capture() { rs2::pointcloud pc; while(m_running)try{auto fs=m_pipeline->wait_for_frames(1000);auto d=fs.get_depth_frame();auto c=fs.get_color_frame();auto a=fs.get_infrared_frame(1);auto b=fs.get_infrared_frame(2);if(c&&wanted(Stream::Color))publishColor(copyColor(c),c.get_width(),c.get_height());if(a&&wanted(Stream::Infra1))publishMono(a,Stream::Infra1);if(b&&wanted(Stream::Infra2))publishMono(b,Stream::Infra2);if(d&&wanted(Stream::Depth)){std::vector<std::uint8_t> z(static_cast<std::size_t>(d.get_width()*d.get_height()*3));const auto *p=static_cast<const std::uint16_t*>(d.get_data());for(int i=0;i<d.get_width()*d.get_height();++i){const double v=p[i]*m_scale;if(v>=m_min&&v<=m_max)depthColor((v-m_min)/(m_max-m_min),z.data()+i*3);}publishDepth(z,d.get_width(),d.get_height());}if(d&&wanted(Stream::PointCloud)){auto pts=pc.calculate(d);publishPoints(pts);}}catch(const rs2::error &e){if(m_running)RCLCPP_WARN_THROTTLE(get_logger(),*get_clock(),5000,"D435 capture failed: %s",e.what());} }
    std::vector<std::uint8_t> copyColor(const rs2::video_frame &f){const int w=f.get_width(),h=f.get_height();std::vector<std::uint8_t> r(static_cast<std::size_t>(w*h*3));std::memcpy(r.data(),f.get_data(),r.size());return r;}
    void publishMono(const rs2::video_frame &f,Stream s){const int w=f.get_width(),h=f.get_height();const auto *q=static_cast<const std::uint8_t*>(f.get_data());std::vector<std::uint8_t> r(static_cast<std::size_t>(w*h*3));for(int i=0;i<w*h;++i)r[i*3]=r[i*3+1]=r[i*3+2]=q[i];publish(s,r,w,h);}
    void publishPoints(const rs2::points &pts){const int w=std::min(m_width,960),h=w*9/16;std::vector<std::uint8_t> r(static_cast<std::size_t>(w*h*3));const auto *v=pts.get_vertices();for(std::size_t i=0;i<pts.size();++i){if(!std::isfinite(v[i].x)||!std::isfinite(v[i].y)||!std::isfinite(v[i].z)||v[i].z<=.05f)continue;const int x=w/2+static_cast<int>(v[i].x/v[i].z*w*.8f),y=h-static_cast<int>(v[i].y/v[i].z*h*.8f)-1;if(x>=0&&x<w&&y>=0&&y<h){auto *p=r.data()+(y*w+x)*3;p[0]=40;p[1]=220;p[2]=255;}}publish(Stream::PointCloud,r,w,h);}
#endif
    void serve(){const int fd=::socket(AF_INET,SOCK_STREAM|SOCK_CLOEXEC,0);if(fd<0)return;m_listener=fd;int reuse=1;::setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&reuse,sizeof(reuse));sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(m_port);if(::inet_pton(AF_INET,m_addr.c_str(),&a.sin_addr)!=1||::bind(fd,reinterpret_cast<sockaddr*>(&a),sizeof(a))!=0||::listen(fd,8)!=0){::close(fd);m_listener=-1;return;}while(m_running){pollfd p{fd,POLLIN,0};if(::poll(&p,1,200)<=0)continue;const int client=::accept4(fd,nullptr,nullptr,SOCK_CLOEXEC);if(client<0)continue;timeval timeout{2,0};::setsockopt(client,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout));::setsockopt(client,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));{std::lock_guard lock(m_clientsMutex);m_clientSockets.push_back(client);}m_clientThreads.emplace_back([this,client]{handle(client);::shutdown(client,SHUT_RDWR);::close(client);std::lock_guard lock(m_clientsMutex);const auto it=std::find(m_clientSockets.begin(),m_clientSockets.end(),client);if(it!=m_clientSockets.end())*it=-1;});}}
    void handle(int client){char b[2048]{};const auto n=::recv(client,b,sizeof(b)-1,0);if(n<=0)return;const std::string req(b,static_cast<std::size_t>(n));if(req.rfind("GET /health ",0)==0){const std::string body="{\"streams\":true}\n";sendText(client,"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "+std::to_string(body.size())+"\r\n\r\n"+body);return;}Stream s=Stream::Count;for(std::size_t i=0;i<N;++i)if(req.rfind(std::string("GET ")+path(static_cast<Stream>(i))+" ",0)==0)s=static_cast<Stream>(i);if(s==Stream::Count){sendText(client,"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n");return;}ViewerGuard viewer(m_viewers[ix(s)]);auto &f=m_frames[ix(s)];std::uint64_t sent=0;{std::lock_guard lock(f.mutex);sent=f.generation;}if(!sendText(client,"HTTP/1.1 200 OK\r\nContent-Type: multipart/x-mixed-replace; boundary=l1w-frame\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"))return;while(m_running){std::vector<std::uint8_t> image;{std::unique_lock lock(f.mutex);f.cv.wait_for(lock,500ms,[&]{return !m_running||f.generation!=sent;});if(!m_running)return;if(f.generation==sent||f.jpeg.empty())continue;sent=f.generation;image=f.jpeg;}const std::string h="--l1w-frame\r\nContent-Type: image/jpeg\r\nContent-Length: "+std::to_string(image.size())+"\r\n\r\n";if(!sendText(client,h)||!sendAll(client,image.data(),image.size())||!sendText(client,"\r\n"))return;}}
    std::string m_depthTopic,m_colorTopic,m_infra1Topic,m_infra2Topic,m_addr;bool m_direct=true;std::uint16_t m_port=46020;double m_min=.2,m_max=5.,m_fps=15.,m_scale=.001;int m_width=1280,m_cw=1280,m_ch=720,m_cf=6,m_quality=78;std::chrono::duration<double> m_period{1./15.};std::array<std::chrono::steady_clock::time_point,N> m_last{};std::array<Frame,N> m_frames;std::array<std::atomic<std::uint32_t>,N> m_viewers{};rclcpp::Subscription<sensor_msgs::msg::Image>::SharedPtr m_depthSub,m_colorSub,m_i1Sub,m_i2Sub;
#ifdef DUOJIN_HAS_REALSENSE2
    std::unique_ptr<rs2::pipeline> m_pipeline;std::thread m_capture;
#endif
    std::atomic<bool> m_running{false};std::atomic<int> m_listener{-1};std::thread m_server;std::mutex m_clientsMutex;std::vector<int> m_clientSockets;std::vector<std::thread> m_clientThreads;
};
int main(int argc,char **argv){rclcpp::init(argc,argv);try{rclcpp::spin(std::make_shared<DepthMjpegServer>());}catch(const std::exception &e){std::fprintf(stderr,"D435 stream failed: %s\n",e.what());rclcpp::shutdown();return 1;}rclcpp::shutdown();return 0;}

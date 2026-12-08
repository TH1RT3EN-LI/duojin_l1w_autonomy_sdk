#include "fake_robot_sdk.h"
#include <zsl-1w/highlevel.h>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::mutex eventMutex;
std::vector<std::string> recorded;
bool failPassive = false;
bool failStop = false;
bool failStand = false;
bool failMotion = false;
bool connected = true;
bool failCancelCrawl = false;
fake_sdk::Velocity crawlVelocity{};
void record(const std::string &value) {
    std::lock_guard<std::mutex> lock(eventMutex);
    recorded.push_back(value);
}
std::uint32_t motion(const char *name, float x, float y, float yaw) {
    if (x != 0 || y != 0 || yaw != 0) {
        std::lock_guard<std::mutex> lock(eventMutex);
        if (failMotion) { failMotion = false; recorded.push_back(std::string(name) + ":rejected"); return 12295; }
    }
    if (x == 0 && y == 0 && yaw == 0) {
        std::lock_guard<std::mutex> lock(eventMutex);
        if (failStop) {
            failStop = false;
            recorded.push_back(std::string(name) + ":stop:throw");
            throw std::runtime_error("injected stop failure");
        }
    }
    record(std::string(name) + ((x == 0 && y == 0 && yaw == 0) ? ":stop" : ":move"));
    return 0;
}
}
namespace fake_sdk {
Velocity lastCrawl() { std::lock_guard<std::mutex> lock(eventMutex); return crawlVelocity; }
std::vector<std::string> events() {
    std::lock_guard<std::mutex> lock(eventMutex);
    return recorded;
}
void reset() { std::lock_guard<std::mutex> lock(eventMutex); recorded.clear(); failPassive = false; failStop = false; failStand = false; failMotion = false; connected = true; failCancelCrawl = false; }
void failNextPassive() { std::lock_guard<std::mutex> lock(eventMutex); failPassive = true; }
void failNextStop() { std::lock_guard<std::mutex> lock(eventMutex); failStop = true; }
void failNextStand() { std::lock_guard<std::mutex> lock(eventMutex); failStand = true; }
void failNextMotion() { std::lock_guard<std::mutex> lock(eventMutex); failMotion = true; }
void setConnected(bool value) { std::lock_guard<std::mutex> lock(eventMutex); connected = value; }
void failNextCancelCrawl() { std::lock_guard<std::mutex> lock(eventMutex); failCancelCrawl = true; }
}
namespace mc_sdk::zsl_1w {
HighLevel::HighLevel() = default;
HighLevel::~HighLevel() = default;
void HighLevel::initRobot(const std::string &, int, const std::string &) { record("init"); }
bool HighLevel::checkConnect() { std::lock_guard<std::mutex> lock(eventMutex); return connected; }
std::uint32_t HighLevel::standUp() {
    std::lock_guard<std::mutex> lock(eventMutex);
    if (failStand) { failStand = false; recorded.push_back("stand:rejected"); return 12295; }
    recorded.push_back("stand"); return 0;
}
std::uint32_t HighLevel::move(float x, float y, float yaw) { return motion("normal", x, y, yaw); }
std::uint32_t HighLevel::lieDown() { record("lie_down"); return 0; }
std::uint32_t HighLevel::crawl(float x, float y, float yaw) {
    { std::lock_guard<std::mutex> lock(eventMutex); crawlVelocity = {x, y, yaw}; }
    return motion("crawl", x, y, yaw);
}
std::uint32_t HighLevel::climb(float x, float y, float yaw) { return motion("climb", x, y, yaw); }
void HighLevel::cancelCrawl() {
    { std::lock_guard<std::mutex> lock(eventMutex); if (failCancelCrawl) { failCancelCrawl = false; recorded.push_back("cancel_crawl:throw"); throw std::runtime_error("injected cancel failure"); } }
    record("cancel_crawl");
}
void HighLevel::cancelClimb() { record("cancel_climb"); }
std::uint32_t HighLevel::passive() {
    { std::lock_guard<std::mutex> lock(eventMutex); if (failPassive) { failPassive = false; recorded.push_back("passive:throw"); throw std::runtime_error("injected passive failure"); } }
    record("passive"); return 0;
}
std::uint32_t HighLevel::getBatteryPower() { return 84; }
std::uint32_t HighLevel::getCurrentCtrlmode() { return 0; }
std::vector<float> HighLevel::getRPY() { return {}; }
std::vector<float> HighLevel::getBodyVelocity() { return {}; }
std::vector<float> HighLevel::getLegAbadJoint() { return {}; }
std::vector<float> HighLevel::getLegHipJoint() { return {}; }
std::vector<float> HighLevel::getLegKneeJoint() { return {}; }
std::vector<float> HighLevel::getLegFootJoint() { return {}; }
}

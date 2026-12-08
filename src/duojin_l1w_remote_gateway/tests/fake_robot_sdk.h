#pragma once
#include <string>
#include <vector>
namespace fake_sdk {
struct Velocity { float x, y, yaw; };
Velocity lastCrawl();
std::vector<std::string> events();
void reset();
void failNextPassive();
void failNextStop();
void failNextStand();
void failNextMotion();
void setConnected(bool connected);
void failNextCancelCrawl();
}

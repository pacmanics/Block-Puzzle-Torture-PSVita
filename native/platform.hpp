#pragma once
#include "input.hpp"
namespace vita {
class Devices {
  Range x{}, y{};
  Shortcuts shortcuts;
  bool touch = false;

public:
  Devices();
  ~Devices();
  Devices(const Devices &) = delete;
  Devices &operator=(const Devices &) = delete;
  Sample poll();
};
} // namespace vita

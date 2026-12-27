#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::was_koche_ich {

// The pick and the filters live here, so the tile and the card show the same thing.
class WasKocheIch : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  bool fits(int i) const;
  int count() const;
  void roll();
  void roll_salad();
  const char *dish_name() const;
  const char *dish_category() const;
  const char *salad_name() const;

  int dish{-1};
  int salad{-1};
  uint8_t want{0};
  uint8_t avoid{0};
  uint16_t cats{0};
  bool with_salad{false};

 private:
  bool salad_fits_(int i) const;
};

}  // namespace esphome::was_koche_ich

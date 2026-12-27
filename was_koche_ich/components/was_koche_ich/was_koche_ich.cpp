#include "was_koche_ich.h"
#include "dishes.h"
#include "esphome/core/helpers.h"
#include <algorithm>
#include <string>

namespace esphome::was_koche_ich {

using tessera::Font;
using tessera::Tone;
namespace ui = tessera::ui;

bool WasKocheIch::fits(int i) const {
  const Dish &d = DISHES[i];
  return (cats == 0 || (cats & (1 << d.cat))) && (d.flags & want) == want && (d.flags & avoid) == 0;
}

int WasKocheIch::count() const {
  int n = 0;
  for (int i = 0; i < DISH_COUNT; i++) n += fits(i);
  return n;
}

// Exclusions and "vegetarian" count for the salad too.
bool WasKocheIch::salad_fits_(int i) const {
  return (SALADS[i].flags & avoid) == 0 && (!(want & 1) || (SALADS[i].flags & 1));
}

// A random entry that fits, not the one shown if there is another.
template<typename F> static int pick(int size, int old, F ok) {
  int n = 0;
  for (int i = 0; i < size; i++) n += i != old && ok(i);
  if (n == 0) return old >= 0 && ok(old) ? old : -1;
  int k = random_uint32() % n;
  for (int i = 0; i < size; i++)
    if (i != old && ok(i) && k-- == 0) return i;
  return -1;
}

void WasKocheIch::roll() {
  dish = pick(DISH_COUNT, dish, [this](int i) { return fits(i); });
  roll_salad();
}
void WasKocheIch::roll_salad() {
  salad = pick(SALAD_COUNT, salad, [this](int i) { return salad_fits_(i); });
}
const char *WasKocheIch::dish_name() const { return dish < 0 ? "" : DISHES[dish].name; }
const char *WasKocheIch::dish_category() const { return dish < 0 ? "" : CAT_NAMES[DISHES[dish].cat]; }
const char *WasKocheIch::salad_name() const { return with_salad && dish >= 0 && salad >= 0 ? SALADS[salad].name : ""; }

static void place(lv_obj_t *o, int x, int y, int w, int h) {
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h < 1 ? 1 : h);
}

static void hide(lv_obj_t *o, bool hidden) {
  if (hidden)
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
}

// The tile: category, dish and salad. A tap opens the card.
class DishTile : public tessera::Tile {
 public:
  explicit DishTile(WasKocheIch *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    tile_ = c.tile;
    const int small = ui::line_height(Font::BODY), line = ui::line_height(Font::TITLE);
    const bool roomy_tile = c.height >= line * 2 + small * 2;
    cat_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    name_ = ui::text(c.parent, Font::TITLE, theme::INK);
    salad_ = ui::text(c.parent, Font::BODY, theme::INK_SOFT);
    const int top = roomy_tile ? small : 0;
    const int bottom = roomy_tile ? small * 2 : 0;
    place(cat_, 0, 0, c.width, small);
    place(name_, 0, top, c.width, std::max(1, (c.height - top - bottom) / line) * line);
    place(salad_, 0, c.height - small * 2, c.width, small * 2);
    hide(cat_, !roomy_tile);
    hide(salad_, !roomy_tile);
  }

  void on_state(JsonObjectConst data) override {}

  void on_tick(uint32_t epoch) override {
    ui::set_text(cat_, std::string(plugin_->dish_category()));
    ui::set_text(name_, std::string(plugin_->dish < 0 ? plugin_->text("title") : plugin_->dish_name()));
    std::string s = plugin_->salad_name();
    if (!s.empty()) s = "+ " + s;
    ui::set_text(salad_, s);
  }

  void on_theme() override {
    ui::set_color(cat_, theme::MUTED);
    ui::set_color(name_, theme::INK);
    ui::set_color(salad_, theme::INK_SOFT);
  }

  void on_tap() override { tessera::open_card(plugin_->plugin_id(), "pick", "", tile_); }

 private:
  WasKocheIch *plugin_;
  int tile_{-1};
  lv_obj_t *cat_{}, *name_{}, *salad_{};
};

// The card: the pick on top, keys below. A second view holds the categories.
class PickCard : public tessera::Card {
  static constexpr int INGREDIENTS = 8;
  static constexpr int SALAD = 8, ROLL = 9, CATEGORIES = 10, RESET = 11;
  static constexpr int FIRST_CAT = 12, ALL = FIRST_CAT + CATS, DONE = ALL + 1, KEYS = DONE + 1;
  struct Key {
    lv_obj_t *box, *label;
    int x, y, w, h;
  };

 public:
  explicit PickCard(WasKocheIch *plugin) : plugin_(plugin) {}

  void open(const tessera::CardContext &c) override {
    const int gap = ui::px(6);
    const int small = ui::line_height(Font::BODY), line = ui::line_height(Font::TITLE);
    const int kh = std::min<int>(ui::mm(8), (c.height * 62 / 100 - 4 * gap) / 5);
    const int top = c.height - 5 * kh - 4 * gap;  // where the keys begin
    const int third = (c.width - 2 * gap) / 3, half = (c.width - gap) / 2;

    cat_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    place(cat_, 0, 0, c.width, small);
    name_ = ui::text(c.parent, Font::TITLE, theme::INK);
    place(name_, 0, small, c.width, std::max(1, (top - gap - 2 * small) / line) * line);
    salad_ = ui::label(c.parent, Font::BODY, theme::INK_SOFT);
    place(salad_, 0, top - gap - small, c.width, small);

    make_(c.parent, ROLL, 0, top, c.width, kh);
    for (int i = 0; i <= SALAD; i++)
      make_(c.parent, i, (i % 3) * (third + gap), top + (1 + i / 3) * (kh + gap), third, kh);
    make_(c.parent, CATEGORIES, 0, top + 4 * (kh + gap), half, kh);
    make_(c.parent, RESET, half + gap, top + 4 * (kh + gap), half, kh);

    const int rows = (CATS + 3) / 2;
    const int ch = std::min<int>(ui::mm(9), (c.height - (rows - 1) * gap) / rows);
    for (int i = FIRST_CAT; i < KEYS; i++) {
      const int n = i - FIRST_CAT;
      make_(c.parent, i, (n % 2) * (half + gap), (n / 2) * (ch + gap), half, ch);
    }

    if (plugin_->dish < 0) plugin_->roll();
    paint_();
  }

  void on_state(JsonObjectConst data) override {}
  void on_tick(uint32_t epoch) override {}
  void on_theme() override { paint_(); }

  void on_tap() override {
    const auto p = tessera::tap_point();
    for (int i = 0; i < KEYS; i++) {
      const Key &k = keys_[i];
      if (visible_(i) && p.x >= k.x && p.x < k.x + k.w && p.y >= k.y && p.y < k.y + k.h) {
        press_(i);
        return;
      }
    }
  }

  // Back from the categories goes to the pick first.
  bool on_back() override {
    if (!categories_) return false;
    leave_categories_();
    return true;
  }

 private:
  bool visible_(int i) const { return (i >= FIRST_CAT) == categories_; }

  void make_(lv_obj_t *parent, int i, int x, int y, int w, int h) {
    Key &k = keys_[i];
    k = {ui::block(parent, theme::RAISED), ui::label(parent, Font::BODY, theme::INK), x, y, w, h};
    place(k.box, x, y, w, h);
    const int lh = ui::line_height(Font::BODY);
    place(k.label, x, y + (h - lh) / 2, w, lh);
    lv_obj_set_style_text_align(k.label, LV_TEXT_ALIGN_CENTER, 0);
  }

  void leave_categories_() {
    categories_ = false;
    if (plugin_->dish < 0 || !plugin_->fits(plugin_->dish)) plugin_->roll();
    paint_();
  }

  void press_(int i) {
    if (i < INGREDIENTS) {
      const uint8_t bit = 1 << i;  // neutral -> with -> without -> neutral
      if (plugin_->want & bit) {
        plugin_->want &= ~bit;
        plugin_->avoid |= bit;
      } else if (plugin_->avoid & bit) {
        plugin_->avoid &= ~bit;
      } else {
        plugin_->want |= bit;
      }
      if (plugin_->dish < 0 || !plugin_->fits(plugin_->dish)) plugin_->roll();
      plugin_->roll_salad();
    } else if (i == SALAD) {
      plugin_->with_salad = !plugin_->with_salad;
    } else if (i == ROLL) {
      plugin_->roll();
    } else if (i == CATEGORIES) {
      categories_ = true;
    } else if (i == RESET) {
      plugin_->want = plugin_->avoid = 0;
      plugin_->cats = 0;
      plugin_->roll();
    } else if (i == ALL) {
      plugin_->cats = 0;
    } else if (i == DONE) {
      leave_categories_();
      tessera::refresh();
      return;
    } else {
      plugin_->cats ^= 1 << (i - FIRST_CAT);
    }
    paint_();
    tessera::refresh();
  }

  void style_(int i, const std::string &text, int state) {  // 0 plain, 1 on, 2 excluded
    const auto fill = state == 1 ? theme::ACCENT : state == 2 ? theme::TRACK : theme::RAISED;
    const auto ink = state == 1 ? theme::ON_ACCENT : state == 2 ? theme::MUTED : theme::INK;
    ui::set_fill(keys_[i].box, Tone::NORMAL, fill);
    ui::set_text(keys_[i].label, text);
    ui::set_color(keys_[i].label, ink);
  }

  std::string word_(const char *key) const { return plugin_->text(key); }

  void paint_() {
    static const char *const ING[INGREDIENTS] = {"veg", "meat", "fish", "egg", "cheese", "potato", "noodle", "rice"};
    for (int i = 0; i < INGREDIENTS; i++) {
      const int state = plugin_->want & (1 << i) ? 1 : plugin_->avoid & (1 << i) ? 2 : 0;
      const std::string prefix = state == 1 ? word_("with") + " " : state == 2 ? word_("without") + " " : "";
      style_(i, prefix + word_(ING[i]), state);
    }
    style_(SALAD, word_("salad"), plugin_->with_salad ? 1 : 0);
    style_(ROLL, word_("roll") + " (" + std::to_string(plugin_->count()) + ")", 1);
    style_(CATEGORIES, word_("categories"), plugin_->cats ? 1 : 0);
    style_(RESET, word_("reset"), 0);
    for (int i = 0; i < CATS; i++) style_(FIRST_CAT + i, CAT_NAMES[i], plugin_->cats & (1 << i) ? 1 : 0);
    style_(ALL, word_("all"), plugin_->cats ? 0 : 1);
    style_(DONE, word_("done"), 0);
    for (int i = 0; i < KEYS; i++) {
      hide(keys_[i].box, !visible_(i));
      hide(keys_[i].label, !visible_(i));
    }

    const bool found = plugin_->dish >= 0;
    ui::set_text(cat_, std::string(plugin_->dish_category()));
    ui::set_text(name_, std::string(found ? plugin_->dish_name() : plugin_->text("none")));
    std::string s = plugin_->salad_name();
    if (!s.empty()) s = "+ " + s;
    ui::set_text(salad_, s);
    ui::set_color(cat_, theme::MUTED);
    ui::set_color(name_, theme::INK);
    ui::set_color(salad_, theme::INK_SOFT);
    hide(cat_, categories_);
    hide(name_, categories_);
    hide(salad_, categories_);
  }

  WasKocheIch *plugin_;
  bool categories_{false};
  Key keys_[KEYS]{};
  lv_obj_t *cat_{}, *name_{}, *salad_{};
};

void WasKocheIch::setup() {
  add_tile("dish", [this]() { return new DishTile(this); });
  add_card("pick", [this]() { return new PickCard(this); }, true);
}

}  // namespace esphome::was_koche_ich

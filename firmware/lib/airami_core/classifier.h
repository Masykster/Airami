#pragma once

#include <cstdint>

#include "params.h"
#include "wrs.h"

namespace airami {

constexpr uint8_t N_FEATURES = 5;
constexpr uint8_t N_CLASSES = 3;

// Non-owning view over Flash-resident Random Forest tables (0 bytes heap).
struct ForestModel {
  const char* version;
  bool synthetic;
  uint16_t n_trees;
  uint8_t n_classes;
  const int8_t* feature;
  const float* threshold;
  const int16_t* left;
  const int16_t* right;
  const float* probs;
  const uint16_t* tree_node_offset;
  const uint16_t* tree_leaf_offset;
};

struct Prediction {
  Status label = Status::AMAN;
  float confidence = 0.0f;
  float probabilities[N_CLASSES]{0.0f, 0.0f, 0.0f};
};

// x: {temperature, humidity, sg, sd, sv}
inline Prediction predict_forest(const ForestModel& model, const float x[N_FEATURES]) {
  double totals[N_CLASSES] = {0.0, 0.0, 0.0};
  const uint8_t n_classes = model.n_classes;

  for (uint16_t t = 0; t < model.n_trees; ++t) {
    const uint16_t node_base = model.tree_node_offset[t];
    int16_t node = 0;
    while (model.feature[node_base + node] >= 0) {
      const int8_t feat = model.feature[node_base + node];
      node = (x[feat] <= model.threshold[node_base + node])
                 ? model.left[node_base + node]
                 : model.right[node_base + node];
    }
    const uint32_t leaf_row =
        static_cast<uint32_t>(model.tree_leaf_offset[t]) +
        static_cast<uint32_t>(model.left[node_base + node]);
    const uint32_t prob_offset = leaf_row * n_classes;
    for (uint8_t c = 0; c < n_classes; ++c) {
      totals[c] += static_cast<double>(model.probs[prob_offset + c]);
    }
  }

  Prediction out;
  const double inv_trees = (model.n_trees > 0) ? (1.0 / static_cast<double>(model.n_trees)) : 0.0;
  uint8_t best = 0;
  for (uint8_t c = 0; c < N_CLASSES; ++c) {
    out.probabilities[c] = static_cast<float>(totals[c] * inv_trees);
    if (c > 0 && out.probabilities[c] > out.probabilities[best]) {
      best = c;
    }
  }
  out.label = static_cast<Status>(best);
  out.confidence = out.probabilities[best];
  return out;
}

// Kenaikan status langsung diterapkan demi keselamatan.
// Penurunan status menunggu CONFIRM_READINGS prediksi berturut-turut agar
// servo, fan, dan buzzer tidak berkedip di perbatasan dua kelas.
class Debouncer {
 public:
  explicit Debouncer(uint8_t confirm_readings = CONFIRM_READINGS)
      : confirm_readings_(confirm_readings) {}

  Status update(Status current, Status predicted) {
    if (static_cast<uint8_t>(predicted) >= static_cast<uint8_t>(current)) {
      has_pending_ = false;
      pending_count_ = 0;
      return predicted;
    }
    if (has_pending_ && predicted == pending_status_) {
      ++pending_count_;
    } else {
      has_pending_ = true;
      pending_status_ = predicted;
      pending_count_ = 1;
    }
    if (pending_count_ >= confirm_readings_) {
      has_pending_ = false;
      pending_count_ = 0;
      return predicted;
    }
    return current;
  }

  void reset() {
    has_pending_ = false;
    pending_count_ = 0;
  }

 private:
  uint8_t confirm_readings_;
  bool has_pending_ = false;
  Status pending_status_ = Status::AMAN;
  uint8_t pending_count_ = 0;
};

}  // namespace airami

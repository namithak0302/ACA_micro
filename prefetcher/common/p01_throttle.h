#ifndef P01_THROTTLE_H
#define P01_THROTTLE_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>

#include "dpc_api.h"

namespace p01
{

enum class ThrottleMode : uint8_t {
  NO_THROTTLE = 0,
  FIXED_CAP = 1,
  FDP = 2,          // Srinath et al., HPCA 2007 (Feedback-Directed Prefetching)
  BA_ADAPTIVE = 3,  // P01 Bandwidth-Adaptive (Accuracy + DRAM RQ Occ + BW + Lateness)
  BA_QUEUE_ONLY = 4,// Signal ablation: DRAM RQ Occ + BW only
  BA_ACC_ONLY = 5   // Signal ablation: Prefetch accuracy only
};

struct ThrottleConfig {
  ThrottleMode mode = ThrottleMode::BA_ADAPTIVE;
  uint8_t max_degree = 4;
  uint8_t fixed_cap = 2;
  uint32_t epoch_insts = 250000;

  // Thresholds in Q0.8 fixed-point (0..255 maps to 0.0..0.996)
  uint8_t acc_low_q8 = 77;     // ~0.30
  uint8_t acc_high_q8 = 166;   // ~0.65
  uint8_t p_low_q8 = 64;       // ~0.25
  uint8_t p_med_q8 = 96;       // ~0.375
  uint8_t p_high_q8 = 141;     // ~0.55
  uint8_t p_crit_q8 = 192;     // ~0.75
  uint8_t late_high_q8 = 64;   // ~0.25
  uint8_t bw_weight_q8 = 128;  // 0.50 BW + 0.50 DRAM RQ occupancy
};

// 24-bit entry (3 bytes packed logically: 23-bit tag + 1-bit valid)
struct InflightEntry {
  uint32_t tag : 23;
  uint32_t valid : 1;
};

class ThrottleController
{
public:
  static constexpr std::size_t INFLIGHT_ENTRIES = 64;
  static constexpr std::size_t INFLIGHT_BYTES = INFLIGHT_ENTRIES * 3; // 24 bits/entry = 192 B
  static constexpr std::size_t SCALAR_STATE_BYTES = 40;               // Epoch counters + EWMA + deg_cap

  static constexpr std::size_t storage_bytes() noexcept { return INFLIGHT_BYTES + SCALAR_STATE_BYTES; }

  explicit ThrottleController(ThrottleConfig cfg = {})
      : cfg_(cfg),
        deg_cap_(cfg.mode == ThrottleMode::FIXED_CAP ? std::min(cfg.fixed_cap, cfg.max_degree) : cfg.max_degree),
        fdp_level_(3)
  {
    inflight_.fill(InflightEntry{0u, 0u});
  }

  void on_access(uint64_t line_addr, bool is_demand, bool cache_hit, bool useful_prefetch, uint32_t cpu_id)
  {
    if (useful_prefetch) {
      ++pf_useful_epoch_;
      ++total_useful_;
    }

    if (is_demand && !cache_hit) {
      const uint32_t idx = static_cast<uint32_t>(line_addr & (INFLIGHT_ENTRIES - 1));
      const uint32_t tag = static_cast<uint32_t>((line_addr >> 6) & 0x7FFFFFu);
      if (inflight_[idx].valid && inflight_[idx].tag == tag) {
        ++pf_late_epoch_;
        ++total_late_;
      }
    }

    // Sample DRAM bandwidth and DRAM read-queue occupancy from DPC-4 / P01 hardware telemetry
    dram_bw_accum_ += static_cast<uint32_t>(get_dram_bw());
    dram_rq_accum_ += static_cast<uint32_t>(get_dram_rq_occ());
    ++sample_count_;

    const long long retired = get_retired_insts(static_cast<uint8_t>(cpu_id));
    if (retired >= 0) {
      const uint64_t cur_insts = static_cast<uint64_t>(retired);
      if (last_epoch_insts_ == 0) {
        last_epoch_insts_ = cur_insts;
      } else if (cur_insts - last_epoch_insts_ >= cfg_.epoch_insts) {
        update_epoch();
        last_epoch_insts_ = cur_insts;
      }
    }
  }

  void on_issue(uint64_t line_addr)
  {
    ++pf_issued_epoch_;
    ++total_issued_;
    const uint32_t idx = static_cast<uint32_t>(line_addr & (INFLIGHT_ENTRIES - 1));
    const uint32_t tag = static_cast<uint32_t>((line_addr >> 6) & 0x7FFFFFu);
    inflight_[idx].tag = tag;
    inflight_[idx].valid = 1u;
  }

  void on_fill(uint64_t line_addr, bool is_prefetch)
  {
    if (!is_prefetch) {
      return;
    }
    const uint32_t idx = static_cast<uint32_t>(line_addr & (INFLIGHT_ENTRIES - 1));
    const uint32_t tag = static_cast<uint32_t>((line_addr >> 6) & 0x7FFFFFu);
    if (inflight_[idx].valid && inflight_[idx].tag == tag) {
      inflight_[idx].valid = 0u;
    }
  }

  uint8_t current_degree_cap() const noexcept
  {
    if (cfg_.mode == ThrottleMode::NO_THROTTLE) {
      return cfg_.max_degree;
    }
    if (cfg_.mode == ThrottleMode::FIXED_CAP) {
      return std::min(cfg_.fixed_cap, cfg_.max_degree);
    }
    return deg_cap_;
  }

  void print_stats(const char* level_name) const
  {
    const double avg_cap = (epochs_ > 0) ? (static_cast<double>(deg_cap_sum_) / static_cast<double>(epochs_))
                                         : static_cast<double>(deg_cap_);
    std::cout << "[P01_THROTTLE:" << level_name << "] mode=" << static_cast<unsigned>(cfg_.mode)
              << " storage_bytes=" << storage_bytes()
              << " epochs=" << epochs_
              << " avg_deg_cap=" << avg_cap
              << " issued=" << total_issued_
              << " useful=" << total_useful_
              << " late=" << total_late_ << '\n';
  }

private:
  ThrottleConfig cfg_;
  std::array<InflightEntry, INFLIGHT_ENTRIES> inflight_{};

  uint64_t last_epoch_insts_ = 0;
  uint32_t pf_issued_epoch_ = 0;
  uint32_t pf_useful_epoch_ = 0;
  uint32_t pf_late_epoch_ = 0;
  uint32_t dram_bw_accum_ = 0;
  uint32_t dram_rq_accum_ = 0;
  uint32_t sample_count_ = 0;

  uint16_t ewma_acc_q8_ = 160;      // Initialize ~0.625
  uint16_t ewma_pressure_q8_ = 64;  // Initialize ~0.25
  uint16_t ewma_late_q8_ = 0;

  uint8_t deg_cap_ = 4;
  uint8_t fdp_level_ = 3; // 0..4 for FDP
  uint8_t hyst_counter_ = 0;

  // Reporting-only counters (not counted as hardware table state, for final stats print)
  uint64_t epochs_ = 0;
  uint64_t deg_cap_sum_ = 0;
  uint64_t total_issued_ = 0;
  uint64_t total_useful_ = 0;
  uint64_t total_late_ = 0;

  static uint16_t ewma_update(uint16_t prev, uint16_t sample) noexcept
  {
    // 0.5 * prev + 0.5 * sample in Q0.8
    return static_cast<uint16_t>((static_cast<uint32_t>(prev) + static_cast<uint32_t>(sample)) >> 1);
  }

  void update_epoch()
  {
    const uint32_t denom_acc = std::max<uint32_t>(pf_issued_epoch_, 1u);
    const uint16_t raw_acc_q8 = static_cast<uint16_t>(std::min<uint32_t>(255u, (pf_useful_epoch_ * 255u) / denom_acc));

    const uint32_t denom_late = std::max<uint32_t>(pf_useful_epoch_, 1u);
    const uint16_t raw_late_q8 = static_cast<uint16_t>(std::min<uint32_t>(255u, (pf_late_epoch_ * 255u) / denom_late));

    const uint32_t denom_samp = std::max<uint32_t>(sample_count_, 1u);
    // get_dram_bw() and get_dram_rq_occ() are in 0..15; multiply by 17 to map 15 -> 255
    const uint32_t avg_bw_q8 = std::min<uint32_t>(255u, (dram_bw_accum_ * 17u) / denom_samp);
    const uint32_t avg_rq_q8 = std::min<uint32_t>(255u, (dram_rq_accum_ * 17u) / denom_samp);

    const uint32_t w_bw = cfg_.bw_weight_q8;
    const uint32_t w_rq = 256u - w_bw;
    const uint16_t raw_pressure_q8 = static_cast<uint16_t>(std::min<uint32_t>(255u, (w_bw * avg_bw_q8 + w_rq * avg_rq_q8) >> 8));

    if (pf_issued_epoch_ > 0) {
      ewma_acc_q8_ = ewma_update(ewma_acc_q8_, raw_acc_q8);
    }
    ewma_pressure_q8_ = ewma_update(ewma_pressure_q8_, raw_pressure_q8);
    if (pf_useful_epoch_ > 0) {
      ewma_late_q8_ = ewma_update(ewma_late_q8_, raw_late_q8);
    }

    switch (cfg_.mode) {
    case ThrottleMode::NO_THROTTLE:
      deg_cap_ = cfg_.max_degree;
      break;
    case ThrottleMode::FIXED_CAP:
      deg_cap_ = std::min(cfg_.fixed_cap, cfg_.max_degree);
      break;
    case ThrottleMode::FDP:
      step_fdp(raw_acc_q8, raw_late_q8, static_cast<uint16_t>(avg_bw_q8));
      break;
    case ThrottleMode::BA_ADAPTIVE:
      step_ba_adaptive(true, true);
      break;
    case ThrottleMode::BA_QUEUE_ONLY:
      step_ba_adaptive(false, true);
      break;
    case ThrottleMode::BA_ACC_ONLY:
      step_ba_adaptive(true, false);
      break;
    }

    ++epochs_;
    deg_cap_sum_ += deg_cap_;

    pf_issued_epoch_ = 0;
    pf_useful_epoch_ = 0;
    pf_late_epoch_ = 0;
    dram_bw_accum_ = 0;
    dram_rq_accum_ = 0;
    sample_count_ = 0;
  }

  void step_fdp(uint16_t acc_q8, uint16_t late_q8, uint16_t bw_q8)
  {
    // Srinath et al. HPCA 2007 inspired 5-level feedback-directed stepping:
    // A_HIGH=0.75 (191), A_LOW=0.40 (102), L_THRESH=0.05 (13), BW_THRESH=0.65 (166)
    const bool high_acc = (acc_q8 >= 191u);
    const bool low_acc = (acc_q8 < 102u);
    const bool high_late = (late_q8 >= 13u);
    const bool high_bw = (bw_q8 >= 166u);

    if (low_acc && high_bw) {
      if (fdp_level_ > 0) {
        --fdp_level_;
      }
    } else if (high_acc && !high_bw && high_late) {
      if (fdp_level_ < 4) {
        ++fdp_level_;
      }
    } else if (!high_acc && high_bw) {
      if (fdp_level_ > 1) {
        --fdp_level_;
      }
    } else if (high_acc && !high_bw) {
      if (fdp_level_ < 4) {
        ++fdp_level_;
      }
    }

    const std::array<uint8_t, 5> level_to_deg = {
        0u,
        1u,
        std::min<uint8_t>(2u, cfg_.max_degree),
        std::min<uint8_t>(3u, cfg_.max_degree),
        cfg_.max_degree};
    deg_cap_ = level_to_deg[fdp_level_];
  }

  void step_ba_adaptive(bool use_acc, bool use_queue)
  {
    const uint16_t acc = use_acc ? ewma_acc_q8_ : 128u;
    const uint16_t press = use_queue ? ewma_pressure_q8_ : 128u;

    if (!use_acc && use_queue) {
      // Queue/BW-only ablation
      if (press >= cfg_.p_crit_q8) {
        deg_cap_ = 0u;
      } else if (press >= cfg_.p_high_q8) {
        deg_cap_ = std::min<uint8_t>(1u, cfg_.max_degree);
      } else if (press >= cfg_.p_med_q8) {
        deg_cap_ = std::min<uint8_t>(2u, cfg_.max_degree);
      } else {
        deg_cap_ = cfg_.max_degree;
      }
      return;
    }

    if (use_acc && !use_queue) {
      // Accuracy-only ablation
      if (acc < cfg_.acc_low_q8) {
        deg_cap_ = (deg_cap_ > 0u) ? static_cast<uint8_t>(deg_cap_ - 1u) : 0u;
      } else if (acc >= cfg_.acc_high_q8) {
        deg_cap_ = (deg_cap_ < cfg_.max_degree) ? static_cast<uint8_t>(deg_cap_ + 1u) : cfg_.max_degree;
      }
      return;
    }

    // Combined Accuracy + DRAM Queue Occupancy/BW + Lateness
    if (press >= cfg_.p_crit_q8 && acc < cfg_.acc_low_q8) {
      // Severe DRAM contention + inaccurate prefetches: drop aggressively
      deg_cap_ = (deg_cap_ >= 2u) ? static_cast<uint8_t>(deg_cap_ - 2u) : 0u;
      hyst_counter_ = 0u;
    } else if (press >= cfg_.p_high_q8 && acc < cfg_.acc_high_q8) {
      deg_cap_ = (deg_cap_ > 0u) ? static_cast<uint8_t>(deg_cap_ - 1u) : 0u;
      hyst_counter_ = 0u;
    } else if (press >= cfg_.p_med_q8 && (acc < cfg_.acc_low_q8 || ewma_late_q8_ >= cfg_.late_high_q8)) {
      if (deg_cap_ > 1u) {
        --deg_cap_;
      }
      hyst_counter_ = 0u;
    } else if (press < cfg_.p_low_q8 || (press < cfg_.p_high_q8 && acc >= cfg_.acc_high_q8)) {
      // Require 1 extra hysteresis confirmation before ramping up when pressure is moderate
      if (press < cfg_.p_low_q8 || ++hyst_counter_ >= 2u) {
        if (deg_cap_ < cfg_.max_degree) {
          ++deg_cap_;
        }
        hyst_counter_ = 0u;
      }
    } else {
      hyst_counter_ = 0u;
    }
  }
};

} // namespace p01

#endif // P01_THROTTLE_H

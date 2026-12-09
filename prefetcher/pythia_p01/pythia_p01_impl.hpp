#ifndef PYTHIA_P01_IMPL_HPP
#define PYTHIA_P01_IMPL_HPP

#include <algorithm>
#include <cassert>
#include <iostream>

#include "../../ChampSim/prefetcher/pythia/learning_engine_featurewise.h"
#include "../../ChampSim/prefetcher/pythia/pythia_helper.h"
#include "../../ChampSim/prefetcher/pythia/pythia_params.h"
#include "../common/p01_throttle.h"
#include "cache.h"
#include "champsim.h"
#include "dpc_api.h"
#include "modules.h"

#ifndef P01_PYTHIA_CLASS
#error "P01_PYTHIA_CLASS must be defined before including pythia_p01_impl.hpp"
#endif

namespace pythia_p01_detail
{
inline p01::ThrottleConfig make_config()
{
  p01::ThrottleConfig cfg{};
  cfg.mode = P01_PYTHIA_MODE;
  cfg.max_degree = 6;
  cfg.fixed_cap = P01_PYTHIA_FIXED_CAP;
  cfg.epoch_insts = P01_PYTHIA_EPOCH_INSTS;
  return cfg;
}
} // namespace pythia_p01_detail

struct P01_PYTHIA_CLASS : public champsim::modules::prefetcher {
private:
  std::deque<Scooby_STEntry*> signature_table;
  LearningEngineFeaturewise* brain_featurewise = nullptr;
  std::deque<Scooby_PTEntry*> prefetch_tracker;
  Scooby_PTEntry* last_evicted_tracker = nullptr;
  std::vector<int32_t> Actions;
  PythiaStats stats{};

  p01::ThrottleController throttle_{pythia_p01_detail::make_config()};

  void init_knobs()
  {
    for (uint32_t i = 0; i < PYTHIA::actions.size(); ++i)
      Actions.push_back(PYTHIA::actions[i]);
    assert(Actions.size() == PYTHIA::actions.size());
    assert(Actions.size() <= PYTHIA::max_actions);
    assert(PYTHIA::last_pref_offset_conf_thresholds.size() == PYTHIA::dyn_degrees_type2.size() - 1);
  }

  void update_global_state(uint64_t /*pc*/, uint64_t /*page*/, uint32_t /*offset*/, uint64_t /*address*/) {}

  Scooby_STEntry* update_local_state(uint64_t pc, uint64_t page, uint32_t offset, uint64_t address)
  {
    stats.st.lookup++;
    Scooby_STEntry* stentry = nullptr;
    auto st_index = std::find_if(signature_table.begin(), signature_table.end(), [page](Scooby_STEntry* _stentry) { return _stentry->page == page; });
    if (st_index != signature_table.end()) {
      stats.st.hit++;
      stentry = (*st_index);
      stentry->update(page, pc, offset, address);
      signature_table.erase(st_index);
      signature_table.push_back(stentry);
      return stentry;
    } else {
      if (signature_table.size() >= PYTHIA::st_size) {
        stats.st.evict++;
        stentry = signature_table.front();
        signature_table.pop_front();
        delete stentry;
      }
      stats.st.insert++;
      stentry = new Scooby_STEntry(page, pc, offset);
      signature_table.push_back(stentry);
      return stentry;
    }
  }

  std::vector<Scooby_PTEntry*> search_pt(uint64_t address, bool search_all = false)
  {
    std::vector<Scooby_PTEntry*> entries;
    for (uint32_t index = 0; index < prefetch_tracker.size(); ++index) {
      if (prefetch_tracker[index]->address == address) {
        entries.push_back(prefetch_tracker[index]);
        if (!search_all)
          break;
      }
    }
    return entries;
  }

  bool is_high_bw(uint8_t bw_level) { return bw_level >= PYTHIA::high_bw_thresh; }

  int32_t compute_reward(Scooby_PTEntry* /*ptentry*/, RewardType type)
  {
    bool high_bw = (PYTHIA::enable_hbw_reward && is_high_bw(get_dram_bw()));
    int32_t reward_val = 0;
    stats.reward.compute_reward.dist[type][high_bw]++;
    if (type == RewardType::correct_timely) {
      reward_val = high_bw ? PYTHIA::reward_hbw_correct_timely : PYTHIA::reward_correct_timely;
    } else if (type == RewardType::correct_untimely) {
      reward_val = high_bw ? PYTHIA::reward_hbw_correct_untimely : PYTHIA::reward_correct_untimely;
    } else if (type == RewardType::incorrect) {
      reward_val = high_bw ? PYTHIA::reward_hbw_incorrect : PYTHIA::reward_incorrect;
    } else if (type == RewardType::none) {
      reward_val = high_bw ? PYTHIA::reward_hbw_none : PYTHIA::reward_none;
    } else if (type == RewardType::out_of_bounds) {
      reward_val = high_bw ? PYTHIA::reward_hbw_out_of_bounds : PYTHIA::reward_out_of_bounds;
    } else {
      assert(false);
    }
    return reward_val;
  }

  void assign_reward(Scooby_PTEntry* ptentry, RewardType type)
  {
    assert(!ptentry->has_reward);
    int32_t reward_val = compute_reward(ptentry, type);
    ptentry->reward = reward_val;
    ptentry->reward_type = type;
    ptentry->has_reward = true;
    stats.reward.assign_reward.called++;
    switch (type) {
    case RewardType::correct_timely:
      stats.reward.correct_timely++;
      break;
    case RewardType::correct_untimely:
      stats.reward.correct_untimely++;
      break;
    case RewardType::incorrect:
      stats.reward.incorrect++;
      break;
    case RewardType::none:
      stats.reward.no_pref++;
      break;
    case RewardType::out_of_bounds:
      stats.reward.out_of_bounds++;
      break;
    default:
      assert(false);
    }
    stats.reward.dist[ptentry->action_index][type]++;
  }

  void reward(uint64_t address)
  {
    stats.reward.demand.called++;
    std::vector<Scooby_PTEntry*> ptentries = search_pt(address, PYTHIA::enable_reward_all);
    if (ptentries.empty()) {
      stats.reward.demand.pt_not_found++;
      return;
    }
    stats.reward.demand.pt_found++;
    for (uint32_t index = 0; index < ptentries.size(); ++index) {
      Scooby_PTEntry* ptentry = ptentries[index];
      stats.reward.demand.pt_found_total++;
      if (ptentry->has_reward) {
        stats.reward.demand.has_reward++;
        return;
      }
      if (ptentry->is_filled) {
        assign_reward(ptentry, RewardType::correct_timely);
      } else {
        assign_reward(ptentry, RewardType::correct_untimely);
      }
      ptentry->has_reward = true;
    }
  }

  void reward(Scooby_PTEntry* ptentry)
  {
    stats.reward.train.called++;
    assert(!ptentry->has_reward);
    if (ptentry->address == 0xdeadbeef) {
      assign_reward(ptentry, RewardType::none);
    } else {
      assign_reward(ptentry, RewardType::incorrect);
    }
    ptentry->has_reward = true;
  }

  void train(Scooby_PTEntry* curr_evicted, Scooby_PTEntry* last_evicted)
  {
    stats.train.called++;
    if (!last_evicted->has_reward) {
      stats.train.compute_reward++;
      reward(last_evicted);
    }
    assert(last_evicted->has_reward);
    brain_featurewise->learn(last_evicted->state, last_evicted->action_index, last_evicted->reward, curr_evicted->state, curr_evicted->action_index,
                             last_evicted->reward_type);
  }

  bool track(uint64_t address, State* state, uint32_t action_index, Scooby_PTEntry** tracker)
  {
    stats.track.called++;
    std::vector<Scooby_PTEntry*> ptentries = search_pt(address, false);
    bool new_addr = ptentries.empty();
    if (!new_addr && address != 0xdeadbeef) {
      stats.track.same_address++;
      *tracker = nullptr;
      return new_addr;
    }

    Scooby_PTEntry* ptentry = nullptr;
    if (prefetch_tracker.size() >= PYTHIA::pt_size) {
      stats.track.evict++;
      ptentry = prefetch_tracker.front();
      prefetch_tracker.pop_front();
      if (last_evicted_tracker) {
        train(ptentry, last_evicted_tracker);
        delete last_evicted_tracker->state;
        delete last_evicted_tracker;
      }
      last_evicted_tracker = ptentry;
    }

    ptentry = new Scooby_PTEntry(address, state, action_index);
    prefetch_tracker.push_back(ptentry);
    assert(prefetch_tracker.size() <= PYTHIA::pt_size);
    *tracker = ptentry;
    return new_addr;
  }

  uint32_t get_dyn_pref_degree(float /*max_to_avg_q_ratio*/, uint64_t page, int32_t action)
  {
    bool counted = false;
    uint32_t degree = 1;
    bool high_bw = is_high_bw(get_dram_bw());

    auto st_index = std::find_if(signature_table.begin(), signature_table.end(), [page](Scooby_STEntry* stentry) { return stentry->page == page; });
    if (st_index != signature_table.end()) {
      int32_t conf = 0;
      bool found = (*st_index)->search_action_tracker(action, conf);
      const auto& conf_thresholds = high_bw ? PYTHIA::last_pref_offset_conf_thresholds_hbw : PYTHIA::last_pref_offset_conf_thresholds;
      const auto& deg_normal = high_bw ? PYTHIA::dyn_degrees_type2_hbw : PYTHIA::dyn_degrees_type2;

      if (found) {
        for (uint32_t index = 0; index < conf_thresholds.size(); ++index) {
          if (conf <= conf_thresholds[index]) {
            degree = static_cast<uint32_t>(deg_normal[index]);
            counted = true;
            break;
          }
        }
        if (!counted) {
          degree = static_cast<uint32_t>(deg_normal.back());
        }
      } else {
        degree = 1;
      }
    }
    return degree;
  }

  void track_in_st(uint64_t page, uint32_t pred_offset, int32_t pref_offset)
  {
    auto st_index = std::find_if(signature_table.begin(), signature_table.end(), [page](Scooby_STEntry* stentry) { return stentry->page == page; });
    if (st_index != signature_table.end()) {
      (*st_index)->track_prefetch(pred_offset, pref_offset);
    }
  }

  void gen_multi_degree_pref(uint64_t page, uint32_t offset, int32_t action, uint32_t pref_degree, std::vector<uint64_t>& pref_addr)
  {
    stats.predict.multi_deg_called++;
    if (action != 0) {
      for (uint32_t degree = 2; degree <= pref_degree; ++degree) {
        int32_t predicted_offset = static_cast<int32_t>(offset) + static_cast<int32_t>(degree) * action;
        if (predicted_offset >= 0 && predicted_offset < 64) {
          uint64_t addr = (page << LOG2_PAGE_SIZE) + (static_cast<uint64_t>(predicted_offset) << LOG2_BLOCK_SIZE);
          pref_addr.push_back(addr);
          stats.predict.multi_deg++;
          stats.predict.multi_deg_histogram[degree]++;
        }
      }
    }
  }

  uint32_t predict(uint64_t /*base_address*/, uint64_t page, uint32_t offset, State* state, std::vector<uint64_t>& pref_addr, uint8_t deg_cap)
  {
    stats.predict.called++;
    uint32_t action_index = brain_featurewise->chooseAction(state);
    assert(action_index < Actions.size());

    uint32_t pref_degree = 1;
    if (PYTHIA::enable_dyn_degree) {
      pref_degree = get_dyn_pref_degree(1.0f, page, Actions[action_index]);
    }
    pref_degree = std::min<uint32_t>(pref_degree, static_cast<uint32_t>(deg_cap));

    std::vector<bool> consensus_vec;
    Scooby_PTEntry* ptentry = nullptr;
    if (Actions[action_index] != 0 && pref_degree > 0) {
      int32_t predicted_offset = static_cast<int32_t>(offset) + Actions[action_index];
      if (predicted_offset >= 0 && predicted_offset < 64) {
        uint64_t addr = (page << LOG2_PAGE_SIZE) + (static_cast<uint64_t>(predicted_offset) << LOG2_BLOCK_SIZE);
        bool new_addr = track(addr, state, action_index, &ptentry);
        if (new_addr) {
          pref_addr.push_back(addr);
          track_in_st(page, static_cast<uint32_t>(predicted_offset), Actions[action_index]);
          stats.predict.issue_dist[action_index]++;
          if (pref_degree > 1) {
            gen_multi_degree_pref(page, offset, Actions[action_index], pref_degree, pref_addr);
          }
          stats.predict.deg_histogram[pref_degree]++;
          ptentry->consensus_vec = consensus_vec;
        } else {
          stats.predict.pred_hit[action_index]++;
        }
        stats.predict.action_dist[action_index]++;
      } else {
        stats.predict.out_of_bounds++;
        stats.predict.out_of_bounds_dist[action_index]++;
        if (PYTHIA::enable_reward_out_of_bounds) {
          track(0xdeadbeef, state, action_index, &ptentry);
          assert(ptentry);
          assign_reward(ptentry, RewardType::out_of_bounds);
          ptentry->consensus_vec = consensus_vec;
        }
      }
    } else {
      track(0xdeadbeef, state, action_index, &ptentry);
      stats.predict.action_dist[action_index]++;
      if (ptentry) {
        ptentry->consensus_vec = consensus_vec;
      }
    }

    stats.predict.predicted += pref_addr.size();
    return static_cast<uint32_t>(pref_addr.size());
  }

  void register_fill(uint64_t address)
  {
    stats.register_fill.called++;
    std::vector<Scooby_PTEntry*> ptentries = search_pt(address, PYTHIA::enable_reward_all);
    if (!ptentries.empty()) {
      stats.register_fill.set++;
      for (uint32_t index = 0; index < ptentries.size(); ++index) {
        stats.register_fill.set_total++;
        ptentries[index]->is_filled = true;
      }
    }
  }

public:
  using champsim::modules::prefetcher::prefetcher;

  void prefetcher_initialize()
  {
    std::cout << " L2C Pythia + P01 Throttle prefetcher (mode=" << static_cast<unsigned>(P01_PYTHIA_MODE) << ")" << std::endl;
    init_knobs();
    last_evicted_tracker = nullptr;
    brain_featurewise = new LearningEngineFeaturewise(PYTHIA::alpha, PYTHIA::gamma, PYTHIA::epsilon, static_cast<uint32_t>(Actions.size()), PYTHIA::seed,
                                                      PYTHIA::policy, PYTHIA::learning_type);
  }

  uint32_t prefetcher_cache_operate(champsim::address addr, champsim::address ip, uint8_t cache_hit, bool useful_prefetch, access_type type,
                                    uint32_t metadata_in)
  {
    uint64_t address = addr.to<uint64_t>();
    uint64_t pc = ip.to<uint64_t>();
    uint64_t line_addr = address >> LOG2_BLOCK_SIZE;

    throttle_.on_access(line_addr, type != access_type::PREFETCH, cache_hit != 0, useful_prefetch, intern_->cpu);

    uint64_t page = address >> LOG2_PAGE_SIZE;
    uint32_t offset = static_cast<uint32_t>((address >> LOG2_BLOCK_SIZE) & ((1ull << (LOG2_PAGE_SIZE - LOG2_BLOCK_SIZE)) - 1));

    std::vector<uint64_t> pref_addr;
    reward(address);
    update_global_state(pc, page, offset, address);
    Scooby_STEntry* stentry = update_local_state(pc, page, offset, address);

    State* state = new State();
    state->pc = pc;
    state->address = address;
    state->page = page;
    state->offset = offset;
    state->delta = !stentry->deltas.empty() ? stentry->deltas.back() : 0;
    state->local_delta_sig2 = stentry->get_delta_sig2();
    state->local_pc_sig = stentry->get_pc_sig();
    state->local_offset_sig = stentry->get_offset_sig();
    state->is_high_bw = is_high_bw(get_dram_bw());

    const uint8_t deg_cap = throttle_.current_degree_cap();
    predict(address, page, offset, state, pref_addr, deg_cap);

    for (uint32_t addr_index = 0; addr_index < pref_addr.size(); ++addr_index) {
      champsim::address pf_addr{pref_addr[addr_index]};
      if (intern_->prefetch_line(pf_addr, true, 0)) {
        throttle_.on_issue(pref_addr[addr_index] >> LOG2_BLOCK_SIZE);
      }
    }

    return metadata_in;
  }

  uint32_t prefetcher_cache_fill(champsim::address addr, long /*set*/, long /*way*/, uint8_t prefetch, champsim::address /*evicted_addr*/,
                                 uint32_t metadata_in)
  {
    const uint64_t raw = addr.to<uint64_t>();
    throttle_.on_fill(raw >> LOG2_BLOCK_SIZE, prefetch != 0);
    register_fill(raw);
    return metadata_in;
  }

  void prefetcher_cycle_operate() {}

  void prefetcher_final_stats() { throttle_.print_stats("L2C"); }
};

// Include upstream Pythia support translation units cleanly
#include "../../ChampSim/prefetcher/pythia/feature_knowledge.cc"
#include "../../ChampSim/prefetcher/pythia/learning_engine_base.cc"
#include "../../ChampSim/prefetcher/pythia/learning_engine_featurewise.cc"
#include "../../ChampSim/prefetcher/pythia/pythia_helper.cc"
#include "../../ChampSim/prefetcher/pythia/util/util.cc"

#endif // PYTHIA_P01_IMPL_HPP

#ifndef BERTI_P01_IMPL_HPP
#define BERTI_P01_IMPL_HPP

#include <cassert>
#include <cstdlib>
#include <iostream>

#include "../../ChampSim/prefetcher/berti/berti_params.h"
#include "../common/p01_throttle.h"
#include "cache.h"
#include "champsim.h"
#include "modules.h"

#ifndef P01_BERTI_CLASS
#error "P01_BERTI_CLASS must be defined before including berti_p01_impl.hpp"
#endif

namespace berti_p01_detail
{

struct current_page_entry {
  uint64_t page_addr;
  uint64_t ip;
  uint64_t u_vector;
  uint64_t first_offset;
  int berti[L1D_CURRENT_PAGES_TABLE_NUM_BERTI];
  unsigned berti_ctr[L1D_CURRENT_PAGES_TABLE_NUM_BERTI];
  uint64_t last_burst;
  uint64_t lru;
};

struct prev_request_entry {
  uint64_t page_addr_pointer;
  uint64_t offset;
  uint64_t time;
};

struct prev_prefetch_entry {
  uint64_t page_addr_pointer;
  uint64_t offset;
  uint64_t time_lat;
  bool completed;
};

struct record_page_entry {
  uint64_t page_addr;
  uint64_t u_vector;
  uint64_t first_offset;
  int berti;
  uint64_t lru;
};

inline p01::ThrottleConfig make_config()
{
  p01::ThrottleConfig cfg{};
  cfg.mode = P01_BERTI_MODE;
  cfg.max_degree = 4;
  cfg.fixed_cap = P01_BERTI_FIXED_CAP;
  cfg.epoch_insts = P01_BERTI_EPOCH_INSTS;
  return cfg;
}

} // namespace berti_p01_detail

struct P01_BERTI_CLASS : public champsim::modules::prefetcher {
private:
  berti_p01_detail::current_page_entry l1d_current_pages_table[L1D_CURRENT_PAGES_TABLE_ENTRIES]{};
  berti_p01_detail::prev_request_entry l1d_prev_requests_table[L1D_PREV_REQUESTS_TABLE_ENTRIES]{};
  uint64_t l1d_prev_requests_table_head = 0;
  berti_p01_detail::prev_prefetch_entry l1d_prev_prefetches_table[L1D_PREV_PREFETCHES_TABLE_ENTRIES]{};
  uint64_t l1d_prev_prefetches_table_head = 0;
  berti_p01_detail::record_page_entry l1d_record_pages_table[L1D_RECORD_PAGES_TABLE_ENTRIES]{};
  uint64_t l1d_ip_table[L1D_IP_TABLE_ENTRIES]{};

  p01::ThrottleController throttle_{berti_p01_detail::make_config()};

  uint64_t l1d_get_latency(uint64_t cycle, uint64_t cycle_prev) { return cycle - cycle_prev; }

  int l1d_calculate_stride(uint64_t prev_offset, uint64_t current_offset)
  {
    if (current_offset > prev_offset) {
      return static_cast<int>(current_offset - prev_offset);
    }
    return -static_cast<int>(prev_offset - current_offset);
  }

  void l1d_init_current_pages_table()
  {
    for (int i = 0; i < L1D_CURRENT_PAGES_TABLE_ENTRIES; i++) {
      l1d_current_pages_table[i].page_addr = 0;
      l1d_current_pages_table[i].ip = 0;
      l1d_current_pages_table[i].u_vector = 0;
      l1d_current_pages_table[i].last_burst = 0;
      l1d_current_pages_table[i].lru = static_cast<uint64_t>(i);
    }
  }

  uint64_t l1d_get_current_pages_entry(uint64_t page_addr)
  {
    for (int i = 0; i < L1D_CURRENT_PAGES_TABLE_ENTRIES; i++) {
      if (l1d_current_pages_table[i].page_addr == page_addr)
        return static_cast<uint64_t>(i);
    }
    return L1D_CURRENT_PAGES_TABLE_ENTRIES;
  }

  void l1d_update_lru_current_pages_table(uint64_t index)
  {
    assert(index < L1D_CURRENT_PAGES_TABLE_ENTRIES);
    for (int i = 0; i < L1D_CURRENT_PAGES_TABLE_ENTRIES; i++) {
      if (l1d_current_pages_table[i].lru < l1d_current_pages_table[index].lru) {
        l1d_current_pages_table[i].lru++;
      }
    }
    l1d_current_pages_table[index].lru = 0;
  }

  uint64_t l1d_get_lru_current_pages_entry()
  {
    uint64_t lru = L1D_CURRENT_PAGES_TABLE_ENTRIES;
    for (int i = 0; i < L1D_CURRENT_PAGES_TABLE_ENTRIES; i++) {
      l1d_current_pages_table[i].lru++;
      if (l1d_current_pages_table[i].lru == L1D_CURRENT_PAGES_TABLE_ENTRIES) {
        l1d_current_pages_table[i].lru = 0;
        lru = static_cast<uint64_t>(i);
      }
    }
    assert(lru != L1D_CURRENT_PAGES_TABLE_ENTRIES);
    return lru;
  }

  int l1d_get_berti_current_pages_table(uint64_t index, uint64_t& ctr)
  {
    assert(index < L1D_CURRENT_PAGES_TABLE_ENTRIES);
    uint64_t max_score = 0;
    int b = 0;
    for (int i = 0; i < L1D_CURRENT_PAGES_TABLE_NUM_BERTI; i++) {
      uint64_t score = l1d_current_pages_table[index].berti_ctr[i];
      if (score > max_score) {
        b = l1d_current_pages_table[index].berti[i];
        max_score = score;
        ctr = l1d_current_pages_table[index].berti_ctr[i];
      }
    }
    return b;
  }

  void l1d_add_current_pages_table(uint64_t index, uint64_t page_addr, uint64_t ip, uint64_t offset)
  {
    assert(index < L1D_CURRENT_PAGES_TABLE_ENTRIES);
    l1d_current_pages_table[index].page_addr = page_addr;
    l1d_current_pages_table[index].ip = ip;
    l1d_current_pages_table[index].u_vector = uint64_t{1} << offset;
    l1d_current_pages_table[index].first_offset = offset;
    for (int i = 0; i < L1D_CURRENT_PAGES_TABLE_NUM_BERTI; i++) {
      l1d_current_pages_table[index].berti_ctr[i] = 0;
    }
    l1d_current_pages_table[index].last_burst = 0;
  }

  uint64_t l1d_update_demand_current_pages_table(uint64_t index, uint64_t offset)
  {
    assert(index < L1D_CURRENT_PAGES_TABLE_ENTRIES);
    l1d_current_pages_table[index].u_vector |= uint64_t{1} << offset;
    l1d_update_lru_current_pages_table(index);
    return l1d_current_pages_table[index].ip;
  }

  void l1d_add_berti_current_pages_table(uint64_t index, int b)
  {
    assert(b != 0);
    assert(index < L1D_CURRENT_PAGES_TABLE_ENTRIES);
    for (int i = 0; i < L1D_CURRENT_PAGES_TABLE_NUM_BERTI; i++) {
      if (l1d_current_pages_table[index].berti_ctr[i] == 0) {
        l1d_current_pages_table[index].berti[i] = b;
        l1d_current_pages_table[index].berti_ctr[i] = 1;
        break;
      } else if (l1d_current_pages_table[index].berti[i] == b) {
        l1d_current_pages_table[index].berti_ctr[i]++;
        break;
      }
    }
    l1d_update_lru_current_pages_table(index);
  }

  bool l1d_requested_offset_current_pages_table(uint64_t index, uint64_t offset)
  {
    assert(index < L1D_CURRENT_PAGES_TABLE_ENTRIES);
    return (l1d_current_pages_table[index].u_vector & (uint64_t{1} << offset)) != 0;
  }

  void l1d_remove_current_table_entry(uint64_t index)
  {
    l1d_current_pages_table[index].page_addr = 0;
    l1d_current_pages_table[index].u_vector = 0;
    l1d_current_pages_table[index].berti[0] = 0;
  }

  void l1d_init_prev_requests_table()
  {
    l1d_prev_requests_table_head = 0;
    for (int i = 0; i < L1D_PREV_REQUESTS_TABLE_ENTRIES; i++) {
      l1d_prev_requests_table[i].page_addr_pointer = L1D_PREV_REQUESTS_TABLE_NULL_POINTER;
    }
  }

  uint64_t l1d_find_prev_request_entry(uint64_t pointer, uint64_t offset)
  {
    for (int i = 0; i < L1D_PREV_REQUESTS_TABLE_ENTRIES; i++) {
      if (l1d_prev_requests_table[i].page_addr_pointer == pointer && l1d_prev_requests_table[i].offset == offset)
        return static_cast<uint64_t>(i);
    }
    return L1D_PREV_REQUESTS_TABLE_ENTRIES;
  }

  void l1d_add_prev_requests_table(uint64_t pointer, uint64_t offset, uint64_t cycle)
  {
    if (l1d_find_prev_request_entry(pointer, offset) != L1D_PREV_REQUESTS_TABLE_ENTRIES)
      return;
    l1d_prev_requests_table[l1d_prev_requests_table_head].page_addr_pointer = pointer;
    l1d_prev_requests_table[l1d_prev_requests_table_head].offset = offset;
    l1d_prev_requests_table[l1d_prev_requests_table_head].time = cycle & L1D_TIME_MASK;
    l1d_prev_requests_table_head = (l1d_prev_requests_table_head + 1) & L1D_PREV_REQUESTS_TABLE_MASK;
  }

  void l1d_reset_pointer_prev_requests(uint64_t pointer)
  {
    for (int i = 0; i < L1D_PREV_REQUESTS_TABLE_ENTRIES; i++) {
      if (l1d_prev_requests_table[i].page_addr_pointer == pointer) {
        l1d_prev_requests_table[i].page_addr_pointer = L1D_PREV_REQUESTS_TABLE_NULL_POINTER;
      }
    }
  }

  uint64_t l1d_get_latency_prev_requests_table(uint64_t pointer, uint64_t offset, uint64_t cycle)
  {
    uint64_t index = l1d_find_prev_request_entry(pointer, offset);
    if (index == L1D_PREV_REQUESTS_TABLE_ENTRIES)
      return 0;
    return l1d_get_latency(cycle, l1d_prev_requests_table[index].time);
  }

  void l1d_get_berti_prev_requests_table(uint64_t pointer, uint64_t offset, uint64_t cycle, int* b)
  {
    int my_pos = 0;
    uint64_t extra_time = 0;
    uint64_t last_time = l1d_prev_requests_table[(l1d_prev_requests_table_head + L1D_PREV_REQUESTS_TABLE_MASK) & L1D_PREV_REQUESTS_TABLE_MASK].time;
    for (uint64_t i = (l1d_prev_requests_table_head + L1D_PREV_REQUESTS_TABLE_MASK) & L1D_PREV_REQUESTS_TABLE_MASK; i != l1d_prev_requests_table_head;
         i = (i + L1D_PREV_REQUESTS_TABLE_MASK) & L1D_PREV_REQUESTS_TABLE_MASK) {
      if (last_time < l1d_prev_requests_table[i].time) {
        extra_time = L1D_TIME_OVERFLOW;
      }
      last_time = l1d_prev_requests_table[i].time;
      if (l1d_prev_requests_table[i].page_addr_pointer == pointer) {
        if (l1d_prev_requests_table[i].time <= (cycle & L1D_TIME_MASK) + extra_time) {
          b[my_pos] = l1d_calculate_stride(l1d_prev_requests_table[i].offset, offset);
          my_pos++;
          if (my_pos == L1D_CURRENT_PAGES_TABLE_NUM_BERTI_PER_ACCESS)
            return;
        }
      }
    }
    b[my_pos] = 0;
  }

  void l1d_init_prev_prefetches_table()
  {
    l1d_prev_prefetches_table_head = 0;
    for (int i = 0; i < L1D_PREV_PREFETCHES_TABLE_ENTRIES; i++) {
      l1d_prev_prefetches_table[i].page_addr_pointer = L1D_PREV_PREFETCHES_TABLE_NULL_POINTER;
    }
  }

  uint64_t l1d_find_prev_prefetch_entry(uint64_t pointer, uint64_t offset)
  {
    for (int i = 0; i < L1D_PREV_PREFETCHES_TABLE_ENTRIES; i++) {
      if (l1d_prev_prefetches_table[i].page_addr_pointer == pointer && l1d_prev_prefetches_table[i].offset == offset)
        return static_cast<uint64_t>(i);
    }
    return L1D_PREV_PREFETCHES_TABLE_ENTRIES;
  }

  void l1d_add_prev_prefetches_table(uint64_t pointer, uint64_t offset, uint64_t cycle)
  {
    if (l1d_find_prev_prefetch_entry(pointer, offset) != L1D_PREV_PREFETCHES_TABLE_ENTRIES)
      return;
    l1d_prev_prefetches_table[l1d_prev_prefetches_table_head].page_addr_pointer = pointer;
    l1d_prev_prefetches_table[l1d_prev_prefetches_table_head].offset = offset;
    l1d_prev_prefetches_table[l1d_prev_prefetches_table_head].time_lat = cycle & L1D_TIME_MASK;
    l1d_prev_prefetches_table[l1d_prev_prefetches_table_head].completed = false;
    l1d_prev_prefetches_table_head = (l1d_prev_prefetches_table_head + 1) & L1D_PREV_PREFETCHES_TABLE_MASK;
  }

  void l1d_reset_pointer_prev_prefetches(uint64_t pointer)
  {
    for (int i = 0; i < L1D_PREV_PREFETCHES_TABLE_ENTRIES; i++) {
      if (l1d_prev_prefetches_table[i].page_addr_pointer == pointer) {
        l1d_prev_prefetches_table[i].page_addr_pointer = L1D_PREV_PREFETCHES_TABLE_NULL_POINTER;
      }
    }
  }

  void l1d_reset_entry_prev_prefetches_table(uint64_t pointer, uint64_t offset)
  {
    uint64_t index = l1d_find_prev_prefetch_entry(pointer, offset);
    if (index != L1D_PREV_PREFETCHES_TABLE_ENTRIES) {
      l1d_prev_prefetches_table[index].page_addr_pointer = L1D_PREV_PREFETCHES_TABLE_NULL_POINTER;
    }
  }

  uint64_t l1d_get_and_set_latency_prev_prefetches_table(uint64_t pointer, uint64_t offset, uint64_t cycle)
  {
    uint64_t index = l1d_find_prev_prefetch_entry(pointer, offset);
    if (index == L1D_PREV_PREFETCHES_TABLE_ENTRIES)
      return 0;
    if (!l1d_prev_prefetches_table[index].completed) {
      l1d_prev_prefetches_table[index].time_lat = l1d_get_latency(cycle, l1d_prev_prefetches_table[index].time_lat);
      l1d_prev_prefetches_table[index].completed = true;
    }
    return l1d_prev_prefetches_table[index].time_lat;
  }

  uint64_t l1d_get_latency_prev_prefetches_table(uint64_t pointer, uint64_t offset)
  {
    uint64_t index = l1d_find_prev_prefetch_entry(pointer, offset);
    if (index == L1D_PREV_PREFETCHES_TABLE_ENTRIES)
      return 0;
    if (!l1d_prev_prefetches_table[index].completed)
      return 0;
    return l1d_prev_prefetches_table[index].time_lat;
  }

  void l1d_init_record_pages_table()
  {
    for (int i = 0; i < L1D_RECORD_PAGES_TABLE_ENTRIES; i++) {
      l1d_record_pages_table[i].page_addr = 0;
      l1d_record_pages_table[i].u_vector = 0;
      l1d_record_pages_table[i].lru = static_cast<uint64_t>(i);
    }
  }

  uint64_t l1d_get_lru_record_pages_entry()
  {
    uint64_t lru = L1D_RECORD_PAGES_TABLE_ENTRIES;
    for (int i = 0; i < L1D_RECORD_PAGES_TABLE_ENTRIES; i++) {
      l1d_record_pages_table[i].lru++;
      if (l1d_record_pages_table[i].lru == L1D_RECORD_PAGES_TABLE_ENTRIES) {
        l1d_record_pages_table[i].lru = 0;
        lru = static_cast<uint64_t>(i);
      }
    }
    assert(lru != L1D_RECORD_PAGES_TABLE_ENTRIES);
    return lru;
  }

  void l1d_update_lru_record_pages_table(uint64_t index)
  {
    assert(index < L1D_RECORD_PAGES_TABLE_ENTRIES);
    for (int i = 0; i < L1D_RECORD_PAGES_TABLE_ENTRIES; i++) {
      if (l1d_record_pages_table[i].lru < l1d_record_pages_table[index].lru) {
        l1d_record_pages_table[i].lru++;
      }
    }
    l1d_record_pages_table[index].lru = 0;
  }

  void l1d_add_record_pages_table(uint64_t index, uint64_t page_addr, uint64_t vector, uint64_t first_offset, int b)
  {
    assert(index < L1D_RECORD_PAGES_TABLE_ENTRIES);
    l1d_record_pages_table[index].page_addr = page_addr & L1D_TRUNCATED_PAGE_ADDR_MASK;
    l1d_record_pages_table[index].u_vector = vector;
    l1d_record_pages_table[index].first_offset = first_offset;
    l1d_record_pages_table[index].berti = b;
    l1d_update_lru_record_pages_table(index);
  }

  uint64_t l1d_get_entry_record_pages_table(uint64_t page_addr, uint64_t first_offset)
  {
    uint64_t trunc_page_addr = page_addr & L1D_TRUNCATED_PAGE_ADDR_MASK;
    for (int i = 0; i < L1D_RECORD_PAGES_TABLE_ENTRIES; i++) {
      if (l1d_record_pages_table[i].page_addr == trunc_page_addr && l1d_record_pages_table[i].first_offset == first_offset) {
        return static_cast<uint64_t>(i);
      }
    }
    return L1D_RECORD_PAGES_TABLE_ENTRIES;
  }

  uint64_t l1d_get_entry_record_pages_table(uint64_t page_addr)
  {
    uint64_t trunc_page_addr = page_addr & L1D_TRUNCATED_PAGE_ADDR_MASK;
    for (int i = 0; i < L1D_RECORD_PAGES_TABLE_ENTRIES; i++) {
      if (l1d_record_pages_table[i].page_addr == trunc_page_addr) {
        return static_cast<uint64_t>(i);
      }
    }
    return L1D_RECORD_PAGES_TABLE_ENTRIES;
  }

  void l1d_copy_entries_record_pages_table(uint64_t index_from, uint64_t index_to)
  {
    assert(index_from < L1D_RECORD_PAGES_TABLE_ENTRIES);
    assert(index_to < L1D_RECORD_PAGES_TABLE_ENTRIES);
    l1d_record_pages_table[index_to].page_addr = l1d_record_pages_table[index_from].page_addr;
    l1d_record_pages_table[index_to].u_vector = l1d_record_pages_table[index_from].u_vector;
    l1d_record_pages_table[index_to].first_offset = l1d_record_pages_table[index_from].first_offset;
    l1d_record_pages_table[index_to].berti = l1d_record_pages_table[index_from].berti;
    l1d_update_lru_record_pages_table(index_to);
  }

  void l1d_init_ip_table()
  {
    for (int i = 0; i < L1D_IP_TABLE_ENTRIES; i++) {
      l1d_ip_table[i] = L1D_IP_TABLE_NULL_POINTER;
    }
  }

  void l1d_record_current_page(uint64_t index_current)
  {
    if (l1d_current_pages_table[index_current].u_vector) {
      uint64_t record_index = l1d_ip_table[l1d_current_pages_table[index_current].ip & L1D_IP_TABLE_INDEX_MASK];
      assert(record_index < L1D_RECORD_PAGES_TABLE_ENTRIES);
      uint64_t confidence = 0;
      l1d_add_record_pages_table(record_index, l1d_current_pages_table[index_current].page_addr, l1d_current_pages_table[index_current].u_vector,
                                 l1d_current_pages_table[index_current].first_offset, l1d_get_berti_current_pages_table(index_current, confidence));
    }
  }

public:
  using champsim::modules::prefetcher::prefetcher;

  void prefetcher_initialize()
  {
    std::cout << " L1D Berti + P01 Throttle prefetcher (mode=" << static_cast<unsigned>(P01_BERTI_MODE) << ")" << std::endl;
    l1d_init_current_pages_table();
    l1d_init_prev_requests_table();
    l1d_init_prev_prefetches_table();
    l1d_init_record_pages_table();
    l1d_init_ip_table();
  }

  uint32_t prefetcher_cache_operate(champsim::address address, champsim::address ip_addr, uint8_t cache_hit, bool useful_prefetch, access_type type,
                                    uint32_t metadata_in)
  {
    uint64_t addr = address.to<uint64_t>();
    uint64_t ip = ip_addr.to<uint64_t>();

    auto current_core_cycle = static_cast<uint64_t>(intern_->current_time.time_since_epoch() / intern_->clock_period);

    uint64_t line_addr = addr >> LOG2_BLOCK_SIZE;
    uint64_t page_addr = line_addr >> L1D_PAGE_BLOCKS_BITS;
    uint64_t offset = line_addr & L1D_PAGE_OFFSET_MASK;

    throttle_.on_access(line_addr, type != access_type::PREFETCH, cache_hit != 0, useful_prefetch, intern_->cpu);

    std::size_t pq_size = intern_->get_pq_size()[0];
    std::size_t pq_occupancy = intern_->get_pq_occupancy()[0];

    uint64_t index = l1d_get_current_pages_entry(page_addr);

    if (index == L1D_CURRENT_PAGES_TABLE_ENTRIES || !l1d_requested_offset_current_pages_table(index, offset)) {
      if (index < L1D_CURRENT_PAGES_TABLE_ENTRIES) {
        if (l1d_requested_offset_current_pages_table(index, offset))
          return metadata_in;

        uint64_t first_ip = l1d_update_demand_current_pages_table(index, offset);
        assert(l1d_ip_table[first_ip & L1D_IP_TABLE_INDEX_MASK] != L1D_IP_TABLE_NULL_POINTER);

        if (cache_hit) {
          uint64_t pref_latency = l1d_get_latency_prev_prefetches_table(index, offset);
          if (pref_latency != 0) {
            int b[L1D_CURRENT_PAGES_TABLE_NUM_BERTI_PER_ACCESS];
            l1d_get_berti_prev_requests_table(index, offset, current_core_cycle - pref_latency, b);
            for (int i = 0; i < L1D_CURRENT_PAGES_TABLE_NUM_BERTI_PER_ACCESS; i++) {
              if (b[i] == 0)
                break;
              assert(std::abs(b[i]) < L1D_PAGE_BLOCKS);
              l1d_add_berti_current_pages_table(index, b[i]);
            }
            l1d_reset_entry_prev_prefetches_table(index, offset);
          }
        }

        if (first_ip != ip) {
          l1d_ip_table[ip & L1D_IP_TABLE_INDEX_MASK] = l1d_ip_table[first_ip & L1D_IP_TABLE_INDEX_MASK];
        }
      } else {
        uint64_t victim_index = l1d_get_lru_current_pages_entry();
        assert(victim_index < L1D_CURRENT_PAGES_TABLE_ENTRIES);
        l1d_reset_pointer_prev_requests(victim_index);
        l1d_reset_pointer_prev_prefetches(victim_index);
        l1d_record_current_page(victim_index);

        index = victim_index;
        l1d_add_current_pages_table(index, page_addr, ip & L1D_IP_TABLE_INDEX_MASK, offset);

        uint64_t index_record = l1d_get_entry_record_pages_table(page_addr, offset);
        if (l1d_ip_table[ip & L1D_IP_TABLE_INDEX_MASK] == L1D_IP_TABLE_NULL_POINTER) {
          if (index_record == L1D_RECORD_PAGES_TABLE_ENTRIES) {
            uint64_t new_pointer = l1d_get_lru_record_pages_entry();
            l1d_ip_table[ip & L1D_IP_TABLE_INDEX_MASK] = new_pointer;
          } else {
            l1d_ip_table[ip & L1D_IP_TABLE_INDEX_MASK] = index_record;
          }
        } else if (l1d_ip_table[ip & L1D_IP_TABLE_INDEX_MASK] != index_record) {
          uint64_t new_pointer = l1d_get_lru_record_pages_entry();
          l1d_copy_entries_record_pages_table(l1d_ip_table[ip & L1D_IP_TABLE_INDEX_MASK], new_pointer);
          l1d_ip_table[ip & L1D_IP_TABLE_INDEX_MASK] = new_pointer;
        }
      }

      l1d_add_prev_requests_table(index, offset, current_core_cycle);

      // P01 throttle gate: learning above always runs, issue below respects deg_cap
      const uint8_t deg_cap = throttle_.current_degree_cap();
      if (deg_cap == 0) {
        return 0;
      }
      const int max_bursts = std::min<int>(L1D_MAX_NUM_BURST_PREFETCHES, static_cast<int>(deg_cap) - 1);

      uint64_t u_vector = 0;
      uint64_t first_offset = l1d_current_pages_table[index].first_offset;
      int b = 0;
      bool recorded = false;

      uint64_t ip_pointer = l1d_ip_table[ip & L1D_IP_TABLE_INDEX_MASK];
      uint64_t pgo_pointer = l1d_get_entry_record_pages_table(page_addr, first_offset);
      uint64_t pg_pointer = l1d_get_entry_record_pages_table(page_addr);
      uint64_t berti_confidence = 0;
      int current_berti = l1d_get_berti_current_pages_table(index, berti_confidence);
      uint64_t match_confidence = 0;

      if (pgo_pointer != L1D_RECORD_PAGES_TABLE_ENTRIES
          && (l1d_record_pages_table[pgo_pointer].u_vector | l1d_current_pages_table[index].u_vector) == l1d_record_pages_table[pgo_pointer].u_vector) {
        u_vector = l1d_record_pages_table[pgo_pointer].u_vector;
        b = l1d_record_pages_table[pgo_pointer].berti;
        match_confidence = 1;
        recorded = true;
      } else if (l1d_record_pages_table[ip_pointer].first_offset == first_offset
                 && (l1d_record_pages_table[ip_pointer].u_vector | l1d_current_pages_table[index].u_vector) == l1d_record_pages_table[ip_pointer].u_vector) {
        u_vector = l1d_record_pages_table[ip_pointer].u_vector;
        b = l1d_record_pages_table[ip_pointer].berti;
        match_confidence = 1;
        recorded = true;
      } else if (current_berti != 0 && berti_confidence >= L1D_BERTI_CTR_MED_HIGH_CONFIDENCE) {
        u_vector = l1d_current_pages_table[index].u_vector;
        b = current_berti;
      } else if (pg_pointer != L1D_RECORD_PAGES_TABLE_ENTRIES) {
        u_vector = l1d_record_pages_table[pg_pointer].u_vector;
        b = l1d_record_pages_table[pg_pointer].berti;
        recorded = true;
      } else if (l1d_record_pages_table[ip_pointer].u_vector) {
        u_vector = l1d_record_pages_table[ip_pointer].u_vector;
        b = l1d_record_pages_table[ip_pointer].berti;
        recorded = true;
      }

      if (first_offset == offset || l1d_current_pages_table[index].last_burst != 0) {
        uint64_t first_burst;
        if (l1d_current_pages_table[index].last_burst != 0) {
          first_burst = l1d_current_pages_table[index].last_burst;
          l1d_current_pages_table[index].last_burst = 0;
        } else if (b >= 0) {
          first_burst = offset + 1;
        } else {
          first_burst = offset - 1;
        }
        if (recorded && match_confidence && max_bursts > 0) {
          int bursts = 0;
          if (b > 0) {
            for (uint64_t i = first_burst; i < offset + static_cast<uint64_t>(b); i++) {
              if (static_cast<int>(i) >= L1D_PAGE_BLOCKS)
                break;
              uint64_t pf_line_addr = (page_addr << L1D_PAGE_BLOCKS_BITS) | i;
              uint64_t pf_addr = pf_line_addr << LOG2_BLOCK_SIZE;
              uint64_t pf_page_addr = pf_line_addr >> L1D_PAGE_BLOCKS_BITS;
              uint64_t pf_offset = pf_line_addr & L1D_PAGE_OFFSET_MASK;
              if (((uint64_t{1} << i) & u_vector) && !l1d_requested_offset_current_pages_table(index, pf_offset)) {
                if (pq_occupancy < pq_size && bursts < max_bursts) {
                  if (intern_->virtual_prefetch || pf_page_addr == page_addr) {
                    bool prefetched = intern_->prefetch_line(champsim::address{pf_addr}, true, 0);
                    if (prefetched) {
                      l1d_add_prev_prefetches_table(index, pf_offset, current_core_cycle);
                      throttle_.on_issue(pf_line_addr);
                      bursts++;
                    }
                  }
                } else {
                  l1d_current_pages_table[index].last_burst = i;
                  break;
                }
              }
            }
          } else if (b < 0) {
            for (int i = static_cast<int>(first_burst); i > static_cast<int>(offset) + b; i--) {
              if (i < 0)
                break;
              uint64_t pf_line_addr = (page_addr << L1D_PAGE_BLOCKS_BITS) | static_cast<uint64_t>(i);
              uint64_t pf_addr = pf_line_addr << LOG2_BLOCK_SIZE;
              uint64_t pf_page_addr = pf_line_addr >> L1D_PAGE_BLOCKS_BITS;
              uint64_t pf_offset = pf_line_addr & L1D_PAGE_OFFSET_MASK;
              if (((uint64_t{1} << i) & u_vector) && !l1d_requested_offset_current_pages_table(index, pf_offset)) {
                if (pq_occupancy < pq_size && bursts < max_bursts) {
                  if (intern_->virtual_prefetch || pf_page_addr == page_addr) {
                    bool prefetched = intern_->prefetch_line(champsim::address{pf_addr}, true, 0);
                    if (prefetched) {
                      l1d_add_prev_prefetches_table(index, pf_offset, current_core_cycle);
                      throttle_.on_issue(pf_line_addr);
                      bursts++;
                    }
                  }
                } else {
                  l1d_current_pages_table[index].last_burst = static_cast<uint64_t>(i);
                  break;
                }
              }
            }
          } else {
            for (int i = static_cast<int>(first_burst), j = static_cast<int>((first_offset << 1) - static_cast<uint64_t>(i));
                 i < L1D_PAGE_BLOCKS || j >= 0; i++, j = static_cast<int>((first_offset << 1) - static_cast<uint64_t>(i))) {
              if (i < L1D_PAGE_BLOCKS) {
                uint64_t pf_line_addr = (page_addr << L1D_PAGE_BLOCKS_BITS) | static_cast<uint64_t>(i);
                uint64_t pf_addr = pf_line_addr << LOG2_BLOCK_SIZE;
                uint64_t pf_page_addr = pf_line_addr >> L1D_PAGE_BLOCKS_BITS;
                uint64_t pf_offset = pf_line_addr & L1D_PAGE_OFFSET_MASK;
                if (((uint64_t{1} << i) & u_vector) && !l1d_requested_offset_current_pages_table(index, pf_offset)) {
                  if (pq_occupancy < pq_size && bursts < max_bursts) {
                    if (intern_->virtual_prefetch || pf_page_addr == page_addr) {
                      bool prefetched = intern_->prefetch_line(champsim::address{pf_addr}, true, 0);
                      if (prefetched) {
                        l1d_add_prev_prefetches_table(index, pf_offset, current_core_cycle);
                        throttle_.on_issue(pf_line_addr);
                        bursts++;
                      }
                    }
                  } else {
                    l1d_current_pages_table[index].last_burst = static_cast<uint64_t>(i);
                    break;
                  }
                }
              }
              if (j >= 0) {
                uint64_t pf_line_addr = (page_addr << L1D_PAGE_BLOCKS_BITS) | static_cast<uint64_t>(j);
                uint64_t pf_addr = pf_line_addr << LOG2_BLOCK_SIZE;
                uint64_t pf_page_addr = pf_line_addr >> L1D_PAGE_BLOCKS_BITS;
                uint64_t pf_offset = pf_line_addr & L1D_PAGE_OFFSET_MASK;
                if (((uint64_t{1} << j) & u_vector) && !l1d_requested_offset_current_pages_table(index, pf_offset)) {
                  if (pq_occupancy < pq_size && bursts < max_bursts) {
                    if (intern_->virtual_prefetch || pf_page_addr == page_addr) {
                      bool prefetched = intern_->prefetch_line(champsim::address{pf_addr}, true, 0);
                      if (prefetched) {
                        l1d_add_prev_prefetches_table(index, pf_offset, current_core_cycle);
                        throttle_.on_issue(pf_line_addr);
                        bursts++;
                      }
                    }
                  }
                }
              }
            }
          }
        }
      }

      if (b != 0) {
        uint64_t pf_line_addr = static_cast<uint64_t>(static_cast<int64_t>(line_addr) + b);
        uint64_t pf_addr = pf_line_addr << LOG2_BLOCK_SIZE;
        uint64_t pf_page_addr = pf_line_addr >> L1D_PAGE_BLOCKS_BITS;
        uint64_t pf_offset = pf_line_addr & L1D_PAGE_OFFSET_MASK;
        if (!l1d_requested_offset_current_pages_table(index, pf_offset) && (!match_confidence || ((uint64_t{1} << pf_offset) & u_vector))) {
          if (intern_->virtual_prefetch || pf_page_addr == page_addr) {
            bool prefetched = intern_->prefetch_line(champsim::address{pf_addr}, true, 0);
            if (prefetched) {
              l1d_add_prev_prefetches_table(index, pf_offset, current_core_cycle);
              throttle_.on_issue(pf_line_addr);
            }
          }
        }
      }
    }
    return 0;
  }

  uint32_t prefetcher_cache_fill(champsim::address address, long set, long way, uint8_t prefetch, champsim::address evicted_address, uint32_t metadata_in)
  {
    uint64_t addr = address.to<uint64_t>();
    uint64_t evicted_addr = evicted_address.to<uint64_t>();
    auto current_core_cycle = static_cast<uint64_t>(intern_->current_time.time_since_epoch() / intern_->clock_period);

    uint64_t line_addr = (addr >> LOG2_BLOCK_SIZE);
    uint64_t page_addr = line_addr >> L1D_PAGE_BLOCKS_BITS;
    uint64_t offset = line_addr & L1D_PAGE_OFFSET_MASK;

    throttle_.on_fill(line_addr, prefetch != 0);

    uint64_t pointer_prev = l1d_get_current_pages_entry(page_addr);
    if (pointer_prev < L1D_CURRENT_PAGES_TABLE_ENTRIES) {
      uint64_t pref_latency = l1d_get_and_set_latency_prev_prefetches_table(pointer_prev, offset, current_core_cycle);
      uint64_t demand_latency = l1d_get_latency_prev_requests_table(pointer_prev, offset, current_core_cycle);
      if (pref_latency == 0) {
        pref_latency = demand_latency;
      }
      if (demand_latency != 0) {
        int b[L1D_CURRENT_PAGES_TABLE_NUM_BERTI_PER_ACCESS];
        l1d_get_berti_prev_requests_table(pointer_prev, offset, current_core_cycle - (pref_latency + demand_latency), b);
        for (int i = 0; i < L1D_CURRENT_PAGES_TABLE_NUM_BERTI_PER_ACCESS; i++) {
          if (b[i] == 0)
            break;
          assert(std::abs(b[i]) < L1D_PAGE_BLOCKS);
          l1d_add_berti_current_pages_table(pointer_prev, b[i]);
        }
      }
    }

    uint64_t victim_index = l1d_get_current_pages_entry(evicted_addr >> LOG2_PAGE_SIZE);
    if (victim_index < L1D_CURRENT_PAGES_TABLE_ENTRIES) {
      l1d_record_current_page(victim_index);
      l1d_remove_current_table_entry(victim_index);
    }

    return 0;
  }

  void prefetcher_cycle_operate() {}

  void prefetcher_final_stats() { throttle_.print_stats("L1D"); }
};

#endif // BERTI_P01_IMPL_HPP

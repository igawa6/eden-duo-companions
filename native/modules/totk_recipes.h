// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "totk_recipes_catalog.h"
#include "totk_data.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace totk_recipes {

struct StockSlot {
  int32_t total_qty{0};
  int32_t slot_idx{-1};
};

using StockMap = std::map<std::string, StockSlot>;

inline StockMap build_stock(const auto& materials_pouch) {
  StockMap out;
  for (const auto& entry : materials_pouch) {
    if (entry.actor.empty() || entry.value <= 0 || entry.slot_idx < 0) continue;
    auto& s = out[entry.actor];
    s.total_qty += entry.value;
    if (s.slot_idx < 0) s.slot_idx = entry.slot_idx;
  }
  return out;
}

inline const MaterialCookInfo* find_material_cook_info(const std::string& actor) {
  const auto& tbl = material_cook_table();
  auto it = std::lower_bound(tbl.begin(), tbl.end(), actor,
                             [](const MaterialCookInfo& m, const std::string& key) {
                               return std::string_view(m.actor) < key;
                             });
  if (it != tbl.end() && actor == it->actor) return &(*it);
  return nullptr;
}

inline std::vector<std::string> recipe_witness(const RecipeRule& rule, const StockMap& stock) {
  if (rule.groups.empty() || rule.groups.size() > 5) return {};
  std::vector<std::string> result(rule.groups.size());
  std::map<std::string, size_t> assigned;
  auto augment = [&](auto&& self, size_t group, std::set<std::string>& visited) -> bool {
    for (const auto& actor : rule.groups[group]) {
      const auto it = stock.find(actor);
      if (it == stock.end() || it->second.total_qty <= 0 || !visited.insert(actor).second) continue;
      const auto old = assigned.find(actor);
      if (old == assigned.end() || self(self, old->second, visited)) {
        assigned[actor] = group;
        result[group] = actor;
        return true;
      }
    }
    return false;
  };
  for (size_t i = 0; i < rule.groups.size(); ++i) {
    std::set<std::string> visited;
    if (!augment(augment, i, visited)) return {};
  }
  return result;
}

// Compute best owned alternatives sorted: owned items first (preserving catalog order), then unowned
inline std::vector<size_t> ordered_alternatives(const RecipeRule& rule, size_t slot, const StockMap& stock) {
  std::vector<size_t> out;
  if (slot >= rule.groups.size()) return out;
  const auto& g = rule.groups[slot];
  for (int pass = 0; pass < 2; ++pass) {
    for (size_t i = 0; i < g.size(); ++i) {
      const auto it = stock.find(g[i]);
      const bool owned = (it != stock.end() && it->second.total_qty > 0);
      if (owned == (pass == 0)) out.push_back(i);
    }
  }
  return out;
}

inline bool recipe_matches_eff_bucket(const RecipeRule& rule, int eff_bucket, const StockMap& stock) {
  if (eff_bucket == 0) return true;
  auto matches_id = [&](uint8_t eid) -> bool {
    switch (eff_bucket) {
      case 1: return eid == EFF_LifeRecover || eid == EFF_LifeMaxUp;
      case 2: return eid == EFF_LifeRepair || eid == EFF_MiasmaGuard;
      case 3: return eid == EFF_StaminaRecover || eid == EFF_ExStaminaMaxUp;
      case 4: return eid == EFF_AttackUp || eid == EFF_DefenseUp || eid == EFF_AttackUpCold ||
                     eid == EFF_AttackUpHot || eid == EFF_AttackUpThunderstorm;
      case 5: return eid == EFF_AllSpeed || eid == EFF_QuietnessUp || eid == EFF_SwimSpeedUp || eid == EFF_NotSlippy;
      case 6: return eid == EFF_ResistCold || eid == EFF_ResistHot || eid == EFF_ResistElectric ||
                     eid == EFF_ResistBurn || eid == EFF_LightEmission;
      default: return true;
    }
  };
  for (const auto& g : rule.groups) {
    // Check owned items first, or any item in a small group
    for (const auto& actor : g) {
      const auto it = stock.find(actor);
      const bool owned = (it != stock.end() && it->second.total_qty > 0);
      if (!owned && g.size() > 8) continue;
      if (const auto* mc = find_material_cook_info(actor)) {
        if (matches_id(mc->effect_id)) return true;
      }
    }
  }
  return false;
}

struct RecipesState {
  int kind_filter{0}; // 0=TOUT, 1=PRETES, 2=PLATS, 3=REMEDES
  int eff_filter{0};  // 0..6
  int page{0};
  size_t selected_idx{0};
  std::array<size_t, 5> alt_indices{};

  static const char* eff_filter_label(int ef) {
    static constexpr const char* kLabels[7] = {
      "EFFET : TOUS", "CŒURS / MAX", "MIASMES", "ENDURANCE", "ATQ / DÉF", "VITESSE / DISCR.", "CLIMAT / LUM."
    };
    return (ef >= 0 && ef < 7) ? kLabels[ef] : kLabels[0];
  }

  std::vector<size_t> visible_indices(const StockMap& stock) const {
    const auto& cat = recipe_catalog();
    std::vector<size_t> out;
    out.reserve(cat.size());
    for (size_t i = 0; i < cat.size(); ++i) {
      const auto& r = cat[i];
      if (kind_filter == 2 && r.kind != 0) continue;
      if (kind_filter == 3 && r.kind != 1) continue;
      if (kind_filter == 1 && recipe_witness(r, stock).empty()) continue;
      if (!recipe_matches_eff_bucket(r, eff_filter, stock)) continue;
      out.push_back(i);
    }
    std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b) {
      const bool ra = !recipe_witness(cat[a], stock).empty();
      const bool rb = !recipe_witness(cat[b], stock).empty();
      if (ra != rb) return ra > rb;
      // Put edible dishes/elixirs (kind < 2) before failure dishes (kind == 2)
      const int fa = (cat[a].kind == 2) ? 1 : 0;
      const int fb = (cat[b].kind == 2) ? 1 : 0;
      if (fa != fb) return fa < fb;
      // Prefer single-slot iconic recipes over complex combos when sorting by card_order
      if (cat[a].card_order != cat[b].card_order) return cat[a].card_order < cat[b].card_order;
      return a < b;
    });
    // Deduplicate multiple ingredient-combination variants of the same dish result, keeping the best/ready one
    std::vector<size_t> dedup;
    std::set<std::string> seen_results;
    dedup.reserve(out.size());
    for (size_t idx : out) {
      if (seen_results.insert(cat[idx].result).second) {
        dedup.push_back(idx);
      }
    }
    return dedup;
  }

  void select_recipe(size_t catalog_idx, const StockMap& stock) {
    const auto& cat = recipe_catalog();
    if (catalog_idx >= cat.size()) return;
    selected_idx = catalog_idx;
    alt_indices.fill(0);
    const auto& r = cat[catalog_idx];
    const auto w = recipe_witness(r, stock);
    if (!w.empty()) {
      for (size_t i = 0; i < w.size() && i < 5; ++i) {
        auto it = std::find(r.groups[i].begin(), r.groups[i].end(), w[i]);
        if (it != r.groups[i].end()) {
          alt_indices[i] = static_cast<size_t>(it - r.groups[i].begin());
        }
      }
    } else {
      for (size_t i = 0; i < r.groups.size() && i < 5; ++i) {
        const auto ord = ordered_alternatives(r, i, stock);
        if (!ord.empty()) alt_indices[i] = ord.front();
      }
    }
  }

  void cycle_slot_alternative(size_t slot, const StockMap& stock) {
    const auto& cat = recipe_catalog();
    if (selected_idx >= cat.size()) return;
    const auto& r = cat[selected_idx];
    if (slot >= r.groups.size()) return;
    const auto ord = ordered_alternatives(r, slot, stock);
    if (ord.size() <= 1) return;
    auto it = std::find(ord.begin(), ord.end(), alt_indices[slot]);
    size_t pos = (it == ord.end()) ? 0 : static_cast<size_t>(it - ord.begin());
    alt_indices[slot] = ord[(pos + 1) % ord.size()];
  }

  std::vector<int32_t> hold_slots(const StockMap& stock) const {
    const auto& cat = recipe_catalog();
    if (selected_idx >= cat.size()) return {};
    const auto& r = cat[selected_idx];
    if (r.groups.empty() || r.groups.size() > 5) return {};
    std::vector<int32_t> slots;
    std::map<int32_t, int32_t> used_counts;
    for (size_t i = 0; i < r.groups.size(); ++i) {
      const auto& g = r.groups[i];
      if (g.empty()) return {};
      const std::string& actor = g[alt_indices[i] % g.size()];
      const auto it = stock.find(actor);
      if (it == stock.end() || it->second.slot_idx < 0) return {};
      int32_t& used = used_counts[it->second.slot_idx];
      if (used + 1 > it->second.total_qty) return {};
      used += 1;
      slots.push_back(it->second.slot_idx);
    }
    return slots;
  }
};

} // namespace totk_recipes

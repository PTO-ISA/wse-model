#pragma once

#include "../workload.hpp"

namespace wse::cal {
constexpr unsigned latency = 1, links = 134, fifo_depth = 4, arm = 8;

// Results 40 and 41 report the Calendar domain and fabric occupancy.
constexpr std::array posts = {
    &Inputs::post0,  &Inputs::post1,  &Inputs::post2,  &Inputs::post3,
    &Inputs::post4,  &Inputs::post5,  &Inputs::post6,  &Inputs::post7,
    &Inputs::post8,  &Inputs::post9,  &Inputs::post10, &Inputs::post11,
    &Inputs::post12, &Inputs::post13, &Inputs::post14, &Inputs::post15,
    &Inputs::post16, &Inputs::post17, &Inputs::post18, &Inputs::post19,
    &Inputs::post20, &Inputs::post21, &Inputs::post22, &Inputs::post23,
    &Inputs::post24, &Inputs::post25, &Inputs::post26, &Inputs::post27,
    &Inputs::post28, &Inputs::post29, &Inputs::post30, &Inputs::post31,
    &Inputs::post32, &Inputs::post33, &Inputs::post34, &Inputs::post35,
    &Inputs::post36, &Inputs::post37, &Inputs::post38, &Inputs::post39};
constexpr std::array statuses = {
    &Outputs::result_42, &Outputs::result_43, &Outputs::result_44,
    &Outputs::result_45, &Outputs::result_46, &Outputs::result_47,
    &Outputs::result_48, &Outputs::result_49, &Outputs::result_50,
    &Outputs::result_51, &Outputs::result_52, &Outputs::result_53,
    &Outputs::result_54, &Outputs::result_55, &Outputs::result_56,
    &Outputs::result_57, &Outputs::result_58, &Outputs::result_59,
    &Outputs::result_60, &Outputs::result_61, &Outputs::result_62,
    &Outputs::result_63, &Outputs::result_64, &Outputs::result_65,
    &Outputs::result_66, &Outputs::result_67, &Outputs::result_68,
    &Outputs::result_69, &Outputs::result_70, &Outputs::result_71,
    &Outputs::result_72, &Outputs::result_73, &Outputs::result_74,
    &Outputs::result_75, &Outputs::result_76, &Outputs::result_77,
    &Outputs::result_78, &Outputs::result_79, &Outputs::result_80,
    &Outputs::result_81};
static_assert(posts.size() == nodes && statuses.size() == nodes);
} // namespace wse::cal

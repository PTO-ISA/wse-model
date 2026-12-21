#pragma once

#include "pycircuit_system.hpp"
#include <array>

namespace wse {
using Inputs = pyc_dut::Inputs;
using Outputs = pyc_dut::Outputs;

// Fixed mesh geometry and DMA dimensions for the adapter and checks.
constexpr unsigned rows = 5, cols = 8, nodes = rows * cols;
constexpr unsigned pes = 4, tags = 2 * pes, payload = 52;

constexpr std::array engines = {&core::CoreStatus::pe0, &core::CoreStatus::pe1,
                                &core::CoreStatus::pe2, &core::CoreStatus::pe3};

#ifdef WSE_CORE_ONLY
constexpr std::array images = {&Inputs::image0};
constexpr std::array statuses = {&Outputs::result_1};
#else
// Four PE preload lanes and one status bundle per Core, in row-major order.
constexpr std::array images = {
    &Inputs::image0,  &Inputs::image1,  &Inputs::image2,  &Inputs::image3,
    &Inputs::image4,  &Inputs::image5,  &Inputs::image6,  &Inputs::image7,
    &Inputs::image8,  &Inputs::image9,  &Inputs::image10, &Inputs::image11,
    &Inputs::image12, &Inputs::image13, &Inputs::image14, &Inputs::image15,
    &Inputs::image16, &Inputs::image17, &Inputs::image18, &Inputs::image19,
    &Inputs::image20, &Inputs::image21, &Inputs::image22, &Inputs::image23,
    &Inputs::image24, &Inputs::image25, &Inputs::image26, &Inputs::image27,
    &Inputs::image28, &Inputs::image29, &Inputs::image30, &Inputs::image31,
    &Inputs::image32, &Inputs::image33, &Inputs::image34, &Inputs::image35,
    &Inputs::image36, &Inputs::image37, &Inputs::image38, &Inputs::image39};
constexpr std::array statuses = {
    &Outputs::result_0,  &Outputs::result_1,  &Outputs::result_2,
    &Outputs::result_3,  &Outputs::result_4,  &Outputs::result_5,
    &Outputs::result_6,  &Outputs::result_7,  &Outputs::result_8,
    &Outputs::result_9,  &Outputs::result_10, &Outputs::result_11,
    &Outputs::result_12, &Outputs::result_13, &Outputs::result_14,
    &Outputs::result_15, &Outputs::result_16, &Outputs::result_17,
    &Outputs::result_18, &Outputs::result_19, &Outputs::result_20,
    &Outputs::result_21, &Outputs::result_22, &Outputs::result_23,
    &Outputs::result_24, &Outputs::result_25, &Outputs::result_26,
    &Outputs::result_27, &Outputs::result_28, &Outputs::result_29,
    &Outputs::result_30, &Outputs::result_31, &Outputs::result_32,
    &Outputs::result_33, &Outputs::result_34, &Outputs::result_35,
    &Outputs::result_36, &Outputs::result_37, &Outputs::result_38,
    &Outputs::result_39};
static_assert(images.size() == nodes && statuses.size() == nodes);
#endif
constexpr std::array completions = {&dma::DmaStatus::c0, &dma::DmaStatus::c1,
                                    &dma::DmaStatus::c2, &dma::DmaStatus::c3,
                                    &dma::DmaStatus::c4, &dma::DmaStatus::c5,
                                    &dma::DmaStatus::c6, &dma::DmaStatus::c7};
static_assert(completions.size() == tags);
} // namespace wse

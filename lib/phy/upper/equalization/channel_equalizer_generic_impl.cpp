// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Channel equalizer implementation for the Zero Forcing and the Minimum Mean Square Error.

#include "channel_equalizer_generic_impl.h"
#include "equalize_mmse_mxn_simd.h"
#include "equalize_zf_1xn.h"
#include "equalize_zf_2xn.h"
#include "equalize_zf_mxn_simd.h"
#include "interleave_layers.h"
#include "ocudu/adt/bounded_bitset.h"
#include "ocudu/adt/format.h"
#include "ocudu/adt/interval.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/ocuduvec/conversion.h"
#include "ocudu/ocuduvec/copy.h"
#include "ocudu/phy/support/re_buffer.h"
#include "ocudu/phy/upper/equalization/modular_ch_est_list.h"
#include "ocudu/support/math/math_utils.h"
#include <numeric>

using namespace ocudu;

/// Assert that the dimensions of the equalizer input and output data structures match.
static inline void assert_sizes(
    span<const cf_t>                                 eq_symbols,
    span<const float>                                eq_noise_vars,
    const re_buffer_reader<cbf16_t>&                 ch_symbols,
    const channel_equalizer::ch_est_list&            ch_estimates,
    span<const float>                                noise_var_estimates,
    channel_equalizer::channel_equalizer_bundle_size bundle_size = channel_equalizer::channel_equalizer_bundle_size::n1)
{
  // Rx symbols dimensions.
  unsigned ch_symb_nof_re       = ch_symbols.get_nof_re();
  unsigned ch_symb_nof_rx_ports = ch_symbols.get_nof_slices();

  // Output symbols dimensions.
  unsigned eq_symb_nof_re = eq_symbols.size();

  // Noise var estimates dimensions.
  unsigned nvar_ests_nof_rx_ports = noise_var_estimates.size();

  // Output noise vars dimensions.
  unsigned eq_nvars_nof_re = eq_noise_vars.size();

  // Channel estimates dimensions.
  unsigned ch_ests_nof_re        = ch_estimates.get_nof_re();
  unsigned ch_ests_nof_rx_ports  = ch_estimates.get_nof_rx_ports();
  unsigned ch_ests_nof_tx_layers = ch_estimates.get_nof_tx_layers();

  // Channel equalizer bundle size, in REs.
  auto bundle_size_re = static_cast<unsigned>(bundle_size);

  // Assert that the number of Resource Elements is the same for both inputs.
  ocudu_assert(ch_symb_nof_re == ch_ests_nof_re,
               "The number of channel estimates (i.e., {}) is not equal to the number of input RE (i.e., {}).",
               ch_symb_nof_re,
               ch_ests_nof_re);

  // Assert that the number of Resource Elements is the same for both outputs.
  ocudu_assert(eq_symb_nof_re == eq_nvars_nof_re,
               "The number of equalized RE (i.e., {}) is not equal to the number of noise variances (i.e., {}).",
               eq_symb_nof_re,
               eq_nvars_nof_re);

  // Assert that the number of receive ports is within the valid range.
  static constexpr interval<unsigned, true> nof_rx_ports_range(1, channel_equalizer_generic_impl::max_nof_ports);
  ocudu_assert(nof_rx_ports_range.contains(ch_ests_nof_rx_ports),
               "The number of receive ports (i.e., {}) must be in the range {}.",
               ch_ests_nof_rx_ports,
               nof_rx_ports_range);

  // Assert that the number of receive ports matches.
  ocudu_assert((ch_ests_nof_rx_ports == ch_symb_nof_rx_ports) && (ch_ests_nof_rx_ports == nvar_ests_nof_rx_ports),
               "Number of Rx ports does not match: \n"
               "Received symbols Rx ports:\t {}\n"
               "Noise variance estimates Rx ports: \t {}\n"
               "Channel estimates Rx ports:\t {}",
               ch_symb_nof_rx_ports,
               nvar_ests_nof_rx_ports,
               ch_ests_nof_rx_ports);

  // Assert that the number of transmit layers matches.
  ocudu_assert(ch_ests_nof_re * ch_ests_nof_tx_layers == eq_symb_nof_re,
               "The number of channel estimates (i.e., {}) and number of layers (i.e., {}) is not consistent with the "
               "number of equalized RE (i.e., {}).",
               ch_ests_nof_re,
               ch_ests_nof_tx_layers,
               eq_symb_nof_re);

  // Assert that the number of channel estimates is valid with the channel equalizer bundle size in REs.
  ocudu_assert(ch_ests_nof_re % bundle_size_re == 0,
               "The number of channel estimates (i.e., {}) must be a multiple of the bundle size in REs (i.e., {}).",
               ch_ests_nof_re,
               bundle_size_re);
}

/// Calls the equalizer function for receive spatial diversity with the appropriate number of receive ports.
template <unsigned NOF_PORTS>
static void equalize_zf_single_tx_layer(unsigned                              nof_ports,
                                        span<cf_t>                            eq_symbols,
                                        span<float>                           eq_noise_vars,
                                        const re_buffer_reader<cbf16_t>&      ch_symbols,
                                        const channel_equalizer::ch_est_list& ch_estimates,
                                        span<const float>                     noise_var,
                                        float                                 tx_scaling)
{
  if (NOF_PORTS != nof_ports) {
    // Recursive call.
    return equalize_zf_single_tx_layer<NOF_PORTS - 1>(
        nof_ports, eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
  }

  // Perform equalization.
  equalize_zf_1xn<NOF_PORTS>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
}

/// Specialization for a single receive port.
template <>
void equalize_zf_single_tx_layer<1>(unsigned /**/,
                                    span<cf_t>                            eq_symbols,
                                    span<float>                           eq_noise_vars,
                                    const re_buffer_reader<cbf16_t>&      ch_symbols,
                                    const channel_equalizer::ch_est_list& ch_estimates,
                                    span<const float>                     noise_var,
                                    float                                 tx_scaling)
{
  // Perform equalization.
  equalize_zf_1xn<1>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
}

template <unsigned NOF_PORTS>
static void equalize_zf_single_tx_layer_reduction(span<cf_t>                            eq_symbols,
                                                  span<float>                           eq_noise_vars,
                                                  const re_buffer_reader<cbf16_t>&      ch_symbols,
                                                  const channel_equalizer::ch_est_list& ch_estimates,
                                                  span<const float>                     noise_var,
                                                  float                                 tx_scaling)
{
  static constexpr unsigned nof_layers = 1;
  unsigned                  nof_ports  = noise_var.size();

  // Function for checking if a noise variance is valid.
  const auto func_valid_noise_var = [](float nvar) {
    return (nvar > 0) && (nvar < std::numeric_limits<float>::infinity());
  };

  // Count the number of valid noise variances.
  unsigned nof_valid_noise_var = std::count_if(noise_var.begin(), noise_var.end(), func_valid_noise_var);

  // No valid noise variances, fill output with invalid data.
  if (nof_valid_noise_var == 0) {
    ocuduvec::zero(eq_symbols);
    ocuduvec::fill(eq_noise_vars, std::numeric_limits<float>::infinity());
    return;
  }

  // Exclude the ports that are invalid.
  if (nof_valid_noise_var != nof_ports) {
    // Reduce ports.
    static_vector<float, NOF_PORTS>              reduced_noise_var(nof_valid_noise_var);
    modular_re_buffer_reader<cbf16_t, NOF_PORTS> reduced_ch_symbols(nof_ports, ch_symbols.get_nof_re());
    modular_ch_est_list<NOF_PORTS>               reduced_ch_estimates(ch_symbols.get_nof_re(), nof_ports, nof_layers);
    for (unsigned i_port = 0, i_reduced_port = 0; i_port != nof_ports; ++i_port) {
      if (func_valid_noise_var(noise_var[i_port])) {
        reduced_noise_var[i_reduced_port] = noise_var[i_port];
        reduced_ch_symbols.set_slice(i_reduced_port, ch_symbols.get_slice(i_port));
        reduced_ch_estimates.set_channel(ch_estimates.get_channel(i_port, 0), i_reduced_port, 0);
        ++i_reduced_port;
      }
    }

    // Equalize. The number of ports must be at least one less than before.
    equalize_zf_single_tx_layer<NOF_PORTS - 1>(nof_valid_noise_var,
                                               eq_symbols,
                                               eq_noise_vars,
                                               reduced_ch_symbols,
                                               reduced_ch_estimates,
                                               reduced_noise_var,
                                               tx_scaling);
    return;
  }

  // Perform equalization for all ports.
  equalize_zf_single_tx_layer<NOF_PORTS>(
      nof_valid_noise_var, eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
}

template <unsigned NofLayers, unsigned NofPorts>
static void equalize_zf_mxn(span<cf_t>                            eq_symbols,
                            span<float>                           noise_vars,
                            const re_buffer_reader<cbf16_t>&      ch_symbols,
                            const channel_equalizer::ch_est_list& ch_estimates,
                            float                                 noise_var_est,
                            float                                 tx_scaling)
{
  unsigned i_re   = 0;
  unsigned nof_re = ch_symbols.get_nof_re();

  ocudu_assert(eq_symbols.size() == NofLayers * nof_re, "Invalid equalized symbol size.");
  ocudu_assert(noise_vars.size() == NofLayers * nof_re, "Invalid noise variance size.");
  ocudu_assert(ch_symbols.get_nof_slices() == NofPorts,
               "Invalid channel symbols number of ports (i.e., {}).",
               ch_symbols.get_nof_slices());
  ocudu_assert(ch_estimates.get_nof_rx_ports() == NofPorts,
               "Invalid channel estimates number of ports (i.e., {}).",
               ch_estimates.get_nof_rx_ports());
  ocudu_assert(ch_estimates.get_nof_tx_layers() == NofLayers,
               "Invalid channel estimates number of layers (i.e., {}).",
               ch_estimates.get_nof_tx_layers());

  // Skip processing if the noise variance is NaN, infinity or negative.
  if (!std::isnormal(noise_var_est) || (noise_var_est < 0.0F)) {
    ocuduvec::zero(eq_symbols);
    std::fill(noise_vars.begin(), noise_vars.end(), std::numeric_limits<float>::infinity());
    return;
  }

  // Extract views of input data.
  std::array<span<const cbf16_t>, NofPorts>                        ch_symbols_view;
  std::array<std::array<span<const cbf16_t>, NofLayers>, NofPorts> ch_estimates_view;
  for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
    ch_symbols_view[i_port] = ch_symbols.get_slice(i_port);
    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      ch_estimates_view[i_port][i_layer] = ch_estimates.get_channel(i_port, i_layer);
    }
  }

  // Process entire batches of OCUDU_SIMD_CF_SIZE batches.
  for (unsigned nof_re_end = (nof_re / OCUDU_SIMD_CF_SIZE) * OCUDU_SIMD_CF_SIZE; i_re != nof_re_end;
       i_re += OCUDU_SIMD_CF_SIZE) {
    // Prepare channel matrix.
    simd_cf_t ch_symbols_re[NofPorts];
    simd_cf_t ch_estimates_re[NofPorts][NofLayers];
    for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
      ch_symbols_re[i_port] = ocudu_simd_loadu(&ch_symbols_view[i_port][i_re]);
      for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
        simd_cf_t ch_estimates_simd = ocudu_simd_loadu(&ch_estimates_view[i_port][i_layer][i_re]);
        ch_estimates_simd *= tx_scaling;
        ch_estimates_re[i_port][i_layer] = ch_estimates_simd;
      }
    }

    simd_cf_t eq_symbols_re[NofLayers];
    simd_f_t  noise_vars_re[NofLayers];

    equalize_zf_mxn_simd<NofLayers, NofPorts>(
        eq_symbols_re, noise_vars_re, ch_symbols_re, ch_estimates_re, noise_var_est);

    // Store results.
    interleave_layers_simd<NofLayers>(eq_symbols.subspan(i_re * NofLayers, OCUDU_SIMD_CF_SIZE * NofLayers),
                                      eq_symbols_re);
    interleave_layers_simd<NofLayers>(noise_vars.subspan(i_re * NofLayers, OCUDU_SIMD_F_SIZE * NofLayers),
                                      noise_vars_re);
  }

  // Calculate remainder number RE to process.
  nof_re = nof_re - i_re;

  // Prepare channel matrix.
  simd_cf_t ch_symbols_re[NofPorts];
  simd_cf_t ch_estimates_re[NofPorts][NofLayers];
  for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
    std::array<cbf16_t, OCUDU_SIMD_CF_SIZE> temp_ch_symbols = {};
    ocuduvec::copy(span<cbf16_t>(temp_ch_symbols).first(nof_re), ch_symbols_view[i_port].last(nof_re));
    ch_symbols_re[i_port] = ocudu_simd_loadu(temp_ch_symbols.data());

    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      std::array<cbf16_t, OCUDU_SIMD_CF_SIZE> temp_ch_estimates = {};
      ocuduvec::copy(span<cbf16_t>(temp_ch_estimates).first(nof_re), ch_estimates_view[i_port][i_layer].last(nof_re));

      simd_cf_t ch_estimates_simd = ocudu_simd_loadu(temp_ch_estimates.data());
      ch_estimates_simd *= tx_scaling;
      ch_estimates_re[i_port][i_layer] = ch_estimates_simd;
    }
  }

  simd_cf_t eq_symbols_re[NofLayers];
  simd_f_t  noise_vars_re[NofLayers];

  // Actual equalization.
  equalize_zf_mxn_simd<NofLayers, NofPorts>(
      eq_symbols_re, noise_vars_re, ch_symbols_re, ch_estimates_re, noise_var_est);

  // Store results.
  interleave_layers_generic<NofLayers>(eq_symbols.subspan(i_re * NofLayers, nof_re * NofLayers), eq_symbols_re);
  interleave_layers_generic<NofLayers>(noise_vars.subspan(i_re * NofLayers, nof_re * NofLayers), noise_vars_re);
}

/// Precoders of a batch of bundles, indexed by layer, port and bundle.
template <unsigned NofLayers, unsigned NofPorts>
using bundle_batch_precoders = std::array<std::array<std::array<cf_t, OCUDU_SIMD_CF_SIZE>, NofPorts>, NofLayers>;

/// Post-equalization noise variances of a batch of bundles, indexed by layer and bundle.
template <unsigned NofLayers>
using bundle_batch_noise_vars = std::array<std::array<float, OCUDU_SIMD_F_SIZE>, NofLayers>;

/// \brief Equalizes a batch of \c OCUDU_SIMD_CF_SIZE REs with the precoders of the bundles they belong to.
///
/// \tparam     NofLayers         Number of transmit layers.
/// \tparam     NofPorts          Number of receive ports.
/// \tparam     BundleSize        Number of REs per bundle.
/// \param[out] eq_symbols_re     Equalized symbols, per layer.
/// \param[out] noise_vars_re     Post-equalization noise variances, per layer.
/// \param[in]  ch_symbols_re     Received symbols, per port.
/// \param[in]  w                 Precoders of a batch of bundles.
/// \param[in]  w_noise_vars      Post-equalization noise variances of a batch of bundles.
/// \param[in]  lane_idx          SIMD lane indices, i.e., [0, 1, ..., OCUDU_SIMD_F_SIZE - 1].
/// \param[in]  i_re              Index of the first RE of the batch, relative to the first RE of the bundle batch.
/// \param[in]  nof_batch_bundles Number of valid bundles in \c w and \c w_noise_vars.
template <unsigned NofLayers, unsigned NofPorts, unsigned BundleSize>
static void equalize_batch(simd_cf_t (&eq_symbols_re)[NofLayers],
                           simd_f_t (&noise_vars_re)[NofLayers],
                           const simd_cf_t (&ch_symbols_re)[NofPorts],
                           const bundle_batch_precoders<NofLayers, NofPorts>& w,
                           const bundle_batch_noise_vars<NofLayers>&          w_noise_vars,
                           simd_f_t                                           lane_idx,
                           unsigned                                           i_re,
                           unsigned                                           nof_batch_bundles)
{
  // Maximum number of bundles, i.e., of different precoders, that a batch of OCUDU_SIMD_CF_SIZE REs can span. Batches
  // start at multiples of the SIMD register size, so the largest RE offset of a batch start within a bundle is the
  // bundle size minus the GCD of both sizes.
  static constexpr unsigned max_re_offset_in_bundle =
      BundleSize - std::gcd(static_cast<unsigned>(OCUDU_SIMD_CF_SIZE), BundleSize);
  static constexpr unsigned max_nof_precoders_per_re_batch =
      divide_ceil(max_re_offset_in_bundle + OCUDU_SIMD_CF_SIZE, BundleSize);

  // Local index of the bundle of the first RE in the batch.
  unsigned i_lane = i_re / BundleSize;
  // RE offset of the batch start within that bundle.
  unsigned re_offset_in_bundle = i_re % BundleSize;

  // Start with the precoder of the first bundle for all REs.
  simd_cf_t w_simd[NofLayers][NofPorts];
  for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
    for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
      w_simd[i_layer][i_port] = ocudu_simd_cf_set1(w[i_layer][i_port][i_lane]);
    }
    noise_vars_re[i_layer] = ocudu_simd_f_set1(w_noise_vars[i_layer][i_lane]);
  }

  // Overwrite the REs that belong to each of the following bundles with their precoder. Bundle indices beyond the last
  // bundle of the batch only correspond to SIMD lanes past the last RE, which are discarded. They are clamped to the
  // last bundle to stay within the bounds of the precoder arrays.
  for (unsigned i_precoder = 1; i_precoder != max_nof_precoders_per_re_batch; ++i_precoder) {
    unsigned i_lane_precoder = std::min(i_lane + i_precoder, nof_batch_bundles - 1);

    // Mask of REs that precede the first RE of this bundle, which keep the precoder selected so far.
    simd_sel_t previous_bundle_mask =
        ocudu_simd_f_gt(ocudu_simd_f_set1(i_precoder * BundleSize - re_offset_in_bundle), lane_idx);

    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
        w_simd[i_layer][i_port] = ocudu_simd_cf_select(
            ocudu_simd_cf_set1(w[i_layer][i_port][i_lane_precoder]), w_simd[i_layer][i_port], previous_bundle_mask);
      }
      noise_vars_re[i_layer] = ocudu_simd_f_select(
          ocudu_simd_f_set1(w_noise_vars[i_layer][i_lane_precoder]), noise_vars_re[i_layer], previous_bundle_mask);
    }
  }

  // Apply equalization.
  for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
    eq_symbols_re[i_layer] = ocudu_simd_cf_set1(0);
    for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
      eq_symbols_re[i_layer] += ocudu_simd_cf_prod(ch_symbols_re[i_port], w_simd[i_layer][i_port]);
    }
  }
}

namespace {

/// \brief Mask of the valid channel estimates of a bundle, with one bit per RE.
///
/// Bit \c i is set if the channel estimate of the i-th RE of the bundle is valid.
/// \tparam BundleSize Number of REs per bundle.
template <unsigned BundleSize>
struct bundle_mask_traits {
  static_assert((BundleSize > 1) && (BundleSize <= 32), "The bundle mask must fit in 32 bits.");

  /// Mask type.
  using type = uint32_t;
  /// Mask with the channel estimates of all the REs in the bundle valid.
  static constexpr type all_valid = mask_lsb_ones<type>(BundleSize);
};

/// Mask of the valid channel estimates of a bundle.
template <unsigned BundleSize>
using bundle_mask_t = typename bundle_mask_traits<BundleSize>::type;

/// Mean channel estimate of a bundle, and mask of the channel estimates that went into it.
template <unsigned BundleSize>
struct bundle_estimates_result {
  /// Mean of the valid channel estimates of the bundle. Zero if none is valid.
  cf_t mean;
  /// Mask of the valid channel estimates of the bundle, i.e., REs which are not NaN, infinity or zero.
  bundle_mask_t<BundleSize> valid_mask;
  /// Mask of the REs to be erased of the bundle, i.e., REs which are NaN or infinity.
  bundle_mask_t<BundleSize> erasure_mask;
};

} // namespace

/// \brief Process the channel estimates of the bundle.
///
/// It computes the mean of the channel estimates of size \c BundleSize. If any estimate is invalid (zero, NaN,
/// infinity) it is not taken into account for the average computation. A mask is returned for valid REs (not zero, NaN,
/// or infinity) and for REs to be erased (set to zero in the equalizer output, i.e., NaN or infinity).
///
/// \tparam    BundleSize Number of REs per bundle.
/// \param[in] ch_est     Pointer to the first channel estimate of the bundle.
/// \return The mean channel estimate of the bundle.
template <unsigned BundleSize>
static inline bundle_estimates_result<BundleSize> process_bundle_estimates(const cbf16_t* ch_est)
{
  using mask_traits = bundle_mask_traits<BundleSize>;

  // Scaling to apply if all REs in the bundle are valid.
  static constexpr float default_scaling = 1.0F / static_cast<float>(BundleSize);
  // Initially set to all zeros - no estimate is valid.
  bundle_mask_t<BundleSize> valid_mask = 0;
  // Initially set to all zeros - no RE is erased.
  bundle_mask_t<BundleSize> erasure_mask = 0;

  float sum_re = 0.0F;
  float sum_im = 0.0F;
  for (unsigned i_re = 0; i_re != BundleSize; ++i_re) {
    float re = to_float(ch_est[i_re].real);
    float im = to_float(ch_est[i_re].imag);

    // The RE is erased if any component is NaN or infinite. The estimate is valid if it is finite and not zero.
    bool is_finite = std::isfinite(re) && std::isfinite(im);
    bool is_valid  = is_finite && ((re != 0.0F) || (im != 0.0F));

    sum_re += is_valid ? re : 0.0F;
    sum_im += is_valid ? im : 0.0F;

    // Flip the associated bit to the RE in the mask if the estimate is valid.
    valid_mask |= bundle_mask_t<BundleSize>(is_valid) << i_re;
    // Flip the associated bit to the RE in the mask if the RE must be erased.
    erasure_mask |= bundle_mask_t<BundleSize>(!is_finite) << i_re;
  }

  // Most probably all the RE will be valid.
  if (OCUDU_LIKELY(valid_mask == mask_traits::all_valid)) {
    return {.mean         = {sum_re * default_scaling, sum_im * default_scaling},
            .valid_mask   = valid_mask,
            .erasure_mask = erasure_mask};
  }

  // Number of valid REs in the bundle.
  int nof_valid = count_ones(valid_mask);

  // In case of some invalid RE, most probably only the RE at DC position will be zero.
  if (nof_valid == BundleSize - 1) {
    static constexpr float default_scaling_minus_one = 1.0F / static_cast<float>(BundleSize - 1);
    return {.mean         = {sum_re * default_scaling_minus_one, sum_im * default_scaling_minus_one},
            .valid_mask   = valid_mask,
            .erasure_mask = erasure_mask};
  }

  // If no RE is valid, return zero mean.
  if (nof_valid == 0) {
    return {.mean = cf_t(), .valid_mask = valid_mask, .erasure_mask = erasure_mask};
  }

  float scaling = 1.0F / static_cast<float>(nof_valid);
  return {.mean = {sum_re * scaling, sum_im * scaling}, .valid_mask = valid_mask, .erasure_mask = erasure_mask};
}

/// \brief Equalizes a MIMO channel with the MMSE algorithm, using one equalizer per RE bundle.
///
/// Averages the channel estimates over each bundle of \c BundleSize REs and computes
/// one MMSE equalizer per bundle from the average. All the REs of a bundle use the same equalizer.
///
/// If the noise variance is NaN, infinity or negative, the equalized symbols are set to zero and the noise variances
/// to infinity.
///
/// \tparam     NofLayers     Number of transmit layers.
/// \tparam     NofPorts      Number of receive ports.
/// \tparam     BundleSize    Number of REs per bundle. It must be greater than one.
/// \param[out] eq_symbols    Equalized symbols, with the layers interleaved per RE.
/// \param[out] noise_vars    Post-equalization noise variances, with the layers interleaved per RE.
/// \param[in]  ch_symbols    Received symbols, indexed by port.
/// \param[in]  ch_estimates  Channel estimates, indexed by port and layer.
/// \param[in]  noise_var_est Estimated noise variance.
/// \param[in]  tx_scaling    Transmission gain scaling factor applied to the channel estimates.
template <unsigned NofLayers, unsigned NofPorts, unsigned BundleSize>
static void equalize_mmse_mxn_bundle(span<cf_t>                            eq_symbols,
                                     span<float>                           noise_vars,
                                     const re_buffer_reader<cbf16_t>&      ch_symbols,
                                     const channel_equalizer::ch_est_list& ch_estimates,
                                     float                                 noise_var_est,
                                     float                                 tx_scaling)
{
  // Ensure bundling is enabled. equalize_mmse_mxn performs better for equalizing each RE independently.
  static_assert(BundleSize > 1, "Use equalize_mmse_mxn for one RE per bundle.");

  unsigned nof_re = ch_symbols.get_nof_re();

  ocudu_assert((nof_re > 0) && (nof_re % BundleSize == 0),
               "The number of REs (i.e., {}) must be a non-zero multiple of the bundle size (i.e., {}).",
               nof_re,
               BundleSize);
  ocudu_assert(eq_symbols.size() == NofLayers * nof_re, "Invalid equalized symbol size.");
  ocudu_assert(noise_vars.size() == NofLayers * nof_re, "Invalid noise variance size.");
  ocudu_assert(ch_symbols.get_nof_slices() == NofPorts,
               "Invalid channel symbols number of ports (i.e., {}).",
               ch_symbols.get_nof_slices());
  ocudu_assert(ch_estimates.get_nof_rx_ports() == NofPorts,
               "Invalid channel estimates number of ports (i.e., {}).",
               ch_estimates.get_nof_rx_ports());
  ocudu_assert(ch_estimates.get_nof_tx_layers() == NofLayers,
               "Invalid channel estimates number of layers (i.e., {}).",
               ch_estimates.get_nof_tx_layers());

  // Skip processing if the noise variance is NaN, infinity or negative.
  if (!std::isnormal(noise_var_est) || (noise_var_est < 0.0F)) {
    ocuduvec::zero(eq_symbols);
    std::fill(noise_vars.begin(), noise_vars.end(), std::numeric_limits<float>::infinity());
    return;
  }

  // Extract views of input data.
  std::array<span<const cbf16_t>, NofPorts>                        ch_symbols_view;
  std::array<std::array<span<const cbf16_t>, NofLayers>, NofPorts> ch_estimates_view;
  for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
    ch_symbols_view[i_port] = ch_symbols.get_slice(i_port);
    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      ch_estimates_view[i_port][i_layer] = ch_estimates.get_channel(i_port, i_layer);
    }
  }

  // Number of RE bundles to equalize.
  unsigned nof_bundles = nof_re / BundleSize;

  using mask_traits = bundle_mask_traits<BundleSize>;

  // Builds an array of SIMD lane indices, i.e., [0, 1, ..., OCUDU_SIMD_F_SIZE - 1].
  static constexpr std::array<float, OCUDU_SIMD_F_SIZE> lane_indices = [] {
    std::array<float, OCUDU_SIMD_F_SIZE> indices = {};
    for (unsigned i_lane = 0; i_lane != OCUDU_SIMD_F_SIZE; ++i_lane) {
      indices[i_lane] = static_cast<float>(i_lane);
    }
    return indices;
  }();

  // Load the SIMD lane indices in a register.
  const simd_f_t lane_idx = ocudu_simd_f_loadu(lane_indices.data());

  // Process batches of OCUDU_SIMD_CF_SIZE bundles. Each batch computes the equalizers of its bundles and equalizes
  // the REs belonging to them.
  for (unsigned i_bundle_batch = 0; i_bundle_batch < nof_bundles; i_bundle_batch += OCUDU_SIMD_CF_SIZE) {
    // Number of valid bundles in this batch. The remaining lanes are zero-padded.
    unsigned nof_batch_bundles = std::min(nof_bundles - i_bundle_batch, static_cast<unsigned>(OCUDU_SIMD_CF_SIZE));

    // Per layer, mask of the REs of each bundle of the batch with a valid channel estimate in at least one port.
    std::array<std::array<bundle_mask_t<BundleSize>, OCUDU_SIMD_CF_SIZE>, NofLayers> layer_valid_mask = {};
    // Mask of the REs of each bundle of the batch with a NaN or infinite channel estimate in any port and layer.
    std::array<bundle_mask_t<BundleSize>, OCUDU_SIMD_CF_SIZE> bundle_erasure_mask = {};

    // Prepare the channel matrix from the channel estimates averaged over each bundle of the batch.
    simd_cf_t h[NofPorts][NofLayers];
    for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
      for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
        span<const cbf16_t> ch_est = ch_estimates_view[i_port][i_layer];

        // Averaged channel estimate per bundle of the SIMD batch.
        static_vector<cf_t, OCUDU_SIMD_CF_SIZE> h_avg;

        for (unsigned i_lane = 0; i_lane != nof_batch_bundles; ++i_lane) {
          // Index of the starting subcarrier with respect to the bundle index and the SIMD lane index.
          unsigned i_subc_begin = (i_bundle_batch + i_lane) * BundleSize;

          // Process the bundle estimates - calculate the mean, valid REs mask, erasure REs mask, for the bundle.
          bundle_estimates_result mean_and_mask = process_bundle_estimates<BundleSize>(&ch_est[i_subc_begin]);

          // Store the average estimate of the bundle.
          h_avg.push_back(mean_and_mask.mean);

          // Accumulate the REs with a valid channel estimate in the layer and the REs to erase.
          layer_valid_mask[i_layer][i_lane] |= mean_and_mask.valid_mask;
          bundle_erasure_mask[i_lane] |= mean_and_mask.erasure_mask;
        }

        // Zero-pad the unused lanes, if any.
        h_avg.resize(OCUDU_SIMD_CF_SIZE);
        h[i_port][i_layer] = ocudu_simd_loadu(h_avg.data()) * tx_scaling;
      }
    }

    // Compute the MMSE equalizer for each bundle of the batch from the averaged channel estimates.
    simd_cf_t eq[NofLayers][NofPorts];
    simd_f_t  nv[NofLayers];
    compute_mmse_equalizer_mxn_simd<NofLayers, NofPorts>(eq, nv, h, noise_var_est);

    // Spill the equalizers and noise variances so that they can be broadcast per bundle.
    bundle_batch_precoders<NofLayers, NofPorts> w;
    bundle_batch_noise_vars<NofLayers>          w_noise_vars;
    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
        ocudu_simd_storeu(w[i_layer][i_port].data(), eq[i_layer][i_port]);
      }
      ocudu_simd_f_storeu(w_noise_vars[i_layer].data(), nv[i_layer]);
    }

    // RE range covered by this batch. The first RE is a multiple of OCUDU_SIMD_CF_SIZE, so no batch of REs spans two
    // batches of bundles.
    unsigned i_re_begin = i_bundle_batch * BundleSize;
    unsigned i_re_end   = (i_bundle_batch + nof_batch_bundles) * BundleSize;

    for (unsigned i_re = i_re_begin; i_re < i_re_end; i_re += OCUDU_SIMD_CF_SIZE) {
      unsigned nof_batch_re = std::min(i_re_end - i_re, static_cast<unsigned>(OCUDU_SIMD_CF_SIZE));

      // Load the input symbols, zero-padded to a full SIMD register if the batch is incomplete.
      simd_cf_t ch_symbols_re[NofPorts];
      for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
        if (nof_batch_re == OCUDU_SIMD_CF_SIZE) {
          ch_symbols_re[i_port] = ocudu_simd_loadu(&ch_symbols_view[i_port][i_re]);
        } else {
          std::array<cbf16_t, OCUDU_SIMD_CF_SIZE> temp_ch_symbols = {};
          ocuduvec::copy(span<cbf16_t>(temp_ch_symbols).first(nof_batch_re),
                         ch_symbols_view[i_port].subspan(i_re, nof_batch_re));
          ch_symbols_re[i_port] = ocudu_simd_loadu(temp_ch_symbols.data());
        }
      }

      simd_cf_t eq_symbols_re[NofLayers];
      simd_f_t  noise_vars_re[NofLayers];
      equalize_batch<NofLayers, NofPorts, BundleSize>(
          eq_symbols_re, noise_vars_re, ch_symbols_re, w, w_noise_vars, lane_idx, i_re - i_re_begin, nof_batch_bundles);

      // Store results.
      interleave_layers_generic<NofLayers>(eq_symbols.subspan(i_re * NofLayers, nof_batch_re * NofLayers),
                                           eq_symbols_re);
      interleave_layers_generic<NofLayers>(noise_vars.subspan(i_re * NofLayers, nof_batch_re * NofLayers),
                                           noise_vars_re);
    }

    // Erase the REs for a non-normal channel - set their equalized symbols to zero and their noise variances to
    // infinity.
    for (unsigned i_lane = 0; i_lane != nof_batch_bundles; ++i_lane) {
      bundle_mask_t<BundleSize> keep_mask = mask_traits::all_valid & ~bundle_erasure_mask[i_lane];
      for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
        keep_mask &= layer_valid_mask[i_layer][i_lane];
      }

      // Most probably all REs will be valid.
      if (OCUDU_LIKELY(keep_mask == mask_traits::all_valid)) {
        continue;
      }

      unsigned i_re_bundle = (i_bundle_batch + i_lane) * BundleSize;
      for (unsigned i_re = 0; i_re != BundleSize; ++i_re) {
        if ((keep_mask >> i_re) & 1U) {
          continue;
        }

        unsigned i_out = (i_re_bundle + i_re) * NofLayers;
        std::fill_n(&eq_symbols[i_out], NofLayers, cf_t());
        std::fill_n(&noise_vars[i_out], NofLayers, std::numeric_limits<float>::infinity());
      }
    }
  }
}

/// \brief Equalizes a MIMO channel with the MMSE algorithm, using one equalizer per RE.
///
/// If the noise variance is NaN, infinity or negative, the equalized symbols are set to zero and the noise variances
/// to infinity.
///
/// \tparam     NofLayers     Number of transmit layers.
/// \tparam     NofPorts      Number of receive ports.
/// \param[out] eq_symbols    Equalized symbols, with the layers interleaved per RE.
/// \param[out] noise_vars    Post-equalization noise variances, with the layers interleaved per RE.
/// \param[in]  ch_symbols    Received symbols, indexed by port.
/// \param[in]  ch_estimates  Channel estimates, indexed by port and layer.
/// \param[in]  noise_var_est Estimated noise variance.
/// \param[in]  tx_scaling    Transmission gain scaling factor applied to the channel estimates.
template <unsigned NofLayers, unsigned NofPorts>
static void equalize_mmse_mxn(span<cf_t>                            eq_symbols,
                              span<float>                           noise_vars,
                              const re_buffer_reader<cbf16_t>&      ch_symbols,
                              const channel_equalizer::ch_est_list& ch_estimates,
                              float                                 noise_var_est,
                              float                                 tx_scaling)
{
  unsigned i_re   = 0;
  unsigned nof_re = ch_symbols.get_nof_re();

  ocudu_assert(eq_symbols.size() == NofLayers * nof_re, "Invalid equalized symbol size.");
  ocudu_assert(noise_vars.size() == NofLayers * nof_re, "Invalid noise variance size.");
  ocudu_assert(ch_symbols.get_nof_slices() == NofPorts,
               "Invalid channel symbols number of ports (i.e., {}).",
               ch_symbols.get_nof_slices());
  ocudu_assert(ch_estimates.get_nof_rx_ports() == NofPorts,
               "Invalid channel estimates number of ports (i.e., {}).",
               ch_estimates.get_nof_rx_ports());
  ocudu_assert(ch_estimates.get_nof_tx_layers() == NofLayers,
               "Invalid channel estimates number of layers (i.e., {}).",
               ch_estimates.get_nof_tx_layers());

  // Skip processing if the noise variance is NaN, infinity or negative.
  if (!std::isnormal(noise_var_est) || (noise_var_est < 0.0F)) {
    ocuduvec::zero(eq_symbols);
    std::fill(noise_vars.begin(), noise_vars.end(), std::numeric_limits<float>::infinity());
    return;
  }

  // Extract views of input data.
  std::array<span<const cbf16_t>, NofPorts>                        ch_symbols_view;
  std::array<std::array<span<const cbf16_t>, NofLayers>, NofPorts> ch_estimates_view;
  for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
    ch_symbols_view[i_port] = ch_symbols.get_slice(i_port);
    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      ch_estimates_view[i_port][i_layer] = ch_estimates.get_channel(i_port, i_layer);
    }
  }

  // Process entire batches of OCUDU_SIMD_CF_SIZE batches.
  for (unsigned nof_re_end = (nof_re / OCUDU_SIMD_CF_SIZE) * OCUDU_SIMD_CF_SIZE; i_re != nof_re_end;
       i_re += OCUDU_SIMD_CF_SIZE) {
    // Prepare channel matrix.
    simd_cf_t ch_symbols_re[NofPorts];
    simd_cf_t ch_estimates_re[NofPorts][NofLayers];
    for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
      ch_symbols_re[i_port] = ocudu_simd_loadu(&ch_symbols_view[i_port][i_re]);
      for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
        simd_cf_t ch_estimates_simd = ocudu_simd_loadu(&ch_estimates_view[i_port][i_layer][i_re]);
        ch_estimates_simd *= tx_scaling;
        ch_estimates_re[i_port][i_layer] = ch_estimates_simd;
      }
    }

    simd_cf_t eq_symbols_re[NofLayers];
    simd_f_t  noise_vars_re[NofLayers];

    equalize_mmse_mxn_simd<NofLayers, NofPorts>(
        eq_symbols_re, noise_vars_re, ch_symbols_re, ch_estimates_re, noise_var_est);

    // Store results.
    interleave_layers_simd<NofLayers>(eq_symbols.subspan(i_re * NofLayers, OCUDU_SIMD_CF_SIZE * NofLayers),
                                      eq_symbols_re);
    interleave_layers_simd<NofLayers>(noise_vars.subspan(i_re * NofLayers, OCUDU_SIMD_F_SIZE * NofLayers),
                                      noise_vars_re);
  }

  // Calculate remainder number RE to process.
  nof_re = nof_re - i_re;

  // Prepare channel matrix.
  simd_cf_t ch_symbols_re[NofPorts];
  simd_cf_t ch_estimates_re[NofPorts][NofLayers];
  for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
    std::array<cbf16_t, OCUDU_SIMD_CF_SIZE> temp_ch_symbols = {};
    ocuduvec::copy(span<cbf16_t>(temp_ch_symbols).first(nof_re), ch_symbols_view[i_port].last(nof_re));
    ch_symbols_re[i_port] = ocudu_simd_loadu(temp_ch_symbols.data());

    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      std::array<cbf16_t, OCUDU_SIMD_CF_SIZE> temp_ch_estimates = {};
      ocuduvec::copy(span<cbf16_t>(temp_ch_estimates).first(nof_re), ch_estimates_view[i_port][i_layer].last(nof_re));

      simd_cf_t ch_estimates_simd = ocudu_simd_loadu(temp_ch_estimates.data());
      ch_estimates_simd *= tx_scaling;
      ch_estimates_re[i_port][i_layer] = ch_estimates_simd;
    }
  }

  simd_cf_t eq_symbols_re[NofLayers];
  simd_f_t  noise_vars_re[NofLayers];

  // Actual equalization.
  equalize_mmse_mxn_simd<NofLayers, NofPorts>(
      eq_symbols_re, noise_vars_re, ch_symbols_re, ch_estimates_re, noise_var_est);

  // Store results.
  interleave_layers_generic<NofLayers>(eq_symbols.subspan(i_re * NofLayers, nof_re * NofLayers), eq_symbols_re);
  interleave_layers_generic<NofLayers>(noise_vars.subspan(i_re * NofLayers, nof_re * NofLayers), noise_vars_re);
}

static void equalize_zf_3x4(span<cf_t>                            eq_symbols,
                            span<float>                           noise_vars,
                            const re_buffer_reader<cbf16_t>&      ch_symbols,
                            const channel_equalizer::ch_est_list& ch_estimates,
                            float                                 noise_var_est,
                            float                                 tx_scaling)
{
  equalize_zf_mxn<3, 4>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_zf_4x4(span<cf_t>                            eq_symbols,
                            span<float>                           noise_vars,
                            const re_buffer_reader<cbf16_t>&      ch_symbols,
                            const channel_equalizer::ch_est_list& ch_estimates,
                            float                                 noise_var_est,
                            float                                 tx_scaling)
{
  equalize_zf_mxn<4, 4>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_zf_3x8(span<cf_t>                            eq_symbols,
                            span<float>                           noise_vars,
                            const re_buffer_reader<cbf16_t>&      ch_symbols,
                            const channel_equalizer::ch_est_list& ch_estimates,
                            float                                 noise_var_est,
                            float                                 tx_scaling)
{
  equalize_zf_mxn<3, 8>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_zf_4x8(span<cf_t>                            eq_symbols,
                            span<float>                           noise_vars,
                            const re_buffer_reader<cbf16_t>&      ch_symbols,
                            const channel_equalizer::ch_est_list& ch_estimates,
                            float                                 noise_var_est,
                            float                                 tx_scaling)
{
  equalize_zf_mxn<4, 8>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_mmse_2x2(
    span<cf_t>                                       eq_symbols,
    span<float>                                      noise_vars,
    const re_buffer_reader<cbf16_t>&                 ch_symbols,
    const channel_equalizer::ch_est_list&            ch_estimates,
    float                                            noise_var_est,
    float                                            tx_scaling,
    channel_equalizer::channel_equalizer_bundle_size bundle_size = channel_equalizer::channel_equalizer_bundle_size::n1)
{
  if (OCUDU_LIKELY(bundle_size == channel_equalizer::channel_equalizer_bundle_size::n1)) {
    equalize_mmse_mxn<2, 2>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
    return;
  }

  switch (bundle_size) {
    case channel_equalizer::channel_equalizer_bundle_size::n12:
      equalize_mmse_mxn_bundle<2, 2, 12>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
      break;
    default:
      report_fatal_error("Unsupported channel equalizer bundle size (i.e., {} REs)",
                         static_cast<unsigned>(bundle_size));
  }
}

static void equalize_mmse_2x4(
    span<cf_t>                                       eq_symbols,
    span<float>                                      noise_vars,
    const re_buffer_reader<cbf16_t>&                 ch_symbols,
    const channel_equalizer::ch_est_list&            ch_estimates,
    float                                            noise_var_est,
    float                                            tx_scaling,
    channel_equalizer::channel_equalizer_bundle_size bundle_size = channel_equalizer::channel_equalizer_bundle_size::n1)
{
  if (OCUDU_LIKELY(bundle_size == channel_equalizer::channel_equalizer_bundle_size::n1)) {
    equalize_mmse_mxn<2, 4>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
    return;
  }

  switch (bundle_size) {
    case channel_equalizer::channel_equalizer_bundle_size::n12:
      equalize_mmse_mxn_bundle<2, 4, 12>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
      break;
    default:
      report_fatal_error("Unsupported channel equalizer bundle size (i.e., {} REs)",
                         static_cast<unsigned>(bundle_size));
  }
}

static void equalize_mmse_3x4(
    span<cf_t>                                       eq_symbols,
    span<float>                                      noise_vars,
    const re_buffer_reader<cbf16_t>&                 ch_symbols,
    const channel_equalizer::ch_est_list&            ch_estimates,
    float                                            noise_var_est,
    float                                            tx_scaling,
    channel_equalizer::channel_equalizer_bundle_size bundle_size = channel_equalizer::channel_equalizer_bundle_size::n1)
{
  if (OCUDU_LIKELY(bundle_size == channel_equalizer::channel_equalizer_bundle_size::n1)) {
    equalize_mmse_mxn<3, 4>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
    return;
  }

  switch (bundle_size) {
    case channel_equalizer::channel_equalizer_bundle_size::n12:
      equalize_mmse_mxn_bundle<3, 4, 12>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
      break;
    default:
      report_fatal_error("Unsupported channel equalizer bundle size (i.e., {} REs)",
                         static_cast<unsigned>(bundle_size));
  }
}

static void equalize_mmse_4x4(
    span<cf_t>                                       eq_symbols,
    span<float>                                      noise_vars,
    const re_buffer_reader<cbf16_t>&                 ch_symbols,
    const channel_equalizer::ch_est_list&            ch_estimates,
    float                                            noise_var_est,
    float                                            tx_scaling,
    channel_equalizer::channel_equalizer_bundle_size bundle_size = channel_equalizer::channel_equalizer_bundle_size::n1)
{
  if (OCUDU_LIKELY(bundle_size == channel_equalizer::channel_equalizer_bundle_size::n1)) {
    equalize_mmse_mxn<4, 4>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
    return;
  }

  switch (bundle_size) {
    case channel_equalizer::channel_equalizer_bundle_size::n12:
      equalize_mmse_mxn_bundle<4, 4, 12>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
      break;
    default:
      report_fatal_error("Unsupported channel equalizer bundle size (i.e., {} REs)",
                         static_cast<unsigned>(bundle_size));
  }
}

static void equalize_mmse_2x8(
    span<cf_t>                                       eq_symbols,
    span<float>                                      noise_vars,
    const re_buffer_reader<cbf16_t>&                 ch_symbols,
    const channel_equalizer::ch_est_list&            ch_estimates,
    float                                            noise_var_est,
    float                                            tx_scaling,
    channel_equalizer::channel_equalizer_bundle_size bundle_size = channel_equalizer::channel_equalizer_bundle_size::n1)
{
  if (OCUDU_LIKELY(bundle_size == channel_equalizer::channel_equalizer_bundle_size::n1)) {
    equalize_mmse_mxn<2, 8>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
    return;
  }

  switch (bundle_size) {
    case channel_equalizer::channel_equalizer_bundle_size::n12:
      equalize_mmse_mxn_bundle<2, 8, 12>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
      break;
    default:
      report_fatal_error("Unsupported channel equalizer bundle size (i.e., {} REs)",
                         static_cast<unsigned>(bundle_size));
  }
}

static void equalize_mmse_3x8(
    span<cf_t>                                       eq_symbols,
    span<float>                                      noise_vars,
    const re_buffer_reader<cbf16_t>&                 ch_symbols,
    const channel_equalizer::ch_est_list&            ch_estimates,
    float                                            noise_var_est,
    float                                            tx_scaling,
    channel_equalizer::channel_equalizer_bundle_size bundle_size = channel_equalizer::channel_equalizer_bundle_size::n1)
{
  if (OCUDU_LIKELY(bundle_size == channel_equalizer::channel_equalizer_bundle_size::n1)) {
    equalize_mmse_mxn<3, 8>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
    return;
  }

  switch (bundle_size) {
    case channel_equalizer::channel_equalizer_bundle_size::n12:
      equalize_mmse_mxn_bundle<3, 8, 12>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
      break;
    default:
      report_fatal_error("Unsupported channel equalizer bundle size (i.e., {} REs)",
                         static_cast<unsigned>(bundle_size));
  }
}

static void equalize_mmse_4x8(
    span<cf_t>                                       eq_symbols,
    span<float>                                      noise_vars,
    const re_buffer_reader<cbf16_t>&                 ch_symbols,
    const channel_equalizer::ch_est_list&            ch_estimates,
    float                                            noise_var_est,
    float                                            tx_scaling,
    channel_equalizer::channel_equalizer_bundle_size bundle_size = channel_equalizer::channel_equalizer_bundle_size::n1)
{
  if (OCUDU_LIKELY(bundle_size == channel_equalizer::channel_equalizer_bundle_size::n1)) {
    equalize_mmse_mxn<4, 8>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
    return;
  }

  switch (bundle_size) {
    case channel_equalizer::channel_equalizer_bundle_size::n12:
      equalize_mmse_mxn_bundle<4, 8, 12>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
      break;
    default:
      report_fatal_error("Unsupported channel equalizer bundle size (i.e., {} REs)",
                         static_cast<unsigned>(bundle_size));
  }
}

bool channel_equalizer_generic_impl::is_supported(channel_equalizer_algorithm_type algorithm,
                                                  unsigned                         nof_ports,
                                                  unsigned                         nof_layers)
{
  // Only one, two and four ports are currently supported.
  if ((nof_ports != 1) && (nof_ports != 2) && (nof_ports != 4) && (nof_ports != 8)) {
    return false;
  }

  // The number of layers cannot be greater than the number of ports.
  if (nof_ports < nof_layers) {
    return false;
  }

  // ZF and MMSE algorithms support from one to four layers.
  static constexpr interval<unsigned, true> nof_layers_range(1, 4);
  return nof_layers_range.contains(nof_layers);
}

bool channel_equalizer_generic_impl::is_supported(unsigned nof_ports, unsigned nof_layers)
{
  return is_supported(type, nof_ports, nof_layers);
}

void channel_equalizer_generic_impl::equalize(span<cf_t>                       eq_symbols,
                                              span<float>                      eq_noise_vars,
                                              const re_buffer_reader<cbf16_t>& ch_symbols,
                                              const ch_est_list&               ch_estimates,
                                              span<const float>                noise_var_estimates,
                                              float                            tx_scaling,
                                              channel_equalizer_bundle_size    bundle_size)
{
  // Make sure that the input and output symbol lists and channel estimate dimensions are valid.
  assert_sizes(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var_estimates, bundle_size);

  ocudu_assert(tx_scaling > 0, "Tx scaling factor must be positive.");

  // Channel dimensions.
  unsigned nof_rx_ports  = ch_estimates.get_nof_rx_ports();
  unsigned nof_tx_layers = ch_estimates.get_nof_tx_layers();

  // Select the most pessimistic noise variance.
  float noise_var = *std::max_element(noise_var_estimates.begin(), noise_var_estimates.end());

  // Zero Forcing algorithm.
  if (type == channel_equalizer_algorithm_type::zf) {
    // Single transmit layer and any number of receive ports.
    if (nof_tx_layers == 1) {
      equalize_zf_single_tx_layer_reduction<max_nof_ports>(
          eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var_estimates, tx_scaling);
      return;
    }

    // Two transmit layers and two receive ports.
    if ((nof_rx_ports == 2) && (nof_tx_layers == 2)) {
      equalize_zf_2xn<2>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
      return;
    }

    // Four receive ports.
    if (nof_rx_ports == 4) {
      // Two transmit layers.
      if (nof_tx_layers == 2) {
        equalize_zf_2xn<4>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Three transmit layers.
      if (nof_tx_layers == 3) {
        equalize_zf_3x4(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Four transmit layer.
      if (nof_tx_layers == 4) {
        equalize_zf_4x4(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }
    }

    // Eight receive ports.
    if (nof_rx_ports == 8) {
      // Two transmit layers.
      if (nof_tx_layers == 2) {
        equalize_zf_2xn<8>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Three transmit layers.
      if (nof_tx_layers == 3) {
        equalize_zf_3x8(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Four transmit layer.
      if (nof_tx_layers == 4) {
        equalize_zf_4x8(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }
    }
  }

  // Minimum Mean Square Error algorithm.
  if (type == channel_equalizer_algorithm_type::mmse) {
    // Single transmit layer and any number of receive ports.
    if (nof_tx_layers == 1) {
      // For one Tx layer, and including scaling for better LLR calculation, the MMSE equalizer is equivalent to the ZF
      // one.
      equalize_zf_single_tx_layer_reduction<max_nof_ports>(
          eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var_estimates, tx_scaling);
      return;
    }

    // Two transmit layers and two receive ports.
    if ((nof_rx_ports == 2) && (nof_tx_layers == 2)) {
      equalize_mmse_2x2(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling, bundle_size);
      return;
    }

    // Four receive ports.
    if (nof_rx_ports == 4) {
      // Two transmit layers.
      if (nof_tx_layers == 2) {
        equalize_mmse_2x4(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling, bundle_size);
        return;
      }

      // Three transmit layers.
      if (nof_tx_layers == 3) {
        equalize_mmse_3x4(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling, bundle_size);
        return;
      }

      // Four transmit layer.
      if (nof_tx_layers == 4) {
        equalize_mmse_4x4(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling, bundle_size);
        return;
      }
    }

    // Eight receive ports.
    if (nof_rx_ports == 8) {
      // Two transmit layers.
      if (nof_tx_layers == 2) {
        equalize_mmse_2x8(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling, bundle_size);
        return;
      }

      // Three transmit layers.
      if (nof_tx_layers == 3) {
        equalize_mmse_3x8(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling, bundle_size);
        return;
      }

      // Four transmit layer.
      if (nof_tx_layers == 4) {
        equalize_mmse_4x8(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling, bundle_size);
        return;
      }
    }
  }

  ocudu_assertion_failure(
      "Invalid combination of channel spatial topology (i.e., {} Rx ports, {} Tx layers) and algorithm (i.e., {}).",
      ch_estimates.get_nof_rx_ports(),
      ch_estimates.get_nof_tx_layers(),
      to_string(type));
}

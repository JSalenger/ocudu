// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/bounded_integer.h"
#include "ocudu/ran/ntn.h"
#include "ocudu/ran/plmn_identity.h"
#include "ocudu/ran/sib/cell_reselection.h"
#include "ocudu/ran/sib/sib_constants.h"
#include "ocudu/ran/sib/sib_type.h"
#include "ocudu/ran/subcarrier_spacing.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace ocudu {

struct cell_selection_info {
  /// \brief \c q-RxLevMin, part of \c cellSelectionInfo, \c SIB1, TS 38.331, in dBm.
  /// Indicates the required minimum received RSRP level for cell selection/re-selection (see \c Q-RxLevMin, TS 38.331).
  bounded_integer<int, -70, -22> q_rx_lev_min = -70;
  /// \brief \c q-QualMin, part of \c cellSelectionInfo, \c SIB1, TS 38.331, in dB.
  /// Indicates the required minimum received RSRQ level for cell selection/re-selection (see \c Q-QualMin, TS 38.331).
  bounded_integer<int, -43, -12> q_qual_min = -20;
};

struct cell_access_related_info {
  /// Additional PLMNs that the UE can use to access the cell besides the cell primary PLMN. See TS 38.331, \c SIB1.
  std::vector<plmn_identity> additional_plmns;
};

/// Cell reselection information common to all cell reselection types.
struct sib2_info {
  /// Parameter "Qhyst" in TS 38.304. Hysteresis value for ranking criteria.
  q_hyst_t q_hyst;
  /// \brief Parameter "ThreshServing, LowP" in TS 38.304.
  ///
  /// Rx level threshold used by the UE on the serving cell when reselecting towards a lower priority RAT/frequency.
  reselection_threshold_t thresh_serving_low_p;
  /// Integer part of the cell reselection priority for the frequency of this cell.
  cell_reselection_priority_t cell_reselection_priority;
  /// \brief Parameter "QrxLevMin" in TS 38.304.
  ///
  /// Minimum required Rx level in the cell.
  q_rx_lev_min_t q_rx_lev_min;
  /// \brief Parameter "SIntraSearchP" in TS 38.304.
  ///
  /// Rx level threshold for intra-frequency measurements.
  reselection_threshold_t s_intra_search_p;
  /// \brief Parameter "TreselectionNR" in TS 38.304.
  ///
  /// Cell reselection timer value "TreselectionRAT" for NR.
  t_reselection_t t_reselection_nr;
};

/// Intra-frequency cell reselection information SIB contents (see TS 38.331 Section 6.3.2, Information Element \e
/// SIB3).
struct sib3_info {
  /// List of intra-frequency neighbouring cells with specific cell reselection parameters. Max size
  /// \c MAX_NOF_SIB3_INTRA_FREQ_CELLS.
  std::vector<intra_freq_neigh_cell_info> intra_freq_neigh_cell_list;
  /// List of excluded intra-frequency neighbouring cells. Max size \c MAX_NOF_SIB3_INTRA_FREQ_CELLS.
  std::vector<pci_range_t> intra_freq_excluded_cell_list;
};

/// Inter-frequency cell reselection information SIB contents (see TS 38.331 Section 6.3.2, Information Element \e
/// SIB4).
struct sib4_info {
  /// List of neighbouring carrier frequencies and frequency specific cell reselection information. Max size
  /// \c MAX_NOF_SIB4_INTER_FREQ_CARRIERS.
  std::vector<inter_freq_carrier_freq_info> inter_freq_carrier_freq_list;
};

/// Intra-RAT cell reselection information SIB contents (see TS 38.331 Section 6.3.2, Information Element \e SIB5).
struct sib5_info {
  /// \brief Parameter "TreselectionEUTRA" in TS 38.304.
  ///
  /// Cell reselection timer value "TreselectionRAT" for E-UTRAN.
  t_reselection_t t_reselection_eutra;
  /// List of carrier frequencies of E-UTRA.
  std::vector<carrier_freq_eutra> carrier_freq_list_eutra;
};

/// ETWS primary notification SIB contents (see TS 38.331 Section 6.3.2, Information Element \e SIB6).
struct sib6_info {
  /// \brief Parameter "messageIdentifier".
  ///
  /// It carries the NGAP Message Identifier IE (see TS 38.413, Section 9.3.1.35), which is set according to the Message
  /// Identifier field of the Cell Broadcast Service (CBS) ETWS Primary Notification Message (see TS23.041,
  /// Section 9.4.3.3.4). It identifies the source and type of the warning message.
  unsigned message_id;
  /// \brief Parameter "serialNumber".
  ///
  /// It carries the NGAP Serial Number IE (see TS 38.413, Section 9.3.1.36), which is set according to the Serial
  /// Number field of the Cell Broadcast Service (CBS) ETWS Primary Notification Message (see TS23.041,
  /// Section 9.4.3.3.3). It identifies a specific warning message from other message of the same type. It must be
  /// incremented when a new warning message is broadcast.
  unsigned serial_number;
  /// \brief Parameter "warningType".
  ///
  /// It carries the NGAP Warning Type IE (see TS 38.413, Section 9.3.1.39), which is set according to the Warning
  /// Type field of the Cell Broadcast Service (CBS) ETWS Primary Notification Message (see TS23.041,
  /// Section 9.4.3.3.5). It identifies the type of ETWS warning between Earthquake, Tsunami, Earthquake and Tsunami and
  /// Test. It also carries the Emergency User Alert and Popup fields, which activate the audible warning and
  /// notification popup features on the UEs.
  unsigned warning_type;
};

/// ETWS secondary notification SIB contents (see TS 38.331 Section 6.3.2, Information Element \e SIB7).
struct sib7_info {
  /// \brief Parameter "messageIdentifier".
  ///
  /// It carries the Message Identifier NGAP IE (see TS 38.413, Section 9.3.1.35), which is set according to the Message
  /// Identifier field of the Cell Broadcast Service (CBS) message (see TS23.041, Section 9.4.3.2.1). It identifies the
  /// source and type of the warning message.
  unsigned message_id;
  /// \brief Parameter "serialNumber".
  ///
  /// It carries the Serial Number NGAP IE (see TS 38.413, Section 9.3.1.36), which is set according to the Serial
  /// Number field of the Cell Broadcast Service (CBS) message (see TS23.041, Section 9.4.3.2.2). It identifies a
  /// specific warning message from other message of the same type. It must be incremented when a new warning message is
  /// broadcast.
  unsigned serial_number;
  /// \brief Parameter "warningMessageSegment".
  ///
  /// It carries a segment of the ETWS warning message contents NGAP IE defined in TS TS 38.413, Section 9.3.1.41, which
  /// has the contents of a CBS message CB Data IE (See TS23.041 Section 9.4.3.2.4).
  std::string warning_message_segment;
  /// \brief Parameter "dataCodingScheme".
  ///
  /// It carries the Data Coding Scheme NGAP IE (see TS 38.413, Section 9.3.1.41), which is set according to the Data
  /// Coding Scheme field of the Cell Broadcast Service (CBS) message (see TS23.041, Section 9.4.3.2.3). It identifies
  /// the coding and the language of the warning message as per TS23.041 Section 9.4.2.2.4.
  unsigned data_coding_scheme;
};

/// CMAS notification SIB contents (see TS 38.331 Section 6.3.2, Information Element \e SIB8).
struct sib8_info {
  /// \brief Parameter "messageIdentifier".
  ///
  /// It carries the Message Identifier NGAP IE (see TS 38.413, Section 9.3.1.35), which is set according to the Message
  /// Identifier field of the Cell Broadcast Service (CBS) message (see TS23.041, Section 9.4.3.2.1). It identifies the
  /// source and type of the warning message.
  unsigned message_id;
  /// \brief Parameter "serialNumber".
  ///
  /// It carries the Serial Number NGAP IE (see TS 38.413, Section 9.3.1.36), which is set according to the Serial
  /// Number field of the Cell Broadcast Service (CBS) message (see TS23.041, Section 9.4.3.2.2). It identifies a
  /// specific warning message from other message of the same type. It must be incremented when a new warning message is
  /// broadcast.
  unsigned serial_number;
  /// \brief Parameter "warningMessageSegment".
  ///
  /// It carries a segment of the CMAS warning message contents NGAP IE defined in TS TS 38.413, Section 9.3.1.41, which
  /// has the contents of a CBS message CB Data IE (See TS23.041 Section 9.4.3.2.4).
  std::string warning_message_segment;
  /// \brief Parameter "dataCodingScheme".
  ///
  /// It carries the Data Coding Scheme NGAP IE (see TS 38.413, Section 9.3.1.41), which is set according to the Data
  /// Coding Scheme field of the Cell Broadcast Service (CBS) message (see TS23.041, Section 9.4.3.2.3). It identifies
  /// the coding and the language of the warning message as per TS23.041 Section 9.4.2.2.4.
  unsigned data_coding_scheme;
};

/// Human-readable network names of the hosting networks of the cell (see TS 38.331 Section 6.3.2, Information Element
/// \e SIB10).
struct sib10_info {
  /// Maximum number of HRNNs in the list, as per TS 38.331, "HRNN-List-r16".
  static constexpr unsigned max_nof_hrnn = 12;
  /// Maximum length in bytes of an HRNN, as per TS 38.331, "HRNN-r16".
  static constexpr unsigned max_hrnn_len = 48;

  /// List of human-readable network names, one per NPN in \c SIB1. Each name has 1 to \c max_hrnn_len bytes.
  std::vector<std::string> hrnn_list;
};

/// Sidelink configuration SIB contents (see TS 38.331 Section 6.3.2, Information Element \e SIB12).
///
/// The cell broadcasts the container in segments, each one in its own SI message transmission.
struct sib12_info {
  /// Maximum number of segments of the container, as per TS 38.331, "SIB12-r16".
  static constexpr unsigned max_nof_segments = 64;
  /// Maximum size in bytes of each segment.
  static constexpr unsigned segment_size = 100;

  /// UPER-encoded \c SL-ConfigCommonNR-r16 (see TS 38.331, Section 6.3.5) that the segments carry.
  std::vector<uint8_t> container;
};

/// V2X sidelink communication configuration SIB contents (see TS 38.331 Section 6.3.2, Information Element \e SIB13).
///
/// The SIB only transports E-UTRA V2X configuration as opaque octet strings, so no NR sidelink types are involved. The
/// contents are not interpreted by the DU, they are broadcast as given.
struct sib13_info {
  /// Maximum size in bytes of each container. The whole SIB must fit in a single SI message transmission.
  static constexpr unsigned max_container_size = 255;

  /// UPER-encoded E-UTRA \c SystemInformationBlockType21-r14 (see TS 36.331), \c sl-V2X-ConfigCommon-r16.
  std::vector<uint8_t> sl_v2x_cfg_common;
  /// UPER-encoded E-UTRA \c SystemInformationBlockType26-r15 (see TS 36.331), \c dummy field of SIB13.
  std::vector<uint8_t> sib26;
  /// UPER-encoded E-UTRA \c TDD-Config (see TS 36.331), \c tdd-Config-r16.
  std::vector<uint8_t> tdd_cfg;
};

/// V2X sidelink communication configuration extension SIB contents (see TS 38.331 Section 6.3.2, Information Element
/// \e SIB14).
struct sib14_info {
  /// Maximum size in bytes of the container. The whole SIB must fit in a single SI message transmission.
  static constexpr unsigned max_container_size = 255;

  /// UPER-encoded E-UTRA \c SystemInformationBlockType21-r14 (see TS 36.331), \c sl-V2X-ConfigCommonExt-r16.
  std::vector<uint8_t> sl_v2x_cfg_common_ext;
};

/// Tracking reference signal (TRS) SIB contents (see TS 38.331 Section 6.3.2, Information Element \e SIB17).
///
/// The cell broadcasts the container in segments, each one in its own SI message transmission.
struct sib17_info {
  /// Maximum number of segments of the container, as per TS 38.331, "SIB17-r17".
  static constexpr unsigned max_nof_segments = 64;
  /// Maximum size in bytes of each segment.
  static constexpr unsigned segment_size = 100;

  /// UPER-encoded \c TRS-ResourceSetConfig-r17 list (see TS 38.331, Section 6.3.2) that the segments carry.
  std::vector<uint8_t> container;
};

/// Idle and inactive mode measurement configuration SIB contents (see TS 38.331 Section 6.3.2, Information Element
/// \e SIB11).
///
/// Only the NR carriers of \c MeasIdleConfigSIB-r16 are supported.
struct sib11_info {
  /// Maximum number of NR carriers, as per TS 38.331, \c maxFreqIdle-r16.
  static constexpr unsigned max_nof_carriers = 8;
  /// Maximum number of cell ranges of a carrier, as per TS 38.331, "CellListNR-r16".
  static constexpr unsigned max_nof_meas_cells = 8;

  /// Measurement quantities to report, as per TS 38.331, "MeasIdleCarrierNR-r16".
  enum class report_quantities_t { rsrp, rsrq, both };

  /// Measurements of an NR carrier, as per TS 38.331, "MeasIdleCarrierNR-r16".
  struct nr_carrier {
    /// Carrier frequency as an NR-ARFCN.
    unsigned carrier_freq = 0;
    /// Subcarrier spacing of the SSBs of the carrier.
    subcarrier_spacing ssb_scs = subcarrier_spacing::kHz15;
    /// Cells of the carrier to measure. Empty means all cells. Max size \c max_nof_meas_cells.
    std::vector<pci_range_t> meas_cells;
    report_quantities_t      report_quantities = report_quantities_t::both;
    /// RSRP threshold of the quality filter, an index of \c RSRP-Range. Values: {0, ..., 127}.
    std::optional<unsigned> idle_rsrp_thres;
    /// RSRQ threshold of the quality filter, an index of \c RSRQ-Range. Values: {0, ..., 127}.
    std::optional<unsigned> idle_rsrq_thres;
  };

  /// NR carriers to measure in idle and inactive mode. Max size \c max_nof_carriers.
  std::vector<nr_carrier> nr_carriers;
};

/// SIB with configuration for slice-based cell reselection, as per TS 38.331, "SIB16-r17".
struct sib16_info {
  struct slice_info {
    uint8_t nsag_id;
    /// Whether the list of cells in this slice_info are allowed or excluded.
    bool allowed;
    /// Priority associated with this cell reselection slice. Values: {0, 0.2, 0.4, 0.6, 0.8, 1, 1.2, ..., 7.8}.
    float reselection_priority;
    /// \brief List of PCI ranges for this frequency and NSAG. If empty, all cells are allowed. Max list size is 16.
    std::vector<pci_range_t> cells_allowed;
  };
  struct freq_priority_slicing {
    /// Indicates the downlink carrier frequency to which the slice info list is associated with. Frequency 0
    /// corresponds to the serving cell downlink carrier frequency. Frequencies 1, 2, ... correspond to the frequencies
    /// of the inter-frequency carrier frequencies in SIB4.
    unsigned dl_implicit_carrier_freq;
    /// List of slice information for this frequency priority.
    std::vector<slice_info> slice_info_list;
  };

  /// Indicates the cell reselection priorities for slicing.
  std::vector<freq_priority_slicing> freq_prio_list_slicing;
};

/// Disaster roaming information of a SIB15 \c ApplicableDisasterInfo-r17 entry.
struct sib15_disaster_info {
  /// Kind of information carried, as per TS 38.331, "ApplicableDisasterInfo-r17".
  enum class kind_t { no_disaster_roaming, disaster_related_indication, common_plmns, dedicated_plmns };

  kind_t kind = kind_t::no_disaster_roaming;
  /// PLMNs, only used when \c kind is \c dedicated_plmns.
  std::vector<plmn_identity> dedicated_plmns;
};

/// Disaster roaming SIB contents (see TS 38.331 Section 6.3.2, Information Element \e SIB15).
struct sib15_info {
  /// Maximum number of entries of each list, as per TS 38.331, \c maxPLMN.
  static constexpr unsigned max_nof_entries = 12;

  /// PLMNs with a disaster condition, common to all the PLMNs of the cell. Can be empty.
  std::vector<plmn_identity> common_plmns_with_disaster_condition;
  /// Disaster information applicable to each PLMN of the cell, in the order of \c SIB1. Can be empty.
  std::vector<sib15_disaster_info> applicable_disaster_info_list;
};

/// SNPN identification SIB contents (see TS 38.331 Section 6.3.2, Information Element \e SIB18).
struct sib18_info {
  /// Maximum number of NIDs of a GIN element, as per TS 38.331, "GIN-Element-r17".
  static constexpr unsigned max_nof_nids = 24;
  /// Number of bits of a network identifier (NID), as per TS 23.003.
  static constexpr unsigned nid_nof_bits = 44;

  /// Group ID for Network selection (GIN) element, as per TS 38.331, "GIN-Element-r17".
  struct gin_elem {
    plmn_identity plmn;
    /// NIDs of the PLMN, each with \c nid_nof_bits bits. Max size \c max_nof_nids.
    std::vector<uint64_t> nids;
  };

  /// GINs supported per SNPN, as per TS 38.331, "GINs-PerSNPN-r17".
  struct gins_per_snpn {
    /// Bitmap where each bit tells if the corresponding GIN of the list is supported. At most 24 bits. Empty means
    /// the field is absent.
    std::vector<bool> supported_gins;
  };

  /// List of GINs of the SNPN the cell belongs to. Can be empty.
  std::vector<gin_elem> gin_elem_list;
  /// List of GINs supported per SNPN. Can be empty.
  std::vector<gins_per_snpn> gins_per_snpn_list;
};

struct sib19_info {
  // This user provided constructor is added here to fix a Clang compilation error related to the use of nested types
  // with std::optional.
  sib19_info() {}

  std::optional<ntn_config>                               ntn_cfg;
  std::optional<std::chrono::system_clock::time_point>    t_service;
  std::optional<geodetic_coordinates_t>                   ref_location;
  std::optional<unsigned>                                 distance_thres;
  static_vector<neighbor_ntn_cell, MAX_NOF_NTN_NEIGHBORS> ncells;
  std::optional<geodetic_coordinates_t>                   moving_ref_location;
  std::optional<ntn_cov_enh_t>                            coverage_enhancements;
  std::optional<sat_switch_with_resync_t>                 sat_switch_with_resync;
};

/// SIB9 configuration. The time of day itself is not configured: the gNB fills \c timeInfoUTC from the host clock.
struct sib9_info {
  /// Daylight saving time adjustment of the local time, in hours. Values: {0, 1, 2}.
  std::optional<unsigned> day_light_saving_time_hours;
  /// Leap seconds offset between GPS time and UTC, as per TS 38.331 \c leapSeconds. Range: -127..128.
  std::optional<int> leap_seconds;
  /// Offset of the local time from UTC, in steps of 15 minutes, as per TS 38.331 \c localTimeOffset. Range:
  /// -63..64.
  std::optional<std::chrono::minutes> local_time_offset;
};

/// \brief Variant type that can hold different types of SIBs that go in a SI message.
using sib_info = std::variant<sib2_info,
                              sib3_info,
                              sib4_info,
                              sib5_info,
                              sib6_info,
                              sib7_info,
                              sib8_info,
                              sib9_info,
                              sib10_info,
                              sib11_info,
                              sib12_info,
                              sib13_info,
                              sib14_info,
                              sib15_info,
                              sib16_info,
                              sib17_info,
                              sib18_info,
                              sib19_info>;

inline sib_type get_sib_info_type(const sib_info& sib)
{
  if (std::holds_alternative<sib2_info>(sib)) {
    return sib_type::sib2;
  }
  if (std::holds_alternative<sib3_info>(sib)) {
    return sib_type::sib3;
  }
  if (std::holds_alternative<sib4_info>(sib)) {
    return sib_type::sib4;
  }
  if (std::holds_alternative<sib5_info>(sib)) {
    return sib_type::sib5;
  }
  if (std::holds_alternative<sib6_info>(sib)) {
    return sib_type::sib6;
  }
  if (std::holds_alternative<sib7_info>(sib)) {
    return sib_type::sib7;
  }
  if (std::holds_alternative<sib8_info>(sib)) {
    return sib_type::sib8;
  }
  if (std::holds_alternative<sib9_info>(sib)) {
    return sib_type::sib9;
  }
  if (std::holds_alternative<sib10_info>(sib)) {
    return sib_type::sib10;
  }
  if (std::holds_alternative<sib11_info>(sib)) {
    return sib_type::sib11;
  }
  if (std::holds_alternative<sib12_info>(sib)) {
    return sib_type::sib12;
  }
  if (std::holds_alternative<sib13_info>(sib)) {
    return sib_type::sib13;
  }
  if (std::holds_alternative<sib14_info>(sib)) {
    return sib_type::sib14;
  }
  if (std::holds_alternative<sib17_info>(sib)) {
    return sib_type::sib17;
  }
  if (std::holds_alternative<sib15_info>(sib)) {
    return sib_type::sib15;
  }
  if (std::holds_alternative<sib16_info>(sib)) {
    return sib_type::sib16;
  }
  if (std::holds_alternative<sib18_info>(sib)) {
    return sib_type::sib18;
  }
  if (std::holds_alternative<sib19_info>(sib)) {
    return sib_type::sib19;
  }
  return sib_type::sib_invalid;
}

/// \brief Value tag for SIB content versioning, as per TS 38.331. Range: 0..31 (5-bit field).
using value_tag_t = bounded_integer<uint8_t, 0, 31>;

/// \brief SIB content with associated metadata, as per TS 38.331 SIB-TypeInfo.
struct sib_type_info {
  /// The actual SIB content (variant holding sib2_info, sib3_info, etc.).
  sib_info content;
  /// Value tag for this SIB, used to indicate when the SIB content has changed.
  value_tag_t value_tag = 0;
};

/// \brief This struct contains the information required for the scheduling of the SI messages by the network.
struct si_message_sched_info {
  /// List of SIBs (sib2, sib3, ...) included in this SI message. The list has at most 32 elements.
  std::vector<sib_type> sib_mapping_info;
  /// Periodicity of the SI-message in radio frames. Values: {8, 16, 32, 64, 128, 256, 512}.
  unsigned si_period_radio_frames = 32;
  /// SI window position of the associated SI-message. The network provides si-WindowPosition in an ascending order,
  /// i.e. si-WindowPosition in the subsequent entry in schedulingInfoList2 has always value higher than in the previous
  /// entry of schedulingInfoList2. See TS 38.331, \c SchedulingInfo2-r17. Values: {1,...,256}.
  /// \remark This field is only applicable for release 17 \c SI-SchedulingInfo.
  std::optional<unsigned> si_window_position;
};

/// \brief Parameters of an SI message that carries a warning (SIB6, SIB7 or SIB8).
///
/// Its schedulingInfoList entry is only listed while its warning is on air, which the MAC takes care of, so it holds no
/// position in \ref si_scheduling_info_config::si_sched_info.
struct pws_si_message_config {
  /// SIB the SI message carries. A warning SIB is never mapped together with another SIB.
  sib_type sib;
  /// Periodicity of the SI message, in radio frames. Values: {8, 16, 32, 64, 128, 256, 512}.
  unsigned si_period_radio_frames = 64;
  /// \brief Whether the cell broadcasts the configured content from its start, rather than waiting for a
  /// Write-Replace Warning.
  ///
  /// Used for test_mode-configured ETWS/CMAS content.
  bool auto_broadcast = false;
};

/// This struct contains the information required for the generation of the SI messages sent by the network and the
/// generation of the SIB1 "SI-SchedulingInfo" field of the SIB1. See TS 38.331, "SystemInformation" and
/// "SI-SchedulingInfo".
struct si_scheduling_info_config {
  /// The length of the SI scheduling window, in slots. It is always shorter or equal to the period of the SI message.
  /// Values: {5, 10, 20, 40, 80, 160, 320, 640, 1280}.
  unsigned si_window_len_slots;
  /// List of SI-messages and associated scheduling information.
  std::vector<si_message_sched_info> si_sched_info;
  /// SI messages that carry a warning, which the cell only broadcasts while one is on air.
  std::vector<pws_si_message_config> pws_si_messages;
  /// Information included in each SIB that is scheduled as part of one of the SI-messages, with associated value tags.
  std::vector<sib_type_info> sibs;
};

/// This struct contains the information required for the generation of the SIB1 "UE-TimersAndConstants" field of the
/// SIB1. See TS 38.331 section 7.
struct ue_timers_and_constants_config {
  /// t300
  /// Values (in ms): {100, 200, 300, 400, 600, 1000, 1500, 2000}
  std::chrono::milliseconds t300{1000};
  /// t301
  /// Values (in ms): {100, 200, 300, 400, 600, 1000, 1500, 2000}
  std::chrono::milliseconds t301{1000};
  /// \brief Timer triggered by UE upon detection of N310 consecutive out-of-sync indications from lower layers, as
  /// per TS 38.331, 7.1.1. Values: {ms0, ms50, ms100, ms200, ms500, ms1000, ms2000}.
  std::chrono::milliseconds t310{1000};
  /// n310
  /// Values: {1, 2, 3, 4, 6, 8, 10, 20}
  unsigned n310 = 1;
  /// \brief Timer triggered by UE upon initiating RRC connection reestablishment procedure, as per TS 38.331 7.1.1.
  /// Values: {ms1000, ms3000, ms5000, ms10000, ms15000, ms20000, ms30000}.
  std::chrono::milliseconds t311{30000};
  /// n311
  /// Values: {1, 2, 3, 4, 5, 6, 8, 10}
  unsigned n311 = 1;
  /// t319
  /// Values (in ms): {100, 200, 300, 400, 600, 1000, 1500, 2000}
  std::chrono::milliseconds t319{1000};
  /// \brief Timer used by the UE during handover/reconfiguration with sync, as per TS 38.331, 7.1.1. Configured by
  /// the DU in the \c ReconfigurationWithSync IE of the RRCReconfiguration message.
  /// Values (in ms): {50, 100, 150, 200, 500, 1000, 2000, 10000}
  std::chrono::milliseconds t304{2000};
};

/// Unified Access Control barring configuration for one barring set, sent in \c uac-BarringInfo of SIB1.
struct uac_barring_config {
  /// Access categories (1..63) that this barring set applies to. Empty disables UAC barring.
  std::vector<unsigned> access_categories;
  /// Probability, in percent, that an access attempt is barred. Values: {0, 5, 10, 15, 20, 25, 30, 40, 50, 60, 70, 75,
  /// 80, 85, 90, 95}.
  unsigned barring_factor_percent = 0;
  /// Mean barring time, as per TS 38.331, Section 5.3.14.5. Values (in s): {4, 8, 16, 32, 64, 128, 256, 512}.
  std::chrono::seconds barring_time{4};
  /// Access identities (1..7) to which the barring factor applies, as per TS 38.331 \c uac-BarringForAccessIdentity.
  std::vector<unsigned> access_identities;
};

/// Parameters related to SIB1 and other-SI scheduling information.
struct si_acquisition_info {
  /// \c cellSelectionInfo, sent in \c SIB1, as per TS 38.331.
  cell_selection_info cell_sel_info;
  /// \c cellAccessRelatedInfo, sent in \c SIB1, as per TS 38.331.
  cell_access_related_info cell_acc_rel_info;
  /// Content and scheduling information of SI-messages.
  std::optional<si_scheduling_info_config> si_config;
  /// \c ueTimersAndConstants, sent in \c SIB1, as per TS 38.331.
  ue_timers_and_constants_config ue_timers_and_constants;
  /// \c SIB1 IMS and eCall support field, sent in \c SIB1, as per TS 38.331: true=allowed, false=notAllowed.
  bool ims_and_ecall_support = true;
  /// \c uac-BarringInfo, sent in \c SIB1, as per TS 38.331.
  uac_barring_config uac_barring;
};

} // namespace ocudu

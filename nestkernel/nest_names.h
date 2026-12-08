/*
 *  nest_names.h
 *
 *  This file is part of NEST.
 *
 *  Copyright (C) 2004 The NEST Initiative
 *
 *  NEST is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  NEST is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with NEST.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef NEST_NAMES_H
#define NEST_NAMES_H

// Generated includes:
#include "config.h"

// C++ includes:
#include <string_view>

namespace nest
{

/**
 * This namespace contains global name std::string objects. These can be
 * used in Node::get_status and Node::set_status.
 *
 * The Name declarations below are sorted alphabetically with lower case
 * letters preceding upper case letters.
 *
 * See testsuite/unittests/test_unused_names.py for a test that checks
 * if all name strings defined are also actually used.
 */
namespace names
{
inline constexpr std::string_view A_LTD = "A_LTD";
inline constexpr std::string_view A_LTD_const = "A_LTD_const";
inline constexpr std::string_view A_LTP = "A_LTP";
inline constexpr std::string_view A_minus = "A_minus";
inline constexpr std::string_view A_plus = "A_plus";
inline constexpr std::string_view Act_m = "Act_m";
inline constexpr std::string_view Act_n = "Act_n";
inline constexpr std::string_view AMPA = "AMPA";
inline constexpr std::string_view Aminus = "Aminus";
inline constexpr std::string_view Aminus_triplet = "Aminus_triplet";
inline constexpr std::string_view Aplus = "Aplus";
inline constexpr std::string_view Aplus_triplet = "Aplus_triplet";
inline constexpr std::string_view ASCurrents = "ASCurrents";
inline constexpr std::string_view ASCurrents_sum = "ASCurrents_sum";
inline constexpr std::string_view a = "a";
inline constexpr std::string_view a_acausal = "a_acausal";
inline constexpr std::string_view a_causal = "a_causal";
inline constexpr std::string_view a_thresh_th = "a_thresh_th";
inline constexpr std::string_view a_thresh_tl = "a_thresh_tl";
inline constexpr std::string_view acceptable_latency = "acceptable_latency";
inline constexpr std::string_view activity = "activity";
inline constexpr std::string_view adapt_beta = "adapt_beta";
inline constexpr std::string_view adapt_tau = "adapt_tau";
inline constexpr std::string_view adaptation = "adaptation";
inline constexpr std::string_view adapting_threshold = "adapting_threshold";
inline constexpr std::string_view adaptive_target_buffers = "adaptive_target_buffers";
inline constexpr std::string_view add_compartments = "add_compartments";
inline constexpr std::string_view add_receptors = "add_receptors";
inline constexpr std::string_view after_spike_currents = "after_spike_currents";
inline constexpr std::string_view ahp_bug = "ahp_bug";
inline constexpr std::string_view allow_autapses = "allow_autapses";
inline constexpr std::string_view allow_multapses = "allow_multapses";
inline constexpr std::string_view allow_offgrid_times = "allow_offgrid_times";
inline constexpr std::string_view allow_oversized_mask = "allow_oversized_mask";
inline constexpr std::string_view alpha = "alpha";
inline constexpr std::string_view alpha_1 = "alpha_1";
inline constexpr std::string_view alpha_2 = "alpha_2";
inline constexpr std::string_view amp_slow = "amp_slow";
inline constexpr std::string_view amplitude = "amplitude";
inline constexpr std::string_view amplitude_times = "amplitude_times";
inline constexpr std::string_view amplitude_values = "amplitude_values";
inline constexpr std::string_view anchor = "anchor";
inline constexpr std::string_view archiver_length = "archiver_length";
inline constexpr std::string_view asc_amps = "asc_amps";
inline constexpr std::string_view asc_decay = "asc_decay";
inline constexpr std::string_view asc_init = "asc_init";
inline constexpr std::string_view asc_r = "asc_r";
inline constexpr std::string_view available = "available";
inline constexpr std::string_view average_gradient = "average_gradient";
inline constexpr std::string_view axonal_delay = "axonal_delay";
inline constexpr std::string_view azimuth_angle = "azimuth_angle";

inline constexpr std::string_view b = "b";
inline constexpr std::string_view batch_size = "batch_size";
inline constexpr std::string_view beta = "beta";
inline constexpr std::string_view beta_1 = "beta_1";
inline constexpr std::string_view beta_2 = "beta_2";
inline constexpr std::string_view beta_Ca = "beta_Ca";
inline constexpr std::string_view biological_time = "biological_time";
inline constexpr std::string_view box = "box";
inline constexpr std::string_view buffer_size = "buffer_size";
inline constexpr std::string_view buffer_size_spike_data = "buffer_size_spike_data";
inline constexpr std::string_view buffer_size_target_data = "buffer_size_target_data";

inline constexpr std::string_view C_m = "C_m";
inline constexpr std::string_view Ca = "Ca";
inline constexpr std::string_view Ca_astro = "Ca_astro";
inline constexpr std::string_view Ca_tot = "Ca_tot";
inline constexpr std::string_view build_info = "build_info";
inline constexpr std::string_view c = "c";
inline constexpr std::string_view c_1 = "c_1";
inline constexpr std::string_view c_2 = "c_2";
inline constexpr std::string_view c_3 = "c_3";
inline constexpr std::string_view c_reg = "c_reg";
inline constexpr std::string_view capacity = "capacity";
inline constexpr std::string_view center = "center";
inline constexpr std::string_view circular = "circular";
inline constexpr std::string_view clear = "clear";
inline constexpr std::string_view comp_idx = "comp_idx";
inline constexpr std::string_view comparator = "comparator";
inline constexpr std::string_view compartments = "compartments";
inline constexpr std::string_view conc_Mg2 = "conc_Mg2";
inline constexpr std::string_view configbit_0 = "configbit_0";
inline constexpr std::string_view configbit_1 = "configbit_1";
inline constexpr std::string_view connection_count = "connection_count";
inline constexpr std::string_view connection_rules = "connection_rules";
inline constexpr std::string_view connection_type = "connection_type";
inline constexpr std::string_view consistent_integration = "consistent_integration";
inline constexpr std::string_view continuous = "continuous";
inline constexpr std::string_view count_covariance = "count_covariance";
inline constexpr std::string_view count_histogram = "count_histogram";
inline constexpr std::string_view covariance = "covariance";
inline constexpr std::string_view cycle_time_log = "cycle_time_log";

inline constexpr std::string_view Delta_T = "Delta_T";
inline constexpr std::string_view Delta_V = "Delta_V";
inline constexpr std::string_view d = "d";
inline constexpr std::string_view data = "data";
inline constexpr std::string_view data_path = "data_path";
inline constexpr std::string_view data_prefix = "data_prefix";
inline constexpr std::string_view dead_time = "dead_time";
inline constexpr std::string_view dead_time_random = "dead_time_random";
inline constexpr std::string_view dead_time_shape = "dead_time_shape";
inline constexpr std::string_view delay = "delay";
inline constexpr std::string_view delay_u_bars = "delay_u_bars";
inline constexpr std::string_view deliver_interval = "deliver_interval";
inline constexpr std::string_view delta = "delta";
inline constexpr std::string_view delta_IP3 = "delta_IP3";
inline constexpr std::string_view delta_P = "delta_P";
inline constexpr std::string_view delta_tau = "delta_tau";
inline constexpr std::string_view dendritic_curr = "dendritic_curr";
inline constexpr std::string_view dendritic_delay = "dendritic_delay";
inline constexpr std::string_view dendritic_exc = "dendritic_exc";
inline constexpr std::string_view dendritic_inh = "dendritic_inh";
inline constexpr std::string_view dg = "dg";
inline constexpr std::string_view dg_ex = "dg_ex";
inline constexpr std::string_view dg_in = "dg_in";
inline constexpr std::string_view dI_syn_ex = "dI_syn_ex";
inline constexpr std::string_view dI_syn_in = "dI_syn_in";
inline constexpr std::string_view dict_miss_is_error = "dict_miss_is_error";
inline constexpr std::string_view diffusion_factor = "diffusion_factor";
inline constexpr std::string_view dimension = "dimension";
inline constexpr std::string_view distal_curr = "distal_curr";
inline constexpr std::string_view distal_exc = "distal_exc";
inline constexpr std::string_view distal_inh = "distal_inh";
inline constexpr std::string_view drift_factor = "drift_factor";
inline constexpr std::string_view driver_readout_time = "driver_readout_time";
inline constexpr std::string_view dt = "dt";
inline constexpr std::string_view dU = "U";

inline constexpr std::string_view E_ahp = "E_ahp";
inline constexpr std::string_view E_ex = "E_ex";
inline constexpr std::string_view E_in = "E_in";
inline constexpr std::string_view E_K = "E_K";
inline constexpr std::string_view E_L = "E_L";
inline constexpr std::string_view E_Na = "E_Na";
inline constexpr std::string_view E_rev = "E_rev";
inline constexpr std::string_view E_rev_AMPA = "E_rev_AMPA";
inline constexpr std::string_view E_rev_GABA_A = "E_rev_GABA_A";
inline constexpr std::string_view E_rev_GABA_B = "E_rev_GABA_B";
inline constexpr std::string_view E_rev_h = "E_rev_h";
inline constexpr std::string_view E_rev_KNa = "E_rev_KNa";
inline constexpr std::string_view E_rev_NaP = "E_rev_NaP";
inline constexpr std::string_view E_rev_NMDA = "E_rev_NMDA";
inline constexpr std::string_view E_rev_T = "E_rev_T";
inline constexpr std::string_view E_rr = "E_rr";
inline constexpr std::string_view E_sfa = "E_sfa";
inline constexpr std::string_view e_L = "e_L";
inline constexpr std::string_view edge_wrap = "edge_wrap";
inline constexpr std::string_view element_type = "element_type";
inline constexpr std::string_view elements = "elements";
inline constexpr std::string_view elementsize = "elementsize";
inline constexpr std::string_view ellipsoidal = "ellipsoidal";
inline constexpr std::string_view elliptical = "elliptical";
inline constexpr std::string_view eprop_history_duration = "eprop_history_duration";
inline constexpr std::string_view eprop_isi_trace_cutoff = "eprop_isi_trace_cutoff";
inline constexpr std::string_view eprop_learning_window = "eprop_learning_window";
inline constexpr std::string_view eprop_reset_neurons_on_update = "eprop_reset_neurons_on_update";
inline constexpr std::string_view eprop_update_interval = "eprop_update_interval";
inline constexpr std::string_view eps = "eps";
inline constexpr std::string_view epsilon = "epsilon";
inline constexpr std::string_view equilibrate = "equilibrate";
inline constexpr std::string_view error_signal = "error_signal";
inline constexpr std::string_view eta = "eta";
inline constexpr std::string_view events = "events";
inline constexpr std::string_view extent = "extent";

inline constexpr std::string_view f_target = "f_target";
inline constexpr std::string_view file_extension = "file_extension";
inline constexpr std::string_view filename = "filename";
inline constexpr std::string_view filenames = "filenames";
inline constexpr std::string_view flush_event_send_interval = "flush_event_send_interval";
inline constexpr std::string_view frequency = "frequency";
inline constexpr std::string_view frozen = "frozen";

inline constexpr std::string_view GABA = "GABA";
inline constexpr std::string_view GABA_A = "GABA_A";
inline constexpr std::string_view GABA_B = "GABA_B";
inline constexpr std::string_view g = "g";
inline constexpr std::string_view g_AMPA = "g_AMPA";
inline constexpr std::string_view g_ahp = "g_ahp";
inline constexpr std::string_view g_C = "g_C";
inline constexpr std::string_view g_ex = "g_ex";
inline constexpr std::string_view g_GABA_A = "g_GABA_A";
inline constexpr std::string_view g_GABA_B = "g_GABA_B";
inline constexpr std::string_view g_in = "g_in";
inline constexpr std::string_view g_K = "g_K";
inline constexpr std::string_view g_KL = "g_KL";
inline constexpr std::string_view g_Kv1 = "g_Kv1";
inline constexpr std::string_view g_Kv3 = "g_Kv3";
inline constexpr std::string_view g_L = "g_L";
inline constexpr std::string_view g_m = "g_m";
inline constexpr std::string_view g_Na = "g_Na";
inline constexpr std::string_view g_NaL = "g_NaL";
inline constexpr std::string_view g_NMDA = "g_NMDA";
inline constexpr std::string_view g_pd = "g_pd";
inline constexpr std::string_view g_peak_AMPA = "g_peak_AMPA";
inline constexpr std::string_view g_peak_GABA_A = "g_peak_GABA_A";
inline constexpr std::string_view g_peak_GABA_B = "g_peak_GABA_B";
inline constexpr std::string_view g_peak_h = "g_peak_h";
inline constexpr std::string_view g_peak_KNa = "g_peak_KNa";
inline constexpr std::string_view g_peak_NaP = "g_peak_NaP";
inline constexpr std::string_view g_peak_NMDA = "g_peak_NMDA";
inline constexpr std::string_view g_peak_T = "g_peak_T";
inline constexpr std::string_view g_ps = "g_ps";
inline constexpr std::string_view g_rr = "g_rr";
inline constexpr std::string_view g_sfa = "g_sfa";
inline constexpr std::string_view g_sp = "g_sp";
inline constexpr std::string_view gamma_shape = "gamma_shape";
inline constexpr std::string_view gaussian = "gaussian";
inline constexpr std::string_view global_id = "global_id";
inline constexpr std::string_view global_max_spikes_sent = "global_max_spikes_sent";
inline constexpr std::string_view grid = "grid";
inline constexpr std::string_view grid3d = "grid3d";
inline constexpr std::string_view growth_curve = "growth_curve";
inline constexpr std::string_view growth_curves = "growth_curves";
inline constexpr std::string_view growth_factor_buffer_spike_data = "growth_factor_buffer_spike_data";
inline constexpr std::string_view growth_factor_buffer_target_data = "growth_factor_buffer_target_data";
inline constexpr std::string_view growth_rate = "growth_rate";
inline constexpr std::string_view gsl_error_tol = "gsl_error_tol";

inline constexpr std::string_view h = "h";
inline constexpr std::string_view h_IP3R = "h_IP3R";
inline constexpr std::string_view has_connections = "has_connections";
inline constexpr std::string_view has_delay = "has_delay";
inline constexpr std::string_view histogram = "histogram";
inline constexpr std::string_view histogram_correction = "histogram_correction";

inline constexpr std::string_view I = "I";
inline constexpr std::string_view I_ahp = "I_ahp";
inline constexpr std::string_view I_e = "I_e";
inline constexpr std::string_view I_h = "I_h";
inline constexpr std::string_view I_AMPA = "I_AMPA";
inline constexpr std::string_view I_GABA = "I_GABA";
inline constexpr std::string_view I_KNa = "I_KNa";
inline constexpr std::string_view I_NMDA = "I_NMDA";
inline constexpr std::string_view I_NaP = "I_NaP";
inline constexpr std::string_view I_SIC = "I_SIC";
inline constexpr std::string_view I_sp = "I_sp";
inline constexpr std::string_view I_stc = "I_stc";
inline constexpr std::string_view I_syn = "I_syn";
inline constexpr std::string_view I_syn_ex = "I_syn_ex";
inline constexpr std::string_view I_syn_in = "I_syn_in";
inline constexpr std::string_view I_T = "I_T";
inline constexpr std::string_view ignore_and_spike = "ignore_and_spike";
inline constexpr std::string_view ignore_and_spike_offset = "ignore_and_spike_offset";
inline constexpr std::string_view ignore_and_spike_interval = "ignore_and_spike_interval";
inline constexpr std::string_view Inact_h = "Inact_h";
inline constexpr std::string_view Inact_p = "Inact_p";
inline constexpr std::string_view IP3 = "IP3";
inline constexpr std::string_view IP3_0 = "IP3_0";
inline constexpr std::string_view indegree = "indegree";
inline constexpr std::string_view index_map = "index_map";
inline constexpr std::string_view individual_spike_trains = "individual_spike_trains";
inline constexpr std::string_view init_flag = "init_flag";
inline constexpr std::string_view inner_radius = "inner_radius";
inline constexpr std::string_view instant_unblock_NMDA = "instant_unblock_NMDA";
inline constexpr std::string_view instantiations = "instantiations";
inline constexpr std::string_view interval = "interval";
inline constexpr std::string_view is_refractory = "is_refractory";

inline constexpr std::string_view Kd_act = "Kd_act";
inline constexpr std::string_view Kd_IP3_1 = "Kd_IP3_1";
inline constexpr std::string_view Kd_IP3_2 = "Kd_IP3_2";
inline constexpr std::string_view Kd_inh = "Kd_inh";
inline constexpr std::string_view Km_SERCA = "Km_SERCA";
inline constexpr std::string_view Kplus = "Kplus";
inline constexpr std::string_view Kplus_triplet = "Kplus_triplet";
inline constexpr std::string_view k_IP3R = "k_IP3R";
inline constexpr std::string_view kappa = "kappa";
inline constexpr std::string_view kappa_reg = "kappa_reg";
inline constexpr std::string_view keep_source_table = "keep_source_table";
inline constexpr std::string_view kernel = "kernel";

inline constexpr std::string_view label = "label";
inline constexpr std::string_view lambda = "lambda";
inline constexpr std::string_view lambda_0 = "lambda_0";
inline constexpr std::string_view learning_signal = "learning_signal";
inline constexpr std::string_view len_kernel = "len_kernel";
inline constexpr std::string_view linear = "linear";
inline constexpr std::string_view linear_summation = "linear_summation";
inline constexpr std::string_view local = "local";
inline constexpr std::string_view local_num_threads = "local_num_threads";
inline constexpr std::string_view local_spike_counter = "local_spike_counter";
inline constexpr std::string_view lookuptable_0 = "lookuptable_0";
inline constexpr std::string_view lookuptable_1 = "lookuptable_1";
inline constexpr std::string_view lookuptable_2 = "lookuptable_2";
inline constexpr std::string_view loss = "loss";
inline constexpr std::string_view lower_left = "lower_left";

inline constexpr std::string_view m = "m";
inline constexpr std::string_view major_axis = "major_axis";
inline constexpr std::string_view make_symmetric = "make_symmetric";
inline constexpr std::string_view mask = "mask";
inline constexpr std::string_view max = "max";
inline constexpr std::string_view max_buffer_size_target_data = "max_buffer_size_target_data";
inline constexpr std::string_view max_delay = "max_delay";
inline constexpr std::string_view max_num_syn_models = "max_num_syn_models";
inline constexpr std::string_view max_update_time = "max_update_time";
inline constexpr std::string_view mean = "mean";
inline constexpr std::string_view memory = "memory";
inline constexpr std::string_view memory_size = "memory_size";
inline constexpr std::string_view message_times = "messages_times";
inline constexpr std::string_view messages = "messages";
inline constexpr std::string_view min = "min";
inline constexpr std::string_view min_delay = "min_delay";
inline constexpr std::string_view min_update_time = "min_update_time";
inline constexpr std::string_view minor_axis = "minor_axis";
inline constexpr std::string_view model = "model";
inline constexpr std::string_view model_id = "model_id";
inline constexpr std::string_view modules = "modules";
inline constexpr std::string_view mpi_address = "mpi_address";
inline constexpr std::string_view mpi_rank = "mpi_rank";
inline constexpr std::string_view ms_per_tic = "ms_per_tic";
inline constexpr std::string_view mu = "mu";
inline constexpr std::string_view mu_minus = "mu_minus";
inline constexpr std::string_view mu_plus = "mu_plus";
inline constexpr std::string_view mult_coupling = "mult_coupling";
inline constexpr std::string_view music_channel = "music_channel";

inline constexpr std::string_view N = "N";
inline constexpr std::string_view NMDA = "NMDA";
inline constexpr std::string_view N_channels = "N_channels";
inline constexpr std::string_view N_NaP = "N_NaP";
inline constexpr std::string_view N_T = "N_T";
inline constexpr std::string_view n = "n";
inline constexpr std::string_view n_events = "n_events";
inline constexpr std::string_view n_messages = "n_messages";
inline constexpr std::string_view n_proc = "n_proc";
inline constexpr std::string_view n_receptors = "n_receptors";
inline constexpr std::string_view n_synapses = "n_synapses";
inline constexpr std::string_view network_size = "network_size";
inline constexpr std::string_view neuron = "neuron";
inline constexpr std::string_view new_buffer_size = "new_buffer_size";
inline constexpr std::string_view next_readout_time = "next_readout_time";
inline constexpr std::string_view no_synapses = "no_synapses";
inline constexpr std::string_view node_models = "node_models";
inline constexpr std::string_view node_uses_wfr = "node_uses_wfr";
inline constexpr std::string_view noise = "noise";
inline constexpr std::string_view noisy_rate = "noisy_rate";
inline constexpr std::string_view num_connections = "num_connections";
inline constexpr std::string_view num_corrections = "num_corrections";
inline constexpr std::string_view num_processes = "num_processes";
inline constexpr std::string_view number_of_connections = "number_of_connections";

inline constexpr std::string_view off_grid_spiking = "off_grid_spiking";
inline constexpr std::string_view offset = "offset";
inline constexpr std::string_view offsets = "offsets";
inline constexpr std::string_view omega = "omega";
inline constexpr std::string_view optimize_each_step = "optimize_each_step";
inline constexpr std::string_view optimizer = "optimizer";
inline constexpr std::string_view order = "order";
inline constexpr std::string_view origin = "origin";
inline constexpr std::string_view other = "other";
inline constexpr std::string_view outdegree = "outdegree";
inline constexpr std::string_view outer_radius = "outer_radius";
inline constexpr std::string_view overwrite_files = "overwrite_files";

inline constexpr std::string_view P = "P";
inline constexpr std::string_view p = "p";
inline constexpr std::string_view p_copy = "p_copy";
inline constexpr std::string_view p_transmit = "p_transmit";
inline constexpr std::string_view pairwise_bernoulli_on_source = "pairwise_bernoulli_on_source";
inline constexpr std::string_view pairwise_bernoulli_on_target = "pairwise_bernoulli_on_target";
inline constexpr std::string_view pairwise_avg_num_conns = "pairwise_avg_num_conns";
inline constexpr std::string_view params = "params";
inline constexpr std::string_view parent_idx = "parent_idx";
inline constexpr std::string_view phase = "phase";
inline constexpr std::string_view phi_max = "phi_max";
inline constexpr std::string_view pairwise_poisson = "pairwise_poisson";
inline constexpr std::string_view polar_angle = "polar_angle";
inline constexpr std::string_view polar_axis = "polar_axis";
inline constexpr std::string_view pool_size = "pool_size";
inline constexpr std::string_view pool_type = "pool_type";
inline constexpr std::string_view port = "port";
inline constexpr std::string_view port_name = "port_name";
inline constexpr std::string_view port_width = "port_width";
inline constexpr std::string_view ports = "ports";
inline constexpr std::string_view positions = "positions";
inline constexpr std::string_view post_synaptic_element = "post_synaptic_element";
inline constexpr std::string_view post_trace = "post_trace";
inline constexpr std::string_view pre_synaptic_element = "pre_synaptic_element";
inline constexpr std::string_view precise_times = "precise_times";
inline constexpr std::string_view precision = "precision";
inline constexpr std::string_view prepared = "prepared";
inline constexpr std::string_view primary = "primary";
inline constexpr std::string_view print_time = "print_time";
inline constexpr std::string_view proximal_curr = "proximal_curr";
inline constexpr std::string_view proximal_exc = "proximal_exc";
inline constexpr std::string_view proximal_inh = "proximal_inh";
inline constexpr std::string_view psi = "psi";
inline constexpr std::string_view published = "published";
inline constexpr std::string_view pulse_times = "pulse_times";

inline constexpr std::string_view q_rr = "q_rr";
inline constexpr std::string_view q_sfa = "q_sfa";
inline constexpr std::string_view q_stc = "q_stc";

inline constexpr std::string_view radius = "radius";
inline constexpr std::string_view rate = "rate";
inline constexpr std::string_view rate_IP3R = "rate_IP3R";
inline constexpr std::string_view rate_L = "rate_L";
inline constexpr std::string_view rate_SERCA = "rate_SERCA";
inline constexpr std::string_view rate_slope = "rate_slope";
inline constexpr std::string_view rate_times = "rate_times";
inline constexpr std::string_view rate_values = "rate_values";
inline constexpr std::string_view ratio_ER_cyt = "ratio_ER_cyt";
inline constexpr std::string_view readout_cycle_duration = "readout_cycle_duration";
inline constexpr std::string_view readout_signal = "readout_signal";
inline constexpr std::string_view readout_signal_unnorm = "readout_signal_unnorm";
inline constexpr std::string_view receptor_idx = "receptor_idx";
inline constexpr std::string_view receptor_type = "receptor_type";
inline constexpr std::string_view receptor_types = "receptor_types";
inline constexpr std::string_view receptors = "receptors";
inline constexpr std::string_view record_from = "record_from";
inline constexpr std::string_view record_to = "record_to";
inline constexpr std::string_view recordables = "recordables";
inline constexpr std::string_view recorder = "recorder";
inline constexpr std::string_view recording_backends = "recording_backends";
inline constexpr std::string_view rectangular = "rectangular";
inline constexpr std::string_view rectify_output = "rectify_output";
inline constexpr std::string_view rectify_rate = "rectify_rate";
inline constexpr std::string_view recv_buffer_size_secondary_events = "recv_buffer_size_secondary_events";
inline constexpr std::string_view refractory_input = "refractory_input";
inline constexpr std::string_view registered = "registered";
inline constexpr std::string_view regular_spike_arrival = "regular_spike_arrival";
inline constexpr std::string_view relative_amplitude = "relative_amplitude";
inline constexpr std::string_view requires_symmetric = "requires_symmetric";
inline constexpr std::string_view reset_pattern = "reset_pattern";
inline constexpr std::string_view resolution = "resolution";
inline constexpr std::string_view rho = "rho";
inline constexpr std::string_view rng_seed = "rng_seed";
inline constexpr std::string_view rng_type = "rng_type";
inline constexpr std::string_view rng_types = "rng_types";
inline constexpr std::string_view rport = "receptor";
inline constexpr std::string_view rule = "rule";

inline constexpr std::string_view S = "S";
inline constexpr std::string_view S_act_NMDA = "S_act_NMDA";
inline constexpr std::string_view s_NMDA = "s_NMDA";
inline constexpr std::string_view s_AMPA = "s_AMPA";
inline constexpr std::string_view s_GABA = "s_GABA";
inline constexpr std::string_view SIC_scale = "SIC_scale";
inline constexpr std::string_view SIC_th = "SIC_th";
inline constexpr std::string_view sdev = "sdev";
inline constexpr std::string_view send_buffer_size_secondary_events = "send_buffer_size_secondary_events";
inline constexpr std::string_view senders = "senders";
inline constexpr std::string_view shape = "shape";
inline constexpr std::string_view shift_now_spikes = "shift_now_spikes";
inline constexpr std::string_view shrink_factor_buffer_spike_data = "shrink_factor_buffer_spike_data";
inline constexpr std::string_view sigma = "sigma";
inline constexpr std::string_view sigmoid = "sigmoid";
inline constexpr std::string_view sion_chunksize = "sion_chunksize";
inline constexpr std::string_view sion_collective = "sion_collective";
inline constexpr std::string_view sion_n_files = "sion_n_files";
inline constexpr std::string_view size_of = "sizeof";
inline constexpr std::string_view soma_curr = "soma_curr";
inline constexpr std::string_view soma_exc = "soma_exc";
inline constexpr std::string_view soma_inh = "soma_inh";
inline constexpr std::string_view source = "source";
inline constexpr std::string_view spherical = "spherical";
inline constexpr std::string_view spike_buffer_grow_extra = "spike_buffer_grow_extra";
inline constexpr std::string_view spike_buffer_resize_log = "spike_buffer_resize_log";
inline constexpr std::string_view spike_buffer_shrink_limit = "spike_buffer_shrink_limit";
inline constexpr std::string_view spike_buffer_shrink_spare = "spike_buffer_shrink_spare";
inline constexpr std::string_view spike_dependent_threshold = "spike_dependent_threshold";
inline constexpr std::string_view spike_multiplicities = "spike_multiplicities";
inline constexpr std::string_view spike_times = "spike_times";
inline constexpr std::string_view spike_weights = "spike_weights";
inline constexpr std::string_view start = "start";
inline constexpr std::string_view state = "state";
inline constexpr std::string_view std = "std";
inline constexpr std::string_view std_mod = "std_mod";
inline constexpr std::string_view stimulation_backends = "stimulation_backends";
inline constexpr std::string_view stimulator = "stimulator";
inline constexpr std::string_view stimulus_source = "stimulus_source";
inline constexpr std::string_view stop = "stop";
inline constexpr std::string_view structural_plasticity_synapses = "structural_plasticity_synapses";
inline constexpr std::string_view structural_plasticity_update_interval = "structural_plasticity_update_interval";
inline constexpr std::string_view surrogate_gradient = "surrogate_gradient";
inline constexpr std::string_view surrogate_gradient_function = "surrogate_gradient_function";
inline constexpr std::string_view surrogate_gradient_height = "surrogate_gradient_height";
inline constexpr std::string_view surrogate_gradient_width = "surrogate_gradient_width";
inline constexpr std::string_view synapse_id = "synapse_id";
inline constexpr std::string_view synapse_label = "synapse_label";
inline constexpr std::string_view synapse_model = "synapse_model";
inline constexpr std::string_view synapse_modelid = "synapse_modelid";
inline constexpr std::string_view synapse_models = "synapse_models";
inline constexpr std::string_view synapse_parameters = "synapse_parameters";
inline constexpr std::string_view synapses_per_driver = "synapses_per_driver";
inline constexpr std::string_view synaptic_elements = "synaptic_elements";
inline constexpr std::string_view synaptic_elements_param = "synaptic_elements_param";
inline constexpr std::string_view synaptic_endpoint = "synaptic_endpoint";

inline constexpr std::string_view T_max = "T_max";
inline constexpr std::string_view T_min = "T_min";
inline constexpr std::string_view Tstart = "Tstart";
inline constexpr std::string_view Tstop = "Tstop";
inline constexpr std::string_view t_clamp = "t_clamp";
inline constexpr std::string_view t_ref = "t_ref";
inline constexpr std::string_view t_ref_abs = "t_ref_abs";
inline constexpr std::string_view t_ref_remaining = "t_ref_remaining";
inline constexpr std::string_view t_ref_tot = "t_ref_tot";
inline constexpr std::string_view t_spike = "t_spike";
inline constexpr std::string_view target = "target";
inline constexpr std::string_view target_signal = "target_signal";
inline constexpr std::string_view target_thread = "target_thread";
inline constexpr std::string_view targets = "targets";
inline constexpr std::string_view tau = "tau";
inline constexpr std::string_view tau_1 = "tau_1";
inline constexpr std::string_view tau_2 = "tau_2";
inline constexpr std::string_view tau_AMPA = "tau_AMPA";
inline constexpr std::string_view tau_Ca = "tau_Ca";
inline constexpr std::string_view tau_D_KNa = "tau_D_KNa";
inline constexpr std::string_view tau_Delta = "tau_Delta";
inline constexpr std::string_view tau_GABA = "tau_GABA";
inline constexpr std::string_view tau_Mg_fast_NMDA = "tau_Mg_fast_NMDA";
inline constexpr std::string_view tau_Mg_slow_NMDA = "tau_Mg_slow_NMDA";
inline constexpr std::string_view tau_P = "tau_P";
inline constexpr std::string_view tau_V_th = "tau_V_th";
inline constexpr std::string_view tau_ahp = "tau_ahp";
inline constexpr std::string_view tau_c = "tau_c";
inline constexpr std::string_view tau_decay = "tau_decay";
inline constexpr std::string_view tau_decay_AMPA = "tau_decay_AMPA";
inline constexpr std::string_view tau_decay_ex = "tau_decay_ex";
inline constexpr std::string_view tau_decay_GABA_A = "tau_decay_GABA_A";
inline constexpr std::string_view tau_decay_GABA_B = "tau_decay_GABA_B";
inline constexpr std::string_view tau_decay_in = "tau_decay_in";
inline constexpr std::string_view tau_decay_NMDA = "tau_decay_NMDA";
inline constexpr std::string_view tau_epsp = "tau_epsp";
inline constexpr std::string_view tau_fac = "tau_fac";
inline constexpr std::string_view tau_IP3 = "tau_IP3";
inline constexpr std::string_view tau_m = "tau_m";
inline constexpr std::string_view tau_max = "tau_max";
inline constexpr std::string_view tau_minus = "tau_minus";
inline constexpr std::string_view tau_minus_stdp = "tau_minus_stdp";
inline constexpr std::string_view tau_minus_triplet = "tau_minus_triplet";
inline constexpr std::string_view tau_m_readout = "tau_m_readout";
inline constexpr std::string_view tau_n = "tau_n";
inline constexpr std::string_view tau_plus = "tau_plus";
inline constexpr std::string_view tau_plus_triplet = "tau_plus_triplet";
inline constexpr std::string_view tau_psc = "tau_psc";
inline constexpr std::string_view tau_rec = "tau_rec";
inline constexpr std::string_view tau_reset = "tau_reset";
inline constexpr std::string_view tau_rise = "tau_rise";
inline constexpr std::string_view tau_rise_AMPA = "tau_rise_AMPA";
inline constexpr std::string_view tau_rise_ex = "tau_rise_ex";
inline constexpr std::string_view tau_rise_GABA_A = "tau_rise_GABA_A";
inline constexpr std::string_view tau_rise_GABA_B = "tau_rise_GABA_B";
inline constexpr std::string_view tau_rise_in = "tau_rise_in";
inline constexpr std::string_view tau_rise_NMDA = "tau_rise_NMDA";
inline constexpr std::string_view tau_rr = "tau_rr";
inline constexpr std::string_view tau_sfa = "tau_sfa";
inline constexpr std::string_view tau_spike = "tau_spike";
inline constexpr std::string_view tau_stc = "tau_stc";
inline constexpr std::string_view tau_syn = "tau_syn";
inline constexpr std::string_view tau_syn_ex = "tau_syn_ex";
inline constexpr std::string_view tau_syn_fast = "tau_syn_fast";
inline constexpr std::string_view tau_syn_in = "tau_syn_in";
inline constexpr std::string_view tau_syn_slow = "tau_syn_slow";
inline constexpr std::string_view tau_theta = "tau_theta";
inline constexpr std::string_view tau_u_bar_bar = "tau_u_bar_bar";
inline constexpr std::string_view tau_u_bar_minus = "tau_u_bar_minus";
inline constexpr std::string_view tau_u_bar_plus = "tau_u_bar_plus";
inline constexpr std::string_view tau_v = "tau_v";
inline constexpr std::string_view tau_vacant = "tau_vacant";
inline constexpr std::string_view tau_w = "tau_w";
inline constexpr std::string_view tau_x = "tau_x";
inline constexpr std::string_view tau_z = "tau_z";
inline constexpr std::string_view th_spike_add = "th_spike_add";
inline constexpr std::string_view th_spike_decay = "th_spike_decay";
inline constexpr std::string_view th_voltage_decay = "th_voltage_decay";
inline constexpr std::string_view th_voltage_index = "th_voltage_index";
inline constexpr std::string_view theta = "theta";
inline constexpr std::string_view theta_eq = "theta_eq";
inline constexpr std::string_view theta_ex = "theta_ex";
inline constexpr std::string_view theta_in = "theta_in";
inline constexpr std::string_view theta_minus = "theta_minus";
inline constexpr std::string_view theta_plus = "theta_plus";
inline constexpr std::string_view third_in = "third_in";
inline constexpr std::string_view third_out = "third_out";
inline constexpr std::string_view thread = "thread";
inline constexpr std::string_view thread_local_id = "thread_local_id";
inline constexpr std::string_view threshold = "threshold";
inline constexpr std::string_view threshold_spike = "threshold_spike";
inline constexpr std::string_view threshold_voltage = "threshold_voltage";
inline constexpr std::string_view tics_per_ms = "tics_per_ms";
inline constexpr std::string_view tics_per_step = "tics_per_step";
inline constexpr std::string_view time_collocate_spike_data = "time_collocate_spike_data";
inline constexpr std::string_view time_collocate_spike_data_cpu = "time_collocate_spike_data_cpu";
inline constexpr std::string_view time_communicate_prepare = "time_communicate_prepare";
inline constexpr std::string_view time_communicate_prepare_cpu = "time_communicate_prepare_cpu";
inline constexpr std::string_view time_communicate_spike_data = "time_communicate_spike_data";
inline constexpr std::string_view time_communicate_spike_data_cpu = "time_communicate_spike_data_cpu";
inline constexpr std::string_view time_communicate_target_data = "time_communicate_target_data";
inline constexpr std::string_view time_communicate_target_data_cpu = "time_communicate_target_data_cpu";
inline constexpr std::string_view time_construction_connect = "time_construction_connect";
inline constexpr std::string_view time_construction_connect_cpu = "time_construction_connect_cpu";
inline constexpr std::string_view time_construction_create = "time_construction_create";
inline constexpr std::string_view time_construction_create_cpu = "time_construction_create_cpu";
inline constexpr std::string_view time_deliver_secondary_data = "time_deliver_secondary_data";
inline constexpr std::string_view time_deliver_secondary_data_cpu = "time_deliver_secondary_data_cpu";
inline constexpr std::string_view time_deliver_spike_data = "time_deliver_spike_data";
inline constexpr std::string_view time_deliver_spike_data_cpu = "time_deliver_spike_data_cpu";
inline constexpr std::string_view time_gather_secondary_data = "time_gather_secondary_data";
inline constexpr std::string_view time_gather_secondary_data_cpu = "time_gather_secondary_data_cpu";
inline constexpr std::string_view time_gather_spike_data = "time_gather_spike_data";
inline constexpr std::string_view time_gather_spike_data_cpu = "time_gather_spike_data_cpu";
inline constexpr std::string_view time_gather_target_data = "time_gather_target_data";
inline constexpr std::string_view time_gather_target_data_cpu = "time_gather_target_data_cpu";
inline constexpr std::string_view time_in_steps = "time_in_steps";
inline constexpr std::string_view time_mpi_synchronization = "time_mpi_synchronization";
inline constexpr std::string_view time_mpi_synchronization_cpu = "time_mpi_synchronization_cpu";
inline constexpr std::string_view time_omp_synchronization_construction = "time_omp_synchronization_construction";
inline constexpr std::string_view time_omp_synchronization_construction_cpu =
  "time_omp_synchronization_construction_cpu";
inline constexpr std::string_view time_omp_synchronization_simulation = "time_omp_synchronization_simulation";
inline constexpr std::string_view time_omp_synchronization_simulation_cpu = "time_omp_synchronization_simulation_cpu";
inline constexpr std::string_view time_simulate = "time_simulate";
inline constexpr std::string_view time_simulate_cpu = "time_simulate_cpu";
inline constexpr std::string_view time_update = "time_update";
inline constexpr std::string_view time_update_cpu = "time_update_cpu";
inline constexpr std::string_view times = "times";
inline constexpr std::string_view to_do = "to_do";
inline constexpr std::string_view total_num_virtual_procs = "total_num_virtual_procs";
inline constexpr std::string_view type = "type";
inline constexpr std::string_view type_id = "type_id";

inline constexpr std::string_view U = "U";
inline constexpr std::string_view U_m = "U_m";
inline constexpr std::string_view u = "u";
inline constexpr std::string_view u_bar_bar = "u_bar_bar";
inline constexpr std::string_view u_bar_minus = "u_bar_minus";
inline constexpr std::string_view u_bar_plus = "u_bar_plus";
inline constexpr std::string_view u_ref_squared = "u_ref_squared";
inline constexpr std::string_view update_time_limit = "update_time_limit";
inline constexpr std::string_view upper_right = "upper_right";
inline constexpr std::string_view use_compressed_spikes = "use_compressed_spikes";
inline constexpr std::string_view use_wfr = "use_wfr";

inline constexpr std::string_view v = "v";
inline constexpr std::string_view V_act_NMDA = "V_act_NMDA";
inline constexpr std::string_view V_clamp = "V_clamp";
inline constexpr std::string_view v_comp = "v_comp";
inline constexpr std::string_view V_epsp = "V_epsp";
inline constexpr std::string_view V_m = "V_m";
inline constexpr std::string_view V_min = "V_min";
inline constexpr std::string_view V_noise = "V_noise";
inline constexpr std::string_view V_peak = "V_peak";
inline constexpr std::string_view V_reset = "V_reset";
inline constexpr std::string_view V_T = "V_T";
inline constexpr std::string_view V_T_star = "V_T_star";
inline constexpr std::string_view V_th = "V_th";
inline constexpr std::string_view V_th_adapt = "V_th_adapt";
inline constexpr std::string_view V_th_alpha_1 = "V_th_alpha_1";
inline constexpr std::string_view V_th_alpha_2 = "V_th_alpha_2";
inline constexpr std::string_view V_th_max = "V_th_max";
inline constexpr std::string_view V_th_rest = "V_th_rest";
inline constexpr std::string_view V_th_v = "V_th_v";
inline constexpr std::string_view verbosity = "verbosity";
inline constexpr std::string_view voltage_clamp = "voltage_clamp";
inline constexpr std::string_view voltage_reset_add = "voltage_reset_add";
inline constexpr std::string_view voltage_reset_fraction = "voltage_reset_fraction";
inline constexpr std::string_view volume_transmitter = "volume_transmitter";
inline constexpr std::string_view vp = "vp";

inline constexpr std::string_view Wmax = "Wmax";
inline constexpr std::string_view Wmin = "Wmin";
inline constexpr std::string_view w = "w";
inline constexpr std::string_view weight = "weight";
inline constexpr std::string_view weight_per_lut_entry = "weight_per_lut_entry";
inline constexpr std::string_view weight_recorder = "weight_recorder";
inline constexpr std::string_view weights = "weights";
inline constexpr std::string_view wfr_comm_interval = "wfr_comm_interval";
inline constexpr std::string_view wfr_interpolation_order = "wfr_interpolation_order";
inline constexpr std::string_view wfr_max_iterations = "wfr_max_iterations";
inline constexpr std::string_view wfr_tol = "wfr_tol";
inline constexpr std::string_view with_reset = "with_reset";

inline constexpr std::string_view x = "x";
inline constexpr std::string_view x_bar = "x_bar";

inline constexpr std::string_view y = "y";
inline constexpr std::string_view y_0 = "y_0";
inline constexpr std::string_view y_1 = "y_1";

inline constexpr std::string_view z = "z";
inline constexpr std::string_view z_connected = "z_connected";

}  // namespace names

}  // namespace nest

#endif /* #ifndef NEST_NAMES_H */

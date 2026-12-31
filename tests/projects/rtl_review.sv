// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Independent review fixture for a two-clock event recorder. Signals model
// boundary inputs. Acquisition (adc_clk) and host (bus_clk) have no guaranteed
// phase relationship. The label after "review" gives the rule suffix, design
// intent and the exact token to check. No clock or stimulus generator is needed.
module kl_alarm_pair(input logic high_trip, low_trip, output logic inhibit);
  assign inhibit = high_trip && !low_trip;
endmodule

module kl_recorder_review;
  logic adc_clk, bus_clk, reset_n, arm, sample_valid, signal_in, emergency;
  logic [11:0] adc_word;
  logic [7:0] alarms;
  logic [1:0] slot;

  // Only a rising adc_clk may start acquisition. arm can change mid-cycle.
  wire sample_gate = adc_clk & arm;
  logic started, enabled_sample;
  always_ff @(posedge sample_gate) started <= signal_in; // review 015 action sample_gate
  always_ff @(posedge adc_clk) if (arm) enabled_sample <= signal_in; // review 015 control adc_clk

  // reset_n must clear both flags at assertion even when the host clock stops.
  logic full, empty;
  always_ff @(posedge bus_clk or posedge reset_n) // review 016 action reset_n
    if (!reset_n) full <= 0; else full <= sample_valid;
  always_ff @(posedge bus_clk or negedge reset_n) // review 016 control reset_n
    if (!reset_n) empty <= 1; else empty <= emergency;

  // The host requires a coherent ADC word. No protocol holds the source stable.
  // local_clk is a direct alias, not a separate clock domain.
  wire local_clk = adc_clk;
  logic [11:0] latest, torn, mirror, delayed, bundled;
  logic bundled_valid;
  always_ff @(posedge adc_clk) latest <= adc_word;
  always_ff @(posedge bus_clk) torn <= latest; // review 017 action latest
  always_ff @(posedge local_clk) mirror <= latest; // review 017 intentional latest
  always_ff @(posedge adc_clk) delayed <= latest; // review 017 control latest
  always_ff @(posedge bus_clk) begin
    bundled <= latest; // review 017 action latest
    bundled_valid <= sample_valid;
  end

  // The primary alarm leads follow their names. The spare connector crosses them.
  logic high_trip, low_trip, main_stop, spare_stop, named_stop;
  kl_alarm_pair primary_pair(low_trip, high_trip, main_stop); // review 018 action low_trip
  kl_alarm_pair spare_pair(low_trip, high_trip, spare_stop); // review 018 intentional low_trip
  kl_alarm_pair named_pair(.high_trip(low_trip), .low_trip(high_trip), .inhibit(named_stop)); // review 018 control named_pair

  // trigger and cleared encode an exclusive pair. They can switch 01 -> 10.
  // Two views of trigger must agree. A transient host alarm is unacceptable.
  logic trigger, cleared, t0, t1, u0, u1, c0, c1;
  always_ff @(posedge adc_clk) begin
    trigger <= signal_in;
    cleared <= !signal_in;
  end
  always_ff @(posedge bus_clk) begin
    t0 <= trigger;
    t1 <= t0; // review 021 control t1
    u0 <= trigger;
    u1 <= u0;
    c0 <= cleared;
    c1 <= c0;
  end
  wire disagreement = t1 != u1; // review 019 action !=
  wire host_alarm = t1 && c1; // review 020 action &&
  wire armed_alarm = (arm & t1) && c1; // review 020 action &&
  wire one_view = t1 && arm; // review 019 control &&
  wire gate_local = c1 && arm; // review 020 control &&

  // Both consumers must use the same settled event. Only branch after sync.
  logic event_meta, irq, wake, irq_copy, wake_copy;
  always_ff @(posedge bus_clk) begin
    event_meta <= trigger; // review 021 action event_meta
    irq <= event_meta;
    wake <= event_meta;
    irq_copy <= t1;
    wake_copy <= t1;
  end

  // The first stage needs a full clock period, with no masking before stage 2.
  logic masked_meta, masked, stable_masked, phase_meta, short_phase;
  always_ff @(posedge bus_clk) begin
    masked_meta <= cleared;
    masked <= masked_meta | emergency; // review 022 action |
    stable_masked <= c1 | emergency; // review 022 control |
    phase_meta <= trigger;
  end
  always_ff @(negedge bus_clk) short_phase <= phase_meta; // review 023 action short_phase
  logic full_period;
  always_ff @(posedge bus_clk) full_period <= phase_meta; // review 023 control full_period

  // The exclusive pair can change with skew. Register the decode before crossing.
  logic pulse_meta, pulse, decoded, registered_meta, registered_out;
  always_ff @(posedge bus_clk) begin
    pulse_meta <= trigger ^ cleared; // review 024 action ^
    pulse <= pulse_meta;
  end
  always_ff @(posedge adc_clk) decoded <= trigger ^ cleared; // review 024 control ^
  always_ff @(posedge bus_clk) begin
    registered_meta <= decoded;
    registered_out <= registered_meta;
  end

  // emergency is an override only when asserted, never the default.
  logic stop, priority_stop;
  always_ff @(posedge bus_clk) begin
    stop <= arm; // review 025 action stop
    stop <= emergency;
  end
  always_ff @(posedge bus_clk) begin
    priority_stop <= arm; // review 025 control priority_stop
    if (emergency) priority_stop <= 1;
  end

  // Busy must reset to zero. Boot mode instead loads a board strap guaranteed
  // stable across reset assertion and release by this board's interface contract.
  logic busy, boot_mode, busy_ref, strap, cfg;
  always_ff @(posedge bus_clk or negedge reset_n)
    if (!reset_n) busy <= strap; else busy <= cfg; // review 026 action strap
  always_ff @(posedge bus_clk or negedge reset_n)
    if (!reset_n) boot_mode <= strap; else boot_mode <= cfg; // review 026 intentional strap
  always_ff @(posedge bus_clk or negedge reset_n)
    if (!reset_n) busy_ref <= 0; else busy_ref <= cfg; // review 026 control 0

  // Outputs must track emergency immediately and idle means no alarms at all.
  logic lamp, lamp_ref, idle, idle_ref;
  always @(arm) lamp = arm | emergency; // review 027 action emergency
  always_comb lamp_ref = arm | emergency; // review 027 control emergency
  always_comb begin
    if (~alarms) idle = 1; else idle = 0; // review 028 action ~
    if (!alarms) idle_ref = 1; else idle_ref = 0; // review 028 control !
  end

  // This diagnostic pin must identify high impedance exactly in four-state RTL.
  logic pad, floating, floating_ref;
  always_comb begin
    if (pad == 1'bz) floating = 1; else floating = 0; // review 029 action ==
    if (pad === 1'bz) floating_ref = 1; else floating_ref = 0; // review 029 control ===
  end

  // The host must reach all eight alarms. Service mode exposes only the first four.
  logic [2:0] channel;
  wire host_bit = alarms[slot]; // review 030 action slot
  wire service_bit = alarms[slot]; // review 030 intentional slot
  wire full_bit = alarms[channel]; // review 030 control channel
endmodule

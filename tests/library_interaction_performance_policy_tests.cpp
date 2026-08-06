#include "../src/shared/async_delivery_policy.h"
#include "../src/shared/artwork_frame_style.h"
#include "../src/shared/library_interaction_performance_policy.h"
#include "../src/shared/library_table_interaction_policy.h"
#include "../src/shared/library_stage_artwork_policy.h"
#include "../src/shared/library_paint_policy.h"
#include "../src/shared/raster_animation_pacing_policy.h"
#include "../src/shared/render_mode_state.h"

#include <chrono>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <type_traits>

namespace policy =
    samuel::library_visualizer::interaction_performance_policy;
namespace frame_style =
    samuel::library_visualizer::artwork_frame_style;
namespace stage_artwork =
    samuel::library_visualizer::stage_artwork_policy;
namespace table_policy =
    samuel::library_visualizer::table_interaction_policy;
namespace paint_policy =
    samuel::library_visualizer::paint_policy;
namespace delivery_policy =
    samuel::fb2kui::async_delivery_policy;
namespace mode_state =
    samuel::library_visualizer::render_mode_state;
namespace raster_pacing =
    samuel::library_visualizer::raster_animation_pacing;

namespace {

std::size_t assertions = 0U;
std::size_t failures = 0U;

void expect(bool condition, const char* message) {
    ++assertions;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

void test_library_initialization_admission() {
    using policy::LibraryRebuildAdmission;
    using policy::LibraryRebuildCause;

    const auto premature_mutation =
        policy::plan_library_rebuild(
            false, LibraryRebuildCause::mutation);
    const auto premature_startup =
        policy::plan_library_rebuild(
            false, LibraryRebuildCause::startup);
    expect(
        !premature_mutation.may_snapshot() &&
            !premature_startup.may_snapshot() &&
            premature_mutation.admission ==
                LibraryRebuildAdmission::
                    wait_for_initialization &&
            premature_mutation.delay_ms == 0U,
        "pre-initialization item batches cannot publish a partial album snapshot");

    const auto initialized_startup =
        policy::plan_library_rebuild(
            true, LibraryRebuildCause::startup);
    const auto initialized_mutation =
        policy::plan_library_rebuild(
            true, LibraryRebuildCause::mutation);
    expect(
        initialized_startup.may_snapshot() &&
            initialized_startup.admission ==
                LibraryRebuildAdmission::startup_debounce &&
            initialized_startup.delay_ms ==
                policy::library_startup_debounce_ms &&
            initialized_startup.delay_ms == 1100U,
        "initialized cold start retains the staggered 1.1-second snapshot");
    expect(
        initialized_mutation.may_snapshot() &&
            initialized_mutation.admission ==
                LibraryRebuildAdmission::mutation_debounce &&
            initialized_mutation.delay_ms ==
                policy::library_mutation_debounce_ms &&
            initialized_mutation.delay_ms == 280U,
        "post-initialization mutations retain the responsive 280 ms debounce");
}

void test_effect_accumulator() {
    policy::EffectAccumulator pending;
    constexpr auto navigation_effects =
        policy::DeferredEffect::publish_selection |
        policy::DeferredEffect::refresh_palette |
        policy::DeferredEffect::refresh_artwork_requests |
        policy::DeferredEffect::repaint_stage |
        policy::DeferredEffect::repaint_rows;

    expect(
        pending.note(navigation_effects, 8U, 9U),
        "the first selection mutation arms the frame timer");
    expect(
        !pending.note(navigation_effects, 9U, 10U),
        "repeated selection input never restarts the armed timer");
    expect(
        pending.timer_armed(),
        "the accumulator remains armed until consumed");
    const auto batch = pending.consume();
    expect(
        batch.revision == 2U,
        "both selection mutations are represented in the revision");
    expect(
        batch.dirty_rows.begin == 8U &&
            batch.dirty_rows.end == 10U,
        "dirty-row accumulation covers old and latest highlights");
    expect(
        policy::has_effect(
            batch.effects,
            policy::DeferredEffect::publish_selection) &&
            policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_palette) &&
            policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_artwork_requests),
        "all requested secondary effects survive coalescing");
    expect(
        !pending.timer_armed() && pending.consume().empty(),
        "consume disarms and empties the accumulator");

    pending.note(
        policy::DeferredEffect::repaint_stage,
        policy::no_row,
        policy::no_row);
    pending.cancel();
    expect(
        !pending.timer_armed() && pending.consume().empty(),
        "cancellation drops staged nonessential work");
}

void test_marquee_owner_refresh_coalescing() {
    policy::EffectAccumulator pending;
    constexpr std::size_t selection_transitions = 100U;
    std::size_t timer_arms = 0U;
    for (std::size_t transition = 0U;
         transition < selection_transitions;
         ++transition) {
        if (pending.note(
                policy::DeferredEffect::refresh_marquee_owner)) {
            ++timer_arms;
        }
    }

    expect(
        timer_arms == 1U && pending.timer_armed(),
        "one hundred highlight changes arm one non-restarting marquee-owner refresh");
    const auto batch = pending.consume();
    expect(
        batch.revision == selection_transitions &&
            policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_marquee_owner) &&
            batch.dirty_rows.empty(),
        "the single coalesced frame preserves the latest marquee-owner refresh without per-row accumulation");
    expect(
        !policy::has_effect(
            batch.effects,
            policy::DeferredEffect::publish_selection) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_palette) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_artwork_requests) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::request_selected_artwork),
        "marquee ownership coalescing schedules no host, palette, or artwork work");
}

void test_splitter_repaint_coalescing() {
    policy::EffectAccumulator pending;
    constexpr std::size_t pointer_updates = 1000U;
    std::size_t arm_requests = 0U;
    for (std::size_t update = 0U;
         update < pointer_updates;
         ++update) {
        if (pending.note(
                policy::DeferredEffect::repaint_full_layout)) {
            ++arm_requests;
        }
    }

    expect(
        arm_requests == 1U && pending.timer_armed(),
        "one thousand splitter moves arm one non-restarting frame timer");
    const auto batch = pending.consume();
    expect(
        batch.revision == pointer_updates &&
            policy::has_effect(
                batch.effects,
                policy::DeferredEffect::repaint_full_layout),
        "the frame batch observes every move and keeps one full-layout repaint");
    expect(
        !policy::has_effect(
            batch.effects,
            policy::DeferredEffect::publish_selection) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_palette) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_artwork_requests) &&
            batch.dirty_rows.empty(),
        "splitter repaint batching schedules no host, palette, artwork, or row work");
    expect(
        !pending.timer_armed() && pending.consume().empty(),
        "consuming the splitter frame permits the next frame to arm normally");
}

void test_toolbar_splitter_repaint_coalescing() {
    policy::EffectAccumulator pending;
    constexpr auto browser_preview_effects =
        policy::DeferredEffect::repaint_toolbar |
        policy::DeferredEffect::repaint_row_viewport;
    constexpr std::size_t pointer_updates = 1000U;
    std::size_t arm_requests = 0U;
    for (std::size_t update = 0U;
         update < pointer_updates;
         ++update) {
        if (pending.note(browser_preview_effects)) {
            ++arm_requests;
        }
    }

    expect(
        arm_requests == 1U && pending.timer_armed(),
        "one thousand search splitter moves arm one non-restarting frame timer");
    const auto batch = pending.consume();
    expect(
        batch.revision == pointer_updates &&
            policy::has_effect(
                batch.effects,
                policy::DeferredEffect::repaint_toolbar) &&
            policy::has_effect(
                batch.effects,
                policy::DeferredEffect::repaint_row_viewport) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::repaint_full_layout) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::repaint_stage),
        "search splitter preview repaints only the toolbar and virtual-row viewport");
    expect(
        !policy::has_effect(
            batch.effects,
            policy::DeferredEffect::publish_selection) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_palette) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_artwork_requests) &&
            batch.dirty_rows.empty(),
        "search splitter preview schedules no host, palette, artwork, or per-row work");
    expect(
        !pending.timer_armed() && pending.consume().empty(),
        "consuming the search splitter frame permits the next frame to arm normally");
}

void test_column_resize_repaint_coalescing() {
    policy::EffectAccumulator pending;
    constexpr auto table_preview =
        policy::DeferredEffect::repaint_table;
    constexpr std::size_t pointer_updates = 1000U;
    std::size_t arm_requests = 0U;
    for (std::size_t update = 0U;
         update < pointer_updates;
         ++update) {
        if (pending.note(table_preview)) {
            ++arm_requests;
        }
    }

    const auto batch = pending.consume();
    expect(
        arm_requests == 1U &&
            batch.revision == pointer_updates &&
            policy::has_effect(
                batch.effects,
                policy::DeferredEffect::repaint_table),
        "one thousand column moves coalesce into one table-only frame");
    expect(
        !policy::has_effect(
            batch.effects,
            policy::DeferredEffect::repaint_full_layout) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::repaint_stage) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::repaint_toolbar) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::publish_selection) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_palette) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_artwork_requests) &&
            batch.dirty_rows.empty(),
        "column previews schedule no stage, toolbar, host, palette, artwork, or per-row work");
}

void test_column_resize_bidirectional_and_bounded() {
    const table_policy::Visibility visibility{{
        true, true, true, true, true}};
    table_policy::Widths starting;
    starting.pixels = {{96, 340, 588, 96, 80}};
    starting.total_px = 1200;

    const auto narrower_artist =
        table_policy::resize_adjacent(
            table_policy::automatic_width_profile,
            starting,
            100,
            visibility,
            table_policy::Column::artist,
            table_policy::Column::album,
            -40);
    const auto wider_artist =
        table_policy::resize_adjacent(
            table_policy::automatic_width_profile,
            starting,
            100,
            visibility,
            table_policy::Column::artist,
            table_policy::Column::album,
            40);
    expect(
        narrower_artist.valid && narrower_artist.changed &&
            narrower_artist.widths.pixels[1] <
                starting.pixels[1] &&
            narrower_artist.widths.pixels[2] >
                starting.pixels[2],
        "legacy automatic Artist/Album divider moves left despite packed-weight saturation");
    expect(
        wider_artist.valid && wider_artist.changed &&
            wider_artist.widths.pixels[1] >
                starting.pixels[1] &&
            wider_artist.widths.pixels[2] <
                starting.pixels[2],
        "legacy automatic Artist/Album divider moves right without cumulative rounding");

    const auto minimum_artist =
        table_policy::resize_adjacent(
            table_policy::automatic_width_profile,
            starting,
            100,
            visibility,
            table_policy::Column::artist,
            table_policy::Column::album,
            -1000000);
    const auto minimum_album =
        table_policy::resize_adjacent(
            table_policy::automatic_width_profile,
            starting,
            100,
            visibility,
            table_policy::Column::artist,
            table_policy::Column::album,
            1000000);
    expect(
        minimum_artist.widths.pixels[1] >=
                table_policy::minimum_column_width_dip[1] &&
            minimum_artist.widths.pixels[2] >
                starting.pixels[2],
        "huge left drag clamps Artist at its DPI minimum");
    expect(
        minimum_album.widths.pixels[2] >=
                table_policy::minimum_column_width_dip[2] &&
            minimum_album.widths.pixels[1] >
                starting.pixels[1],
        "huge right drag clamps Album at its DPI minimum");
}

void test_settled_effect_accumulator() {
    policy::SettledEffectAccumulator pending;
    policy::HandoffEffectAccumulator handoff;
    constexpr auto effects =
        policy::DeferredEffect::publish_selection |
        policy::DeferredEffect::refresh_palette |
        policy::DeferredEffect::refresh_artwork_requests |
        policy::DeferredEffect::request_selected_artwork;

    for (std::size_t index = 0U; index < 20U; ++index) {
        expect(
            handoff.note(effects) == (index == 0U),
            "a burst arms one fixed-deadline host handoff");
        expect(
            pending.note(effects),
            "every navigation step restarts the settled-work deadline");
    }
    expect(
        pending.pending() && pending.revision() == 20U,
        "twenty navigation steps retain one latest-wins settled batch");
    const auto batch = pending.consume();
    const auto handoff_batch = handoff.consume();
    expect(
        batch.revision == 20U &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::publish_selection) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::request_selected_artwork) &&
            policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_palette) &&
            policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_artwork_requests),
        "the quiet-period commit contains only final-target heavy effects");
    expect(
        handoff_batch.revision == 20U &&
            policy::has_effect(
                handoff_batch.effects,
                policy::DeferredEffect::publish_selection) &&
            policy::has_effect(
                handoff_batch.effects,
                policy::DeferredEffect::request_selected_artwork) &&
            !handoff.pending(),
        "the fixed deadline publishes only the latest complete selection");
    expect(
        !pending.pending() && pending.consume().empty(),
        "one settled commit consumes the complete burst");
}

void test_selected_artwork_fixed_cadence() {
    policy::HandoffEffectAccumulator pending;
    constexpr auto selected_request =
        policy::DeferredEffect::request_selected_artwork;

    expect(
        pending.note(selected_request),
        "a selected-only cover request arms the fixed handoff timer");
    expect(
        !pending.note(policy::DeferredEffect::repaint_stage) &&
            pending.revision() == 1U,
        "unrelated frame work cannot enter or revise the fixed handoff");
    expect(
        !pending.note(
            selected_request |
            policy::DeferredEffect::publish_selection),
        "repeated navigation merges into the armed fixed deadline");

    const auto batch = pending.consume();
    expect(
        batch.revision == 2U &&
            policy::has_effect(
                batch.effects,
                policy::DeferredEffect::request_selected_artwork) &&
            policy::has_effect(
                batch.effects,
                policy::DeferredEffect::publish_selection) &&
            !policy::has_effect(
                batch.effects,
                policy::DeferredEffect::refresh_artwork_requests),
        "the fixed handoff carries only latest selection publication and one selected-cover request");
    expect(
        !pending.pending() && pending.consume().empty(),
        "consuming the fixed handoff permits the next cadence window");

    expect(
        pending.note(selected_request),
        "a later selected-cover request can arm a new fixed window");
    pending.cancel();
    expect(
        !pending.pending() && pending.consume().empty(),
        "cancelling the handoff drops the retained selected-cover effect");
}

void test_async_delivery_recovery_mailbox() {
    delivery_policy::FailureMailbox mailbox;
    expect(
        !mailbox.pending(),
        "delivery recovery mailbox starts empty");

    mailbox.note(delivery_policy::Failure::library);
    mailbox.note(delivery_policy::Failure::artwork);
    const auto first =
        delivery_policy::plan(mailbox.consume());
    expect(
        first.library && first.artwork && !first.projection,
        "one recovery wake preserves independent library and artwork failures");
    expect(
        !mailbox.pending() &&
            delivery_policy::plan(mailbox.consume()).empty(),
        "consuming recovery is exact-once");

    mailbox.note(delivery_policy::Failure::projection);
    mailbox.note(delivery_policy::Failure::projection);
    const auto repeated =
        delivery_policy::plan(mailbox.consume());
    expect(
        repeated.projection && !repeated.library && !repeated.artwork,
        "repeated projection post failures coalesce into one bounded recovery");
    expect(
        delivery_policy::next_window_epoch(
            std::numeric_limits<std::uint64_t>::max()) == 1U,
        "window delivery epoch wraps without using the zero sentinel");
    expect(
        delivery_policy::accepts_window_epoch(9U, 9U, true),
        "the current bound window accepts its worker completion");
    expect(
        !delivery_policy::accepts_window_epoch(9U, 8U, true) &&
            !delivery_policy::accepts_window_epoch(9U, 9U, false),
        "stale or revoked window epochs reject late completion delivery");
}

void test_raster_animation_pacing() {
    const auto delay_at = [](std::uint32_t) noexcept {
        return 20U;
    };
    raster_pacing::State state;

    expect(
        raster_pacing::presentation_interval_ms == 34U &&
            raster_pacing::maximum_presentation_rate_hz == 30U,
        "the raster presentation floor never exceeds 30 Hz");
    expect(
        raster_pacing::timer_interval(
            false, false, 1000U, state) == 0U &&
            raster_pacing::timer_interval(
                true, false, 1000U, state) == 16U,
        "inactive media owns no timer while navigation retains 16 ms");
    expect(
        raster_pacing::start(
            state, 1000U, 4U, 0U, delay_at) &&
            state.source_due_ms == 1020U &&
            state.presentation_due_ms == 1034U &&
            state.cycle_duration_ms == 80U,
        "starting the cadence preserves source phase and presentation floor");
    expect(
        raster_pacing::timer_interval(
            false, true, 1000U, state) == 34U &&
            raster_pacing::timer_interval(
                false, true, 1032U,
                raster_pacing::State{
                    1040U, 1034U, 80U, 4U, 1U, 0U, true}) ==
                2U &&
            raster_pacing::timer_interval(
                false, true, 1000U,
                raster_pacing::State{
                    1500U, 1034U, 500U, 2U, 0U, 0U, true}) ==
                100U,
        "dynamic wakes target the next legal presentation and bound idle polls");

    const auto early = raster_pacing::tick(
        state, 1019U, delay_at);
    expect(
        !early.present && early.source_steps == 0U &&
            state.source_frame == 0U,
        "a tick before the source deadline performs no frame work");

    const auto first_present = raster_pacing::tick(
        state, 1034U, delay_at);
    expect(
        first_present.present &&
            first_present.frames_to_advance == 1U &&
            first_present.source_steps == 1U &&
            state.source_due_ms == 1040U,
        "one UI wake uploads only the final source frame then due");

    raster_pacing::State full_cycle;
    (void)raster_pacing::start(
        full_cycle, 1000U, 4U, 0U, delay_at);
    const auto cycle = raster_pacing::tick(
        full_cycle, 1099U, delay_at);
    expect(
        !cycle.present && cycle.source_steps == 4U &&
            full_cycle.source_frame == 0U &&
            full_cycle.source_due_ms == 1100U,
        "a complete source cycle needs no redundant GPU presentation");

    raster_pacing::State stalled;
    (void)raster_pacing::start(
        stalled, 1000U, 4U, 0U, delay_at);
    const auto recovered = raster_pacing::tick(
        stalled, 2020U, delay_at);
    expect(
        recovered.present &&
            recovered.skipped_cycles == 12U &&
            recovered.source_steps == 3U &&
            recovered.frames_to_advance == 3U &&
            stalled.source_due_ms == 2040U,
        "long stalls skip whole cycles in O(1) and walk at most one cycle");

    raster_pacing::reset(stalled);
    expect(
        !stalled.active &&
            raster_pacing::saturating_add(
            (std::numeric_limits<std::uint64_t>::max)() - 5U,
                20U) ==
            (std::numeric_limits<std::uint64_t>::max)(),
        "lifecycle reset clears phase and deadline arithmetic saturates");
}

void test_selection_burst_does_not_drop_input() {
    constexpr std::size_t input_count = 50'000U;
    constexpr std::size_t commit_stride = 8U;
    constexpr auto frame_effects =
        policy::DeferredEffect::repaint_rows;
    constexpr auto fixed_effects =
        policy::DeferredEffect::publish_selection |
        policy::DeferredEffect::request_selected_artwork;
    constexpr auto heavy_effects =
        policy::DeferredEffect::refresh_palette |
        policy::DeferredEffect::refresh_artwork_requests;

    policy::EffectAccumulator pending;
    policy::HandoffEffectAccumulator handoff;
    policy::SettledEffectAccumulator settled;
    std::size_t selection = 0U;
    std::size_t timer_arms = 0U;
    std::size_t commits = 0U;
    std::size_t publication_calls = 0U;
    std::size_t selected_artwork_requests = 0U;
    std::size_t palette_calls = 0U;
    std::size_t artwork_recalculations = 0U;

    for (std::size_t index = 0U; index < input_count; ++index) {
        const auto previous = selection;
        ++selection; // The semantic mutation is always synchronous.
        if (pending.note(frame_effects, previous, selection)) {
            ++timer_arms;
        }
        (void)handoff.note(fixed_effects);
        (void)settled.note(heavy_effects);
        if ((index + 1U) % commit_stride == 0U) {
            const auto batch = pending.consume();
            const auto handoff_batch = handoff.consume();
            ++commits;
            publication_calls += policy::has_effect(
                                     handoff_batch.effects,
                                     policy::DeferredEffect::
                                         publish_selection)
                                     ? 1U
                                     : 0U;
            selected_artwork_requests += policy::has_effect(
                                             handoff_batch.effects,
                                             policy::DeferredEffect::
                                                 request_selected_artwork)
                                             ? 1U
                                             : 0U;
            expect(
                !policy::has_effect(
                    batch.effects,
                    policy::DeferredEffect::publish_selection) &&
                    !policy::has_effect(
                        batch.effects,
                        policy::DeferredEffect::request_selected_artwork),
                "frame commits contain presentation work only");
        }
    }
    if (pending.timer_armed()) {
        pending.consume();
        const auto handoff_batch = handoff.consume();
        ++commits;
        publication_calls += policy::has_effect(
                                 handoff_batch.effects,
                                 policy::DeferredEffect::
                                     publish_selection)
                                 ? 1U
                                 : 0U;
        selected_artwork_requests += policy::has_effect(
                                         handoff_batch.effects,
                                         policy::DeferredEffect::
                                             request_selected_artwork)
                                         ? 1U
                                         : 0U;
    }
    const auto settled_batch = settled.consume();
    palette_calls += policy::has_effect(
                         settled_batch.effects,
                         policy::DeferredEffect::refresh_palette)
                         ? 1U
                         : 0U;
    artwork_recalculations += policy::has_effect(
                                  settled_batch.effects,
                                  policy::DeferredEffect::
                                      refresh_artwork_requests)
                                  ? 1U
                                  : 0U;

    const auto expected_commits =
        (input_count + commit_stride - 1U) / commit_stride;
    expect(
        selection == input_count,
        "a fifty-thousand-event burst applies every selection delta");
    expect(
        pending.revision() == input_count,
        "the revision proves no burst input was dropped");
    expect(
        commits == expected_commits &&
            timer_arms == expected_commits,
        "one non-starving timer arm serves each simulated frame");
    expect(
        publication_calls == expected_commits &&
            selected_artwork_requests == expected_commits &&
            palette_calls == 1U &&
            artwork_recalculations == 1U,
        "publication and selected-cover requests are fixed-cadence while full artwork commits once when quiet");
    expect(
        publication_calls * commit_stride == input_count &&
            selected_artwork_requests * commit_stride == input_count &&
            settled.revision() == input_count,
        "the deterministic burst caps handoffs and retains every heavy revision");
}

void test_navigation_animation_gate() {
    policy::NavigationAnimationGate gate;
    expect(
        gate.allow(1'000U, true),
        "an isolated navigation step may animate");
    expect(
        !gate.allow(1'030U, true) &&
            !gate.allow(1'060U, true) &&
            !gate.allow(1'090U, true),
        "held-key repeats inside the quiet window never restart animation");
    expect(
        !gate.allow(1'330U, true, true),
        "an in-flight transition snaps even when the time window is quiet");
    expect(
        gate.allow(1'600U, true),
        "animation rearms after the input stream becomes quiet");
    expect(
        !gate.allow(1'900U, false),
        "disabled animation remains disabled after a quiet interval");
    gate.reset();
    expect(
        gate.allow(1'901U, true),
        "reset treats the next navigation as an isolated step");
}

void test_cold_projection_selection_handback() {
    mode_state::State nonempty;
    const auto default_focus = nonempty.focused_album;
    nonempty = mode_state::normalize(nonempty, 10U);
    const auto selected_row = nonempty.focused_album;
    expect(
        default_focus == samuel::library_visualizer::no_album &&
            selected_row == 0U,
        "a cold nonempty projection hands normalized row zero back to authoritative selection");

    mode_state::State empty;
    empty = mode_state::normalize(empty, 0U);
    expect(
        empty.focused_album == samuel::library_visualizer::no_album,
        "an empty cold projection keeps the authoritative no-album selection");
}

void test_twenty_steps_over_three_seconds() {
    constexpr std::size_t album_count = 64U;
    constexpr std::uint64_t input_spacing_ms = 150U;
    static_assert(
        policy::navigation_settle_ms > input_spacing_ms,
        "the heavy-work debounce must span the reported input cadence");

    policy::SettledEffectAccumulator settled;
    policy::HandoffEffectAccumulator handoff;
    mode_state::State state;
    state.mode =
        samuel::library_visualizer::RenderMode::mosaic_wall;
    state.focused_album = 0U;
    state = mode_state::normalize(state, album_count);
    constexpr auto navigation_effects =
        policy::DeferredEffect::publish_selection |
        policy::DeferredEffect::request_selected_artwork |
        policy::DeferredEffect::refresh_palette |
        policy::DeferredEffect::refresh_artwork_requests;

    for (std::size_t index = 0U; index < 20U; ++index) {
        state = mode_state::navigate(
            state, album_count, 1, false);
        settled.note(navigation_effects);
        (void)handoff.note(navigation_effects);
        const auto handoff_batch = handoff.consume();
        // 150 ms is longer than the fixed 64 ms handoff deadline.
        expect(
            policy::has_effect(
                handoff_batch.effects,
                policy::DeferredEffect::publish_selection) &&
                policy::has_effect(
                    handoff_batch.effects,
                    policy::DeferredEffect::request_selected_artwork),
            "each deliberate step propagates before the next 150 ms input");
    }

    expect(
        state.focused_album == 20U && state.generation == 20U,
        "twenty rapid inputs apply all twenty local selection mutations");
    const auto final_work = settled.consume();
    expect(
        final_work.revision == 20U &&
            !settled.pending() &&
            !policy::has_effect(
                final_work.effects,
                policy::DeferredEffect::request_selected_artwork),
        "the reported burst produces one final heavy-work commit");
}

void test_stage_artwork_retention_policy() {
    using stage_artwork::DisplaySource;
    using stage_artwork::OwnerKey;
    static_assert(
        std::is_trivially_copyable_v<OwnerKey> &&
        std::is_trivially_copyable_v<stage_artwork::DisplayPlan>);

    constexpr OwnerKey current{
        1U, 11U, 768U, 768U, 100U, 0U};
    constexpr OwnerKey next{
        1U, 12U, 768U, 768U, 100U, 0U};
    constexpr OwnerKey resized{
        1U, 12U, 1024U, 1024U, 125U, 0U};
    constexpr OwnerKey stale_candidate{
        1U, 99U, 768U, 768U, 100U, 0U};
    constexpr OwnerKey new_library{
        2U, 12U, 768U, 768U, 100U, 0U};

    const auto cold = stage_artwork::plan(
        current, {}, false, {}, false, true);
    expect(
        cold.source == DisplaySource::none &&
            !cold.has_owner() &&
            !cold.adopt_exact_owner &&
            !cold.clear_retained_owner,
        "a genuinely cold panel has no fabricated foreground owner");

    const auto first_exact = stage_artwork::plan(
        current, current, true, {}, false, true);
    expect(
        first_exact.source == DisplaySource::exact &&
            first_exact.presented_owner == current &&
            first_exact.adopt_exact_owner &&
            !first_exact.clear_retained_owner,
        "the first exact current owner is adopted atomically");

    const auto selection_pending = stage_artwork::plan(
        next, {}, false, current, true, true);
    expect(
        selection_pending.source == DisplaySource::retained &&
            selection_pending.presented_owner == current &&
            !selection_pending.adopt_exact_owner &&
            !selection_pending.clear_retained_owner,
        "a same-library selection miss retains one coherent prior cover");

    const auto stale_completion = stage_artwork::plan(
        next, stale_candidate, true, current, true, true);
    expect(
        stale_completion.source == DisplaySource::retained &&
            stale_completion.presented_owner == current &&
            !stale_completion.adopt_exact_owner,
        "an intermediate asynchronous completion cannot replace the retained cover");

    const auto size_pending = stage_artwork::plan(
        resized, {}, false, next, true, true);
    expect(
        size_pending.source == DisplaySource::retained &&
            size_pending.presented_owner == next,
        "a same-library size-bucket miss scales the coherent owner without another placeholder");

    const auto next_exact = stage_artwork::plan(
        next, next, true, current, true, true);
    const auto already_exact = stage_artwork::plan(
        current, current, true, current, true, true);
    expect(
        next_exact.source == DisplaySource::exact &&
            next_exact.adopt_exact_owner &&
            already_exact.source == DisplaySource::exact &&
            !already_exact.adopt_exact_owner,
        "only a changed exact owner advances retained presentation identity");

    const auto replaced_library = stage_artwork::plan(
        new_library, {}, false, current, true, true);
    const auto mosaic = stage_artwork::plan(
        next, {}, false, current, true, false);
    const auto invalid_target = stage_artwork::plan(
        {}, {}, false, current, true, true);
    expect(
        replaced_library.source == DisplaySource::none &&
            replaced_library.clear_retained_owner &&
            mosaic.source == DisplaySource::none &&
            mosaic.clear_retained_owner &&
            invalid_target.source == DisplaySource::none &&
            invalid_target.clear_retained_owner,
        "library authority changes, invalid targets, and Mosaic reject retained Single Cover art");

    std::size_t retained_frames = 0U;
    for (std::uint64_t index = 0U; index < 100'000U; ++index) {
        OwnerKey target = next;
        target.album_token = index + 2U;
        const auto frame = stage_artwork::plan(
            target, {}, false, current, true, true);
        retained_frames +=
            frame.source == DisplaySource::retained ? 1U : 0U;
    }
    expect(
        retained_frames == 100'000U,
        "one hundred thousand cold navigation targets retain one constant-size owner state");
}

void test_frame_style_policy() {
    for (const float width :
         {1.0F, 16.0F, 64.0F, 320.0F, 1024.0F, 4096.0F}) {
        for (const float height :
             {1.0F, 24.0F, 128.0F, 640.0F, 2160.0F}) {
            for (const float scale :
                 {0.25F, 0.5F, 1.0F, 2.0F, 4.0F}) {
                const auto metrics =
                    frame_style::metrics(width, height, scale);
                const float cap = std::max(
                    0.25F, std::min(width, height) / 12.0F);
                constexpr float epsilon = 0.001F;
                expect(
                    metrics.valid() &&
                        metrics.ambient_spread +
                                metrics.ambient_offset_y <=
                            cap + epsilon &&
                        metrics.contact_spread +
                                metrics.contact_offset_y <=
                            cap + epsilon &&
                        metrics.edge_width <= cap + epsilon &&
                        metrics.selection_halo_spread +
                                metrics.selection_halo_width * 0.5F <=
                            cap * 1.5F + epsilon &&
                        metrics.selection_lift <= cap + epsilon &&
                        metrics.image_inset <= cap + epsilon,
                    "artwork frame remains finite and size/DPI bounded");
            }
        }
    }
    expect(
        frame_style::metrics(
            std::numeric_limits<float>::quiet_NaN(),
            100.0F,
            1.0F)
            .valid(),
        "hostile frame geometry falls back to safe minimal metrics");
    static_assert(
        std::is_trivially_copyable_v<frame_style::FramePlan>);

    using BorderWeight = frame_style::BorderWeight;
    using ShadowDepth = frame_style::ShadowDepth;
    using BorderTone = frame_style::BorderTone;
    constexpr std::array<BorderWeight, 7> border_weights{{
        BorderWeight::off,
        BorderWeight::minimal,
        BorderWeight::fine,
        BorderWeight::defined,
        BorderWeight::bold,
        BorderWeight::heavy,
        BorderWeight::maximum,
    }};
    constexpr std::array<ShadowDepth, 6> shadow_depths{{
        ShadowDepth::off,
        ShadowDepth::soft,
        ShadowDepth::balanced,
        ShadowDepth::strong,
        ShadowDepth::deep,
        ShadowDepth::maximum,
    }};
    constexpr std::array<BorderTone, 4> border_tones{{
        BorderTone::album_accent,
        BorderTone::adaptive_contrast,
        BorderTone::bright_neutral,
        BorderTone::dark_neutral,
    }};

    bool normalized_presets = true;
    for (const auto value : border_weights) {
        normalized_presets =
            normalized_presets &&
            frame_style::normalize_border_weight(
                static_cast<std::int32_t>(value)) == value;
    }
    for (const auto value : shadow_depths) {
        normalized_presets =
            normalized_presets &&
            frame_style::normalize_shadow_depth(
                static_cast<std::int32_t>(value)) == value;
    }
    for (const auto value : border_tones) {
        normalized_presets =
            normalized_presets &&
            frame_style::normalize_border_tone(
                static_cast<std::int32_t>(value)) == value;
    }
    expect(
        normalized_presets &&
            frame_style::normalize_border_weight(
                std::numeric_limits<std::int64_t>::min()) ==
                BorderWeight::defined &&
            frame_style::normalize_border_weight(
                std::numeric_limits<std::int64_t>::max()) ==
                BorderWeight::defined &&
            frame_style::normalize_shadow_depth(-1) ==
                ShadowDepth::balanced &&
            frame_style::normalize_shadow_depth(6) ==
                ShadowDepth::balanced &&
            frame_style::normalize_border_tone(-1) ==
                BorderTone::album_accent &&
            frame_style::normalize_border_tone(4) ==
                BorderTone::album_accent,
        "frame preset normalization accepts only exact typed wires");

    const auto same_metrics = [](
                                  const frame_style::Metrics& left,
                                  const frame_style::Metrics& right) noexcept {
        return left.corner_radius == right.corner_radius &&
               left.image_inset == right.image_inset &&
               left.ambient_spread == right.ambient_spread &&
               left.ambient_offset_y == right.ambient_offset_y &&
               left.contact_spread == right.contact_spread &&
               left.contact_offset_y == right.contact_offset_y &&
               left.edge_width == right.edge_width &&
               left.selection_halo_spread ==
                   right.selection_halo_spread &&
               left.selection_halo_width ==
                   right.selection_halo_width &&
               left.selection_lift == right.selection_lift;
    };

    const float infinity =
        std::numeric_limits<float>::infinity();
    const float nan =
        std::numeric_limits<float>::quiet_NaN();
    const std::array<float, 9> hostile_widths{{
        -infinity, -1.0F, 0.0F, 1.0F, 16.0F,
        320.0F, 4096.0F, infinity, nan,
    }};
    const std::array<float, 8> hostile_heights{{
        -infinity, -8.0F, 0.0F, 1.0F,
        24.0F, 640.0F, infinity, nan,
    }};
    const std::array<float, 8> hostile_scales{{
        -infinity, -1.0F, 0.0F, 0.25F,
        1.0F, 4.0F, infinity, nan,
    }};

    for (const float width : hostile_widths) {
        for (const float height : hostile_heights) {
            for (const float scale : hostile_scales) {
                const auto legacy =
                    frame_style::metrics(width, height, scale);
                const auto defaults = frame_style::resolve(
                    width,
                    height,
                    scale,
                    BorderWeight::defined,
                    ShadowDepth::balanced,
                    BorderTone::album_accent);
                expect(
                    defaults.valid() &&
                        same_metrics(defaults.geometry, legacy) &&
                        defaults.ambient_alpha == 64U &&
                        defaults.contact_alpha == 132U &&
                        defaults.selected_edge_alpha == 232U &&
                        defaults.unselected_edge_alpha == 96U &&
                        defaults.selection_halo_alpha == 220U &&
                        defaults.draw_ambient_shadow &&
                        defaults.draw_contact_shadow &&
                        defaults.draw_edge &&
                        defaults.draw_selection_halo,
                    "default frame plan is bit-exact with legacy metrics and alphas");

                for (const auto weight : border_weights) {
                    for (const auto depth : shadow_depths) {
                        for (const auto tone : border_tones) {
                            const auto plan = frame_style::resolve(
                                width,
                                height,
                                scale,
                                weight,
                                depth,
                                tone);
                            const bool border_off =
                                weight == BorderWeight::off;
                            const bool shadow_off =
                                depth == ShadowDepth::off;
                            expect(
                                plan.valid() &&
                                    plan.border_weight == weight &&
                                    plan.shadow_depth == depth &&
                                    plan.border_tone == tone &&
                                    plan.draw_edge == !border_off &&
                                    plan.draw_selection_halo ==
                                        !border_off &&
                                    (border_off
                                         ? plan.selected_edge_alpha == 0U &&
                                               plan.unselected_edge_alpha ==
                                                   0U &&
                                               plan.selection_halo_alpha ==
                                                   0U &&
                                               plan.geometry.image_inset ==
                                                   0.0F
                                         : plan.selected_edge_alpha > 0U &&
                                               plan.unselected_edge_alpha >
                                                   0U &&
                                               plan.selection_halo_alpha >
                                                   0U) &&
                                    plan.draw_ambient_shadow ==
                                        !shadow_off &&
                                    plan.draw_contact_shadow ==
                                        !shadow_off &&
                                    (shadow_off
                                         ? plan.ambient_alpha == 0U &&
                                               plan.contact_alpha == 0U
                                         : plan.ambient_alpha > 0U &&
                                               plan.contact_alpha > 0U),
                                "all hostile frame/preset combinations fail closed coherently");
                        }
                    }
                }
            }
        }
    }

    constexpr std::array<float, 6> valid_widths{{
        1.0F, 16.0F, 64.0F, 320.0F, 1024.0F, 4096.0F,
    }};
    constexpr std::array<float, 5> valid_heights{{
        1.0F, 24.0F, 128.0F, 640.0F, 2160.0F,
    }};
    constexpr std::array<float, 5> valid_scales{{
        0.25F, 0.5F, 1.0F, 2.0F, 4.0F,
    }};
    constexpr float epsilon = 0.001F;
    for (const float width : valid_widths) {
        for (const float height : valid_heights) {
            for (const float scale : valid_scales) {
                const float extent =
                    std::max(1.0F, std::min(width, height));
                const float bounded_scale =
                    std::clamp(scale, 0.25F, 4.0F);
                const float cap = std::max(
                    0.25F,
                    std::min(
                        extent / 12.0F,
                        3.0F * bounded_scale));

                float previous_edge = -1.0F;
                float previous_inset = -1.0F;
                float previous_halo_width = -1.0F;
                std::uint8_t previous_selected_alpha = 0U;
                std::uint8_t previous_unselected_alpha = 0U;
                std::uint8_t previous_halo_alpha = 0U;
                for (const auto weight : border_weights) {
                    const auto plan = frame_style::resolve(
                        width,
                        height,
                        scale,
                        weight,
                        ShadowDepth::balanced,
                        BorderTone::album_accent);
                    const float effective_edge =
                        plan.draw_edge
                            ? plan.geometry.edge_width
                            : 0.0F;
                    const float effective_halo_width =
                        plan.draw_selection_halo
                            ? plan.geometry.selection_halo_width
                            : 0.0F;
                    expect(
                        plan.valid() &&
                            plan.geometry.ambient_spread +
                                    plan.geometry.ambient_offset_y <=
                                cap + epsilon &&
                            plan.geometry.contact_spread +
                                    plan.geometry.contact_offset_y <=
                                cap + epsilon &&
                            effective_edge <= cap + epsilon &&
                            plan.geometry.selection_halo_spread +
                                    effective_halo_width * 0.5F <=
                                cap * 1.5F + epsilon &&
                            plan.geometry.image_inset <=
                                cap + epsilon &&
                            effective_edge + epsilon >=
                                previous_edge &&
                            plan.geometry.image_inset + epsilon >=
                                previous_inset &&
                            effective_halo_width + epsilon >=
                                previous_halo_width &&
                            plan.selected_edge_alpha >=
                                previous_selected_alpha &&
                            plan.unselected_edge_alpha >=
                                previous_unselected_alpha &&
                            plan.selection_halo_alpha >=
                                previous_halo_alpha,
                        "border presets are monotonic and remain inside the Mosaic half-gap cap");
                    previous_edge = effective_edge;
                    previous_inset = plan.geometry.image_inset;
                    previous_halo_width =
                        effective_halo_width;
                    previous_selected_alpha =
                        plan.selected_edge_alpha;
                    previous_unselected_alpha =
                        plan.unselected_edge_alpha;
                    previous_halo_alpha =
                        plan.selection_halo_alpha;
                }

                std::uint8_t previous_ambient_alpha = 0U;
                std::uint8_t previous_contact_alpha = 0U;
                float previous_ambient_reach = -1.0F;
                float previous_contact_reach = -1.0F;
                for (const auto depth : shadow_depths) {
                    const auto plan = frame_style::resolve(
                        width,
                        height,
                        scale,
                        BorderWeight::defined,
                        depth,
                        BorderTone::album_accent);
                    const float ambient_reach =
                        plan.draw_ambient_shadow
                            ? plan.geometry.ambient_spread +
                                  plan.geometry.ambient_offset_y
                            : 0.0F;
                    const float contact_reach =
                        plan.draw_contact_shadow
                            ? plan.geometry.contact_spread +
                                  plan.geometry.contact_offset_y
                            : 0.0F;
                    expect(
                        plan.valid() &&
                            ambient_reach <= cap + epsilon &&
                            contact_reach <= cap + epsilon &&
                            ambient_reach + epsilon >=
                                previous_ambient_reach &&
                            contact_reach + epsilon >=
                                previous_contact_reach &&
                            plan.ambient_alpha >=
                                previous_ambient_alpha &&
                            plan.contact_alpha >=
                                previous_contact_alpha,
                        "shadow presets are monotonic and retain bounded two-silhouette geometry");
                    previous_ambient_alpha =
                        plan.ambient_alpha;
                    previous_contact_alpha =
                        plan.contact_alpha;
                    previous_ambient_reach =
                        ambient_reach;
                    previous_contact_reach =
                        contact_reach;
                }

                const auto reference = frame_style::resolve(
                    width,
                    height,
                    scale,
                    BorderWeight::defined,
                    ShadowDepth::balanced,
                    BorderTone::album_accent);
                for (const auto tone : border_tones) {
                    const auto plan = frame_style::resolve(
                        width,
                        height,
                        scale,
                        BorderWeight::defined,
                        ShadowDepth::balanced,
                        tone);
                    expect(
                        plan.valid() &&
                            plan.border_tone == tone &&
                            same_metrics(
                                plan.geometry,
                                reference.geometry) &&
                            plan.ambient_alpha ==
                                reference.ambient_alpha &&
                            plan.contact_alpha ==
                                reference.contact_alpha &&
                            plan.selected_edge_alpha ==
                                reference.selected_edge_alpha &&
                            plan.unselected_edge_alpha ==
                                reference.unselected_edge_alpha &&
                            plan.selection_halo_alpha ==
                                reference.selection_halo_alpha,
                        "border tone changes identity without changing geometry or layer cost");
                }
            }
        }
    }

    const auto defined = frame_style::resolve(
        640.0F,
        640.0F,
        1.0F,
        BorderWeight::defined,
        ShadowDepth::balanced,
        BorderTone::album_accent);
    const auto maximum = frame_style::resolve(
        640.0F,
        640.0F,
        1.0F,
        BorderWeight::maximum,
        ShadowDepth::maximum,
        BorderTone::album_accent);
    expect(
        maximum.geometry.edge_width >
                defined.geometry.edge_width &&
            maximum.geometry.image_inset >
                defined.geometry.image_inset &&
            maximum.geometry.selection_halo_width >
                defined.geometry.selection_halo_width &&
            maximum.selected_edge_alpha >
                defined.selected_edge_alpha &&
            maximum.unselected_edge_alpha >
                defined.unselected_edge_alpha &&
            maximum.selection_halo_alpha >
                defined.selection_halo_alpha &&
            maximum.ambient_alpha >
                defined.ambient_alpha &&
            maximum.contact_alpha >
                defined.contact_alpha,
        "Maximum is visibly stronger than the exact legacy-equivalent defaults");
}

void test_dirty_region_paint_plan() {
    constexpr paint_policy::Rect client{0.0, 0.0, 3840.0, 2160.0};
    constexpr paint_policy::Rect stage{0.0, 0.0, 3840.0, 1080.0};
    constexpr paint_policy::Rect toolbar{0.0, 1080.0, 3840.0, 1130.0};
    constexpr paint_policy::Rect header{0.0, 1130.0, 3840.0, 1170.0};
    constexpr paint_policy::Rect rows{0.0, 1170.0, 3840.0, 2160.0};
    constexpr paint_policy::Rect one_row{
        0.0, 1330.0, 3840.0, 1370.0};

    constexpr auto stable_dirty = paint_policy::effective_dirty(
        one_row, client, false);
    static_assert(
        stable_dirty.left == one_row.left &&
        stable_dirty.top == one_row.top &&
        stable_dirty.right == one_row.right &&
        stable_dirty.bottom == one_row.bottom);
    const auto row_plan = paint_policy::plan(
        stable_dirty, stage, toolbar, header, rows, 40.0, 24U);
    expect(
        row_plan.draw_rows && !row_plan.draw_stage &&
            !row_plan.draw_toolbar && !row_plan.draw_header,
        "a row-only 4K invalidation bypasses stage, toolbar, and header work");
    expect(
        row_plan.first_visible_row_offset == 4U &&
            row_plan.visible_row_offset_end == 5U,
        "a one-row dirty band admits exactly one virtual row");
    expect(
        row_plan.dirty_pixels == 153'600U &&
            row_plan.dirty_pixels <
                paint_policy::pixel_area(client) / 50U,
        "the row-only blit is bounded far below the complete 4K surface");

    constexpr auto recreated_target_dirty =
        paint_policy::effective_dirty(one_row, client, true);
    static_assert(
        recreated_target_dirty.left == client.left &&
        recreated_target_dirty.top == client.top &&
        recreated_target_dirty.right == client.right &&
        recreated_target_dirty.bottom == client.bottom);
    const auto full_plan = paint_policy::plan(
        recreated_target_dirty,
        stage,
        toolbar,
        header,
        rows,
        40.0,
        24U);
    expect(
        full_plan.draw_stage && full_plan.draw_toolbar &&
            full_plan.draw_header && full_plan.draw_rows &&
            full_plan.first_visible_row_offset == 0U &&
            full_plan.visible_row_offset_end == 24U &&
            full_plan.dirty_pixels ==
                paint_policy::pixel_area(client),
        "a recreated target expands one-row damage into one coherent full-client frame");

    constexpr paint_policy::Rect partially_outside{
        -50.0, 2130.0, 100.0, 2200.0};
    constexpr auto clipped = paint_policy::effective_dirty(
        partially_outside, client, false);
    expect(
        clipped.left == 0.0 && clipped.top == 2130.0 &&
            clipped.right == 100.0 && clipped.bottom == 2160.0,
        "stable-target damage is clipped to the client before paint planning");
    expect(
        !paint_policy::effective_dirty(
             paint_policy::Rect{4000.0, 0.0, 4100.0, 40.0},
             client,
             false)
             .valid() &&
            !paint_policy::effective_dirty(
                 one_row,
                 paint_policy::Rect{},
                 true)
                 .valid(),
        "out-of-client damage and invalid clients normalize to an empty region");

    constexpr bool partial_domain_retry_requires_full =
        paint_policy::domain_retry_requires_full_recovery(
            one_row, client);
    expect(
        partial_domain_retry_requires_full &&
            !paint_policy::domain_retry_requires_full_recovery(
                client, client) &&
            !paint_policy::domain_retry_requires_full_recovery(
                one_row, paint_policy::Rect{}),
        "only an original partial client paint carries full recovery into the bounded domain-loss retry");

    bool full_recovery_required = false;
    bool queued_full_no_erase_repaint = false;
    constexpr bool first_end_draw_lost_domain = true;
    constexpr bool retry_resource_failed = true;
    if (first_end_draw_lost_domain) {
        full_recovery_required =
            full_recovery_required ||
            paint_policy::domain_retry_requires_full_recovery(
                one_row, client);
        if (retry_resource_failed) {
            queued_full_no_erase_repaint =
                full_recovery_required;
        }
    }
    expect(
        full_recovery_required && queued_full_no_erase_repaint,
        "partial EndDraw domain loss plus exhausted retry queues one complete no-erase recovery paint");
}

void test_palette_invalidation_dependencies() {
    constexpr auto dependencies =
        paint_policy::palette_invalidation_plan();
    expect(
        dependencies.stage &&
            dependencies.toolbar &&
            dependencies.rows,
        "selected palette changes invalidate stage, toolbar, and the bounded viewport");
    expect(
        !dependencies.header &&
            dependencies.region_count() == 3U,
        "palette invalidation excludes only the palette-independent header");
}

void test_search_edit_classification() {
    expect(
        policy::normalized_query_empty(L"") &&
            policy::normalized_query_empty(L" \t\r\n"),
        "empty and spacing-only searches normalize to full-library mode");
    expect(
        !policy::normalized_query_empty(L"  gorillaz  "),
        "visible query text remains a filtered search");
    expect(
        policy::classify_search_edit(L"", L"g") ==
            policy::SearchApply::debounce_filtered_projection,
        "typing starts a debounced filtered projection");
    expect(
        policy::classify_search_edit(L"g", L"go") ==
            policy::SearchApply::debounce_filtered_projection,
        "continued typing remains debounced");
    expect(
        policy::classify_search_edit(L"go", L"g") ==
            policy::SearchApply::debounce_filtered_projection,
        "backspace while nonempty remains debounced");
    expect(
        policy::classify_search_edit(L"g", L"") ==
            policy::SearchApply::request_full_projection_now,
        "the final Backspace requests the full index immediately");
    expect(
        policy::classify_search_edit(
            L"selected text", L"") ==
            policy::SearchApply::request_full_projection_now,
        "Ctrl+A then Delete requests the full index immediately");
    expect(
        policy::classify_search_edit(
            L"escape me", L"") ==
            policy::SearchApply::request_full_projection_now,
        "Escape/clear requests the full index immediately");
    expect(
        policy::classify_search_edit(L"same", L"same") ==
            policy::SearchApply::none,
        "an unchanged search schedules no query work");
    expect(
        policy::timer_fallback(true) ==
                policy::TimerFallback::wait_for_timer &&
            policy::timer_fallback(false) ==
                policy::TimerFallback::request_immediately,
        "search debounce requests worker publication immediately when timer arming fails");

    std::wstring query;
    std::size_t immediate_restores = 0U;
    std::size_t debounced_queries = 0U;
    constexpr std::wstring_view cycle = L"album";
    for (std::size_t repetition = 0U; repetition < 10'000U;
         ++repetition) {
        for (const auto character : cycle) {
            const auto previous = query;
            query.push_back(character);
            const auto action =
                policy::classify_search_edit(previous, query);
            debounced_queries +=
                action ==
                        policy::SearchApply::
                            debounce_filtered_projection
                    ? 1U
                    : 0U;
        }
        while (!query.empty()) {
            const auto previous = query;
            query.pop_back();
            const auto action =
                policy::classify_search_edit(previous, query);
            immediate_restores +=
                action ==
                        policy::SearchApply::
                            request_full_projection_now
                    ? 1U
                    : 0U;
            debounced_queries +=
                action ==
                        policy::SearchApply::
                            debounce_filtered_projection
                    ? 1U
                    : 0U;
        }
    }
    expect(
        immediate_restores == 10'000U,
        "each rapid type/delete cycle has exactly one immediate restore");
    expect(
        debounced_queries == 90'000U,
        "rapid search input classifies every nonempty edit deterministically");
}

void test_projection_restore() {
    const policy::SearchAnchor expanded{
        0xA11B0BULL,
        51U,
        44U,
        6U,
        true};
    const auto restored = policy::restore_full_projection(
        expanded, 72U, 200U, 12U);
    expect(
        restored.selected_row == 72U &&
            restored.restore_expanded &&
            restored.focused_track == 6U,
        "clearing search restores the stable-token album and track focus");
    expect(
        restored.first_visible_row <= restored.selected_row &&
            restored.selected_row - restored.first_visible_row < 12U,
        "restored expanded focus is revealed inside the viewport");

    const auto missing = policy::restore_full_projection(
        expanded, policy::no_row, 20U, 8U);
    expect(
        missing.selected_row == 19U &&
            !missing.restore_expanded &&
            missing.focused_track == policy::no_row,
        "a removed anchor clamps selection and safely collapses drilldown");
    expect(
        missing.first_visible_row == 12U,
        "a clamped final row receives a valid final viewport");

    const auto empty = policy::restore_full_projection(
        expanded, policy::no_row, 0U, 8U);
    expect(
        empty.selected_row == policy::no_row &&
            empty.first_visible_row == 0U &&
            !empty.restore_expanded,
        "an empty rebuilt library clears selection and scroll safely");
}

void run_micro_benchmark() {
    constexpr std::size_t operations = 1'000'000U;
    policy::EffectAccumulator pending;
    constexpr auto effects =
        policy::DeferredEffect::publish_selection |
        policy::DeferredEffect::refresh_palette |
        policy::DeferredEffect::refresh_artwork_requests |
        policy::DeferredEffect::repaint_rows;

    const auto started = std::chrono::steady_clock::now();
    for (std::size_t index = 0U; index < operations; ++index) {
        pending.note(effects, index, index + 1U);
        if ((index & 7U) == 7U) {
            pending.consume();
        }
    }
    if (pending.timer_armed()) {
        pending.consume();
    }
    const auto elapsed =
        std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - started);
    expect(
        pending.revision() == operations,
        "benchmark path observes all one-million navigation events");
    // This is deliberately generous enough for shared CI machines while still
    // detecting accidental O(library-size) work in this dependency-free path.
    expect(
        elapsed < std::chrono::seconds(2),
        "one-million O(1) navigation policy operations stay below two seconds");
    std::cout << "benchmark.navigation_operations=" << operations
              << " elapsed_us=" << elapsed.count()
              << " operations_per_second="
              << (elapsed.count() > 0
                      ? operations * 1'000'000ULL /
                            static_cast<std::uint64_t>(
                                elapsed.count())
                      : 0ULL)
              << '\n';
}

} // namespace

int main() {
    test_library_initialization_admission();
    test_effect_accumulator();
    test_marquee_owner_refresh_coalescing();
    test_splitter_repaint_coalescing();
    test_toolbar_splitter_repaint_coalescing();
    test_column_resize_repaint_coalescing();
    test_column_resize_bidirectional_and_bounded();
    test_settled_effect_accumulator();
    test_selected_artwork_fixed_cadence();
    test_async_delivery_recovery_mailbox();
    test_raster_animation_pacing();
    test_selection_burst_does_not_drop_input();
    test_navigation_animation_gate();
    test_twenty_steps_over_three_seconds();
    test_stage_artwork_retention_policy();
    test_frame_style_policy();
    test_dirty_region_paint_plan();
    test_palette_invalidation_dependencies();
    test_search_edit_classification();
    test_projection_restore();
    run_micro_benchmark();

    if (failures != 0U) {
        std::cerr << failures << " of " << assertions
                  << " assertions failed\n";
        return 1;
    }
    std::cout << "passed " << assertions
              << " interaction performance assertions\n";
    return 0;
}

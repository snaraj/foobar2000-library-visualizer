#include "../src/shared/async_delivery_policy.h"
#include "../src/shared/artwork_frame_style.h"
#include "../src/shared/library_interaction_performance_policy.h"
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

namespace policy =
    samuel::library_visualizer::interaction_performance_policy;
namespace frame_style =
    samuel::library_visualizer::artwork_frame_style;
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

void test_settled_effect_accumulator() {
    policy::SettledEffectAccumulator pending;
    policy::HandoffEffectAccumulator handoff;
    constexpr auto effects =
        policy::DeferredEffect::publish_selection |
        policy::DeferredEffect::refresh_palette |
        policy::DeferredEffect::refresh_artwork_requests;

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
            !handoff.pending(),
        "the fixed deadline publishes only the latest complete selection");
    expect(
        !pending.pending() && pending.consume().empty(),
        "one settled commit consumes the complete burst");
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
    std::size_t palette_calls = 0U;
    std::size_t artwork_recalculations = 0U;

    for (std::size_t index = 0U; index < input_count; ++index) {
        const auto previous = selection;
        ++selection; // The semantic mutation is always synchronous.
        if (pending.note(frame_effects, previous, selection)) {
            ++timer_arms;
        }
        (void)handoff.note(
            policy::DeferredEffect::publish_selection);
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
            expect(
                !policy::has_effect(
                    batch.effects,
                    policy::DeferredEffect::publish_selection),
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
            palette_calls == 1U &&
            artwork_recalculations == 1U,
        "handoff is fixed-cadence while palette/artwork commit once when quiet");
    expect(
        publication_calls * commit_stride == input_count &&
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

void test_twenty_steps_over_three_seconds() {
    constexpr std::size_t album_count = 64U;
    constexpr std::uint64_t input_spacing_ms = 150U;
    constexpr float transition_duration_ms = 360.0F;
    static_assert(
        policy::navigation_settle_ms > input_spacing_ms,
        "the heavy-work debounce must span the reported input cadence");

    policy::NavigationAnimationGate gate;
    policy::SettledEffectAccumulator settled;
    policy::HandoffEffectAccumulator handoff;
    mode_state::State state;
    state.mode =
        samuel::library_visualizer::RenderMode::cover_flow;
    state.focused_album = 0U;
    state = mode_state::normalize(state, album_count);

    std::size_t animated_starts = 0U;
    for (std::size_t index = 0U; index < 20U; ++index) {
        if (index != 0U && state.transitioning) {
            state = mode_state::advance(
                state,
                album_count,
                static_cast<float>(input_spacing_ms) /
                    transition_duration_ms);
        }
        const auto now =
            10'000U + index * input_spacing_ms;
        const bool animate = gate.allow(
            now, true, state.transitioning);
        animated_starts += animate ? 1U : 0U;
        state = mode_state::navigate(
            state, album_count, 1, false, animate);
        settled.note(
            policy::DeferredEffect::publish_selection |
            policy::DeferredEffect::refresh_palette |
            policy::DeferredEffect::refresh_artwork_requests);
        (void)handoff.note(
            policy::DeferredEffect::publish_selection);
        // 150 ms is longer than the fixed 64 ms handoff deadline.
        expect(
            !handoff.consume().empty(),
            "each deliberate step propagates before the next 150 ms input");

        if (index > 0U) {
            expect(
                !state.transitioning,
                "a 150 ms navigation step snaps to its latest target");
        }
    }

    expect(
        state.focused_album == 20U,
        "twenty rapid inputs apply all twenty local selection mutations");
    expect(
        animated_starts == 1U,
        "the reported three-second burst starts only the first transition");
    const auto final_work = settled.consume();
    expect(
        final_work.revision == 20U &&
            !settled.pending(),
        "the reported burst produces one final heavy-work commit");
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
                expect(
                    metrics.valid() &&
                        metrics.shadow_offset <= cap &&
                        metrics.shadow_width <= cap &&
                        metrics.glow_width <= cap &&
                        metrics.image_inset <= cap,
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
}

void test_dirty_region_paint_plan() {
    constexpr paint_policy::Rect client{0.0, 0.0, 3840.0, 2160.0};
    constexpr paint_policy::Rect stage{0.0, 0.0, 3840.0, 1080.0};
    constexpr paint_policy::Rect toolbar{0.0, 1080.0, 3840.0, 1130.0};
    constexpr paint_policy::Rect header{0.0, 1130.0, 3840.0, 1170.0};
    constexpr paint_policy::Rect rows{0.0, 1170.0, 3840.0, 2160.0};
    constexpr paint_policy::Rect one_row{
        0.0, 1330.0, 3840.0, 1370.0};

    const auto row_plan = paint_policy::plan(
        one_row, stage, toolbar, header, rows, 40.0, 24U);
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

    const auto full_plan = paint_policy::plan(
        client, stage, toolbar, header, rows, 40.0, 24U);
    expect(
        full_plan.draw_stage && full_plan.draw_toolbar &&
            full_plan.draw_header && full_plan.draw_rows &&
            full_plan.first_visible_row_offset == 0U &&
            full_plan.visible_row_offset_end == 24U,
        "a complete invalidation still produces one coherent full frame");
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
    test_settled_effect_accumulator();
    test_async_delivery_recovery_mailbox();
    test_raster_animation_pacing();
    test_selection_burst_does_not_drop_input();
    test_navigation_animation_gate();
    test_twenty_steps_over_three_seconds();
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

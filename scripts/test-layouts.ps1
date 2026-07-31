[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string] $Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$workspace = [System.IO.Path]::GetFullPath(
    (Join-Path $PSScriptRoot '..')
)

$videoSource = Join-Path $workspace `
    'src\foo_library_visualizer\background_media.cpp'
$videoHeader = Join-Path $workspace `
    'src\foo_library_visualizer\background_media.h'
$videoSourceText = Get-Content -LiteralPath $videoSource -Raw
$videoHeaderText = Get-Content -LiteralPath $videoHeader -Raw
if ($videoSourceText -match
        'WaitForSingleObject\s*\([^;]{0,180}\bINFINITE\b' -or
    $videoSourceText -match 'worker_\s*\.\s*(join|detach)\s*\(' -or
    $videoHeaderText -match 'std::thread\s+worker_') {
    throw 'Video teardown must never wait for, join, or detach a panel-owned worker.'
}
if ($videoSourceText -match 'fb2k::splitTask\s*\(' -or
    $videoSourceText -notmatch 'k_max_live_video_sessions\s*=\s*2' -or
    $videoSourceText -notmatch 'k_video_frame_pool_slots\s*=\s*3U' -or
    $videoSourceText -notmatch 'slot\.use_count\(\)\s*==\s*1U' -or
    $videoSourceText -notmatch 'frame_pool_exhaustion_drops' -or
    $videoSourceText -notmatch 'k_state_retirement_poll_ms\s*=\s*500U' -or
    $videoSourceText -notmatch 'k_pending_video_admission_timeout' -or
    $videoSourceText -notmatch 'k_max_pending_video_sessions\s*=\s*8U' -or
    $videoSourceText -notmatch 'expire_pending_sessions\(' -or
    $videoSourceText -notmatch 'run_pending_admission_deadline_self_test\(\)\s*noexcept' -or
    $videoSourceText -notmatch 'run_frame_pool_self_test\(\)\s*noexcept' -or
    $videoSourceText -notmatch 'GET_MODULE_HANDLE_EX_FLAG_PIN' -or
    $videoSourceText -notmatch 'std::thread\s*\(' -or
    $videoSourceText -notmatch 'k_video_open_timeout' -or
    $videoSourceText -notmatch 'k_video_sample_timeout' -or
    $videoSourceText -notmatch 'k_video_cancel_grace' -or
    $videoSourceText -notmatch 'quarantine_required') {
    throw 'Production video decode must use the process-pinned, two-slot raw decoder with bounded deadlines.'
}
if ($videoSourceText -match
    '(?s)control_changed\.wait\s*\([^;]{0,360}(open_ready|sample_ready|flush_complete)') {
    throw 'Media Foundation callback completion waits must use bounded deadlines.'
}
$videoDraw = [regex]::Match(
    $videoSourceText,
    '(?s)void LoopingVideoBackground::draw\s*\(.*?' +
        'bool LoopingVideoBackground::wait_until_active')
if (-not $videoDraw.Success -or
    $videoDraw.Value -match 'Gdiplus::Bitmap\s+\w+\s*\(') {
    throw 'Video paint must use a worker-prepared bitmap without constructing one in draw().'
}

$panelSource = Join-Path $workspace `
    'src\foo_library_visualizer\library_visualizer_panel.cpp'
$pacingPolicy = Join-Path $workspace `
    'src\shared\raster_animation_pacing_policy.h'
$menuPolicy = Join-Path $workspace `
    'src\shared\library_menu_policy.h'
$interactionPolicy = Join-Path $workspace `
    'src\shared\library_interaction_performance_policy.h'
$frameStylePolicy = Join-Path $workspace `
    'src\shared\artwork_frame_style.h'
$albumBackdropPolicy = Join-Path $workspace `
    'src\shared\album_art_backdrop_policy.h'
$projectionModel = Join-Path $workspace `
    'src\shared\library_projection_model.h'
$selectionHandoffPolicy = Join-Path $workspace `
    'src\shared\selection_handoff_policy.h'
$runtimeModel = Join-Path $workspace `
    'src\foo_library_visualizer\library_runtime_model.cpp'
$runtimePolicy = Join-Path $workspace `
    'src\shared\library_runtime_policy.h'
$gpuArtworkFrameIndex = Join-Path $workspace `
    'src\shared\gpu_artwork_frame_index.h'
$panelSourceText = Get-Content -LiteralPath $panelSource -Raw
$pacingPolicyText = Get-Content -LiteralPath $pacingPolicy -Raw
$menuPolicyText = Get-Content -LiteralPath $menuPolicy -Raw
$interactionPolicyText =
    Get-Content -LiteralPath $interactionPolicy -Raw
$frameStylePolicyText =
    Get-Content -LiteralPath $frameStylePolicy -Raw
$albumBackdropPolicyText =
    Get-Content -LiteralPath $albumBackdropPolicy -Raw
$projectionModelText =
    Get-Content -LiteralPath $projectionModel -Raw
$selectionHandoffPolicyText =
    Get-Content -LiteralPath $selectionHandoffPolicy -Raw
$runtimeModelText =
    Get-Content -LiteralPath $runtimeModel -Raw
$runtimePolicyText =
    Get-Content -LiteralPath $runtimePolicy -Raw
$gpuArtworkFrameIndexText =
    Get-Content -LiteralPath $gpuArtworkFrameIndex -Raw
$configurationSetterBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+set_configuration\s*\(.*?' +
        '(?=\r?\n    ui_element_config::ptr get_configuration)')
$configurationNoOpBody = [regex]::Match(
    $configurationSetterBody.Value,
    '(?s)Effect::none\s*\)\s*\{.*?return\s*;.*?\}')
$configurationOpacityBody = [regex]::Match(
    $configurationSetterBody.Value,
    '(?s)Effect::\s*composition_only\s*\)\s*\{.*?' +
        '(?=\r?\n\s*if\s*\(\s*effect\s*==.*?' +
        'album_art_prepare_only)')
$configurationBlurBody = [regex]::Match(
    $configurationSetterBody.Value,
    '(?s)Effect::\s*album_art_prepare_only\s*\)\s*\{.*?' +
        '(?=\r?\n\s*console_diagnostics_policy_\.reset)')
$backdropPresentableBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+album_art_backdrop_presentable\s*\(\s*\).*?' +
        '(?=\r?\n    void\s+queue_selected_album_art_backdrop)')
$forbiddenCheapConfigurationWork =
    'load_configured_background|apply_artwork_budget|' +
    'request_current_projection_rebuild|request_artwork_row|' +
    'schedule_artwork|update_animation_timer'
if (-not $configurationSetterBody.Success -or
    -not $configurationNoOpBody.Success -or
    -not $configurationOpacityBody.Success -or
    -not $configurationBlurBody.Success -or
    -not $backdropPresentableBody.Success -or
    $configurationSetterBody.Value -notmatch
        'configuration_effect_policy::classify' -or
    $configurationOpacityBody.Value -notmatch
        'apply_menu_effects\s*\(\s*menu_policy::stage_only\s*\)' -or
    $configurationOpacityBody.Value -match
        $forbiddenCheapConfigurationWork -or
    $configurationBlurBody.Value -notmatch
        'queue_selected_album_art_backdrop\s*\(\s*layout\s*,\s*false\s*\)' -or
    $configurationBlurBody.Value -notmatch
        'album_art_backdrop_runtime_\.cancel\s*\(\s*\)' -or
    $configurationBlurBody.Value -notmatch
        'safe_invalidate_rect\s*\(\s*layout\.stage\s*\)' -or
    $configurationBlurBody.Value -match
        $forbiddenCheapConfigurationWork -or
    $backdropPresentableBody.Value -notmatch
        'album_backdrop::presentable\s*\(' -or
    $backdropPresentableBody.Value -notmatch
        'album_art_backdrop_request_identity_' -or
    $backdropPresentableBody.Value -notmatch
        'album_art_backdrop_refresh_deferred_' -or
    $albumBackdropPolicyText -notmatch
        'enum\s+class\s+ReplacementState' -or
    $albumBackdropPolicyText -notmatch
        'same_authority\s*\(' -or
    ([regex]::Matches(
        $panelSourceText,
        'album_art_backdrop_presentable\s*\(\s*\)').Count -lt 4)) {
    throw 'Live configuration must no-op when identical, compose only for opacity, and re-prepare blur only from the accepted render-class-0 owner while retaining a pending/deferred same-owner derivative without host-art, stale-owner paint, media, budget, projection, or timer work.'
}
$runtimeBuildBody = [regex]::Match(
    $runtimeModelText,
    '(?s)std::shared_ptr<const RuntimeLibrary>\s+' +
        'build_runtime_library\s*\(.*?\n\}')
if (-not $runtimeBuildBody.Success -or
    $runtimeBuildBody.Value -notmatch
        'metadb_v2::get\s*\(\s*\)' -or
    $runtimeBuildBody.Value -notmatch
        'queryMulti_\s*\(' -or
    $runtimeBuildBody.Value -notmatch
        'MetadataBatchCoverage' -or
    $runtimeBuildBody.Value -notmatch
        'metadata_query_batch\s*\(' -or
    $runtimeBuildBody.Value -notmatch
        'visit_complete_batch_in_source_order\s*\(' -or
    $runtimeBuildBody.Value -notmatch
        '\.complete\s*\(\s*\)' -or
    $runtimePolicyText -notmatch
        'metadata_query_batch_size\s*=\s*4096U' -or
    $runtimeBuildBody.Value -match
        '(get_info_ref|get_full_info_ref)\s*\(') {
    throw 'Runtime ingestion must use complete 4,096-handle metadb_v2 windows with source-order consumption and must never publish per-handle dummy cache records or perform file-by-file metadata I/O.'
}
$installerText = Get-Content -LiteralPath (
    Join-Path $workspace 'scripts\install-for-testing.ps1') -Raw
if ($installerText -notmatch
        'user-components-x64' -or
    $installerText -notmatch
        '\$destination\s*=\s*Join-Path\s+\$componentRoot' -or
    $installerText -match
        '\$destination\s*=\s*Join-Path\s+\$nestedX64' -or
    $installerText -notmatch
        'Get-Process\s+-Name\s+''foobar2000''' -or
    $installerText -notmatch
        'Get-FileHash') {
    throw 'The standalone test installer must flatten the DLL into the active x64 component root, refuse a running host, and verify its hash.'
}
if ($panelSourceText -notmatch 'current_bitmap_revision\(\)' -or
    $panelSourceText -notmatch 'video_pool_exhaustion_drops=') {
    throw 'Pooled video content revisions and bounded Console telemetry regressed.'
}
if ($pacingPolicyText -notmatch
        'presentation_interval_ms\s*=' -or
    $pacingPolicyText -notmatch
        'maximum_presentation_rate_hz\s*=\s*30U' -or
    $pacingPolicyText -notmatch
        'lateness\s*/\s*state\.cycle_duration_ms' -or
    $panelSourceText -notmatch
        'raster_pacing::timer_interval\s*\(' -or
    $panelSourceText -notmatch
        'raster_pacing::tick\s*\(' -or
    $panelSourceText -notmatch
        'background_media_\.advance_by\s*\(' -or
    $panelSourceText -notmatch
        'raster_pacing::reset\s*\(raster_animation_cadence_\)' -or
    $panelSourceText -notmatch
        'animation_timer_interval_ms_') {
    throw 'Timer-driven GIF/WIC media must cap presentation at 30 Hz, preserve source time with whole-cycle skipping, upload only the final due frame, reset lifecycle phase, and rearm dynamically.'
}
$selectionBody = [regex]::Match(
    $panelSourceText,
    '(?s)void select_row\s*\(.*?\n    void move_selection\s*\(')
if (-not $selectionBody.Success -or
    $selectionBody.Value -match
        'invalidate_navigation_transition|safe_invalidate' -or
    $selectionBody.Value -notmatch
        'schedule_interaction_commit\s*\(' -or
    $selectionBody.Value -notmatch
        'schedule_navigation_settled_commit\s*\(' -or
    $selectionBody.Value -notmatch
        'render_state_\.transitioning' -or
    $panelSourceText -notmatch
        'k_navigation_settle_ms\s*=\s*interaction::navigation_settle_ms' -or
    $panelSourceText -notmatch
        'k_selection_handoff_ms\s*=\s*interaction::selection_handoff_interval_ms') {
    throw 'Navigation must mutate locally, snap active transitions, and split frame repaint, fixed host handoff, and settled heavy work.'
}
$settledBody = [regex]::Match(
    $panelSourceText,
    '(?s)void apply_settled_navigation_batch\s*\(.*?' +
        '(?=\n    void apply_selection_handoff_batch\s*\()')
$handoffBody = [regex]::Match(
    $panelSourceText,
    '(?s)void apply_selection_handoff_batch\s*\(.*?' +
        '(?=\n    void schedule_interaction_commit\s*\()')
$scheduleSettledBody = [regex]::Match(
    $panelSourceText,
    '(?s)void schedule_navigation_settled_commit\s*\(.*?' +
        '(?=\n    bool in_layout_edit_mode\s*\()')
$frameBatchBody = [regex]::Match(
    $panelSourceText,
    '(?s)void apply_interaction_batch\s*\(.*?' +
        'void apply_settled_navigation_batch\s*\(')
$publishBody = [regex]::Match(
    $panelSourceText,
    '(?s)void publish_selected_album\s*\(.*?' +
        'bool play_selected_album\s*\(')
if (-not $settledBody.Success -or
    $settledBody.Value -notmatch 'update_artwork_requests\s*\(' -or
    $settledBody.Value -match 'publish_selected_album\s*\(' -or
    -not $handoffBody.Success -or
    $handoffBody.Value -notmatch 'publish_selected_album\s*\(' -or
    $handoffBody.Value -match
        'update_artwork_requests|recompute_selected_palette' -or
    -not $scheduleSettledBody.Success -or
    $scheduleSettledBody.Value -notmatch
        'pending_selection_handoff_effects_\.note\s*\(' -or
    $scheduleSettledBody.Value -notmatch
        'k_selection_handoff_timer' -or
    $scheduleSettledBody.Value -notmatch
        'without_effect\s*\(' -or
    -not $frameBatchBody.Success -or
    $frameBatchBody.Value -match 'publish_selected_album\s*\(' -or
    -not $publishBody.Success -or
    $publishBody.Value -notmatch
        'make_album_selection_plan\s*\(' -or
    $publishBody.Value -notmatch
        'runtime->tracks\s*\[' -or
    $publishBody.Value -match
        'add_item\s*\(\s*runtime->representative\s*\)' -or
    $selectionHandoffPolicyText -notmatch
        'max_published_album_tracks\s*=\s*256U' -or
    $runtimeModelText -notmatch
        'max_release_tracks\s*=\s*256U') {
    throw 'Navigation must publish the complete bounded RuntimeAlbum track list only on the fixed handoff boundary while palette/artwork remain trailing-settled.'
}
$paintBody = [regex]::Match(
    $panelSourceText,
    '(?s)void on_paint\s*\(.*?void on_size\s*\(')
if (-not $paintBody.Success -or
    $paintBody.Value -match 'make_unique<Gdiplus::Bitmap>') {
    throw 'WM_PAINT must not allocate the retained panel surface.'
}
if ($panelSourceText -notmatch 'void prepare_back_buffer\s*\(') {
    throw 'The retained panel surface must be prepared outside WM_PAINT.'
}
$sizeBody = [regex]::Match(
    $panelSourceText,
    '(?s)void on_size\s*\(.*?void on_show_window\s*\(')
if (-not $sizeBody.Success -or
    $sizeBody.Value -match 'prepare_back_buffer\s*\(' -or
    $panelSourceText -notmatch 'k_back_buffer_resize_timer' -or
    $panelSourceText -notmatch
        'consume_background_notification\s*\(') {
    throw 'Resize must debounce surface allocation and paint must consume failed-PostMessage media notifications.'
}
$scheduleLibraryBody = [regex]::Match(
    $panelSourceText,
    '(?s)void schedule_library_rebuild\s*\(.*?' +
        'void begin_library_rebuild\s*\(')
$scheduleStartupLibraryBody = [regex]::Match(
    $panelSourceText,
    '(?s)void schedule_startup_library_rebuild\s*\(.*?' +
        'void schedule_library_rebuild\s*\(')
$cancelLibraryTimersBody = [regex]::Match(
    $panelSourceText,
    '(?s)void cancel_library_rebuild_timers\s*\(.*?' +
        'void defer_library_rebuild\s*\(')
$beginLibraryBody = [regex]::Match(
    $panelSourceText,
    '(?s)void begin_library_rebuild\s*\(.*?' +
        'static void retire_library_state\s*\(')
$requestProjectionBody = [regex]::Match(
    $panelSourceText,
    '(?s)void request_projection_rebuild\s*\(.*?' +
        'void begin_projection_rebuild\s*\(')
$beginProjectionBody = [regex]::Match(
    $panelSourceText,
    '(?s)void begin_projection_rebuild\s*\(.*?' +
        'void commit_projection_bundle\s*\(')
$showWindowBody = [regex]::Match(
    $panelSourceText,
    '(?s)void on_show_window\s*\(.*?' +
        'LRESULT on_dpi_changed\s*\(')
$createBody = [regex]::Match(
    $panelSourceText,
    '(?s)int on_create\s*\(.*?' +
        'void on_destroy\s*\(')
$libraryInitializedBody = [regex]::Match(
    $panelSourceText,
    '(?s)void on_library_initialized\s*\(\)\s*noexcept\s*override\s*\{.*?' +
        '(?=\r?\n    void on_playback_new_track\s*\()')
$timerBody = [regex]::Match(
    $panelSourceText,
    '(?s)void on_timer\s*\(.*?' +
        'BOOL on_mouse_wheel\s*\(')
if (-not $scheduleLibraryBody.Success -or
    -not $scheduleStartupLibraryBody.Success -or
    -not $cancelLibraryTimersBody.Success -or
    -not $beginLibraryBody.Success -or
    -not $requestProjectionBody.Success -or
    -not $beginProjectionBody.Success -or
    -not $showWindowBody.Success -or
    -not $createBody.Success -or
    -not $libraryInitializedBody.Success -or
    -not $timerBody.Success -or
    $panelSourceText -notmatch
        'k_library_debounce_ms\s*=\s*280U' -or
    $panelSourceText -notmatch
        'k_library_startup_debounce_ms\s*=\s*1100U' -or
    $createBody.Value -notmatch
        'schedule_startup_library_rebuild\s*\(\s*\)' -or
    $createBody.Value -match
        'schedule_library_rebuild\s*\(' -or
    $createBody.Value -match
        'begin_library_rebuild\s*\(' -or
    $libraryInitializedBody.Value -notmatch
        'schedule_startup_library_rebuild\s*\(\s*\)' -or
    $libraryInitializedBody.Value -match
        'schedule_library_rebuild\s*\(' -or
    $scheduleStartupLibraryBody.Value -notmatch
        'k_library_startup_debounce_timer' -or
    $scheduleStartupLibraryBody.Value -notmatch
        'LibraryRebuildCause::startup' -or
    $scheduleStartupLibraryBody.Value -notmatch
        'admission\.delay_ms' -or
    $scheduleStartupLibraryBody.Value -notmatch
        'library_debounce_armed_\s*\|\|\s*' +
        'library_startup_debounce_armed_\s*\)\s*\{\s*return' -or
    $cancelLibraryTimersBody.Value -notmatch
        'KillTimer\s*\(\s*k_library_debounce_timer\s*\)' -or
    $cancelLibraryTimersBody.Value -notmatch
        'KillTimer\s*\(\s*k_library_startup_debounce_timer\s*\)' -or
    $scheduleLibraryBody.Value -notmatch
        'k_library_debounce_timer' -or
    $scheduleLibraryBody.Value -notmatch
        'LibraryRebuildCause::mutation' -or
    $scheduleLibraryBody.Value -notmatch
        'admission\.delay_ms' -or
    $scheduleLibraryBody.Value -notmatch
        'cancel_library_rebuild_timers\s*\(' -or
    $scheduleLibraryBody.Value -notmatch
        'defer_library_rebuild\s*\(\s*true\s*\)' -or
    $panelSourceText -notmatch
        'library_manager_v6::get\(\)->is_initialized\(\)' -or
    $beginLibraryBody.Value -notmatch
        'media_library_initialized\s*\(\s*\)' -or
    $interactionPolicyText -notmatch
        'LibraryRebuildAdmission::wait_for_initialization' -or
    $interactionPolicyText -notmatch
        '(?s)if\s*\(\s*!library_initialized\s*\)\s*\{\s*return\s*\{\s*\}' -or
    $timerBody.Value -notmatch
        'k_library_startup_debounce_timer' -or
    $timerBody.Value -notmatch
        'begin_library_rebuild\s*\(\s*true\s*\)' -or
    $scheduleLibraryBody.Value -notmatch
        '!panel_is_visible\s*\(\s*\)' -or
    $beginLibraryBody.Value -notmatch
        '!panel_is_visible\s*\(\s*\)' -or
    $requestProjectionBody.Value -notmatch
        'panel_is_visible\s*\(\s*\)' -or
    $beginProjectionBody.Value -notmatch
        '!panel_is_visible\s*\(\s*\)' -or
    $panelSourceText -notmatch
        'bool library_rebuild_deferred_' -or
    $panelSourceText -notmatch
        'bool library_startup_rebuild_deferred_' -or
    $panelSourceText -notmatch
        'bool library_startup_debounce_armed_' -or
    $panelSourceText -notmatch
        'bool projection_rebuild_deferred_' -or
    $panelSourceText -notmatch
        'bool artwork_refresh_deferred_' -or
    $showWindowBody.Value -notmatch
        'cancel_library_worker\s*\(' -or
    $showWindowBody.Value -notmatch
        'schedule_startup_library_rebuild\s*\(' -or
    $showWindowBody.Value -notmatch
        'cancel_projection_worker\s*\(' -or
    $showWindowBody.Value -notmatch
        'schedule_artwork_request_update\s*\(') {
    throw 'Hidden panels must cancel/defer large library, projection, and artwork work and perform one latest-state catch-up when shown.'
}
if ($projectionModelText -notmatch
        'struct FullProjectionState final' -or
    $projectionModelText -notmatch
        'std::shared_ptr<const FullProjectionState> full_state' -or
    $projectionModelText -notmatch
        'build_full_projection_state\s*\(' -or
    $projectionModelText -notmatch
        'build_projection_bundle\s*\(\s*' +
        'std::shared_ptr<const FullProjectionState>' -or
    $requestProjectionBody.Value -notmatch
        'can_publish_cached_full' -or
    $requestProjectionBody.Value -notmatch
        'build_projection_bundle\s*\(\s*cached_full' -or
    $beginProjectionBody.Value -notmatch
        'reusable_full_state' -or
    $beginProjectionBody.Value -notmatch
        '(?s)if\s*\(\s*!full_state\s*\).*?' +
        'build_full_projection_state') {
    throw 'Cold start must defer UI-thread enumeration, while searches reuse one immutable full projection and empty search publishes it without a library scan.'
}
if ($panelSourceText -match 'background_media_\.load\s*\(' -or
    $panelSourceText -match 'probe_background_media_file\s*\(' -or
    $panelSourceText -notmatch
        'BackgroundRasterCache::prepare_file\s*\(' -or
    $panelSourceText -notmatch
        'k_max_background_prepare_sessions\s*=\s*2' -or
    $panelSourceText -notmatch
        'requested_background_generation_' -or
    $panelSourceText -notmatch
        'background_replacement_') {
    throw 'Background selection must use the bounded preparation lane and generation-safe candidate publication.'
}
if ($videoSourceText -match
    'probe_media_foundation_video_capability\s*\(') {
    throw 'Unknown media must not run a synchronous Media Foundation capability probe.'
}
if ($panelSourceText -match 'GdiplusShutdown\s*\(' -or
    $panelSourceText -notmatch 'GdiplusScope::Once\s*\(') {
    throw 'GDI+ must use the SDK process-lifetime initializer so host-managed media tasks cannot outlive it.'
}
$diagnosticsPolicy = Join-Path $workspace `
    'src\shared\console_diagnostics_policy.h'
$configurationHeader = Join-Path $workspace `
    'src\shared\library_configuration.h'
$diagnosticsPolicyText =
    Get-Content -LiteralPath $diagnosticsPolicy -Raw
$configurationHeaderText =
    Get-Content -LiteralPath $configurationHeader -Raw
if ($configurationHeaderText -notmatch
        'bool\s+console_diagnostics\s*=\s*false' -or
    $panelSourceText -notmatch 'L"Console diagnostics"' -or
    $panelSourceText -notmatch
        'L"Log current snapshot to Console"' -or
    $diagnosticsPolicyText -notmatch
        'static constexpr std::uint32_t burst\s*=\s*4U' -or
    $diagnosticsPolicyText -notmatch
        'refill_ms\s*=\s*5000U' -or
    $diagnosticsPolicyText -notmatch
        'duplicate_window_ms\s*=\s*10000U' -or
    $diagnosticsPolicyText -notmatch
        'renderer_backend' -or
    $panelSourceText -notmatch
        'diagnostics::Event::renderer_backend' -or
    $paintBody.Value -match 'log_console_' -or
    $panelSourceText -match
        '(std::ofstream|fopen\s*\(|CreateFile[AW]\s*\()') {
    throw 'Console diagnostics must remain default-off, fixed-memory, rate-limited, paint-free, and in-memory only.'
}
$contextMenuBody = [regex]::Match(
    $panelSourceText,
    '(?s)void on_context_menu\s*\(.*?(?=\r?\nprotected:)')
$nativeActionsBody = [regex]::Match(
    $panelSourceText,
    '(?s)void show_native_context_actions\s*\(.*?' +
        '(?=\r?\n    ArtworkCacheRuntime::Key artwork_key_for_row\s*\()')
$projectionCommitBody = [regex]::Match(
    $panelSourceText,
    '(?s)void commit_projection_bundle\s*\(.*?' +
        '(?=\r?\n    std::size_t runtime_index_for_track\s*\()')
$playCase = [regex]::Match(
    $contextMenuBody.Value,
    '(?s)case Command::play:.*?(?=case Command::enqueue:)')
$enqueueCase = [regex]::Match(
    $contextMenuBody.Value,
    '(?s)case Command::enqueue:.*?(?=case Command::spotlight:)')
$sortCases = [regex]::Match(
    $contextMenuBody.Value,
    '(?s)case Command::sort_ascending:.*?' +
        '(?=case Command::follow_selection:)')
$wrapCase = [regex]::Match(
    $contextMenuBody.Value,
    '(?s)case Command::wrap:.*?' +
        '(?=case Command::background_album:)')
$rebuildCase = [regex]::Match(
    $contextMenuBody.Value,
    '(?s)case Command::rebuild:.*?(?=case Command::reset:)')
$viewModeBody = [regex]::Match(
    $panelSourceText,
    '(?s)void set_view_mode\s*\(.*?' +
        '(?=\r?\n    void on_context_menu\s*\()')
$chooseBackgroundBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool choose_background_media\s*\(.*?' +
        '(?=\r?\n    bool activate_configured_background\s*\()')
$forbiddenStateOnlyWork =
    'view_generation_|schedule_artwork|safe_invalidate|' +
    'update_animation_timer|apply_menu_effects'
if (-not $contextMenuBody.Success -or
    -not $nativeActionsBody.Success -or
    -not $projectionCommitBody.Success -or
    -not $playCase.Success -or
    -not $enqueueCase.Success -or
    -not $sortCases.Success -or
    -not $wrapCase.Success -or
    -not $rebuildCase.Success -or
    -not $viewModeBody.Success -or
    -not $chooseBackgroundBody.Success -or
    $menuPolicyText -notmatch 'enum class Command' -or
    $menuPolicyText -notmatch 'std::array<TopologyItem,\s*34>' -or
    $menuPolicyText -notmatch 'fixed_commands_are_unique' -or
    $menuPolicyText -notmatch 'command_ranges_are_disjoint' -or
    $menuPolicyText -notmatch 'struct Effects' -or
    $menuPolicyText -notmatch 'full_layout_and_artwork' -or
    $contextMenuBody.Value -notmatch 'CheckMenuRadioItem\s*\(' -or
    $contextMenuBody.Value -notmatch 'L"Ascending"' -or
    $contextMenuBody.Value -notmatch 'L"Descending"' -or
    $panelSourceText -notmatch 'return L"Folder Structure"' -or
    $contextMenuBody.Value -notmatch
        'L"Add selected track to playback queue"' -or
    $contextMenuBody.Value -notmatch
        '(?s)AppendMenu\s*\(\s*menu,\s*' +
        'context_target_available\s*\?\s*MF_STRING\s*:\s*MF_GRAYED,\s*' +
        'command_id\s*\(\s*Command::enqueue\s*\).*?' +
        'L"Add selected track to playback queue".*?' +
        'L"Add selected album to playback queue"\s*\).*?' +
        'AppendMenu\s*\(\s*menu,\s*MF_SEPARATOR.*?' +
        'AppendMenu\s*\(\s*media_menu,\s*' +
        'context_target_available\s*\?\s*MF_STRING\s*:\s*MF_GRAYED,\s*' +
        'command_id\s*\(\s*Command::play\s*\)' -or
    $contextMenuBody.Value -match
        '(?s)AppendMenu\s*\(\s*media_menu,.*?' +
        'command_id\s*\(\s*Command::enqueue\s*\)' -or
    $contextMenuBody.Value -notmatch
        'L"More foobar2000 actions\.\.\."' -or
    $contextMenuBody.Value -notmatch
        '(?s)AppendMenu\s*\(\s*browse_menu,.*?' +
        'command_id\s*\(\s*Command::clear_search\s*\),\s*' +
        'L"Clear current search"' -or
    $contextMenuBody.Value -match 'enum\s*:\s*UINT' -or
    $contextMenuBody.Value -match
        'command_sort_direction|Queue selected track next|' +
        'command_background_reduced_motion' -or
    $contextMenuBody.Value -match
        '(?s)default:\s*return;\s*\}\s*' +
        'configuration_\.normalize\s*\(\s*\)' -or
    $contextMenuBody.Value -match
        'contextmenu_manager::g_create|init_context_ex|' +
        'win32_build_menu' -or
    $contextMenuBody.Value -notmatch
        '(?s)capture_context_target\s*\(\s*context_track,\s*' +
        'context_target\s*\).*?TrackPopupMenu\s*\(' -or
    $contextMenuBody.Value -notmatch
        '(?s)if\s*\(\s*command\s*==\s*Command::native_actions\s*\)' +
        '.*?show_native_context_actions\s*\(\s*' +
        'context_target\.native_items,\s*point\s*\)' -or
    $nativeActionsBody.Value -match
        'capture_context_target|runtime_album_for_projection|' +
        'selected_row_|drilldown_state_' -or
    $nativeActionsBody.Value -notmatch 'contextmenu_manager::g_create' -or
    $nativeActionsBody.Value -notmatch 'init_context_ex' -or
    $nativeActionsBody.Value -notmatch 'win32_build_menu' -or
    $nativeActionsBody.Value -notmatch 'TrackPopupMenu\s*\(' -or
    $projectionCommitBody.Value -match
        'artwork_cache_\.cancel_all\s*\(\s*\)' -or
    $projectionCommitBody.Value -notmatch
        '(?s)view_generation_\s*=\s*' +
        'cache_policy::next_generation\s*\(\s*view_generation_\s*\)' +
        '.*?artwork_cache_\.advance_generation\s*\(' -or
    $playCase.Value -match $forbiddenStateOnlyWork -or
    $enqueueCase.Value -match $forbiddenStateOnlyWork -or
    $wrapCase.Value -match $forbiddenStateOnlyWork -or
    $sortCases.Value -notmatch
        'request_current_projection_rebuild\s*\(\s*true\s*\)' -or
    $sortCases.Value -match
        'view_generation_|schedule_artwork|safe_invalidate|' +
        'update_animation_timer|apply_menu_effects' -or
    $viewModeBody.Value -notmatch
        'request_current_projection_rebuild\s*\(\s*true\s*\)' -or
    $viewModeBody.Value -match
        'view_generation_|schedule_artwork|safe_invalidate|' +
        'update_animation_timer|apply_menu_effects' -or
    $contextMenuBody.Value -notmatch
        'custom_motion_available' -or
    $chooseBackgroundBody.Value -match
        'same_windows_path\s*\(' -or
    $chooseBackgroundBody.Value -notmatch
        'request_background_load\s*\(' -or
    $rebuildCase.Value -notmatch
        'schedule_library_rebuild\s*\(\s*false\s*\)' -or
    $rebuildCase.Value -match
        'schedule_library_rebuild\s*\(\s*true\s*\)') {
    throw 'Library Visualizer menus must remain grouped, radio-marked, exact-no-op, effect-specific, deferred for rebuilds, and lazy for foobar2000 native actions.'
}
$removedLegacyFiles = @(
    'component_common.cpp',
    'component_common.h',
    'album_library.cpp',
    'album_library.h',
    'album_data_policy.h',
    'album_identity_policy.h',
    'album_panel_model.h',
    'album_source_policy.h',
    'artwork_policy.h',
    'callback_lifetime_policy.h',
    'configuration_codec.h',
    'configuration_policy.h',
    'host_boundary.h',
    'image_policy.h',
    'layout_math.h',
    'numeric_policy.h',
    'palette_policy.h'
)
foreach ($file in $removedLegacyFiles) {
    if (Test-Path -LiteralPath (
            Join-Path $workspace ('src\shared\' + $file))) {
        throw "Obsolete isolated legacy source was reintroduced: $file"
    }
}
$snapshotBody = [regex]::Match(
    $panelSourceText,
    '(?s)void log_console_snapshot\s*\(\s*\)\s*noexcept\s*\{.*?' +
        'const char\* gpu_backend_state')
if (-not $snapshotBody.Success -or
    $snapshotBody.Value -notmatch
        'gpu_renderer_\.upload_statistics\s*\(\s*\)' -or
    $snapshotBody.Value -notmatch
        'gpu_renderer_\.cached_bitmap_count\s*\(\s*\)' -or
    $snapshotBody.Value -notmatch 'gpu_cache_count=' -or
    $snapshotBody.Value -notmatch 'gpu_bitmap_creates=' -or
    $snapshotBody.Value -notmatch 'gpu_bitmap_updates=' -or
    $snapshotBody.Value -notmatch 'gpu_uploaded_bytes=' -or
    $snapshotBody.Value -notmatch
        'gpu_uploads\.bitmap_creates' -or
    $snapshotBody.Value -notmatch
        'gpu_uploads\.bitmap_updates' -or
    $snapshotBody.Value -notmatch
        'gpu_uploads\.uploaded_bytes' -or
    $snapshotBody.Value -match
        'diagnostics::Event::renderer_backend|log_console_diagnostic') {
    throw 'The manual Console snapshot must report bounded GPU cache/allocation/update/upload counters without consuming the automatic renderer event.'
}

$gpuHeader = Join-Path $workspace 'src\shared\gpu_render_bridge.h'
$gpuSource = Join-Path $workspace 'src\shared\gpu_render_bridge.cpp'
$gpuSceneHeader = Join-Path $workspace 'src\shared\gpu_scene_resources.h'
$gpuSceneSource = Join-Path $workspace 'src\shared\gpu_scene_resources.cpp'
$componentProject = Join-Path $workspace `
    'src\foo_library_visualizer\foo_library_visualizer.vcxproj'
$gpuHeaderText = Get-Content -LiteralPath $gpuHeader -Raw
$gpuSourceText = Get-Content -LiteralPath $gpuSource -Raw
$gpuSceneHeaderText =
    Get-Content -LiteralPath $gpuSceneHeader -Raw
$gpuSceneSourceText =
    Get-Content -LiteralPath $gpuSceneSource -Raw
$componentProjectText =
    Get-Content -LiteralPath $componentProject -Raw
if ($gpuSourceText -notmatch
        'D2D1_RENDER_TARGET_TYPE_HARDWARE' -or
    $gpuSourceText -notmatch
        'D2D1_RENDER_TARGET_TYPE_SOFTWARE' -or
    $gpuSourceText -notmatch 'CopyFromMemory\s*\(' -or
    $gpuSourceText -notmatch
        'D2D1_PRESENT_OPTIONS_RETAIN_CONTENTS' -or
    $gpuSourceText -notmatch
        'D2D1_PRESENT_OPTIONS_IMMEDIATELY' -or
    $gpuSourceText -match
        'D2D1_PRESENT_OPTIONS_NONE' -or
    $gpuHeaderText -notmatch
        'SAMUEL_GPU_RENDER_BRIDGE_TESTING' -or
    $gpuHeaderText -notmatch
        'fail_next_bitmap_creation_for_test' -or
    $gpuHeaderText -notmatch
        'fail_next_bitmap_upload_for_test' -or
    $gpuHeaderText -notmatch
        'kMaxCachedBitmapBytes' -or
    $gpuHeaderText -notmatch
        'kMaxCachedBitmaps' -or
    $gpuHeaderText -notmatch
        'class GpuFrameWorkingSet' -or
    $gpuHeaderText -notmatch
        'prepare_frame_resources' -or
    $gpuHeaderText -notmatch
        'prepare_bitmap' -or
    $gpuHeaderText -notmatch
        'target_generation\s*\(\s*\)' -or
    $gpuSourceText -notmatch
        '(?s)if\s*\(\s*FAILED\(result\)\s*\)\s*\{\s*discard_device_resources' -or
    $gpuSourceText -notmatch
        '(?s)if\s*\(\s*FAILED\(copied\)\s*\)\s*\{\s*discard_device_resources' -or
    $gpuSourceText -notmatch
        '(?s)if\s*\(\s*FAILED\(created\).*?\)\s*\{\s*discard_device_resources' -or
    $gpuSourceText -match '\bGetDC\s*\(' -or
    $gpuHeaderText -match '\bGetDC\s*\(') {
    throw 'The partial-draw GPU bridge must retain HWND contents, recover the complete target domain on upload failures, remain bounded, and stay free of GDI interop.'
}
if ($gpuSceneHeaderText -notmatch
        'class GpuSceneResources' -or
    $gpuSceneHeaderText -notmatch
        'max_text_formats\s*=\s*32U' -or
    $gpuSceneSourceText -notmatch
        'DWriteCreateFactory\s*\(' -or
    $gpuSceneSourceText -notmatch
        'CreateSolidColorBrush\s*\(' -or
    $gpuSceneSourceText -notmatch
        'DrawText\s*\(' -or
    $componentProjectText -notmatch 'dwrite\.lib' -or
    $componentProjectText -notmatch
        'gpu_scene_resources\.cpp' -or
    $panelSourceText -match
        'gpu_scene_layer_|render_gpu_scene_layer\s*\(' -or
    $panelSourceText -notmatch
        'draw_gpu_native_scene\s*\(' -or
    $panelSourceText -notmatch
        'collect_gpu_stage_artwork\s*\(' -or
    $panelSourceText -notmatch
        'collect_gpu_row_artwork\s*\(') {
    throw 'Production stage, rows, toolbar, and text must render as native Direct2D/DirectWrite commands with a bounded target-domain cache and no uploaded CPU scene layer.'
}
if ($frameStylePolicyText -notmatch 'struct Metrics final' -or
    $panelSourceText -notmatch
        'frame_style::metrics\s*\(' -or
    $panelSourceText -notmatch
        'CpuArtworkFrameResources' -or
    $panelSourceText -notmatch
        'metrics\.glow_width' -or
    $panelSourceText -notmatch
        'metrics\.highlight_width' -or
    $panelSourceText -notmatch
        'gpu_scene_resources_\.draw_line\s*\(') {
    throw 'Album covers must use one size/DPI-bounded layered palette frame through retained native Direct2D and cached GDI+ resources.'
}
$tryGpuBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool try_gpu_paint\s*\(.*?' +
        'bool prepare_gpu_frame_resources\s*\(')
$prepareGpuBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool prepare_gpu_frame_resources\s*\(.*?' +
        'static void retire_back_buffer\s*\(')
$addGpuArtworkBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool add_gpu_artwork\s*\(.*?' +
        'bool collect_gpu_stage_artwork\s*\(')
$gpuArtworkLookupBody = [regex]::Match(
    $panelSourceText,
    '(?s)const GpuArtworkFrameEntry\* gpu_artwork\s*\(.*?' +
        'bool gpu_draw_image_contained\s*\(')
$gpuDrawBody = [regex]::Match(
    $gpuSourceText,
    '(?s)bool GpuRenderBridge::draw_bitmap_region\s*\(.*?' +
        'const wchar_t\* GpuRenderBridge::backend_name')
if (-not $tryGpuBody.Success -or
    -not $prepareGpuBody.Success -or
    -not $addGpuArtworkBody.Success -or
    -not $gpuArtworkLookupBody.Success -or
    -not $gpuDrawBody.Success -or
    $tryGpuBody.Value.IndexOf('prepare_gpu_frame_resources(') -ge
        $tryGpuBody.Value.IndexOf('begin_frame(') -or
    $prepareGpuBody.Value -notmatch
        'prepare_frame_resources\s*\(' -or
    $prepareGpuBody.Value -notmatch
        'prepare_bitmap\s*\(' -or
    $prepareGpuBody.Value -match
        'for\s*\(\s*std::size_t\s+previous' -or
    $addGpuArtworkBody.Value -match
        'std::find_if\s*\(' -or
    $gpuArtworkLookupBody.Value -match
        'std::find_if\s*\(' -or
    $addGpuArtworkBody.Value -notmatch
        'gpu_artwork_frame_index_\.insert\s*\(' -or
    $gpuArtworkLookupBody.Value -notmatch
        'gpu_artwork_frame_index_\.find_row_class\s*\(' -or
    $gpuArtworkFrameIndexText -notmatch
        'std::array<RowSlot,\s*table_capacity>' -or
    $gpuArtworkFrameIndexText -notmatch
        'std::array<BitmapSlot,\s*table_capacity>' -or
    $gpuArtworkFrameIndexText -notmatch
        'std::array<RevisionSlot,\s*table_capacity>' -or
    $gpuArtworkFrameIndexText -notmatch
        'MaxEntries\s*\*\s*2U' -or
    $gpuDrawBody.Value -match
        '(?<!prepared_)bitmap_for\s*\(' -or
    $panelSourceText -notmatch
        'legacy_back_buffer_needed_' -or
    $panelSourceText -notmatch
        'request_legacy_back_buffer\s*\(') {
    throw 'Frame resources must be admitted before BeginDraw through fixed-storage row/class and bitmap/revision indexes, draw must be upload-free, and the legacy CPU buffer must remain lazy.'
}
if ($panelSourceText -notmatch 'bool try_gpu_paint\s*\(' -or
    $panelSourceText -notmatch
        'void safe_invalidate_media_rect\s*\(' -or
    $panelSourceText -notmatch
        'draw_bitmap_aspect_fill\s*\(' -or
    $paintBody.Value -notmatch 'try_gpu_paint\s*\(' -or
    $panelSourceText -notmatch
        'renderer=' -or
    $panelSourceText -notmatch
        'GpuRenderBackend::hardware' -or
    $panelSourceText -notmatch
        'GpuRenderBackend::software_fallback') {
    throw 'Library paint must compose resident media and native scene commands on Direct2D, preserve CPU fallback, and report renderer state.'
}
if ($videoSourceText -match
        'MF_SOURCE_READER_DISABLE_DXVA\s*,\s*TRUE' -or
    $videoSourceText -notmatch
        'MF_SOURCE_READER_DISABLE_DXVA\s*,\s*FALSE') {
    throw 'Media Foundation DXVA must remain enabled; CPU decode remains the decoder fallback.'
}
Write-Host `
    'Verified: graphics/task lifetime is coherent; hardware-first paint consumes prepared surfaces; diagnostics are bounded and in-memory only.'

function Find-MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} `
        'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $path = & $vswhere -latest -products * `
            -requires Microsoft.Component.MSBuild `
            -find 'MSBuild\**\Bin\MSBuild.exe' |
            Select-Object -First 1
        if ($path) {
            return $path
        }
    }

    $known = @(
        (Join-Path ${env:ProgramFiles} `
            'Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe'),
        (Join-Path ${env:ProgramFiles(x86)} `
            'Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe')
    )
    foreach ($path in $known) {
        if (Test-Path -LiteralPath $path) {
            return $path
        }
    }
    throw 'MSBuild was not found. Install Visual Studio 2022 Build Tools.'
}

$suites = @(
    [pscustomobject]@{
        Name = 'Core model, configuration, and runtime policy'
        Project = 'layout_tests.vcxproj'
        Executable = 'layout_tests.exe'
    },
    [pscustomobject]@{
        Name = 'Artwork cache policy'
        Project = 'artwork_cache_policy_tests.vcxproj'
        Executable = 'artwork_cache_policy_tests.exe'
    },
    [pscustomobject]@{
        Name = 'Responsive live layout policy'
        Project = 'library_layout_policy_tests.vcxproj'
        Executable = 'library_layout_policy_tests.exe'
    },
    [pscustomobject]@{
        Name = 'Interaction pacing and filter restoration policy'
        Project = 'library_interaction_performance_policy_tests.vcxproj'
        Executable = 'library_interaction_performance_policy_tests.exe'
    },
    [pscustomobject]@{
        Name = 'GPU bridge smoke/reuse and performance profiles'
        Project = 'gpu_render_bridge_tests.vcxproj'
        Executable = 'gpu_render_bridge_tests.exe'
    }
)

$msbuild = Find-MSBuild
foreach ($suite in $suites) {
    $project = Join-Path $workspace ('tests\' + $suite.Project)
    $executable = Join-Path $workspace `
        ('build\x64\' + $Configuration + '\tests\' + $suite.Executable)

    Write-Host "Building: $($suite.Name)"
    & $msbuild $project /m /t:Build `
        /p:Configuration=$Configuration /p:Platform=x64 `
        /p:PlatformToolset=v143 /v:minimal
    if ($LASTEXITCODE -ne 0) {
        throw "$($suite.Name) build failed with exit code $LASTEXITCODE."
    }
    if (-not (Test-Path -LiteralPath $executable)) {
        throw "Test executable was not produced: $executable"
    }

    Write-Host "Running: $($suite.Name)"
    if ($suite.Executable -eq 'gpu_render_bridge_tests.exe') {
        $gpuOutput = @(& $executable 2>&1)
        $gpuExitCode = $LASTEXITCODE
        $gpuOutput | ForEach-Object { Write-Host $_ }
        if ($gpuExitCode -ne 0) {
            throw "$($suite.Name) failed with exit code $gpuExitCode."
        }
        $gpuOutputText = $gpuOutput -join "`n"
        foreach ($profile in @(
                'maximum-realistic',
                'lightweight-static',
                'human-burst')) {
            $escapedProfile = [regex]::Escape($profile)
            if ($gpuOutputText -notmatch (
                    '(?m)^perf_profile=' + $escapedProfile +
                    '\b.*\bstatus=pass\b')) {
                throw "GPU performance profile did not report a passing record: $profile"
            }
        }
        $maximumRecord = [regex]::Match(
            $gpuOutputText,
            '(?m)^perf_profile=maximum-realistic\b.*$')
        if (-not $maximumRecord.Success -or
            $maximumRecord.Value -notmatch
                '\bframe_budget_hz=120\b' -or
            $maximumRecord.Value -notmatch
                '\bmissed_frames=\d+\b' -or
            $maximumRecord.Value -notmatch
                '\bprepare_p50_ms=[0-9.]+' -or
            $maximumRecord.Value -notmatch
                '\bprepare_p95_ms=[0-9.]+' -or
            $maximumRecord.Value -notmatch
                '\bprepare_p99_ms=[0-9.]+' -or
            $maximumRecord.Value -notmatch
                '\bprepare_max_ms=[0-9.]+' -or
            $maximumRecord.Value -notmatch
                '\bpresent_p50_ms=[0-9.]+' -or
            $maximumRecord.Value -notmatch
                '\bpresent_p95_ms=[0-9.]+' -or
            $maximumRecord.Value -notmatch
                '\bpresent_p99_ms=[0-9.]+' -or
            $maximumRecord.Value -notmatch
                '\bpresent_max_ms=[0-9.]+' -or
            $maximumRecord.Value -notmatch
                '\bpost_warmup_upload_bytes=0\b' -or
            $maximumRecord.Value -notmatch
                '\bpost_warmup_bitmap_allocations=0\b' -or
            $maximumRecord.Value -notmatch
                '\bpost_warmup_target_allocations=0\b' -or
            $maximumRecord.Value -notmatch
                '\bpost_warmup_text_allocations=0\b') {
            throw 'The 4K production-scene profile must report p50/p95/p99/max preparation/presentation timing, an explicit 120 Hz missed-frame count, and zero warmed uploads/resource allocations.'
        }
        $lightweightRecord = [regex]::Match(
            $gpuOutputText,
            '(?m)^perf_profile=lightweight-static\b.*$')
        if (-not $lightweightRecord.Success -or
            $lightweightRecord.Value -notmatch
                '\bidle_presentations=0\b' -or
            $lightweightRecord.Value -notmatch
                '\bgpu_bitmap_create_delta=0\b' -or
            $lightweightRecord.Value -notmatch
                '\bgpu_bitmap_update_delta=0\b' -or
            $lightweightRecord.Value -notmatch
                '\bgpu_uploaded_byte_delta=0\b' -or
            $lightweightRecord.Value -notmatch
                '\bgpu_target_resource_create_delta=0\b' -or
            $lightweightRecord.Value -notmatch
                '\bgpu_text_format_create_delta=0\b') {
            throw 'The lightweight static profile must remain idle at zero work and create/upload nothing after warmup.'
        }
    } else {
        & $executable
        if ($LASTEXITCODE -ne 0) {
            throw "$($suite.Name) failed with exit code $LASTEXITCODE."
        }
    }
}

$mediaFixtureScript =
    Join-Path $PSScriptRoot 'test-media-fixtures.ps1'
Write-Host 'Running: production media decoder and loop fixtures'
& $mediaFixtureScript -Configuration $Configuration
if ($LASTEXITCODE -ne 0) {
    throw "Production media fixture gate failed with exit code $LASTEXITCODE."
}

Write-Host `
    'All four Library Visualizer policy suites, all three GPU performance profiles, the GPU smoke/reuse gate, and the production media fixture gate passed.'

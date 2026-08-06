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
$artworkSizePolicy = Join-Path $workspace `
    'src\shared\library_artwork_size_policy.h'
$albumBackdropPolicy = Join-Path $workspace `
    'src\shared\album_art_backdrop_policy.h'
$albumBackdropRuntime = Join-Path $workspace `
    'src\foo_library_visualizer\album_art_backdrop_runtime.cpp'
$albumBackdropImage = Join-Path $workspace `
    'src\foo_library_visualizer\album_art_backdrop_image.cpp'
$albumBackdropImageHeader = Join-Path $workspace `
    'src\foo_library_visualizer\album_art_backdrop_image.h'
$artworkCacheRuntime = Join-Path $workspace `
    'src\foo_library_visualizer\artwork_cache_runtime.cpp'
$artworkCacheRuntimeHeader = Join-Path $workspace `
    'src\foo_library_visualizer\artwork_cache_runtime.h'
$stageArtworkPolicy = Join-Path $workspace `
    'src\shared\library_stage_artwork_policy.h'
$tableInteractionPolicy = Join-Path $workspace `
    'src\shared\library_table_interaction_policy.h'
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
$artworkSizePolicyText =
    Get-Content -LiteralPath $artworkSizePolicy -Raw
$albumBackdropPolicyText =
    Get-Content -LiteralPath $albumBackdropPolicy -Raw
$albumBackdropRuntimeText =
    Get-Content -LiteralPath $albumBackdropRuntime -Raw
$albumBackdropImageText =
    Get-Content -LiteralPath $albumBackdropImage -Raw
$albumBackdropImageHeaderText =
    Get-Content -LiteralPath $albumBackdropImageHeader -Raw
$artworkCacheRuntimeText =
    Get-Content -LiteralPath $artworkCacheRuntime -Raw
$artworkCacheRuntimeHeaderText =
    Get-Content -LiteralPath $artworkCacheRuntimeHeader -Raw
$stageArtworkPolicyText =
    Get-Content -LiteralPath $stageArtworkPolicy -Raw
$tableInteractionPolicyText =
    Get-Content -LiteralPath $tableInteractionPolicy -Raw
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
$configurationEffectPolicy = Join-Path $workspace `
    'src\shared\library_configuration_effect_policy.h'
$configurationCodec = Join-Path $workspace `
    'src\shared\library_configuration_codec.h'
$configurationHeader = Join-Path $workspace `
    'src\shared\library_configuration.h'
$backgroundPolicy = Join-Path $workspace `
    'src\shared\library_background_policy.h'
$layoutPolicy = Join-Path $workspace `
    'src\shared\library_layout_policy.h'
$virtualizationPolicy = Join-Path $workspace `
    'src\shared\virtualization_policy.h'
$mosaicPolicy = Join-Path $workspace `
    'src\shared\library_mosaic_policy.h'
$configurationEffectPolicyText =
    Get-Content -LiteralPath $configurationEffectPolicy -Raw
$configurationCodecText =
    Get-Content -LiteralPath $configurationCodec -Raw
$configurationHeaderText =
    Get-Content -LiteralPath $configurationHeader -Raw
$backgroundPolicyText =
    Get-Content -LiteralPath $backgroundPolicy -Raw
$layoutPolicyText = Get-Content -LiteralPath $layoutPolicy -Raw
$virtualizationPolicyText =
    Get-Content -LiteralPath $virtualizationPolicy -Raw
$mosaicPolicyText = Get-Content -LiteralPath $mosaicPolicy -Raw
$retiredCurrentUiLabels = @(
    'CD Binder',
    'Cover Flow',
    'Collector Shelf',
    'Spotlight',
    'Smooth cover transitions',
    'Smooth transitions',
    'Artwork opacity',
    'Album-art opacity',
    'Backdrop opacity',
    'Album material',
    'Album-derived material'
)
$requiredCurrentUiLabels = @(
    'Single Cover',
    'Mosaic Wall',
    'Album artwork',
    'Custom image or video',
    'Artwork blur',
    'Glass strength',
    'Tint',
    'Dark overlay'
    'Album cover size'
    'Artwork frame'
    'Border weight'
    'Cast shadow'
    'Columns'
    'Title scroll delay'
    'Play selected album from this track'
    'Play selected album'
    'foobar2000 actions...'
)
$currentUiSourceText = $panelSourceText + "`n" + $menuPolicyText
foreach ($label in $retiredCurrentUiLabels) {
    $literalPattern = '(?i)(?:L|u8)?"[^"\r\n]*' +
        [regex]::Escape($label) + '[^"\r\n]*"'
    if ($currentUiSourceText -match $literalPattern) {
        throw "Retired current-facing UI label remains in source: $label"
    }
}
foreach ($label in $requiredCurrentUiLabels) {
    $literalPattern = '(?i)(?:L|u8)?"[^"\r\n]*' +
        [regex]::Escape($label) + '[^"\r\n]*"'
    if ($currentUiSourceText -notmatch $literalPattern) {
        throw "Required current-facing UI label is missing from source: $label"
    }
}
$configurationSetterBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+set_configuration\s*\(.*?' +
        '(?=\r?\n    ui_element_config::ptr get_configuration)')
$configurationPrepareBody = [regex]::Match(
    $configurationSetterBody.Value,
    '(?s)if\s*\(\s*work\.prepare_album_art\s*\)\s*\{.*?' +
        '\r?\n\s*\}')
$backdropPresentableBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+album_art_backdrop_presentable\s*\(\s*\).*?' +
        '(?=\r?\n    void\s+queue_selected_album_art_backdrop)')
$queueBackdropBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+queue_selected_album_art_backdrop\s*\(.*?' +
        '(?=\r?\n    void\s+commit_album_art_backdrop)')
$synchronizeBackdropTargetBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+synchronize_album_art_backdrop_target\s*\(.*?' +
        '(?=\r?\n    album_backdrop::Key)')
$revokeBackdropAuthorityBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+revoke_album_art_backdrop_source_authority\s*\(.*?' +
        '(?=\r?\n    void\s+synchronize_album_art_backdrop_target)')
$commitBackdropBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+commit_album_art_backdrop\s*\(.*?' +
        '(?=\r?\n    void\s+request_artwork_row)')
$directBackdropReadyBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+album_art_backdrop_direct_ready\s*\(.*?' +
        '(?=\r?\n    bool\s+album_art_backdrop_uniform_ready)')
$uniformBackdropReadyBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+album_art_backdrop_uniform_ready\s*\(.*?' +
        '(?=\r?\n    void\s+queue_selected_album_art_backdrop)')
$cpuBackdropDrawBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+draw_album_art_backdrop_cpu\s*\(.*?' +
        '(?=\r?\n    void\s+draw_stage_background)')
$cpuStageBackgroundBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+draw_stage_background\s*\(.*?' +
        '(?=\r?\n    void\s+draw_single_cover)')
$gpuStageBackgroundBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+gpu_draw_stage_background\s*\(.*?' +
        '(?=\r?\n    bool\s+gpu_draw_single_cover)')
$gpuDirectBackdropBranch = [regex]::Match(
    $gpuStageBackgroundBody.Value,
    '(?s)if\s*\(\s*album_art_backdrop_direct_ready\s*\(\s*\)\s*\)' +
        '\s*\{.*?(?=\}\s*else\s+if\s*\()')
$blurMenuBranchBody = [regex]::Match(
    $panelSourceText,
    '(?s)if\s*\(\s*menu_policy::is_album_art_blur_command' +
        '\s*\(.*?' +
        '(?=\r?\n        if\s*\(\s*' +
        'menu_policy::is_glass_command)')
$workPlanFlags = @(
    'changed',
    'invalidate_stage',
    'invalidate_table',
    'invalidate_browser',
    'invalidate_full',
    'sync_render_mode',
    'refresh_follow_target',
    'reload_background_media',
    'update_artwork_budget',
    'rebuild_projection',
    'prepare_album_art',
    'request_album_art_owner',
    'update_timer',
    'reveal_selection',
    'advance_artwork_generation',
    'schedule_artwork',
    'reset_marquee',
    'reset_diagnostics'
)
foreach ($flag in $workPlanFlags) {
    if ($configurationEffectPolicyText -notmatch
            ('bool\s+' + [regex]::Escape($flag) +
             '\s*=\s*false')) {
        throw "Configuration WorkPlan is missing the bounded flag: $flag"
    }
}
$backgroundTintEffectBody = [regex]::Match(
    $configurationEffectPolicyText,
    '(?s)if\s*\(\s*note\s*\(\s*' +
        'current\.background_tint_percent\s*!=.*?' +
        'next\.background_tint_percent\s*\)\s*\)\s*\{.*?' +
        '\r?\n\s*\}')
$glassEffectBody = [regex]::Match(
    $configurationEffectPolicyText,
    '(?s)if\s*\(\s*note\s*\(\s*' +
        'current\.glass_strength_percent\s*!=.*?' +
        'next\.glass_strength_percent\s*\)\s*&&\s*' +
        'album_art_relevant\s*\)\s*\{.*?\r?\n\s*\}')
$forbiddenStageCompositionWork =
    'reset_marquee|update_timer|prepare_album_art|' +
    'request_album_art_owner|reload_background_media|' +
    'update_artwork_budget|rebuild_projection|' +
    'advance_artwork_generation|schedule_artwork'
if (-not $backgroundTintEffectBody.Success -or
    -not $glassEffectBody.Success -or
    $backgroundTintEffectBody.Value -notmatch
        'invalidate\s*\(\s*result\s*,\s*Invalidation::stage\s*\)' -or
    $glassEffectBody.Value -notmatch
        'invalidate\s*\(\s*result\s*,\s*Invalidation::stage\s*\)' -or
    $backgroundTintEffectBody.Value -match
        $forbiddenStageCompositionWork -or
    $glassEffectBody.Value -match
        $forbiddenStageCompositionWork) {
    throw 'Tint and glass changes must remain exact stage-composition invalidations with no marquee reset, timer, artwork, media, projection, or cache work.'
}
if ($configurationEffectPolicyText -notmatch
        'struct\s+WorkPlan' -or
    $configurationEffectPolicyText -notmatch
        '(?s)bool\s+empty\s*\(\s*const\s+WorkPlan&.*?' +
        'return\s+!value\.changed' -or
    $configurationEffectPolicyText -match
        'enum\s+class\s+Effect|Effect::' -or
    $configurationEffectPolicyText -notmatch
        '(?s)current\.render_mode\s*!=\s*next\.render_mode.*?' +
        'sync_render_mode\s*=\s*true.*?' +
        'artwork_change\s*\(\s*\).*?' +
        'Invalidation::stage' -or
    $configurationEffectPolicyText -notmatch
        '(?s)current\.artwork_region_percent\s*!=.*?' +
        'Invalidation::full' -or
    $configurationEffectPolicyText -notmatch
        '(?s)current\.search_toolbar_height_dip\s*!=.*?' +
        'Invalidation::browser' -or
    $configurationEffectPolicyText -notmatch
        '(?s)current\.background_tint_percent\s*!=.*?' +
        'Invalidation::stage' -or
    $configurationEffectPolicyText -notmatch
        '(?s)current\.album_art_blur_percent\s*!=.*?' +
        'prepare_album_art\s*=\s*true.*?' +
        'Invalidation::stage' -or
    $configurationEffectPolicyText -notmatch
        '(?s)current\.glass_strength_percent\s*!=.*?' +
        'Invalidation::stage' -or
    $configurationEffectPolicyText -notmatch
        '(?s)single_cover_size_changed.*?' +
        'Invalidation::stage' -or
    $configurationEffectPolicyText -notmatch
        '(?s)border_weight_changed.*?shadow_depth_changed.*?' +
        'border_tone_changed.*?Invalidation::stage' -or
    $configurationEffectPolicyText -notmatch
        '(?s)current\.table_column_width_profile\s*!=.*?' +
        'Invalidation::table' -or
    $configurationEffectPolicyText -notmatch
        '(?s)current\.marquee_hover_delay_ms\s*!=.*?' +
        'reset_marquee\s*=\s*true.*?Invalidation::table' -or
    $configurationEffectPolicyText -notmatch
        '(?s)source_changed\s*&&\s*!next_custom.*?' +
        'prepare_album_art\s*=\s*true.*?' +
        'request_album_art_owner\s*=\s*true' -or
    $configurationHeaderText -notmatch
        'current_version\s*=\s*9' -or
    $configurationHeaderText -notmatch
        'RenderMode\s+render_mode\s*=\s*RenderMode::single_cover' -or
    $configurationHeaderText -notmatch
        'glass_strength_percent\s*\{\s*0\s*,\s*100\s*,\s*25\s*\}' -or
    $configurationHeaderText -notmatch
        'search_toolbar_height_dip\s*\{\s*32\s*,\s*96\s*,\s*36\s*\}' -or
    $configurationHeaderText -notmatch
        'single_cover_size_percent\s*=' -or
    $configurationHeaderText -notmatch
        'artwork_border_weight\s*=' -or
    $configurationHeaderText -notmatch
        'artwork_shadow_depth\s*=' -or
    $configurationHeaderText -notmatch
        'artwork_border_tone\s*=' -or
    $configurationHeaderText -notmatch
        'table_column_width_profile\s*=' -or
    $configurationHeaderText -notmatch
        'marquee_hover_delay_ms\s*=' -or
    $configurationHeaderText -match
        'album_art_opacity_percent|animation_duration_ms|' +
        'animation_enabled' -or
    $configurationCodecText -notmatch 'retired_v1_duration' -or
    $configurationCodecText -notmatch 'retired_v1_animation' -or
    $configurationCodecText -notmatch 'retired_v5_scalar' -or
    $configurationCodecText -notmatch
        'append_i32\s*\(\s*output\s*,\s*360\s*\)' -or
    $configurationCodecText -notmatch
        'append_i32\s*\(\s*output\s*,\s*100\s*\)' -or
    $configurationCodecText -notmatch
        '(?s)version\s*>=\s*6.*?' +
        'read_i32\s*\(\s*next\.glass_strength_percent\s*\)' -or
    $configurationCodecText -notmatch
        '(?s)version\s*>=\s*7.*?' +
        'read_i32\s*\(\s*next\.search_toolbar_height_dip\s*\)' -or
    $configurationCodecText -notmatch
        '(?s)version\s*>=\s*8.*?' +
        'read_i32\s*\(\s*next\.single_cover_size_percent\s*\).*?' +
        'read_i32\s*\(\s*border_weight\s*\).*?' +
        'read_i32\s*\(\s*shadow_depth\s*\).*?' +
        'read_i32\s*\(\s*border_tone\s*\)' -or
    $configurationCodecText -notmatch
        '(?s)version\s*>=\s*9.*?' +
        'read_u64\s*\(\s*next\.table_column_width_profile\s*\).*?' +
        'read_i32\s*\(\s*next\.marquee_hover_delay_ms\s*\)' -or
    $configurationCodecText -notmatch
        'append_u64\s*\(\s*output\s*,\s*' +
        'value\.table_column_width_profile\s*\)' -or
    $configurationCodecText -notmatch
        'append_i32\s*\(\s*output\s*,\s*' +
        'value\.marquee_hover_delay_ms\s*\)') {
    throw 'Configuration must remain append-only v9: v8 adds display-only cover/frame state, v9 adds compact columns and one hovered-row dwell, and every normalized change maps to one bounded WorkPlan.'
}

$setterWorkActions = [ordered]@{
    reset_diagnostics = 'console_diagnostics_policy_\.reset'
    sync_render_mode = 'render_state_\.mode'
    refresh_follow_target = 'apply_external_follow_target'
    reload_background_media = 'load_configured_background'
    update_artwork_budget = 'apply_artwork_budget'
    rebuild_projection = 'request_current_projection_rebuild'
    prepare_album_art = 'queue_selected_album_art_backdrop'
    reveal_selection = 'reveal_selected'
    advance_artwork_generation = 'next_generation'
    schedule_artwork = 'schedule_artwork_request_update'
    update_timer = 'update_animation_timer'
}
foreach ($entry in $setterWorkActions.GetEnumerator()) {
    $branch = [regex]::Match(
        $configurationSetterBody.Value,
        '(?s)if\s*\(\s*work\.' +
            [regex]::Escape($entry.Key) +
            '\s*\)\s*\{.*?\r?\n\s*\}')
    if (-not $branch.Success -or
        $branch.Value -notmatch $entry.Value) {
        throw "set_configuration does not honor WorkPlan.$($entry.Key) exactly."
    }
}
$forbiddenCheapConfigurationWork =
    'load_configured_background|apply_artwork_budget|' +
    'request_current_projection_rebuild|request_artwork_row|' +
    'schedule_artwork(?:_request_update)?|update_animation_timer|' +
    'schedule_library_rebuild|begin_library_rebuild'
$backdropSourceDataIndex =
    $queueBackdropBody.Value.IndexOf('sourceData')
$residentOwnerChangeBody = [regex]::Match(
    $queueBackdropBody.Value,
    '(?s)if\s*\(\s*resident\.stable_token\s*!=\s*' +
        'album_art_backdrop_source_token_\s*\)\s*\{.*?' +
        'sourceData\s*\(\s*\).*?\r?\n\s*\}\r?\n\s*' +
        'album_art_backdrop_direct_owner_\s*=\s*resident\.image')
$backdropActionIndex =
    $queueBackdropBody.Value.IndexOf('preparation_action')
$backdropCaptureIndex =
    $queueBackdropBody.Value.IndexOf('capture_album_art_backdrop_pixels')
if (-not $configurationSetterBody.Success -or
    -not $configurationPrepareBody.Success -or
    -not $backdropPresentableBody.Success -or
    -not $queueBackdropBody.Success -or
    -not $synchronizeBackdropTargetBody.Success -or
    $configurationSetterBody.Value -notmatch
        'configuration_effect_policy::classify' -or
    $configurationSetterBody.Value -notmatch
        'configuration_effect_policy::empty\s*\(\s*work\s*\)' -or
    $configurationSetterBody.Value -notmatch
        '(?s)configuration_effect_policy::empty\s*\(\s*work\s*\)' +
        '\s*\)\s*\{\s*return\s*;' -or
    $configurationPrepareBody.Value -notmatch
        'queue_selected_album_art_backdrop\s*\(\s*' +
        'current_layout\s*\(\s*\)\s*,\s*' +
        'work\.request_album_art_owner\s*,\s*' +
        'true\s*\)' -or
    $configurationPrepareBody.Value -notmatch
        'album_art_backdrop_runtime_\.cancel\s*\(\s*\)' -or
    $configurationPrepareBody.Value -notmatch
        'album_art_backdrop_request_identity_\s*=\s*\{\s*\}' -or
    $configurationPrepareBody.Value -notmatch
        'album_art_backdrop_refresh_deferred_\s*=\s*false' -or
    $configurationPrepareBody.Value -match
        $forbiddenCheapConfigurationWork -or
    -not $revokeBackdropAuthorityBody.Success -or
    $revokeBackdropAuthorityBody.Value -notmatch
        '(?s)album_art_backdrop_source_token_\s*=\s*0U.*?' +
        'album_art_backdrop_encoded_owner_\s*=\s*\{\s*\}.*?' +
        'album_art_backdrop_pixel_owner_\s*=\s*\{\s*\}.*?' +
        'album_art_backdrop_direct_owner_\s*=\s*\{\s*\}' -or
    $synchronizeBackdropTargetBody.Value -notmatch
        'revoke_album_art_backdrop_source_authority\s*\(' -or
    $configurationSetterBody.Value -notmatch
        '(?s)if\s*\(\s*work\.invalidate_full\s*\).*?' +
        'safe_invalidate\s*\(\s*\).*?else\s*\{.*?' +
        'work\.invalidate_stage.*?work\.invalidate_browser.*?' +
        'work\.invalidate_table' -or
    $backdropPresentableBody.Value -notmatch
        'album_backdrop::presentable\s*\(' -or
    $backdropPresentableBody.Value -notmatch
        'album_art_backdrop_request_identity_' -or
    $backdropPresentableBody.Value -notmatch
        'album_art_backdrop_refresh_deferred_' -or
    $queueBackdropBody.Value -notmatch
        '(?s)if\s*\(\s*!panel_is_visible\s*\(\s*\)\s*\)\s*\{' +
        '.*?album_art_backdrop_refresh_deferred_\s*=\s*true.*?' +
        'return\s*;' -or
    $queueBackdropBody.Value -notmatch
        '(?s)album_art_backdrop_refresh_deferred_\s*=\s*false.*?' +
        'artwork_key_for_row\s*\(' -or
    $queueBackdropBody.Value -notmatch
        'album_backdrop::same_authority\s*\(' -or
    $queueBackdropBody.Value -notmatch
        'album_art_backdrop_encoded_owner_' -or
    $queueBackdropBody.Value -notmatch
        '(?s)if\s*\(\s*request_missing_owner\s*\).*?' +
        'request_artwork_row\s*\(' -or
    ([regex]::Matches(
        $queueBackdropBody.Value,
        'album_art_backdrop_refresh_deferred_\s*=\s*true').Count -ne 1) -or
    $albumBackdropPolicyText -notmatch
        'enum\s+class\s+ReplacementState' -or
    $albumBackdropPolicyText -notmatch
        'same_authority\s*\(' -or
    ([regex]::Matches(
        $panelSourceText,
        'album_art_backdrop_presentable\s*\(\s*\)').Count -lt 4)) {
    throw 'Live configuration must true-no-op and execute only its WorkPlan; blur reuses the accepted render-class-0 owner, visible misses may recover it once, and only a hidden same-authority target may remain deferred.'
}
$encodedFailureBranch = [regex]::Match(
    $commitBackdropBody.Value,
    '(?s)if\s*\(\s*result->source_kind\s*==\s*' +
        'AlbumArtBackdropSourceKind::encoded\s*\)\s*\{.*?' +
        '(?=\}\s*else\s+if)')
$pixelFailureBranch = [regex]::Match(
    $commitBackdropBody.Value,
    '(?s)else\s+if\s*\(\s*result->source_kind\s*==\s*' +
        'AlbumArtBackdropSourceKind::pixels\s*\)\s*\{.*?' +
        '(?=\}\s*return\s*;)')
if (-not $commitBackdropBody.Success -or
    -not $directBackdropReadyBody.Success -or
    -not $uniformBackdropReadyBody.Success -or
    -not $cpuBackdropDrawBody.Success -or
    -not $cpuStageBackgroundBody.Success -or
    -not $gpuStageBackgroundBody.Success -or
    -not $gpuDirectBackdropBranch.Success -or
    -not $blurMenuBranchBody.Success -or
    $backdropSourceDataIndex -lt 0 -or
    $backdropActionIndex -lt 0 -or
    $backdropCaptureIndex -lt 0 -or
    $backdropSourceDataIndex -ge $backdropActionIndex -or
    $backdropActionIndex -ge $backdropCaptureIndex -or
    ([regex]::Matches(
        $queueBackdropBody.Value,
        'sourceData\s*\(').Count -ne 1) -or
    -not $residentOwnerChangeBody.Success -or
    ([regex]::Matches(
        $residentOwnerChangeBody.Value,
        'sourceData\s*\(').Count -ne 1) -or
    $queueBackdropBody.Value -notmatch
        '(?s)try\s*\{.*?sourceData\s*\(\s*\).*?' +
        '\}\s*catch\s*\(\s*\.\.\.\s*\)\s*\{\s*\}.*?' +
        'if\s*\(\s*!encoded_owner\.is_empty\s*\(\s*\).*?' +
        'else\s*\{\s*album_art_backdrop_encoded_owner_\s*=\s*\{\s*\}' -or
    $artworkCacheRuntimeHeaderText -notmatch
        '(?s)struct\s+ResidentView.*?image.*?' +
        'stable_token\s*=\s*0U.*?' +
        'image\.is_valid\s*\(\s*\)\s*&&\s*stable_token\s*!=\s*0U' -or
    $artworkCacheRuntimeHeaderText -notmatch
        'ResidentView\s+get_resident\s*\(' -or
    $artworkCacheRuntimeText -notmatch
        '(?s)ArtworkCacheRuntime::get_resident\s*\(.*?' +
        'found->second\.stable_token' -or
    $queueBackdropBody.Value -notmatch
        '(?s)artwork_cache_\.get_resident\s*\(.*?' +
        'resident\.stable_token\s*!=\s*' +
        'album_art_backdrop_source_token_.*?' +
        'album_art_backdrop_source_token_\s*=\s*' +
        'resident\.stable_token' -or
    $albumBackdropPolicyText -notmatch
        '(?s)enum\s+class\s+PresentationMode.*?' +
        'prepared_derivative.*?exact_resident.*?uniform_mean' -or
    $albumBackdropPolicyText -notmatch
        '(?s)operation\s*==\s*BlurOperation::none.*?' +
        'PresentationMode::exact_resident.*?' +
        'BlurOperation::complete_diffusion.*?' +
        'PresentationMode::uniform_mean.*?' +
        'PresentationMode::prepared_derivative' -or
    $albumBackdropPolicyText -notmatch
        '(?s)presentation_mode\s*\(\s*blur_percent\s*\)\s*!=\s*' +
        'PresentationMode::prepared_derivative.*?' +
        'return\s+PreparationAction::none' -or
    $albumBackdropPolicyText -notmatch
        '(?s)encoded_owner_available\s*&&\s*!encoded_owner_failed.*?' +
        'PreparationAction::request_encoded.*?' +
        'pixel_owner_available\s*&&\s*!pixel_owner_failed.*?' +
        'PreparationAction::request_pixels.*?' +
        'exact_resident_available\s*&&\s*pixel_capture_allowed\s*&&' +
        '\s*!pixel_owner_failed.*?PreparationAction::capture_pixels' -or
    $albumBackdropPolicyText -notmatch
        'maximum_decoded_capture_edge\s*=\s*2048U' -or
    $albumBackdropPolicyText -notmatch
        'maximum_decoded_capture_pixels\s*=\s*' +
        '2048ULL\s*\*\s*2048ULL' -or
    ([regex]::Matches(
        $queueBackdropBody.Value,
        'capture_album_art_backdrop_pixels\s*\(').Count -ne 1) -or
    $queueBackdropBody.Value -notmatch
        '(?s)PreparationAction::capture_pixels.*?' +
        'album_art_backdrop_direct_owner_->getNative\s*\(\s*\).*?' +
        'capture_album_art_backdrop_pixels\s*\(.*?' +
        'PreparationAction::request_pixels' -or
    $queueBackdropBody.Value -notmatch
        'album_art_backdrop_runtime_\.request_encoded\s*\(' -or
    $queueBackdropBody.Value -notmatch
        'album_art_backdrop_runtime_\.request_pixels\s*\(' -or
    -not $encodedFailureBranch.Success -or
    -not $pixelFailureBranch.Success -or
    ([regex]::Matches(
        $commitBackdropBody.Value,
        'queue_selected_album_art_backdrop\s*\(').Count -ne 1) -or
    $encodedFailureBranch.Value -notmatch
        '(?s)album_art_backdrop_encoded_failure_identity_\s*=\s*' +
        'result->key.*?album_art_backdrop_pixel_capture_allowed_.*?' +
        'queue_selected_album_art_backdrop\s*\(\s*' +
        'current_layout\s*\(\s*\)\s*,\s*false\s*,\s*true\s*\)' -or
    $pixelFailureBranch.Value -notmatch
        'album_art_backdrop_pixel_failure_identity_' -or
    $pixelFailureBranch.Value -match
        'queue_selected_album_art_backdrop|request_artwork_row' -or
    $blurMenuBranchBody.Value -notmatch
        'queue_selected_album_art_backdrop\s*\(\s*' +
        'current_layout\s*\(\s*\)\s*,\s*false\s*,\s*true\s*\)' -or
    $blurMenuBranchBody.Value -match 'request_artwork_row\s*\(' -or
    $directBackdropReadyBody.Value -notmatch
        '(?s)PresentationMode::\s*exact_resident.*?' +
        'album_art_backdrop_direct_owner_\.is_valid\s*\(\s*\).*?' +
        'same_authority\s*\(' -or
    $uniformBackdropReadyBody.Value -notmatch
        '(?s)PresentationMode::\s*uniform_mean.*?' +
        'palette_\.mean_valid.*?same_authority\s*\(' -or
    $queueBackdropBody.Value -notmatch
        '(?s)album_art_backdrop_presentation_mode\s*\(\s*\)\s*!=.*?' +
        'PresentationMode::\s*prepared_derivative.*?' +
        'cancel_album_art_backdrop_preparation\s*\(\s*\).*?return\s*;' -or
    $cpuBackdropDrawBody.Value -notmatch
        '(?s)album_art_backdrop_direct_ready\s*\(\s*\).*?' +
        'album_art_backdrop_direct_owner_->getNative\s*\(\s*\).*?' +
        'draw_image_aspect_fill_cpu\s*\(' -or
    $cpuStageBackgroundBody.Value -notmatch
        '(?s)album_art_backdrop_uniform_ready\s*\(\s*\)\s*' +
        '\?\s*palette_\.mean' -or
    $gpuStageBackgroundBody.Value -notmatch
        '(?s)album_art_backdrop_uniform_ready\s*\(\s*\)\s*' +
        '\?\s*palette_\.mean' -or
    $gpuDirectBackdropBranch.Value -notmatch
        '(?s)gpu_artwork\s*\(\s*selected_row_\s*,\s*0U\s*\).*?' +
        'artwork->bitmap\s*==\s*exact.*?' +
        'draw_bitmap_aspect_fill\s*\(' -or
    $gpuStageBackgroundBody.Value -notmatch
        '(?s)album_art_backdrop_direct_ready\s*\(\s*\).*?else\s*\{.*?ok\s*=\s*false\s*;' -or
    $gpuDirectBackdropBranch.Value -match
        'get_resident|preflight|add_gpu_artwork|' +
        'request_artwork|request_encoded|request_pixels|' +
        'capture_album_art_backdrop_pixels' -or
    $albumBackdropRuntimeText -notmatch
        '(?s)AlbumArtBackdropSourceKind::encoded.*?' +
        'prepare_album_art_backdrop_encoded\s*\(.*?' +
        'AlbumArtBackdropSourceKind::pixels.*?' +
        'prepare_album_art_backdrop_pixels\s*\(') {
    throw 'Album-art backdrop authority must use the stable resident token; blur 0 draws that exact class-0 owner and falls back to full-quality CPU on GPU identity miss, blur 100 uses the accepted palette mean, and blur 1-99 prefers optional encoded bytes before one settled bounded pixel capture/retry with no extra host or GPU identity.'
}
$blurBitmapBody = [regex]::Match(
    $albumBackdropImageText,
    '(?s)bool\s+blur_bitmap\s*\(.*?' +
        '(?=\r?\n\}\s*// namespace)')
$blurNoOpIndex =
    $blurBitmapBody.Value.IndexOf('BlurOperation::none')
$blurLockIndex = $blurBitmapBody.Value.IndexOf('LockBits')
if (-not $blurBitmapBody.Success -or
    $blurNoOpIndex -lt 0 -or
    $blurLockIndex -lt 0 -or
    $blurNoOpIndex -ge $blurLockIndex -or
    $albumBackdropPolicyText -notmatch
        'enum\s+class\s+BlurOperation' -or
    $albumBackdropPolicyText -notmatch
        '(?s)normalized\s*==\s*0.*?BlurOperation::none' -or
    $albumBackdropPolicyText -notmatch
        '(?s)normalized\s*==\s*percent_max.*?' +
        'BlurOperation::complete_diffusion' -or
    $albumBackdropPolicyText -notmatch
        'diffuse_argb_completely\s*\(' -or
    $albumBackdropPolicyText -notmatch
        'count\)\s*>\s*working_pixels' -or
    $albumBackdropPolicyText -notmatch
        'std::fill_n\s*\(\s*pixels\s*,\s*count\s*,\s*average\s*\)' -or
    $blurBitmapBody.Value -notmatch
        '(?s)BlurOperation::complete_diffusion.*?' +
        'diffuse_argb_completely\s*\(' -or
    $blurBitmapBody.Value -notmatch
        '(?s)else\s*\{\s*std::vector<std::uint32_t>\s+scratch') {
    throw 'Artwork blur must keep 0% allocation/LockBits-free, preserve bounded box blur at 1-99%, and make 100% a bounded mean-fill with no spatial detail.'
}
$captureBackdropPixelsBody = [regex]::Match(
    $albumBackdropImageText,
    '(?s)AlbumArtBackdropPixelOwner\s+' +
        'capture_album_art_backdrop_pixels\s*\(.*?' +
        '(?=\r?\nAlbumArtBackdropImagePreparation\s+' +
        'prepare_album_art_backdrop_encoded)')
$prepareEncodedBackdropBody = [regex]::Match(
    $albumBackdropImageText,
    '(?s)AlbumArtBackdropImagePreparation\s+' +
        'prepare_album_art_backdrop_encoded\s*\(.*?' +
        '(?=\r?\nAlbumArtBackdropImagePreparation\s+' +
        'prepare_album_art_backdrop_pixels)')
$preparePixelBackdropBody = [regex]::Match(
    $albumBackdropImageText,
    '(?s)AlbumArtBackdropImagePreparation\s+' +
        'prepare_album_art_backdrop_pixels\s*\(.*?' +
        '(?=\r?\n\}\s*// namespace samuel::fb2kui)')
if (-not $captureBackdropPixelsBody.Success -or
    -not $prepareEncodedBackdropBody.Success -or
    -not $preparePixelBackdropBody.Success -or
    $albumBackdropImageHeaderText -notmatch
        'AlbumArtBackdropPixelOwner\s+' +
        'capture_album_art_backdrop_pixels\s*\(' -or
    $albumBackdropImageHeaderText -notmatch
        'prepare_album_art_backdrop_encoded\s*\(' -or
    $albumBackdropImageHeaderText -notmatch
        'prepare_album_art_backdrop_pixels\s*\(' -or
    $captureBackdropPixelsBody.Value -notmatch
        '(?s)copy_bitmap_pixels\s*\(.*?' +
        'maximum_decoded_capture_edge.*?' +
        'maximum_decoded_capture_pixels' -or
    $albumBackdropImageText -notmatch
        '(?s)copy_bitmap_pixels\s*\(.*?PixelFormat32bppPARGB' -or
    $prepareEncodedBackdropBody.Value -notmatch
        '(?s)maximum_encoded_bytes.*?source_size_allowed.*?' +
        'make_working_copy\s*\(.*?blur_bitmap\s*\(' -or
    $preparePixelBackdropBody.Value -notmatch
        '(?s)source->valid\s*\(\s*\).*?' +
        'bitmap_from_pixels\s*\(.*?' +
        'working_dimension.*?make_working_copy\s*\(.*?' +
        'copy_bitmap_pixels\s*\(.*?working_dimension.*?' +
        'working_pixels.*?blur_bitmap\s*\(') {
    throw 'The extracted production image module must make one <=2048x2048 PArgb resident capture, prepare encoded or pixel owners only on the backdrop worker, and compact retained pixel ownership to the 768-pixel derivative budget.'
}
$backdropRuntimeStateBody = [regex]::Match(
    $albumBackdropRuntimeText,
    '(?s)struct\s+AlbumArtBackdropRuntime::State\s*\{.*?' +
        '(?=\r?\nnamespace\s*\{)')
$backdropRuntimeWorkerBody = [regex]::Match(
    $albumBackdropRuntimeText,
    '(?s)void\s+worker_loop\s*\(\s*\)\s*noexcept\s*\{.*?' +
        '(?=\r?\n\s*std::mutex\s+mutex_)')
$backdropRuntimeSubmitBody = [regex]::Match(
    $albumBackdropRuntimeText,
    '(?s)bool\s+AlbumArtBackdropRuntime::submit_request\s*\(.*?' +
        '(?=\r?\nvoid\s+AlbumArtBackdropRuntime::cancel)')
$backdropRuntimeCancelBody = [regex]::Match(
    $albumBackdropRuntimeText,
    '(?s)void\s+AlbumArtBackdropRuntime::cancel\s*\(.*?' +
        '(?=\r?\nvoid\s+AlbumArtBackdropRuntime::retire)')
if (-not $backdropRuntimeStateBody.Success -or
    -not $backdropRuntimeWorkerBody.Success -or
    -not $backdropRuntimeSubmitBody.Success -or
    -not $backdropRuntimeCancelBody.Success -or
    $albumBackdropRuntimeText -notmatch
        'max_owner_queue\s*=\s*64U' -or
    $albumBackdropRuntimeText -notmatch
        '(?s)owners_\.size\s*\(\s*\)\s*>=\s*max_owner_queue.*?' +
        'owners_\.push_back\s*\(\s*state\s*\)' -or
    ([regex]::Matches(
        $backdropRuntimeStateBody.Value,
        'std::shared_ptr<BackdropRequest>\s+pending\s*;').Count -ne 1) -or
    $backdropRuntimeStateBody.Value -notmatch
        '(?s)Key\s+latest_key\s*\{\s*\}.*?' +
        'bool\s+queued\s*=\s*false.*?' +
        'bool\s+stopping\s*=\s*false' -or
    $backdropRuntimeSubmitBody.Value -notmatch
        '(?s)state->latest_key\s*=\s*key\s*;.*?' +
        'replaced\s*=\s*std::move\s*\(\s*state->pending\s*\)\s*;.*?' +
        'state->pending\s*=\s*request\s*;.*?' +
        'if\s*\(\s*state->queued\s*\)\s*\{\s*submitted\s*=\s*true.*?' +
        'executor->submit\s*\(\s*state\s*\).*?' +
        'state->queued\s*=\s*submitted' -or
    ([regex]::Matches(
        $backdropRuntimeSubmitBody.Value,
        'executor->submit\s*\(\s*state\s*\)').Count -ne 1) -or
    $backdropRuntimeWorkerBody.Value -notmatch
        '(?s)state->queued\s*=\s*false\s*;.*?' +
        'state->stopping\s*\|\|\s*!state->pending.*?' +
        'request\s*=\s*std::move\s*\(\s*state->pending\s*\)' -or
    ([regex]::Matches(
        $backdropRuntimeWorkerBody.Value,
        'backdrop_policy::same\s*\(\s*result->key\s*,' +
        '\s*(?:state|owner)->latest_key\s*\)').Count -ne 2) -or
    $backdropRuntimeWorkerBody.Value -notmatch
        '(?s)if\s*\(\s*!current\s*\)\s*\{.*?' +
        'result\.reset\s*\(\s*\)\s*;.*?continue\s*;' -or
    $backdropRuntimeWorkerBody.Value -notmatch
        '(?s)fb2k::inMainThread\s*\(.*?' +
        'backdrop_policy::same\s*\(\s*result->key\s*,' +
        '\s*owner->latest_key\s*\).*?' +
        'if\s*\(\s*accept\s*&&\s*completion\s*\).*?' +
        'completion\s*\(\s*result\s*\)' -or
    $backdropRuntimeCancelBody.Value -notmatch
        '(?s)state->latest_key\s*=\s*\{\s*\}\s*;.*?' +
        'pending\s*=\s*std::move\s*\(\s*state->pending\s*\).*?' +
        'retire_request_off_thread\s*\(\s*std::move\s*\(\s*pending\s*\)' -or
    $commitBackdropBody.Value -notmatch
        '(?s)album_backdrop::same\s*\(\s*' +
        'album_art_backdrop_request_identity_\s*,\s*result->key\s*\).*?' +
        'selected_album_art_backdrop_key\s*\(\s*\).*?' +
        'album_backdrop::same\s*\(\s*result->key\s*,\s*current\s*\)') {
    throw 'Album-art backdrop work must remain one bounded latest-only pending route: replacement retires the superseded request, cancel clears desired authority, worker and main-thread delivery both reject stale keys, and the panel rechecks current identity before commit.'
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
        'source_handle_count_within_limit\s*\(' -or
    $runtimeBuildBody.Value -notmatch
        'can_add_unique_album\s*\(' -or
    $runtimeBuildBody.Value -notmatch
        'can_add_album_track\s*\(' -or
    $runtimeBuildBody.Value -notmatch
        'fail_runtime_capacity_overflow\s*\(' -or
    $runtimeBuildBody.Value -notmatch
        '\.complete\s*\(\s*\)' -or
    $runtimePolicyText -notmatch
        'metadata_query_batch_size\s*=\s*4096U' -or
    $runtimePolicyText -notmatch
        'max_runtime_source_handles\s*=\s*1''000''000U' -or
    $runtimePolicyText -notmatch
        'max_runtime_album_tracks\s*=\s*256U' -or
    $runtimeBuildBody.Value -match
        '(get_info_ref|get_full_info_ref)\s*\(') {
    throw 'Runtime ingestion must use complete 4,096-handle metadb_v2 windows with source-order consumption, fail closed at every production capacity boundary, and never publish per-handle dummy cache records or perform file-by-file metadata I/O.'
}
$installerText = Get-Content -LiteralPath (
    Join-Path $workspace 'scripts\install-for-testing.ps1') -Raw
$installerContainedPathBody = [regex]::Match(
    $installerText,
    '(?s)function\s+Assert-ContainedPath\s*\{.*?' +
        '(?=\r?\nfunction\s+Assert-RealDirectoryChain)')
$installerRealDirectoryBody = [regex]::Match(
    $installerText,
    '(?s)function\s+Assert-RealDirectoryChain\s*\{.*?' +
        '(?=\r?\n\$workspace\s*=)')
$installerExistingDllBody = [regex]::Match(
    $installerText,
    '(?s)\$backupDestination\s*=\s*\$null.*?' +
        '(?=\r?\nAssert-RealDirectoryChain\s+-Path\s+' +
        '\$componentRoot)')
if (-not $installerContainedPathBody.Success -or
    -not $installerRealDirectoryBody.Success -or
    -not $installerExistingDllBody.Success -or
    $installerContainedPathBody.Value -notmatch
        '(?s)\$Root\.TrimEnd\s*\(.*?' +
        '\$Candidate\.StartsWith\s*\(.*?' +
        '\[StringComparison\]::OrdinalIgnoreCase.*?' +
        'throw\s+"\$Purpose escapes its expected root:' -or
    $installerRealDirectoryBody.Value -notmatch
        '(?s)Get-Item\s+-LiteralPath\s+\$Path\s+-Force.*?' +
        '\$current\.PSIsContainer.*?' +
        'while\s*\(\s*\$null\s+-ne\s+\$current\s*\).*?' +
        '\[IO\.FileAttributes\]::ReparsePoint.*?' +
        'throw\s+"\$Purpose contains a reparse point:.*?' +
        '\$current\s*=\s*\$current\.Parent' -or
    $installerText -notmatch
        '(?s)if\s*\(\s*Get-Process\s+-Name\s+''foobar2000''' +
        '\s+-ErrorAction\s+SilentlyContinue\s*\).*?' +
        'throw\s+''Close foobar2000 before installing' -or
    $installerText -notmatch
        '(?s)\$profile\s*=\s*\[IO\.Path\]::GetFullPath\s*\(.*?' +
        'Assert-RealDirectoryChain\s+-Path\s+\$profile' -or
    $installerText -notmatch
        '(?s)\$userComponentsRoot\s*=\s*\[IO\.Path\]::GetFullPath' +
        '\s*\(\s*\(Join-Path\s+\$profile\s+' +
        '''user-components-x64''\)\s*\).*?' +
        'Assert-ContainedPath\s+-Root\s+\$profile\s+-Candidate\s+' +
        '\$userComponentsRoot.*?' +
        'Assert-RealDirectoryChain\s+-Path\s+\$userComponentsRoot' -or
    $installerText -notmatch
        '(?s)\$componentRoot\s*=\s*\[IO\.Path\]::GetFullPath' +
        '\s*\(\s*\(Join-Path\s+\$userComponentsRoot\s+' +
        '\$component\)\s*\).*?' +
        'Assert-ContainedPath\s+-Root\s+\$userComponentsRoot' +
        '\s+-Candidate\s+\$componentRoot.*?' +
        'Assert-RealDirectoryChain\s+-Path\s+\$componentRoot' -or
    $installerText -notmatch
        '(?s)\$nestedX64\s*=\s*Join-Path\s+\$componentRoot\s+' +
        '''x64''.*?if\s*\(\s*Test-Path\s+-LiteralPath\s+' +
        '\$nestedX64\s*\).*?throw' -or
    $installerText -notmatch
        '(?s)\$destination\s*=\s*\[IO\.Path\]::GetFullPath' +
        '\s*\(\s*\(Join-Path\s+\$componentRoot\s+' +
        '"\$component\.dll"\)\s*\).*?' +
        'Assert-ContainedPath\s+-Root\s+\$componentRoot' +
        '\s+-Candidate\s+\$destination' -or
    $installerText -notmatch
        '(?s)\$sourceHash\s*=\s*\(\s*Get-FileHash\s+' +
        '-LiteralPath\s+\$builtDll\s+-Algorithm\s+SHA256\s*\)' -or
    $installerExistingDllBody.Value -notmatch
        '(?s)Get-FileHash\s+-LiteralPath\s+\$destination' +
        '\s+-Algorithm\s+SHA256.*?' +
        'if\s*\(\s*\$existingHash\s+-eq\s+\$sourceHash\s*\)' +
        '\s*\{.*?Write-Host\s+"Already installed.*?' +
        'Write-Host\s+"SHA-256\s+\$sourceHash".*?return.*?' +
        'Assert-ContainedPath\s+-Root\s+\$profile\s+-Candidate\s+' +
        '\$updatesRoot.*?Assert-RealDirectoryChain\s+-Path\s+' +
        '\$updatesRoot.*?Assert-RealDirectoryChain\s+-Path\s+' +
        '\$backupRoot.*?\$backupDestination\s*=\s*Join-Path\s+' +
        '\$backupRoot\s+"\$component\.dll".*?' +
        'Copy-Item\s+-LiteralPath\s+\$destination\s+-Destination\s+' +
        '\$backupDestination.*?Get-FileHash\s+-LiteralPath\s+' +
        '\$backupDestination\s+-Algorithm\s+SHA256\s*\)\.Hash' +
        '\s+-ne\s+\$existingHash.*?' +
        'throw\s+''Backup DLL hash does not match' -or
    ([regex]::Matches(
        $installerExistingDllBody.Value,
        'Copy-Item\s+-LiteralPath\s+\$destination\s+-Destination\s+' +
        '\$backupDestination').Count -ne 1) -or
    $installerText -notmatch
        '(?s)Assert-RealDirectoryChain\s+-Path\s+\$componentRoot' +
        '\s+-Purpose\s+''component directory''\s*' +
        'Copy-Item\s+-LiteralPath\s+\$builtDll\s+-Destination\s+' +
        '\$destination\s+-Force.*?' +
        '\$destinationHash\s*=\s*\(\s*Get-FileHash\s+' +
        '-LiteralPath\s+\$destination\s+-Algorithm\s+SHA256\s*\)' +
        '\.Hash.*?if\s*\(\s*\$sourceHash\s+-ne\s+' +
        '\$destinationHash\s*\).*?' +
        'throw\s+''Installed DLL hash does not match.*?' +
        'Write-Host\s+"SHA-256\s+\$destinationHash"') {
    throw 'The standalone test installer must reject running-host and reparse-point races, contain every canonical destination, flatten the active x64 DLL, no-op on an identical hash, back up exactly the replaced DLL with hash verification, and verify the final installed hash.'
}
if ($panelSourceText -notmatch 'current_bitmap_revision\(\)' -or
    $panelSourceText -notmatch 'video_pool_exhaustion_drops=') {
    throw 'Pooled video content revisions and bounded Console telemetry regressed.'
}
$animationTimerRetryRequestBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+request_animation_timer_retry_wake\s*\(.*?' +
        '(?=\r?\n    void\s+update_animation_timer)')
$updateAnimationTimerBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+update_animation_timer\s*\(.*?' +
        '(?=\r?\n    static void\s+retire_background_cache)')
$animationTimerRetryHandlerBody = [regex]::Match(
    $panelSourceText,
    '(?s)LRESULT\s+on_animation_timer_retry\s*\(.*?' +
        '(?=\r?\n    void\s+log_console_diagnostic)')
$paintAnimationRetryBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+on_paint\s*\(.*?' +
        '(?=\r?\n    void\s+on_size)')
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
    -not $animationTimerRetryRequestBody.Success -or
    -not $updateAnimationTimerBody.Success -or
    -not $animationTimerRetryHandlerBody.Success -or
    -not $paintAnimationRetryBody.Success -or
    $panelSourceText -notmatch
        'animation_timer_interval_ms_' -or
    $panelSourceText -notmatch
        'k_animation_timer_retry_message\s*=\s*WM_APP' -or
    $panelSourceText -notmatch
        '(?s)MESSAGE_HANDLER\s*\(\s*' +
        'k_animation_timer_retry_message\s*,\s*' +
        'on_animation_timer_retry\s*\)' -or
    $animationTimerRetryRequestBody.Value -notmatch
        'PostMessageW\s*\(' -or
    $animationTimerRetryRequestBody.Value -notmatch
        'InvalidateRect\s*\(' -or
    $updateAnimationTimerBody.Value -notmatch
        'bool\s+allow_retry_wake\s*=\s*true' -or
    $updateAnimationTimerBody.Value -notmatch
        '(?s)else\s+if\s*\(\s*allow_retry_wake\s*\).*?' +
        'request_animation_timer_retry_wake\s*\(' -or
    $animationTimerRetryHandlerBody.Value -notmatch
        '(?s)animation_timer_retry_posted_\s*=\s*false.*?' +
        'update_animation_timer\s*\(\s*false\s*\)' -or
    $animationTimerRetryHandlerBody.Value -match
        'PostMessageW|InvalidateRect' -or
    $paintAnimationRetryBody.Value -notmatch
        '(?s)animation_timer_retry_posted_.*?' +
        'update_animation_timer\s*\(\s*false\s*\)') {
    throw 'Timer-driven GIF/WIC media must cap at 30 Hz, preserve source time, upload only the final due frame, and use at most one posted/paint-backed SetTimer recovery wake without a retry loop.'
}
$selectionBody = [regex]::Match(
    $panelSourceText,
    '(?s)void select_row\s*\(.*?\n    void move_selection\s*\(')
if (-not $selectionBody.Success -or
    $selectionBody.Value -match
        'invalidate_navigation_transition|safe_invalidate|' +
        'render_state_\.transitioning' -or
    $selectionBody.Value -notmatch '\(void\)animate' -or
    $selectionBody.Value -notmatch
        'synchronize_mosaic_window\s*\(' -or
    $selectionBody.Value -notmatch
        'cache_policy::next_generation\s*\(' -or
    $selectionBody.Value -notmatch
        'synchronize_album_art_backdrop_target\s*\(' -or
    $selectionBody.Value -notmatch
        'schedule_interaction_commit\s*\(' -or
    $selectionBody.Value -notmatch
        'schedule_navigation_settled_commit\s*\(' -or
    $panelSourceText -notmatch
        'k_navigation_settle_ms\s*=\s*interaction::navigation_settle_ms' -or
    $panelSourceText -notmatch
        'k_selection_handoff_ms\s*=\s*interaction::selection_handoff_interval_ms') {
    throw 'Rapid navigation must update the selected Single Cover or stable Mosaic immediately, without cover-transition state, while frame repaint, host handoff, and settled heavy work remain coalesced.'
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
$selectedStageRequestBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+request_selected_stage_artwork\s*\(.*?' +
        '(?=\r?\n    ArtworkPresentation\s+resolve_artwork_for_row)')
$artworkPresentationBody = [regex]::Match(
    $panelSourceText,
    '(?s)ArtworkPresentation\s+resolve_artwork_for_row\s*\(.*?' +
        '(?=\r?\n    fb2k::imageRef\s+artwork_for_row)')
$adoptSelectedCoverBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+adopt_selected_cover_if_resident\s*\(.*?' +
        '(?=\r?\n    void\s+request_selected_stage_artwork)')
$retainedProjectionCommitBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+commit_projection_bundle\s*\(.*?' +
        '(?=\r?\n    std::size_t\s+runtime_index_for_track)')
if (-not $selectedStageRequestBody.Success -or
    -not $artworkPresentationBody.Success -or
    -not $adoptSelectedCoverBody.Success -or
    -not $retainedProjectionCommitBody.Success -or
    $interactionPolicyText -notmatch
        'selection_handoff_interval_ms\s*=\s*64U' -or
    $interactionPolicyText -notmatch
        'request_selected_artwork\s*=\s*1U\s*<<\s*8U' -or
    $interactionPolicyText -notmatch
        '(?s)fixed_handoff_effects\s*\(.*?' +
        'publish_selection.*?request_selected_artwork' -or
    $interactionPolicyText -notmatch
        '(?s)class\s+SettledEffectAccumulator.*?' +
        'without_effect\s*\(.*?request_selected_artwork' -or
    $handoffBody.Value -notmatch
        '(?s)request_selected_artwork.*?' +
        'request_selected_stage_artwork\s*\(' -or
    $scheduleSettledBody.Value -notmatch
        'fixed_handoff_effects\s*\(\s*effects\s*\)' -or
    $scheduleSettledBody.Value -notmatch
        '(?s)SetTimer\s*\(.*?k_selection_handoff_timer.*?' +
        'k_selection_handoff_ms' -or
    $selectedStageRequestBody.Value -notmatch
        'request_artwork_row\s*\(\s*selected_row_\s*,\s*' +
        'layout\s*,\s*0U\s*,\s*true\s*\)' -or
    $selectedStageRequestBody.Value -match
        'update_artwork_requests\s*\(' -or
    $stageArtworkPolicyText -notmatch
        'enum\s+class\s+DisplaySource' -or
    $stageArtworkPolicyText -notmatch
        'same_library_authority\s*\(' -or
    $stageArtworkPolicyText -notmatch
        '(?s)DisplaySource::retained.*?retained' -or
    $adoptSelectedCoverBody.Value -notmatch
        'stage_artwork::plan\s*\(' -or
    $adoptSelectedCoverBody.Value -notmatch
        'coherent_single_cover_image_' -or
    $artworkPresentationBody.Value -notmatch
        'stage_artwork::DisplaySource::retained' -or
    $artworkPresentationBody.Value -notmatch
        'coherent_single_cover_image_' -or
    $retainedProjectionCommitBody.Value -notmatch
        '(?s)old_library_generation\s*!=\s*' +
        'incoming_library_generation.*?clear_coherent_single_cover\s*\(') {
    throw 'Rapid selection must request only the selected render-class-0 cover on the fixed non-restarting 64 ms handoff, retain one same-library coherent Single Cover while it loads, and leave full prefetch on the trailing settled lane.'
}
$coldProjectionCommitOrder = [regex]::Match(
    $retainedProjectionCommitBody.Value,
    '(?s)render_state_\.focused_album\s*=\s*selected_row_\s*;\s*' +
        'render_state_\s*=\s*mode_state::normalize\s*\(\s*' +
        'render_state_\s*,\s*projection_count\s*\(\s*\)\s*\)\s*;\s*' +
        'selected_row_\s*=\s*render_state_\.focused_album\s*;\s*' +
        '.*?apply_external_follow_target\s*\(\s*\)\s*;\s*' +
        '.*?synchronize_album_art_backdrop_target\s*\(\s*\)\s*;\s*' +
        '.*?schedule_artwork_request_update\s*\(\s*\)\s*;')
$forbiddenColdProjectionDirectWork =
    'select_row\s*\(|publish_selection|' +
    'request_selected_stage_artwork\s*\(|request_artwork_row\s*\(|' +
    'update_artwork_requests\s*\(|schedule_navigation_settled_commit\s*\(|' +
    'SetTimer\s*\('
if (-not $coldProjectionCommitOrder.Success -or
    $retainedProjectionCommitBody.Value -match
        $forbiddenColdProjectionDirectWork -or
    ([regex]::Matches(
        $retainedProjectionCommitBody.Value,
        'schedule_artwork_request_update\s*\(').Count -ne 1)) {
    throw 'Cold projection commit must hand normalized focus back to selection, apply synchronous external follow, synchronize backdrop authority, then submit exactly one bounded artwork batch without direct selection, artwork, or timer work.'
}
$paintBody = [regex]::Match(
    $panelSourceText,
    '(?s)void on_paint\s*\(.*?void on_size\s*\(')
if (-not $paintBody.Success -or
    $paintBody.Value -match
        'make_unique<Gdiplus::Bitmap>|sourceData\s*\(|LockBits\s*\(|' +
        'capture_album_art_backdrop_pixels\s*\(|' +
        'prepare_album_art_backdrop_(?:encoded|pixels)\s*\(') {
    throw 'WM_PAINT must not allocate the retained panel surface or capture, decode, or prepare album-art backdrop pixels.'
}
if ($panelSourceText -notmatch 'void prepare_back_buffer\s*\(') {
    throw 'The retained panel surface must be prepared outside WM_PAINT.'
}

$calculateLayoutBody = [regex]::Match(
    $panelSourceText,
    '(?s)Layout calculate_layout\s*\(.*?' +
        '(?=\r?\n    Layout current_layout\s*\()')
$interactionFullBody = [regex]::Match(
    $panelSourceText,
    '(?s)void apply_interaction_batch\s*\(.*?' +
        '(?=\r?\n    void apply_settled_navigation_batch\s*\()')
$finishSplitterBody = [regex]::Match(
    $panelSourceText,
    '(?s)void finish_splitter_drag\s*\(.*?' +
        '(?=\r?\n    void finish_toolbar_splitter_drag\s*\()')
$finishToolbarSplitterBody = [regex]::Match(
    $panelSourceText,
    '(?s)void finish_toolbar_splitter_drag\s*\(.*?' +
        '(?=\r?\n    void on_mouse_move\s*\()')
$moveSplitterBody = [regex]::Match(
    $panelSourceText,
    '(?s)void on_mouse_move\s*\(.*?' +
        '(?=\r?\n    void on_mouse_leave\s*\()')
$toolbarMoveBody = [regex]::Match(
    $moveSplitterBody.Value,
    '(?s)if\s*\(\s*toolbar_splitter_dragging_\s*\).*?' +
        '(?=\r?\n        const auto layout\s*=)')
$artworkForRowBody = [regex]::Match(
    $panelSourceText,
    '(?s)fb2k::imageRef artwork_for_row\s*\(.*?' +
        '(?=\r?\n    void recompute_selected_palette\s*\()')
$cpuAspectFillBody = [regex]::Match(
    $panelSourceText,
    '(?s)static bool draw_image_aspect_fill_cpu\s*\(.*?' +
        '(?=\r?\n    bool draw_album_art_backdrop_cpu\s*\()')
$cpuBackdropBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool draw_album_art_backdrop_cpu\s*\(.*?' +
        '(?=\r?\n    void draw_stage_background\s*\()')
$cpuStageBackgroundBody = [regex]::Match(
    $panelSourceText,
    '(?s)void draw_stage_background\s*\(.*?' +
        '(?=\r?\n    void draw_single_cover\s*\()')
$gpuStageBackgroundBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool gpu_draw_stage_background\s*\(.*?' +
        '(?=\r?\n    bool gpu_draw_single_cover\s*\()')
$visibleStageRowsBody = [regex]::Match(
    $panelSourceText,
    '(?s)void for_each_visible_stage_row\s*\(.*?' +
        '(?=\r?\n    void update_artwork_requests\s*\()')
$scheduleArtworkBody = [regex]::Match(
    $panelSourceText,
    '(?s)void schedule_artwork_request_update\s*\(.*?' +
        '(?=\r?\n    struct ArtworkPresentation)')
if (-not $scheduleArtworkBody.Success -or
    $scheduleArtworkBody.Value -notmatch
        '(?s)timer_armed\s*=.*?SetTimer\s*\(.*?' +
        'k_artwork_refresh_timer.*?k_artwork_refresh_ms' -or
    $scheduleArtworkBody.Value -notmatch
        '(?s)timer_fallback\s*\(\s*timer_armed\s*\).*?' +
        'TimerFallback::request_immediately.*?' +
        'update_artwork_requests\s*\(') {
    throw 'Artwork refresh must use the tested timer-failure policy and execute one bounded request pass when SetTimer cannot arm.'
}
$cpuMosaicBody = [regex]::Match(
    $panelSourceText,
    '(?s)void draw_mosaic\s*\(.*?' +
        '(?=\r?\n    void draw_stage\s*\()')
$collectGpuStageBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool collect_gpu_stage_artwork\s*\(.*?' +
        '(?=\r?\n    bool collect_gpu_row_artwork\s*\()')
$gpuMosaicBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool gpu_draw_mosaic\s*\(.*?' +
        '(?=\r?\n    bool gpu_draw_stage\s*\()')
$stageHitBody = [regex]::Match(
    $panelSourceText,
    '(?s)std::size_t stage_row_from_point\s*\(.*?' +
        '(?=\r?\n    void track_splitter_leave\s*\()')
$tableRowWindowBody = [regex]::Match(
    $panelSourceText,
    '(?s)VirtualWindow\s+table_row_window\s*\(.*?' +
        '(?=\r?\n    void clamp_first_visible\s*\()')
$updateArtworkRequestsBody = [regex]::Match(
    $panelSourceText,
    '(?s)void update_artwork_requests\s*\(.*?' +
        '(?=\r?\n    void schedule_artwork_request_update\s*\()')
$cpuRowsBody = [regex]::Match(
    $panelSourceText,
    '(?s)void draw_rows\s*\(.*?' +
        '(?=\r?\n    Gdiplus::RectF splitter_grip_bounds\s*\()')
$collectGpuRowsBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool collect_gpu_row_artwork\s*\(.*?' +
        '(?=\r?\n    bool gpu_exact_album_backdrop_frame_ready\s*\()')
$gpuRowsBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool gpu_draw_rows\s*\(.*?' +
        '(?=\r?\n    bool prepare_gpu_scene_resources\s*\()')
$renderSceneBodyForRows = [regex]::Match(
    $panelSourceText,
    '(?s)void render_scene\s*\(.*?' +
        '(?=\r?\n    struct GpuArtworkFrameEntry)')
$gpuPaintBodyForRows = [regex]::Match(
    $panelSourceText,
    '(?s)bool try_gpu_paint\s*\(.*?' +
        '(?=\r?\n    bool prepare_gpu_frame_resources\s*\()')
$visualRowBoundsBody = [regex]::Match(
    $panelSourceText,
    '(?s)Gdiplus::RectF visual_row_bounds\s*\(.*?' +
        '(?=\r?\n    Gdiplus::RectF track_title_cell\s*\()')
$marqueeCandidateBody = [regex]::Match(
    $panelSourceText,
    '(?s)MarqueeCandidate marquee_candidate_for_visual_row\s*\(.*?' +
        '(?=\r?\n    MarqueeCandidate hovered_marquee_candidate\s*\()')
$safeInvalidateVisualRowBody = [regex]::Match(
    $panelSourceText,
    '(?s)void safe_invalidate_visual_row\s*\(.*?' +
        '(?=\r?\n    void apply_menu_effects\s*\()')
$forbiddenSplitterDragWork =
    'load_configured_background|apply_artwork_budget|' +
    'request_current_projection_rebuild|request_artwork_row|' +
    'schedule_artwork_request_update|update_animation_timer|' +
    'schedule_library_rebuild|begin_library_rebuild'
$forbiddenToolbarPreviewWork =
    $forbiddenSplitterDragWork +
    '|cache_policy::next_generation|clamp_first_visible|' +
    'reveal_selected|synchronize_mosaic_window'
$forbiddenToolbarCommitWork =
    $forbiddenSplitterDragWork.Replace(
        '|schedule_artwork_request_update', '') +
    '|queue_selected_album_art_backdrop|recompute_selected_palette|' +
    'synchronize_mosaic_window'
if (-not $calculateLayoutBody.Success -or
    -not $interactionFullBody.Success -or
    -not $finishSplitterBody.Success -or
    -not $finishToolbarSplitterBody.Success -or
    -not $moveSplitterBody.Success -or
    -not $toolbarMoveBody.Success -or
    -not $artworkForRowBody.Success -or
    -not $tableRowWindowBody.Success -or
    -not $updateArtworkRequestsBody.Success -or
    -not $cpuRowsBody.Success -or
    -not $collectGpuRowsBody.Success -or
    -not $gpuRowsBody.Success -or
    -not $renderSceneBodyForRows.Success -or
    -not $gpuPaintBodyForRows.Success -or
    -not $visualRowBoundsBody.Success -or
    -not $marqueeCandidateBody.Success -or
    -not $safeInvalidateVisualRowBody.Success -or
    $layoutPolicyText -notmatch
        '(?s)enum\s+class\s+HitRegion.*?toolbar_splitter' -or
    $layoutPolicyText -notmatch
        'splitter_hit_height_dip\s*=\s*8' -or
    $layoutPolicyText -notmatch
        'splitter_grip_width_dip\s*=\s*28' -or
    $layoutPolicyText -notmatch
        'splitter_grip_height_dip\s*=\s*4' -or
    $layoutPolicyText -notmatch 'splitter_hit_rect\s*\(' -or
    $layoutPolicyText -notmatch 'splitter_grip_rect\s*\(' -or
    $layoutPolicyText -notmatch
        'toolbar_splitter_hit_rect\s*\(' -or
    $layoutPolicyText -match
        'toolbar_splitter_grip_rect\s*\(' -or
    $layoutPolicyText -notmatch
        'search_toolbar_vertical_gap_dip\s*=\s*4' -or
    $layoutPolicyText -notmatch
        'painted_row_capacity\s*\(' -or
    $virtualizationPolicyText -notmatch
        'calculate_preserving_first\s*\(' -or
    $panelSourceText -match
        'toolbar_splitter_grip_bounds\s*\(' -or
    $panelSourceText -match
        'toolbar_splitter_hovered_' -or
    $panelSourceText -match
        'invalidate_toolbar_splitter\s*\(' -or
    $layoutPolicyText -notmatch 'shifted_artwork_percent\s*\(' -or
    $layoutPolicyText -notmatch
        'shifted_toolbar_height_dip\s*\(' -or
    $calculateLayoutBody.Value -notmatch
        '(?s)splitter_dragging_.*?splitter_preview_percent_.*?' +
        'configuration_\.artwork_region_percent' -or
    $calculateLayoutBody.Value -notmatch
        '(?s)toolbar_splitter_dragging_.*?' +
        'toolbar_splitter_preview_height_dip_.*?' +
        'configuration_\.search_toolbar_height_dip' -or
    $panelSourceText -notmatch 'MSG_WM_MOUSEMOVE\s*\(' -or
    $panelSourceText -notmatch 'MSG_WM_LBUTTONUP\s*\(' -or
    $panelSourceText -notmatch 'MSG_WM_CAPTURECHANGED\s*\(' -or
    $panelSourceText -notmatch 'MSG_WM_SETCURSOR\s*\(' -or
    $tableRowWindowBody.Value -notmatch
        '(?s)calculate_preserving_first\s*\(.*?' +
        'painted_rows\s*\(\s*layout\s*\)' -or
    $updateArtworkRequestsBody.Value -notmatch
        'table_row_window\s*\(\s*layout\s*\)' -or
    $cpuRowsBody.Value -notmatch
        'table_row_window\s*\(\s*layout\s*\)' -or
    $collectGpuRowsBody.Value -notmatch
        'table_row_window\s*\(\s*layout\s*\)' -or
    $gpuRowsBody.Value -notmatch
        'table_row_window\s*\(\s*layout\s*\)' -or
    $renderSceneBodyForRows.Value -notmatch
        'painted_rows\s*\(\s*layout\s*\)' -or
    $gpuPaintBodyForRows.Value -notmatch
        'painted_rows\s*\(\s*layout\s*\)' -or
    $visualRowBoundsBody.Value -notmatch
        '(?s)painted_rows\s*\(\s*layout\s*\).*?' +
        'visible_row_rect\s*\(' -or
    $marqueeCandidateBody.Value -notmatch
        'painted_rows\s*\(\s*layout\s*\)' -or
    $safeInvalidateVisualRowBody.Value -notmatch
        '(?s)painted_rows\s*\(\s*layout\s*\).*?' +
        'visual_row_bounds\s*\(' -or
    $panelSourceText -notmatch 'draw_splitter_grips\s*\(' -or
    $panelSourceText -notmatch 'gpu_draw_splitter_grips\s*\(' -or
    $moveSplitterBody.Value -notmatch
        'layout_policy::shifted_artwork_percent\s*\(' -or
    $moveSplitterBody.Value -notmatch
        'splitter_preview_percent_\s*=\s*requested' -or
    $moveSplitterBody.Value -notmatch
        'synchronize_mosaic_window\s*\(' -or
    $moveSplitterBody.Value -notmatch
        '(?s)schedule_interaction_commit\s*\(.*?' +
        'repaint_full_layout' -or
    $moveSplitterBody.Value -match $forbiddenSplitterDragWork -or
    $toolbarMoveBody.Value -notmatch
        'layout_policy::shifted_toolbar_height_dip\s*\(' -or
    $toolbarMoveBody.Value -notmatch
        'toolbar_splitter_preview_height_dip_\s*=\s*requested' -or
    $toolbarMoveBody.Value -notmatch
        '(?s)schedule_interaction_commit\s*\(.*?' +
        'repaint_toolbar.*?repaint_row_viewport' -or
    $toolbarMoveBody.Value -match $forbiddenToolbarPreviewWork -or
    $finishSplitterBody.Value -notmatch
        '(?s)if\s*\(\s*commit\s*&&\s*changed\s*\).*?' +
        'cache_policy::next_generation\s*\(.*?' +
        'schedule_artwork_request_update\s*\(' -or
    ([regex]::Matches(
        $finishSplitterBody.Value,
        'cache_policy::next_generation\s*\(').Count -ne 1) -or
    ([regex]::Matches(
        $finishSplitterBody.Value,
        'schedule_artwork_request_update\s*\(').Count -ne 1) -or
    $finishSplitterBody.Value -match
        $forbiddenSplitterDragWork.Replace(
            '|schedule_artwork_request_update', '') -or
    $finishToolbarSplitterBody.Value -notmatch
        '(?s)configuration_\.search_toolbar_height_dip\s*=.*?' +
        'toolbar_splitter_preview_height_dip_.*?' +
        'if\s*\(\s*commit\s*&&\s*changed\s*\).*?' +
        'clamp_first_visible\s*\(.*?' +
        'reveal_selected\s*\(.*?' +
        'cache_policy::next_generation\s*\(.*?' +
        'schedule_artwork_request_update\s*\(.*?' +
        'safe_invalidate_rect\s*\(\s*layout\.browser\s*\)' -or
    ([regex]::Matches(
        $finishToolbarSplitterBody.Value,
        'cache_policy::next_generation\s*\(').Count -ne 1) -or
    ([regex]::Matches(
        $finishToolbarSplitterBody.Value,
        'schedule_artwork_request_update\s*\(').Count -ne 1) -or
    $finishToolbarSplitterBody.Value -match
        $forbiddenToolbarCommitWork -or
    $artworkPresentationBody.Value -notmatch
        '(?s)splitter_artwork_fallback_active_.*?' +
        'splitter_committed_layout_' -or
    $interactionFullBody.Value -notmatch
        '(?s)repaint_full_layout.*?safe_invalidate\s*\(\s*\)' +
        '.*?return\s*;.*?repaint_stage' -or
    $interactionFullBody.Value -notmatch
        '(?s)repaint_toolbar.*?' +
        'safe_invalidate_rect\s*\(\s*current_layout\s*\(\s*\)' +
        '\.toolbar\s*\).*?repaint_row_viewport.*?' +
        'safe_invalidate_rect\s*\(\s*current_layout\s*\(\s*\)' +
        '\.rows\s*\)' -or
    $paintBody.Value -match 'synchronize_mosaic_window\s*\(') {
    throw 'Both direct splitters must preview through one bounded frame timer; the search splitter stays invisible but full-width draggable, clears search input at every DPI, paints at most one clipped tail without changing complete-row navigation, and each release advances artwork exactly once.'
}
$calculateColumnsPolicyBody = [regex]::Match(
    $layoutPolicyText,
    '(?s)inline\s+void\s+calculate_columns\s*\(.*?' +
        '(?=\r?\ninline\s+Rect\s+band_rect)')
$adjacentVisibleColumnsBody = [regex]::Match(
    $tableInteractionPolicyText,
    '(?s)constexpr\s+bool\s+adjacent_visible_columns\s*\(.*?' +
        '(?=\r?\ninline\s+SeparatorHit\s+find_separator)')
$findSeparatorPolicyBody = [regex]::Match(
    $tableInteractionPolicyText,
    '(?s)inline\s+SeparatorHit\s+find_separator\s*\(.*?' +
        '(?=\r?\ninline\s+ResizeResult\s+resize_adjacent)')
$effectiveVisibilityIndex =
    $calculateColumnsPolicyBody.Value.IndexOf(
        'columns.show_thumbnail && options.show_thumbnail')
$visibleColumnBudgetIndex =
    $calculateColumnsPolicyBody.Value.IndexOf(
        'visible_column_count(columns)')
$columnSeparatorAtBody = [regex]::Match(
    $panelSourceText,
    '(?s)layout_policy::ColumnSeparatorHit\s+column_separator_at\s*\(.*?' +
        '(?=\r?\n    static\s+bool\s+same_column_separator)')
$finishColumnDragBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+finish_column_drag\s*\(.*?' +
        '(?=\r?\n    void\s+finish_splitter_drag)')
$columnDragPreviewBody = [regex]::Match(
    $moveSplitterBody.Value,
    '(?s)if\s*\(\s*column_dragging_\s*\).*?' +
        '(?=\r?\n        if\s*\(\s*splitter_dragging_\s*\))')
$leftButtonDownBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+on_left_button_down\s*\(.*?' +
        '(?=\r?\n    void\s+on_left_button_double_click)')
$setCursorBody = [regex]::Match(
    $panelSourceText,
    '(?s)BOOL\s+on_set_cursor\s*\(.*?' +
        '(?=\r?\n    void\s+on_left_button_down)')
$cpuColumnSeparatorsBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+draw_column_separators\s*\(.*?' +
        '(?=\r?\n    void\s+draw_column_header)')
$gpuColumnSeparatorsBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+gpu_draw_column_separators\s*\(.*?' +
        '(?=\r?\n    bool\s+gpu_draw_column_header)')
$forbiddenColumnDragWork =
    'next_generation|request_artwork|schedule_artwork|' +
    'update_artwork_requests|request_current_projection_rebuild|' +
    'schedule_library_rebuild|load_configured_background'
if (-not $columnSeparatorAtBody.Success -or
    -not $calculateColumnsPolicyBody.Success -or
    -not $adjacentVisibleColumnsBody.Success -or
    -not $findSeparatorPolicyBody.Success -or
    $effectiveVisibilityIndex -lt 0 -or
    $visibleColumnBudgetIndex -lt 0 -or
    $effectiveVisibilityIndex -ge $visibleColumnBudgetIndex -or
    $layoutPolicyText -notmatch
        '(?s)struct\s+Options.*?' +
        'bool\s+show_thumbnail\s*=\s*true.*?' +
        'bool\s+show_year\s*=\s*true.*?' +
        'bool\s+show_tracks\s*=\s*true' -or
    $calculateColumnsPolicyBody.Value -notmatch
        'columns\.show_year\s*=\s*columns\.show_year\s*&&\s*' +
        'options\.show_year' -or
    $calculateColumnsPolicyBody.Value -notmatch
        'columns\.show_tracks\s*=\s*columns\.show_tracks\s*&&\s*' +
        'options\.show_tracks' -or
    $calculateColumnsPolicyBody.Value -notmatch
        '(?s)if\s*\(\s*!visible\s*\)\s*\{\s*' +
        'destination\s*=\s*empty_band_at\s*\(\s*cursor\s*\)\s*;' +
        '\s*return\s*;' -or
    $calculateLayoutBody.Value -notmatch
        'options\.show_thumbnail\s*=\s*configuration_\.show_thumbnails' -or
    $calculateLayoutBody.Value -notmatch
        'options\.show_year\s*=\s*configuration_\.show_year' -or
    $calculateLayoutBody.Value -notmatch
        'options\.show_tracks\s*=\s*configuration_\.show_track_count' -or
    $adjacentVisibleColumnsBody.Value -notmatch
        '(?s)!visibility\.values\[left_index\].*?' +
        '!visibility\.values\[right_index\].*?return\s+false' -or
    $adjacentVisibleColumnsBody.Value -notmatch
        '(?s)for\s*\(\s*auto\s+index\s*=\s*left_index\s*\+\s*1U.*?' +
        'if\s*\(\s*visibility\.values\[index\]\s*\)\s*\{' +
        '\s*return\s+false' -or
    $findSeparatorPolicyBody.Value -notmatch
        '(?s)if\s*\(\s*!visibility\.values\[index\]\s*\)\s*\{' +
        '\s*continue\s*;.*?previous\s*=\s*index' -or
    $layoutPolicyText -notmatch
        '(?s)ColumnSeparatorHit\s+column_separator_hit\s*\(.*?' +
        'find_separator\s*\(\s*table_column_bands\s*\(\s*layout\s*\)\s*,' +
        '\s*table_column_visibility\s*\(\s*layout\s*\)' -or
    $cpuColumnSeparatorsBody.Value -notmatch
        '(?s)!visibility\.values\[index\].*?continue\s*;.*?' +
        'previous\s*=\s*index' -or
    $gpuColumnSeparatorsBody.Value -notmatch
        '(?s)!visibility\.values\[index\].*?continue\s*;.*?' +
        'previous\s*=\s*index' -or
    -not $finishColumnDragBody.Success -or
    -not $columnDragPreviewBody.Success -or
    -not $leftButtonDownBody.Success -or
    -not $setCursorBody.Success -or
    -not $cpuColumnSeparatorsBody.Success -or
    -not $gpuColumnSeparatorsBody.Success -or
    $tableInteractionPolicyText -notmatch
        'column_count\s*=\s*static_cast<std::size_t>\s*\(' -or
    $tableInteractionPolicyText -notmatch
        'automatic_width_profile\s*=\s*0U' -or
    $tableInteractionPolicyText -notmatch
        'minimum_column_width_dip' -or
    $tableInteractionPolicyText -notmatch
        '(?s)requested_left\s*=\s*old_left\s*\+.*?delta_px' -or
    $tableInteractionPolicyText -notmatch
        '(?s)maximum_left\s*=\s*pair_pixels\s*-.*?' +
        'minimum_column_width_dip\[right_index\]' -or
    $tableInteractionPolicyText -notmatch
        '(?s)adjusted\.pixels\[left_index\].*?' +
        'adjusted\.pixels\[right_index\].*?' +
        'width_profile_from_pixels\s*\(\s*adjusted.*?' +
        'resolve_widths\s*\(' -or
    $tableInteractionPolicyText -match
        '\b(pair_weight|new_left_weight)\b' -or
    $layoutPolicyText -notmatch
        'column_separator_hit\s*\(' -or
    $layoutPolicyText -notmatch
        'preview_column_resize\s*\(' -or
    $calculateLayoutBody.Value -notmatch
        '(?s)column_dragging_.*?column_drag_preview_profile_.*?' +
        'configuration_\.table_column_width_profile' -or
    $columnSeparatorAtBody.Value -notmatch
        'layout_policy::column_separator_hit\s*\(' -or
    $columnDragPreviewBody.Value -notmatch
        'layout_policy::preview_column_resize\s*\(' -or
    $columnDragPreviewBody.Value -notmatch
        'DeferredEffect::\s*repaint_table' -or
    $columnDragPreviewBody.Value -match
        'repaint_full_layout|repaint_stage|' +
        $forbiddenColumnDragWork -or
    $finishColumnDragBody.Value -notmatch
        'configuration_\.table_column_width_profile\s*=' -or
    $finishColumnDragBody.Value -notmatch
        'safe_invalidate_rect\s*\(\s*layout\.column_header\s*\)' -or
    $finishColumnDragBody.Value -notmatch
        'safe_invalidate_rect\s*\(\s*layout\.rows\s*\)' -or
    $finishColumnDragBody.Value -match $forbiddenColumnDragWork -or
    $leftButtonDownBody.Value -notmatch
        '(?s)column_separator_at\s*\(.*?column_dragging_\s*=\s*true.*?' +
        'SetCapture\s*\(' -or
    $setCursorBody.Value -notmatch 'IDC_SIZEWE' -or
    $cpuColumnSeparatorsBody.Value -notmatch 'DrawLine\s*\(' -or
    $gpuColumnSeparatorsBody.Value -notmatch 'draw_line\s*\(') {
    throw 'Column separators must hit, preview, and commit a signed pixel-renormalized adjacent resize with DPI minima, table-only repaint, persistence, and identical CPU/GPU header affordances—never artwork or library work.'
}

$cancelExternalDragBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+cancel_splitter_drag_for_external_state\s*\(.*?' +
        '(?=\r?\n    void\s+finish_column_drag)')
$onSizeBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+on_size\s*\(.*?' +
        '(?=\r?\n    void\s+on_show_window)')
$onShowWindowBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+on_show_window\s*\(.*?' +
        '(?=\r?\n    LRESULT\s+on_dpi_changed)')
$onDpiChangedBody = [regex]::Match(
    $panelSourceText,
    '(?s)LRESULT\s+on_dpi_changed\s*\(.*?' +
        '(?=\r?\n    LRESULT\s+on_get_dialog_code)')
if (-not $cancelExternalDragBody.Success -or
    -not $onSizeBody.Success -or
    -not $onShowWindowBody.Success -or
    -not $onDpiChangedBody.Success -or
    $cancelExternalDragBody.Value -match
        '\breset_marquee\s*\(' -or
    $onSizeBody.Value -notmatch
        '(?s)cancel_splitter_drag_for_external_state\s*\(\s*\)\s*;' +
        '\s*reset_marquee\s*\(' -or
    $onShowWindowBody.Value -notmatch
        '(?s)if\s*\(\s*!shown\s*\)\s*\{.*?' +
        'cancel_splitter_drag_for_external_state\s*\(\s*\)\s*;' +
        '\s*reset_marquee\s*\(\s*false\s*,\s*false\s*\)' -or
    $onDpiChangedBody.Value -notmatch
        '(?s)cancel_splitter_drag_for_external_state\s*\(\s*\)\s*;' +
        '\s*reset_marquee\s*\(') {
    throw 'Drag cancellation must stay marquee-neutral; resize, hidden-window, and DPI lifecycle boundaries reset marquee explicitly after cancelling capture.'
}

$measureTitleExtentBody = [regex]::Match(
    $panelSourceText,
    '(?s)int\s+measure_title_extent\s*\(.*?' +
        '(?=\r?\n    struct\s+Columns)')
$trackTitleCellBody = [regex]::Match(
    $panelSourceText,
    '(?s)Gdiplus::RectF\s+track_title_cell\s*\(.*?' +
        '(?=\r?\n    MarqueeCandidate\s+' +
        'marquee_candidate_for_visual_row)')
$marqueeCandidateBody = [regex]::Match(
    $panelSourceText,
    '(?s)MarqueeCandidate\s+' +
        'marquee_candidate_for_visual_row\s*\(.*?' +
        '(?=\r?\n    MarqueeCandidate\s+' +
        'hovered_marquee_candidate)')
$hoveredMarqueeCandidateBody = [regex]::Match(
    $panelSourceText,
    '(?s)MarqueeCandidate\s+' +
        'hovered_marquee_candidate\s*\(.*?' +
        '(?=\r?\n    bool\s+same_marquee_candidate)')
$sameMarqueeCandidateBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+same_marquee_candidate\s*\(.*?' +
        '(?=\r?\n    void\s+refresh_marquee_owner)')
$refreshMarqueeOwnerBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+refresh_marquee_owner\s*\(.*?' +
        '(?=\r?\n    void\s+reset_marquee)')
$resetMarqueeBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+reset_marquee\s*\(.*?' +
        '(?=\r?\n    void\s+refresh_marquee_plan)')
$refreshMarqueeBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+refresh_marquee_plan\s*\(.*?' +
        '(?=\r?\n    bool\s+marquee_animates_row)')
$marqueeEligibilityBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+marquee_animates_row\s*\(.*?' +
        '(?=\r?\n    float\s+marquee_text_extent_px)')
$updateMarqueeHoverBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+update_marquee_hover\s*\(.*?' +
        '(?=\r?\n    void\s+track_splitter_leave)')
$cpuMarqueeBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+draw_title_with_marquee\s*\(.*?' +
        '(?=\r?\n    void\s+draw_rows)')
$cpuRowsBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+draw_rows\s*\(.*?' +
        '(?=\r?\n    Gdiplus::RectF\s+splitter_grip_bounds)')
$gpuMarqueeBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+gpu_draw_title_with_marquee\s*\(.*?' +
        '(?=\r?\n    bool\s+gpu_draw_rows)')
$gpuRowsBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+gpu_draw_rows\s*\(.*?' +
        '(?=\r?\n    bool\s+prepare_gpu_scene_resources)')
$moveExpandedTrackBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+move_expanded_track\s*\(.*?' +
        '(?=\r?\n    bool\s+focus_expanded_track)')
$focusExpandedTrackBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+focus_expanded_track\s*\(.*?' +
        '(?=\r?\n    std::uint64_t\s+selected_token)')
$selectRowMarqueeBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+select_row\s*\(.*?' +
        '(?=\r?\n    void\s+move_selection)')
$mouseWheelMarqueeBody = [regex]::Match(
    $panelSourceText,
    '(?s)BOOL\s+on_mouse_wheel\s*\(.*?' +
        '(?=\r?\n    drilldown::VisualRow\s+row_from_point)')
$mouseLeaveMarqueeBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+on_mouse_leave\s*\(.*?' +
        '(?=\r?\n    void\s+on_left_button_up)')
$applyInteractionBatchBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+apply_interaction_batch\s*\(.*?' +
        '(?=\r?\n    void\s+apply_settled_navigation_batch)')
$marqueeTargetBody = [regex]::Match(
    $tableInteractionPolicyText,
    '(?s)struct\s+MarqueeTarget\s*\{.*?' +
        '(?=\r?\nconstexpr\s+MarqueeTarget\s+' +
        'choose_marquee_target)')
$chooseMarqueeTargetBody = [regex]::Match(
    $tableInteractionPolicyText,
    '(?s)constexpr\s+MarqueeTarget\s+choose_marquee_target\s*\(.*?' +
        '(?=\r?\nclass\s+MarqueeState)')
$marqueeTargetValidBody = [regex]::Match(
    $marqueeTargetBody.Value,
    '(?s)constexpr\s+bool\s+valid\s*\(\s*\)\s*const\s+noexcept' +
        '\s*\{.*?\r?\n\s*\}')
$marqueeTargetIdentityFields = @(
    'source',
    'item',
    'stable_album_token',
    'track_index',
    'row',
    'text_extent_px',
    'viewport_extent_px'
)
foreach ($field in $marqueeTargetIdentityFields) {
    if ($marqueeTargetBody.Value -notmatch
            ('\b' + [regex]::Escape($field) + '\b')) {
        throw "Marquee target identity is missing: $field"
    }
}
$refreshSameIndex =
    $refreshMarqueeOwnerBody.Value.IndexOf('same_marquee_candidate')
$refreshMeasureIndex =
    $refreshMarqueeOwnerBody.Value.IndexOf('measure_title_extent')
$forbiddenMarqueeContainers =
    '(?s)(?:std::)?(?:vector|deque|list|map|unordered_map)\s*<' +
    '[^;]{0,240}\bMarquee(?:State|Plan|Target)\b|' +
    '(?:std::)?array\s*<\s*Marquee(?:State|Plan|Target)\b|' +
    '\bMarquee(?:State|Plan|Target)\s+\w+\s*\['
$forbiddenMarqueeTimers =
    '\bk_marquee\w*timer\b|\bmarquee\w*timer\w*\b'
if (-not $measureTitleExtentBody.Success -or
    -not $trackTitleCellBody.Success -or
    -not $marqueeCandidateBody.Success -or
    -not $hoveredMarqueeCandidateBody.Success -or
    -not $sameMarqueeCandidateBody.Success -or
    -not $refreshMarqueeOwnerBody.Success -or
    -not $resetMarqueeBody.Success -or
    -not $refreshMarqueeBody.Success -or
    -not $marqueeEligibilityBody.Success -or
    -not $updateMarqueeHoverBody.Success -or
    -not $cpuMarqueeBody.Success -or
    -not $cpuRowsBody.Success -or
    -not $gpuMarqueeBody.Success -or
    -not $gpuRowsBody.Success -or
    -not $applyInteractionBatchBody.Success -or
    -not $marqueeTargetBody.Success -or
    -not $chooseMarqueeTargetBody.Success -or
    -not $marqueeTargetValidBody.Success -or
    $tableInteractionPolicyText -notmatch
        'default_marquee_hover_delay_ms\s*=\s*800' -or
    $tableInteractionPolicyText -notmatch
        '(?s)marquee_hover_delay_ms\s*\{\{.*?\b800\b.*?\b1100\b' -or
    ([regex]::Matches(
        $tableInteractionPolicyText,
        '\bclass\s+MarqueeState\b').Count -ne 1) -or
    ([regex]::Matches(
        $tableInteractionPolicyText,
        '\bstruct\s+MarqueePlan\b').Count -ne 1) -or
    $tableInteractionPolicyText -notmatch
        '(?s)enum\s+class\s+MarqueeSource.*?' +
        '\bnone\b.*?\bhighlighted\b.*?\bhovered\b' -or
    $tableInteractionPolicyText -notmatch
        '(?s)enum\s+class\s+MarqueeItem.*?' +
        '\bnone\b.*?\balbum\b.*?\btrack\b' -or
    $marqueeTargetValidBody.Value -match
        'text_extent_px|viewport_extent_px|overflow' -or
    $chooseMarqueeTargetBody.Value -notmatch
        'return\s+hovered\.valid\s*\(\s*\)\s*\?' +
        '\s*hovered\s*:\s*highlighted\s*;' -or
    $tableInteractionPolicyText -notmatch
        '(?s)overflow_px_\s*<=\s*0.*?return\s+result' -or
    $tableInteractionPolicyText -notmatch
        '(?s)elapsed\s*<\s*delay.*?waiting_for_dwell\s*=\s*true.*?' +
        'return\s+result.*?animating\s*=\s*true' -or
    ([regex]::Matches(
        $panelSourceText,
        'table_interaction::MarqueeState\s+marquee_state_').Count -ne 1) -or
    ([regex]::Matches(
        $panelSourceText,
        'table_interaction::MarqueePlan\s+marquee_plan_').Count -ne 1) -or
    ([regex]::Matches(
        $panelSourceText,
        '\bMeasureString\s*\(').Count -ne 1) -or
    ([regex]::Matches(
        $measureTitleExtentBody.Value,
        '\bMeasureString\s*\(').Count -ne 1) -or
    ([regex]::Matches(
        $panelSourceText,
        'gpu_scene_resources_\.measure_text_width\s*\(').Count -ne 1) -or
    ([regex]::Matches(
        $measureTitleExtentBody.Value,
        'gpu_scene_resources_\.measure_text_width\s*\(').Count -ne 1) -or
    $measureTitleExtentBody.Value -notmatch
        '(?s)int\s+extent\s*=\s*' +
        'gpu_scene_resources_\.measure_text_width\s*\(.*?' +
        'Gdiplus::StringFormatFlagsNoWrap.*?' +
        'graphics\.MeasureString\s*\(.*?' +
        'extent\s*=\s*std::max\s*\(\s*extent\s*,' -or
    ([regex]::Matches(
        $refreshMarqueeOwnerBody.Value,
        '\bmeasure_title_extent\s*\(').Count -ne 1) -or
    $refreshSameIndex -lt 0 -or
    $refreshMeasureIndex -lt 0 -or
    $refreshSameIndex -ge $refreshMeasureIndex -or
    $measureTitleExtentBody.Value -match '\b(?:for|while)\s*\(' -or
    $refreshMarqueeOwnerBody.Value -match '\b(?:for|while)\s*\(' -or
    $marqueeCandidateBody.Value -match '\b(?:for|while)\s*\(' -or
    $updateMarqueeHoverBody.Value -notmatch
        '(?s)marquee_pointer_inside_\s*=\s*true.*?' +
        'schedule_interaction_commit\s*\(.*?' +
        'DeferredEffect::.*?refresh_marquee_owner' -or
    $hoveredMarqueeCandidateBody.Value -notmatch
        '(?s)RowKind::album.*?ColumnId::album' -or
    $hoveredMarqueeCandidateBody.Value -notmatch
        'track_title_cell\s*\(' -or
    $marqueeCandidateBody.Value -notmatch
        '(?s)MarqueeItem::album.*?album->album' -or
    $marqueeCandidateBody.Value -notmatch
        '(?s)MarqueeItem::track.*?track_index\s*=\s*mapped\.track.*?' +
        'track\.title' -or
    $marqueeCandidateBody.Value -notmatch 'track_title_cell\s*\(' -or
    $refreshMarqueeOwnerBody.Value -notmatch
        '(?s)MarqueeSource::highlighted.*?' +
        'selected_visual_row\s*\(\s*\)' -or
    $refreshMarqueeOwnerBody.Value -notmatch
        'choose_marquee_target\s*\(' -or
    $refreshMarqueeOwnerBody.Value -notmatch
        'hovered\.target\.valid\s*\(\s*\)\s*\?' -or
    $refreshMarqueeBody.Value -notmatch
        'configuration_\.marquee_hover_delay_ms' -or
    $refreshMarqueeBody.Value -notmatch
        'safe_invalidate_visual_row\s*\(' -or
    $marqueeEligibilityBody.Value -notmatch
        '(?s)marquee_plan_\.animating.*?' +
        'marquee_state_\.row\s*\(\s*\)\s*==\s*visual_row.*?' +
        'stable_album_token\s*\(\s*\)\s*==\s*stable_album_token.*?' +
        'item\s*\(\s*\)\s*==\s*item.*?' +
        'track_index\s*\(\s*\)\s*==\s*track_index.*?' +
        'overflow_px\s*\(\s*\)\s*>\s*0' -or
    $cpuMarqueeBody.Value -notmatch 'marquee_animates_row\s*\(' -or
    $gpuMarqueeBody.Value -notmatch 'marquee_animates_row\s*\(' -or
    $cpuMarqueeBody.Value -notmatch
        '(?s)SetClip\s*\(\s*cell.*?' +
        'cell\.X\s*-\s*marquee_plan_\.offset_px.*?' +
        'marquee_text_extent_px\s*\(\s*cell\.Width\s*\)\s*\+\s*safety' -or
    $gpuMarqueeBody.Value -notmatch
        '(?s)PushAxisAlignedClip\s*\(\s*d2d_rect\s*\(\s*cell\s*\).*?' +
        'cell\.X\s*-\s*marquee_plan_\.offset_px.*?' +
        'marquee_text_extent_px\s*\(\s*cell\.Width\s*\)\s*\+\s*safety.*?' +
        'PopAxisAlignedClip\s*\(' -or
    $cpuRowsBody.Value -notmatch
        '(?s)RowKind::track.*?track_title_cell\s*\(.*?' +
        'draw_title_with_marquee\s*\(' -or
    $gpuRowsBody.Value -notmatch
        '(?s)RowKind::track.*?track_title_cell\s*\(.*?' +
        'gpu_draw_title_with_marquee\s*\(' -or
    $cpuMarqueeBody.Value -match 'MeasureString|measure_title_extent' -or
    $gpuMarqueeBody.Value -match 'MeasureString|measure_title_extent' -or
    $cpuRowsBody.Value -match 'MeasureString|measure_title_extent' -or
    $gpuRowsBody.Value -match 'MeasureString|measure_title_extent' -or
    $paintBody.Value -match 'MeasureString|measure_title_extent' -or
    ([regex]::Matches(
        $interactionPolicyText,
        '\brefresh_marquee_owner\s*=\s*1U\s*<<\s*10U').Count -ne 1) -or
    ([regex]::Matches(
        $applyInteractionBatchBody.Value,
        'refresh_marquee_owner\s*\(').Count -ne 1) -or
    $applyInteractionBatchBody.Value -notmatch
        '(?s)DeferredEffect::\s*refresh_marquee_owner.*?' +
        'refresh_marquee_owner\s*\(\s*current_layout\s*\(\s*\)\s*\)' -or
    ([regex]::Matches(
        $panelSourceText,
        'constexpr\s+UINT_PTR\s+k_animation_timer\s*=').Count -ne 1) -or
    $panelSourceText -match $forbiddenMarqueeContainers -or
    $tableInteractionPolicyText -match $forbiddenMarqueeContainers -or
    $panelSourceText -match $forbiddenMarqueeTimers -or
    $tableInteractionPolicyText -match $forbiddenMarqueeTimers -or
    $panelSourceText -notmatch 'L"Title scroll delay"' -or
    $panelSourceText -notmatch
        '(?s)configuration_\.marquee_hover_delay_ms\s*!=\s*requested.*?' +
        'menu_policy::marquee_timing' -or
    $configurationSetterBody.Value -notmatch
        '(?s)if\s*\(\s*work\.reset_marquee\s*\).*?' +
        'reset_marquee\s*\(.*?' +
        'DeferredEffect::.*?refresh_marquee_owner') {
    throw 'Exactly one generalized marquee owner must resolve hovered-first (including fitting hover) then highlighted selected_visual_row album/track identity; measure its sole changed target once outside paint, coalesce through refresh_marquee_owner, and draw identical clipped CPU/GPU offsets on the shared animation timer with no per-row state or scans.'
}
if (-not $selectRowMarqueeBody.Success -or
    -not $moveExpandedTrackBody.Success -or
    -not $focusExpandedTrackBody.Success -or
    -not $mouseWheelMarqueeBody.Success -or
    -not $mouseLeaveMarqueeBody.Success -or
    $selectRowMarqueeBody.Value -notmatch
        '(?s)synchronize_album_art_backdrop_target\s*\(\s*\).*?' +
        'schedule_interaction_commit\s*\(.*?' +
        'DeferredEffect::refresh_marquee_owner' -or
    $moveExpandedTrackBody.Value -notmatch
        '(?s)before\.focused_track\s*!=\s*' +
        'drilldown_state_\.focused_track.*?' +
        'schedule_interaction_commit\s*\(.*?' +
        'DeferredEffect::\s*refresh_marquee_owner' -or
    $focusExpandedTrackBody.Value -notmatch
        '(?s)drilldown_state_\.focused_track\s*=\s*track\s*;.*?' +
        'schedule_interaction_commit\s*\(.*?' +
        'DeferredEffect::\s*refresh_marquee_owner' -or
    $mouseWheelMarqueeBody.Value -notmatch
        '(?s)wheel\.first_row\s*!=\s*first_visible_row_.*?' +
        'first_visible_row_\s*=\s*wheel\.first_row.*?' +
        'schedule_interaction_commit\s*\(.*?' +
        'DeferredEffect::\s*refresh_marquee_owner' -or
    $mouseLeaveMarqueeBody.Value -notmatch
        '(?s)marquee_pointer_inside_\s*=\s*false\s*;.*?' +
        'schedule_interaction_commit\s*\(.*?' +
        'DeferredEffect::\s*refresh_marquee_owner') {
    throw 'Every marquee authority transition must coalesce one owner refresh: selected-album replacement, expanded-track movement/direct focus, wheel viewport movement, and mouse-leave fallback to the highlighted row.'
}
if (-not $visibleStageRowsBody.Success -or
    -not $cpuMosaicBody.Success -or
    -not $collectGpuStageBody.Success -or
    -not $gpuMosaicBody.Success -or
    -not $stageHitBody.Success -or
    $mosaicPolicyText -notmatch
        'maximum_visible_covers\s*=\s*64U' -or
    $mosaicPolicyText -notmatch 'prefetch_radius\s*=\s*48U' -or
    $mosaicPolicyText -notmatch 'stable_window_first\s*\(' -or
    $mosaicPolicyText -notmatch
        '(?s)paint_item_at\s*\(.*?' +
        'paint_index\s*\+\s*1U\s*==\s*count.*?' +
        'return\s+selected_index' -or
    $mosaicPolicyText -notmatch
        '(?s)hit_row\s*\(.*?selected_index.*?' +
        'return\s+selected\s*;.*?for\s*\(' -or
    $mosaicPolicyText -notmatch 'selection_lift' -or
    $panelSourceText -notmatch
        'std::size_t\s+mosaic_window_first_' -or
    $visibleStageRowsBody.Value -notmatch 'plan\.row_at\s*\(' -or
    $cpuMosaicBody.Value -notmatch 'plan\.paint_row_at\s*\(' -or
    $collectGpuStageBody.Value -notmatch 'plan\.row_at\s*\(' -or
    $gpuMosaicBody.Value -notmatch 'plan\.paint_row_at\s*\(' -or
    $stageHitBody.Value -notmatch 'mosaic_plan\s*\(.*?\)\.hit_row') {
    throw 'Mosaic Wall must retain a row-stable 64-cover window, a bounded 48-cover prefetch radius, selected-last paint, selected-first hit testing, and identical bounded consumers in request, CPU, and GPU paths.'
}

$singleCoverBoundsBody = [regex]::Match(
    $panelSourceText,
    '(?s)Gdiplus::RectF\s+single_cover_bounds\s*\(.*?' +
        '(?=\r?\n    void\s+synchronize_mosaic_window)')
$artworkKeyBody = [regex]::Match(
    $panelSourceText,
    '(?s)ArtworkCacheRuntime::Key\s+artwork_key_for_row\s*\(.*?' +
        '(?=\r?\n    bool\s+album_art_backdrop_selected)')
$cpuSingleCoverBody = [regex]::Match(
    $panelSourceText,
    '(?s)void\s+draw_single_cover\s*\(.*?' +
        '(?=\r?\n    void\s+draw_mosaic)')
$gpuSingleCoverBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+gpu_draw_single_cover\s*\(.*?' +
        '(?=\r?\n    bool\s+gpu_draw_mosaic)')
if (-not $singleCoverBoundsBody.Success -or
    -not $artworkKeyBody.Success -or
    -not $cpuSingleCoverBody.Success -or
    -not $gpuSingleCoverBody.Success -or
    $artworkSizePolicyText -notmatch
        '(?s)std::array<int,\s*7>\s+single_cover_size_percent\s*\{' +
        '.*?40.*?50.*?60.*?70.*?80.*?90.*?100' -or
    $artworkSizePolicyText -notmatch
        'default_single_cover_size_percent\s*=\s*100' -or
    $artworkSizePolicyText -notmatch
        'single_cover_display_extent\s*\(' -or
    $singleCoverBoundsBody.Value -notmatch
        'artwork_size::stage_metrics\s*\(' -or
    $singleCoverBoundsBody.Value -notmatch
        'artwork_size::single_cover_display_extent\s*\(' -or
    $singleCoverBoundsBody.Value -notmatch
        'configuration_\.single_cover_size_percent' -or
    $cpuSingleCoverBody.Value -notmatch
        'single_cover_bounds\s*\(\s*layout\s*\)' -or
    $gpuSingleCoverBody.Value -notmatch
        'single_cover_bounds\s*\(\s*layout\s*\)' -or
    $stageHitBody.Value -notmatch
        'single_cover_bounds\s*\(\s*layout\s*\)' -or
    $artworkKeyBody.Value -notmatch
        'artwork_size::stage_metrics\s*\(' -or
    $artworkKeyBody.Value -match
        'single_cover_size_percent|single_cover_display_extent') {
    throw 'All seven Single Cover presets must change only CPU/GPU draw and hit bounds; the cache/decode key must retain the established maximum 100% stage target.'
}
if (-not $cpuBackdropBody.Success -or
    -not $cpuStageBackgroundBody.Success -or
    -not $cpuAspectFillBody.Success -or
    -not $gpuStageBackgroundBody.Success -or
    $backgroundPolicyText -notmatch 'struct\s+CompositionPlan' -or
    $backgroundPolicyText -notmatch 'draw_custom_raster' -or
    $backgroundPolicyText -notmatch 'draw_album_art' -or
    $backgroundPolicyText -notmatch 'tint_alpha' -or
    $backgroundPolicyText -notmatch 'scrim_alpha' -or
    $backgroundPolicyText -notmatch 'glass_alpha' -or
    $backgroundPolicyText -match 'vignette' -or
    $cpuBackdropBody.Value -notmatch
        'draw_image_aspect_fill_cpu\s*\(' -or
    $cpuAspectFillBody.Value -notmatch 'graphics\.DrawImage\s*\(' -or
    $cpuAspectFillBody.Value -notmatch
        'InterpolationModeHighQualityBilinear' -or
    ($cpuBackdropBody.Value + $cpuAspectFillBody.Value) -match
        'ImageAttributes|ColorMatrix|opacity|' +
        'CompositingQualityHighSpeed|SmoothingModeHighSpeed|' +
        'InterpolationModeBilinear|PixelOffsetModeHighSpeed' -or
    $cpuStageBackgroundBody.Value -notmatch 'draw_custom_raster' -or
    $cpuStageBackgroundBody.Value -notmatch 'draw_album_art' -or
    $cpuStageBackgroundBody.Value -notmatch 'tint_alpha' -or
    $cpuStageBackgroundBody.Value -notmatch 'scrim_alpha' -or
    $cpuStageBackgroundBody.Value -notmatch 'glass_alpha' -or
    $cpuStageBackgroundBody.Value -match
        'DrawLine|DrawEllipse|vignette' -or
    $gpuStageBackgroundBody.Value -notmatch 'draw_album_art' -or
    $gpuStageBackgroundBody.Value -notmatch
        '(?s)draw_bitmap_aspect_fill\s*\(.*?,\s*1\.0F\s*\)' -or
    $gpuStageBackgroundBody.Value -notmatch 'tint_alpha' -or
    $gpuStageBackgroundBody.Value -notmatch 'scrim_alpha' -or
    $gpuStageBackgroundBody.Value -notmatch 'glass_alpha' -or
    $gpuStageBackgroundBody.Value -match
        'draw_line|draw_ellipse|vignette') {
    throw 'The clean background must compose full-strength authoritative album artwork or retained custom media with bounded tint, scrim, and glass overlays, without geometric bars, vignettes, or per-paint opacity machinery.'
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
$diagnosticsPolicyText =
    Get-Content -LiteralPath $diagnosticsPolicy -Raw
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
$playContextTargetBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool\s+play_context_target\s*\(.*?' +
        '(?=\r?\n    bool\s+enqueue_context_target)')
$projectionCommitBody = [regex]::Match(
    $panelSourceText,
    '(?s)void commit_projection_bundle\s*\(.*?' +
        '(?=\r?\n    std::size_t runtime_index_for_track\s*\()')
$playCase = [regex]::Match(
    $contextMenuBody.Value,
    '(?s)case Command::play:.*?(?=case Command::enqueue:)')
$enqueueCase = [regex]::Match(
    $contextMenuBody.Value,
    '(?s)case Command::enqueue:.*?(?=case Command::single_cover:)')
$sortCases = [regex]::Match(
    $contextMenuBody.Value,
    '(?s)case Command::sort_ascending:.*?' +
        '(?=case Command::follow_selection:)')
$wrapCase = [regex]::Match(
    $contextMenuBody.Value,
    '(?s)case Command::wrap:.*?' +
        '(?=case Command::background_artwork:)')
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
    -not $playContextTargetBody.Success -or
    -not $projectionCommitBody.Success -or
    -not $playCase.Success -or
    -not $enqueueCase.Success -or
    -not $sortCases.Success -or
    -not $wrapCase.Success -or
    -not $rebuildCase.Success -or
    -not $viewModeBody.Success -or
    -not $chooseBackgroundBody.Success -or
    $menuPolicyText -notmatch 'enum class Command' -or
    $menuPolicyText -notmatch 'std::array<TopologyItem,\s*29>' -or
    $menuPolicyText -notmatch 'fixed_commands_are_unique' -or
    $menuPolicyText -notmatch 'command_ranges_are_disjoint' -or
    $menuPolicyText -notmatch 'struct Effects' -or
    $menuPolicyText -notmatch 'full_layout_and_artwork' -or
    $menuPolicyText -notmatch 'is_presentation_command' -or
    $menuPolicyText -notmatch 'Command::single_cover' -or
    $menuPolicyText -notmatch 'Command::mosaic' -or
    $menuPolicyText -notmatch 'Command::background_artwork' -or
    $menuPolicyText -notmatch 'Command::background_custom' -or
    $menuPolicyText -notmatch 'is_glass_command' -or
    $menuPolicyText -notmatch 'Command::glass_value_base' -or
    $menuPolicyText -match
        'Command::(spotlight|binder|flow|shelf|background_album)' -or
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
        'AppendMenu\s*\(\s*menu,\s*' +
        'context_target_available\s*\?\s*MF_STRING\s*:\s*MF_GRAYED,\s*' +
        'command_id\s*\(\s*Command::play\s*\).*?' +
        'context_track\s*\?\s*L"Play selected album from this track"\s*' +
        ':\s*L"Play selected album"\s*\).*?' +
        'AppendMenu\s*\(\s*menu,\s*MF_SEPARATOR.*?' +
        'AppendMenu\s*\(\s*menu,\s*' +
        'context_target_available\s*\?\s*MF_STRING\s*:\s*MF_GRAYED,\s*' +
        'command_id\s*\(\s*Command::native_actions\s*\),\s*' +
        'L"foobar2000 actions\.\.\."\s*\)' -or
    $contextMenuBody.Value -match
        '\bmedia_menu\b|L"More foobar2000 actions\.\.\."' -or
    $playContextTargetBody.Value -notmatch
        '(?s)playlist_insert_items\s*\(.*?target\.album_items' -or
    $playContextTargetBody.Value -notmatch
        '(?s)playlist_execute_default_action\s*\(.*?' +
        'target\.start_track\s*\)' -or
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
$gpuTestSource = Join-Path $workspace 'tests\gpu_render_bridge_tests.cpp'
$interactionPerformanceTest = Join-Path $workspace `
    'tests\library_interaction_performance_policy_tests.cpp'
$componentProject = Join-Path $workspace `
    'src\foo_library_visualizer\foo_library_visualizer.vcxproj'
$gpuHeaderText = Get-Content -LiteralPath $gpuHeader -Raw
$gpuSourceText = Get-Content -LiteralPath $gpuSource -Raw
$gpuSceneHeaderText =
    Get-Content -LiteralPath $gpuSceneHeader -Raw
$gpuSceneSourceText =
    Get-Content -LiteralPath $gpuSceneSource -Raw
$gpuTestSourceText =
    Get-Content -LiteralPath $gpuTestSource -Raw
$interactionPerformanceTestText =
    Get-Content -LiteralPath $interactionPerformanceTest -Raw
$componentProjectText =
    Get-Content -LiteralPath $componentProject -Raw
$directWriteMetricCheckMessages = @(
    'empty DirectWrite measurement is zero without cache admission',
    'non-finite DirectWrite sizes fail closed without cache admission',
    'Latin DirectWrite measurement is positive and longer text is wider',
    'Unicode emoji and combining sequences produce a bounded positive width',
    'same-size DirectWrite measurements share one production text format',
    'repeated DirectWrite measurement is stable and allocation-bounded by the format cache',
    'finite hostile and extreme-DPI sizes clamp to bounded measurements'
)
if ($directWriteMetricCheckMessages.Count -ne 7) {
    throw 'The focused GPU suite must retain exactly seven DirectWrite metric checks.'
}
foreach ($message in $directWriteMetricCheckMessages) {
    if ($gpuTestSourceText.IndexOf(
            '"' + $message + '"',
            [StringComparison]::Ordinal) -lt 0) {
        throw "The focused GPU suite is missing a DirectWrite metric check: $message"
    }
}
$gpuPrepareTextBody = [regex]::Match(
    $gpuSceneSourceText,
    '(?s)bool\s+GpuSceneResources::prepare_text\s*\(.*?' +
        '(?=\r?\nint\s+GpuSceneResources::measure_text_width)')
$gpuMeasureTextWidthBody = [regex]::Match(
    $gpuSceneSourceText,
    '(?s)int\s+GpuSceneResources::measure_text_width\s*\(.*?' +
        '(?=\r?\nIDWriteTextFormat\*\s+' +
        'GpuSceneResources::find_text_format)')
if (-not $gpuPrepareTextBody.Success -or
    -not $gpuMeasureTextWidthBody.Success -or
    $gpuSceneHeaderText -notmatch
        'int\s+measure_text_width\s*\(' -or
    $gpuPrepareTextBody.Value -notmatch
        '(?s)text_formats_\.size\s*\(\s*\)\s*>=\s*' +
        'max_text_formats.*?' +
        'SetWordWrapping\s*\(\s*' +
        'DWRITE_WORD_WRAPPING_NO_WRAP\s*\)' -or
    $gpuMeasureTextWidthBody.Value -notmatch
        '(?s)text\.size\s*\(\s*\)\s*>.*?' +
        'std::numeric_limits<UINT32>::max\s*\(\s*\).*?' +
        'prepare_text\s*\(\s*pixel_size\s*,\s*' +
        'GpuTextAlignment::leading\s*,\s*semibold\s*\).*?' +
        'find_text_format\s*\(\s*pixel_size\s*,\s*' +
        'GpuTextAlignment::leading\s*,\s*semibold\s*\).*?' +
        'Microsoft::WRL::ComPtr<IDWriteTextLayout>\s+layout.*?' +
        'constexpr\s+float\s+measurement_extent\s*=\s*' +
        '1048576\.0F.*?CreateTextLayout\s*\(.*?' +
        'measurement_extent\s*,\s*measurement_extent\s*,.*?' +
        'GetMetrics\s*\(\s*&metrics\s*\).*?' +
        'metrics\.widthIncludingTrailingWhitespace' -or
    ([regex]::Matches(
        $gpuMeasureTextWidthBody.Value,
        'CreateTextLayout\s*\(').Count -ne 1) -or
    $gpuMeasureTextWidthBody.Value -match
        'target_|solid_brush_|prepare_target|' +
        'ID2D1RenderTarget|\b(?:Draw|BeginDraw|EndDraw)\w*\s*\(' -or
    $gpuPrepareTextBody.Value -match
        'target_|solid_brush_|prepare_target|ID2D1RenderTarget') {
    throw 'Marquee acquisition must measure the maximum of GDI+ and a bounded no-wrap DirectWrite layout; the DirectWrite metric may use only the fixed text-format cache and must not depend on a render target or draw call.'
}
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
        '(?s)if\s*\(\s*!logical_frame_complete\s*\|\|\s*' +
        'FAILED\(result\)\s*\)\s*\{\s*discard_device_resources' -or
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
$cpuArtworkFrameBody = [regex]::Match(
    $panelSourceText,
    '(?s)void draw_cover\s*\(.*?' +
        '(?=\r?\n    bool draw_album_art_backdrop_cpu\s*\()')
$gpuArtworkFrameBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool gpu_draw_cover\s*\(.*?' +
        '(?=\r?\n    bool gpu_draw_stage_background\s*\()')
$frameMetricNames = @(
    'ambient_spread',
    'ambient_offset_y',
    'contact_spread',
    'contact_offset_y',
    'edge_width',
    'selection_halo_spread',
    'selection_halo_width',
    'selection_lift'
)
foreach ($metric in $frameMetricNames) {
    if ($frameStylePolicyText -notmatch
            ('\b' + [regex]::Escape($metric) + '\b')) {
        throw "Artwork frame policy is missing metric: $metric"
    }
}
$frameConfigurationPattern =
    '(?s)frame_style::resolve\s*\(.*?' +
    'configuration_\.artwork_border_weight.*?' +
    'configuration_\.artwork_shadow_depth.*?' +
    'configuration_\.artwork_border_tone'
if (-not $cpuArtworkFrameBody.Success -or
    -not $gpuArtworkFrameBody.Success -or
    $frameStylePolicyText -notmatch 'struct\s+FramePlan\s+final' -or
    $frameStylePolicyText -notmatch 'inline\s+FramePlan\s+resolve\s*\(' -or
    $frameStylePolicyText -notmatch 'enum\s+class\s+BorderWeight' -or
    $frameStylePolicyText -notmatch 'enum\s+class\s+ShadowDepth' -or
    $frameStylePolicyText -notmatch 'enum\s+class\s+BorderTone' -or
    $frameStylePolicyText -notmatch
        'std::is_trivially_copyable_v<FramePlan>' -or
    $panelSourceText -notmatch 'CpuArtworkFrameResources' -or
    $cpuArtworkFrameBody.Value -notmatch $frameConfigurationPattern -or
    $gpuArtworkFrameBody.Value -notmatch $frameConfigurationPattern -or
    $cpuArtworkFrameBody.Value -notmatch
        'const\s+auto&\s+metrics\s*=\s*frame_plan\.geometry' -or
    $gpuArtworkFrameBody.Value -notmatch
        'const\s+auto&\s+metrics\s*=\s*frame_plan\.geometry' -or
    $cpuArtworkFrameBody.Value -notmatch
        'frame_plan\.draw_ambient_shadow' -or
    $cpuArtworkFrameBody.Value -notmatch
        'frame_plan\.draw_contact_shadow' -or
    $cpuArtworkFrameBody.Value -notmatch
        'frame_plan\.draw_selection_halo' -or
    $cpuArtworkFrameBody.Value -notmatch 'frame_plan\.draw_edge' -or
    $cpuArtworkFrameBody.Value -notmatch 'fill_round_cached' -or
    $cpuArtworkFrameBody.Value -notmatch 'stroke_round_cached' -or
    $gpuArtworkFrameBody.Value -notmatch
        'frame_plan\.draw_ambient_shadow' -or
    $gpuArtworkFrameBody.Value -notmatch
        'frame_plan\.draw_contact_shadow' -or
    $gpuArtworkFrameBody.Value -notmatch
        'frame_plan\.draw_selection_halo' -or
    $gpuArtworkFrameBody.Value -notmatch 'frame_plan\.draw_edge' -or
    $gpuArtworkFrameBody.Value -notmatch 'fill_rounded_rectangle' -or
    $gpuArtworkFrameBody.Value -notmatch 'draw_rounded_rectangle' -or
    $frameStylePolicyText -match
        '\b(glow_width|highlight_width|depth_width)\b' -or
    $panelSourceText -match
        'metrics\.(glow_width|highlight_width|depth_width)') {
    throw 'Every border weight, cast-shadow depth, and tone must resolve to one trivial shared FramePlan used identically by bounded native Direct2D and cached GDI+ primitives.'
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
        'bool gpu_exact_album_backdrop_frame_ready\s*\(')
$gpuExactBackdropReadyBody = [regex]::Match(
    $panelSourceText,
    '(?s)bool gpu_exact_album_backdrop_frame_ready\s*\(.*?' +
        'bool gpu_draw_image_contained\s*\(')
$gpuDrawBody = [regex]::Match(
    $gpuSourceText,
    '(?s)bool GpuRenderBridge::draw_bitmap_region\s*\(.*?' +
        'const wchar_t\* GpuRenderBridge::backend_name')
$renderSceneBody = [regex]::Match(
    $panelSourceText,
    '(?s)void render_scene\s*\(.*?' +
        'struct GpuArtworkFrameEntry')
$cpuRecoveryBody = [regex]::Match(
    $gpuTestSourceText,
    '(?s)auto cpu_attempt\s*=.*?' +
        'auto note_budget')
$gpuTargetPrepareIndex =
    $tryGpuBody.Value.IndexOf(
        'gpu_renderer_.prepare_frame_resources(')
$gpuFullRedrawQueryIndex =
    $tryGpuBody.Value.IndexOf(
        'prepared_frame_requires_full_redraw(')
$gpuEffectiveDirtyIndex =
    $tryGpuBody.Value.IndexOf('paint_policy::effective_dirty(')
$gpuStageCollectIndex =
    $tryGpuBody.Value.IndexOf('collect_gpu_stage_artwork(')
$gpuExactBackdropReadyIndex =
    $tryGpuBody.Value.IndexOf('gpu_exact_album_backdrop_frame_ready(')
$gpuRowCollectIndex =
    $tryGpuBody.Value.IndexOf('collect_gpu_row_artwork(')
$gpuPrepareIndex =
    $tryGpuBody.Value.IndexOf('prepare_gpu_frame_resources(')
$gpuBeginIndex = $tryGpuBody.Value.IndexOf('begin_frame(')
if (-not $tryGpuBody.Success -or
    -not $prepareGpuBody.Success -or
    -not $addGpuArtworkBody.Success -or
    -not $gpuArtworkLookupBody.Success -or
    -not $gpuExactBackdropReadyBody.Success -or
    -not $gpuDrawBody.Success -or
    -not $renderSceneBody.Success -or
    -not $cpuRecoveryBody.Success -or
    $gpuTargetPrepareIndex -lt 0 -or
    $gpuFullRedrawQueryIndex -lt 0 -or
    $gpuEffectiveDirtyIndex -lt 0 -or
    $gpuStageCollectIndex -lt 0 -or
    $gpuExactBackdropReadyIndex -lt 0 -or
    $gpuRowCollectIndex -lt 0 -or
    $gpuPrepareIndex -lt 0 -or
    $gpuBeginIndex -lt 0 -or
    $gpuTargetPrepareIndex -ge $gpuFullRedrawQueryIndex -or
    $gpuFullRedrawQueryIndex -ge $gpuEffectiveDirtyIndex -or
    $gpuEffectiveDirtyIndex -ge $gpuStageCollectIndex -or
    $gpuStageCollectIndex -ge $gpuExactBackdropReadyIndex -or
    $gpuExactBackdropReadyIndex -ge $gpuRowCollectIndex -or
    $gpuRowCollectIndex -ge $gpuPrepareIndex -or
    $gpuPrepareIndex -ge $gpuBeginIndex -or
    ([regex]::Matches(
        $tryGpuBody.Value,
        'gpu_exact_album_backdrop_frame_ready\s*\(').Count -ne 1) -or
    ([regex]::Matches(
        $tryGpuBody.Value,
        'gpu_renderer_\.prepare_frame_resources\s*\(').Count -ne 1) -or
    ([regex]::Matches(
        $tryGpuBody.Value,
        'prepared_frame_requires_full_redraw\s*\(').Count -ne 1) -or
    $tryGpuBody.Value -notmatch
        'full_recovery_required\s*=\s*.*complete_frame_required' -or
    $gpuExactBackdropReadyBody.Value -notmatch
        'album_art_backdrop_direct_ready\s*\(\s*\)' -or
    $gpuExactBackdropReadyBody.Value -notmatch
        'album_art_backdrop_direct_owner_->getNative\s*\(\s*\)' -or
    $gpuExactBackdropReadyBody.Value -notmatch
        'gpu_artwork\s*\(\s*selected_row_\s*,\s*0U\s*\)' -or
    $gpuExactBackdropReadyBody.Value -notmatch
        'return\s+exact\s*&&\s*artwork\s*&&\s*' +
        'artwork->bitmap\s*==\s*exact\s*;' -or
    $gpuExactBackdropReadyBody.Value -match
        'prepare_bitmap|add_gpu_artwork|get_resident|' +
        'request_artwork|request_encoded|request_pixels|' +
        'capture_album_art_backdrop_pixels' -or
    $prepareGpuBody.Value -match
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
    throw 'GPU frame setup must size the target, expand a recreated target to one complete paint plan, collect stage artwork, reject an exact-backdrop identity miss before rows, then prepare bitmap/text resources before BeginDraw; stable partial paint stays bounded and the legacy CPU buffer remains lazy.'
}
$logicalEndFrameBody = [regex]::Match(
    $gpuSourceText,
    '(?s)bool GpuRenderBridge::end_frame\s*\(\s*' +
        'bool logical_frame_complete\s*\).*?' +
        '(?=\r?\nvoid GpuRenderBridge::clear_media_cache)')
if (-not $logicalEndFrameBody.Success -or
    $gpuHeaderText -notmatch
        'end_frame\s*\(\s*bool logical_frame_complete' -or
    $logicalEndFrameBody.Value -notmatch
        '!logical_frame_complete\s*\|\|\s*FAILED\(result\)' -or
    $logicalEndFrameBody.Value -notmatch
        '(?s)!logical_frame_complete.*?' +
        'discard_device_resources\s*\(\s*\).*?return false' -or
    $tryGpuBody.Value -notmatch
        '(?s)const auto media_plan\s*=\s*plan\.draw_stage\s*\?.*?' +
        'background_policy::compose' -or
    $tryGpuBody.Value -notmatch
        'const bool draw_custom_media\s*=\s*' +
        'plan\.draw_stage\s*&&\s*media_plan\.draw_custom_raster' -or
    ([regex]::Matches(
        $tryGpuBody.Value,
        'media_plan\.draw_custom_raster').Count -ne 1) -or
    $tryGpuBody.Value -notmatch
        '(?s)const auto\* media_bitmap\s*=\s*draw_custom_media\s*' +
        '\?\s*background_media_\.current_bitmap\s*\(\s*\)' -or
    $tryGpuBody.Value -notmatch
        '(?s)const bool video_media\s*=\s*draw_custom_media\s*&&\s*' +
        'background_media_\.media_type\s*\(\s*\)' -or
    $tryGpuBody.Value -notmatch
        '(?s)prepare_gpu_frame_resources\s*\(.*?' +
        'media_revision\s*,\s*draw_custom_media\s*\)' -or
    $tryGpuBody.Value -notmatch
        '(?s)if\s*\(\s*draw_custom_media\s*\).*?' +
        'draw_bitmap_aspect_fill\s*\(' -or
    $tryGpuBody.Value -notmatch
        'logical_frame_complete\s*=\s*media_ok\s*&&\s*scene_ok' -or
    $tryGpuBody.Value -notmatch
        'end_frame\s*\(\s*logical_frame_complete\s*\)' -or
    $gpuTestSourceText -notmatch 'end_frame\s*\(\s*false\s*\)' -or
    $gpuTestSourceText -notmatch
        'logical frame rejection discards the complete target domain' -or
    $interactionPerformanceTestText -notmatch
        'partial EndDraw domain loss plus exhausted retry queues one complete no-erase recovery paint' -or
    $interactionPerformanceTestText -notmatch
        '(?s)first_end_draw_lost_domain.*?retry_resource_failed') {
    throw 'Non-stage partial paints must perform zero custom-media selection/admission/draw work, and every logically incomplete GPU frame must be rejected with its target domain discarded before recovery.'
}
$gpuPaintCallCount = [regex]::Matches(
    $paintBody.Value,
    'try_gpu_paint\s*\(').Count
$domainRetry = [regex]::Match(
    $paintBody.Value,
    '(?s)!gpu_presented\s*&&\s*gpu_domain_available_before\s*&&.*?' +
        'GpuRenderBackend::unavailable\s*\)\s*\{.*?' +
        'const\s+RECT\s+full_client_rect\s*\{\s*0\s*,\s*0\s*,' +
        '\s*static_cast<LONG>\(width\)\s*,' +
        '\s*static_cast<LONG>\(height\)\s*\}\s*;.*?' +
        'gpu_presented\s*=\s*try_gpu_paint\s*\(\s*layout\s*,\s*' +
        'width\s*,\s*height\s*,\s*full_client_rect\s*,\s*' +
        'gpu_full_recovery_required\s*\)\s*;')
$rejectedRecoveryQualityPattern =
    'recovery_quality|CpuFallbackQuality|' +
    'CompositingQualityHighSpeed|SmoothingModeHighSpeed|' +
    'InterpolationModeBilinear|PixelOffsetModeHighSpeed'
$domainRetryRecoveryIndex =
    $domainRetry.Value.IndexOf(
        'domain_retry_requires_full_recovery(')
$domainRetryFullClientIndex =
    $domainRetry.Value.IndexOf('const RECT full_client_rect')
if ($domainRetryRecoveryIndex -lt 0 -or
    $domainRetryFullClientIndex -lt 0 -or
    $domainRetryRecoveryIndex -ge $domainRetryFullClientIndex -or
    $domainRetry.Value -notmatch
        '(?s)gpu_full_recovery_required\s*=\s*.*?' +
        'domain_retry_requires_full_recovery\s*\(' -or
    $domainRetry.Value -notmatch
        'GetClipBox\s*\(\s*dc\s*,\s*&original_paint_clip\s*\)' -or
    $domainRetry.Value -notmatch
        'original_paint_clip_type\s*!=\s*SIMPLEREGION' -or
    $panelSourceText -notmatch 'bool try_gpu_paint\s*\(' -or
    $panelSourceText -notmatch
        'void safe_invalidate_media_rect\s*\(' -or
    $paintBody.Value -notmatch
        ('(?s)!gpu_presented\s*&&\s*gpu_full_recovery_required.*?' +
         'safe_invalidate\s*\(\s*\)') -or
    $panelSourceText -notmatch
        'draw_bitmap_aspect_fill\s*\(' -or
    $gpuPaintCallCount -ne 2 -or
    -not $domainRetry.Success -or
    $domainRetry.Value -match
        '\b(?:for|while)\s*\(|SetTimer|InvalidateRect|PostMessage' -or
    $renderSceneBody.Value -notmatch
        'SmoothingModeAntiAlias' -or
    $renderSceneBody.Value -notmatch
        'InterpolationModeHighQualityBicubic' -or
    $renderSceneBody.Value -notmatch
        'PixelOffsetModeHighQuality' -or
    $cpuRecoveryBody.Value -notmatch
        'SmoothingModeAntiAlias' -or
    $cpuRecoveryBody.Value -notmatch
        'InterpolationModeHighQualityBicubic' -or
    $cpuRecoveryBody.Value -notmatch
        'PixelOffsetModeHighQuality' -or
    $panelSourceText -match $rejectedRecoveryQualityPattern -or
    $gpuTestSourceText -match $rejectedRecoveryQualityPattern -or
    $panelSourceText -notmatch
        'renderer=' -or
    $panelSourceText -notmatch
        'GpuRenderBackend::hardware' -or
    $panelSourceText -notmatch
        'GpuRenderBackend::software_fallback') {
    throw 'Library paint must use exactly one bounded full-client GPU retry after a usable device domain is lost, retain full-quality CPU fallback only after retry failure, compose resident media through Direct2D, and report renderer state.'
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
        Name = 'Album-art backdrop image fidelity and capture budget'
        Project = 'album_art_backdrop_image_tests.vcxproj'
        Executable = 'album_art_backdrop_image_tests.exe'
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
        Name = 'GPU bridge 123-check smoke/reuse and performance profiles'
        Project = 'gpu_render_bridge_tests.vcxproj'
        Executable = 'gpu_render_bridge_tests.exe'
    },
    [pscustomobject]@{
        Name = 'Aggregate multi-panel scalability profile'
        Project = 'multi_panel_scalability_tests.vcxproj'
        Executable = 'multi_panel_scalability_tests.exe'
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
    if ($suite.Executable -eq 'album_art_backdrop_image_tests.exe') {
        $backdropOutput = @(& $executable 2>&1)
        $backdropExitCode = $LASTEXITCODE
        $backdropOutput | ForEach-Object { Write-Host $_ }
        if ($backdropExitCode -ne 0) {
            throw "$($suite.Name) failed with exit code $backdropExitCode."
        }
        $backdropOutputText = $backdropOutput -join [Environment]::NewLine
        $backdropRecord = [regex]::Match(
            $backdropOutputText,
            '(?m)^perf_profile=album-art-backdrop-capture\b.*$')
        $backdropStatus = [regex]::Match(
            $backdropOutputText,
            '(?m)^checks=(?<checks>\d+)\s+failures=0\s*$')
        $backdropP95 = [regex]::Match(
            $backdropRecord.Value,
            '\bp95_ms=(?<value>[0-9]+(?:\.[0-9]+)?)\b')
        $backdropBudget = [regex]::Match(
            $backdropRecord.Value,
            '\bp95_budget_ms=(?<value>[0-9]+(?:\.[0-9]+)?)\b')
        if (-not $backdropRecord.Success -or
            $backdropRecord.Value -notmatch '\bsource=2048x2048\b' -or
            $backdropRecord.Value -notmatch '\bsamples=41\b' -or
            $backdropRecord.Value -notmatch '\bp50_ms=[0-9.]+' -or
            $backdropRecord.Value -notmatch '\bp95_ms=[0-9.]+' -or
            $backdropRecord.Value -notmatch '\bmax_ms=[0-9.]+' -or
            $backdropRecord.Value -notmatch '\bp95_budget_hz=120\b' -or
            $backdropRecord.Value -notmatch '\bp95_budget_ms=8\.333\b' -or
            $backdropRecord.Value -notmatch '\bchecksum=\d+\b' -or
            -not $backdropStatus.Success -or
            [int]$backdropStatus.Groups['checks'].Value -le 0 -or
            -not $backdropP95.Success -or
            -not $backdropBudget.Success) {
            throw 'The backdrop capture profile must report a passing 2048x2048 production-image run with the hard 120 Hz p95 budget.'
        }
        $culture = [Globalization.CultureInfo]::InvariantCulture
        $measuredP95 = [double]::Parse(
            $backdropP95.Groups['value'].Value, $culture)
        $budgetP95 = [double]::Parse(
            $backdropBudget.Groups['value'].Value, $culture)
        if ([double]::IsNaN($measuredP95) -or
            [double]::IsInfinity($measuredP95) -or
            [double]::IsNaN($budgetP95) -or
            [double]::IsInfinity($budgetP95) -or
            $budgetP95 -gt (1000.0 / 120.0) -or
            $measuredP95 -gt $budgetP95) {
            throw "Backdrop capture p95 $measuredP95 ms exceeds the hard 120 Hz budget $budgetP95 ms."
        }
    } elseif ($suite.Executable -eq 'artwork_cache_policy_tests.exe') {
        $cacheOutput = @(& $executable 2>&1)
        $cacheExitCode = $LASTEXITCODE
        $cacheOutput | ForEach-Object { Write-Host $_ }
        if ($cacheExitCode -ne 0) {
            throw "$($suite.Name) failed with exit code $cacheExitCode."
        }
        $cacheRecord = [regex]::Match(
            ($cacheOutput -join "`n"),
            '(?m)^cache_lru_profile=default-and-maximum\b.*$')
        if (-not $cacheRecord.Success -or
            $cacheRecord.Value -notmatch '\bdefault_entries=192\b' -or
            $cacheRecord.Value -notmatch '\bmaximum_entries=1024\b' -or
            $cacheRecord.Value -notmatch '\bstatus=pass\b') {
            throw 'The artwork cache LRU profile must prove the production default and maximum entry bounds.'
        }
    } elseif ($suite.Executable -eq 'gpu_render_bridge_tests.exe') {
        $gpuOutput = @(& $executable 2>&1)
        $gpuExitCode = $LASTEXITCODE
        $gpuOutput | ForEach-Object { Write-Host $_ }
        if ($gpuExitCode -ne 0) {
            throw "$($suite.Name) failed with exit code $gpuExitCode."
        }
        $gpuOutputText = $gpuOutput -join "`n"
        $gpuSmokeReuseChecks = 95
        $gpuProfileChecks = 21
        $gpuDirectWriteMetricChecks = 7
        $expectedGpuChecks =
            $gpuSmokeReuseChecks +
            $gpuProfileChecks +
            $gpuDirectWriteMetricChecks
        $gpuStatus = [regex]::Match(
            $gpuOutputText,
            '(?m)^passed\s+(?<checks>\d+)\s+' +
                'GPU bridge smoke/reuse checks\s*$')
        if (-not $gpuStatus.Success -or
            [int]$gpuStatus.Groups['checks'].Value -ne
                $expectedGpuChecks) {
            throw 'The focused GPU suite must report exactly 123 checks: 95 smoke/reuse checks, 21 production-profile checks, and seven bounded DirectWrite metric checks.'
        }
        $fullCapacityRecord = [regex]::Match(
            $gpuOutputText,
            '(?m)^gpu_lookup_profile=full-capacity\b.*$')
        if (-not $fullCapacityRecord.Success -or
            $fullCapacityRecord.Value -notmatch
                '\bentries=512\b' -or
            $fullCapacityRecord.Value -notmatch
                '\badmission_probes=130816\b' -or
            $fullCapacityRecord.Value -notmatch
                '\bresolve_probes=131328\b' -or
            $fullCapacityRecord.Value -notmatch
                '\bwarmup_frames=8\b' -or
            $fullCapacityRecord.Value -notmatch
                '\bmeasured_frames=120\b' -or
            $fullCapacityRecord.Value -notmatch
                '\bframe_budget_hz=120\b' -or
            $fullCapacityRecord.Value -notmatch
                '\bmissed_frames=\d+\b' -or
            $fullCapacityRecord.Value -notmatch
                '\bprepare_p50_ms=[0-9.]+' -or
            $fullCapacityRecord.Value -notmatch
                '\bprepare_p95_ms=[0-9.]+' -or
            $fullCapacityRecord.Value -notmatch
                '\bprepare_p99_ms=[0-9.]+' -or
            $fullCapacityRecord.Value -notmatch
                '\bpresent_p50_ms=[0-9.]+' -or
            $fullCapacityRecord.Value -notmatch
                '\bpresent_p95_ms=[0-9.]+' -or
            $fullCapacityRecord.Value -notmatch
                '\bpresent_p99_ms=[0-9.]+' -or
            $fullCapacityRecord.Value -notmatch
                '\bstatus=pass\b') {
            throw 'The full 512-entry GPU bridge profile must report deterministic probes plus 4K/120 Hz timing telemetry.'
        }
        $recoveryRecord = [regex]::Match(
            $gpuOutputText,
            '(?m)^gpu_recovery_profile=cold-artwork-4k\b.*$')
        if (-not $recoveryRecord.Success -or
            $recoveryRecord.Value -notmatch
                '\bcover_edge=2048\b' -or
            $recoveryRecord.Value -notmatch
                '\bcold_samples=3\b' -or
            $recoveryRecord.Value -notmatch
                '\blogical_presentations=12\b' -or
            $recoveryRecord.Value -notmatch
                '\bgpu_attempts=15\b' -or
            $recoveryRecord.Value -notmatch
                '\bmaximum_gpu_attempts=2\b' -or
            $recoveryRecord.Value -notmatch
                '\bretained_presentations=1\b' -or
            $recoveryRecord.Value -notmatch
                '\bgpu_presentations=11\b' -or
            $recoveryRecord.Value -notmatch
                '\bfallback_presentations=1\b' -or
            $recoveryRecord.Value -notmatch
                '\bfull_quality_fallback_presentations=1\b' -or
            $recoveryRecord.Value -notmatch
                '\bblank_frames=0\b' -or
            $recoveryRecord.Value -notmatch
                '\bdomain_retry_attempts=3\b' -or
            $recoveryRecord.Value -notmatch
                '\bdomain_retry_successes=2\b' -or
            $recoveryRecord.Value -notmatch
                '\bquality_downgrades=0\b' -or
            $recoveryRecord.Value -notmatch
                '\bpeak_gpu_bitmap_bytes=67108864\b' -or
            $recoveryRecord.Value -notmatch
                '\bframe_budget_hz=120\b' -or
            $recoveryRecord.Value -notmatch
                '\btimed_4k_frames=11\b' -or
            $recoveryRecord.Value -notmatch
                '\bmissed_4k_frames=\d+\b' -or
            $recoveryRecord.Value -notmatch
                '\binitialization_missed_4k_frames=[01]\b' -or
            $recoveryRecord.Value -notmatch
                '\bpost_initial_missed_4k_frames=\d+\b' -or
            $recoveryRecord.Value -notmatch
                '\bcold_prepare_p99_ms=[0-9.]+' -or
            $recoveryRecord.Value -notmatch
                '\bcold_present_p99_ms=[0-9.]+' -or
            $recoveryRecord.Value -notmatch
                '\bdomain_retry_p99_ms=[0-9.]+' -or
            $recoveryRecord.Value -notmatch
                '\brecovery_p99_ms=[0-9.]+' -or
            $recoveryRecord.Value -notmatch
                '\bfallback_presentation_ms=[0-9.]+' -or
            $recoveryRecord.Value -notmatch
                '\bbackend=(?:hardware|software-fallback)\b' -or
            $recoveryRecord.Value -notmatch
                '\bstatus=pass\b') {
            throw 'The 4K cold-artwork recovery profile must retain pending art, recover two injected domain failures on one full-quality same-paint GPU retry, and prove one exhausted retry presents the full-quality CPU fallback with zero blank frames.'
        }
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
                '\bvisible_rows=13\b' -or
            $maximumRecord.Value -notmatch
                '\bpainted_rows=14\b' -or
            $maximumRecord.Value -notmatch
                '\brendered_rows=142\b' -or
            $maximumRecord.Value -notmatch
                '\bresident_row_thumbnails=25\b' -or
            $maximumRecord.Value -notmatch
                '\bbackdrop_edge=768\b' -or
            $maximumRecord.Value -notmatch
                '\bgpu_cache_entries=42\b' -or
            $maximumRecord.Value -notmatch
                '\bgpu_bitmap_creates=42\b' -or
            $maximumRecord.Value -notmatch
                '\bgpu_bitmap_updates=0\b' -or
            $maximumRecord.Value -notmatch
                '\bpost_warmup_upload_bytes=0\b' -or
            $maximumRecord.Value -notmatch
                '\bpost_warmup_bitmap_allocations=0\b' -or
            $maximumRecord.Value -notmatch
                '\bpost_warmup_target_allocations=0\b' -or
            $maximumRecord.Value -notmatch
                '\bpost_warmup_text_allocations=0\b') {
            throw 'The 4K production-linked resident scene must report 13 complete plus one clipped row, its bounded 768-pixel backdrop, 25 row thumbnails, complete 42-bitmap cache, timing telemetry, 120 Hz missed-frame count, and zero warmed uploads/resource allocations.'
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
    } elseif ($suite.Executable -eq 'multi_panel_scalability_tests.exe') {
        $multiOutput = @(& $executable 2>&1)
        $multiExitCode = $LASTEXITCODE
        $multiOutput | ForEach-Object { Write-Host $_ }
        if ($multiExitCode -ne 0) {
            throw "$($suite.Name) failed with exit code $multiExitCode."
        }
        $multiOutputText = $multiOutput -join "`n"
        foreach ($owners in @(2, 4, 8)) {
            $record = [regex]::Match(
                $multiOutputText,
                '(?m)^multi_panel_profile=large-library-4k\s+' +
                    'owners=' + $owners + '\b.*$')
            $expected = [ordered]@{
                library_albums_per_owner = 250000
                client_pixels = 8294400
                metadata_album_entries = $owners * 250000
                cpu_metadata_payload_floor_bytes = $owners * 106000000
                cpu_artwork_default_budget_bytes = $owners * 268435456
                cpu_artwork_max_budget_bytes = [int64]$owners * 1073741824
                cpu_bitmap_entries = $owners * 3
                cpu_bitmap_bytes = $owners * 2202820
                gpu_bitmap_entry_budget = $owners * 512
                gpu_bitmap_byte_budget = [int64]$owners * 268435456
                gpu_cache_metadata_capacity = $owners * 512
                gpu_frame_metadata_capacity = $owners * 512
                gpu_cache_entries = $owners * 3
                gpu_cache_bytes = $owners * 2202820
                post_warmup_bitmap_creates = 0
                post_warmup_bitmap_updates = 0
                post_warmup_upload_bytes = 0
                navigation_inputs = $owners * 100
                frame_timer_arms = $owners
                handoff_timer_arms = $owners
                settled_timer_rearms = $owners * 100
                deferred_batches = $owners * 3
                isolated_other_owner_revisions = 0
                timer_work_linear_ceiling = $owners * 102
                timer_work_amplification_x1000 = 1000
                measured_presentations = $owners * 12
                sweep_budget_hz = 120
                sweep_samples = 12
                unavailable_owners = 0
                status = 'pass'
            }
            if (-not $record.Success) {
                throw "Missing aggregate 4K record for $owners owners."
            }
            foreach ($entry in $expected.GetEnumerator()) {
                if ($record.Value -notmatch (
                        '\b' + [regex]::Escape($entry.Key) + '=' +
                        [regex]::Escape([string]$entry.Value) + '\b')) {
                    throw "Aggregate 4K $owners-owner record has an invalid $($entry.Key) counter."
                }
            }
            foreach ($field in @(
                    'missed_owner_frames=\d+',
                    'prepare_total_ms=[0-9.]+',
                    'prepare_p95_ms=[0-9.]+',
                    'present_total_ms=[0-9.]+',
                    'present_p95_ms=[0-9.]+',
                    'missed_120hz_sweeps=\d+',
                    'sweep_p95_ms=[0-9.]+',
                    'sweep_max_ms=[0-9.]+')) {
                if ($record.Value -notmatch ('\b' + $field + '\b')) {
                    throw "Aggregate 4K $owners-owner timing telemetry is incomplete."
                }
            }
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
    'All seven Library Visualizer suites, including the hard 120 Hz backdrop-capture gate, all three GPU performance profiles, the 2/4/8-owner aggregate profile, the GPU smoke/reuse gate, and the production media fixture gate passed.'

.pragma library

// Suggested keys are hints, never a whitelist. Existing keys come directly
// from the imported tree, including cards installed after this version of WHAT.
// Key types follow HA frontend src/panels/lovelace/cards/types.ts and the
// corresponding custom cards. ? boolean, # number, * list, + group, else text.
const core = [
    ["what-history", "+primary *entities +show +y_axis #decimals #hours_to_show #points_per_hour #history_interval #update_interval #lower_bound #upper_bound #min_bound_range #lower_bound_secondary #upper_bound_secondary #min_bound_range_secondary #decimals_primary_labels #decimals_secondary_labels #line_width line_style line_color #bar_spacing *color_thresholds color_thresholds_transition aggregate_func #baseline #font_size align_state #value_factor ?logarithmic ?smoothing ?show_legend graph period *stat_types"],
    ["alarm-panel", "entity name *states"],
    ["alert", "alert_color clear_color +double_tap_action entity ?hide_state +hold_action icon name ?pulse +tap_action ?vertical"],
    ["area", "*alert_classes area aspect_ratio camera_view color display_type *exclude_entities *features features_position +image_tap_action name navigation_path *sensor_classes ?show_camera +tap_action ?vertical"],
    ["button", "color +double_tap_action entity +hold_action icon icon_height name ?show_icon ?show_name ?show_state ?state_color +tap_action"],
    ["calendar", "add_event_size add_event_style *entities initial_view ?show_add_event title"],
    ["clock", "?border clock_size clock_style date_format face_style ?no_background seconds_motion ?show_seconds ticks time_format time_zone title"],
    ["conditional", "+card *conditions"],
    ["date", "date_format date_size ?no_background time_zone title"],
    ["discovered-devices repairs updates", "+double_tap_action ?hide_empty +hold_action +tap_action ?vertical"],
    ["distribution", "*entities ?expand_legend title"],
    ["empty-state", "*buttons content ?content_only icon icon_color ?placeholder title"],
    ["energy-date-selector", "collection_key ?disable_compare opening_direction ?show_combine_sources vertical_opening_direction"],
    ["energy-devices-detail-graph gas-devices-detail-graph heat-devices-detail-graph water-devices-detail-graph", "collection_key ?expand_legend #max_devices resource title"],
    ["energy-devices-graph gas-devices-graph heat-devices-graph water-devices-graph", "collection_key ?expand_legend ?hide_compound_stats #max_devices *modes resource title"],
    ["energy-distribution", "collection_key ?link_dashboard title"],
    ["energy-resource-graph", "collection_key ?combine_sources resource title"],
    ["energy-resource-sankey energy-resource-flow-sankey", "collection_key ?combine_sources ?group_by_area ?group_by_floor layout #max_devices resource ?show_untracked ?show_values title"],
    ["energy-solar-consumed-gauge energy-self-sufficiency-gauge energy-grid-neutrality-gauge energy-grid-balance energy-carbon-consumed-gauge", "collection_key title"],
    ["energy-solar-graph energy-gas-graph energy-heat-graph energy-water-graph", "collection_key ?combine_sources title"],
    ["energy-sources-table", "collection_key ?combine_sources ?show_only_totals title *types"],
    ["energy-usage-graph power-sources-graph", "collection_key ?combine_sources ?expand_legend ?show_legend title"],
    ["entities", "color *entities +footer +header icon ?show_header_toggle ?state_color title"],
    ["entity", "attribute color +double_tap_action entity +hold_action icon name ?state_color +tap_action unit"],
    ["entity-filter", "+card *conditions *entities ?show_empty *state_filter"],
    ["gas-sankey heat-sankey water-sankey gas-flow-sankey water-flow-sankey energy-sankey power-sankey", "collection_key ?combine_sources ?group_by_area ?group_by_floor layout #max_devices ?show_untracked ?show_values title"],
    ["gauge", "attribute color +double_tap_action entity +hold_action #max #min name ?needle *segments +severity +tap_action unit"],
    ["glance", "color #columns *entities ?show_icon ?show_name ?show_state ?state_color title"],
    ["grid", "*cards #columns ?square title"],
    ["heading", "*badges *entities heading heading_style icon +tap_action"],
    ["history-graph", "*entities ?expand_legend ?fit_y_data #hours_to_show label_position ?logarithmic_scale #max_y_axis #min_y_axis ?show_names ?split_device_classes title"],
    ["humidifier thermostat", "entity *features name ?show_current_as_primary"],
    ["iframe", "allow ?allow_open_top_navigation aspect_ratio ?disable_sandbox ?hide_background title url"],
    ["light", "+double_tap_action entity +hold_action icon name +tap_action"],
    ["logbook", "*entities #hours_to_show name_detail *state_filter +target title"],
    ["map", "aspect_ratio ?auto_fit ?cluster *conditions ?dark_mode #default_zoom *entities ?fit_zones *geo_location_sources #hours_to_show +map_style ?scale_ruler ?show_all ?show_zone_radius theme_mode title"],
    ["markdown", "#card_size content +double_tap_action *entity_ids +hold_action ?show_empty +tap_action ?text_only title"],
    ["media-control plant-status", "entity name"],
    ["picture", "alt_text +double_tap_action +hold_action image image_entity +tap_action"],
    ["picture-elements", "aspect_ratio camera_image camera_view dark_mode_filter dark_mode_image *elements entity image image_entity *state_filter +state_image title"],
    ["picture-entity", "aspect_ratio camera_image camera_view +double_tap_action entity fit_mode +hold_action image name ?show_entity_picture ?show_name ?show_state *state_filter +state_image +tap_action"],
    ["picture-glance", "aspect_ratio camera_image camera_view +double_tap_action *entities entity fit_mode +hold_action image image_entity ?show_state *state_filter +state_image +tap_action title"],
    ["sensor", "color #detail entity graph #hours_to_show icon +limits name unit"],
    ["shortcut", "color description +double_tap_action +hold_action icon label +tap_action ?vertical"],
    ["statistic", "collection_key ?energy_date_selection *entities name stat_type"],
    ["statistics-graph", "chart_type collection_key #days_to_show ?energy_date_selection *entities ?expand_legend ?fit_y_data ?hide_legend ?logarithmic_scale #max_y_axis #min_y_axis period *stat_types unit"],
    ["tile", "color +double_tap_action entity *features features_position ?hide_state +hold_action icon +icon_double_tap_action +icon_hold_action +icon_tap_action name primary secondary ?show_entity_picture state_content +tap_action time_format ?vertical"],
    ["timer-list", "entity ?hide_create title"],
    ["todo-list", "+due_date_period entity ?hide_completed ?hide_create ?hide_section_headers sort title"],
    ["toggle-group", "color *entities title ?vertical"],
    ["vertical-stack horizontal-stack", "*cards title"],
    ["weather-forecast", "+double_tap_action entity #forecast_slots forecast_type +hold_action name ?round_temperature secondary_info_attribute ?show_current ?show_forecast +tap_action"],
    ["home-summary", "summary *alert_entities *hidden_entities ?hide_empty ?vertical +tap_action +hold_action +double_tap_action"],
    ["sections", "*sections *badges #max_columns ?dense_section_placement +header"],
    ["panel masonry sidebar", "*cards *badges title path icon ?subview"],
    ["horizontal-layout vertical-layout grid-layout masonry-layout layout-card", "*cards +layout layout_type *badges title path icon #width #max_cols"],
    ["button-card", "entity name icon label ?show_name ?show_icon ?show_label ?show_state ?show_entity_picture entity_picture color color_type size aspect_ratio *state state_display +styles +custom_fields +variables template *triggers_update update_timer +tap_action +hold_action +double_tap_action +lock +protect ?spin ?show_units ?show_last_changed units"],
    ["auto-entities", "+card card_param +filter +sort ?unique ?show_empty *entities +else"],
    ["mini-graph-card", "*entities name icon icon_color icon_image unit +tap_action ?group #hours_to_show #points_per_hour aggregate_func group_by #update_interval ?cache +show +y_axis ?animate #height #bar_spacing #bar_spacing_group #line_width line_style line_color *color_thresholds color_thresholds_transition #decimals ?hour24 datetime_format #font_size #font_size_header align_header align_icon align_state ?smoothing #tension *state_map #value_factor +static ?logarithmic #baseline #decimals_primary_labels #decimals_secondary_labels #lower_bound #upper_bound #min_bound_range #lower_bound_secondary #upper_bound_secondary #min_bound_range_secondary #value_factor_secondary #static_value_label_offset #from #to"],
    ["apexcharts-card", "*series *yaxis +apex_config +experimental +header +all_series_config +span +now +brush graph_span update_interval chart_type ?cache ?stacked ?show loading disable_update"],
    ["plotly-graph", "*entities +layout +config +defaults +time_offset #hours_to_show #refresh_interval title ?showlegend ?autorange_after_scroll ?disable_pinch_to_zoom"],
    ["what-sensor-graph-card", "*slots title icon hostname #height #history_interval #hours_to_show #line_width #points_per_hour scale ?show_legend #update_interval"],
    ["what-display-layout-card", "entity title"],
    ["mushroom-light-card", "title ?show_brightness_control ?show_color_control ?show_color_temp_control ?use_light_color ?collapsible_controls"],
    ["mushroom-title-card", "title subtitle"],
    ["mushroom-climate-card", "?show_temperature_control ?collapsible_controls *hvac_modes"],
    ["mushroom-template-card", "primary secondary badge_icon badge_color picture ?multiline_secondary"],
    ["mushroom-number-card", "display_mode"],
    ["mushroom-chips-card", "*chips alignment chip_size"],
    ["advanced-camera-card frigate-card", "*cameras +dimensions +live +menu +status_bar +view +media_gallery +media_viewer +image +timeline +performance *overrides *elements"],
    ["mini-media-player", "entity name icon artwork source sound_mode ?volume_stateless ?group +hide +shortcuts +speaker_group +tts ?info_scroll #volume_step +tap_action"],
    ["blind-card", "*entities title entity name blind_color buttons_position title_position"],
    ["tabbed-card", "*tabs +options +styles +attributes"],
    ["better-thermostat-normal-climate-card", "entity name ?disable_summer ?disable_window ?disable_off ?disable_menu"],
    ["volcano-hybrid-card", "device ?collapse_extras #pump_duration *script_buttons ?show_auto_shutoff ?show_auto_standby ?show_brightness ?show_connection_diagnostics ?show_script_buttons ?show_stop_all ?show_temperature_presets ?show_timed_pump ?show_vibration *stop_all_entities #temperature_acceleration"],
    ["vertical-stack-in-card stack-in-card", "*cards title mode +keep"],
    ["expander-card", "button-background *cards child-padding ?clear ?clear-children ?expanded gap padding title +title-card"],
    ["template", "content icon +tap_action"],
    ["horizontal-stack-in-card", "*cards title"]
];

const nested = {
    "blind-card.entities": "entity name blind_color buttons_position title_position",
    views: "type path title icon theme *cards *sections *badges ?subview +layout #max_columns",
    sections: "type title *cards #column_span *visibility",
    layout: "#width #max_cols #max_width margin padding grid-template-columns grid-template-rows grid-template-areas grid-gap +mediaquery +yaxis +yaxis2 +xaxis ?showlegend",
    view_layout: "grid-area column +show",
    grid_options: "#rows #columns",
    limits: "#min #max",
    severity: "#green #yellow #red",
    segments: "#from color label",
    show: "?name ?icon ?state graph ?fill ?points ?legend ?average ?extrema ?info_hide_unit ?labels ?labels_secondary ?static_value_labels ?name_adaptive_color ?icon_adaptive_color ?loading_indicator graph_order",
    y_axis: "+primary +secondary",
    "y_axis.primary": "#decimals *state_map #value_factor #lower_bound #upper_bound #min_bound_range *labels ?invert",
    "y_axis.secondary": "#decimals *state_map #value_factor #lower_bound #upper_bound #min_bound_range *labels ?invert",
    yaxis: "id #min #max #decimals ?opposite +apex_config",
    color_thresholds: "#value color",
    state_map: "value label",
    static: "?show_static_value_label ?show_static_inactive",
    entities: "entity name icon color attribute unit +tap_action +hold_action +double_tap_action",
    "mini-graph-card.entities": "#static_value ?animate graph #line_width line_style *color_thresholds color_thresholds_transition aggregate_func #decimals ?show_state ?show_legend_state ?show_indicator ?show_graph ?show_line ?show_fill ?show_points ?show_legend ?state_adaptive_color +static y_axis ?fixed_value ?smoothing *state_map ?logarithmic #baseline",
    "plotly-graph.entities": "yaxis +line mode type fill ?showlegend *filters",
    slots: "entity label colour #decimals unit graph ?fill",
    series: "entity attribute name color type unit yaxis_id #stroke_width curve #float_precision +show +group_by +statistics *color_threshold",
    "series.show": "?in_chart ?in_header ?in_legend ?legend_value",
    group_by: "duration func fill",
    tabs: "+card +attributes +styles name",
    "tabs.attributes": "label icon",
    chips: "type entity content name icon icon_color content_info +tap_action +hold_action +double_tap_action",
    filter: "*include *exclude template",
    include: "domain entity_id name state area floor label integration group +attributes +options",
    exclude: "domain entity_id name state area floor label integration group +attributes +options",
    sort: "method attribute ?numeric ?reverse #first #count",
    styles: "*card *grid *name *icon *img_cell *state *label +custom_fields",
    "styles.card": "background background-color border border-radius box-shadow color flex font-size height min-height min-width padding position text-shadow text-transform width",
    "styles.grid": "grid-template-areas grid-template-columns grid-template-rows column-gap gap",
    "styles.icon": "color width height line-height overflow padding-top text-overflow transform white-space",
    "styles.img_cell": "background border-radius display width height align-items justify-content align-self justify-self",
    "styles.name": "color font-size font-weight justify-self align-self letter-spacing grid-area line-height overflow padding-bottom padding-top text-overflow text-transform white-space",
    "styles.state": "color font-size font-weight justify-self align-self letter-spacing background border-radius line-height padding text-transform",
    "styles.label": "color font-size font-weight justify-self align-self letter-spacing padding text-transform",
    card_mod: "style",
    cameras: "camera_entity title icon live_provider",
    dimensions: "aspect_ratio aspect_ratio_mode",
    live: "*auto_pause *auto_play +controls ?draggable *lazy_unload ?zoomable",
    "live.controls": "?builtin",
    "volcano-hybrid-card.script_buttons": "entity ?show",
    menu: "style position",
    status_bar: "style position",
    view: "default",
    features: "type style *hvac_modes *options",
    conditions: "condition entity state state_not #above #below *conditions",
    visibility: "condition entity state state_not #above #below *conditions",
    action: "action perform_action service navigation_path url_path entity +data +service_data +target +confirmation",
    confirmation: "text *exemptions",
    target: "entity_id device_id area_id",
    cards: "type"
};

function safeKey(key) {
    return typeof key === "string" && !!key.trim() && key.length <= 1024 && !key.includes("\u0000")
        && !["<<", "__proto__", "constructor", "prototype"].includes(key);
}
function own(item, key) { return Object.prototype.hasOwnProperty.call(item, key); }
function kind(value) {
    if (value === null) return "null";
    if (value instanceof Array) return "list";
    return ({number:"number", boolean:"boolean", object:"object"})[typeof value] || "string";
}
function suggestions(branch, path, parentType) {
    const fields = Object.create(null);
    const isCard = !path.length || typeof branch.type === "string" || branch.views;
    const type = String((path.length ? branch.type || parentType : parentType || branch.type) || "").replace(/^custom:/, "");
    const keys = path.filter(k => typeof k === "string");
    const key = keys[keys.length - 1] || "";
    const add = source => {
        for (const token of (source || "").split(" ")) {
            const hint = ({"?":"boolean", "#":"number", "*":"list", "+":"object"})[token[0]];
            const name = hint ? token.slice(1) : token;
            if (safeKey(name) && !own(branch, name)) fields[name] = hint || "string";
        }
    };
    if (branch.views) add("title *views +button_card_templates +decluttering_templates");
    else if (isCard) {
        if (type !== "what-history") add("type theme +grid_options +view_layout *visibility +card_mod");
        if (type.startsWith("mushroom-") && !["mushroom-chips-card", "mushroom-title-card"].includes(type))
            add("entity name icon icon_color layout primary_info secondary_info ?fill_container +tap_action +hold_action +double_tap_action");
        for (const row of core) if (row[0].split(" ").includes(type)) add(row[1]);
    }
    const context = keys.slice(-2).join(".");
    if (type === "button-card") {
        if (key === "state" && context !== "styles.state")
            add("value operator name label icon color +styles");
        if (keys[keys.length-2] === "custom_fields") {
            if (keys[keys.length-3] === "styles")
                add("align-self grid-area height justify-self padding-left padding-right position right top width z-index");
            else add("+card");
        }
    }
    if (type === "what-history" && keys.length === 1 && ["entities", "primary"].includes(key)) {
        add(nested["mini-graph-card.entities"]);
        add("name color attribute unit #value_factor");
    }
    for (const group of [key.endsWith("_action") ? "action" : key, context, type + "." + key])
        if (own(nested, group)) add(nested[group]);
    return fields;
}
